#include "handshake.h"

#include <string.h>

uint32_t iosm_check_hello(const IosmHello *h, bool video_busy, bool control_busy, bool *valid) {
  *valid = !memcmp(h->magic, IOSM_MAGIC, 4) && (h->kind == IOSM_VIDEO || h->kind == IOSM_CONTROL);
  if (h->version != IOSM_VERSION) return IOSM_BAD_VERSION;
  return (h->kind == IOSM_VIDEO ? video_busy : control_busy) ? IOSM_BUSY : IOSM_OK;
}