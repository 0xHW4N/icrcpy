#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

enum class LanguageChoice { System, Ko, En };
enum class ThemeChoice { System, Light, Dark };
enum class RightButton { Home, Screenshot };

struct WindowPlace {
  int x = 0, y = 0, w = 0, h = 0;
  bool operator==(const WindowPlace&) const = default;
};

struct Settings {
  LanguageChoice language = LanguageChoice::System;
  ThemeChoice theme = ThemeChoice::System;
  RightButton right_button = RightButton::Home;
  std::wstring screenshot_dir;  // empty: the icrcpy folder in Pictures
  bool pinned = false;
  std::optional<WindowPlace> place;
  bool operator==(const Settings&) const = default;
};

Settings parse_settings(std::string_view utf8);  // whatever is missing or wrong keeps its default
std::string format_settings(const Settings&);
std::filesystem::path default_settings_path();   // in the user's AppData; empty if Windows does not tell
Settings load_settings(const std::filesystem::path&);
bool save_settings(const std::filesystem::path&, const Settings&);
// Whether enough of the title bar is on a display to grab the window there.
bool place_is_visible(const WindowPlace&, const std::vector<WindowPlace>& displays);
