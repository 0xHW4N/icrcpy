#include "pcblist.h"

#include <arpa/inet.h>
#include <string.h>

// Record kinds and field offsets from Apple's published xnu headers (in_pcb.h, socketvar.h).
enum { KIND_SOCKET = 0x01, KIND_PCB = 0x10 };
enum { PCB_FOREIGN_PORT = 16, PCB_LOCAL_PORT = 18, PCB_NEEDED = 20 };
enum { SO_TYPE_AT = 16, SO_PROTOCOL_AT = 36, SO_UID_AT = 64, SO_LAST_PID_AT = 68, SO_EFFECTIVE_PID_AT = 72, SO_NEEDED = 76 };

static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

static bool kernel_owned(const uint8_t *so) {
  // Type and protocol prove that the record is filled in: a closed socket is all zeros.
  return u16(so + SO_TYPE_AT) == 1 /*stream*/ && u32(so + SO_PROTOCOL_AT) == 6 /*TCP*/ &&
         u32(so + SO_UID_AT) == 0 && u32(so + SO_LAST_PID_AT) == 0 && u32(so + SO_EFFECTIVE_PID_AT) == 0;
}

bool pcblist_peer_is_kernel(const uint8_t *list, size_t size, uint16_t peer_port, uint16_t my_port) {
  if (size < 4) return false;
  bool match = false, kernel = false;
  size_t at = u32(list);  // skip the list header
  while (at <= size && size - at >= 8) {
    const uint8_t *r = list + at;
    const uint32_t len = u32(r), kind = u32(r + 4);
    if (len < 8 || len > size - at) break;
    if (kind == KIND_PCB) {
      match = len >= PCB_NEEDED && ntohs(u16(r + PCB_LOCAL_PORT)) == peer_port &&
              ntohs(u16(r + PCB_FOREIGN_PORT)) == my_port;
    } else if (kind == KIND_SOCKET && match) {
      if (len < SO_NEEDED || !kernel_owned(r)) return false;
      kernel = true;
      match = false;
    }
    at += ((size_t)len + 7) & ~(size_t)7;
  }
  return kernel;
}