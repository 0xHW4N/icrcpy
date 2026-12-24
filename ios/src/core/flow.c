#include "flow.h"

#include "iosm_protocol.h"

void flow_reset(Flow *f) { *f = (Flow){.need_key = true}; }

bool flow_should_capture(Flow *f, long dirty, bool *key) {
  if (f->inflight >= FLOW_WINDOW) return false;
  if (dirty == f->last_dirty && !f->need_key && !f->resend) return false;
  *key = f->need_key;
  f->need_key = f->resend = false;
  f->last_dirty = dirty;
  f->inflight++;
  return true;
}

void flow_ack(Flow *f, uint8_t ack) {
  if (f->inflight > 0) f->inflight--;
  if (ack == IOSM_ACK_NEED_KEY) f->need_key = true;
}

void flow_dropped(Flow *f, bool was_key) {
  if (f->inflight > 0) f->inflight--;
  f->resend = true;
  if (was_key) f->need_key = true;
}