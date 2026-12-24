#include <doctest/doctest.h>

#include <algorithm>
#include <string>

#include "status_text.h"
#include "ui_paint.h"

TEST_CASE("every state without a picture explains itself") {
  auto text = [](Status s) { return std::wstring(status_message(Lang::Ko, s)); };
  CHECK(text(Status::NoService) == L"Apple 기기 드라이버가 필요합니다");
  CHECK(text(Status::NoDevice) == L"iPhone을 USB로 연결해 주세요");
  CHECK(text(Status::PortClosed) ==
        L"iPhone에서 icrcpy가 실행 중이 아닙니다. 탈옥 상태와 설치를 확인해 주세요");
  CHECK(text(Status::ScreenOff) == L"iPhone 화면이 꺼져 있습니다. 왼쪽 Alt+P를 누르면 켜집니다");
  CHECK(text(Status::BadVersion) == L"PC와 iPhone 프로그램의 버전이 다릅니다");
  CHECK(text(Status::Busy) == L"다른 PC 창이 이미 연결되어 있습니다");
  CHECK(text(Status::Connecting) == L"연결하는 중입니다");
  CHECK(text(Status::Streaming).empty());
}

TEST_CASE("text is drawn and wraps to the given width") {
  auto wide = render_text(status_message(Lang::Ko, Status::PortClosed), 2000, 24);
  auto narrow = render_text(status_message(Lang::Ko, Status::PortClosed), 300, 24);
  for (auto* b : {&wide, &narrow}) {
    REQUIRE(b->pixels.size() == static_cast<size_t>(b->width) * static_cast<size_t>(b->height));
    CHECK(std::any_of(b->pixels.begin(), b->pixels.end(), [](uint32_t p) { return (p >> 24) > 200; }));
  }
  CHECK(narrow.width <= 300);
  CHECK(narrow.height > wide.height);
}

TEST_CASE("no room or no text draws nothing") {
  CHECK(render_text(L"", 300, 24).pixels.empty());
  CHECK(render_text(L"x", 0, 24).pixels.empty());
}
