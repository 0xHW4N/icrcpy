#include "clipboard.h"

#include <fstream>
#include <iterator>

std::string to_phone_text(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); i++)
    if (s[i] != '\r' || i + 1 == s.size() || s[i + 1] != '\n') out += s[i];
  return out;
}

namespace {
class FileClipboard : public Clipboard {
 public:
  explicit FileClipboard(std::filesystem::path p) : path_(std::move(p)) {}
  ClipboardText get() override {
    std::ifstream in(path_, std::ios::binary);
    ClipboardText t;
    t.text.assign(std::istreambuf_iterator<char>(in), {});
    if (!t.text.empty()) t.state = ClipboardText::State::Text;
    return t;
  }
  bool set(const std::string& utf8) override {
    std::ofstream out(path_, std::ios::binary | std::ios::trunc);
    out << utf8;
    out.close();
    return static_cast<bool>(out);
  }

 private:
  const std::filesystem::path path_;
};
}  // namespace

std::unique_ptr<Clipboard> file_clipboard(std::filesystem::path p) { return std::make_unique<FileClipboard>(std::move(p)); }
