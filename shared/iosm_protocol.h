// Wire format shared by the iPhone daemon and the PC program. Little endian.
#ifndef IOSM_PROTOCOL_H
#define IOSM_PROTOCOL_H
#include <stdint.h>

#define IOSM_MAGIC "IOSM"
#define IOSM_PORT 27183
#define IOSM_VERSION 2u
#define IOSM_MAX_FRAME (16u * 1024 * 1024)
#define IOSM_MAX_CLIP (1024u * 1024)  // bytes of UTF-8

enum { IOSM_VIDEO = 1, IOSM_CONTROL = 2 };                  // IosmHello.kind
enum { IOSM_OK = 0, IOSM_BAD_VERSION = 1, IOSM_BUSY = 2 };  // IosmWelcome.result
enum { IOSM_ACK_OK = 1, IOSM_ACK_NEED_KEY = 2 };            // one byte per received frame, PC -> iPhone
enum { IOSM_TOUCH_DOWN = 1, IOSM_TOUCH_MOVE, IOSM_TOUCH_UP, IOSM_KEY_DOWN, IOSM_KEY_UP, IOSM_PING,
       IOSM_CLIP_SET,      // key[0] bytes of UTF-8 follow; answered by CLIP_SET_DONE
       IOSM_CLIP_WATCH };  // answered by CLIP_TEXT if the clipboard changes within a second, else CLIP_NONE
enum { IOSM_TOUCH_ACK = 1, IOSM_PONG, IOSM_ORIENTATION, IOSM_SCREEN, IOSM_CLIP_SET_DONE, IOSM_CLIP_TEXT, IOSM_CLIP_NONE };
enum { IOSM_CLIP_UNCHANGED = 0, IOSM_CLIP_NO_TEXT = 1, IOSM_CLIP_TOO_LARGE = 2 };  // IosmEvent.value of CLIP_NONE

#pragma pack(push, 1)
typedef struct { char magic[4]; uint32_t version, kind; } IosmHello;
typedef struct { char magic[4]; uint32_t version, result, width, height; } IosmWelcome;
typedef struct { uint32_t size, capture_us, encode_us, key; uint64_t start_us; } IosmFrame;
typedef struct {
  uint32_t type, seq;
  union { float xy[2]; uint32_t key[2]; } v;  // xy: 0..1 on the portrait screen; key: HID page, usage
} IosmControl;
// value: seq for TOUCH_ACK and PONG; for ORIENTATION the clockwise degrees that turn the
// portrait picture upright; for SCREEN 0 = off, 1 = on;
// for CLIP_SET_DONE 1 = done, 0 = failed; for CLIP_TEXT the number of UTF-8 bytes that follow.
typedef struct { uint32_t type, value; uint64_t phone_us; } IosmEvent;
#pragma pack(pop)

#endif
