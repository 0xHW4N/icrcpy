#include "theme.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr Color rgb(uint32_t c) {
  return {static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8), static_cast<uint8_t>(c)};
}
constexpr Palette kLight{rgb(0xf3f3f5), rgb(0xffffff), rgb(0x1c1c1e), rgb(0x63636a),
                         rgb(0xdcdce0), rgb(0xe6e6ea), rgb(0x0a63c9), rgb(0xdbe9fb)};
constexpr Palette kDark{rgb(0x1c1c1e), rgb(0x2a2a2d), rgb(0xf2f2f7), rgb(0xb0b0b6),
                        rgb(0x3a3a3e), rgb(0x3a3a3e), rgb(0x7ab5ff), rgb(0x17385f)};

double luminance(Color c) {
  auto linear = [](uint8_t v) {
    const double s = v / 255.0;
    return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
}
}  // namespace

const Palette& palette(bool dark) { return dark ? kDark : kLight; }

double contrast(Color a, Color b) {
  const auto [low, high] = std::minmax({luminance(a), luminance(b)});
  return (high + 0.05) / (low + 0.05);
}
