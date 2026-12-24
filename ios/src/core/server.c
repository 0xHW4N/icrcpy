#include "server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "handshake.h"
#include "held.h"
#include "phone_clock.h"

// The PC pings five times a second, so a control connection this quiet is dead.
enum { HELLO_SECONDS = 2, SILENCE_SECONDS = 3, EVENT_SECONDS = 1 };

static ServerCallbacks cb;
static uint32_t screen_width, screen_height;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;  // guards everything below
static bool video_busy, control_busy;                     // from the greeting until all is cleaned up
static int video_fd = -1, control_fd = -1;
static unsigned video_number;                             // tells one video connection from the next

static bool read_all(int fd, void *data, size_t size) {
  for (char *p = data; size;) {
    ssize_t n = recv(fd, p, size, 0);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    p += n;
    size -= (size_t)n;
  }
  return true;
}
bool server_write(int fd, const void *data, size_t size) {
  for (const char *p = data; size;) {
    ssize_t n = send(fd, p, size, 0);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    p += n;
    size -= (size_t)n;
  }
  return true;
}
static void set_timeout(int fd, int option, int seconds) {
  struct timeval t = {.tv_sec = seconds};
  setsockopt(fd, SOL_SOCKET, option, &t, sizeof t);
}

// The event and what follows it go out in one piece, whichever threads are sending.
static void send_with(uint32_t type, uint32_t value, uint64_t time, const char *text) {
  const IosmEvent e = {type, value, time};
  pthread_mutex_lock(&lock);
  // After a partial write the PC could no longer make sense of the stream: end it.
  if (control_fd >= 0 && !(server_write(control_fd, &e, sizeof e) && (!text || server_write(control_fd, text, value))))
    shutdown(control_fd, SHUT_RDWR);
  pthread_mutex_unlock(&lock);
}
static void send_event(uint32_t type, uint32_t value, uint64_t time) { send_with(type, value, time, NULL); }
void server_send_event(uint32_t type, uint32_t value) { send_event(type, value, phone_us()); }
void server_send_clip(const char *utf8, size_t size) { send_with(IOSM_CLIP_TEXT, (uint32_t)size, phone_us(), utf8); }

static void serve_video(int fd) {
  set_timeout(fd, SO_RCVTIMEO, 0);  // a still screen has nothing to acknowledge
  pthread_mutex_lock(&lock);
  video_fd = fd;
  video_number++;
  pthread_mutex_unlock(&lock);
  cb.video_ready(fd);
  uint8_t ack;
  while (read_all(fd, &ack, 1)) cb.video_ack(ack);
  pthread_mutex_lock(&lock);
  video_fd = -1;
  pthread_mutex_unlock(&lock);
  shutdown(fd, SHUT_RDWR);  // wakes a writer that is still sending
  cb.video_closed();
}

// False if the connection is of no more use.
static bool receive_clip(int fd, uint32_t size) {
  if (size > IOSM_MAX_CLIP) return false;
  char *text = malloc(size + 1);
  const bool whole = text && read_all(fd, text, size);
  if (whole) {
    text[size] = 0;
    const bool done = cb.clip_set && cb.clip_set(text, size);
    server_send_event(IOSM_CLIP_SET_DONE, done);
  }
  free(text);
  return whole;
}

static void serve_control(int fd) {
  set_timeout(fd, SO_RCVTIMEO, SILENCE_SECONDS);
  set_timeout(fd, SO_SNDTIMEO, EVENT_SECONDS);
  pthread_mutex_lock(&lock);
  control_fd = fd;
  const unsigned partner = video_number;
  pthread_mutex_unlock(&lock);
  cb.control_ready();

  Held held = {0};
  IosmControl c;
  while (read_all(fd, &c, sizeof c)) {
    const uint64_t now = phone_us();
    if (c.type == IOSM_PING) {
      send_event(IOSM_PONG, c.seq, now);
    } else if (c.type == IOSM_CLIP_SET) {
      if (!receive_clip(fd, c.v.key[0])) break;
    } else if (c.type == IOSM_CLIP_WATCH) {
      if (cb.clip_watch) cb.clip_watch();
      else server_send_event(IOSM_CLIP_NONE, IOSM_CLIP_UNCHANGED);
    } else if (held_apply(&held, &c)) {
      cb.input(&c);
      if (c.type == IOSM_TOUCH_DOWN) send_event(IOSM_TOUCH_ACK, c.seq, now);
    }
  }

  pthread_mutex_lock(&lock);
  control_fd = -1;
  if (video_fd >= 0 && video_number == partner) shutdown(video_fd, SHUT_RDWR);  // same PC, gone as well
  pthread_mutex_unlock(&lock);
  IosmControl ups[HELD_MAX];
  const int n = held_release(&held, ups, HELD_MAX);
  for (int i = 0; i < n; i++) cb.input(&ups[i]);
  cb.control_closed();
}

static void *serve(void *arg) {
  const int fd = (int)(intptr_t)arg;
#ifdef __APPLE__
  pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
  IosmHello hello;
  bool valid = false;
  if (read_all(fd, &hello, sizeof hello)) {
    pthread_mutex_lock(&lock);
    const uint32_t result = iosm_check_hello(&hello, video_busy, control_busy, &valid);
    bool *busy = hello.kind == IOSM_VIDEO ? &video_busy : &control_busy;
    const bool mine = valid && result == IOSM_OK;
    if (mine) *busy = true;
    pthread_mutex_unlock(&lock);
    if (valid) {
      IosmWelcome w = {{0}, IOSM_VERSION, result, screen_width, screen_height};
      memcpy(w.magic, IOSM_MAGIC, 4);
      if (server_write(fd, &w, sizeof w) && mine) (hello.kind == IOSM_VIDEO ? serve_video : serve_control)(fd);
    }
    if (mine) {
      pthread_mutex_lock(&lock);
      *busy = false;
      pthread_mutex_unlock(&lock);
    }
  }
  close(fd);
  return NULL;
}

int server_listen(uint16_t port) {
  const int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  if (s < 0) return -1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8)) {
    close(s);
    return -1;
  }
  return s;
}

void server_run(int listener, uint32_t width, uint32_t height, const ServerCallbacks *callbacks) {
  cb = *callbacks;
  screen_width = width;
  screen_height = height;
  for (;;) {
    const int fd = accept(listener, NULL, NULL), one = 1;
    if (fd < 0) {
      if (errno != EINTR && errno != ECONNABORTED) usleep(100000);  // e.g. out of descriptors: do not spin
      continue;
    }
    pthread_t t;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    set_timeout(fd, SO_RCVTIMEO, HELLO_SECONDS);
    // Checked before a thread is spent on it, so other programs cannot tie the server up.
    if (!cb.peer_ok(fd) || pthread_create(&t, NULL, serve, (void *)(intptr_t)fd)) {
      close(fd);
      continue;
    }
    pthread_detach(t);
  }
}