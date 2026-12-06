// Salin sebagai include/secrets.h dan isi nilainya; jangan commit file tersebut
#pragma once

// Kredensial WiFi
#define WIFI_SSID     "isi-nama-wifi"
#define WIFI_PASS     "isi-password-wifi"

// Alamat broker MQTT
#define MQTT_HOST     "192.168.1.10"
#define MQTT_PORT     1883

// Gunakan prefix unik untuk topik MQTT kelompok
#define TOPIC_PREFIX  "iotXX/kra"

// Token wajib pada setiap perintah /gate/cmd
#define CMD_TOKEN     "ganti-token-ini"

// Kunci HMAC kartu; harus sama di gate dan admin (minimal 16 karakter)
#define KRA_SECRET    "ganti-kunci-rahasia-ini-16+"
