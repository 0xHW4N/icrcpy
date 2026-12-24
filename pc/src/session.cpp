#include "session.h"

#include <chrono>
#include <cstring>

namespace {
constexpr int kRetryMs = 1000, kPingMs = 200, kSilenceMs = 3000, kStateMs = 1000;
}

uint64_t now_us() {
  using namespace std::chrono;
  return static_cast<uint64_t>(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count());
}

const char* status_name(Status s) {
  static const char* const names[] = {"NoService", "NoDevice",   "PortClosed", "BadVersion",
                                      "Busy",      "Connecting", "Streaming",  "ScreenOff"};
  return names[static_cast<int>(s)];
}

Session::Session(uint16_t mux_port, std::string udid, std::function<void()> on_change)
    : mux_port_(mux_port), udid_(std::move(udid)), on_change_(std::move(on_change)) {
  thread_ = std::thread([this] { run(); });
}

Session::~Session() {
  {
    std::lock_guard lock(mutex_);
    stop_ = true;
    if (connected_) {
      video_.shutdown();
      control_.shutdown();
    }
  }
  wake_.notify_all();
  thread_.join();
}

Status Session::status() const {
  const Status s = status_;
  return s == Status::Streaming && !screen_on_ ? Status::ScreenOff : s;
}
void Session::set_status(Status s) {
  if (status_.exchange(s) != s) on_change_();
}
PhoneSize Session::phone_size() const {
  std::lock_guard lock(mutex_);
  return size_;
}
std::optional<DecodedFrame> Session::take_frame() {
  std::lock_guard lock(mutex_);
  return std::exchange(latest_, std::nullopt);
}
std::optional<int64_t> Session::clock_offset_us() const {
  std::lock_guard lock(mutex_);
  return offset_;
}
std::optional<TouchTimes> Session::take_touch() {
  std::lock_guard lock(mutex_);
  return std::exchange(touch_, std::nullopt);
}

std::optional<ClipReply> Session::take_clip() {
  std::lock_guard lock(mutex_);
  if (clips_.empty()) return {};
  ClipReply r = std::move(clips_.front());
  clips_.pop_front();
  return r;
}
void Session::add_clip(ClipReply r) {
  {
    std::lock_guard lock(mutex_);
    clips_.push_back(std::move(r));
  }
  on_change_();
}

void Session::pause(int ms) {
  std::unique_lock lock(mutex_);
  wake_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return stop_ || broken_; });
}

void Session::run() {
  while (!stop_) {
    broken_ = false;
    const Status s = connect();
    if (s != Status::Streaming) {
      set_status(s);
      pause(kRetryMs);
      continue;
    }
    // Streaming is announced by read_control once the iPhone has told how it is held.
    std::thread control([this] { read_control(); });
    std::thread pinger([this] { ping(); });
    read_video();
    {
      std::lock_guard lock(mutex_);
      connected_ = false;
      broken_ = true;
      latest_.reset();
    }
    wake_.notify_all();
    video_.shutdown();
    control_.shutdown();
    control.join();
    pinger.join();
    video_ = Socket();
    control_ = Socket();
    if (stop_) break;
    set_status(Status::Connecting);
    broken_ = false;
    pause(kRetryMs);
  }
}

bool Session::open(uint32_t kind, Socket& s, Status& why) {
  auto r = mux_connect(mux_port_, IOSM_PORT, udid_);
  switch (r.error) {
    case MuxError::None: break;
    case MuxError::NoService: why = Status::NoService; return false;
    case MuxError::NoDevice: why = Status::NoDevice; return false;
    case MuxError::Refused: why = Status::PortClosed; return false;
    case MuxError::Protocol: why = Status::Connecting; return false;
  }
  IosmHello hello{{}, IOSM_VERSION, kind};
  std::memcpy(hello.magic, IOSM_MAGIC, 4);
  IosmWelcome w;
  why = Status::Connecting;
  if (!r.socket.write_all(&hello, sizeof hello) || !r.socket.read_exact(&w, sizeof w) ||
      std::memcmp(w.magic, IOSM_MAGIC, 4) != 0)
    return false;
  if (w.result != IOSM_OK || w.version != IOSM_VERSION) {
    why = w.result == IOSM_BUSY ? Status::Busy : Status::BadVersion;
    return false;
  }
  if (w.width == 0 || w.height == 0 || w.width > 16384 || w.height > 16384) return false;
  s = std::move(r.socket);
  std::lock_guard lock(mutex_);
  size_ = {static_cast<int>(w.width), static_cast<int>(w.height)};
  return true;
}

Status Session::connect() {
  Socket video, control;
  Status why;
  if (!open(IOSM_VIDEO, video, why) || !open(IOSM_CONTROL, control, why)) return why;
  video.set_timeout(0);              // a still screen sends nothing for as long as it likes
  control.set_timeout(kSilenceMs);   // but every ping must be answered
  std::lock_guard lock(mutex_);
  video_ = std::move(video);
  control_ = std::move(control);
  connected_ = !stop_;
  screen_on_ = true;
  rotation_ = 0;
  sent_at_.clear();
  best_round_trip_ = ~uint64_t{0};
  offset_.reset();
  touch_.reset();
  clips_.clear();
  if (stop_) broken_ = true;
  return Status::Streaming;
}

void Session::read_video() {
  Decoder decoder;
  std::vector<uint8_t> data;
  bool need_key = false;
  IosmFrame h;
  while (!broken_ && !stop_ && video_.read_exact(&h, sizeof h) && h.size > 0 && h.size <= IOSM_MAX_FRAME) {
    data.resize(h.size);
    if (!video_.read_exact(data.data(), data.size())) return;
    const uint64_t arrived = now_us();
    AVFramePtr frame;
    uint8_t ack = IOSM_ACK_OK;
    if (need_key && !h.key) {
      // Pictures that depend on the damaged one would only show garbage.
    } else if (decoder.decode(data.data(), data.size(), frame)) {
      need_key = false;
    } else {
      need_key = true;
      ack = IOSM_ACK_NEED_KEY;
    }
    if (!video_.write_all(&ack, 1)) return;
    if (!frame) continue;
    {
      std::lock_guard lock(mutex_);
      latest_ = DecodedFrame{std::move(frame), {h.start_us, arrived, now_us(), h.capture_us, h.encode_us}};
    }
    on_change_();
  }
}

void Session::read_control() {
  IosmEvent e;
  while (control_.read_exact(&e, sizeof e)) {
    const uint64_t t = now_us();
    if (e.type == IOSM_ORIENTATION) {
      if (e.value % 90 == 0 && e.value < 360) rotation_ = static_cast<int>(e.value);
      on_change_();
    } else if (e.type == IOSM_SCREEN) {
      screen_on_ = e.value != 0;
      set_status(Status::Streaming);  // the first one follows the rotation
      on_change_();
    } else if (e.type == IOSM_CLIP_TEXT) {
      if (e.value > IOSM_MAX_CLIP) break;
      ClipReply r{ClipReply::Kind::Text, std::string(e.value, 0)};
      if (!control_.read_exact(r.text.data(), r.text.size())) break;
      add_clip(std::move(r));
    } else if (e.type == IOSM_CLIP_NONE) {
      add_clip({e.value == IOSM_CLIP_NO_TEXT     ? ClipReply::Kind::NoText
                : e.value == IOSM_CLIP_TOO_LARGE ? ClipReply::Kind::TooLarge
                                                 : ClipReply::Kind::Unchanged,
                {}});
    } else if (e.type == IOSM_CLIP_SET_DONE) {
      add_clip({e.value ? ClipReply::Kind::SetDone : ClipReply::Kind::SetFailed, {}});
    } else if (e.type == IOSM_TOUCH_ACK || e.type == IOSM_PONG) {
      std::lock_guard lock(mutex_);
      auto it = sent_at_.find(e.value);
      if (it == sent_at_.end()) continue;
      const uint64_t sent = it->second;
      sent_at_.erase(it);
      if (e.type == IOSM_TOUCH_ACK) {
        touch_ = TouchTimes{sent, e.phone_us};
      } else if (t - sent < best_round_trip_) {
        best_round_trip_ = t - sent;
        offset_ = static_cast<int64_t>(e.phone_us) - static_cast<int64_t>((sent + t) / 2);
      }
    }
  }
  video_.shutdown();  // ends read_video, which starts the reconnect
}

void Session::ping() {
  const uint64_t began = now_us();
  while (!stop_ && !broken_) {
    IosmControl c{};
    c.type = IOSM_PING;
    send({c});
    pause(kPingMs);
    if (!broken_ && now_us() - began > kStateMs * 1000) set_status(Status::Streaming);  // it says nothing: show it anyway
  }
}

void Session::send(std::vector<IosmControl> messages) {
  std::lock_guard lock(mutex_);
  if (!connected_ || messages.empty()) return;
  for (auto& c : messages) {
    c.seq = ++seq_;
    if (c.type == IOSM_PING || c.type == IOSM_TOUCH_DOWN) sent_at_[c.seq] = now_us();
  }
  if (!control_.write_all(messages.data(), messages.size() * sizeof messages[0])) {
    connected_ = false;
    control_.shutdown();
  }
}

void Session::set_clipboard(const std::string& utf8) {
  IosmControl c{};
  c.type = IOSM_CLIP_SET;
  c.v.key[0] = static_cast<uint32_t>(utf8.size());
  std::lock_guard lock(mutex_);  // held for both parts: nothing may come between them
  if (!connected_) return;
  c.seq = ++seq_;
  if (!control_.write_all(&c, sizeof c) || !control_.write_all(utf8.data(), utf8.size())) {
    connected_ = false;
    control_.shutdown();
  }
}
