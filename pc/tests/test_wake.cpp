#include <doctest/doctest.h>

#include <vector>

#include "wake.h"

namespace {
constexpr uint64_t kMs = 1000, kStart = 5'000'000;
struct Key {
  bool down;
  uint32_t usage;
  bool operator==(const Key&) const = default;
};
constexpr Key kLockDown{true, 0x30}, kLockUp{false, 0x30}, kHomeDown{true, 0x40}, kHomeUp{false, 0x40};

struct Phone {
  WakeButton button;
  InputMapper::Out out;
  void press(bool screen_on, uint64_t ms) { button.press(screen_on, kStart + ms * kMs, out); }
  void screen(bool on, uint64_t ms) { button.screen_changed(on, kStart + ms * kMs); }
  void run(uint64_t from_ms, uint64_t to_ms) {
    for (uint64_t t = from_ms; t <= to_ms; t++) button.tick(kStart + t * kMs, out);
  }
  std::vector<Key> keys() const {
    std::vector<Key> k;
    for (const auto& c : out) {
      CHECK((c.type == IOSM_KEY_DOWN || c.type == IOSM_KEY_UP));
      CHECK(c.v.key[0] == 0x0C);
      k.push_back({c.type == IOSM_KEY_DOWN, c.v.key[1]});
    }
    return k;
  }
};
using Keys = std::vector<Key>;
}  // namespace

TEST_CASE("locking taps the lock key once") {
  Phone p;
  p.press(true, 0);
  p.run(0, 49);
  CHECK(p.keys() == Keys{kLockDown});
  p.run(50, 60);
  CHECK(p.keys() == Keys{kLockDown, kLockUp});
  CHECK_FALSE(p.button.needs_tick());
  p.screen(false, 100);
  p.screen(true, 2000);  // turned on by hand
  p.run(100, 5000);
  CHECK(p.keys().size() == 2);
}

TEST_CASE("waking presses Home 800 ms after the screen is on") {
  Phone p;
  p.press(false, 0);
  p.run(0, 300);
  p.screen(true, 300);
  p.run(301, 1099);
  CHECK(p.keys() == Keys{kLockDown, kLockUp});
  p.run(1100, 1100);
  CHECK(p.keys() == Keys{kLockDown, kLockUp, kHomeDown});
  p.run(1101, 1200);
  CHECK(p.keys() == Keys{kLockDown, kLockUp, kHomeDown, kHomeUp});
  CHECK_FALSE(p.button.needs_tick());
}

TEST_CASE("no Home if the screen stays dark for 3 seconds") {
  Phone p;
  p.press(false, 0);
  p.run(0, 3000);
  CHECK_FALSE(p.button.needs_tick());
  p.screen(true, 3100);
  p.run(3101, 6000);
  CHECK(p.keys() == Keys{kLockDown, kLockUp});
}

TEST_CASE("no Home if the screen goes dark again") {
  Phone p;
  p.press(false, 0);
  p.run(0, 200);
  p.screen(true, 200);
  p.screen(false, 500);
  p.run(500, 4000);
  CHECK(p.keys() == Keys{kLockDown, kLockUp});
}

TEST_CASE("a second press while waking does nothing") {
  Phone p;
  p.press(false, 0);
  p.press(false, 10);
  p.run(10, 100);
  p.screen(true, 100);
  p.press(true, 200);
  p.run(200, 2000);
  CHECK(p.keys() == Keys{kLockDown, kLockUp, kHomeDown, kHomeUp});
}

TEST_CASE("cancel releases what is held") {
  Phone p;
  p.press(false, 0);
  p.button.cancel(p.out);
  CHECK(p.keys() == Keys{kLockDown, kLockUp});
  CHECK_FALSE(p.button.needs_tick());
  p.screen(true, 10);
  p.run(10, 2000);
  p.button.cancel(p.out);
  CHECK(p.keys().size() == 2);
}
