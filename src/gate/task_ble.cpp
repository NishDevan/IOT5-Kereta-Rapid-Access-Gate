// Task BLE di core 0
// bleScanTask memindai kartu dan mengirim EV_TAG_NEAR berdasarkan RSSI
// bleTxTask menjalankan transaksi GATT hingga verifikasi tulis
// gBleMutex mencegah scan berjalan bersamaan dengan transaksi GATT
#include "gate_common.h"
#include "kra_auth.h"
#include "kra_client.h"
#include "kra_decide.h"

namespace {

struct Ring {
  int8_t   v[RSSI_WINDOW];
  uint8_t  n;
  uint8_t  head;
  uint32_t lastMs;
  uint32_t lastPostMs;
  bool     disarmed;      // Aktif kembali setelah kartu menjauh
  char     tag[KRA_TAG_LEN + 1];
  uint8_t  addr[6];
  uint8_t  addrType;
};

// Indeks whitelist; KRA_TAG_COUNT mewakili ID tak dikenal
Ring         gRing[KRA_TAG_COUNT + 1];
portMUX_TYPE gRingMux = portMUX_INITIALIZER_UNLOCKED;
bool         gScanning = false;       // Diubah saat gBleMutex dipegang

uint16_t gLastSeq[KRA_TAG_COUNT];     // Seq terbesar untuk mencegah rollback
bool     gSeqKnown[KRA_TAG_COUNT];

int tagIndex(const char* id) {
  for (int i = 0; i < KRA_TAG_COUNT; i++)
    if (strncmp(id, KRA_TAGS[i], KRA_TAG_LEN) == 0) return i;
  return KRA_TAG_COUNT;
}

// Callback BLE untuk setiap paket advertising; proses harus singkat
class AdvCb : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice d) override {
    char id[KRA_TAG_LEN + 1];
    if (!kraParseAdv(d, id)) return;           // Abaikan perangkat non-KRA
    uint8_t addr[6], type;
    kraCopyAddr(d, addr, type);
    int8_t rssi = (int8_t)d.getRSSI();
    uint32_t now = millis();
    int idx = tagIndex(id);

    portENTER_CRITICAL(&gRingMux);
    Ring& r = gRing[idx];
    r.v[r.head] = rssi;
    r.head = (uint8_t)((r.head + 1) % RSSI_WINDOW);
    if (r.n < RSSI_WINDOW) r.n++;
    r.lastMs = now;
    memcpy(r.tag, id, sizeof(r.tag));
    memcpy(r.addr, addr, 6);
    r.addrType = type;
    portEXIT_CRITICAL(&gRingMux);
  }
};

void clearRings() {
  portENTER_CRITICAL(&gRingMux);
  for (int i = 0; i <= KRA_TAG_COUNT; i++) { gRing[i].n = 0; gRing[i].head = 0; }
  portEXIT_CRITICAL(&gRingMux);
}

// Kirim EV_TAG_NEAR saat RSSI cukup kuat
// Picu satu transaksi per pendekatan hingga kartu menjauh atau hilang
void evaluate() {
  uint32_t now = millis();
  for (int i = 0; i <= KRA_TAG_COUNT; i++) {
    Ring r;
    portENTER_CRITICAL(&gRingMux);
    r = gRing[i];
    portEXIT_CRITICAL(&gRingMux);

    if (r.n == 0) continue;
    if ((now - r.lastMs) > RSSI_STALE_MS) {          // Anggap pergi jika tidak terlihat
      portENTER_CRITICAL(&gRingMux);
      gRing[i].disarmed = false;
      portEXIT_CRITICAL(&gRingMux);
      continue;
    }
    if (r.n < RSSI_MIN_SAMPLES) continue;

    int sum = 0;
    for (int k = 0; k < r.n; k++) sum += r.v[k];
    int avg = sum / r.n;

#ifdef RSSI_DEBUG   // Cetak RSSI untuk kalibrasi RSSI_NEAR_DBM
    static uint32_t lastPrint = 0;
    if (now - lastPrint > 500) {
      lastPrint = now;
      Serial.printf("[RSSI] kartu %s rata-rata %d dBm (%d sampel) %s\n", r.tag, avg, r.n,
                    avg >= RSSI_NEAR_DBM ? "DEKAT" : "jauh");
    }
#endif

    if (avg < RSSI_NEAR_DBM - RSSI_HYST_DB) {        // Aktifkan kembali setelah menjauh
      portENTER_CRITICAL(&gRingMux);
      gRing[i].disarmed = false;
      portEXIT_CRITICAL(&gRingMux);
    }
    if (avg < RSSI_NEAR_DBM || r.disarmed) continue;
    if (r.lastPostMs != 0 && (now - r.lastPostMs) < 400) continue;

    Event e;
    memset(&e, 0, sizeof(e));
    e.type   = EV_TAG_NEAR;
    e.tagIdx = (int8_t)i;
    e.rssi   = (int16_t)avg;
    memcpy(e.tag, r.tag, sizeof(e.tag));
    memcpy(e.addr, r.addr, 6);
    e.addrType = r.addrType;
    if (xQueueSend(gGateQ, &e, 0) == pdTRUE) {
      portENTER_CRITICAL(&gRingMux);
      gRing[i].lastPostMs = now ? now : 1;
      gRing[i].disarmed = true;
      portEXIT_CRITICAL(&gRingMux);
    }
  }
}

// Transaksi kartu; gBleMutex dipegang dan scan berhenti
KraResult runTransaction(KraLink& link, const TxReq& rq, uint32_t& before, uint32_t& after) {
  if (!link.open(rq.addr, rq.addrType)) { Serial.println("[BLE] gagal konek/GATT ke kartu"); return KRA_ERR_CONNECT; }

  KraRecord cur;
  if (!link.read(cur)) { Serial.println("[BLE] gagal membaca record kartu"); return KRA_ERR_CONNECT; }
  before = after = cur.balance;

  const char* id = KRA_TAGS[rq.tagIdx];
#if KRA_HMAC
  if (!kraVerify(id, cur)) { Serial.println("[BLE] MAC record tidak valid (kartu belum di-issue / kunci beda)"); return KRA_DENIED_BAD_RECORD; }
#endif
  if (gSeqKnown[rq.tagIdx] && (int16_t)(cur.seq - gLastSeq[rq.tagIdx]) < 0) {
    Serial.printf("[BLE] seq kartu %u lebih lama dari yang pernah dilihat (%u)\n", (unsigned)cur.seq, (unsigned)gLastSeq[rq.tagIdx]);
    return KRA_DENIED_ROLLBACK;
  }
  gLastSeq[rq.tagIdx]  = cur.seq;
  gSeqKnown[rq.tagIdx] = true;

  KraDecision d = kraDecide(rq.dir, cur, MIN_BALANCE, FARE);
  if (d.result != KRA_OK) return d.result;

  kraSign(id, d.next);
  if (!link.write(d.next)) { Serial.println("[BLE] tulis/verifikasi tulis gagal"); return KRA_ERR_WRITE; }   // Tulis dan verifikasi record

  gLastSeq[rq.tagIdx] = d.next.seq;
  after = d.next.balance;
  return KRA_OK;
}

KraResult transact(KraLink& link, const TxReq& rq, uint32_t& before, uint32_t& after) {
  before = after = 0;
  if (rq.tagIdx >= KRA_TAG_COUNT) return KRA_DENIED_UNKNOWN_TAG;   // Tidak perlu koneksi

  if (xSemaphoreTake(gBleMutex, pdMS_TO_TICKS(3000)) != pdTRUE) return KRA_ERR_CONNECT;

  BLEScan* scan = BLEDevice::getScan();
  if (gScanning) { scan->stop(); gScanning = false; }

  KraResult res = runTransaction(link, rq, before, after);
  link.close();
  clearRings();                       // Hapus sampel sebelum transaksi berikutnya

  xSemaphoreGive(gBleMutex);
  return res;
}

}  // namespace

void bleRearm(int idx) {
  if (idx < 0 || idx > KRA_TAG_COUNT) return;
  portENTER_CRITICAL(&gRingMux);
  gRing[idx].disarmed = false;
  portEXIT_CRITICAL(&gRingMux);
}

void bleScanTask(void*) {
  static AdvCb cb;
  BLEScan* scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(&cb, true /* Gunakan semua paket sebagai sampel RSSI */);
  scan->setActiveScan(false);         // Scan pasif untuk menghemat daya
  scan->setInterval(100);
  scan->setWindow(99);

  uint32_t lastRestart = 0;
  for (;;) {
    if (xSemaphoreTake(gBleMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (!gScanning) {
        // Durasi 0 memindai terus hingga stop
        if (scan->start(0, nullptr, false)) { gScanning = true; lastRestart = millis(); }
      } else if (millis() - lastRestart > SCAN_RESTART_MS) {
        scan->stop();                 // Hindari penumpukan hasil scan
        gScanning = false;
      }
      xSemaphoreGive(gBleMutex);
      if (gScanning) evaluate();
    }
    vTaskDelay(pdMS_TO_TICKS(60));
  }
}

void bleTxTask(void*) {
  static KraLink link;
  TxReq rq;
  for (;;) {
    if (xQueueReceive(gTxQ, &rq, portMAX_DELAY) != pdTRUE) continue;

    Event e;
    memset(&e, 0, sizeof(e));
    e.type   = EV_TX_DONE;
    e.tagIdx = rq.tagIdx;
    e.rssi   = rq.rssi;

    if ((millis() - rq.reqMs) > TX_TIMEOUT_MS) {
      e.result = KRA_ERR_CONNECT;     // Abaikan permintaan kedaluwarsa
    } else {
      e.result = transact(link, rq, e.balBefore, e.balAfter);
    }
    xQueueSend(gGateQ, &e, pdMS_TO_TICKS(100));
  }
}
