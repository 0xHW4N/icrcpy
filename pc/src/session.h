#pragma once
// Keeps the connection to the iPhone alive and always holds the newest picture.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "decoder.h"
#include "iosm_protocol.h"
#include "stats.h"
#include "usbmux.h"

uint64_t now_us();

struct DecodedFrame {
  AVFramePtr frame;
  FrameTiming timing;
};

enum class Status { NoService, NoDevice, PortClosed, BadVersion, Busy, Connecting, Streaming, ScreenOff };
const char* status_name(Status);

struct PhoneSize {
  int width = 0, height = 0;
};
struct TouchTimes {
  uint64_t sent_us;      // PC clock
  uint64_t injected_us;  // phone clock
};

// What the iPhone said about its clipboard.
struct ClipReply {
  enum class Kind { Text, Unchanged, NoText, TooLarge, SetDone, SetFailed } kind;
  std::string text;  // UTF-8
};

class Session {
 public:
  // on_change is called from other threads whenever a picture, the status or the rotation is new.
  Session(uint16_t mux_port, std::string udid, std::function<void()> on_change);
  ~Session();

  Status status() const;
  int rotation() const { return rotation_; }
  PhoneSize phone_size() const;
  std::optional<DecodedFrame> take_frame();
  void send(std::vector<IosmControl> messages);
  void set_clipboard(const std::string& utf8);  // at most IOSM_MAX_CLIP bytes; answered by SetDone or SetFailed
  std::optional<ClipReply> take_clip();
  std::optional<int64_t> clock_offset_us() const;  // phone clock - PC clock
  std::optional<TouchTimes> take_touch();          // the last touch the phone confirmed

 private:
  void run();
  Status connect();  // Streaming on success
  bool open(uint32_t kind, Socket& s, Status& why);
  void read_video();
  void read_control();
  void ping();
  void set_status(Status s);
  void add_clip(ClipReply r);
  void pause(int ms);

  const uint16_t mux_port_;
  const std::string udid_;
  const std::function<void()> on_change_;

  Socket video_, control_;  // replaced only while no other thread uses them
  std::atomic<Status> status_{Status::Connecting};
  std::atomic<bool> screen_on_{true}, stop_{false}, broken_{false};
  std::atomic<int> rotation_{0};

  mutable std::mutex mutex_;  // guards everything below
  std::condition_variable wake_;
  bool connected_ = false;
  PhoneSize size_;
  std::optional<DecodedFrame> latest_;
  std::map<uint32_t, uint64_t> sent_at_;
  uint32_t seq_ = 0;
  uint64_t best_round_trip_ = ~uint64_t{0};
  std::optional<int64_t> offset_;
  std::optional<TouchTimes> touch_;
  std::deque<ClipReply> clips_;
  std::thread thread_;
};
