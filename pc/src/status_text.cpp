#include "status_text.h"

const wchar_t* status_message(Lang lang, Status s) {
  auto pick = [lang](const wchar_t* ko, const wchar_t* en) { return lang == Lang::Ko ? ko : en; };
  switch (s) {
    case Status::NoService: return pick(L"Apple 기기 드라이버가 필요합니다", L"The Apple device driver is required");
    case Status::NoDevice: return pick(L"iPhone을 USB로 연결해 주세요", L"Connect your iPhone with USB");
    case Status::PortClosed:
      return pick(L"iPhone에서 icrcpy가 실행 중이 아닙니다. 탈옥 상태와 설치를 확인해 주세요",
                  L"icrcpy is not running on the iPhone. Check the jailbreak and the installation");
    case Status::BadVersion:
      return pick(L"PC와 iPhone 프로그램의 버전이 다릅니다", L"The PC and iPhone programs have different versions");
    case Status::Busy: return pick(L"다른 PC 창이 이미 연결되어 있습니다", L"Another window is already connected");
    case Status::Connecting: return pick(L"연결하는 중입니다", L"Connecting");
    case Status::ScreenOff:
      return pick(L"iPhone 화면이 꺼져 있습니다. 왼쪽 Alt+P를 누르면 켜집니다",
                  L"The iPhone screen is off. Press left Alt+P to turn it on");
    case Status::Streaming: break;
  }
  return L"";
}
