#include "input_mapper.h"

#include <algorithm>

namespace {
constexpr uint32_t kKeyboard = 0x07, kConsumer = 0x0C;
constexpr uint32_t kHome = 0x40, kLock = 0x30, kVolumeUp = 0xE9, kVolumeDown = 0xEA;
constexpr uint32_t kLeftAlt = 0xE2, kCapsLock = 0x39, kHangul = 0x90;
constexpr uint32_t kC = 0x06, kV = 0x19, kLeftCtrl = 0xE0, kRightCtrl = 0xE4, kCommand = 0xE3;
constexpr uint32_t kF = 0x09, kH = 0x0B, kP = 0x13, kDownArrow = 0x51, kUpArrow = 0x52;
// "Sources" that no keyboard key uses.
constexpr uint32_t kRightMouse = 0x10000, kLanguageTap = 0x10001, kHomeButton = 0x10002,
                   kCommandTap = 0x10003, kLetterTap = 0x10004;
constexpr float kWheelStep = 0.08f;        // of the visible picture per notch
// Caps Lock is how iOS switches between Korean and English on a real keyboard. Ctrl+Space works
// too, but iOS then swallows the first space typed after a quick switch.
constexpr uint64_t kLanguageTapUs = 120'000;  // iOS ignores a tap of 50 ms
constexpr uint64_t kCommandTapUs = 60'000;
constexpr uint64_t kWheelLiftUs = 100'000;

IosmControl touch(uint32_t type, Point p) {
  IosmControl c{};
  c.type = type;
  c.v.xy[0] = p.x;
  c.v.xy[1] = p.y;
  return c;
}
IosmControl key_event(uint32_t type, uint32_t page, uint32_t usage) {
  IosmControl c{};
  c.type = type;
  c.v.key[0] = page;
  c.v.key[1] = usage;
  return c;
}
}  // namespace

IosmControl phone_button(bool down, uint32_t usage) {
  return key_event(down ? IOSM_KEY_DOWN : IOSM_KEY_UP, kConsumer, usage);
}

void InputMapper::press(Finger f, Point v, Out& out) {
  finger_ = f;
  visible_ = v;
  out.push_back(touch(IOSM_TOUCH_DOWN, visible_to_phone(v, rotation_)));
}
void InputMapper::move(Point v, Out& out) {
  visible_ = v;
  out.push_back(touch(IOSM_TOUCH_MOVE, visible_to_phone(v, rotation_)));
}
void InputMapper::lift(Out& out) {
  if (finger_ == Finger::None) return;
  finger_ = Finger::None;
  out.push_back(touch(IOSM_TOUCH_UP, visible_to_phone(visible_, rotation_)));
}

void InputMapper::set_layout(Rect picture, int rotation, Out& out) {
  if (rotation != rotation_) lift(out);  // at the old place, before positions change meaning
  picture_ = picture;
  rotation_ = rotation;
}

Action InputMapper::mouse_button(int button, bool down, Point p, Out& out) {
  if (button == 3) {
    if (!down) release(kRightMouse, out);  // whatever it does by now
    else if (right_button_ == RightButton::Screenshot) return Action::Screenshot;
    else hold(kRightMouse, {kConsumer, kHome}, out);
  } else if (button == 1 && down) {
    auto v = to_visible(p, picture_, false);
    if (!v) return Action::None;
    lift(out);
    press(Finger::Mouse, *v, out);
  } else if (button == 1 && finger_ == Finger::Mouse) {
    lift(out);
  }
  return Action::None;
}

void InputMapper::home_button(bool down, Out& out) {
  if (down) hold(kHomeButton, {kConsumer, kHome}, out);
  else release(kHomeButton, out);
}

void InputMapper::mouse_move(Point p, Out& out) {
  if (finger_ != Finger::Mouse) return;
  if (auto v = to_visible(p, picture_, true)) move(*v, out);
}

void InputMapper::wheel(float dx, float dy, bool shift, Point p, uint64_t now, Out& out) {
  if (finger_ == Finger::Mouse) return;
  auto cursor = to_visible(p, picture_, false);
  if (!cursor) return;
  if (shift) std::swap(dx, dy);
  const Point step{dx * kWheelStep, dy * kWheelStep};
  auto fits = [&](Point v) {
    return v.x + step.x >= 0 && v.x + step.x <= 1 && v.y + step.y >= 0 && v.y + step.y <= 1;
  };
  if (finger_ == Finger::Wheel && !fits(visible_)) lift(out);
  if (finger_ == Finger::None) press(Finger::Wheel, *cursor, out);
  move({std::clamp(visible_.x + step.x, 0.f, 1.f), std::clamp(visible_.y + step.y, 0.f, 1.f)}, out);
  last_wheel_us_ = now;
}

Action InputMapper::tick(uint64_t now, Out& out) {
  if (finger_ == Finger::Wheel && now - last_wheel_us_ >= kWheelLiftUs) lift(out);
  if (busy_ == Busy::Language || busy_ == Busy::Command) {
    if (!tap_us_) tap_us_ = now;
    else if (now - tap_us_ >= (busy_ == Busy::Language ? kLanguageTapUs : kCommandTapUs)) end_tap(out);
  }
  while (busy_ == Busy::None && !waiting_.empty()) {
    const Typed k = waiting_.front();
    waiting_.pop_front();
    if (const Action a = apply(k.usage, k.down, out); a != Action::None) return a;
  }
  return Action::None;
}

void InputMapper::end_tap(Out& out) {
  for (uint32_t source : {kLanguageTap, kLetterTap, kCommandTap}) release(source, out);
  if (busy_ != Busy::Paste) busy_ = Busy::None;
  tap_us_ = 0;
}

void InputMapper::command(uint32_t usage, Out& out) {
  end_tap(out);
  busy_ = Busy::Command;
  hold(kCommandTap, {kKeyboard, kCommand}, out);
  hold(kLetterTap, {kKeyboard, usage}, out);
}
void InputMapper::wait_for_paste() { busy_ = Busy::Paste; }
void InputMapper::paste_ready(bool ok, Out& out) {
  if (busy_ != Busy::Paste) return;
  busy_ = Busy::None;
  if (ok) command(kV, out);
}

void InputMapper::hold(uint32_t source, PhoneKey k, Out& out) {
  if (held_.emplace(source, k).second) out.push_back(key_event(IOSM_KEY_DOWN, k.page, k.usage));
}
void InputMapper::release(uint32_t source, Out& out) {
  auto it = held_.find(source);
  if (it == held_.end()) return;
  out.push_back(key_event(IOSM_KEY_UP, it->second.page, it->second.usage));
  held_.erase(it);
}

Action InputMapper::key(uint32_t usage, bool down, bool repeat, Out& out) {
  if (repeat) return Action::None;
  if (busy_ == Busy::None && waiting_.empty()) return apply(usage, down, out);
  waiting_.push_back({usage, down});
  return Action::None;
}

bool InputMapper::other_modifier() const {  // than Ctrl
  for (uint32_t usage : {0xE1u, 0xE2u, 0xE3u, 0xE5u, 0xE6u, 0xE7u})
    if (held_.count(usage)) return true;
  return false;
}

Action InputMapper::apply(uint32_t usage, bool down, Out& out) {
  if (usage == kLeftAlt) {
    alt_ = down;
    return Action::None;
  }
  if (!down) {
    ctrl_.erase(usage);
    release(usage, out);
    return Action::None;
  }
  if (usage == kHangul) {
    // Released by tick(): some keyboards never report this key going up.
    hold(kLanguageTap, {kKeyboard, kCapsLock}, out);
    busy_ = Busy::Language;
    return Action::None;
  }
  if (alt_) {
    switch (usage) {
      case kH: hold(usage, {kConsumer, kHome}, out); break;
      case kP: hold(usage, {kConsumer, kLock}, out); break;
      case kUpArrow: hold(usage, {kConsumer, kVolumeUp}, out); break;
      case kDownArrow: hold(usage, {kConsumer, kVolumeDown}, out); break;
      case kF: return Action::ToggleFullscreen;
      default: break;
    }
    return Action::None;
  }
  if (usage == kLeftCtrl || usage == kRightCtrl) ctrl_.insert(usage);
  if ((usage == kC || usage == kV) && !ctrl_.empty() && !other_modifier()) {
    for (uint32_t ctrl : ctrl_) release(ctrl, out);  // iOS uses Cmd; Ctrl must not join in
    return usage == kC ? Action::Copy : Action::Paste;
  }
  for (uint32_t ctrl : ctrl_) hold(ctrl, {kKeyboard, ctrl}, out);  // let go for a shortcut, but still down on the PC
  hold(usage, {kKeyboard, usage}, out);
  return Action::None;
}

void InputMapper::release_all(Out& out) {
  lift(out);
  end_tap(out);
  busy_ = Busy::None;
  while (!waiting_.empty()) {  // what was typed still counts, except for shortcuts
    const Typed k = waiting_.front();
    waiting_.pop_front();
    apply(k.usage, k.down, out);
    end_tap(out);
  }
  while (!held_.empty()) release(held_.begin()->first, out);
  ctrl_.clear();
  alt_ = false;
}
