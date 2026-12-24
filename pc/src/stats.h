#pragma once
// Latency statistics over the last minute.
#include <cstdint>
#include <deque>
#include <string>

struct FrameTiming {
  uint64_t start_us;  // capture start, phone clock
  uint64_t arrived_us, decoded_us;
  uint32_t capture_us, encode_us;
};

class Stats {
 public:
  struct Summary {
    size_t count = 0;
    double median = 0, p95 = 0;  // ms
  };
  struct Report {
    Summary capture, encode, usb, decode, show, total, touch;
    double fps = 0;  // while the picture was moving
  };
  // offset_us = phone clock - PC clock
  void add_frame(const FrameTiming& t, uint64_t shown_us, int64_t offset_us);
  void add_touch(uint64_t now_us, uint64_t latency_us);
  Report report(uint64_t since_us = 0) const;
  std::string title(uint64_t now_us) const;  // last second, empty if nothing was shown
  std::string summary() const;

 private:
  struct Frame {
    uint64_t start_us;  // PC clock
    float capture, encode, usb, decode, show, total;
  };
  struct Touch {
    uint64_t at_us;
    float ms;
  };
  std::deque<Frame> frames_;
  std::deque<Touch> touches_;
};
