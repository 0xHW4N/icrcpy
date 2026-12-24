#include "ui_paint.h"

#include <windows.h>

#include <objidl.h>

#include <gdiplus.h>

#include <algorithm>
#include <cmath>

#include "screenshot.h"

namespace {
constexpr float kIcon = 20, kCorner = 10;                       // dp
constexpr float kLabelFont = 13, kLabelPadX = 10, kLabelPadY = 6;  // dp
constexpr int kMaxLabel = 460;                                  // dp

void start_gdiplus() {
  static const bool started = [] {
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput input;
    return Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
  }();
  (void)started;
}

uint32_t argb(Color c) {
  return 0xFF000000u | static_cast<uint32_t>(c.r) << 16 | static_cast<uint32_t>(c.g) << 8 | c.b;
}
Color between(Color a, Color b) {
  auto half = [](uint8_t x, uint8_t y) { return static_cast<uint8_t>((x + y) / 2); };
  return {half(a.r, b.r), half(a.g, b.g), half(a.b, b.b)};
}

// Draws straight into the pixels of a Bitmap32.
class Canvas {
 public:
  explicit Canvas(Bitmap32& b)
      : bitmap_(b.width, b.height, b.width * 4, PixelFormat32bppARGB, reinterpret_cast<BYTE*>(b.pixels.data())),
        graphics_(&bitmap_) {
    graphics_.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics_.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);  // whole numbers are pixel edges
  }
  void round_rect(Rect r, float corner, Color c) {
    const float d = 2 * corner;
    Gdiplus::GraphicsPath path;
    path.AddArc(r.x, r.y, d, d, 180, 90);
    path.AddArc(r.x + r.w - d, r.y, d, d, 270, 90);
    path.AddArc(r.x + r.w - d, r.y + r.h - d, d, d, 0, 90);
    path.AddArc(r.x, r.y + r.h - d, d, d, 90, 90);
    path.CloseFigure();
    fill(path, c);
  }
  void rect(Rect r, Color c) {
    const Gdiplus::SolidBrush brush{Gdiplus::Color(argb(c))};
    graphics_.FillRectangle(&brush, r.x, r.y, r.w, r.h);
  }
  // Drawn as an outline, so that it is centred by its shape and sharp at any size.
  void icon(wchar_t glyph, Rect r, float size, Color c, float bolder = 0) {
    Gdiplus::FontFamily fluent(L"Segoe Fluent Icons"), mdl2(L"Segoe MDL2 Assets");
    const Gdiplus::FontFamily& family = fluent.IsAvailable() ? fluent : mdl2;
    Gdiplus::GraphicsPath path;
    path.AddString(&glyph, 1, &family, Gdiplus::FontStyleRegular, size, Gdiplus::PointF(0, 0), nullptr);
    Gdiplus::RectF box;
    path.GetBounds(&box);
    Gdiplus::Matrix centre;
    centre.Translate(std::round(r.x + (r.w - box.Width) / 2) - box.X, std::round(r.y + (r.h - box.Height) / 2) - box.Y);
    path.Transform(&centre);
    fill(path, c);
    if (bolder > 0) {
      const Gdiplus::Pen pen(Gdiplus::Color(argb(c)), bolder);
      graphics_.DrawPath(&pen, &path);
    }
  }

 private:
  void fill(const Gdiplus::GraphicsPath& path, Color c) {
    const Gdiplus::SolidBrush brush{Gdiplus::Color(argb(c))};
    graphics_.FillPath(&brush, &path);
  }
  Gdiplus::Bitmap bitmap_;
  Gdiplus::Graphics graphics_;
};

constexpr int kOver = 4;  // see render_text

// Segoe UI: Windows takes Hangul from Malgun Gothic, whose own backslash would look like a won sign.
struct TextContext {
  HDC dc = CreateCompatibleDC(nullptr);
  HFONT font;
  HGDIOBJ old;
  explicit TextContext(int font_height)
      : font(CreateFontW(-font_height * kOver, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI")),
        old(SelectObject(dc, font)) {}
  ~TextContext() {
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteDC(dc);
  }
  int width(const std::wstring& s) const {
    SIZE size{};
    GetTextExtentPoint32W(dc, s.c_str(), static_cast<int>(s.size()), &size);
    return (size.cx + kOver - 1) / kOver;
  }
};

const wchar_t* choice_text(Lang lang, Hit row, int option) {
  switch (row) {
    case Hit::Language: return option == 0 ? tr(lang, Str::WindowsSetting) : option == 1 ? L"한국어" : L"English";
    case Hit::Theme: return tr(lang, option == 0 ? Str::WindowsSetting : option == 1 ? Str::Light : Str::Dark);
    default: return tr(lang, option == 0 ? Str::Home : Str::Screenshot);
  }
}

Bitmap32 blank(int w, int h, uint32_t color) {
  return {w, h, std::vector<uint32_t>(static_cast<size_t>(w) * static_cast<size_t>(h), color)};
}

void put_text(Bitmap32& on, const Bitmap32& text, int left, int top, Color c) {
  for (int y = std::max(0, -top); y < std::min(text.height, on.height - top); y++)
    for (int x = std::max(0, -left); x < std::min(text.width, on.width - left); x++) {
      const uint32_t a = text.pixels[static_cast<size_t>(y * text.width + x)] >> 24;
      uint32_t& p = on.pixels[static_cast<size_t>((top + y) * on.width + left + x)];
      auto mix = [&](int shift, uint32_t value) { return ((p >> shift & 0xFF) * (255 - a) + value * a + 127) / 255 << shift; };
      p = (p & 0xFF000000u) | mix(16, c.r) | mix(8, c.g) | mix(0, c.b);
    }
}
}  // namespace

Bitmap32 paint_bar(const UiLayout& layout, const Palette& p, float scale, const BarLook& look) {
  const Rect bar = layout.bar();
  Bitmap32 image = blank(static_cast<int>(bar.w), static_cast<int>(bar.h), argb(p.background));
  if (image.pixels.empty()) return image;
  start_gdiplus();
  Canvas canvas(image);
  const struct {
    Hit button;
    wchar_t glyph;
    bool usable, active;
  } buttons[] = {{Hit::Pin, 0xE718, true, look.pinned},
                 {Hit::Camera, 0xE722, look.connected, false},
                 {Hit::Home, 0xE80F, look.connected, false},
                 {Hit::Lock, static_cast<wchar_t>(look.screen_on ? 0xE72E : 0xE785), look.connected, false},
                 {Hit::Gear, 0xE713, true, false}};
  for (const auto& b : buttons) {
    Rect r = layout.button(b.button);
    r.x -= bar.x;
    if (b.active) canvas.round_rect(r, kCorner * scale, p.accent_background);
    else if (b.usable && look.hover == b.button) canvas.round_rect(r, kCorner * scale, p.hover);
    canvas.icon(b.glyph, r, kIcon * scale, b.active ? p.accent : b.usable ? p.text : between(p.muted, p.background));
  }
  return image;
}

Bitmap32 paint_label(const std::wstring& text, const Palette& p, float scale, int max_width) {
  auto px = [scale](float dp) { return static_cast<int>(std::lround(dp * scale)); };
  const int room = max_width > 0 ? std::min(px(kMaxLabel), max_width - 2 * px(kLabelPadX)) : px(kMaxLabel);
  const Bitmap32 words = render_text(text.c_str(), room, px(kLabelFont));
  if (words.pixels.empty()) return {};
  const int x = px(kLabelPadX), y = px(kLabelPadY);
  Bitmap32 image = blank(words.width + 2 * x, words.height + 2 * y, 0);
  start_gdiplus();
  {
    Canvas canvas(image);
    const Rect all{0, 0, static_cast<float>(image.width), static_cast<float>(image.height)};
    const float line = std::max(1.f, std::round(scale)), corner = 6 * scale;
    canvas.round_rect(all, corner, p.line);
    canvas.round_rect({line, line, all.w - 2 * line, all.h - 2 * line}, corner - line, p.card);
  }
  put_text(image, words, x, y, p.text);
  return image;
}

int text_width(const std::wstring& text, int font_height) { return TextContext(font_height).width(text); }

std::wstring shorten_path(const std::wstring& path, int max_width, int font_height) {
  const TextContext context(font_height);
  if (context.width(path) <= max_width) return path;
  for (size_t keep = path.size(); keep-- > 0;) {
    const std::wstring cut = path.substr(0, keep - keep / 2) + L"\u2026" + path.substr(path.size() - keep / 2);
    if (context.width(cut) <= max_width) return cut;
  }
  return {};
}

Bitmap32 paint_settings(const UiLayout& layout, const Palette& p, float scale, Lang lang, const Settings& s, HitResult hover) {
  auto px = [scale](float dp) { return static_cast<int>(std::lround(dp * scale)); };
  const Rect all = layout.picture();
  Bitmap32 image = blank(static_cast<int>(all.w), static_cast<int>(all.h), argb(p.background));
  if (image.pixels.empty()) return image;
  start_gdiplus();
  const float line = std::max(1.f, std::round(scale));
  const int inset = px(14), font = px(14);
  // align: 0 left, 1 right, 2 centre
  auto write = [&](const std::wstring& text, Rect r, int font_height, Color c, int align, int pad) {
    const Bitmap32 words = render_text(text.c_str(), image.width, font_height);
    const int left = static_cast<int>(r.x), w = static_cast<int>(r.w);
    const int x = align == 0 ? left + pad : align == 1 ? left + w - pad - words.width : left + (w - words.width) / 2;
    put_text(image, words, x, static_cast<int>(r.y) + (static_cast<int>(r.h) - words.height) / 2, c);
  };
  const struct {
    Hit row;
    Str name;
    int value;
  } rows[] = {{Hit::Language, Str::Language, static_cast<int>(s.language)},
              {Hit::Theme, Str::Theme, static_cast<int>(s.theme)},
              {Hit::RightButton, Str::RightButton, static_cast<int>(s.right_button)}};
  const Rect folder = layout.row(Hit::Folder), change = layout.button(Hit::Folder);
  auto framed = [&](Canvas& canvas, Rect r, float corner, Color fill) {
    canvas.round_rect(r, corner, p.line);
    canvas.round_rect({r.x + line, r.y + line, r.w - 2 * line, r.h - 2 * line}, corner - line, fill);
  };
  {
    Canvas canvas(image);
    const Rect first = layout.row(Hit::Language), second = layout.row(Hit::Theme);
    framed(canvas, {first.x, first.y, first.w, second.y + second.h - first.y}, kCorner * scale, p.card);
    framed(canvas, layout.row(Hit::RightButton), kCorner * scale, p.card);
    framed(canvas, folder, kCorner * scale, p.card);
    canvas.rect({second.x + static_cast<float>(inset), second.y, second.w - 2 * static_cast<float>(inset), line}, p.line);
    for (const auto& r : rows) {
      const Rect at = layout.row(r.row);
      const float gap = 4 * scale;
      if (hover.hit == r.row) canvas.round_rect({at.x + gap, at.y + gap, at.w - 2 * gap, at.h - 2 * gap}, 6 * scale, p.hover);
      const float size = 12 * scale;
      canvas.icon(0xE70D, {at.x + at.w - static_cast<float>(inset) - size, at.y, size, at.h}, 10 * scale, p.muted);
    }
    framed(canvas, change, 6 * scale, hover.hit == Hit::Folder ? p.hover : p.background);
  }
  write(tr(lang, Str::Settings), layout.title(), px(18), p.text, 0, 0);
  const Str headers[] = {Str::Appearance, Str::Control, Str::ScreenshotFolder};
  for (int i = 0; i < 3; i++) write(tr(lang, headers[i]), layout.header(i), px(12), p.muted, 0, px(2));
  for (const auto& r : rows) {
    write(tr(lang, r.name), layout.row(r.row), font, p.text, 0, inset);
    write(choice_text(lang, r.row, r.value), layout.row(r.row), font, p.muted, 1, inset + px(18));
  }
  const std::wstring dir = s.screenshot_dir.empty() ? default_screenshot_dir().wstring() : s.screenshot_dir;
  write(shorten_path(dir, static_cast<int>(change.x - folder.x) - 2 * inset, font), folder, font, p.text, 0, inset);
  write(tr(lang, Str::Change), change, px(13), p.text, 2, 0);

  if (!layout.option_count()) return image;
  const auto open = std::find_if(std::begin(rows), std::end(rows), [&](const auto& r) { return layout.open_menu() == r.row; });
  {
    Canvas canvas(image);
    framed(canvas, layout.menu(), 8 * scale, p.card);
    for (int i = 0; i < layout.option_count(); i++) {
      const Rect at = layout.option(i);
      if (hover.hit == Hit::Option && hover.option == i) canvas.round_rect(at, 6 * scale, p.hover);
      if (i == open->value) canvas.icon(0xE73E, {at.x + 8 * scale, at.y, 16 * scale, at.h}, 14 * scale, p.accent, 0.8f * scale);
    }
  }
  for (int i = 0; i < layout.option_count(); i++)
    write(choice_text(lang, open->row, i), layout.option(i), font, p.text, 0, px(32));
  return image;
}

// Windows fits small letters to whole pixels, which makes Hangul look ragged. Drawn four times as
// large and averaged, they keep their shape.
Bitmap32 render_text(const wchar_t* text, int max_width, int font_height) {
  Bitmap32 image;
  if (!*text || max_width <= 0 || font_height <= 0) return image;
  max_width *= kOver;
  const TextContext context(font_height);
  const HDC dc = context.dc;
  constexpr UINT kFormat = DT_CENTER | DT_WORDBREAK | DT_NOPREFIX;
  RECT r{0, 0, max_width, 0};
  DrawTextW(dc, text, -1, &r, kFormat | DT_CALCRECT);
  // Whole small pixels, so that nothing is cut off.
  const int w = std::min<int>((r.right + kOver - 1) / kOver * kOver, max_width), h = (r.bottom + kOver - 1) / kOver * kOver;

  BITMAPINFO info{};
  info.bmiHeader.biSize = sizeof info.bmiHeader;
  info.bmiHeader.biWidth = w;
  info.bmiHeader.biHeight = -h;  // top row first
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  void* bits = nullptr;
  HBITMAP bitmap = w > 0 && h > 0 ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
  if (bitmap) {
    HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    RECT area{0, 0, w, h};
    DrawTextW(dc, text, -1, &area, kFormat);
    GdiFlush();
    const auto* p = static_cast<const uint32_t*>(bits);
    image.width = w / kOver;
    image.height = h / kOver;
    image.pixels.resize(static_cast<size_t>(image.width) * static_cast<size_t>(image.height));
    for (int y = 0; y < image.height; y++)
      for (int x = 0; x < image.width; x++) {
        uint32_t sum = 0;
        for (int dy = 0; dy < kOver; dy++)
          for (int dx = 0; dx < kOver; dx++) sum += p[(y * kOver + dy) * w + x * kOver + dx] & 0xFF;
        image.pixels[static_cast<size_t>(y * image.width + x)] = sum / (kOver * kOver) << 24 | 0xFFFFFF;
      }
    SelectObject(dc, old_bitmap);
    DeleteObject(bitmap);
  }
  return image;
}
