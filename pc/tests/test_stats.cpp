#include <doctest/doctest.h>

#include "stats.h"

static constexpr int64_t kSkew = 5'000'000'000;

// A frame captured at PC time t: 8 ms capture, 10 ms encode, 1 ms USB, 2 ms decode, 3 ms show.
static void add(Stats& s, uint64_t t, uint64_t show = 3000) {
  FrameTiming f{};
  f.start_us = t + kSkew;
  f.capture_us = 8000;
  f.encode_us = 10000;
  f.arrived_us = t + 19000;
  f.decoded_us = t + 21000;
  s.add_frame(f, t + 21000 + show, kSkew);
}

TEST_CASE("stage times are correct although the clocks differ") {
  Stats s;
  add(s, 1'000'000);
  auto r = s.report();
  CHECK(r.capture.median == doctest::Approx(8));
  CHECK(r.encode.median == doctest::Approx(10));
  CHECK(r.usb.median == doctest::Approx(1));
  CHECK(r.decode.median == doctest::Approx(2));
  CHECK(r.show.median == doctest::Approx(3));
  CHECK(r.total.median == doctest::Approx(24));
}

TEST_CASE("median and 95th percentile") {
  Stats s;
  for (int i = 1; i <= 100; i++) s.add_touch(1'000'000, static_cast<uint64_t>(i) * 1000);
  auto r = s.report();
  CHECK(r.touch.count == 100);
  CHECK(r.touch.median == doctest::Approx(50));
  CHECK(r.touch.p95 == doctest::Approx(95));
}

TEST_CASE("still periods do not lower the frame rate") {
  Stats s;
  for (int i = 0; i < 11; i++) add(s, 1'000'000 + i * 20'000);
  for (int i = 0; i < 11; i++) add(s, 5'000'000 + i * 20'000);
  CHECK(s.report().fps == doctest::Approx(50));
}

TEST_CASE("only the last minute counts") {
  Stats s;
  add(s, 1'000'000, 500'000);
  add(s, 70'000'000);
  auto r = s.report();
  CHECK(r.total.count == 1);
  CHECK(r.show.median == doctest::Approx(3));
}

TEST_CASE("no frames is reported plainly") {
  Stats s;
  CHECK(s.summary() == "no frames");
  CHECK(s.title(0).empty());
}
