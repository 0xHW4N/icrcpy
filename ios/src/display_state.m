#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <notify.h>

#include "display_state.h"
#include "iosm_protocol.h"
#include "log.h"
#include "rotation.h"
#include "server.h"

// From Apple's private FrontBoardServices framework.
@interface FBSOrientationUpdate : NSObject
- (NSInteger)orientation;
@end
@interface FBSOrientationObserver : NSObject
- (NSInteger)activeInterfaceOrientation;
- (void)setHandler:(void (^)(FBSOrientationUpdate *))handler;
@end

// Main thread only. All events are sent from there too, so the PC always gets the newest value last.
static uint32_t rotation, screen_on = 1;
static FBSOrientationObserver *observer;

static void watch_rotation(void) {
  dlopen("/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices", RTLD_NOW);
  observer = [NSClassFromString(@"FBSOrientationObserver") new];
  if (![observer respondsToSelector:@selector(activeInterfaceOrientation)] || ![observer respondsToSelector:@selector(setHandler:)]) {
    LOG("rotation: not available, the picture stays upright");
    observer = nil;
    return;
  }
  rotation = rotation_from_orientation((int)[observer activeInterfaceOrientation]);
  [observer setHandler:^(FBSOrientationUpdate *update) {
    const uint32_t now = rotation_from_orientation((int)[update orientation]);
    dispatch_async(dispatch_get_main_queue(), ^{
      if (now == rotation) return;
      rotation = now;
      server_send_event(IOSM_ORIENTATION, now);
    });
  }];
}

static void watch_screen(void (*screen_turned_on)(void)) {
  static int token;
  const uint32_t error = notify_register_dispatch(
      "com.apple.springboard.hasBlankedScreen", &token, dispatch_get_main_queue(), ^(int t) {
        uint64_t blanked = 0;
        if (notify_get_state(t, &blanked) || screen_on == !blanked) return;
        screen_on = !blanked;
        server_send_event(IOSM_SCREEN, screen_on);
        if (screen_on) screen_turned_on();
      });
  uint64_t blanked = 0;
  if (error || notify_get_state(token, &blanked)) LOG("screen: cannot tell whether it is on");
  else screen_on = !blanked;
}

void display_state_init(void (*screen_turned_on)(void)) {
  watch_rotation();
  watch_screen(screen_turned_on);
}

void display_state_send(void) {
  dispatch_async(dispatch_get_main_queue(), ^{
    server_send_event(IOSM_ORIENTATION, rotation);
    server_send_event(IOSM_SCREEN, screen_on);
  });
}