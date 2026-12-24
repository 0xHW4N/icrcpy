#pragma once
#include <stdbool.h>
#include <stdint.h>

// Sends the screen to one PC at a time. Idle, and without its buffers, when nobody watches.
bool capture_init(uint32_t width, uint32_t height, double scale, double megabits);  // once, on the main thread
// These three come from the video connection's thread.
void capture_start(int fd);
void capture_ack(uint8_t ack);
void capture_stop(void);  // fd is no longer used when this returns
void capture_request_key(void);  // main thread