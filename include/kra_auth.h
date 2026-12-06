// MAC record kartu: HMAC-SHA256 8 byte
// Key hanya ada di gate/admin
#pragma once
#include <Arduino.h>
#include "mbedtls/md.h"
#include "kra_protocol.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Salin include/secrets.example.h menjadi include/secrets.h lalu isi nilainya."
#endif

// KRA_HMAC=0 untuk uji bench
#ifndef KRA_HMAC
#define KRA_HMAC 1
#endif

inline void kraMac(const char* tagId, const KraRecord& r, uint8_t out[8]) {
  uint8_t msg[KRA_TAG_LEN + 4 + 1 + 2];
  kraPackTag(tagId, msg);
  int p = KRA_TAG_LEN;
  msg[p++] = (uint8_t)(r.balance);
  msg[p++] = (uint8_t)(r.balance >> 8);
  msg[p++] = (uint8_t)(r.balance >> 16);
  msg[p++] = (uint8_t)(r.balance >> 24);
  msg[p++] = r.status;
  msg[p++] = (uint8_t)(r.seq);
  msg[p++] = (uint8_t)(r.seq >> 8);

  uint8_t full[32];
  mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
                  (const unsigned char*)KRA_SECRET, strlen(KRA_SECRET),
                  msg, (size_t)p, full);
  memcpy(out, full, 8);
}

inline void kraSign(const char* tagId, KraRecord& r) { kraMac(tagId, r, r.mac); }

inline bool kraVerify(const char* tagId, const KraRecord& r) {
  uint8_t m[8];
  kraMac(tagId, r, m);
  uint8_t diff = 0;  // Perbandingan waktu-konstan.
  for (int i = 0; i < 8; i++) diff |= (uint8_t)(m[i] ^ r.mac[i]);
  return diff == 0;
}
