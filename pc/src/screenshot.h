#pragma once
// Names and places for screenshots. The picture itself comes from the window.
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>

#include "strings.h"

struct NewFile {
  std::filesystem::path path;  // empty if it failed
  uint32_t error = 0;          // a Windows error code
};

std::wstring screenshot_name(const std::tm& local, int number);  // numbers from 2 on are shown
// Creates an empty file with a name that was free, and the folder if it is missing.
NewFile new_screenshot_file(const std::filesystem::path& dir, const std::tm& local);
std::filesystem::path default_screenshot_dir();  // the icrcpy folder in the user's Pictures
std::wstring windows_error(Lang, uint32_t code);  // one line
