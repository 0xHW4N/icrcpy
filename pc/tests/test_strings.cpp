#include <doctest/doctest.h>

#include <string>

#include "status_text.h"
#include "strings.h"

TEST_CASE("every text exists in both languages") {
  for (int i = 0; i < static_cast<int>(Str::Count); i++) {
    CAPTURE(i);
    const std::wstring ko = tr(Lang::Ko, static_cast<Str>(i)), en = tr(Lang::En, static_cast<Str>(i));
    CHECK_FALSE(ko.empty());
    CHECK_FALSE(en.empty());
    CHECK(ko != en);
    for (wchar_t c : en) CHECK(c < 0x1100);  // no Korean left in the English text
  }
}

TEST_CASE("every state without a picture is explained in both languages") {
  for (int i = 0; i <= static_cast<int>(Status::ScreenOff); i++) {
    CAPTURE(i);
    const auto s = static_cast<Status>(i);
    CHECK(std::wstring(status_message(Lang::Ko, s)).empty() == (s == Status::Streaming));
    CHECK(std::wstring(status_message(Lang::En, s)).empty() == (s == Status::Streaming));
  }
}

TEST_CASE("only Korean Windows gets Korean") {
  CHECK(lang_for(0x0412) == Lang::Ko);
  CHECK(lang_for(0x0409) == Lang::En);
  CHECK(lang_for(0x0411) == Lang::En);
}
