#include "annexb.h"

#include <string.h>

static size_t length_at(const uint8_t *p) {
  return (size_t)p[0] << 24 | (size_t)p[1] << 16 | (size_t)p[2] << 8 | p[3];
}

size_t annexb_size(const uint8_t *avcc, size_t n) {
  for (size_t at = 0; at < n;) {
    if (n - at < 4) return 0;
    const size_t unit = length_at(avcc + at);
    if (unit == 0 || unit > n - at - 4) return 0;
    at += 4 + unit;
  }
  return n;  // a start code is as long as the length it replaces
}

size_t annexb_write(const uint8_t *avcc, size_t n, uint8_t *out) {
  static const uint8_t start_code[4] = {0, 0, 0, 1};
  if (!annexb_size(avcc, n)) return 0;
  for (size_t at = 0; at < n;) {
    const size_t unit = length_at(avcc + at);
    memcpy(out + at, start_code, 4);
    memcpy(out + at + 4, avcc + at + 4, unit);
    at += 4 + unit;
  }
  return n;
}