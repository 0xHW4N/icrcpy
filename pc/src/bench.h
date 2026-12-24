#pragma once
// Repeatable latency measurement: goes Home, then swipes the home screen left and right.
#include <cstdint>
#include <optional>

#include "input_mapper.h"
#include "session.h"

class Bench {
 public:
  Bench(int swipes, int minutes) : swipes_(swipes), minutes_(minutes) {}
  // Call often while the picture is live; the first call starts the run.
  void tick(uint64_t now_us, InputMapper& mapper, Rect picture, InputMapper::Out& out);
  bool finished(uint64_t now_us) const;

 private:
  int swipes_, minutes_;
  std::optional<uint64_t> began_;
  int home_ = 0;  // 0 not pressed, 1 held, 2 done
  int swipe_ = 0, step_ = 0;
};

// Time from sending a touch until the picture that answers it is on screen.
class TouchMeter {
 public:
  void on_touch(TouchTimes t) { waiting_ = t; }
  std::optional<uint64_t> on_frame(uint64_t start_us /*phone clock*/, uint64_t shown_us);

 private:
  std::optional<TouchTimes> waiting_;
  uint64_t last_start_us_ = 0;
};
