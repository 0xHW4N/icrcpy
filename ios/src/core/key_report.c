#include "key_report.h"

bool key_report_set(KeyReport *r, uint32_t usage, bool down) {
  if (usage == 0 || usage > 0xFF) return false;
  if (usage >= 0xE0 && usage <= 0xE7) {
    const uint8_t bit = (uint8_t)(1u << (usage - 0xE0)), before = r->bytes[0];
    r->bytes[0] = down ? before | bit : before & (uint8_t)~bit;
    return r->bytes[0] != before;
  }
  int slot = -1;
  for (int i = 7; i >= 2; i--) {
    if (r->bytes[i] == usage) {
      if (!down) r->bytes[i] = 0;
      return !down;
    }
    if (!r->bytes[i]) slot = i;
  }
  if (!down || slot < 0) return false;
  r->bytes[slot] = (uint8_t)usage;
  return true;
}