#pragma once
// The PC's clipboard, text only. Its contents must never be logged.
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

struct ClipboardText {
  enum class State { Text, None, Failed } state = State::None;  // Failed: another program keeps it locked
  std::string text;                                             // UTF-8
};

class Clipboard {
 public:
  virtual ~Clipboard() = default;
  virtual ClipboardText get() = 0;
  virtual bool set(const std::string& utf8) = 0;
};

std::unique_ptr<Clipboard> file_clipboard(std::filesystem::path);  // for the tests
std::string to_phone_text(std::string_view);                       // Windows line ends become plain ones
