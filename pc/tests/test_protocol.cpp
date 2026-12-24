#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cstddef>

#include "iosm_protocol.h"

TEST_CASE("wire structures have the agreed layout") {
  CHECK(sizeof(IosmHello) == 12);
  CHECK(sizeof(IosmWelcome) == 20);
  CHECK(sizeof(IosmFrame) == 24);
  CHECK(sizeof(IosmControl) == 16);
  CHECK(sizeof(IosmEvent) == 16);
  CHECK(offsetof(IosmFrame, start_us) == 16);
  CHECK(IOSM_PING == 6);
  CHECK(IOSM_SCREEN == 4);
  CHECK(IOSM_VERSION == 2);
  CHECK(IOSM_CLIP_WATCH == 8);
  CHECK(IOSM_CLIP_NONE == 7);
}
