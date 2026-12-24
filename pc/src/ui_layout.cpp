#include "ui_layout.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace {
// Everything in dp.
constexpr float kBar = 56, kButton = 40, kGap = 8;
constexpr float kMargin = 16, kMaxCard = 480;
constexpr float kChangeWidth = 72, kChangeHeight = 28, kChangeInset = 8;
constexpr float kMenuWidth = 200, kMenuPad = 4, kOption = 36, kMenuGap = 2;
constexpr float kRowHeight = 44, kHeaderHeight = 22;
constexpr float kTitleTop = 8, kTitleBottom = 40;
constexpr float kHeaders[] = {46, 162, 234};  // each group: its header, then its rows

constexpr Hit kBarButtons[] = {Hit::Pin, Hit::Camera, Hit::Home, Hit::Lock, Hit::Gear};
constexpr Hit kRows[] = {Hit::Language, Hit::Theme, Hit::RightButton};

bool contains(Rect r, Point p) { return p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h; }
}  // namespace

int bar_width(float scale, bool fullscreen) { return fullscreen ? 0 : static_cast<int>(std::lround(kBar * scale)); }

UiLayout::UiLayout(int width, int height, float scale, UiState state)
    : width_(static_cast<float>(width)), height_(static_cast<float>(height)), scale_(scale), state_(state) {}

float UiLayout::px(float dp) const { return std::round(dp * scale_); }  // whole pixels keep edges sharp

Rect UiLayout::picture() const {
  return {0, 0, std::max(0.f, width_ - static_cast<float>(bar_width(scale_, !state_.bar))), height_};
}
Rect UiLayout::bar() const {
  const float x = picture().w;
  return {x, 0, width_ - x, height_};
}

Rect UiLayout::button(Hit b) const {
  if (b == Hit::Folder) {
    const Rect r = row(b);
    const float w = px(kChangeWidth), h = px(kChangeHeight);
    return {r.x + r.w - px(kChangeInset) - w, r.y + std::floor((r.h - h) / 2), w, h};
  }
  const auto it = std::find(std::begin(kBarButtons), std::end(kBarButtons), b);
  if (!state_.bar || it == std::end(kBarButtons)) return {};
  const float size = px(kButton);
  const float y = b == Hit::Gear ? height_ - px(kGap) - size
                                 : px(kGap + static_cast<float>(it - std::begin(kBarButtons)) * (kButton + kGap));
  return {bar().x + px((kBar - kButton) / 2), y, size, size};
}

Rect UiLayout::card(float top, float bottom) const {
  const float space = picture().w, w = std::clamp(space - 2 * px(kMargin), 0.f, px(kMaxCard));
  return {std::floor((space - w) / 2), px(top), w, px(bottom) - px(top)};
}
Rect UiLayout::title() const { return card(kTitleTop, kTitleBottom); }
Rect UiLayout::header(int group) const { return card(kHeaders[group], kHeaders[group] + kHeaderHeight); }
Rect UiLayout::row(Hit r) const {
  auto nth = [this](int group, float n) {
    const float top = kHeaders[group] + kHeaderHeight + n * kRowHeight;
    return card(top, top + kRowHeight);
  };
  switch (r) {
    case Hit::Language: return nth(0, 0);
    case Hit::Theme: return nth(0, 1);
    case Hit::RightButton: return nth(1, 0);
    case Hit::Folder: return nth(2, 0);
    default: return {};
  }
}

int UiLayout::option_count() const {
  if (!state_.settings_open || !state_.menu) return 0;
  return *state_.menu == Hit::RightButton ? 2 : 3;
}
Rect UiLayout::menu() const {
  if (!option_count()) return {};
  const Rect r = row(*state_.menu);
  const float w = std::min(px(kMenuWidth), r.w), h = px(2 * kMenuPad + static_cast<float>(option_count()) * kOption);
  const float below = r.y + r.h + px(kMenuGap);
  return {r.x + r.w - w, below + h <= height_ ? below : std::max(0.f, r.y - px(kMenuGap) - h), w, h};
}
Rect UiLayout::option(int i) const {
  const Rect m = menu();
  const float pad = px(kMenuPad), top = px(kMenuPad + static_cast<float>(i) * kOption);
  return {m.x + pad, m.y + top, std::max(0.f, m.w - 2 * pad), px(kMenuPad + static_cast<float>(i + 1) * kOption) - top};
}

HitResult UiLayout::at(Point p) const {
  if (state_.settings_open) {
    for (int i = 0; i < option_count(); i++)
      if (contains(option(i), p)) return {Hit::Option, i};
    if (contains(menu(), p)) return {Hit::Panel};
    for (Hit r : kRows)
      if (contains(row(r), p)) return {r};
    if (contains(button(Hit::Folder), p)) return {Hit::Folder};
  }
  for (Hit b : kBarButtons)
    if (contains(button(b), p)) return {b};
  return {state_.settings_open && contains(picture(), p) ? Hit::Panel : Hit::None};
}
