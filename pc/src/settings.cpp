#include "settings.h"

#include <windows.h>

#include <shlobj.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace {
// In the order of the enums.
constexpr std::string_view kLanguages[] = {"system", "ko", "en"}, kThemes[] = {"system", "light", "dark"},
                           kRightButtons[] = {"home", "screenshot"}, kSwitch[] = {"0", "1"};
constexpr int kTitleHeight = 32, kGrabWidth = 100, kGrabHeight = 16;

template <typename T, size_t N>
void choose(std::string_view value, const std::string_view (&names)[N], T& out) {
  const auto it = std::find(std::begin(names), std::end(names), value);
  if (it != std::end(names)) out = static_cast<T>(it - std::begin(names));
}

std::wstring to_wide(std::string_view s) {  // empty if this is not UTF-8
  const int size = static_cast<int>(s.size());
  std::wstring out(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), size, nullptr, 0)), 0);
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), size, out.data(), static_cast<int>(out.size()));
  return out;
}
std::string to_utf8(const std::wstring& s) {
  const int size = static_cast<int>(s.size());
  std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, s.data(), size, nullptr, 0, nullptr, nullptr)), 0);
  WideCharToMultiByte(CP_UTF8, 0, s.data(), size, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
  return out;
}

std::optional<WindowPlace> parse_place(std::string_view s) {
  int v[4];
  const char *p = s.data(), *end = p + s.size();
  for (int i = 0; i < 4; i++) {
    if (i && (p == end || *p++ != ',')) return {};
    const auto r = std::from_chars(p, end, v[i]);
    if (r.ec != std::errc{} || v[i] < -100'000 || v[i] > 100'000) return {};
    p = r.ptr;
  }
  if (p != end || v[2] <= 0 || v[3] <= 0) return {};
  return WindowPlace{v[0], v[1], v[2], v[3]};
}

int shared(int a, int a_size, int b, int b_size) { return std::min(a + a_size, b + b_size) - std::max(a, b); }
}  // namespace

Settings parse_settings(std::string_view text) {
  Settings s;
  if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);  // Notepad may add this
  while (!text.empty()) {
    std::string_view line = text.substr(0, text.find('\n'));
    text.remove_prefix(std::min(text.size(), line.size() + 1));
    if (line.ends_with('\r')) line.remove_suffix(1);
    const size_t equals = line.find('=');
    if (equals == line.npos) continue;
    const std::string_view name = line.substr(0, equals), value = line.substr(equals + 1);
    if (name == "language") choose(value, kLanguages, s.language);
    else if (name == "theme") choose(value, kThemes, s.theme);
    else if (name == "right_button") choose(value, kRightButtons, s.right_button);
    else if (name == "pinned") choose(value, kSwitch, s.pinned);
    else if (name == "window") s.place = parse_place(value);
    else if (name == "screenshot_dir") {
      const std::wstring dir = to_wide(value);
      if (fs::path(dir).is_absolute()) s.screenshot_dir = dir;
    }
  }
  return s;
}

std::string format_settings(const Settings& s) {
  std::string out;
  auto line = [&](std::string_view name, std::string_view value) { out.append(name).append("=").append(value).append("\r\n"); };
  line("language", kLanguages[static_cast<int>(s.language)]);
  line("theme", kThemes[static_cast<int>(s.theme)]);
  line("right_button", kRightButtons[static_cast<int>(s.right_button)]);
  line("screenshot_dir", to_utf8(s.screenshot_dir));
  line("pinned", kSwitch[s.pinned]);
  if (s.place)
    line("window", std::to_string(s.place->x) + "," + std::to_string(s.place->y) + "," + std::to_string(s.place->w) + "," +
                       std::to_string(s.place->h));
  return out;
}

fs::path default_settings_path() {
  fs::path out;
  PWSTR folder = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &folder))) out = fs::path(folder) / L"icrcpy" / L"settings.ini";
  CoTaskMemFree(folder);
  return out;
}

Settings load_settings(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return parse_settings(std::string(std::istreambuf_iterator<char>(in), {}));
}

bool save_settings(const fs::path& file, const Settings& s) {
  std::error_code error;
  fs::create_directories(file.parent_path(), error);
  // Written beside the old file first, so that a crash or a full disk cannot leave half a file.
  fs::path fresh = file;
  fresh += L".new";
  std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
  out << format_settings(s);
  out.close();
  if (out && MoveFileExW(fresh.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
  fs::remove(fresh, error);
  return false;
}

bool place_is_visible(const WindowPlace& p, const std::vector<WindowPlace>& displays) {
  return std::any_of(displays.begin(), displays.end(), [&](const WindowPlace& d) {
    return shared(p.x, p.w, d.x, d.w) >= kGrabWidth && shared(p.y, kTitleHeight, d.y, d.h) >= kGrabHeight;
  });
}
