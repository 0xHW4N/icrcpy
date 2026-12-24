#pragma once
#include <stdint.h>

// Clockwise degrees that turn the portrait picture upright, from a UIInterfaceOrientation value.
static inline uint32_t rotation_from_orientation(int ui_orientation) {
  switch (ui_orientation) {
    case 2: return 180;
    case 3: return 270;
    case 4: return 90;
    default: return 0;
  }
}