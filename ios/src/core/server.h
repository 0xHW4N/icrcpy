#pragma once
// Accepts one video and one control connection from the PC. Knows nothing about iOS.
#include <stdbool.h>
#include <stddef.h>

#include "iosm_protocol.h"

typedef struct {
  bool (*peer_ok)(int fd);                 // false: hang up without a word
  void (*input)(const IosmControl *);      // only between control_ready and control_closed
  void (*video_ready)(int fd);             // may write to fd until video_closed returns
  void (*video_ack)(uint8_t);
  void (*video_closed)(void);
  void (*control_ready)(void);             // a good place to send the current state
  void (*control_closed)(void);            // everything held has been released
  // The clipboard; NULL if there is none. The next message waits until these return.
  bool (*clip_set)(const char *utf8, size_t size);
  void (*clip_watch)(void);                // answer later with server_send_clip or IOSM_CLIP_NONE
} ServerCallbacks;

int server_listen(uint16_t port);          // 127.0.0.1 only; -1 on failure
void server_run(int listener, uint32_t width, uint32_t height, const ServerCallbacks *);  // never returns
void server_send_event(uint32_t type, uint32_t value);  // does nothing without a control connection
void server_send_clip(const char *utf8, size_t size);    // at most IOSM_MAX_CLIP; likewise
bool server_write(int fd, const void *data, size_t size);