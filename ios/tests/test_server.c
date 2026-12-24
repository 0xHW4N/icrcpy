// Talks to the real server over real connections; only the iPhone parts are replaced.
#include <arpa/inet.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "check.h"
#include "server.h"

static uint16_t port;
static atomic_bool from_usb = true;
static atomic_int acks, video_open, control_open, wrong_order;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static IosmControl inputs[64];
static int input_count;

static bool peer_ok(int fd) { (void)fd; return from_usb; }
static void input(const IosmControl *c) {
  pthread_mutex_lock(&lock);
  if (!control_open) wrong_order++;
  if (input_count < 64) inputs[input_count++] = *c;
  pthread_mutex_unlock(&lock);
}
static void video_ready(int fd) { (void)fd; if (video_open++) wrong_order++; }
static void video_ack(uint8_t a) { acks += a; }
static void video_closed(void) { video_open--; }
static void control_ready(void) {
  if (control_open++) wrong_order++;
  server_send_event(IOSM_ORIENTATION, 90);
}
static void control_closed(void) { control_open--; }
static atomic_int clips, clip_accepted = true;
static char *clip;
static size_t clip_size;
static bool clip_set(const char *text, size_t size) {
  free(clip);
  clip = malloc(size + 1);
  memcpy(clip, text, size);
  clip_size = size;
  clips++;
  return clip_accepted;
}
static atomic_int watches, inputs_at_watch;
static void clip_watch(void) {
  usleep(100000);  // a key that follows must wait for this
  pthread_mutex_lock(&lock);
  inputs_at_watch = input_count;
  pthread_mutex_unlock(&lock);
  watches++;
}

static void *run(void *arg) {
  static const ServerCallbacks callbacks = {peer_ok, input, video_ready, video_ack, video_closed, control_ready, control_closed,
                                            clip_set, clip_watch};
  server_run(*(int *)arg, 750, 1334, &callbacks);
  return NULL;
}

static int dial(void) {
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  CHECK(connect(s, (struct sockaddr *)&a, sizeof a) == 0);
  struct timeval t = {6, 0};
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
  return s;
}
static bool get(int s, void *p, size_t n) { return recv(s, p, n, MSG_WAITALL) == (ssize_t)n; }
static bool ended(int s) { char c; return recv(s, &c, 1, 0) == 0 || errno == ECONNRESET; }
static uint32_t greet(int s, uint32_t version, uint32_t kind) {
  IosmHello h = {{'I', 'O', 'S', 'M'}, version, kind};
  IosmWelcome w;
  send(s, &h, sizeof h, 0);
  if (!get(s, &w, sizeof w)) return 99;
  CHECK(!memcmp(w.magic, "IOSM", 4) && w.version == IOSM_VERSION && w.width == 750 && w.height == 1334);
  return w.result;
}
static int open_kind(uint32_t kind) {
  int s = dial();
  CHECK(greet(s, IOSM_VERSION, kind) == IOSM_OK);
  return s;
}
static void say(int s, uint32_t type, uint32_t seq, uint32_t page, uint32_t usage) {
  IosmControl c = {.type = type, .seq = seq, .v.key = {page, usage}};
  send(s, &c, sizeof c, 0);
}
static bool wait_until(atomic_int *v, int wanted) {
  for (int i = 0; i < 500 && *v != wanted; i++) usleep(10000);
  return *v == wanted;
}
static void all_closed(void) { CHECK(wait_until(&video_open, 0) && wait_until(&control_open, 0)); usleep(50000); }
static void expect_event(int s, uint32_t type, uint32_t value) {
  IosmEvent e = {0};
  CHECK(get(s, &e, sizeof e) && e.type == type && e.value == value && e.phone_us > 0);
}

static void others_on_the_phone_get_no_answer(void) {
  from_usb = false;
  int s = dial();
  CHECK(greet(s, IOSM_VERSION, IOSM_CONTROL) == 99);
  close(s);
  from_usb = true;
}
static void nonsense_gets_no_answer(void) {
  int s = dial();
  send(s, "GET / HTTP/1.1\r\n", 16, 0);
  CHECK(ended(s));
  close(s);
}
static void silence_is_not_waited_for(void) {
  int s = dial();
  CHECK(ended(s));  // within the 6 s this socket waits
  close(s);
}
static void an_old_pc_is_told(void) {
  int s = dial();
  CHECK(greet(s, IOSM_VERSION + 1, IOSM_VIDEO) == IOSM_BAD_VERSION);
  CHECK(ended(s));
  close(s);
  CHECK(video_open == 0);
}
static void a_second_pc_waits_its_turn(void) {
  int first = open_kind(IOSM_VIDEO), second = dial();
  CHECK(greet(second, IOSM_VERSION, IOSM_VIDEO) == IOSM_BUSY);
  close(second);
  CHECK(wait_until(&video_open, 1));
  close(first);
  all_closed();
  close(open_kind(IOSM_VIDEO));
  all_closed();
}
static void acknowledgements_arrive(void) {
  int s = open_kind(IOSM_VIDEO);
  acks = 0;
  send(s, "\1\2\1", 3, 0);
  CHECK(wait_until(&acks, 4));
  close(s);
  all_closed();
}
static void control_starts_with_the_state_and_answers(void) {
  int s = open_kind(IOSM_CONTROL);
  expect_event(s, IOSM_ORIENTATION, 90);
  say(s, IOSM_PING, 7, 0, 0);
  expect_event(s, IOSM_PONG, 7);
  say(s, IOSM_TOUCH_DOWN, 8, 0, 0);
  expect_event(s, IOSM_TOUCH_ACK, 8);
  server_send_event(IOSM_SCREEN, 0);
  expect_event(s, IOSM_SCREEN, 0);
  close(s);
  all_closed();
  server_send_event(IOSM_SCREEN, 1);  // nobody there: must simply do nothing
}
static void unplugging_releases_everything(void) {
  int s = open_kind(IOSM_CONTROL);
  input_count = 0;
  say(s, IOSM_KEY_DOWN, 1, 7, 4);
  say(s, IOSM_KEY_DOWN, 2, 7, 4);  // dropped
  say(s, IOSM_TOUCH_DOWN, 3, 0, 0);
  expect_event(s, IOSM_ORIENTATION, 90);
  expect_event(s, IOSM_TOUCH_ACK, 3);
  close(s);
  all_closed();
  CHECK(input_count == 4);
  int ups = 0;
  for (int i = 2; i < input_count; i++) ups += inputs[i].type == IOSM_KEY_UP || inputs[i].type == IOSM_TOUCH_UP;
  CHECK(ups == 2);
}
static void a_frozen_pc_lets_go_of_everything(void) {
  int video = open_kind(IOSM_VIDEO), s = open_kind(IOSM_CONTROL);
  input_count = 0;
  say(s, IOSM_KEY_DOWN, 1, 7, 4);
  CHECK(ended(video));  // the pair ends together
  all_closed();
  CHECK(input_count == 2 && inputs[1].type == IOSM_KEY_UP);
  close(video);
  close(s);
}

static void version_1_is_told(void) {
  int s = dial();
  CHECK(greet(s, 1, IOSM_CONTROL) == IOSM_BAD_VERSION);
  close(s);
}

static char *letters(size_t size) {
  char *t = malloc(size + 1);
  for (size_t i = 0; i < size; i++) t[i] = (char)('a' + i % 23);
  return t;
}
static void send_text(int s, const char *text, size_t size) {
  say(s, IOSM_CLIP_SET, 1, (uint32_t)size, 0);
  for (size_t done = 0; done < size;) {
    ssize_t n = send(s, text + done, size - done, 0);
    if (n <= 0) break;
    done += (size_t)n;
  }
}
static void clipboard_text_arrives_whole(void) {
  int s = open_kind(IOSM_CONTROL);
  expect_event(s, IOSM_ORIENTATION, 90);
  const size_t sizes[] = {5, 0, IOSM_MAX_CLIP};
  char *text = letters(IOSM_MAX_CLIP);
  for (int i = 0; i < 3; i++) {
    clip_accepted = i != 1;
    send_text(s, text, sizes[i]);
    expect_event(s, IOSM_CLIP_SET_DONE, i != 1);
    CHECK(clip_size == sizes[i] && !memcmp(clip, text, sizes[i]));
  }
  clip_accepted = true;
  say(s, IOSM_PING, 9, 0, 0);  // the stream is still in step
  expect_event(s, IOSM_PONG, 9);
  free(text);
  close(s);
  all_closed();
}
static void an_oversized_clipboard_ends_the_connection(void) {
  int s = open_kind(IOSM_CONTROL);
  expect_event(s, IOSM_ORIENTATION, 90);
  clips = 0;
  say(s, IOSM_CLIP_SET, 1, IOSM_MAX_CLIP + 1, 0);
  CHECK(ended(s));
  CHECK(clips == 0);
  close(s);
  all_closed();
}
static void a_watch_is_taken_before_the_next_key(void) {
  int s = open_kind(IOSM_CONTROL);
  input_count = 0;
  watches = 0;
  say(s, IOSM_CLIP_WATCH, 1, 0, 0);
  say(s, IOSM_KEY_DOWN, 2, 7, 6);
  CHECK(wait_until(&watches, 1));
  CHECK(inputs_at_watch == 0);
  close(s);
  all_closed();
  CHECK(input_count == 2);
}
static void *send_clips(void *text) {
  for (int i = 0; i < 5; i++) server_send_clip(text, 300000);
  return NULL;
}
static void clip_text_and_pongs_do_not_mix(void) {
  int s = open_kind(IOSM_CONTROL);
  expect_event(s, IOSM_ORIENTATION, 90);
  char *text = letters(300000), *got = malloc(300000);
  pthread_t t;
  pthread_create(&t, NULL, send_clips, text);
  for (uint32_t i = 0; i < 50; i++) say(s, IOSM_PING, i, 0, 0);
  int pongs = 0, texts = 0;
  for (int i = 0; i < 55; i++) {
    IosmEvent e = {0};
    if (!get(s, &e, sizeof e)) break;
    if (e.type == IOSM_PONG) pongs += e.value == (uint32_t)pongs;
    if (e.type == IOSM_CLIP_TEXT && e.value == 300000) texts += get(s, got, 300000) && !memcmp(got, text, 300000);
  }
  CHECK(pongs == 50 && texts == 5);
  pthread_join(t, NULL);
  close(s);
  all_closed();
  server_send_clip(text, 5);  // nobody there: must simply do nothing
  free(text);
  free(got);
}
static void unplugging_in_the_middle_of_a_text_releases_everything(void) {
  int s = open_kind(IOSM_CONTROL);
  input_count = 0;
  clips = 0;
  say(s, IOSM_KEY_DOWN, 1, 7, 4);
  say(s, IOSM_CLIP_SET, 2, 1000, 0);
  send(s, "only this", 9, 0);
  CHECK(wait_until(&control_open, 1));
  close(s);
  all_closed();
  CHECK(clips == 0);
  CHECK(input_count == 2 && inputs[1].type == IOSM_KEY_UP);
}

int main(void) {
  signal(SIGPIPE, SIG_IGN);
  int s = server_listen(0);
  struct sockaddr_in a;
  socklen_t n = sizeof a;
  CHECK(s >= 0 && !getsockname(s, (struct sockaddr *)&a, &n));
  CHECK(a.sin_addr.s_addr == htonl(INADDR_LOOPBACK));
  port = ntohs(a.sin_port);
  pthread_t t;
  pthread_create(&t, NULL, run, &s);
  RUN(others_on_the_phone_get_no_answer);
  RUN(nonsense_gets_no_answer);
  RUN(silence_is_not_waited_for);
  RUN(an_old_pc_is_told);
  RUN(a_second_pc_waits_its_turn);
  RUN(acknowledgements_arrive);
  RUN(control_starts_with_the_state_and_answers);
  RUN(unplugging_releases_everything);
  RUN(a_frozen_pc_lets_go_of_everything);
  RUN(version_1_is_told);
  RUN(clipboard_text_arrives_whole);
  RUN(an_oversized_clipboard_ends_the_connection);
  RUN(a_watch_is_taken_before_the_next_key);
  RUN(clip_text_and_pongs_do_not_mix);
  RUN(unplugging_in_the_middle_of_a_text_releases_everything);
  CHECK(wrong_order == 0);
  free(clip);
  FINISH();
}
