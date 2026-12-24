#pragma once
// Draws the button bar, labels and messages into bitmaps. Knows nothing about SDL.
#include <cstdint>
#include <string>
#include <vector>

#include "settings.h"
#include "strings.h"
#include "theme.h"
#include "ui_layout.h"

struct Bitmap32 {
  int width = 0, height = 0;
  std::vector<uint32_t> pixels;  // ARGB, not premultiplied, top row first
};

struct BarLook {
  Hit hover = Hit::None;
  bool pinned = false, screen_on = true, connected = false;
  bool operator==(const BarLook&) const = default;
};

Bitmap32 paint_bar(const UiLayout&, const Palette&, float scale, const BarLook&);
Bitmap32 paint_label(const std::wstring& text, const Palette&, float scale, int max_width = 0);  // 0: no limit in pixels
// As large as the picture area, with the open menu if there is one.
Bitmap32 paint_settings(const UiLayout&, const Palette&, float scale, Lang, const Settings&, HitResult hover);
int text_width(const std::wstring& text, int font_height);
std::wstring shorten_path(const std::wstring& path, int max_width, int font_height);  // leaves out the middle
// Centred text, wrapped to max_width: white with the glyph shape as alpha.
Bitmap32 render_text(const wchar_t* text, int max_width, int font_height);
