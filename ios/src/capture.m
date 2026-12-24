#import <CoreVideo/CoreVideo.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurfaceRef.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <sys/socket.h>

#include "capture.h"
#import "encoder.h"
#include "flow.h"
#include "iosm_protocol.h"
#include "log.h"
#include "phone_clock.h"
#include "server.h"
#include "settings.h"

enum { PICTURES = 2 * FLOW_WINDOW };  // more than can be on the way, so none is overwritten while in use

static void (*render_display)(uint32_t, CFStringRef, IOSurfaceRef, int, int);
static CFIndex (*dirty_count)(void *);
static uint32_t screen_width, screen_height;
static double video_scale, video_megabits;
static dispatch_queue_t send_queue;

// Everything below is used on the main thread only.
static int video_fd = -1;
static Flow flow;
static Encoder *encoder;
static CADisplayLink *display_link;
static CVPixelBufferRef pictures[PICTURES];
static int next_picture;

static CVPixelBufferRef create_picture(void) {
  const size_t row = IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, screen_width * 4);
  IOSurfaceRef surface = IOSurfaceCreate((__bridge CFDictionaryRef)@{
    (id)kIOSurfaceWidth : @(screen_width),
    (id)kIOSurfaceHeight : @(screen_height),
    (id)kIOSurfaceBytesPerElement : @4,
    (id)kIOSurfaceBytesPerRow : @(row),
    (id)kIOSurfaceAllocSize : @(row * screen_height),
    (id)kIOSurfacePixelFormat : @(kCVPixelFormatType_32BGRA)
  });
  CVPixelBufferRef picture = NULL;
  if (surface) {
    CVPixelBufferCreateWithIOSurface(NULL, surface, NULL, &picture);
    CFRelease(surface);
  }
  return picture;
}

static void send_picture(int fd, NSMutableData *packet, IosmFrame header) {
  memcpy(packet.mutableBytes, &header, sizeof header);
  dispatch_async(send_queue, ^{
    // A failed connection is noticed by the thread that reads the acknowledgements.
    if (!server_write(fd, packet.bytes, packet.length)) shutdown(fd, SHUT_RDWR);
  });
}

@interface ScreenWatcher : NSObject
@end
@implementation ScreenWatcher
- (void)tick:(CADisplayLink *)link {
  (void)link;
  bool key;
  if (!flow_should_capture(&flow, dirty_count(NULL), &key)) return;
  CVPixelBufferRef picture = pictures[next_picture];
  next_picture = (next_picture + 1) % PICTURES;
  const uint64_t start = phone_us();
  render_display(0, CFSTR("LCD"), CVPixelBufferGetIOSurface(picture), 0, 0);
  const uint64_t captured = phone_us();
  const int fd = video_fd;
  [encoder encode:picture key:key done:^(NSMutableData *packet, BOOL is_key) {
    if (!packet) {
      dispatch_async(dispatch_get_main_queue(), ^{ flow_dropped(&flow, is_key); });
      return;
    }
    send_picture(fd, packet, (IosmFrame){.size = (uint32_t)(packet.length - sizeof(IosmFrame)),
                                         .capture_us = (uint32_t)(captured - start),
                                         .encode_us = (uint32_t)(phone_us() - captured),
                                         .key = is_key,
                                         .start_us = start});
  }];
}
@end

bool capture_init(uint32_t width, uint32_t height, double scale, double megabits) {
  render_display = dlsym(RTLD_DEFAULT, "CARenderServerRenderDisplay");
  dirty_count = dlsym(RTLD_DEFAULT, "CARenderServerGetDirtyFrameCount");
  if (!render_display || !dirty_count) {
    LOG("capture: this iOS lacks the screen functions");
    return false;
  }
  screen_width = width;
  screen_height = height;
  video_scale = scale;
  video_megabits = megabits;
  send_queue = dispatch_queue_create(
      "com.icrcpy.send", dispatch_queue_attr_make_with_qos_class(NULL, QOS_CLASS_USER_INTERACTIVE, 0));
  return true;
}

static void release_everything(void) {
  [display_link invalidate];
  display_link = nil;
  [encoder finish];
  encoder = nil;
  for (int i = 0; i < PICTURES; i++) {
    if (pictures[i]) CFRelease(pictures[i]);
    pictures[i] = NULL;
  }
  video_fd = -1;
}

static bool prepare(int fd) {
  video_fd = fd;
  flow_reset(&flow);
  next_picture = 0;
  for (int i = 0; i < PICTURES; i++)
    if (!(pictures[i] = create_picture())) return false;
  encoder = [[Encoder alloc] initWithWidth:encoded_length(screen_width, video_scale)
                                    height:encoded_length(screen_height, video_scale)
                                  megabits:video_megabits
                                  headroom:sizeof(IosmFrame)];
  if (!encoder) return false;
  display_link = [CADisplayLink displayLinkWithTarget:[ScreenWatcher new] selector:@selector(tick:)];
  display_link.preferredFramesPerSecond = 60;
  [display_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
  return display_link != nil;
}

// One connection's calls all come from one thread, and the next connection is accepted only after
// capture_stop. So the main queue sees them in order and nothing old can reach a new connection.
void capture_start(int fd) {
  dispatch_async(dispatch_get_main_queue(), ^{
    if (prepare(fd)) return;
    LOG("capture: could not start");
    release_everything();
    shutdown(fd, SHUT_RDWR);
  });
}
void capture_ack(uint8_t ack) {
  dispatch_async(dispatch_get_main_queue(), ^{ flow_ack(&flow, ack); });
}
void capture_stop(void) {
  dispatch_sync(dispatch_get_main_queue(), ^{ release_everything(); });
  dispatch_sync(send_queue, ^{});  // pictures still waiting to be written use the connection
}
void capture_request_key(void) { flow.need_key = true; }