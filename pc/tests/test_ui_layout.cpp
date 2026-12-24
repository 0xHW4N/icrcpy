#include <doctest/doctest.h>

#include <vector>

#include "ui_layout.h"

namespace {
constexpr Hit kButtons[] = {Hit::Pin, Hit::Camera, Hit::Home, Hit::Lock, Hit::Gear};
constexpr Hit kRows[] = {Hit::Language, Hit::Theme, Hit::RightButton, Hit::Folder};
constexpr Hit kMenus[] = {Hit::Language, Hit::Theme, Hit::RightButton};
constexpr float kScales[] = {1.f, 1.25f, 1.5f, 2.f};

struct Size {
  int w, h;
};
constexpr Size kSizes[] = {{356, 380}, {476, 746}, {802, 420}, {1920, 1080}};  // in dp, the smallest first

UiLayout layout(Size s, float scale, UiState state) {
  return UiLayout(static_cast<int>(static_cast<float>(s.w) * scale), static_cast<int>(static_cast<float>(s.h) * scale), scale,
                  state);
}
Point centre(Rect r) { return {r.x + r.w / 2, r.y + r.h / 2}; }
bool overlap(Rect a, Rect b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }
bool inside(Rect a, Rect b) { return a.x >= b.x && a.y >= b.y && a.x + a.w <= b.x + b.w && a.y + a.h <= b.y + b.h; }

template <typename F>
void everywhere(F check) {
  for (Size s : kSizes)
    for (float scale : kScales) {
      CAPTURE(s.w);
      CAPTURE(scale);
      check(s, scale);
    }
}
}  // namespace

TEST_CASE("the bar takes 56 dp from the picture") {
  CHECK(bar_width(1, false) == 56);
  CHECK(bar_width(1.5f, false) == 84);
  CHECK(bar_width(2, false) == 112);
  const UiLayout l(952, 1492, 2, {true, false, {}});
  CHECK(l.picture().x == 0);
  CHECK(l.picture().w == 840);
  CHECK(l.picture().h == 1492);
  CHECK(l.bar().x == 840);
  CHECK(l.bar().w == 112);
}

TEST_CASE("fullscreen has no bar") {
  CHECK(bar_width(2, true) == 0);
  const UiLayout l(1920, 1080, 1, {false, false, {}});
  CHECK(l.picture().w == 1920);
  CHECK(l.at({1900, 30}).hit == Hit::None);
}

TEST_CASE("buttons do not overlap and stay inside the bar") {
  everywhere([](Size s, float scale) {
    const UiLayout l = layout(s, scale, {true, false, {}});
    for (Hit a : kButtons) {
      CHECK(l.button(a).w == doctest::Approx(40 * scale));
      CHECK(inside(l.button(a), l.bar()));
      for (Hit b : kButtons)
        if (a != b) CHECK_FALSE(overlap(l.button(a), l.button(b)));
    }
  });
}

TEST_CASE("the buttons stand in the agreed order, settings at the bottom") {
  const UiLayout l = layout(kSizes[1], 1, {true, false, {}});
  for (int i = 1; i < 5; i++) CHECK(l.button(kButtons[i]).y > l.button(kButtons[i - 1]).y);
  CHECK(l.button(Hit::Gear).y + 40 > 746 - 20);
}

TEST_CASE("every button is hit at its centre, with settings open or not") {
  for (bool open : {false, true}) {
    const UiLayout l = layout(kSizes[0], 1.5f, {true, open, {}});
    for (Hit b : kButtons) CHECK(l.at(centre(l.button(b))).hit == b);
  }
}

TEST_CASE("a gap in the bar and the picture hit nothing") {
  const UiLayout l = layout(kSizes[1], 1, {true, false, {}});
  const Rect pin = l.button(Hit::Pin), camera = l.button(Hit::Camera);
  CHECK(l.at({centre(pin).x, (pin.y + pin.h + camera.y) / 2}).hit == Hit::None);
  CHECK(l.at(centre(l.picture())).hit == Hit::None);
}

TEST_CASE("settings rows fit and do not overlap") {
  everywhere([](Size s, float scale) {
    const UiLayout l = layout(s, scale, {true, true, {}});
    std::vector<Rect> all{l.title(), l.header(0), l.header(1), l.header(2)};
    for (Hit r : kRows) all.push_back(l.row(r));
    for (size_t i = 0; i < all.size(); i++) {
      CHECK(inside(all[i], l.picture()));
      for (size_t j = 0; j < i; j++) CHECK_FALSE(overlap(all[i], all[j]));
    }
  });
}

TEST_CASE("rows open their menu, the folder has a button of its own") {
  const UiLayout l = layout(kSizes[0], 1, {true, true, {}});
  for (Hit r : kMenus) CHECK(l.at(centre(l.row(r))).hit == r);
  CHECK(inside(l.button(Hit::Folder), l.row(Hit::Folder)));
  CHECK(l.at(centre(l.button(Hit::Folder))).hit == Hit::Folder);
  const Rect folder = l.row(Hit::Folder);
  CHECK(l.at({folder.x + 10, folder.y + 10}).hit == Hit::Panel);  // the path is only text
}

TEST_CASE("the panel swallows clicks beside its rows") {
  const UiLayout l = layout(kSizes[1], 1, {true, true, {}});
  CHECK(l.at({1, 1}).hit == Hit::Panel);
  CHECK(l.at({1, 740}).hit == Hit::Panel);
}

TEST_CASE("each menu offers its choices and stays in the window") {
  everywhere([](Size s, float scale) {
    for (Hit m : kMenus) {
      const UiLayout l = layout(s, scale, {true, true, m});
      CHECK(l.option_count() == (m == Hit::RightButton ? 2 : 3));
      CHECK(inside(l.menu(), l.picture()));
      CHECK_FALSE(overlap(l.menu(), l.row(m)));  // the current value stays visible
      for (int i = 0; i < l.option_count(); i++) {
        CHECK(inside(l.option(i), l.menu()));
        const HitResult h = l.at(centre(l.option(i)));
        CHECK(h.hit == Hit::Option);
        CHECK(h.option == i);
      }
    }
  });
}

TEST_CASE("an open menu hides what is below it") {
  const UiLayout l = layout(kSizes[1], 1, {true, true, Hit::Language});
  REQUIRE(overlap(l.menu(), l.row(Hit::Theme)));
  CHECK(l.at(centre(l.option(0))).hit == Hit::Option);
  const Rect m = l.menu();
  CHECK(l.at({m.x + 1, m.y + 1}).hit == Hit::Panel);  // its edge is not the row below either
  CHECK(l.at(centre(l.row(Hit::Language))).hit == Hit::Language);
}

TEST_CASE("a menu near the bottom opens upwards") {
  const UiLayout small(356, 260, 1, {true, true, Hit::RightButton}), tall(356, 746, 1, {true, true, Hit::RightButton});
  CHECK(small.menu().y < small.row(Hit::RightButton).y);
  CHECK(tall.menu().y > tall.row(Hit::RightButton).y);
}

TEST_CASE("nothing breaks in a window without room") {
  const UiLayout l(10, 0, 2, {true, true, Hit::Theme});
  CHECK(l.picture().w == 0);
  CHECK(l.at({5, 5}).hit != Hit::Option);
}
