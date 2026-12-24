#include "screenshot.h"

#include <windows.h>

#include <shlobj.h>

#include <cwchar>

namespace fs = std::filesystem;

std::wstring screenshot_name(const std::tm& t, int number) {
  wchar_t name[64];
  std::wcsftime(name, std::size(name), L"icrcpy_%Y%m%d_%H%M%S", &t);
  return name + (number > 1 ? L"_" + std::to_wstring(number) : L"") + L".png";
}

NewFile new_screenshot_file(const fs::path& dir, const std::tm& t) {
  // Not std::filesystem: its error codes are not those of Windows here, so the reason shown would be wrong.
  std::error_code ignored;
  if (!fs::is_directory(dir, ignored)) {
    const int code = SHCreateDirectoryExW(nullptr, fs::path(dir).make_preferred().c_str(), nullptr);
    if (code != ERROR_SUCCESS && !fs::is_directory(dir, ignored)) return {{}, static_cast<uint32_t>(code)};
  }
  for (int number = 1; number < 10'000; number++) {
    const fs::path path = dir / screenshot_name(t, number);
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
      CloseHandle(file);
      return {path, 0};
    }
    if (const DWORD code = GetLastError(); code != ERROR_FILE_EXISTS) return {{}, code};
  }
  return {{}, ERROR_FILE_EXISTS};
}

fs::path default_screenshot_dir() {
  fs::path out;
  PWSTR folder = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &folder))) out = fs::path(folder) / L"icrcpy";
  CoTaskMemFree(folder);
  return out;
}

std::wstring windows_error(Lang lang, uint32_t code) {
  constexpr DWORD kFlags = FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_MAX_WIDTH_MASK;
  wchar_t text[512];
  const DWORD wanted = lang == Lang::Ko ? MAKELANGID(LANG_KOREAN, SUBLANG_KOREAN) : MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US);
  DWORD size = FormatMessageW(kFlags, nullptr, code, wanted, text, std::size(text), nullptr);
  if (!size) size = FormatMessageW(kFlags, nullptr, code, 0, text, std::size(text), nullptr);  // that language is not installed
  std::wstring out(text, size);
  while (!out.empty() && out.back() == L' ') out.pop_back();
  return out.empty() ? L"Windows " + std::to_wstring(code) : out;
}
