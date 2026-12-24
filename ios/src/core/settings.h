#pragma once
#include <stdint.h>

static inline double setting_or(double value, double lowest, double highest, double fallback) {
  return value >= lowest && value <= highest ? value : fallback;  // NaN also falls back
}
// Width or height of the video for a screen of this many pixels. H.264 needs even sizes.
static inline int encoded_length(uint32_t pixels, double scale) { return (int)(pixels * scale) & ~1; }