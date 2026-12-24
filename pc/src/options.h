#pragma once
#include <optional>
#include <string>
#include <vector>

#include "usbmux.h"

struct Options {
  std::string udid;
  bool stats = false;
  int bench = 0;          // number of swipes
  int bench_minutes = 0;  // swipe for this long, report the last minute
  // For the tests only:
  uint16_t mux_port = kMuxPort;
  bool headless = false;
  double exit_after = 0;  // seconds, 0 = never
  std::string screenshot, script;
  std::string settings;        // used instead of the user's settings file
  std::string clipboard_file;  // used instead of the PC's clipboard
};

// Nothing and an error text if the arguments are wrong.
std::optional<Options> parse_options(const std::vector<std::string>& args, std::string& error);
