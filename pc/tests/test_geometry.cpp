#include <doctest/doctest.h>

#include <cmath>

#include "geometry.h"

static void check_point(std::optional<Point> p, float x, float y) {
  REQUIRE(p.has_value());
  CHECK(p->x == doctest::Approx(x).epsilon(0.001));
  CHECK(p->y == doctest::Approx(y).epsilon(0.001));
}

TEST_CASE("the picture keeps its shape and is centred") {
  Rect r = fit(1000, 1334, 750, 1334, 0);
  CHECK(r.x == doctest::Approx(125));
  CHECK(r.y == doctest::Approx(0));
  CHECK(r.w == doctest::Approx(750));
  CHECK(r.h == doctest::Approx(1334));
  Rect side = fit(1334, 1000, 750, 1334, 90);
  CHECK(side.w == doctest::Approx(1334));
  CHECK(side.h == doctest::Approx(750));
  CHECK(side.y == doctest::Approx(125));
}

TEST_CASE("window points map back to the portrait screen in every rotation") {
  Rect r{100, 50, 400, 200};
  Point p{100 + 0.25f * 400, 50 + 0.1f * 200};  // u = 0.25, v = 0.1
  check_point(to_phone(p, r, 0, false), 0.25f, 0.1f);
  check_point(to_phone(p, r, 90, false), 0.1f, 0.75f);
  check_point(to_phone(p, r, 180, false), 0.75f, 0.9f);
  check_point(to_phone(p, r, 270, false), 0.9f, 0.25f);
}

TEST_CASE("points outside the picture are dropped or clamped to the edge") {
  Rect r{100, 0, 200, 400};
  CHECK_FALSE(to_phone({50, 100}, r, 0, false).has_value());
  check_point(to_phone({50, 100}, r, 0, true), 0, 0.25f);
  check_point(to_phone({900, 900}, r, 0, true), 1, 1);
}

TEST_CASE("a minimized window has no picture") {
  Rect r = fit(0, 0, 750, 1334, 0);
  CHECK(r.w == 0);
  CHECK(r.h == 0);
  CHECK_FALSE(to_phone({0, 0}, r, 0, true).has_value());
  CHECK(fit(100, 100, 0, 0, 0).w == 0);
}
