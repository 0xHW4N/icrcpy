#include "stats.h"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace {
constexpr uint64_t kKeepUs = 60'000'000;
constexpr uint64_t kStillUs = 100'000;  // a longer gap means the screen was not moving

Stats::Summary summarize(std::vector<float> v) {
  if (v.empty()) return {};
  std::sort(v.begin(), v.end());
  auto at = [&](double q) { return static_cast<double>(v[static_cast<size_t>(q * static_cast<double>(v.size() - 1))]); };
  return {v.size(), at(0.5), at(0.95)};
}
std::string line(const char* name, const Stats::Summary& s) {
  char text[96];
  std::snprintf(text, sizeof text, "%-14s%8.1f%8.1f  (%zu)\n", name, s.median, s.p95, s.count);
  return text;
}
}  // namespace

void Stats::add_frame(const FrameTiming& t, uint64_t shown_us, int64_t offset_us) {
  const auto start = static_cast<int64_t>(t.start_us) - offset_us;
  auto ms = [](int64_t us) { return static_cast<float>(static_cast<double>(us) / 1000.0); };
  const auto arrived = static_cast<int64_t>(t.arrived_us), decoded = static_cast<int64_t>(t.decoded_us),
             shown = static_cast<int64_t>(shown_us);
  frames_.push_back({static_cast<uint64_t>(start), ms(t.capture_us), ms(t.encode_us),
                     ms(arrived - start - t.capture_us - t.encode_us), ms(decoded - arrived), ms(shown - decoded),
                     ms(shown - start)});
  while (frames_.back().start_us - frames_.front().start_us > kKeepUs) frames_.pop_front();
}

void Stats::add_touch(uint64_t now_us, uint64_t latency_us) {
  touches_.push_back({now_us, static_cast<float>(static_cast<double>(latency_us) / 1000.0)});
  while (now_us - touches_.front().at_us > kKeepUs) touches_.pop_front();
}

Stats::Report Stats::report(uint64_t since_us) const {
  std::vector<float> v[6], touch;
  uint64_t previous = 0, moving_us = 0;
  size_t moving = 0;
  for (const auto& f : frames_) {
    if (f.start_us < since_us) continue;
    const float values[6] = {f.capture, f.encode, f.usb, f.decode, f.show, f.total};
    for (int i = 0; i < 6; i++) v[i].push_back(values[i]);
    if (previous && f.start_us - previous < kStillUs) {
      moving_us += f.start_us - previous;
      moving++;
    }
    previous = f.start_us;
  }
  for (const auto& t : touches_)
    if (t.at_us >= since_us) touch.push_back(t.ms);
  Report r{summarize(v[0]), summarize(v[1]), summarize(v[2]), summarize(v[3]),
           summarize(v[4]), summarize(v[5]), summarize(touch), 0};
  if (moving_us) r.fps = static_cast<double>(moving) * 1e6 / static_cast<double>(moving_us);
  return r;
}

std::string Stats::title(uint64_t now_us) const {
  const Report r = report(now_us > 1'000'000 ? now_us - 1'000'000 : 0);
  if (!r.total.count) return {};
  char text[160];
  std::snprintf(text, sizeof text, "%.0f fps | capture %.0f encode %.0f usb %.0f decode %.0f show %.0f = %.0f ms", r.fps,
                r.capture.median, r.encode.median, r.usb.median, r.decode.median, r.show.median, r.total.median);
  return text;
}

std::string Stats::summary() const {
  const Report r = report();
  if (!r.total.count) return "no frames";
  char fps[48];
  std::snprintf(fps, sizeof fps, "fps while moving: %.1f\n", r.fps);
  return "last minute, ms  median     p95\n" + line("capture", r.capture) + line("encode", r.encode) + line("usb", r.usb) +
         line("decode", r.decode) + line("show", r.show) + line("total", r.total) + line("touch>picture", r.touch) + fps;
}
