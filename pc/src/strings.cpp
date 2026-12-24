#include "strings.h"

namespace {
struct Text {
  const wchar_t *ko, *en;
};
Text text(Str s) {
  switch (s) {  // no default: the compiler names a missing one
    case Str::Settings: return {L"설정", L"Settings"};
    case Str::Appearance: return {L"화면", L"Appearance"};
    case Str::Control: return {L"조작", L"Control"};
    case Str::ScreenshotFolder: return {L"스크린샷 저장 위치", L"Screenshot folder"};
    case Str::Language: return {L"언어", L"Language"};
    case Str::Theme: return {L"테마", L"Theme"};
    case Str::RightButton: return {L"마우스 오른쪽 버튼", L"Right mouse button"};
    case Str::Change: return {L"변경", L"Change"};
    case Str::WindowsSetting: return {L"Windows 설정", L"Windows setting"};
    case Str::Light: return {L"라이트", L"Light"};
    case Str::Dark: return {L"다크", L"Dark"};
    case Str::Pin: return {L"항상 위에 표시", L"Always on top"};
    case Str::Screenshot: return {L"스크린샷", L"Screenshot"};
    case Str::Home: return {L"홈", L"Home"};
    case Str::Lock: return {L"잠그기", L"Lock"};
    case Str::Wake: return {L"깨우기", L"Wake"};
    case Str::HomeKeys: return {L"왼쪽 Alt+H", L"left Alt+H"};
    case Str::LockKeys: return {L"왼쪽 Alt+P", L"left Alt+P"};
    case Str::Saved: return {L"저장했습니다: ", L"Saved "};
    case Str::NotSavedScreenOff:
      return {L"화면이 꺼져 있어 저장하지 않았습니다", L"Not saved: the screen is off"};
    case Str::NotSavedDisconnected:
      return {L"iPhone이 연결되지 않아 저장하지 않았습니다", L"Not saved: no iPhone is connected"};
    case Str::NotSaved: return {L"저장하지 못했습니다: ", L"Could not save: "};
    case Str::NoPicture: return {L"화면을 읽지 못했습니다", L"the picture could not be read"};
    case Str::WriteFailed: return {L"디스크에 쓰지 못했습니다", L"the disk could not be written"};
    case Str::SettingsNotSaved: return {L"설정을 저장하지 못했습니다", L"The settings could not be saved"};
    case Str::NoFolderDialog: return {L"폴더 선택 창을 열지 못했습니다", L"The folder window could not be opened"};
    case Str::ClipboardTooLarge:
      return {L"글자가 너무 많아 보내지 않았습니다 (최대 1MB)", L"Not sent: the text is over 1 MB"};
    case Str::ClipboardFailed:
      return {L"클립보드를 주고받지 못했습니다", L"The clipboard could not be shared"};
    case Str::Count: break;
  }
  return {L"", L""};
}
}  // namespace

const wchar_t* tr(Lang lang, Str s) {
  const Text t = text(s);
  return lang == Lang::Ko ? t.ko : t.en;
}

Lang lang_for(uint16_t windows_ui_language) {
  return (windows_ui_language & 0x3FF) == 0x12 ? Lang::Ko : Lang::En;  // the low bits name the language
}
