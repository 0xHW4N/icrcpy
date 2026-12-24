#pragma once
#include <stdint.h>
#include <time.h>

// The one clock used for every time sent to the PC.
static inline uint64_t phone_us(void) {
  struct timespec t;
#ifdef __APPLE__
  clock_gettime(CLOCK_UPTIME_RAW, &t);
#else
  clock_gettime(CLOCK_MONOTONIC, &t);
#endif
  return (uint64_t)t.tv_sec * 1000000 + (uint64_t)t.tv_nsec / 1000;
}