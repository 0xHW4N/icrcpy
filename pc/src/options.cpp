#include "options.h"

#include <charconv>

namespace {
template <typename T>
bool number(const std::string& s, T low, T high, T& out) {
  auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
  return ec == std::errc{} && p == s.data() + s.size() && out >= low && out <= high;
}
}  // namespace

std::optional<Options> parse_options(const std::vector<std::string>& args, std::string& error) {
  Options o;
  for (size_t i = 0; i < args.size(); i++) {
    const std::string& name = args[i];
    if (name == "--stats") {
      o.stats = true;
      continue;
    }
    if (name == "--headless") {
      o.headless = true;
      continue;
    }
    const bool known = name == "--udid" || name == "--bench" || name == "--bench-minutes" || name == "--mux-port" ||
                       name == "--exit-after" || name == "--screenshot" || name == "--script" ||
                       name == "--settings" || name == "--clipboard-file";
    if (!known) {
      error = "unknown option: " + name;
      return {};
    }
    if (++i == args.size()) {
      error = name + " needs a value";
      return {};
    }
    const std::string& value = args[i];
    bool ok = true;
    if (name == "--udid") o.udid = value;
    else if (name == "--bench") ok = number(value, 1, 10000, o.bench);
    else if (name == "--bench-minutes") ok = number(value, 1, 240, o.bench_minutes);
    else if (name == "--mux-port") ok = number<uint16_t>(value, 1, 65535, o.mux_port);
    else if (name == "--exit-after") ok = number(value, 0.0, 1e6, o.exit_after);
    else if (name == "--screenshot") o.screenshot = value;
    else if (name == "--settings") o.settings = value;
    else if (name == "--clipboard-file") o.clipboard_file = value;
    else o.script = value;
    if (!ok) {
      error = name + ": bad value " + value;
      return {};
    }
  }
  return o;
}
