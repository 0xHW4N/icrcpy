#pragma once
// Remembers what the PC holds down, so that a lost connection never leaves a key or finger stuck.
#include <stdbool.h>

#include "iosm_protocol.h"

#define HELD_KEYS 32
#define HELD_MAX (HELD_KEYS + 1)
typedef struct {
  uint64_t keys[HELD_KEYS];
  int key_count;
  bool touching;
  float x, y;
} Held;

// false: do not pass this message on. Moves positions onto the screen.
bool held_apply(Held *h, IosmControl *c);
// Writes the messages that let go of everything and returns how many. HELD_MAX always suffices.
int held_release(Held *h, IosmControl *out, int cap);