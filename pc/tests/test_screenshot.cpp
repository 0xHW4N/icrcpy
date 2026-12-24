#include <doctest/doctest.h>
#include <windows.h>

#include <fstream>

#include "screenshot.h"

namespace fs = std::filesystem;

namespace {
struct Folder {
  fs::path path = fs::temp_directory_path() / (L"icrcpy-shots-" + std::to_wstring(GetCurrentProcessId()));
  Folder() { fs::remove_all(path); }
  ~Folder() { fs::remove_all(path); }
};
std::tm evening() {
  std::tm t{};
  t.tm_year = 126;
  t.tm_mon = 11;
  t.tm_mday = 24;
  t.tm_hour = 18;
  t.tm_min = 45;
  t.tm_sec = 2;
  return t;
}
}  // namespace

TEST_CASE("the name has date and time") {
  CHECK(screenshot_name(evening(), 1) == L"icrcpy_20261224_184502.png");
  CHECK(screenshot_name(evening(), 2) == L"icrcpy_20261224_184502_2.png");
}

TEST_CASE("the folder is made and a taken name gets a number") {
  Folder f;
  const fs::path dir = f.path / L"내 사진" / L"icrcpy";
  const NewFile first = new_screenshot_file(dir, evening()), second = new_screenshot_file(dir, evening()),
                third = new_screenshot_file(dir, evening());
  CHECK(first.error == 0);
  CHECK(first.path == dir / L"icrcpy_20261224_184502.png");
  CHECK(second.path == dir / L"icrcpy_20261224_184502_2.png");
  CHECK(third.path == dir / L"icrcpy_20261224_184502_3.png");
  CHECK(fs::exists(third.path));
}

TEST_CASE("a folder that cannot be used gives a reason in words") {
  Folder f;
  fs::create_directories(f.path);
  std::ofstream(f.path / "file") << "x";
  const NewFile n = new_screenshot_file(f.path / "file", evening());
  CHECK(n.path.empty());
  REQUIRE(n.error != 0);
  for (Lang l : {Lang::Ko, Lang::En}) {
    const std::wstring reason = windows_error(l, n.error);
    CHECK_FALSE(reason.empty());
    CHECK(reason.find(L'\n') == reason.npos);
  }
}

TEST_CASE("the reason is the one Windows has") {
  Folder f;
  fs::create_directories(f.path);
  SUBCASE("a drive that is gone") {
    wchar_t drive = L'Z';
    while (drive > L'C' && GetLogicalDrives() >> (drive - L'A') & 1) drive--;
    CHECK(new_screenshot_file(std::wstring(1, drive) + L":\\shots", evening()).error == ERROR_PATH_NOT_FOUND);
  }
  SUBCASE("a file in the way") {
    std::ofstream(f.path / "file") << "x";
    const uint32_t error = new_screenshot_file(f.path / "file", evening()).error;
    CHECK((error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS));
  }
  SUBCASE("a folder that may not be written") {
    REQUIRE(_wsystem((L"icacls \"" + f.path.wstring() + L"\" /deny *S-1-1-0:(AD,WD) >nul").c_str()) == 0);
    CHECK(new_screenshot_file(f.path / "new", evening()).error == ERROR_ACCESS_DENIED);
    CHECK(new_screenshot_file(f.path, evening()).error == ERROR_ACCESS_DENIED);
  }
}

TEST_CASE("screenshots go to a folder of their own in Pictures") {
  const fs::path dir = default_screenshot_dir();
  CHECK(dir.is_absolute());
  CHECK(dir.filename() == L"icrcpy");
}
