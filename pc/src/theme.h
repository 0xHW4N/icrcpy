#pragma once
#include <cstdint>

struct Color {
  uint8_t r, g, b;
};
struct Palette {
  Color background, card, text, muted, line, hover, accent, accent_background;
};

const Palette& palette(bool dark);
double contrast(Color a, Color b);  // 1 to 21, as defined by WCAG 2
