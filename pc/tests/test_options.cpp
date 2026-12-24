#include <doctest/doctest.h>

#include "options.h"

static std::optional<Options> parse(std::vector<std::string> a) {
  std::string error;
  auto o = parse_options(a, error);
  CHECK(o.has_value() == error.empty());
  return o;
}

TEST_CASE("defaults suit a double click") {
  auto o = parse({});
  REQUIRE(o);
  CHECK(o->mux_port == 27015);
  CHECK_FALSE(o->stats);
  CHECK(o->bench == 0);
}

TEST_CASE("options are read") {
  auto o = parse({"--udid", "abc", "--stats", "--bench", "40", "--exit-after", "1.5", "--settings", "s.ini", "--clipboard-file", "c.txt"});
  REQUIRE(o);
  CHECK(o->udid == "abc");
  CHECK(o->stats);
  CHECK(o->bench == 40);
  CHECK(o->settings == "s.ini");
  CHECK(o->clipboard_file == "c.txt");
  CHECK(o->exit_after == doctest::Approx(1.5));
}

TEST_CASE("mistakes are refused") {
  CHECK_FALSE(parse({"--nonsense"}));
  CHECK_FALSE(parse({"--bench"}));
  CHECK_FALSE(parse({"--bench", "0"}));
  CHECK_FALSE(parse({"--bench", "4x"}));
  CHECK_FALSE(parse({"--mux-port", "70000"}));
}
