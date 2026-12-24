#include <doctest/doctest.h>
#include <windows.h>

#include <fstream>

#include "settings.h"

namespace fs = std::filesystem;

namespace {
struct Folder {
  fs::path path = fs::temp_directory_path() / (L"icrcpy-test-" + std::to_wstring(GetCurrentProcessId()));
  Folder() { fs::remove_all(path); }
  ~Folder() { fs::remove_all(path); }
};

Settings unusual() {
  Settings s;
  s.language = LanguageChoice::En;
  s.theme = ThemeChoice::Dark;
  s.right_button = RightButton::Screenshot;
  s.screenshot_dir = L"D:\\내 사진\\a=b; #1";
  s.pinned = true;
  s.place = WindowPlace{-1500, -20, 476, 746};
  return s;
}
}  // namespace

TEST_CASE("settings survive a round trip") {
  CHECK(parse_settings(format_settings(unusual())) == unusual());
  CHECK(parse_settings(format_settings(Settings{})) == Settings{});
}

TEST_CASE("the defaults follow Windows and press Home") {
  const Settings s;
  CHECK(s.language == LanguageChoice::System);
  CHECK(s.theme == ThemeChoice::System);
  CHECK(s.right_button == RightButton::Home);
  CHECK(s.screenshot_dir.empty());
  CHECK_FALSE(s.pinned);
  CHECK_FALSE(s.place);
}

TEST_CASE("a broken file gives defaults") {
  CHECK(parse_settings("") == Settings{});
  CHECK(parse_settings(std::string_view("\x00\xff\x80=\n\n=\x01", 8)) == Settings{});
  for (const char* line : {"theme=pink", "pinned=2", "pinned=", "window=1,2", "window=1,2,0,4", "window=1,2,3,4,5",
                           "window=1,2,3,99999999999", "screenshot_dir=pictures", "screenshot_dir=C:\\\xff\xfe"}) {
    CAPTURE(line);
    CHECK(parse_settings(line) == Settings{});
  }
}

TEST_CASE("a wrong line does not spoil the others") {
  const Settings s = parse_settings("\xEF\xBB\xBFlanguage=ko\r\ntheme=pink\r\nnonsense\r\nright_button=screenshot\r\n");
  CHECK(s.language == LanguageChoice::Ko);
  CHECK(s.theme == ThemeChoice::System);
  CHECK(s.right_button == RightButton::Screenshot);
}

TEST_CASE("saving into a missing folder creates it, saving again replaces the file") {
  Folder f;
  const fs::path file = f.path / L"새 폴더" / "settings.ini";
  CHECK(load_settings(file) == Settings{});
  REQUIRE(save_settings(file, Settings{}));
  REQUIRE(save_settings(file, unusual()));
  CHECK(load_settings(file) == unusual());
  CHECK(std::distance(fs::directory_iterator(file.parent_path()), fs::directory_iterator{}) == 1);
}

TEST_CASE("settings that cannot be saved are reported") {
  Folder f;
  fs::create_directories(f.path);
  std::ofstream(f.path / "file") << "x";
  CHECK_FALSE(save_settings(f.path / "file" / "settings.ini", Settings{}));
}

TEST_CASE("a place on an unplugged display is refused") {
  const std::vector<WindowPlace> one{{0, 0, 1920, 1080}}, two{{0, 0, 1920, 1080}, {-1920, 0, 1920, 1080}};
  const WindowPlace left{-1500, 100, 476, 746};
  CHECK(place_is_visible(left, two));
  CHECK_FALSE(place_is_visible(left, one));
  CHECK_FALSE(place_is_visible(left, {}));
  CHECK(place_is_visible({1820, 100, 476, 746}, one));
  CHECK_FALSE(place_is_visible({1821, 100, 476, 746}, one));  // too little left to grab
  CHECK_FALSE(place_is_visible({100, -400, 476, 746}, one));  // the title bar is above the display
  CHECK_FALSE(place_is_visible({100, 1075, 476, 746}, one));
}
