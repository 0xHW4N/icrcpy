#include <windows.h>

#include <charconv>
#include <cstdio>
#include <string>
#include <vector>

#include "options.h"
#include "session.h"
#include "window.h"

namespace {
// A windowed program has no console of its own: use the one it was started from, unless redirected.
void attach_output() {
  if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) != FILE_TYPE_UNKNOWN) return;
  if (!AttachConsole(ATTACH_PARENT_PROCESS)) return;
  std::freopen("CONOUT$", "w", stdout);
  std::freopen("CONOUT$", "w", stderr);
}

int run_headless(const Options& o) {
  Session session(o.mux_port, o.udid, [] {});
  const uint64_t end = now_us() + static_cast<uint64_t>(o.exit_after * 1e6);
  std::string last;
  int frames = 0;
  bool offset_ok = false;
  while (now_us() < end) {
    if (std::string s = status_name(session.status()); s != last) {
      std::printf("{\"status\": \"%s\"}\n", s.c_str());
      last = s;
    }
    if (auto f = session.take_frame()) {
      frames++;
      if (auto offset = session.clock_offset_us()) {
        const int64_t age = static_cast<int64_t>(f->timing.decoded_us - f->timing.start_us) + *offset;
        offset_ok = age >= 0 && age < 100'000;
      }
    }
    Sleep(2);
  }
  std::printf("{\"frames\": %d, \"rotation\": %d, \"clock_offset_ok\": %s}\n", frames, session.rotation(),
              offset_ok ? "true" : "false");
  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  attach_output();
  std::string error;
  auto options = parse_options({argv + 1, argv + argc}, error);
  if (!options) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 2;
  }
  if (options->headless) return run_headless(*options);
  return run_window(*options);
}
