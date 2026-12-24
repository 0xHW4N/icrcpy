#import <UIKit/UIKit.h>

#include "clipboard.h"
#include "iosm_protocol.h"
#include "server.h"

enum { STEP_MS = 20, WATCH_MS = 1000 };

// Everything below is used on this queue only.
static dispatch_queue_t queue(void) {
  static dispatch_queue_t q;
  static dispatch_once_t once;
  dispatch_once(&once, ^{
    q = dispatch_queue_create("com.icrcpy.clipboard", dispatch_queue_attr_make_with_qos_class(NULL, QOS_CLASS_USER_INITIATED, 0));
  });
  return q;
}
static dispatch_source_t timer;  // while a watch is on
static NSInteger count_before;
static int steps;

static void end_watch(void) {
  if (timer) dispatch_source_cancel(timer);
  timer = nil;
}

static void send_text(void) {
  NSData *text = [UIPasteboard.generalPasteboard.string dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:YES];
  if (!text.length) server_send_event(IOSM_CLIP_NONE, IOSM_CLIP_NO_TEXT);
  else if (text.length > IOSM_MAX_CLIP) server_send_event(IOSM_CLIP_NONE, IOSM_CLIP_TOO_LARGE);
  else server_send_clip(text.bytes, text.length);
}

// Answers and ends the watch if the clipboard has changed.
static void look(void) {
  if (!timer || UIPasteboard.generalPasteboard.changeCount == count_before) return;
  end_watch();
  send_text();
}
static void give_up(void) {
  if (!timer) return;
  end_watch();
  server_send_event(IOSM_CLIP_NONE, IOSM_CLIP_UNCHANGED);
}

bool clipboard_set(const char *utf8, size_t size) {
  __block bool done = false;
  dispatch_sync(queue(), ^{
    @autoreleasepool {
      look();     // what was copied just before still counts,
      give_up();  // but the text from the PC must not be sent back
      NSString *text = [[NSString alloc] initWithBytes:utf8 length:size encoding:NSUTF8StringEncoding];
      if (!text) return;
      UIPasteboard *board = UIPasteboard.generalPasteboard;
      const NSInteger before = board.changeCount;
      board.string = text;
      done = board.changeCount != before;
    }
  });
  return done;
}

void clipboard_watch(void) {
  dispatch_sync(queue(), ^{
    @autoreleasepool {
      end_watch();
      count_before = UIPasteboard.generalPasteboard.changeCount;
      steps = 0;
      timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, queue());
      dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, STEP_MS * NSEC_PER_MSEC), STEP_MS * NSEC_PER_MSEC, NSEC_PER_MSEC);
      dispatch_source_set_event_handler(timer, ^{
        @autoreleasepool {
          look();
          if (++steps >= WATCH_MS / STEP_MS) give_up();
        }
      });
      dispatch_resume(timer);
    }
  });
}

void clipboard_stop(void) {
  dispatch_sync(queue(), ^{ end_watch(); });
}
