#pragma once
// Decides which pictures are worth sending, so that nothing ever queues up on the way to the PC.
#include <stdbool.h>
#include <stdint.h>

#define FLOW_WINDOW 3  // pictures sent but not yet acknowledged

typedef struct {
  int inflight;
  bool need_key;    // the next picture must not depend on earlier ones
  bool resend;      // a picture was lost: send the screen even if it has not changed
  long last_dirty;  // the system's change counter at the last capture
} Flow;

void flow_reset(Flow *f);                                // new connection
bool flow_should_capture(Flow *f, long dirty, bool *key);  // true: capture now, it is counted as sent
void flow_ack(Flow *f, uint8_t ack);
void flow_dropped(Flow *f, bool was_key);                // captured, but never reached the PC