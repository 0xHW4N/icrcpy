#include "geometry.h"

#include <algorithm>
#include <utility>

Rect fit(int win_w, int win_h, int phone_w, int phone_h, int rotation) {
  if (rotation == 90 || rotation == 270) std::swap(phone_w, phone_h);
  if (win_w <= 0 || win_h <= 0 || phone_w <= 0 || phone_h <= 0) return {};
  const float scale = std::min(static_cast<float>(win_w) / phone_w, static_cast<float>(win_h) / phone_h);
  const float w = phone_w * scale, h = phone_h * scale;
  return {(win_w - w) / 2, (win_h - h) / 2, w, h};
}

std::optional<Point> to_visible(Point p, Rect r, bool clamp) {
  if (r.w <= 0 || r.h <= 0) return {};
  const Point v{(p.x - r.x) / r.w, (p.y - r.y) / r.h};
  if (clamp) return Point{std::clamp(v.x, 0.f, 1.f), std::clamp(v.y, 0.f, 1.f)};
  if (v.x < 0 || v.x > 1 || v.y < 0 || v.y > 1) return {};
  return v;
}

Point visible_to_phone(Point v, int rotation) {
  switch (rotation) {
    case 90: return {v.y, 1 - v.x};
    case 180: return {1 - v.x, 1 - v.y};
    case 270: return {1 - v.y, v.x};
    default: return v;
  }
}

std::optional<Point> to_phone(Point p, Rect r, int rotation, bool clamp) {
  auto v = to_visible(p, r, clamp);
  if (!v) return {};
  return visible_to_phone(*v, rotation);
}
