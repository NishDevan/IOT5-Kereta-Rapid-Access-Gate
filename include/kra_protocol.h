// Protokol bersama gate, kartu, dan admin
#pragma once
#include <stdint.h>
#include <string.h>

// BLE: service dan characteristic GATT untuk record kartu
#define KRA_SERVICE_UUID "6b7a0001-4b52-4120-8a1e-4b5241474154"
#define KRA_RECORD_UUID  "6b7a0002-4b52-4120-8a1e-4b5241474154"

// Format advertising: FF FF | KR | versi | ID ASCII 4 byte (sisa nol)
#define KRA_PROTO_VER   1
#define KRA_TAG_LEN     4
#define KRA_MFG_LEN     (2 + 2 + 1 + KRA_TAG_LEN)

// Data kartu
enum KraStatus : uint8_t {
  KRA_STATUS_OUTSIDE = 0,  // Di luar 
  KRA_STATUS_INSIDE  = 1   // Sudah tap IN
};

// Record kartu ditulis atomik
struct __attribute__((packed)) KraRecord {
  uint32_t balance;  // Saldo dalam rupiah
  uint8_t  status;   // KraStatus
  uint16_t seq;      // Naik setiap perubahan
  uint8_t  mac[8];   // HMAC-SHA256 terpotong atas data record
};
static_assert(sizeof(KraRecord) == 15, "KraRecord harus 15 byte (muat di MTU default 23)");

// Arah gate
enum KraDir : uint8_t { KRA_DIR_IN = 0, KRA_DIR_OUT = 1 };

inline const char* kraDirName(KraDir d) { return d == KRA_DIR_IN ? "IN" : "OUT"; }

// Hasil transaksi
enum KraResult : uint8_t {
  KRA_OK = 0,
  KRA_DENIED_SALDO_MIN,       // Saldo di bawah minimum atau tarif
  KRA_DENIED_ALREADY_INSIDE,  // Kartu belum tap OUT
  KRA_DENIED_NOT_ENTERED,     // Kartu belum tap IN
  KRA_DENIED_UNKNOWN_TAG,     // ID tidak ada di whitelist
  KRA_DENIED_NO_DEVICE,       // Tidak ada kartu terdeteksi
  KRA_DENIED_BAD_RECORD,      // MAC salah atau record belum diterbitkan
  KRA_DENIED_ROLLBACK,        // Seq lebih lama dari catatan gate
  KRA_ERR_CONNECT,            // Gagal terhubung atau membaca kartu
  KRA_ERR_WRITE,              // Gagal menulis atau memverifikasi kartu
  KRA_MANUAL_OPEN,            // Dibuka manual oleh petugas
  KRA_NO_PASS,                // Tidak ada yang lewat sebelum timeout
  KRA_MODE_CHANGE             // Arah gate berubah
};

inline const char* kraResultName(KraResult r) {
  switch (r) {
    case KRA_OK:                     return "OK";
    case KRA_DENIED_SALDO_MIN:       return "DENIED_SALDO_MIN";
    case KRA_DENIED_ALREADY_INSIDE:  return "DENIED_ALREADY_INSIDE";
    case KRA_DENIED_NOT_ENTERED:     return "DENIED_NOT_ENTERED";
    case KRA_DENIED_UNKNOWN_TAG:     return "DENIED_UNKNOWN_TAG";
    case KRA_DENIED_NO_DEVICE:       return "DENIED_NO_DEVICE";
    case KRA_DENIED_BAD_RECORD:      return "DENIED_BAD_RECORD";
    case KRA_DENIED_ROLLBACK:        return "DENIED_ROLLBACK";
    case KRA_ERR_CONNECT:            return "ERR_CONNECT";
    case KRA_ERR_WRITE:              return "ERR_WRITE";
    case KRA_MANUAL_OPEN:            return "MANUAL_OPEN";
    case KRA_NO_PASS:                return "NO_PASS";
    case KRA_MODE_CHANGE:            return "MODE_CHANGE";
  }
  return "?";
}

// ID kartu dipaketkan sebagai 4 byte ASCII, dengan sisa diisi nol
inline void kraPackTag(const char* id, uint8_t out[KRA_TAG_LEN]) {
  memset(out, 0, KRA_TAG_LEN);
  for (int i = 0; i < KRA_TAG_LEN && id[i]; i++) out[i] = (uint8_t)id[i];
}
