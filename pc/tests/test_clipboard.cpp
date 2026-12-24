#include <doctest/doctest.h>
#include <windows.h>

#include <filesystem>
#include <memory>

#include "clipboard.h"

TEST_CASE("line ends become plain") {
  CHECK(to_phone_text("a\r\nb\r\n\r\nc") == "a\nb\n\nc");
  CHECK(to_phone_text("a\nb") == "a\nb");
  CHECK(to_phone_text("a\rb\r") == "a\rb\r");  // not a Windows line end
  CHECK(to_phone_text("").empty());
}

TEST_CASE("a file can stand in for the clipboard") {
  const auto path = std::filesystem::temp_directory_path() / (L"icrcpy-clip-" + std::to_wstring(GetCurrentProcessId()));
  std::filesystem::remove(path);
  const auto clip = file_clipboard(path);
  CHECK(clip->get().state == ClipboardText::State::None);
  CHECK(clip->set("가\n나"));
  CHECK(clip->get().state == ClipboardText::State::Text);
  CHECK(clip->get().text == "가\n나");
  CHECK(clip->set(""));
  CHECK(clip->get().state == ClipboardText::State::None);
  std::filesystem::remove(path);
}
