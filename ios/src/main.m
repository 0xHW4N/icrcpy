#import <Foundation/Foundation.h>
#import <QuartzCore/QuartzCore.h>
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "capture.h"
#include "clipboard.h"
#include "display_state.h"
#include "input.h"
#include "log.h"
#include "peer.h"
#include "server.h"
#include "settings.h"

extern int memorystatus_control(uint32_t command, int32_t pid, uint32_t flags, void *buffer, size_t size);

@interface CADisplay : NSObject
+ (instancetype)mainDisplay;
- (CGRect)bounds;
@end

static double setting(NSDictionary *file, NSString *name, double lowest, double highest, double fallback) {
  NSNumber *value = file[name];
  if (![value isKindOfClass:NSNumber.class]) return fallback;
  return setting_or(value.doubleValue, lowest, highest, fallback);
}

static void control_ready(void) {
  input_open();
  display_state_send();
}

static void control_closed(void) {
  clipboard_stop();
  input_close();
}

int main(void) {
  @autoreleasepool {
    signal(SIGPIPE, SIG_IGN);
    struct stat log_file;  // launchd keeps appending to it
    if (!fstat(STDERR_FILENO, &log_file) && S_ISREG(log_file.st_mode) && log_file.st_size > 1 << 20) ftruncate(STDERR_FILENO, 0);
    // iOS allows an unknown daemon only a few MB and kills it above that; the screen buffers need more.
    if (memorystatus_control(6 /*set task limit*/, getpid(), 256 /*MB*/, NULL, 0))
      LOG("memory limit not raised (%s)", strerror(errno));
    const CGRect screen = [[NSClassFromString(@"CADisplay") mainDisplay] bounds];
    if (screen.size.width < 1 || screen.size.height < 1) {
      LOG("no display");
      return 1;
    }
    const uint32_t width = (uint32_t)screen.size.width, height = (uint32_t)screen.size.height;
    NSDictionary *file = [NSDictionary dictionaryWithContentsOfFile:@"/var/jb/etc/icrcpy.plist"];
    const double megabits = setting(file, @"BitrateMbps", 1, 50, 12), scale = setting(file, @"Scale", 0.25, 1, 1);
    if (!input_init() || !capture_init(width, height, scale, megabits)) return 1;
    display_state_init(capture_request_key);
    const int listener = server_listen(IOSM_PORT);
    if (listener < 0) {
      LOG("port %d: %s", IOSM_PORT, strerror(errno));
      return 1;
    }
    LOG("ready: %ux%u, scale %.2f, %.0f Mbps", width, height, scale, megabits);
    [NSThread detachNewThreadWithBlock:^{
      const ServerCallbacks callbacks = {.peer_ok = peer_is_usb, .input = input_send,
                                         .video_ready = capture_start, .video_ack = capture_ack, .video_closed = capture_stop,
                                         .control_ready = control_ready, .control_closed = control_closed,
                                         .clip_set = clipboard_set, .clip_watch = clipboard_watch};
      server_run(listener, width, height, &callbacks);
    }];
    NSRunLoop *loop = NSRunLoop.mainRunLoop;
    [loop addPort:[NSPort port] forMode:NSDefaultRunLoopMode];  // keeps the loop alive
    [loop run];
  }
  return 0;
}