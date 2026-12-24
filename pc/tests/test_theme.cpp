#include <doctest/doctest.h>

#include <initializer_list>

#include "theme.h"

TEST_CASE("contrast is measured as in WCAG 2") {
  CHECK(contrast({0, 0, 0}, {255, 255, 255}) == doctest::Approx(21));
  CHECK(contrast({255, 255, 255}, {0, 0, 0}) == doctest::Approx(21));
  CHECK(contrast({90, 90, 90}, {90, 90, 90}) == doctest::Approx(1));
  CHECK(contrast({0x77, 0x77, 0x77}, {255, 255, 255}) == doctest::Approx(4.48).epsilon(0.002));
}

TEST_CASE("text is readable in both themes") {
  for (bool dark : {false, true}) {
    CAPTURE(dark);
    const Palette& p = palette(dark);
    for (Color behind : {p.background, p.card, p.hover}) {
      CHECK(contrast(p.text, behind) >= 4.5);
      CHECK(contrast(p.muted, behind) >= 4.5);
    }
    CHECK(contrast(p.accent, p.accent_background) >= 4.5);
    CHECK(contrast(p.accent, p.card) >= 4.5);
  }
}

TEST_CASE("the dark theme is dark and the light one light") {
  const Color black{0, 0, 0};
  CHECK(contrast(palette(true).background, black) < 2);
  CHECK(contrast(palette(false).background, black) > 15);
}
