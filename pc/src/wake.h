#pragma once
// The lock button of the bar: locks, or wakes the iPhone and unlocks it. Knows nothing about SDL.
#include <cstdint>

#include "input_mapper.h"

class WakeButton {
 public:
  void press(bool screen_on, uint64_t now_us, InputMapper::Out& out);
  void screen_changed(bool on, uint64_t now_us);
  void tick(uint64_t now_us, InputMapper::Out& out);  // call regularly while needs_tick()
  void cancel(InputMapper::Out& out);                 // focus lost or connection gone
  bool needs_tick() const { return step_ != Step::Idle; }

 private:
  enum class Step { Idle, Locking, WaitingForScreen, Settling, PressingHome };
  void hold(uint32_t usage, uint64_t now_us, InputMapper::Out& out);
  void let_go(InputMapper::Out& out);

  Step step_ = Step::Idle;
  uint32_t held_ = 0;  // the button that is down on the phone, 0 = none
  uint64_t held_at_ = 0, pressed_at_ = 0, screen_at_ = 0;
};
