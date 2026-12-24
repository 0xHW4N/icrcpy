#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <set>

#include "ui_paint.h"

namespace {
uint32_t argb(Color c) { return 0xFF000000u | static_cast<uint32_t>(c.r) << 16 | static_cast<uint32_t>(c.g) << 8 | c.b; }

struct Bar {
  UiLayout layout;
  Bitmap32 image;
  Bar(bool dark, float scale, BarLook look)
      : layout(static_cast<int>(476 * scale), static_cast<int>(746 * scale), scale, {true, false, {}}),
        image(paint_bar(layout, palette(dark), scale, look)) {}
  std::vector<uint32_t> button(Hit b) const {
    std::vector<uint32_t> out;
    const Rect r = layout.button(b);
    const int left = static_cast<int>(r.x - layout.bar().x);
    for (int y = static_cast<int>(r.y); y < static_cast<int>(r.y + r.h); y++)
      for (int x = left; x < left + static_cast<int>(r.w); x++)
        out.push_back(image.pixels[static_cast<size_t>(y * image.width + x)]);
    return out;
  }
};
bool has(const std::vector<uint32_t>& pixels, Color c) { return std::count(pixels.begin(), pixels.end(), argb(c)) > 5; }
// Thin strokes are blended with what is behind them and may never reach the pure colour.
bool has_ink(const std::vector<uint32_t>& pixels, Color c) {
  auto close = [](uint32_t a, uint8_t b) { return std::abs(static_cast<int>(a & 0xFF) - b) < 48; };
  return std::count_if(pixels.begin(), pixels.end(), [&](uint32_t p) { return close(p >> 16, c.r) && close(p >> 8, c.g) && close(p, c.b); }) > 5;
}
constexpr Hit kButtons[] = {Hit::Pin, Hit::Camera, Hit::Home, Hit::Lock, Hit::Gear};
}  // namespace

TEST_CASE("every button has an icon of its own in both themes") {
  for (bool dark : {false, true})
    for (float scale : {1.f, 1.5f}) {
      const Palette& p = palette(dark);
      const Bar bar(dark, scale, {Hit::None, false, true, true});
      CHECK(bar.image.width == static_cast<int>(56 * scale));
      CHECK(bar.image.height == static_cast<int>(746 * scale));
      CHECK(bar.image.pixels[0] == argb(p.background));
      std::set<std::vector<uint32_t>> different;
      for (Hit b : kButtons) {
        CHECK(has(bar.button(b), p.text));
        different.insert(bar.button(b));
      }
      CHECK(different.size() == 5);
    }
}

TEST_CASE("an active pin shows the accent colour") {
  const Palette& p = palette(true);
  const Bar off(true, 1, {Hit::None, false, true, true}), on(true, 1, {Hit::None, true, true, true});
  CHECK_FALSE(has(off.button(Hit::Pin), p.accent));
  CHECK(has(on.button(Hit::Pin), p.accent));
  CHECK(has(on.button(Hit::Pin), p.accent_background));
}

TEST_CASE("the button under the mouse is highlighted, the lock shows the state") {
  const Palette& p = palette(false);
  const Bar plain(false, 1, {Hit::None, false, true, true}), hover(false, 1, {Hit::Home, false, true, true}),
      dark_screen(false, 1, {Hit::None, false, false, true});
  CHECK(has(hover.button(Hit::Home), p.hover));
  CHECK(hover.button(Hit::Camera) == plain.button(Hit::Camera));
  CHECK(dark_screen.button(Hit::Lock) != plain.button(Hit::Lock));
}

TEST_CASE("without an iPhone only pin and settings look usable") {
  const Palette& p = palette(true);
  const Bar bar(true, 1, {Hit::Home, false, true, false});
  for (Hit b : {Hit::Pin, Hit::Gear}) CHECK(has(bar.button(b), p.text));
  for (Hit b : {Hit::Camera, Hit::Home, Hit::Lock}) CHECK_FALSE(has(bar.button(b), p.text));
  CHECK_FALSE(has(bar.button(Hit::Home), p.hover));
}

TEST_CASE("labels hold their text on a card") {
  const Palette& p = palette(true);
  const Bitmap32 one = paint_label(L"홈", p, 1), two = paint_label(L"홈  왼쪽 Alt+H", p, 1), big = paint_label(L"홈", p, 2);
  CHECK(two.width > one.width);
  CHECK(big.height > one.height);
  CHECK(has(two.pixels, p.card));
  CHECK(has(two.pixels, p.text));
  CHECK((two.pixels[0] >> 24) < 128);  // round corners
}

namespace {
struct Panel {
  UiLayout layout;
  Bitmap32 image;
  Panel(bool dark, Lang lang, const Settings& s, std::optional<Hit> menu, HitResult hover = {})
      : layout(476, 746, 1, {true, true, menu}), image(paint_settings(layout, palette(dark), 1, lang, s, hover)) {}
  std::vector<uint32_t> part(Rect r) const {
    std::vector<uint32_t> out;
    for (int y = static_cast<int>(r.y); y < static_cast<int>(r.y + r.h); y++)
      for (int x = static_cast<int>(r.x); x < static_cast<int>(r.x + r.w); x++)
        out.push_back(image.pixels[static_cast<size_t>(y * image.width + x)]);
    return out;
  }
};
constexpr Hit kRows[] = {Hit::Language, Hit::Theme, Hit::RightButton, Hit::Folder};
}  // namespace

TEST_CASE("every settings row shows its name and value in both themes and languages") {
  for (bool dark : {false, true})
    for (Lang lang : {Lang::Ko, Lang::En}) {
      const Palette& p = palette(dark);
      const Panel panel(dark, lang, {}, {});
      CHECK(panel.image.width == 420);
      CHECK(panel.image.height == 746);
      CHECK(panel.image.pixels[0] == argb(p.background));
      CHECK(has_ink(panel.part(panel.layout.title()), p.text));
      for (int i = 0; i < 3; i++) CHECK(has_ink(panel.part(panel.layout.header(i)), p.muted));
      for (Hit r : {Hit::Language, Hit::Theme, Hit::RightButton}) {
        CHECK(has_ink(panel.part(panel.layout.row(r)), p.text));
        CHECK(has_ink(panel.part(panel.layout.row(r)), p.muted));
      }
      CHECK(has_ink(panel.part(panel.layout.row(Hit::Folder)), p.text));
    }
}

TEST_CASE("each setting changes only what its row shows") {
  const Panel plain(true, Lang::Ko, {}, {});
  const auto changed = [&](Settings s, Hit row) {
    const Panel other(true, Lang::Ko, s, {});
    for (Hit r : kRows) {
      CAPTURE(static_cast<int>(r));
      CHECK((other.part(other.layout.row(r)) != plain.part(plain.layout.row(r))) == (r == row));
    }
  };
  Settings s;
  s.language = LanguageChoice::En;
  changed(s, Hit::Language);
  s = {};
  s.theme = ThemeChoice::Dark;
  changed(s, Hit::Theme);
  s = {};
  s.right_button = RightButton::Screenshot;
  changed(s, Hit::RightButton);
  s = {};
  s.screenshot_dir = L"D:\\elsewhere";
  changed(s, Hit::Folder);
}

TEST_CASE("the open menu marks the current choice") {
  Settings s;
  s.theme = ThemeChoice::Light;
  const Panel panel(true, Lang::Ko, s, Hit::Theme);
  for (int i = 0; i < 3; i++) {
    CHECK(has_ink(panel.part(panel.layout.option(i)), palette(true).text));
    CHECK(has_ink(panel.part(panel.layout.option(i)), palette(true).accent) == (i == 1));
  }
}

TEST_CASE("long paths keep both ends") {
  const std::wstring path = L"C:\\Users\\someone\\OneDrive\\사진\\a rather long name\\another one\\icrcpy";
  const int width = text_width(path, 13);
  CHECK(shorten_path(path, width, 13) == path);
  const std::wstring cut = shorten_path(path, 200, 13);
  CHECK(text_width(cut, 13) <= 200);
  CHECK(text_width(cut, 13) > 150);
  CHECK(cut.starts_with(L"C:\\Users"));
  CHECK(cut.ends_with(L"icrcpy"));
  CHECK(cut.find(L'\u2026') != cut.npos);
  CHECK(shorten_path(path, 1, 13).size() <= 1);  // no room at all
}
