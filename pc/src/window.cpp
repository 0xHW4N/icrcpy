#include "window.h"

#include <windows.h>

#include <dwmapi.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>

#include "bench.h"
#include "clipboard.h"
#include "input_mapper.h"
#include "screenshot.h"
#include "session.h"
#include "settings.h"
#include "stats.h"
#include "status_text.h"
#include "strings.h"
#include "theme.h"
#include "ui_layout.h"
#include "ui_paint.h"
#include "wake.h"

extern "C" {
#include <libavutil/frame.h>
}

namespace {
constexpr uint32_t kHangulUsage = 0x90, kLastKeyUsage = 231;
constexpr int kScreenshotFrame = 30;
constexpr float kFirstWidth = 476, kFirstHeight = 746, kMinWidth = 356, kMinHeight = 380, kLabelGap = 8,
                kNoticeGap = 16;  // dp
constexpr uint64_t kNoticeUs = 2'500'000;

constexpr uint32_t kLetterC = 0x06;
constexpr uint64_t kPasteWaitUs = 1'000'000, kCopyWaitUs = 2'000'000;  // the iPhone itself waits up to a second for a copy

// SDL turns plain line ends into Windows ones when it sets the clipboard.
class SystemClipboard : public Clipboard {
 public:
  ClipboardText get() override {
    if (!SDL_HasClipboardText()) return {};
    ClipboardText t;
    char* text = SDL_GetClipboardText();
    if (text) t.text = text;
    SDL_free(text);
    t.state = t.text.empty() ? ClipboardText::State::Failed : ClipboardText::State::Text;
    return t;
  }
  bool set(const std::string& utf8) override { return SDL_SetClipboardText(utf8.c_str()); }
};

SDL_Texture* make_texture(SDL_Renderer* r, const Bitmap32& b) {
  if (b.pixels.empty()) return nullptr;
  SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, b.width, b.height);
  if (!t) return nullptr;
  SDL_UpdateTexture(t, nullptr, b.pixels.data(), b.width * 4);
  SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  return t;
}

struct ScriptLine {
  uint64_t at_us;
  std::string command, name;
  float a = 0, b = 0;
};

// The folder window answers from another thread, perhaps after our own window is gone.
struct FolderReply {
  std::mutex mutex;
  bool done = false, failed = false;
  std::wstring folder;  // empty: the user changed their mind
};
void SDLCALL on_folder(void* keep, const char* const* chosen, int) {
  const std::unique_ptr<std::shared_ptr<FolderReply>> reply(static_cast<std::shared_ptr<FolderReply>*>(keep));
  {
    std::lock_guard lock((*reply)->mutex);
    (*reply)->done = true;
    (*reply)->failed = !chosen;
    if (chosen && *chosen) (*reply)->folder = std::filesystem::path(reinterpret_cast<const char8_t*>(*chosen)).wstring();
  }
  SDL_Event wake{};
  wake.type = SDL_EVENT_USER;
  SDL_PushEvent(&wake);
}

class Window {
 public:
  explicit Window(const Options& o)
      : options_(o),
        bench_(o.bench, o.bench_minutes),
        benching_(o.bench || o.bench_minutes),
        settings_path_(o.settings.empty() ? default_settings_path() : std::filesystem::path(o.settings)),
        settings_(load_settings(settings_path_)),
        clipboard_(o.clipboard_file.empty() ? std::make_unique<SystemClipboard>() : file_clipboard(o.clipboard_file)) {}
  ~Window();
  int run();

 private:
  bool open();
  void load_script();
  void run_script();
  void handle(const SDL_Event& e);
  void update();  // takes over whatever the session has that is new
  void upload(const AVFrame& f);
  void render();
  void draw_picture(const Rect& where);  // upright
  void draw_status(const Rect& where);
  void draw_bar();
  void draw_label(int width, int height);
  void left_button(bool down, Point p);
  void click(HitResult at);
  void act(Action a);
  void copy();
  void paste();
  void end_paste(bool ok);
  void take_clips(uint64_t now);
  void take_screenshot();
  void open_settings(bool open);
  void show_menu(std::optional<Hit> menu);
  void choose(Hit row, int option);
  void choose_folder();
  void take_folder();
  void draw_settings();
  void finish_screenshots();
  void show_notice(std::wstring text);
  void draw_notice();
  void hover_at(Point p);
  void apply_theme();
  void restore_place();
  void remember_place();
  void save();
  bool live() const { return status_ == Status::Streaming || status_ == Status::ScreenOff; }
  bool window_is(SDL_WindowFlags flags) const { return (SDL_GetWindowFlags(window_) & flags) != 0; }
  float units(float dp) const { return dp * scale_ / SDL_GetWindowPixelDensity(window_); }  // as SDL sizes windows
  Lang lang() const {
    return settings_.language == LanguageChoice::System ? lang_for(GetUserDefaultUILanguage())
           : settings_.language == LanguageChoice::Ko   ? Lang::Ko
                                                        : Lang::En;
  }
  void resize_to_phone();
  void layout();
  void flush();
  void release();
  Point pixel(float x, float y) const {
    const float d = SDL_GetWindowPixelDensity(window_);
    return {x * d, y * d};
  }
  static bool SDLCALL on_message(void* self, MSG* m);
  static bool SDLCALL on_expose(void* self, SDL_Event* e);

  const Options& options_;
  Bench bench_;
  const bool benching_;
  const std::filesystem::path settings_path_;
  Settings settings_;
  const std::unique_ptr<Clipboard> clipboard_;
  uint64_t copy_until_ = 0, paste_until_ = 0;  // while the iPhone owes an answer, 0 = it does not
  int unanswered_pastes_ = 0;
  SDL_Window* window_ = nullptr;
  SDL_Renderer* renderer_ = nullptr;
  SDL_Texture *picture_ = nullptr, *text_ = nullptr, *bar_ = nullptr, *label_ = nullptr, *notice_image_ = nullptr, *panel_ = nullptr;
  int picture_w_ = 0, picture_h_ = 0;
  bool picture_full_range_ = false, has_picture_ = false, minimized_ = false, dirty_ = true, quit_ = false;
  std::string drawn_status_;
  std::optional<BarLook> drawn_bar_;  // what bar_ shows; none: draw it anew
  std::wstring drawn_label_;
  std::optional<UiLayout> ui_;
  float scale_ = 1;
  bool dark_ = false;
  HitResult hover_, pressed_;  // on the bar or the settings
  bool settings_open_ = false;
  std::optional<Hit> menu_;
  struct SettingsLook {
    Settings settings;
    HitResult hover;
    bool operator==(const SettingsLook&) const = default;
  };
  std::optional<SettingsLook> drawn_settings_;  // what panel_ shows; none: draw it anew
  std::shared_ptr<FolderReply> folder_reply_;   // while the folder window is open
  bool on_picture_ = false;                      // the left button went down on the picture
  bool place_restored_ = false;                  // the window still has the size it was opened with
  bool shot_wanted_ = false, shot_in_script_ = false;
  WakeButton wake_;
  std::wstring notice_, drawn_notice_;
  uint64_t notice_until_ = 0;
  struct Saved {
    std::filesystem::path path;
    std::wstring error;  // empty if it worked
  };
  std::vector<std::future<Saved>> saving_;
  std::atomic<bool> notified_{false};
  std::unique_ptr<Session> session_;
  Status status_ = Status::Connecting;
  int rotation_ = 0;
  PhoneSize size_;
  InputMapper mapper_;
  InputMapper::Out out_;
  Rect area_;
  Stats stats_;
  TouchMeter meter_;
  uint64_t title_at_ = 0, began_ = 0;
  int shown_ = 0;
  std::vector<ScriptLine> script_;
  size_t script_next_ = 0;
};

Window::~Window() {
  saving_.clear();  // waits: a picture must not end half written
  session_.reset();
  if (window_) {
    SDL_RemoveEventWatch(on_expose, this);
    SDL_SetWindowsMessageHook(nullptr, nullptr);
  }
  for (SDL_Texture* t : {text_, bar_, label_, notice_image_, panel_, picture_}) SDL_DestroyTexture(t);
  SDL_DestroyRenderer(renderer_);
  SDL_DestroyWindow(window_);
  SDL_Quit();
}

bool Window::open() {
  SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");  // the click that activates the window also counts
  if (!SDL_Init(SDL_INIT_VIDEO)) return false;
  window_ = SDL_CreateWindow("icrcpy", static_cast<int>(kFirstWidth), static_cast<int>(kFirstHeight),
                             SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!window_) return false;
  renderer_ = SDL_CreateRenderer(window_, nullptr);
  if (!renderer_) return false;
  SDL_SetRenderVSync(renderer_, 0);
  if (const float s = SDL_GetWindowDisplayScale(window_); s > 0) scale_ = s;
  SDL_SetWindowMinimumSize(window_, static_cast<int>(units(kMinWidth)), static_cast<int>(units(kMinHeight)));
  mapper_.set_right_button(settings_.right_button);
  restore_place();
  apply_theme();
  layout();
  SDL_StopTextInput(window_);  // the iPhone composes Hangul, not the PC
  SDL_SetWindowsMessageHook(on_message, this);
  SDL_AddEventWatch(on_expose, this);
  return true;
}

void Window::restore_place() {
  std::vector<WindowPlace> displays;
  int count = 0;
  if (SDL_DisplayID* ids = SDL_GetDisplays(&count)) {
    for (int i = 0; i < count; i++)
      if (SDL_Rect r; SDL_GetDisplayUsableBounds(ids[i], &r)) displays.push_back({r.x, r.y, r.w, r.h});
    SDL_free(ids);
  }
  SDL_SetWindowAlwaysOnTop(window_, settings_.pinned);
  place_restored_ = settings_.pinned && settings_.place && place_is_visible(*settings_.place, displays);
  if (place_restored_) {
    SDL_SetWindowSize(window_, settings_.place->w, settings_.place->h);
    SDL_SetWindowPosition(window_, settings_.place->x, settings_.place->y);
  } else {
    SDL_SetWindowSize(window_, static_cast<int>(units(kFirstWidth)), static_cast<int>(units(kFirstHeight)));
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  }
  SDL_SyncWindow(window_);
  remember_place();
}

// Keeps the place of the normal window, not that of a maximized or minimized one.
void Window::remember_place() {
  if (window_is(SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)) return;
  WindowPlace p;
  if (SDL_GetWindowPosition(window_, &p.x, &p.y) && SDL_GetWindowSize(window_, &p.w, &p.h)) settings_.place = p;
}

void Window::save() {
  Settings s = settings_;
  if (!s.pinned) s.place.reset();
  if (!save_settings(settings_path_, s)) show_notice(tr(lang(), Str::SettingsNotSaved));
}

void Window::apply_theme() {
  dark_ = settings_.theme == ThemeChoice::Dark ||
          (settings_.theme == ThemeChoice::System && SDL_GetSystemTheme() == SDL_SYSTEM_THEME_DARK);
  if (auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window_),
                                                           SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))) {
    const BOOL dark = dark_;
    DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
  }
  drawn_bar_.reset();
  drawn_settings_.reset();
  drawn_label_.clear();
  drawn_notice_.clear();
  dirty_ = true;
}

// Korean keyboards send the Hangul key with differing scan codes (often as right Alt),
// but always with this virtual key.
bool Window::on_message(void* self, MSG* m) {
  if (m->wParam != VK_HANGUL || static_cast<Window*>(self)->settings_open_) return true;
  const bool down = m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN;
  if (!down && m->message != WM_KEYUP && m->message != WM_SYSKEYUP) return true;
  auto* w = static_cast<Window*>(self);
  w->mapper_.key(kHangulUsage, down, down && (m->lParam & (1 << 30)), w->out_);
  w->flush();
  SDL_Event wake{};  // the message ends here, but the main loop has to time the release
  wake.type = SDL_EVENT_USER;
  SDL_PushEvent(&wake);
  return false;
}

// Windows does not return to our loop while the user drags the window edge.
bool Window::on_expose(void* self, SDL_Event* e) {
  if (e->type == SDL_EVENT_WINDOW_EXPOSED && SDL_IsMainThread()) {
    auto* w = static_cast<Window*>(self);
    w->update();
    w->dirty_ = true;
    w->render();
  }
  return true;
}

void Window::load_script() {
  std::ifstream file(options_.script);
  for (std::string text; std::getline(file, text);) {
    std::istringstream in(text);
    ScriptLine l;
    uint64_t ms = 0;
    in >> ms >> l.command;
    if (l.command != "press" && l.command != "release" && l.command != "folder") in >> l.a >> l.b;
    l.at_us = ms * 1000;
    if (l.command == "press" || l.command == "release" || l.command == "folder") {
      std::getline(in >> std::ws, l.name);
    }
    shot_in_script_ |= l.command == "shot";
    script_.push_back(l);
  }
}

void Window::run_script() {
  while (script_next_ < script_.size() && now_us() - began_ >= script_[script_next_].at_us) {
    const ScriptLine& l = script_[script_next_++];
    // Positions are relative to the area left of the bar.
    const float density = SDL_GetWindowPixelDensity(window_), w = ui_->picture().w / density, h = ui_->picture().h / density;
    if (l.command == "shot") {
      shot_wanted_ = dirty_ = true;
      continue;
    }
    if (l.command == "folder") {  // as if chosen in the folder window
      folder_reply_ = std::make_shared<FolderReply>();
      const char* const chosen[] = {l.name.c_str(), nullptr};
      on_folder(new std::shared_ptr<FolderReply>(folder_reply_), chosen, 0);
      continue;
    }
    SDL_Event e{};
    if (l.command == "press" || l.command == "release") {
      const std::map<std::string, Hit> names{
          {"pin", Hit::Pin},           {"camera", Hit::Camera}, {"home", Hit::Home},
          {"lock", Hit::Lock},         {"gear", Hit::Gear},     {"language", Hit::Language},
          {"theme", Hit::Theme},       {"right-button", Hit::RightButton}};
      const auto name = names.find(l.name);
      const bool in_settings = name != names.end() && ui_->row(name->second).w > 0;
      const Rect r = name == names.end() ? ui_->option(l.name.back() - '0')  // "option0" and so on
                     : in_settings       ? ui_->row(name->second)
                                         : ui_->button(name->second);
      e.type = l.command == "press" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
      e.button.button = SDL_BUTTON_LEFT;
      e.button.down = l.command == "press";
      e.button.x = (r.x + r.w / 2) / density;
      e.button.y = (r.y + r.h / 2) / density;
      handle(e);
      continue;
    }
    if (l.command == "down" || l.command == "up" || l.command == "right-down" || l.command == "right-up") {
      e.button.down = l.command.ends_with("down");
      e.type = e.button.down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
      e.button.button = l.command.starts_with("right") ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
      e.button.x = l.a * w;
      e.button.y = l.b * h;
    } else if (l.command == "move") {
      e.type = SDL_EVENT_MOUSE_MOTION;
      e.motion.x = l.a * w;
      e.motion.y = l.b * h;
    } else if (l.command == "key") {
      e.type = l.b != 0 ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
      e.key.scancode = static_cast<SDL_Scancode>(l.a);
      e.key.down = l.b != 0;
    } else {
      e.type = l.command == "focus-lost" ? SDL_EVENT_WINDOW_FOCUS_LOST
               : l.command == "minimize" ? SDL_EVENT_WINDOW_MINIMIZED
               : l.command == "restore"  ? SDL_EVENT_WINDOW_RESTORED
                                         : SDL_EVENT_QUIT;
    }
    handle(e);
  }
}

void Window::flush() {
  if (!out_.empty() && session_) session_->send(std::exchange(out_, {}));
  out_.clear();
}
void Window::release() {
  mapper_.release_all(out_);
  paste_until_ = 0;  // nobody waits for it any more
  wake_.cancel(out_);
  pressed_ = {};
  on_picture_ = false;
  flush();
}

void Window::layout() {
  int w = 0, h = 0;
  if (!minimized_) SDL_GetWindowSizeInPixels(window_, &w, &h);
  if (const float s = SDL_GetWindowDisplayScale(window_); s > 0) scale_ = s;
  ui_.emplace(w, h, scale_, UiState{!window_is(SDL_WINDOW_FULLSCREEN), settings_open_, menu_});
  area_ = fit(static_cast<int>(ui_->picture().w), h, size_.width, size_.height, rotation_);
  hover_ = {};
  drawn_bar_.reset();
  drawn_settings_.reset();
  drawn_notice_.clear();  // it is as wide as the picture allows
  mapper_.set_layout(area_, rotation_, out_);
  flush();
  dirty_ = true;
}

void Window::hover_at(Point p) {
  const HitResult now = on_picture_ ? HitResult{} : ui_->at(p);  // a drag may pass over the bar
  if (now == hover_) return;
  hover_ = now;
  dirty_ = true;
}

void Window::left_button(bool down, Point p) {
  SDL_CaptureMouse(down);  // keep drags that leave the window
  const HitResult at = ui_->at(p);
  if (down && settings_open_ && menu_ && at.hit != Hit::Option) {
    const bool same = at.hit == *menu_;
    show_menu({});
    if (same) return;
  }
  if (down && (settings_open_ || (ui_->bar().w > 0 && p.x >= ui_->bar().x))) {
    pressed_ = at;
    if (at.hit == Hit::Home && live() && !settings_open_) mapper_.home_button(true, out_);  // held as long as the mouse
    return;
  }
  if (!down && pressed_.hit != Hit::None) {
    const HitResult pressed = std::exchange(pressed_, {});
    mapper_.home_button(false, out_);
    if (at == pressed) click(pressed);
    return;
  }
  on_picture_ = down;
  mapper_.mouse_button(SDL_BUTTON_LEFT, down, p, out_);
}

void Window::click(HitResult at) {
  switch (at.hit) {
    case Hit::Pin:
      settings_.pinned = !settings_.pinned;
      SDL_SetWindowAlwaysOnTop(window_, settings_.pinned);
      remember_place();
      save();
      break;
    case Hit::Lock:
      if (live() && !settings_open_) wake_.press(status_ == Status::Streaming, now_us(), out_);
      break;
    case Hit::Camera:
      if (!settings_open_) take_screenshot();
      break;
    case Hit::Gear: open_settings(!settings_open_); break;
    case Hit::Language:
    case Hit::Theme:
    case Hit::RightButton: show_menu(at.hit); break;
    case Hit::Option: choose(*menu_, at.option); break;
    case Hit::Folder: choose_folder(); break;
    default: break;
  }
  dirty_ = true;
}

// While the settings are open, nothing the user does goes to the iPhone.
void Window::open_settings(bool open) {
  release();
  settings_open_ = open;
  show_menu({});
}
void Window::show_menu(std::optional<Hit> menu) {
  menu_ = menu;
  layout();
}

void Window::choose(Hit row, int option) {
  if (row == Hit::Language) settings_.language = static_cast<LanguageChoice>(option);
  if (row == Hit::Theme) settings_.theme = static_cast<ThemeChoice>(option);
  if (row == Hit::RightButton) settings_.right_button = static_cast<RightButton>(option);
  mapper_.set_right_button(settings_.right_button);
  apply_theme();
  show_menu({});
  save();
}

void Window::choose_folder() {
  if (folder_reply_) return;  // its window is open already
  folder_reply_ = std::make_shared<FolderReply>();
  // Start where the pictures go, or as near as there is a folder.
  std::filesystem::path start = settings_.screenshot_dir.empty() ? default_screenshot_dir()
                                                                 : std::filesystem::path(settings_.screenshot_dir);
  std::error_code ignored;
  while (!std::filesystem::is_directory(start, ignored) && start.has_relative_path()) start = start.parent_path();
  const std::u8string from = start.u8string();
  SDL_ShowOpenFolderDialog(on_folder, new std::shared_ptr<FolderReply>(folder_reply_), window_,
                           reinterpret_cast<const char*>(from.c_str()), false);
}

void Window::take_folder() {
  if (!folder_reply_) return;
  std::wstring folder;
  bool failed = false;
  {
    std::lock_guard lock(folder_reply_->mutex);
    if (!folder_reply_->done) return;
    failed = folder_reply_->failed;
    folder = folder_reply_->folder;
  }
  folder_reply_.reset();
  if (failed) return show_notice(tr(lang(), Str::NoFolderDialog));
  if (folder.empty()) return;
  settings_.screenshot_dir = folder;
  save();
  dirty_ = true;
}

void Window::act(Action a) {
  switch (a) {
    case Action::None: break;
    case Action::ToggleFullscreen: SDL_SetWindowFullscreen(window_, !window_is(SDL_WINDOW_FULLSCREEN)); break;
    case Action::Screenshot: take_screenshot(); break;
    case Action::Copy: copy(); break;
    case Action::Paste: paste(); break;
  }
}

void Window::copy() {
  if (!live()) return;
  IosmControl watch{};
  watch.type = IOSM_CLIP_WATCH;
  out_.push_back(watch);  // before the keys, so that the change cannot be missed
  mapper_.command(kLetterC, out_);
  copy_until_ = now_us() + kCopyWaitUs;
}

void Window::paste() {
  if (!live()) return;
  const ClipboardText pc = clipboard_->get();
  mapper_.wait_for_paste();
  if (pc.state == ClipboardText::State::None) return end_paste(true);  // the iPhone's own clipboard
  const std::string text = to_phone_text(pc.text);
  if (pc.state == ClipboardText::State::Failed || text.size() > IOSM_MAX_CLIP) {
    show_notice(tr(lang(), text.empty() ? Str::ClipboardFailed : Str::ClipboardTooLarge));
    return end_paste(false);
  }
  flush();
  session_->set_clipboard(text);
  unanswered_pastes_++;
  paste_until_ = now_us() + kPasteWaitUs;
}
void Window::end_paste(bool ok) {
  paste_until_ = 0;
  mapper_.paste_ready(ok, out_);
}

void Window::take_clips(uint64_t now) {
  while (auto r = session_->take_clip()) {
    switch (r->kind) {
      case ClipReply::Kind::Text:
        if (std::exchange(copy_until_, 0) && !clipboard_->set(to_phone_text(r->text)))
          show_notice(tr(lang(), Str::ClipboardFailed));
        break;
      case ClipReply::Kind::TooLarge:
        if (std::exchange(copy_until_, 0)) show_notice(tr(lang(), Str::ClipboardTooLarge));
        break;
      case ClipReply::Kind::Unchanged:
      case ClipReply::Kind::NoText: copy_until_ = 0; break;  // the PC keeps what it has
      case ClipReply::Kind::SetDone:
      case ClipReply::Kind::SetFailed: {
        unanswered_pastes_ = std::max(0, unanswered_pastes_ - 1);
        if (unanswered_pastes_ || !paste_until_) break;  // the answer to one that was given up
        const bool ok = r->kind == ClipReply::Kind::SetDone;
        if (!ok) show_notice(tr(lang(), Str::ClipboardFailed));
        end_paste(ok);
        break;
      }
    }
  }
  const bool copy_late = copy_until_ && now >= copy_until_, paste_late = paste_until_ && now >= paste_until_;
  if (copy_late) copy_until_ = 0;
  if (paste_late) end_paste(false);
  if (copy_late || paste_late) show_notice(tr(lang(), Str::ClipboardFailed));
}

void Window::take_screenshot() {
  if (status_ == Status::ScreenOff) return show_notice(tr(lang(), Str::NotSavedScreenOff));
  if (status_ != Status::Streaming || !has_picture_) return show_notice(tr(lang(), Str::NotSavedDisconnected));
  const bool side = rotation_ == 90 || rotation_ == 270;
  const int w = side ? size_.height : size_.width, h = side ? size_.width : size_.height;
  SDL_Surface* image = nullptr;
  if (SDL_Texture* target = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_TARGET, w, h)) {
    SDL_SetRenderTarget(renderer_, target);
    draw_picture({0, 0, static_cast<float>(w), static_cast<float>(h)});
    image = SDL_RenderReadPixels(renderer_, nullptr);
    SDL_SetRenderTarget(renderer_, nullptr);
    SDL_DestroyTexture(target);
  }
  if (!image) {
    std::fprintf(stderr, "screenshot: %s\n", SDL_GetError());
    return show_notice(tr(lang(), Str::NotSaved) + std::wstring(tr(lang(), Str::NoPicture)));
  }
  const std::filesystem::path dir = settings_.screenshot_dir.empty() ? default_screenshot_dir()
                                                                         : std::filesystem::path(settings_.screenshot_dir);
  const std::time_t now = std::time(nullptr);
  const std::tm local = *std::localtime(&now);
  // Packing a PNG takes many frames' time, so the picture goes on meanwhile.
  saving_.push_back(std::async(std::launch::async, [image, dir, local, lang = lang()] {
    Saved out;
    const NewFile file = new_screenshot_file(dir, local);
    if (file.path.empty()) {
      out.error = windows_error(lang, file.error);
    } else {
      const std::u8string name = file.path.u8string();
      if (SDL_SavePNG(image, reinterpret_cast<const char*>(name.c_str()))) {
        out.path = file.path;
      } else {
        out.error = tr(lang, Str::WriteFailed);
        std::error_code ignored;
        std::filesystem::remove(file.path, ignored);
      }
    }
    SDL_DestroySurface(image);
    return out;
  }));
}

void Window::finish_screenshots() {
  for (auto it = saving_.begin(); it != saving_.end();) {
    if (it->wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
      ++it;
      continue;
    }
    const Saved s = it->get();
    it = saving_.erase(it);
    if (s.error.empty()) {
      show_notice(tr(lang(), Str::Saved) + s.path.filename().wstring());
    } else {
      std::fprintf(stderr, "screenshot not saved\n");
      show_notice(tr(lang(), Str::NotSaved) + s.error);
    }
  }
}

void Window::show_notice(std::wstring text) {
  notice_ = std::move(text);
  notice_until_ = now_us() + kNoticeUs;
  dirty_ = true;
}

void Window::handle(const SDL_Event& e) {
  switch (e.type) {
    case SDL_EVENT_QUIT:
      quit_ = true;
      break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      release();
      break;
    case SDL_EVENT_WINDOW_MINIMIZED:
      release();
      minimized_ = true;
      layout();
      break;
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
      minimized_ = false;
      layout();
      break;
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
      layout();
      SDL_SetWindowMinimumSize(window_, static_cast<int>(units(kMinWidth)), static_cast<int>(units(kMinHeight)));
      break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
      layout();
      break;
    case SDL_EVENT_WINDOW_MOVED:
    case SDL_EVENT_WINDOW_RESIZED:
      remember_place();
      break;
    case SDL_EVENT_SYSTEM_THEME_CHANGED:
      apply_theme();
      break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
      if (std::exchange(hover_, {}).hit != Hit::None) dirty_ = true;
      break;
    case SDL_EVENT_WINDOW_EXPOSED:
      dirty_ = true;
      break;
    case SDL_EVENT_RENDER_DEVICE_RESET:
    case SDL_EVENT_RENDER_TARGETS_RESET:
      SDL_DestroyTexture(std::exchange(picture_, nullptr));
      SDL_DestroyTexture(std::exchange(text_, nullptr));
      drawn_bar_.reset();
      drawn_settings_.reset();
      drawn_label_.clear();
      drawn_notice_.clear();
      has_picture_ = false;
      drawn_status_.clear();
      dirty_ = true;
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      if (benching_) break;
      if (const Point p = pixel(e.button.x, e.button.y); e.button.button == SDL_BUTTON_LEFT) left_button(e.button.down, p);
      else if (!e.button.down || (!settings_open_ && (ui_->bar().w <= 0 || p.x < ui_->bar().x)))
        act(mapper_.mouse_button(e.button.button, e.button.down, p, out_));
      break;
    case SDL_EVENT_MOUSE_MOTION:
      if (benching_) break;
      mapper_.mouse_move(pixel(e.motion.x, e.motion.y), out_);
      hover_at(pixel(e.motion.x, e.motion.y));
      break;
    case SDL_EVENT_MOUSE_WHEEL:
      if (!benching_ && !settings_open_)
        mapper_.wheel(-e.wheel.x, e.wheel.y, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0,
                      pixel(e.wheel.mouse_x, e.wheel.mouse_y), now_us(), out_);
      break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
      if (settings_open_) {
        if (e.key.scancode != SDL_SCANCODE_ESCAPE || !e.key.down || e.key.repeat) break;
        if (menu_) show_menu({});
        else open_settings(false);
        break;
      }
      // SDL scancodes are USB HID keyboard usages in this range.
      if (e.key.scancode < 4 || e.key.scancode > static_cast<int>(kLastKeyUsage)) break;
      act(mapper_.key(e.key.scancode, e.key.down, e.key.repeat, out_));
      break;
    default:
      break;
  }
  flush();
}

void Window::resize_to_phone() {
  if (window_is(SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) return;
  SDL_Rect usable{0, 0, 1280, 720};
  SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window_), &usable);
  int w = 0, h = 0;
  SDL_GetWindowSize(window_, &w, &h);
  const int bar = static_cast<int>(units(static_cast<float>(bar_width(1, false))));
  const bool side = rotation_ == 90 || rotation_ == 270;
  const bool restored = std::exchange(place_restored_, false);
  if (restored && (w - bar > h) == side) return;  // opened just as the user left it
  const float phone_w = static_cast<float>(side ? size_.height : size_.width),
              phone_h = static_cast<float>(side ? size_.width : size_.height);
  // Keep the long edge the user chose; at first, the phone's own size.
  const float long_edge = area_.w > 0 || restored ? static_cast<float>(std::max(w - bar, h)) : std::max(phone_w, phone_h);
  float scale = long_edge / std::max(phone_w, phone_h);
  scale = std::min({scale, (static_cast<float>(usable.w) * 0.85f - static_cast<float>(bar)) / phone_w,
                    static_cast<float>(usable.h) * 0.85f / phone_h});
  const int new_w = static_cast<int>(phone_w * scale) + bar, new_h = static_cast<int>(phone_h * scale);
  int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED;
  if (settings_.pinned) {  // stay where the user put it, but on the display
    int title = 0;
    SDL_GetWindowBordersSize(window_, &title, nullptr, nullptr, nullptr);
    SDL_GetWindowPosition(window_, &x, &y);
    x = std::max(usable.x, std::min(x, usable.x + usable.w - new_w));
    y = std::max(usable.y + title, std::min(y, usable.y + usable.h - new_h));
  }
  SDL_SetWindowSize(window_, new_w, new_h);
  SDL_SetWindowPosition(window_, x, y);
  SDL_SyncWindow(window_);
}

void Window::update() {
  if (!session_) return;
  notified_ = false;
  const Status status = session_->status();
  const PhoneSize size = session_->phone_size();
  const int rotation = session_->rotation();
  const bool live = status == Status::Streaming || status == Status::ScreenOff;
  if (status != status_) {
    if (!live) {
      release();
      copy_until_ = paste_until_ = 0;
      unanswered_pastes_ = 0;
      has_picture_ = false;
    }
    status_ = status;
    if (live) wake_.screen_changed(status == Status::Streaming, now_us());
    dirty_ = true;
  }
  if (live && (size.width != size_.width || size.height != size_.height || rotation != rotation_)) {
    // Lift the finger before anything changes its meaning.
    mapper_.set_layout(area_, rotation, out_);
    flush();
    size_ = size;
    rotation_ = rotation;
    resize_to_phone();
    layout();
  }
  if (auto t = session_->take_touch()) meter_.on_touch(*t);
  if (!live) return;  // a picture that is early waits: a still iPhone would not send another
  auto f = session_->take_frame();
  if (!f) return;
  upload(*f->frame);
  dirty_ = true;
  render();
  if (minimized_) return;
  const uint64_t shown = now_us();
  shown_++;
  if (auto offset = session_->clock_offset_us()) stats_.add_frame(f->timing, shown, *offset);
  if (auto latency = meter_.on_frame(f->timing.start_us, shown)) stats_.add_touch(shown, *latency);
}

void Window::upload(const AVFrame& f) {
  const bool full = f.color_range == AVCOL_RANGE_JPEG || f.format == AV_PIX_FMT_YUVJ420P;
  if (!picture_ || f.width != picture_w_ || f.height != picture_h_ || full != picture_full_range_) {
    SDL_DestroyTexture(picture_);
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_IYUV);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STREAMING);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_COLORSPACE_NUMBER,
                          full ? SDL_COLORSPACE_BT709_FULL : SDL_COLORSPACE_BT709_LIMITED);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, f.width);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, f.height);
    picture_ = SDL_CreateTextureWithProperties(renderer_, p);
    SDL_DestroyProperties(p);
    picture_w_ = f.width;
    picture_h_ = f.height;
    picture_full_range_ = full;
  }
  has_picture_ = picture_ && SDL_UpdateYUVTexture(picture_, nullptr, f.data[0], f.linesize[0], f.data[1], f.linesize[1],
                                                  f.data[2], f.linesize[2]);
}

void Window::draw_status(const Rect& where) {
  const wchar_t* message = status_message(lang(), status_);
  if (!*message) return;
  const int w = static_cast<int>(where.w), h = static_cast<int>(where.h);
  const int font = std::clamp(std::min(w, h) / 20, 14, 40);
  const std::string wanted = status_name(status_) + (" " + std::to_string(w)) + "x" + std::to_string(h) +
                             (lang() == Lang::Ko ? " ko" : " en");
  if (wanted != drawn_status_ || !text_) {
    SDL_DestroyTexture(text_);
    text_ = make_texture(renderer_, render_text(message, w * 8 / 10, font));
    if (!text_) return;
    drawn_status_ = wanted;
  }
  const Color c = palette(dark_).text;
  SDL_SetTextureColorMod(text_, c.r, c.g, c.b);
  float tw = 0, th = 0;
  SDL_GetTextureSize(text_, &tw, &th);
  const SDL_FRect at{std::floor((where.w - tw) / 2), std::floor((where.h - th) / 2), tw, th};
  SDL_RenderTexture(renderer_, text_, nullptr, &at);
}

// Painted only when it changes: this must not slow the picture down.
void Window::draw_bar() {
  const Rect bar = ui_->bar();
  if (bar.w <= 0) return;
  const BarLook look{hover_.hit, settings_.pinned, status_ != Status::ScreenOff, live() && !settings_open_};
  if (!drawn_bar_ || *drawn_bar_ != look) {
    SDL_DestroyTexture(bar_);
    bar_ = make_texture(renderer_, paint_bar(*ui_, palette(dark_), scale_, look));
    drawn_bar_ = look;
  }
  const SDL_FRect at{bar.x, bar.y, bar.w, bar.h};
  if (bar_) SDL_RenderTexture(renderer_, bar_, nullptr, &at);
}

// Names the button under the mouse.
void Window::draw_label(int width, int height) {
  const bool on = status_ != Status::ScreenOff;
  std::wstring text;
  switch (hover_.hit) {
    case Hit::Pin: text = tr(lang(), Str::Pin); break;
    case Hit::Camera: text = tr(lang(), Str::Screenshot); break;
    case Hit::Home: text = std::wstring(tr(lang(), Str::Home)) + L"  " + tr(lang(), Str::HomeKeys); break;
    // Left Alt+P only turns the screen on, waking also unlocks.
    case Hit::Lock: text = on ? std::wstring(tr(lang(), Str::Lock)) + L"  " + tr(lang(), Str::LockKeys) : tr(lang(), Str::Wake); break;
    case Hit::Gear: text = tr(lang(), Str::Settings); break;
    default: return;
  }
  if (text != drawn_label_ || !label_) {
    SDL_DestroyTexture(label_);
    label_ = make_texture(renderer_, paint_label(text, palette(dark_), scale_));
    if (!label_) return;
    drawn_label_ = text;
  }
  float w = 0, h = 0;
  SDL_GetTextureSize(label_, &w, &h);
  const Rect b = ui_->button(hover_.hit);
  const float right = std::min(static_cast<float>(width), ui_->bar().x - std::round(kLabelGap * scale_));
  const SDL_FRect at{std::max(0.f, right - w), std::clamp(std::round(b.y + (b.h - h) / 2), 0.f, std::max(0.f, static_cast<float>(height) - h)), w, h};
  SDL_RenderTexture(renderer_, label_, nullptr, &at);
}

void Window::draw_settings() {
  const Rect where = ui_->picture();
  const SettingsLook look{settings_, hover_};
  if (!drawn_settings_ || *drawn_settings_ != look) {
    SDL_DestroyTexture(panel_);
    panel_ = make_texture(renderer_, paint_settings(*ui_, palette(dark_), scale_, lang(), settings_, hover_));
    drawn_settings_ = look;
  }
  const SDL_FRect at{where.x, where.y, where.w, where.h};
  if (panel_) SDL_RenderTexture(renderer_, panel_, nullptr, &at);
}

void Window::draw_notice() {
  if (notice_.empty()) return;
  const Rect where = ui_->picture();
  if (notice_ != drawn_notice_ || !notice_image_) {
    const int room = static_cast<int>(where.w - 2 * std::round(kNoticeGap * scale_));
    SDL_DestroyTexture(notice_image_);
    notice_image_ = make_texture(renderer_, paint_label(notice_, palette(dark_), scale_, std::max(1, room)));
    if (!notice_image_) return;
    drawn_notice_ = notice_;
  }
  float w = 0, h = 0;
  SDL_GetTextureSize(notice_image_, &w, &h);
  const SDL_FRect at{std::floor((where.w - w) / 2), std::max(0.f, where.h - h - std::round(kNoticeGap * scale_)), w, h};
  SDL_RenderTexture(renderer_, notice_image_, nullptr, &at);
}

void Window::draw_picture(const Rect& where) {
  // SDL turns the texture around the centre of its unturned rectangle.
  const bool side = rotation_ == 90 || rotation_ == 270;
  const float w = side ? where.h : where.w, h = side ? where.w : where.h;
  const SDL_FRect at{where.x + (where.w - w) / 2, where.y + (where.h - h) / 2, w, h};
  SDL_RenderTextureRotated(renderer_, picture_, nullptr, &at, rotation_, nullptr, SDL_FLIP_NONE);
}

void Window::render() {
  if (!dirty_ || minimized_) return;
  dirty_ = false;
  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(window_, &w, &h);
  if (w <= 0 || h <= 0) return;
  const bool showing = has_picture_ && status_ == Status::Streaming && !settings_open_;
  const Color behind = showing ? Color{0, 0, 0} : palette(dark_).background;
  SDL_SetRenderDrawColor(renderer_, behind.r, behind.g, behind.b, 255);
  SDL_RenderClear(renderer_);
  if (showing) {
    draw_picture(area_);
  }
  if (settings_open_) draw_settings();
  else draw_status(ui_->picture());
  draw_bar();
  draw_label(w, h);
  draw_notice();
  if (!options_.screenshot.empty() && (shot_wanted_ || (!shot_in_script_ && shown_ >= kScreenshotFrame))) {
    if (SDL_Surface* s = SDL_RenderReadPixels(renderer_, nullptr)) {
      SDL_SaveBMP(s, options_.screenshot.c_str());
      SDL_DestroySurface(s);
    }
    if (!std::exchange(shot_wanted_, false)) quit_ = true;
  }
  SDL_RenderPresent(renderer_);
}

int Window::run() {
  if (!options_.script.empty()) load_script();
  if (!open()) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "icrcpy", SDL_GetError(), nullptr);
    return 1;
  }
  const Uint32 wake_event = SDL_RegisterEvents(1);
  session_ = std::make_unique<Session>(options_.mux_port, options_.udid, [this, wake_event] {
    if (notified_.exchange(true)) return;  // one wake-up is enough
    SDL_Event e{};
    e.type = wake_event;
    SDL_PushEvent(&e);
  });
  began_ = now_us();
  const bool timed = benching_ || !script_.empty() || options_.exit_after > 0;
  while (!quit_) {
    const Sint32 wait = mapper_.needs_tick() || wake_.needs_tick() || !saving_.empty() || copy_until_ || paste_until_ || timed ? (benching_ ? 2 : 10) : options_.stats || !notice_.empty() ? 500 : 1000;
    SDL_Event e;
    bool has = SDL_WaitEventTimeout(&e, wait);
    while (has && !quit_) {
      if (e.type != wake_event) handle(e);
      has = SDL_PollEvent(&e);
    }
    update();
    run_script();
    const uint64_t t = now_us();  // after everything that may have started a timer
    take_clips(t);
    act(mapper_.tick(t, out_));
    wake_.tick(t, out_);
    finish_screenshots();
    take_folder();
    if (!notice_.empty() && t >= notice_until_) {
      notice_.clear();
      dirty_ = true;
    }
    if (benching_ && status_ == Status::Streaming && !minimized_) {
      bench_.tick(t, mapper_, area_, out_);
      if (bench_.finished(t)) quit_ = true;
    }
    flush();
    render();
    if (options_.stats && t - title_at_ >= 1'000'000) {
      title_at_ = t;
      const std::string title = stats_.title(t);
      SDL_SetWindowTitle(window_, title.empty() ? "icrcpy" : title.c_str());
    }
    if (options_.exit_after > 0 && static_cast<double>(t - began_) >= options_.exit_after * 1e6) quit_ = true;
  }
  release();
  if (settings_.pinned) save();
  if (options_.stats || benching_) std::printf("%s", stats_.summary().c_str());
  return 0;
}
}  // namespace

int run_window(const Options& options) { return Window(options).run(); }
