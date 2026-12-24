#include <arpa/inet.h>
#include <math.h>
#include <string.h>

#include "annexb.h"
#include "check.h"
#include "flow.h"
#include "handshake.h"
#include "held.h"
#include "key_report.h"
#include "pcblist.h"
#include "rotation.h"
#include "settings.h"

static IosmHello hello(uint32_t version, uint32_t kind) {
  IosmHello h = {{'I', 'O', 'S', 'M'}, version, kind};
  return h;
}
static IosmControl touch(uint32_t type, float x, float y) {
  IosmControl c = {.type = type, .v.xy = {x, y}};
  return c;
}
static IosmControl key(uint32_t type, uint32_t page, uint32_t usage) {
  IosmControl c = {.type = type, .v.key = {page, usage}};
  return c;
}
static bool apply(Held *h, IosmControl c) { return held_apply(h, &c); }

// ---- handshake ----
static void strangers_are_not_answered(void) {
  bool valid = true;
  IosmHello h = hello(IOSM_VERSION, IOSM_VIDEO);
  h.magic[0] = 'X';
  iosm_check_hello(&h, false, false, &valid);
  CHECK(!valid);
  h = hello(IOSM_VERSION, 3);
  valid = true;
  iosm_check_hello(&h, false, false, &valid);
  CHECK(!valid);
}
static void other_versions_are_named(void) {
  bool valid = false;
  IosmHello h = hello(IOSM_VERSION - 1, IOSM_VIDEO);
  CHECK(iosm_check_hello(&h, false, false, &valid) == IOSM_BAD_VERSION);
  CHECK(valid);
}
static void only_the_used_kind_is_busy(void) {
  bool valid = false;
  IosmHello v = hello(IOSM_VERSION, IOSM_VIDEO), c = hello(IOSM_VERSION, IOSM_CONTROL);
  CHECK(iosm_check_hello(&v, true, false, &valid) == IOSM_BUSY);
  CHECK(iosm_check_hello(&c, true, false, &valid) == IOSM_OK);
  CHECK(iosm_check_hello(&v, false, true, &valid) == IOSM_OK);
  CHECK(iosm_check_hello(&c, false, true, &valid) == IOSM_BUSY);
}

// ---- held keys and finger ----
static void repeated_presses_and_stray_releases_are_dropped(void) {
  Held h = {0};
  CHECK(apply(&h, key(IOSM_KEY_DOWN, 7, 4)));
  CHECK(!apply(&h, key(IOSM_KEY_DOWN, 7, 4)));
  CHECK(!apply(&h, key(IOSM_KEY_UP, 7, 5)));
  CHECK(!apply(&h, key(IOSM_KEY_UP, 12, 4)));
  CHECK(apply(&h, key(IOSM_KEY_UP, 7, 4)));
  CHECK(!apply(&h, key(IOSM_KEY_UP, 7, 4)));
  CHECK(!apply(&h, touch(IOSM_TOUCH_MOVE, 0, 0)));
  CHECK(!apply(&h, touch(IOSM_TOUCH_UP, 0, 0)));
  CHECK(apply(&h, touch(IOSM_TOUCH_DOWN, 0, 0)));
  CHECK(!apply(&h, touch(IOSM_TOUCH_DOWN, 0, 0)));
}
static void everything_held_is_released_once(void) {
  Held h = {0};
  apply(&h, key(IOSM_KEY_DOWN, 7, 4));
  apply(&h, key(IOSM_KEY_DOWN, 12, 0x40));
  apply(&h, touch(IOSM_TOUCH_DOWN, 0.1f, 0.2f));
  apply(&h, touch(IOSM_TOUCH_MOVE, 0.3f, 0.4f));
  IosmControl out[HELD_MAX];
  CHECK(held_release(&h, out, HELD_MAX) == 3);
  int keys = 0;
  for (int i = 0; i < 3; i++) {
    if (out[i].type == IOSM_TOUCH_UP) CHECK(out[i].v.xy[0] == 0.3f && out[i].v.xy[1] == 0.4f);
    else keys += out[i].type == IOSM_KEY_UP;
  }
  CHECK(keys == 2);
  CHECK(held_release(&h, out, HELD_MAX) == 0);
}
static void a_33rd_key_is_refused(void) {
  Held h = {0};
  for (uint32_t i = 0; i < 32; i++) CHECK(apply(&h, key(IOSM_KEY_DOWN, 7, 4 + i)));
  CHECK(!apply(&h, key(IOSM_KEY_DOWN, 7, 100)));
  apply(&h, touch(IOSM_TOUCH_DOWN, 0, 0));
  IosmControl out[HELD_MAX];
  CHECK(held_release(&h, out, HELD_MAX) == 33);
}
static void only_keyboard_and_buttons_are_accepted(void) {
  Held h = {0};
  CHECK(!apply(&h, key(IOSM_KEY_DOWN, 1, 4)));
  CHECK(!apply(&h, key(IOSM_KEY_DOWN, 7, 0)));
  CHECK(!apply(&h, key(IOSM_KEY_DOWN, 7, 0x100)));
  CHECK(!apply(&h, key(99, 7, 4)));
}
static void positions_stay_on_the_screen(void) {
  Held h = {0};
  IosmControl c = touch(IOSM_TOUCH_DOWN, -3, 7);
  CHECK(held_apply(&h, &c));
  CHECK(c.v.xy[0] == 0 && c.v.xy[1] == 1);
  CHECK(!apply(&h, touch(IOSM_TOUCH_MOVE, NAN, 0.5f)));
  c = touch(IOSM_TOUCH_MOVE, INFINITY, 0.5f);
  CHECK(held_apply(&h, &c) && c.v.xy[0] == 1);
}
static void a_lift_without_a_position_still_lifts(void) {
  Held h = {0};
  apply(&h, touch(IOSM_TOUCH_DOWN, 0.5f, 0.5f));
  IosmControl c = touch(IOSM_TOUCH_UP, NAN, NAN);
  CHECK(held_apply(&h, &c));
  CHECK(c.v.xy[0] == 0.5f && c.v.xy[1] == 0.5f);
  CHECK(!h.touching);
}

// ---- keyboard reports ----
static void language_switch_is_reported_step_by_step(void) {
  KeyReport r = {0};
  CHECK(key_report_set(&r, 0xE0, true));
  CHECK(r.bytes[0] == 1 && r.bytes[2] == 0);
  CHECK(key_report_set(&r, 0x2C, true));
  CHECK(r.bytes[0] == 1 && r.bytes[2] == 0x2C);
  CHECK(key_report_set(&r, 0x2C, false));
  CHECK(r.bytes[0] == 1 && r.bytes[2] == 0);
  CHECK(key_report_set(&r, 0xE0, false));
  CHECK(r.bytes[0] == 0);
}
static void overlapping_keys_keep_their_places(void) {
  KeyReport r = {0};
  key_report_set(&r, 4, true);
  key_report_set(&r, 5, true);
  key_report_set(&r, 4, false);
  CHECK(r.bytes[2] == 0 && r.bytes[3] == 5);
  key_report_set(&r, 6, true);
  CHECK(r.bytes[2] == 6 && r.bytes[3] == 5);
}
static void a_seventh_key_is_left_out(void) {
  KeyReport r = {0};
  for (uint32_t k = 4; k < 10; k++) CHECK(key_report_set(&r, k, true));
  CHECK(!key_report_set(&r, 10, true));
  CHECK(!key_report_set(&r, 10, false));
  CHECK(key_report_set(&r, 0xE7, true));  // modifiers have their own bits
  CHECK(r.bytes[0] == 0x80);
}

// ---- who is on the other end ----
typedef struct {
  uint8_t bytes[2048];
  size_t size;
} List;
static void put(List *l, size_t at, const void *p, size_t n) { memcpy(l->bytes + l->size + at, p, n); }
static void start(List *l) {
  memset(l, 0, sizeof *l);
  uint32_t size = 24;
  memcpy(l->bytes, &size, 4);
  l->size = 24;
}
static void add(List *l, uint16_t local, uint16_t foreign, int32_t uid, int32_t last, int32_t effective, bool socket) {
  uint32_t len = 104, kind = 0x10;
  uint16_t f = htons(foreign), p = htons(local);
  put(l, 0, &len, 4), put(l, 4, &kind, 4), put(l, 16, &f, 2), put(l, 18, &p, 2);
  l->size += 104;
  len = 76, kind = 1;
  put(l, 0, &len, 4), put(l, 4, &kind, 4);
  if (socket) {
    uint16_t stream = 1;
    int32_t tcp = 6;
    put(l, 16, &stream, 2), put(l, 36, &tcp, 4), put(l, 64, &uid, 4), put(l, 68, &last, 4), put(l, 72, &effective, 4);
  }
  l->size += 80;  // records start at multiples of 8
}
static void finish(List *l) {
  uint32_t size = 24;
  put(l, 0, &size, 4);
  l->size += 24;
}
static bool is_kernel(const List *l) { return pcblist_peer_is_kernel(l->bytes, l->size, 5000, 27183); }

static void a_usb_connection_is_recognised(void) {
  List l;
  start(&l);
  add(&l, 27183, 5000, 501, 77, 0, true);  // our own end
  add(&l, 5001, 27183, 501, 88, 0, true);  // someone else's connection
  add(&l, 5000, 27183, 0, 0, 0, true);
  finish(&l);
  CHECK(is_kernel(&l));
}
static void programs_on_the_phone_are_refused(void) {
  const int32_t owners[][3] = {{501, 88, 0}, {0, 88, 0}, {0, 0, 88}, {501, 0, 0}};
  for (int i = 0; i < 4; i++) {
    List l;
    start(&l);
    add(&l, 5000, 27183, owners[i][0], owners[i][1], owners[i][2], true);
    finish(&l);
    CHECK(!is_kernel(&l));
  }
}
static void an_unknown_peer_is_refused(void) {
  List l;
  start(&l);
  add(&l, 27183, 5000, 0, 0, 0, true);  // ports the other way round: not the peer
  finish(&l);
  CHECK(!is_kernel(&l));
  CHECK(!pcblist_peer_is_kernel(l.bytes, 0, 5000, 27183));
}
static void a_closed_socket_does_not_look_like_usb(void) {
  List l;
  start(&l);
  add(&l, 5000, 27183, 0, 0, 0, false);  // record of all zeros
  finish(&l);
  CHECK(!is_kernel(&l));
}
static void any_doubtful_match_is_refused(void) {
  List l;
  start(&l);
  add(&l, 5000, 27183, 0, 0, 0, true);
  add(&l, 5000, 27183, 501, 88, 0, true);
  finish(&l);
  CHECK(!is_kernel(&l));
}
static void cut_off_lists_are_read_safely(void) {
  List l;
  start(&l);
  add(&l, 5000, 27183, 0, 0, 0, true);
  finish(&l);
  for (size_t n = 0; n < 24 + 104 + 76; n++) {
    uint8_t copy[2048];
    memcpy(copy, l.bytes, n);
    CHECK(!pcblist_peer_is_kernel(copy, n, 5000, 27183));
  }
  uint32_t zero = 0;
  memcpy(l.bytes + 24, &zero, 4);  // a record without length must not loop for ever
  CHECK(!is_kernel(&l));
}

// ---- which pictures are sent ----
static void a_new_connection_starts_with_a_key_frame(void) {
  Flow f = {.inflight = 2, .last_dirty = 5};
  bool key = false;
  flow_reset(&f);
  CHECK(flow_should_capture(&f, 5, &key) && key);
  CHECK(!flow_should_capture(&f, 5, &key));  // nothing new
  CHECK(flow_should_capture(&f, 6, &key) && !key);
}
static void fill(Flow *f) {
  bool key;
  flow_reset(f);
  for (long d = 1; d <= 3; d++) CHECK(flow_should_capture(f, d, &key));
}
static void a_slow_pc_gets_the_latest_picture_later(void) {
  Flow f;
  bool key;
  fill(&f);
  CHECK(!flow_should_capture(&f, 4, &key));
  CHECK(f.last_dirty == 3);
  flow_ack(&f, IOSM_ACK_OK);
  CHECK(flow_should_capture(&f, 4, &key) && !key);  // the screen itself has not changed since
}
static void a_damaged_picture_is_answered_with_a_key_frame(void) {
  Flow f;
  bool key;
  fill(&f);
  flow_ack(&f, IOSM_ACK_NEED_KEY);
  CHECK(flow_should_capture(&f, 3, &key) && key);
}
static void a_lost_key_frame_is_made_again(void) {
  Flow f;
  bool key;
  flow_reset(&f);
  CHECK(flow_should_capture(&f, 1, &key) && key);
  flow_dropped(&f, true);
  CHECK(f.inflight == 0);
  CHECK(flow_should_capture(&f, 1, &key) && key);
}
static void a_lost_last_picture_is_sent_again(void) {
  Flow f;
  bool key;
  flow_reset(&f);
  flow_should_capture(&f, 1, &key);
  CHECK(flow_should_capture(&f, 2, &key) && !key);
  flow_dropped(&f, false);
  CHECK(flow_should_capture(&f, 2, &key) && !key);  // or the PC would keep showing picture 1
  CHECK(!flow_should_capture(&f, 2, &key));
}
static void extra_answers_do_not_widen_the_window(void) {
  Flow f;
  bool key;
  flow_reset(&f);
  for (int i = 0; i < 5; i++) flow_ack(&f, IOSM_ACK_OK);
  CHECK(f.inflight == 0);
  int sent = 0;
  for (long d = 1; d <= 10; d++) sent += flow_should_capture(&f, d, &key);
  CHECK(sent == 3);
}

// ---- H.264 packaging ----
static void lengths_become_start_codes(void) {
  const uint8_t in[] = {0, 0, 0, 2, 0x65, 0xAA, 0, 0, 0, 1, 0x41};
  const uint8_t want[] = {0, 0, 0, 1, 0x65, 0xAA, 0, 0, 0, 1, 0x41};
  uint8_t out[sizeof in];
  CHECK(annexb_size(in, sizeof in) == sizeof want);
  CHECK(annexb_write(in, sizeof in, out) == sizeof want);
  CHECK(!memcmp(out, want, sizeof want));
}
static void broken_lengths_are_refused(void) {
  const uint8_t too_long[] = {0, 0, 0, 3, 1, 2}, huge[] = {0xFF, 0xFF, 0xFF, 0xFF, 1}, cut[] = {0, 0, 0, 1, 1, 0, 0},
                empty[] = {0, 0, 0, 0};
  uint8_t out[16];
  CHECK(annexb_size(too_long, sizeof too_long) == 0);
  CHECK(annexb_write(too_long, sizeof too_long, out) == 0);
  CHECK(annexb_size(huge, sizeof huge) == 0);
  CHECK(annexb_size(cut, sizeof cut) == 0);
  CHECK(annexb_size(empty, sizeof empty) == 0);
  CHECK(annexb_size(empty, 0) == 0);
}

static void orientations_become_degrees(void) {
  CHECK(rotation_from_orientation(1) == 0);
  CHECK(rotation_from_orientation(2) == 180);
  CHECK(rotation_from_orientation(3) == 270);
  CHECK(rotation_from_orientation(4) == 90);
  CHECK(rotation_from_orientation(0) == 0);
  CHECK(rotation_from_orientation(99) == 0);
}

static void silly_settings_fall_back(void) {
  CHECK(setting_or(8, 1, 50, 12) == 8);
  CHECK(setting_or(1, 1, 50, 12) == 1);
  CHECK(setting_or(50, 1, 50, 12) == 50);
  CHECK(setting_or(0, 1, 50, 12) == 12);
  CHECK(setting_or(51, 1, 50, 12) == 12);
  CHECK(setting_or(NAN, 0.25, 1, 1) == 1);
  CHECK(encoded_length(750, 1) == 750);
  CHECK(encoded_length(1334, 0.75) == 1000);  // H.264 needs even sizes
  CHECK(encoded_length(1125, 1) == 1124);
}

int main(void) {
  RUN(a_new_connection_starts_with_a_key_frame);
  RUN(a_slow_pc_gets_the_latest_picture_later);
  RUN(a_damaged_picture_is_answered_with_a_key_frame);
  RUN(a_lost_key_frame_is_made_again);
  RUN(a_lost_last_picture_is_sent_again);
  RUN(extra_answers_do_not_widen_the_window);
  RUN(lengths_become_start_codes);
  RUN(broken_lengths_are_refused);
  RUN(orientations_become_degrees);
  RUN(silly_settings_fall_back);
  RUN(strangers_are_not_answered);
  RUN(other_versions_are_named);
  RUN(only_the_used_kind_is_busy);
  RUN(repeated_presses_and_stray_releases_are_dropped);
  RUN(everything_held_is_released_once);
  RUN(a_33rd_key_is_refused);
  RUN(only_keyboard_and_buttons_are_accepted);
  RUN(positions_stay_on_the_screen);
  RUN(a_lift_without_a_position_still_lifts);
  RUN(language_switch_is_reported_step_by_step);
  RUN(overlapping_keys_keep_their_places);
  RUN(a_seventh_key_is_left_out);
  RUN(a_usb_connection_is_recognised);
  RUN(programs_on_the_phone_are_refused);
  RUN(an_unknown_peer_is_refused);
  RUN(a_closed_socket_does_not_look_like_usb);
  RUN(any_doubtful_match_is_refused);
  RUN(cut_off_lists_are_read_safely);
  FINISH();
}
