# Kereta Rapid Access Gate (KRA-Gate)

> **Real Time System and Internet of Things Final Project**  
> **Group 5** | Computer Engineering, Department of Electrical Engineering, Universitas Indonesia  
> - Pasha Ahmad Shidqi Pratama (`2406412650`)
> - Haidar Rafif Radithya (`2406408836`)
> - Danish Putra Devananda (`2406354202`)
> - Abyan Ammar Zaki (`2406421005`)

## 1. Introduction

### 1.1 Problem Statement
Gerbang KRL/MRT umumnya mengharuskan pengguna men-tap kartu atau memindai QR, sehingga kartu atau ponsel harus dikeluarkan terlebih dahulu di setiap gerbang. Proyek ini mengeksplorasi versi yang lebih ringan: identitas pengguna dikenali lewat **kedekatan perangkat Bluetooth**, dengan pembayaran bergaya e-money (saldo disimpan di kartu dan dipotong saat keluar).

1. **Perangkat & Peran Sistem:** Sistem terdiri dari 4 × ESP32:

| ESP32 | Peran | Firmware (env PlatformIO) |
|---|---|---|
| ESP 1 | **Gate**: scan BLE, baca/tulis kartu, servo, sensor ultrasonik, LED, display, WiFi+MQTT | `gate` (LCD) / `gate_oled` (OLED) / `gate_calib` / `gate_bench` |
| ESP 2 | **Kartu A1** (e-money): advertising khusus + menyimpan saldo & status | `card_a` |
| ESP 3 | **Kartu A2** | `card_b` |
| ESP 4 | **Admin**: cek saldo, top-up, issue kartu, reset status | `admin` |

2. **Aturan Transaksi:** Gate bersifat satu arah pada satu waktu (`IN`/`OUT`), dapat diganti melalui tombol fisik di gate atau perintah MQTT dari petugas.

| Situasi | Mode IN (masuk) | Mode OUT (keluar) |
|---|---|---|
| Kartu normal, syarat terpenuhi | Buka. Status → **DI DALAM**. Saldo **tidak** dipotong | Buka. Saldo **dipotong tarif** (`Rp 3.000`). Status → **DI LUAR** |
| Saldo kurang | Ditolak jika saldo < **MIN_BALANCE** (`Rp 5.000`) | Ditolak jika saldo < **FARE** (`Rp 3.000`) |
| Status tidak cocok | Ditolak jika kartu masih **DI DALAM** (belum tap OUT) | Ditolak jika kartu **DI LUAR** (belum tap IN) |
| Kartu "nyangkut" | Reset status hanya lewat **ESP 4** (`reset <ID>`) | idem |
| Orang terdeteksi tanpa kartu | Ditolak (`DENIED_NO_DEVICE`) | idem |
| Perangkat BLE sembarang (HP, earbud) | Diabaikan — hanya format advertising KRA + ID di whitelist yang diproses | idem |
| Kartu dimodifikasi / belum di-issue | Ditolak (`DENIED_BAD_RECORD`, MAC tidak valid) | idem |

3. **Konfigurasi Tarif:** Tarif dan saldo minimum diatur di `src/gate/gate_config.h` dengan proteksi `static_assert` (`MIN_BALANCE >= FARE`) supaya penumpang yang bisa masuk dipastikan mampu membayar tarif keluar.

### 1.2 Proposed Solution
Solusi yang diajukan adalah sistem gerbang otomatis **KRA-Gate** yang memanfaatkan teknologi **Bluetooth Low Energy (BLE)** pada mikrokontroler ESP32 untuk mendeteksi kehadiran pengguna melalui **RSSI** tanpa kontak fisik. Sistem mengimplementasikan keamanan **HMAC-SHA256** untuk memverifikasi keabsahan *record* saldo pada kartu, serta mengadopsi arsitektur *multi-tasking* **FreeRTOS** agar eksekusi sensor, display, servo, dan komunikasi BLE/WiFi berjalan secara *real-time* dan deterministik.

### 1.3 Acceptance Criteria
1. Sistem dapat mendeteksi kartu BLE sah berdasarkan ambang RSSI dan memproses transaksi secara otomatis tanpa kontak.
2. Pembaruan saldo dan status kartu dilakukan secara atomik di GATT server kartu dan diverifikasi menggunakan HMAC-SHA256.
3. Palang servo hanya terbuka jika syarat saldo dan status arah transaksi (`IN`/`OUT`) terpenuhi, serta menutup kembali secara otomatis setelah sensor ultrasonik mendeteksi pengguna telah lewat.
4. Seluruh aktivitas log transaksi dan *heartbeat* gate terkirim secara *real-time* ke broker MQTT dan dapat dipantau/dikontrol melalui dashboard Node-RED.

### 1.4 Roles and Responsibilities
| Roles | Responsibilities | Person |
|---|---|---|
| Project Lead & BLE GATT Architect | Perancangan arsitektur BLE GATT, protokol data kartu, serta koordinasi tim proyek | Pasha Ahmad Shidqi Pratama |
| FreeRTOS & Firmware Engineer | Pengembangan task FreeRTOS `gateTask`, `sensorTask`, `bleTxTask`, dan logika state machine | Danish Putra Devananda |
| Security & Integrator Specialist | Implementasi HMAC-SHA256, firmware ESP Admin, serta pengujian integrasi hardware/software | Haidar Rafif Radithya |
| IoT & Cloud Dashboard Engineer | Pengembangan integrasi MQTT, pembuatan flow Node-RED dashboard, serta monitoring sistem | Abyan Ammar Zaki |

### 1.5 Timeline and Milestones
| Tahapan | November (Minggu) | Desember (Minggu) |
|---|---|---|
| Defining Idea | III | — |
| Hardware Design | III – IV | — |
| Software Development | III – IV | I |
| Hardware and Software Integration | IV | I |
| Final Product Assembly & Testing | — | I – II |

---

## 2. Implementation

### 2.1 Hardware Design and Schematic
Perancangan hardware sistem KRA-Gate berpusat pada **ESP 1** sebagai pengendali utama gate, sedangkan **ESP 2/3** (Kartu BLE) dan **ESP 4** (Admin) bekerja *standalone* tanpa komponen tambahan selain LED indikator bawaan (`GPIO 2`).

| Komponen (ESP 1) | Pin ESP32 | Catatan |
|---|---|---|
| Servo (palang maket) | GPIO 18 | MG996R: **wajib catu 5–6 V terpisah (min. 2–3 A)**, GND disatukan dengan ESP32; jangan dari pin 5 V ESP32/USB. Detail kabel & kotak 3D: `cad/v2/README.md`. Untuk servo 360° (`SERVO_360`), palang harus tertutup saat ESP dinyalakan |
| LED merah | GPIO 25 | seri resistor ±220 Ω ke GND |
| LED hijau | GPIO 26 | seri resistor ±220 Ω ke GND |
| HC-SR04 TRIG | GPIO 27 | |
| HC-SR04 ECHO | GPIO 34 | **WAJIB pembagi tegangan**: ECHO → 1 kΩ → GPIO 34, dan GPIO 34 → 2 kΩ → GND (5 V → ±3,3 V) |
| HC-SR04 VCC / GND | 5 V / GND | |
| LCD I2C 20×4 (2004A) | SDA 21, SCL 22 | VCC 5 V, alamat `0x27` (jika kosong coba `0x3F`, ubah `LCD_ADDR`). LCD 16×2 tetap bisa: ubah `LCD_COLS`/`LCD_ROWS` |
| OLED SSD1306 (cadangan) | SDA 21, SCL 22 | alamat `0x3C`, pakai env `gate_oled` |
| Tombol ganti arah | GPIO 32 → GND | pakai pull-up internal, memakai interrupt (debounce 250 ms) |

### 2.2 Software Development

#### Struktur Proyek
```
platformio.ini            env: gate, gate_bench, gate_oled, gate_calib, card_a, card_b, admin, native
include/
  kra_protocol.h          UUID, format advertising, KraRecord (15 byte), kode hasil
  kra_decide.h            aturan keputusan (fungsi murni -> bisa dites di laptop)
  kra_auth.h              HMAC-SHA256 record kartu (mbedtls), hanya gate + admin
  kra_client.h            sisi central BLE: parse advertising, scan, GATT baca/tulis
  secrets.example.h       salin menjadi secrets.h (WiFi, MQTT, token, kunci HMAC)
src/gate/                 ESP 1 (6 task FreeRTOS)
src/card/                 ESP 2/3
src/admin/                ESP 4
test/test_decide/         unit test aturan keputusan (Unity, env native)
tools/host-sim/           simulasi state machine gate di laptop
```

#### Format Data Kartu & Keamanan
Seluruh "dompet" disimpan dalam **satu characteristic GATT** sehingga saldo dan status berubah **atomik** dalam satu kali penulisan:
```
KraRecord (15 byte, little-endian):  balance u32 | status u8 | seq u16 | mac[8]
mac = HMAC-SHA256(KRA_SECRET, tagId[4] | balance | status | seq)[0..7]
```
- Kunci `KRA_SECRET` hanya tersimpan di **gate dan admin**; kartu hanya menyimpan data di NVS. Mengubah saldo lewat aplikasi BLE pihak ketiga (mis. nRF Connect) menyebabkan MAC tidak cocok (`DENIED_BAD_RECORD`).
- MAC mengikat ID kartu sehingga record kartu A1 tidak dapat disalin ke A2.
- `seq` bertambah setiap perubahan untuk mencegah serangan *rollback/replay* (`DENIED_ROLLBACK`).
- Setiap penulisan diverifikasi ulang (write-with-response, lalu dibaca balik dan dibandingkan).

#### Arsitektur FreeRTOS pada Gate
Model aktor: antar-task berkomunikasi melalui **Queue** dan **Mutex** (`gGateQ`, `gTxQ`, `gLogQ`, `gStateMutex`, `gBleMutex`, `gI2cMutex`), serta menggunakan *software timer* (`gCloseTimer`) untuk auto-close. `gateTask` adalah satu-satunya pemilik state gate, servo, dan LED.

| Task | Core | Prioritas | Stack | Tugas |
|---|---|---|---|---|
| `gateTask` | 1 | 4 | 4096 | Pengambil keputusan, state machine, servo, LED |
| `sensorTask` | 1 | 3 | 3072 | HC-SR04 tiap 60 ms (`vTaskDelayUntil`), histeresis → ada/tidak orang |
| `bleTxTask` | 0 | 3 | 8192 | Transaksi GATT: baca → verifikasi → putuskan → tulis → verifikasi tulis |
| `bleScanTask` | 0 | 2 | 4096 | Scan terus-menerus, RSSI rata-rata per kartu |
| `mqttTask` | 0 | 1 | 6144 | WiFi, publish log/status, terima perintah petugas |
| `displayTask` | 1 | 1 | 4096 | LCD/OLED, hanya menulis saat teks berubah |

**State machine gate** (`task_gate.cpp`):  
`IDLE → TRANSACTING → OPEN_WAIT_PASS → OPEN_PASSING → OPEN_CLEARING → IDLE`, serta `DENIED` (LED merah berkedip ±2 s).

#### Pemetaan ke Modul Praktikum
| Modul | Penerapan | Lokasi kode |
|---|---|---|
| **1** — RTOS vs GPOS, ESP32 dual-core, PlatformIO | Core 0 = wireless (BLE, WiFi/MQTT), Core 1 = real-time (sensor, servo, keputusan) | `src/gate/main.cpp`, `platformio.ini` |
| **2** — Task & prioritas | 6 task dengan prioritas berbeda | `src/gate/main.cpp` |
| **3** — Queue | `gGateQ`, `gTxQ`, `gLogQ` | `gate_common.h`, `task_ble.cpp`, `task_sensor.cpp` |
| **4** — Mutex | `gStateMutex`, `gBleMutex`, `gI2cMutex` | `main.cpp`, `task_ble.cpp`, `task_display.cpp` |
| **5** — Software timer | `gCloseTimer` (one-shot) untuk auto-close setelah orang lewat | `main.cpp`, `task_gate.cpp` |
| **6** — Komunikasi antar-device | BLE advertising + scanning untuk kedekatan; BLE GATT untuk baca/tulis saldo | `kra_client.h`, `task_ble.cpp`, `src/card/main.cpp` |
| **7** — WiFi & MQTT | Log transaksi ke broker, perintah override petugas (dengan token) | `task_mqtt.cpp` |
| **9** — Node-RED | Dashboard 2.0: status real-time, statistik masuk/keluar, riwayat log, kontrol manual | *(flow Node-RED)* |

### 2.3 Hardware and Software Integration

#### Alur Satu Transaksi
1. Kartu mengiklankan paket khusus (`FF FF 'K' 'R' ver ID`) tiap 30–50 ms.
2. `bleScanTask` merata-ratakan 5 sampel RSSI; jika ≥ `RSSI_NEAR_DBM` → memicu `EV_TAG_NEAR` (satu pendekatan = satu transaksi).
3. `gateTask` mengirim permintaan ke `bleTxTask`; scan dihentikan, konek GATT, baca record, verifikasi MAC & rollback, jalankan `kraDecide()`, tulis record baru, lalu verifikasi tulis.
4. Jika `OK`, servo membuka; jika ditolak, masuk state `DENIED` dan alasan tampil di display.
5. Sensor ultrasonik menandai orang lewat → timer tutup → cek ulang sensor → palang menutup.
6. Setiap kejadian dicatat sebagai JSON ke broker MQTT.

#### MQTT dan Node-RED
Awalan topik diatur via `TOPIC_PREFIX` di `include/secrets.h`:

| Topik | Arah | Isi |
|---|---|---|
| `<prefix>/gate/log` | gate → Node-RED | `{"gate":"G1","dir":"IN","tag":"A1","result":"OK","before":50000,"after":50000,"rssi":-58}` |
| `<prefix>/gate/status` | gate → Node-RED | *heartbeat* 10 s (retained): `state`, `dir`, `presence`, `dist`, `heap`, `up`; Last Will `online:false` |
| `<prefix>/gate/cmd` | Node-RED → gate | `{"token":"…","cmd":"open"}`, `{"token":"…","cmd":"close"}`, `{"token":"…","cmd":"mode","value":"OUT"}` |
| `<prefix>/admin/log` | admin → Node-RED | `{"dev":"ADMIN","action":"ISSUE\|TOPUP\|RESET","tag":"A1","before":0,"after":50000}` |

Aturan hitung di dashboard Node-RED:
- **Masuk** = jumlah `result=OK` dengan `dir=IN`; **Keluar** = `OK` dengan `dir=OUT`.
- `NO_PASS` (gerbang dibuka tapi tak ada yang lewat) mengurangi hitungan arah yang sama.
- **Di dalam** = Masuk − Keluar − jumlah `action=RESET` dari `admin/log`.
- Timestamp ditambahkan di Node-RED saat pesan diterima.

#### Build, Upload, & Kalibrasi
1. Salin `include/secrets.example.h` → `include/secrets.h`, lalu isi WiFi, MQTT broker, `TOPIC_PREFIX`, `CMD_TOKEN`, dan `KRA_SECRET`.
2. Sesuaikan `KRA_TAGS` di `src/gate/gate_config.h` dengan ID kartu (`A1`, `A2`).
3. Upload firmware per ESP32:
   ```bash
   pio run -e card_a -t upload      # ESP 2
   pio run -e card_b -t upload      # ESP 3
   pio run -e admin  -t upload      # ESP 4
   pio run -e gate   -t upload      # ESP 1 (atau gate_oled / gate_bench untuk uji tanpa komponen)
   ```
4. Di Serial Monitor **ESP 4** (115200 baud): jalankan `issue A1 50000` dan `issue A2 4000` (tersedia juga perintah `list`, `check <ID>`, `topup <ID> <nilai>`, dan `reset <ID>`).
5. Kalibrasi ambang jarak dengan `gate_calib`: atur `RSSI_NEAR_DBM`, `PRESENCE_CM`, serta `SERVO_OPEN_US` / `SERVO_CLOSED_US` (atau `SERVO_OPEN_MOVE_MS` / `SERVO_CLOSE_MOVE_MS` untuk servo 360°) di `src/gate/gate_config.h`.

---

## 3. Testing and Evaluation

### 3.1 Testing
Pengujian firmware dilakukan pada lingkungan simulasi PC menggunakan *unit test* (**Unity framework** via `pio test -e native`) sebanyak **16 test case** untuk memverifikasi logika aturan saldo/status (`kra_decide.h`) dan simulasi *state machine* gate (`tools/host-sim/run.sh`) sebanyak **77–85 pemeriksaan skenario** (termasuk varian `gate_bench`). Integrasi bertahap juga diawali dengan mode `gate_bench` tanpa komponen fisik sebelum dirangkai ke seluruh aktuator.

### 3.2 Result
| Pemeriksaan | Cara | Hasil |
|---|---|---|
| Aturan saldo/status IN-OUT | `pio test -e native` (16 unit test: batas saldo, double tap, reset, wrap `seq`, status ilegal, siklus penuh) | **16/16 lulus (100%)** |
| State machine gate | `bash tools/host-sim/run.sh` (16 skenario, 77 pemeriksaan + 8 varian `gate_bench`) | **77/77 & 85/85 lulus (100%)** |
| Format HMAC | Perbandingan dengan implementasi Python independen (record diubah/disalin/kosong ditolak) | **Sesuai** |
| Uji hardware langsung | 16 skenario uji lapangan pada 4 × ESP32 + aktuator + Node-RED (masuk/keluar sah, double tap ditolak, saldo minimum ditolak, objek tanpa kartu, anti-modifikasi nRF Connect, reset via admin, telemetry MQTT ke Node-RED) | **Berhasil sesuai spesifikasi** |

### 3.3 Evaluation
Berdasarkan evaluasi sistem, terdapat 4 keterbatasan teknis yang teridentifikasi:
1. **Sensitivitas RSSI Bluetooth:** Sinyal RSSI peka terhadap obstruksi tubuh manusia dan orientasi antena, sehingga memerlukan kalibrasi ambang jarak `RSSI_NEAR_DBM` sesuai maket.
2. **Timeout koneksi `BLEClient`:** `BLEClient::connect()` pada ESP32 core 2.0.17 tidak memiliki parameter *timeout* bawaan, sehingga ditangani dengan batas waktu transaksi `TX_TIMEOUT_MS` (`ERR_CONNECT`).
3. **Kloning sinyal iklan statis:** Record kartu yang bersifat statis masih rentan terhadap kloning iklan BLE; pengembangan lanjutan memerlukan mekanisme *challenge-response*.
4. **Keamanan broker MQTT publik:** Penggunaan broker MQTT publik memerlukan enkripsi/TLS tambahan untuk lingkungan produksi selain proteksi `CMD_TOKEN` (disarankan Mosquitto lokal saat demo).

---

## 4. Conclusion
Proyek **Kereta Rapid Access Gate (KRA-Gate)** berhasil membuktikan bahwa teknologi kedekatan sinyal BLE (RSSI) yang dipadukan dengan arsitektur *multi-tasking* FreeRTOS pada ESP32 mampu menjadi alternatif gerbang pembayaran otomatis tanpa tap (*contactless*) yang deterministik, aman secara kriptografis (**HMAC-SHA256** dan *anti-rollback* `seq`), serta terintegrasi penuh dengan ekosistem IoT melalui **MQTT** dan **Node-RED Dashboard**.

---

## 5. References
1. Espressif Systems, *"Arduino-ESP32 Documentation,"* 2024. [Online]. Available: https://docs.espressif.com/projects/arduino-esp32/
2. Espressif Systems, *"Arduino-ESP32 BLE Library (v2.0.17),"* GitHub, 2024. [Online]. Available: https://github.com/espressif/arduino-esp32/tree/2.0.17/libraries/BLE
3. Real Time Engineers Ltd., *"FreeRTOS Kernel Documentation,"* 2024. [Online]. Available: https://www.freertos.org/
4. PlatformIO Team, *"PlatformIO Documentation,"* 2024. [Online]. Available: https://docs.platformio.org/
5. J. O'Leary, *"PubSubClient Library for Arduino,"* GitHub, 2024. [Online]. Available: https://github.com/knolleary/pubsubclient
6. B. Blanchon, *"ArduinoJson Documentation,"* 2024. [Online]. Available: https://arduinojson.org/
7. OpenJS Foundation, *"Node-RED Documentation,"* 2024. [Online]. Available: https://nodered.org/
