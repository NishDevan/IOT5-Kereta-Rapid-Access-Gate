// Saldo dipotong hanya saat OUT
// Perubahan menaikkan seq, caller mengisi MAC dengan kraSign
#pragma once
#include "kra_protocol.h"

struct KraDecision {
  KraResult result;
  KraRecord next;  // Record baru jika result == KRA_OK
};

inline KraDecision kraDecide(KraDir dir, const KraRecord& cur,
                             uint32_t minBalance, uint32_t fare) {
  KraDecision d;
  d.result = KRA_OK;
  d.next = cur;

  if (dir == KRA_DIR_IN) {
    if (cur.status != KRA_STATUS_OUTSIDE) { d.result = KRA_DENIED_ALREADY_INSIDE; return d; }
    if (cur.balance < minBalance)         { d.result = KRA_DENIED_SALDO_MIN;      return d; }
    d.next.status = KRA_STATUS_INSIDE;
    d.next.seq    = (uint16_t)(cur.seq + 1);
  } else {
    if (cur.status != KRA_STATUS_INSIDE)  { d.result = KRA_DENIED_NOT_ENTERED;    return d; }
    if (cur.balance < fare)               { d.result = KRA_DENIED_SALDO_MIN;      return d; }
    d.next.balance = cur.balance - fare;
    d.next.status  = KRA_STATUS_OUTSIDE;
    d.next.seq     = (uint16_t)(cur.seq + 1);
  }
  return d;
}
