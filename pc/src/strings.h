#pragma once
// Every text the user can see, in both languages. The connection messages are in status_text.
#include <cstdint>

enum class Lang { Ko, En };

enum class Str {
  Settings,
  Appearance,
  Control,
  ScreenshotFolder,
  Language,
  Theme,
  RightButton,
  Change,
  WindowsSetting,
  Light,
  Dark,
  Pin,
  Screenshot,
  Home,
  Lock,
  Wake,
  HomeKeys,
  LockKeys,
  Saved,  // the file name follows
  NotSavedScreenOff,
  NotSavedDisconnected,
  NotSaved,  // the reason follows
  NoPicture,
  WriteFailed,
  SettingsNotSaved,
  NoFolderDialog,
  ClipboardTooLarge,
  ClipboardFailed,
  Count
};

const wchar_t* tr(Lang, Str);
Lang lang_for(uint16_t windows_ui_language);  // a LANGID, as from GetUserDefaultUILanguage
