#include "bench.h"

namespace {
constexpr uint64_t kHomeUs = 500'000, kHomeHoldUs = 80'000, kFirstSwipeUs = 2'500'000, kSwipeEveryUs = 1'300'000,
                   kStepUs = 12'000, kSettleUs = 1'000'000;
constexpr int kSteps = 15;
constexpr uint64_t kStillUs = 300'000, kAnswerUs = 500'000;
}  // namespace

void Bench::tick(uint64_t now, InputMapper& mapper, Rect r, InputMapper::Out& out) {
  if (!began_) began_ = now;
  const uint64_t t = now - *began_;
  if (home_ == 0 && t >= kHomeUs) {
    mapper.mouse_button(3, true, {}, out);
    home_ = 1;
  } else if (home_ == 1 && t >= kHomeUs + kHomeHoldUs) {
    mapper.mouse_button(3, false, {}, out);
    home_ = 2;
  }
  if ((swipes_ && swipe_ >= swipes_) || finished(now)) return;
  const uint64_t due = kFirstSwipeUs + static_cast<uint64_t>(swipe_) * kSwipeEveryUs + static_cast<uint64_t>(step_) * kStepUs;
  if (t < due) return;
  const float along = static_cast<float>(step_) / kSteps, from = swipe_ % 2 ? 0.15f : 0.85f, to = 1 - from;
  const Point p{r.x + r.w * (from + (to - from) * along), r.y + r.h * 0.45f};
  if (step_ == 0) mapper.mouse_button(1, true, p, out);
  else mapper.mouse_move(p, out);
  if (step_++ < kSteps) return;
  mapper.mouse_button(1, false, p, out);
  step_ = 0;
  swipe_++;
}

bool Bench::finished(uint64_t now) const {
  if (!began_) return false;
  if (minutes_) return now - *began_ >= static_cast<uint64_t>(minutes_) * 60'000'000;
  return swipe_ >= swipes_ &&
         now - *began_ >= kFirstSwipeUs + static_cast<uint64_t>(swipes_ - 1) * kSwipeEveryUs + kSteps * kStepUs + kSettleUs;
}

std::optional<uint64_t> TouchMeter::on_frame(uint64_t start, uint64_t shown) {
  const uint64_t previous = std::exchange(last_start_us_, start);
  if (!waiting_ || start < waiting_->injected_us) return {};
  const TouchTimes t = *std::exchange(waiting_, std::nullopt);
  // If the picture was already moving, this frame is not an answer to the touch.
  if (t.injected_us < previous + kStillUs || start - t.injected_us > kAnswerUs) return {};
  return shown - t.sent_us;
}
