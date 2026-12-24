#include "wake.h"

namespace {
constexpr uint32_t kHome = 0x40, kLock = 0x30;
constexpr uint64_t kTapUs = 50'000, kGiveUpUs = 3'000'000;
constexpr uint64_t kSettleUs = 800'000;  // iOS ignores Home while the lock screen still fades in
}  // namespace

void WakeButton::hold(uint32_t usage, uint64_t now, InputMapper::Out& out) {
  held_ = usage;
  held_at_ = now;
  out.push_back(phone_button(true, usage));
}
void WakeButton::let_go(InputMapper::Out& out) {
  if (held_) out.push_back(phone_button(false, held_));
  held_ = 0;
}

void WakeButton::press(bool screen_on, uint64_t now, InputMapper::Out& out) {
  if (step_ != Step::Idle) return;
  step_ = screen_on ? Step::Locking : Step::WaitingForScreen;
  pressed_at_ = now;
  hold(kLock, now, out);
}

void WakeButton::screen_changed(bool on, uint64_t now) {
  if (on && step_ == Step::WaitingForScreen) {
    step_ = Step::Settling;
    screen_at_ = now;
  } else if (!on && step_ == Step::Settling) {
    step_ = Step::WaitingForScreen;  // ends by itself when the time is up
  }
}

void WakeButton::tick(uint64_t now, InputMapper::Out& out) {
  if (held_ && now - held_at_ >= kTapUs) let_go(out);
  switch (step_) {
    case Step::Idle: break;
    case Step::Locking:
    case Step::PressingHome:
      if (!held_) step_ = Step::Idle;
      break;
    case Step::WaitingForScreen:
      if (now - pressed_at_ >= kGiveUpUs) step_ = Step::Idle;
      break;
    case Step::Settling:
      if (now - screen_at_ < kSettleUs) break;
      hold(kHome, now, out);
      step_ = Step::PressingHome;
      break;
  }
}

void WakeButton::cancel(InputMapper::Out& out) {
  let_go(out);
  step_ = Step::Idle;
}
