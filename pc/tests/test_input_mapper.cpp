#include <doctest/doctest.h>

#include <utility>

#include "input_mapper.h"

namespace {
using Out = std::vector<IosmControl>;
constexpr uint32_t kAlt = 0xE2, kRightAlt = 0xE6, kH = 0x0B, kP = 0x13, kF = 0x09, kUp = 0x52, kDown = 0x51, kA = 0x04;

struct Fixture {
  InputMapper m;
  Out out;
  Fixture() { layout(0); }
  void layout(int rotation) { m.set_layout({100, 0, 100, 200}, rotation, out); }
  Out take() { return std::exchange(out, {}); }
};
void check_touch(const IosmControl& c, uint32_t type, float x, float y) {
  CHECK(c.type == type);
  CHECK(c.v.xy[0] == doctest::Approx(x).epsilon(0.001));
  CHECK(c.v.xy[1] == doctest::Approx(y).epsilon(0.001));
}
void check_key(const IosmControl& c, uint32_t type, uint32_t page, uint32_t usage) {
  CHECK(c.type == type);
  CHECK(c.v.key[0] == page);
  CHECK(c.v.key[1] == usage);
}
}  // namespace

TEST_CASE_FIXTURE(Fixture, "left button drags a finger") {
  m.mouse_button(1, true, {150, 100}, out);
  m.mouse_move({160, 120}, out);
  m.mouse_button(1, false, {160, 120}, out);
  auto o = take();
  REQUIRE(o.size() == 3);
  check_touch(o[0], IOSM_TOUCH_DOWN, 0.5f, 0.5f);
  check_touch(o[1], IOSM_TOUCH_MOVE, 0.6f, 0.6f);
  check_touch(o[2], IOSM_TOUCH_UP, 0.6f, 0.6f);
}

TEST_CASE_FIXTURE(Fixture, "a click on the black margin does nothing") {
  m.mouse_button(1, true, {10, 100}, out);
  m.mouse_move({150, 100}, out);
  m.mouse_button(1, false, {150, 100}, out);
  CHECK(out.empty());
}

TEST_CASE_FIXTURE(Fixture, "a drag leaving the picture stays on its edge") {
  m.mouse_button(1, true, {150, 100}, out);
  m.mouse_move({500, 100}, out);
  REQUIRE(out.size() == 2);
  check_touch(out[1], IOSM_TOUCH_MOVE, 1.0f, 0.5f);
}

TEST_CASE_FIXTURE(Fixture, "rotation during a drag lifts the finger where it was") {
  m.mouse_button(1, true, {150, 100}, out);
  m.mouse_move({160, 100}, out);
  take();
  layout(90);
  m.mouse_move({170, 100}, out);
  m.mouse_button(1, false, {170, 100}, out);
  REQUIRE(out.size() == 1);
  check_touch(out[0], IOSM_TOUCH_UP, 0.6f, 0.5f);
}

TEST_CASE_FIXTURE(Fixture, "resizing without rotation keeps the drag") {
  m.mouse_button(1, true, {150, 100}, out);
  take();
  m.set_layout({0, 0, 200, 400}, 0, out);
  CHECK(out.empty());
  m.mouse_move({100, 100}, out);
  REQUIRE(out.size() == 1);
  check_touch(out[0], IOSM_TOUCH_MOVE, 0.5f, 0.25f);
}

TEST_CASE_FIXTURE(Fixture, "right button is Home") {
  m.mouse_button(3, true, {150, 100}, out);
  m.mouse_button(3, false, {150, 100}, out);
  REQUIRE(out.size() == 2);
  check_key(out[0], IOSM_KEY_DOWN, 0x0C, 0x40);
  check_key(out[1], IOSM_KEY_UP, 0x0C, 0x40);
}

TEST_CASE_FIXTURE(Fixture, "left Alt shortcuts press phone buttons and hide Alt") {
  struct { uint32_t key, usage; } cases[] = {{kH, 0x40}, {kP, 0x30}, {kUp, 0xE9}, {kDown, 0xEA}};
  for (auto c : cases) {
    CHECK(m.key(kAlt, true, false, out) == Action::None);
    m.key(c.key, true, false, out);
    m.key(c.key, false, false, out);
    m.key(kAlt, false, false, out);
    auto o = take();
    REQUIRE(o.size() == 2);
    check_key(o[0], IOSM_KEY_DOWN, 0x0C, c.usage);
    check_key(o[1], IOSM_KEY_UP, 0x0C, c.usage);
  }
  m.key(kAlt, true, false, out);
  CHECK(m.key(kF, true, false, out) == Action::ToggleFullscreen);
  m.key(kF, false, false, out);
  m.key(kA, true, false, out);
  m.key(kA, false, false, out);
  CHECK(out.empty());
}

TEST_CASE_FIXTURE(Fixture, "releasing Alt first still releases the button") {
  m.key(kAlt, true, false, out);
  m.key(kP, true, false, out);
  m.key(kAlt, false, false, out);
  m.key(kP, false, false, out);
  REQUIRE(out.size() == 2);
  check_key(out[1], IOSM_KEY_UP, 0x0C, 0x30);
}

TEST_CASE_FIXTURE(Fixture, "other keys pass through, repeats do not") {
  m.key(kA, true, false, out);
  m.key(kA, true, true, out);
  m.key(kA, false, false, out);
  m.key(kRightAlt, true, false, out);
  m.key(kRightAlt, false, false, out);
  REQUIRE(out.size() == 4);
  check_key(out[0], IOSM_KEY_DOWN, 0x07, kA);
  check_key(out[1], IOSM_KEY_UP, 0x07, kA);
  check_key(out[2], IOSM_KEY_DOWN, 0x07, kRightAlt);
}

TEST_CASE_FIXTURE(Fixture, "the Hangul key taps Caps Lock") {
  m.key(0x90, true, false, out);
  m.key(0x90, false, false, out);  // some keyboards never send this
  auto o = take();
  REQUIRE(o.size() == 1);
  check_key(o[0], IOSM_KEY_DOWN, 0x07, 0x39);
  CHECK(m.needs_tick());
  m.tick(1'000'000, out);
  m.tick(1'119'999, out);
  CHECK(out.empty());
  m.tick(1'120'000, out);
  REQUIRE(out.size() == 1);
  check_key(out[0], IOSM_KEY_UP, 0x07, 0x39);
  CHECK_FALSE(m.needs_tick());
}

TEST_CASE_FIXTURE(Fixture, "typing right after the Hangul key waits for the switch") {
  m.key(0x90, true, false, out);
  take();
  m.key(kA, true, false, out);
  m.key(kA, false, false, out);
  m.key(kH, true, false, out);
  CHECK(out.empty());
  m.tick(1'000'000, out);
  m.tick(1'120'000, out);
  REQUIRE(out.size() == 4);
  check_key(out[0], IOSM_KEY_UP, 0x07, 0x39);
  check_key(out[1], IOSM_KEY_DOWN, 0x07, kA);
  check_key(out[2], IOSM_KEY_UP, 0x07, kA);
  check_key(out[3], IOSM_KEY_DOWN, 0x07, kH);
  take();
  m.key(kH, false, false, out);
  REQUIRE(out.size() == 1);
  check_key(out[0], IOSM_KEY_UP, 0x07, kH);
}

TEST_CASE_FIXTURE(Fixture, "losing focus right after the Hangul key releases it") {
  m.key(0x90, true, false, out);
  take();
  m.key(kA, true, false, out);
  m.release_all(out);
  REQUIRE(out.size() == 3);
  check_key(out[0], IOSM_KEY_UP, 0x07, 0x39);
  check_key(out[2], IOSM_KEY_UP, 0x07, kA);
  CHECK_FALSE(m.needs_tick());
}

TEST_CASE_FIXTURE(Fixture, "the wheel drags a finger and lifts it after 100 ms") {
  m.wheel(0, 1, false, {150, 100}, 1'000'000, out);
  auto o = take();
  REQUIRE(o.size() == 2);
  check_touch(o[0], IOSM_TOUCH_DOWN, 0.5f, 0.5f);
  check_touch(o[1], IOSM_TOUCH_MOVE, 0.5f, 0.58f);
  m.wheel(0, 1, false, {150, 100}, 1'050'000, out);
  o = take();
  REQUIRE(o.size() == 1);
  check_touch(o[0], IOSM_TOUCH_MOVE, 0.5f, 0.66f);
  m.tick(1'149'999, out);
  CHECK(out.empty());
  CHECK(m.needs_tick());
  m.tick(1'150'000, out);
  REQUIRE(out.size() == 1);
  check_touch(out[0], IOSM_TOUCH_UP, 0.5f, 0.66f);
  CHECK_FALSE(m.needs_tick());
}

TEST_CASE_FIXTURE(Fixture, "a wheel drag reaching the edge starts again at the cursor") {
  m.wheel(0, 6, false, {150, 100}, 0, out);
  m.wheel(0, 1, false, {150, 100}, 10, out);
  auto o = take();
  REQUIRE(o.size() == 5);
  check_touch(o[1], IOSM_TOUCH_MOVE, 0.5f, 0.98f);
  check_touch(o[2], IOSM_TOUCH_UP, 0.5f, 0.98f);
  check_touch(o[3], IOSM_TOUCH_DOWN, 0.5f, 0.5f);
  check_touch(o[4], IOSM_TOUCH_MOVE, 0.5f, 0.58f);
}

TEST_CASE_FIXTURE(Fixture, "Shift turns the wheel sideways") {
  m.wheel(0, -1, true, {150, 100}, 0, out);
  REQUIRE(out.size() == 2);
  check_touch(out[1], IOSM_TOUCH_MOVE, 0.42f, 0.5f);
}

TEST_CASE_FIXTURE(Fixture, "the wheel follows the visible direction in landscape") {
  layout(90);
  m.wheel(0, 1, false, {150, 100}, 0, out);
  REQUIRE(out.size() == 2);
  // visible down (v grows) is portrait x growing
  check_touch(out[1], IOSM_TOUCH_MOVE, 0.58f, 0.5f);
}

TEST_CASE_FIXTURE(Fixture, "a click during wheel scrolling lifts the wheel finger first") {
  m.wheel(0, 1, false, {150, 100}, 0, out);
  take();
  m.mouse_button(1, true, {150, 100}, out);
  REQUIRE(out.size() == 2);
  CHECK(out[0].type == IOSM_TOUCH_UP);
  CHECK(out[1].type == IOSM_TOUCH_DOWN);
}

TEST_CASE_FIXTURE(Fixture, "the wheel is ignored during a drag and on the margin") {
  m.wheel(0, 1, false, {10, 100}, 0, out);
  CHECK(out.empty());
  m.mouse_button(1, true, {150, 100}, out);
  take();
  m.wheel(0, 1, false, {150, 100}, 0, out);
  CHECK(out.empty());
}

TEST_CASE_FIXTURE(Fixture, "losing focus releases everything exactly once") {
  m.mouse_button(1, true, {150, 100}, out);
  m.key(kA, true, false, out);
  m.key(kAlt, true, false, out);
  m.key(kP, true, false, out);
  take();
  m.release_all(out);
  auto o = take();
  REQUIRE(o.size() == 3);
  for (auto& c : o) CHECK((c.type == IOSM_TOUCH_UP || c.type == IOSM_KEY_UP));
  m.release_all(out);
  m.key(kA, false, false, out);
  m.mouse_button(1, false, {150, 100}, out);
  CHECK(out.empty());
  m.key(kH, true, false, out);  // Alt was forgotten too, so this is a plain key
  REQUIRE(out.size() == 1);
  check_key(out[0], IOSM_KEY_DOWN, 0x07, kH);
}

TEST_CASE("the Home button of the bar is held like a key and let go when focus is lost") {
  InputMapper m;
  InputMapper::Out out;
  m.home_button(true, out);
  m.home_button(true, out);
  REQUIRE(out.size() == 1);
  CHECK(out[0].type == IOSM_KEY_DOWN);
  CHECK(out[0].v.key[0] == 0x0C);
  CHECK(out[0].v.key[1] == 0x40);
  m.release_all(out);
  m.home_button(false, out);
  REQUIRE(out.size() == 2);
  CHECK(out[1].type == IOSM_KEY_UP);
}

TEST_CASE("the right button can take screenshots instead") {
  InputMapper m;
  InputMapper::Out out;
  m.set_layout({0, 0, 100, 200}, 0, out);
  m.set_right_button(RightButton::Screenshot);
  CHECK(m.mouse_button(3, true, {50, 50}, out) == Action::Screenshot);
  CHECK(m.mouse_button(3, false, {50, 50}, out) == Action::None);
  CHECK(out.empty());
  m.set_right_button(RightButton::Home);
  CHECK(m.mouse_button(3, true, {50, 50}, out) == Action::None);
  m.set_right_button(RightButton::Screenshot);  // changed while it is held
  CHECK(m.mouse_button(3, false, {50, 50}, out) == Action::None);
  REQUIRE(out.size() == 2);
  CHECK(out[1].type == IOSM_KEY_UP);
}

namespace {
constexpr uint32_t kC = 0x06, kV = 0x19, kCtrl = 0xE0, kRightCtrl = 0xE4, kShift = 0xE1, kCmd = 0xE3;

// "+usage" for a press and "-usage" for a release, keyboard keys only.
std::vector<int> strokes(const InputMapper::Out& out) {
  std::vector<int> s;
  for (const auto& c : out) {
    CHECK(c.v.key[0] == 0x07);
    s.push_back(c.type == IOSM_KEY_DOWN ? static_cast<int>(c.v.key[1]) : -static_cast<int>(c.v.key[1]));
  }
  return s;
}
using Strokes = std::vector<int>;
constexpr int A = 0x04, C = 0x06, V = 0x19, CTRL = 0xE0, CMD = 0xE3;
constexpr uint64_t kMs = 1000, kT = 1'000'000;
}  // namespace

TEST_CASE("Ctrl+C asks for a copy and Cmd+C is tapped") {
  InputMapper m;
  InputMapper::Out out;
  CHECK(m.key(kCtrl, true, false, out) == Action::None);
  CHECK(m.key(kC, true, false, out) == Action::Copy);
  CHECK(strokes(out) == Strokes{CTRL, -CTRL});
  out.clear();
  m.command(kC, out);
  CHECK(strokes(out) == Strokes{CMD, C});
  CHECK(m.needs_tick());
  m.tick(kT, out);
  m.tick(kT + 59 * kMs, out);
  CHECK(out.size() == 2);
  m.tick(kT + 60 * kMs, out);
  CHECK(strokes(out) == Strokes{CMD, C, -C, -CMD});
  m.key(kC, false, false, out);
  m.key(kCtrl, false, false, out);
  CHECK(out.size() == 4);  // Ctrl was let go already
  CHECK_FALSE(m.needs_tick());
}

TEST_CASE("Ctrl is pressed again for other keys") {
  InputMapper m;
  InputMapper::Out out;
  m.key(kCtrl, true, false, out);
  m.key(kC, true, false, out);
  m.command(kC, out);
  m.key(kC, false, false, out);
  m.key(kA, true, false, out);  // still during the tap
  m.tick(kT, out);
  out.clear();
  m.tick(kT + 60 * kMs, out);
  CHECK(strokes(out) == Strokes{-C, -CMD, CTRL, A});
  out.clear();
  m.key(kA, false, false, out);
  m.key(kCtrl, false, false, out);
  CHECK(strokes(out) == Strokes{-A, -CTRL});
}

TEST_CASE("Ctrl+Shift+C is passed on") {
  InputMapper m;
  InputMapper::Out out;
  m.key(kCtrl, true, false, out);
  m.key(kShift, true, false, out);
  CHECK(m.key(kC, true, false, out) == Action::None);
  CHECK(strokes(out) == Strokes{CTRL, static_cast<int>(kShift), C});
}

TEST_CASE("the right Ctrl key works too, and plain letters are only letters") {
  InputMapper m;
  InputMapper::Out out;
  CHECK(m.key(kV, true, false, out) == Action::None);
  m.key(kV, false, false, out);
  m.key(kRightCtrl, true, false, out);
  CHECK(m.key(kV, true, false, out) == Action::Paste);
  CHECK(m.key(kV, true, true, out) == Action::None);
}

TEST_CASE("keys wait for the paste") {
  InputMapper m;
  InputMapper::Out out;
  m.key(kCtrl, true, false, out);
  CHECK(m.key(kV, true, false, out) == Action::Paste);
  m.wait_for_paste();
  out.clear();
  m.key(kV, false, false, out);
  m.key(kCtrl, false, false, out);
  m.key(kA, true, false, out);
  m.key(kA, false, false, out);
  m.tick(kT, out);
  m.tick(kT + 500 * kMs, out);
  CHECK(out.empty());
  SUBCASE("it worked") {
    m.paste_ready(true, out);
    CHECK(strokes(out) == Strokes{CMD, V});
    m.tick(kT + 600 * kMs, out);
    m.tick(kT + 660 * kMs, out);
    CHECK(strokes(out) == Strokes{CMD, V, -V, -CMD, A, -A});
  }
  SUBCASE("it failed") {
    m.paste_ready(false, out);
    CHECK(m.needs_tick());
    m.tick(kT + 600 * kMs, out);
    CHECK(strokes(out) == Strokes{A, -A});
  }
  CHECK_FALSE(m.needs_tick());
  out.clear();
  m.paste_ready(true, out);  // an answer nobody waits for
  CHECK(out.empty());
}

TEST_CASE("a shortcut typed during a tap is reported by tick") {
  InputMapper m;
  InputMapper::Out out;
  m.key(kCtrl, true, false, out);
  m.key(kC, true, false, out);
  m.command(kC, out);
  CHECK(m.key(kV, true, false, out) == Action::None);
  CHECK(m.tick(kT, out) == Action::None);
  CHECK(m.tick(kT + 60 * kMs, out) == Action::Paste);
}

TEST_CASE("losing focus during a paste leaves nothing held") {
  InputMapper m;
  InputMapper::Out out;
  m.key(kCtrl, true, false, out);
  m.key(kV, true, false, out);
  m.wait_for_paste();
  m.key(kA, true, false, out);
  m.release_all(out);
  int balance = 0;
  for (const auto& c : out) balance += c.type == IOSM_KEY_DOWN ? 1 : -1;
  CHECK(balance == 0);
  CHECK_FALSE(m.needs_tick());
  out.clear();
  m.paste_ready(true, out);
  CHECK(out.empty());
  m.key(kA, true, false, out);
  CHECK(strokes(out) == Strokes{A});  // without Ctrl
}
