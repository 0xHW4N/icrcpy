#pragma once
#include <optional>

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
};
struct Point {
  float x = 0, y = 0;
};

// rotation: clockwise degrees (0/90/180/270) that turn the phone's portrait picture upright.

// Largest centred rectangle with the picture's shape. Empty if the window or phone has no size.
Rect fit(int win_w, int win_h, int phone_w, int phone_h, int rotation);
// Position inside the picture as seen on the PC, 0..1. Outside: nothing, or the nearest edge if clamp.
std::optional<Point> to_visible(Point window, Rect picture, bool clamp);
// Visible 0..1 position -> 0..1 position on the portrait screen.
Point visible_to_phone(Point visible, int rotation);
std::optional<Point> to_phone(Point window, Rect picture, int rotation, bool clamp);
