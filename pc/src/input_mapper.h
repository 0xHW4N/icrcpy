#pragma once
// Turns mouse and keyboard events into messages for the iPhone. Knows nothing about SDL or time.
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <vector>

#include "geometry.h"
#include "iosm_protocol.h"
#include "settings.h"

enum class Action { None, ToggleFullscreen, Screenshot, Copy, Paste };

// A button of the phone itself: Home, lock or volume.
IosmControl phone_button(bool down, uint32_t usage);

class InputMapper {
 public:
  using Out = std::vector<IosmControl>;

  void set_layout(Rect picture, int rotation, Out& out);
  void set_right_button(RightButton b) { right_button_ = b; }
  Action mouse_button(int button, bool down, Point p, Out& out);  // 1 = left, 3 = right
  void home_button(bool down, Out& out);                        // the one in the bar
  void mouse_move(Point p, Out& out);
  void wheel(float dx, float dy, bool shift, Point p, uint64_t now_us, Out& out);
  Action key(uint32_t hid_usage, bool down, bool repeat, Out& out);
  // Taps Cmd and a letter. Keys typed before it is over wait for it.
  void command(uint32_t hid_usage, Out& out);
  void wait_for_paste();                 // keys wait until paste_ready
  void paste_ready(bool ok, Out& out);   // if ok, presses Cmd+V first
  Action tick(uint64_t now_us, Out& out);  // call regularly while needs_tick(); a key that waited may ask for something
  void release_all(Out& out);            // focus lost or connection gone
  bool needs_tick() const {
    return finger_ == Finger::Wheel || busy_ == Busy::Language || busy_ == Busy::Command ||
           (busy_ == Busy::None && !waiting_.empty());
  }

 private:
  enum class Finger { None, Mouse, Wheel };
  enum class Busy { None, Language, Command, Paste };
  struct Typed {
    uint32_t usage;
    bool down;
  };
  struct PhoneKey {
    uint32_t page, usage;
  };
  void press(Finger f, Point visible, Out& out);
  void move(Point visible, Out& out);
  void lift(Out& out);
  void hold(uint32_t source, PhoneKey k, Out& out);
  void release(uint32_t source, Out& out);
  Action apply(uint32_t usage, bool down, Out& out);
  bool other_modifier() const;
  void end_tap(Out& out);

  RightButton right_button_ = RightButton::Home;
  Rect picture_;
  int rotation_ = 0;
  Finger finger_ = Finger::None;
  Point visible_;                       // where the finger is, as seen on the PC
  uint64_t last_wheel_us_ = 0;
  bool alt_ = false;
  std::set<uint32_t> ctrl_;             // Ctrl keys that are down on the PC, perhaps not on the phone
  Busy busy_ = Busy::None;
  uint64_t tap_us_ = 0;                 // when the tap began, 0 until the first tick
  std::deque<Typed> waiting_;           // keys typed while busy, in order
  std::map<uint32_t, PhoneKey> held_;  // PC key (or mouse button) -> what it pressed on the phone
};
