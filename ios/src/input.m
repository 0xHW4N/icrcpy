#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <mach/mach_time.h>

#include "input.h"
#include "key_report.h"
#include "log.h"

// Private IOKit functions, looked up at run time.
static CFTypeRef (*client_create)(CFAllocatorRef);
static void (*client_dispatch)(CFTypeRef, CFTypeRef);
static void (*event_set_sender)(CFTypeRef, uint64_t);
static void (*event_set_int)(CFTypeRef, uint32_t, CFIndex);
static void (*event_set_float)(CFTypeRef, uint32_t, double);
static void (*event_append)(CFTypeRef, CFTypeRef, uint32_t);
static CFTypeRef (*digitizer_event)(CFAllocatorRef, uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                    double, double, double, double, double, Boolean, Boolean, uint32_t);
static CFTypeRef (*finger_event)(CFAllocatorRef, uint64_t, uint32_t, uint32_t, uint32_t,
                                 double, double, double, double, double, Boolean, Boolean, uint32_t);
static CFTypeRef (*keyboard_event)(CFAllocatorRef, uint64_t, uint32_t, uint32_t, Boolean, uint32_t);
static CFTypeRef (*device_create)(CFAllocatorRef, CFDictionaryRef);
static int (*device_report)(CFTypeRef, const uint8_t *, CFIndex);

static CFTypeRef client, keyboard;
static KeyReport report;

bool input_init(void) {
  void *iokit = dlopen("/System/Library/Frameworks/IOKit.framework/IOKit", RTLD_NOW);
  const struct { void *slot; const char *name; } needed[] = {
      {&client_create, "IOHIDEventSystemClientCreate"},
      {&client_dispatch, "IOHIDEventSystemClientDispatchEvent"},
      {&event_set_sender, "IOHIDEventSetSenderID"},
      {&event_set_int, "IOHIDEventSetIntegerValue"},
      {&event_set_float, "IOHIDEventSetFloatValue"},
      {&event_append, "IOHIDEventAppendEvent"},
      {&digitizer_event, "IOHIDEventCreateDigitizerEvent"},
      {&finger_event, "IOHIDEventCreateDigitizerFingerEvent"},
      {&keyboard_event, "IOHIDEventCreateKeyboardEvent"},
      {&device_create, "IOHIDUserDeviceCreate"},
      {&device_report, "IOHIDUserDeviceHandleReport"},
  };
  for (size_t i = 0; i < sizeof needed / sizeof needed[0]; i++) {
    void *f = iokit ? dlsym(iokit, needed[i].name) : NULL;
    if (!f) {
      LOG("input: %s is missing", needed[i].name);
      return false;
    }
    memcpy(needed[i].slot, &f, sizeof f);
  }
  client = client_create(kCFAllocatorDefault);
  if (!client) LOG("input: no event client");
  return client != NULL;
}

static void dispatch(CFTypeRef event) {
  if (!event) return;
  event_set_sender(event, 0x8000000817319371ULL);
  client_dispatch(client, event);
  CFRelease(event);
}

static void send_touch(uint32_t type, double x, double y) {
  // Mask bits: touch 0x2, position 0x4, identity 0x20, attribute 0x40.
  const uint32_t mask = type == IOSM_TOUCH_MOVE ? (0x4 | 0x40) : (0x2 | 0x20);
  const Boolean on = type != IOSM_TOUCH_UP;
  const uint64_t now = mach_absolute_time();
  CFTypeRef hand = digitizer_event(NULL, now, 3 /*hand*/, 0, 0, mask, 0, 0, 0, 0, 0, 0, on, on, 0);
  CFTypeRef finger = finger_event(NULL, now, 2, 2, mask, x, y, 0, 0, 90, on, on, 0);
  if (hand && finger) {
    event_set_int(hand, 0x4 /*built in*/, 1);
    event_set_int(hand, 0xB0019 /*display integrated*/, 1);
    event_set_float(finger, 0xB0014 /*major radius*/, on ? 5 : 0);
    event_set_float(finger, 0xB0015 /*minor radius*/, on ? 5 : 0);
    event_append(hand, finger, 0);
    dispatch(CFRetain(hand));
  }
  if (finger) CFRelease(finger);
  if (hand) CFRelease(hand);
}

// iOS composes Hangul only for a keyboard it believes to be plugged in, not for bare key events.
void input_open(void) {
  static const uint8_t descriptor[] = {
      0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,                          // keyboard
      0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,  // 8 modifier bits
      0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
      0x95, 0x01, 0x75, 0x08, 0x81, 0x01,                          // reserved byte
      0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xFF, 0x00,        // 6 keys
      0x05, 0x07, 0x19, 0x00, 0x2A, 0xFF, 0x00, 0x81, 0x00, 0xC0};
  NSDictionary *properties = @{
    @"ReportDescriptor" : [NSData dataWithBytes:descriptor length:sizeof descriptor],
    @"VendorID" : @0x1209, @"ProductID" : @0x0001, @"Product" : @"icrcpy keyboard", @"Transport" : @"USB",
    @"PrimaryUsagePage" : @1, @"PrimaryUsage" : @6, @"CountryCode" : @0
  };
  report = (KeyReport){{0}};
  keyboard = device_create(NULL, (__bridge CFDictionaryRef)properties);
  if (!keyboard) LOG("input: no virtual keyboard, Hangul will not work");
}

void input_close(void) {
  if (keyboard) CFRelease(keyboard);
  keyboard = NULL;
}

void input_send(const IosmControl *c) {
  if (c->type == IOSM_TOUCH_DOWN || c->type == IOSM_TOUCH_MOVE || c->type == IOSM_TOUCH_UP) {
    send_touch(c->type, c->v.xy[0], c->v.xy[1]);
    return;
  }
  const uint32_t page = c->v.key[0], usage = c->v.key[1];
  const bool down = c->type == IOSM_KEY_DOWN;
  if (page == 0x07 && keyboard) {
    if (!key_report_set(&report, usage, down)) return;
    const int error = device_report(keyboard, report.bytes, sizeof report.bytes);
    if (error) LOG("input: keyboard report failed (%x)", error);
  } else {
    dispatch(keyboard_event(NULL, mach_absolute_time(), page, usage, down, 0));
  }
}