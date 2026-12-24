#include <doctest/doctest.h>

#include "bench.h"

TEST_CASE("the benchmark goes Home, swipes back and forth and then ends") {
  InputMapper mapper;
  InputMapper::Out out;
  mapper.set_layout({0, 0, 100, 200}, 0, out);
  Bench bench(2, 0);
  uint64_t t = 0;
  while (!bench.finished(t) && t < 60'000'000) {
    bench.tick(t, mapper, {0, 0, 100, 200}, out);
    t += 2000;
  }
  CHECK(t < 8'000'000);
  REQUIRE(out.size() > 10);
  CHECK(out[0].type == IOSM_KEY_DOWN);
  CHECK(out[0].v.key[1] == 0x40);
  CHECK(out[1].type == IOSM_KEY_UP);
  std::vector<float> starts, ends;
  for (auto& c : out) {
    if (c.type == IOSM_TOUCH_DOWN) starts.push_back(c.v.xy[0]);
    if (c.type == IOSM_TOUCH_UP) ends.push_back(c.v.xy[0]);
  }
  REQUIRE(starts.size() == 2);
  REQUIRE(ends.size() == 2);
  CHECK(starts[0] == doctest::Approx(0.85f));
  CHECK(ends[0] == doctest::Approx(0.15f));
  CHECK(starts[1] == doctest::Approx(0.15f));
  CHECK(ends[1] == doctest::Approx(0.85f));
}

TEST_CASE("a timed benchmark runs for its minutes") {
  InputMapper mapper;
  InputMapper::Out out;
  Bench bench(0, 1);
  bench.tick(1'000'000, mapper, {0, 0, 100, 200}, out);
  CHECK_FALSE(bench.finished(59'000'000));
  CHECK(bench.finished(63'000'000));
}

TEST_CASE("touch latency counts only after the picture stood still") {
  TouchMeter m;
  constexpr int64_t skew = 1'000'000'000;
  CHECK_FALSE(m.on_frame(skew + 1'000'000, 1'020'000));
  m.on_touch({2'000'000, skew + 2'001'000});
  CHECK_FALSE(m.on_frame(skew + 2'000'500, 2'020'000));  // captured before the touch
  m.on_touch({3'000'000, skew + 3'001'000});
  auto latency = m.on_frame(skew + 3'060'000, 3'080'000);
  REQUIRE(latency);
  CHECK(*latency == 80'000);
  CHECK_FALSE(m.on_frame(skew + 3'076'000, 3'096'000));  // one sample per touch
  m.on_touch({3'100'000, skew + 3'101'000});             // still moving
  CHECK_FALSE(m.on_frame(skew + 3'110'000, 3'130'000));
  m.on_touch({9'000'000, skew + 9'001'000});             // answer far too late to be one
  CHECK_FALSE(m.on_frame(skew + 9'900'000, 9'920'000));
}
