#pragma once
// Where the button bar and the settings are, in window pixels. Knows nothing about drawing.
#include <optional>

#include "geometry.h"

enum class Hit { None, Pin, Camera, Home, Lock, Gear, Language, Theme, RightButton, Folder, Option, Panel };

struct UiState {
  bool bar = true, settings_open = false;
  std::optional<Hit> menu;  // the settings row whose choices are shown
};
struct HitResult {
  Hit hit = Hit::None;
  int option = -1;
  bool operator==(const HitResult&) const = default;
};

int bar_width(float scale, bool fullscreen);

class UiLayout {
 public:
  UiLayout(int width, int height, float scale, UiState);

  Rect picture() const;  // left of the bar; the settings cover it
  Rect bar() const;
  Rect button(Hit) const;  // a button of the bar, or Folder for the one that changes the folder
  Rect title() const;
  Rect header(int group) const;  // 0 appearance, 1 control, 2 screenshot
  Rect row(Hit) const;
  Rect menu() const;
  std::optional<Hit> open_menu() const { return state_.menu; }
  int option_count() const;
  Rect option(int) const;
  HitResult at(Point) const;  // Panel: on the settings, but on nothing in particular

 private:
  float px(float dp) const;
  Rect card(float top, float bottom) const;  // dp from the top

  const float width_, height_, scale_;
  const UiState state_;
};
