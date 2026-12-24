#include <doctest/doctest.h>

#include <cstring>

#include "usbmux.h"

static const std::string kDevices = R"(<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict><key>DeviceList</key><array>
<dict><key>DeviceID</key><integer>7</integer><key>MessageType</key><string>Attached</string>
<key>Properties</key><dict><key>ConnectionType</key><string>Network</string><key>DeviceID</key><integer>7</integer>
<key>SerialNumber</key><string>aaaa</string></dict></dict>
<dict><key>DeviceID</key><integer>2</integer><key>MessageType</key><string>Attached</string>
<key>Properties</key><dict><key>ConnectionType</key><string>USB</string><key>DeviceID</key><integer>2</integer>
<key>SerialNumber</key><string>bbbb</string></dict></dict>
</array></dict></plist>)";

TEST_CASE("a message carries the 16 byte plist header") {
  auto m = mux_message(9, "<plist/>");
  REQUIRE(m.size() == 24);
  uint32_t h[4];
  std::memcpy(h, m.data(), 16);
  CHECK(h[0] == 24);
  CHECK(h[1] == 1);
  CHECK(h[2] == 8);
  CHECK(h[3] == 9);
  CHECK(std::memcmp(m.data() + 16, "<plist/>", 8) == 0);
}

TEST_CASE("connect asks for the port in network byte order") {
  auto body = mux_connect_body(2, 27183);
  CHECK(body.find("<key>PortNumber</key><integer>12138</integer>") != std::string::npos);
  CHECK(body.find("<key>DeviceID</key><integer>2</integer>") != std::string::npos);
  CHECK(body.find("<string>Connect</string>") != std::string::npos);
}

TEST_CASE("USB and network devices are told apart") {
  auto d = parse_devices(kDevices);
  REQUIRE(d.size() == 2);
  CHECK(d[0].id == 7);
  CHECK_FALSE(d[0].usb);
  CHECK(d[1].id == 2);
  CHECK(d[1].usb);
  CHECK(d[1].udid == "bbbb");
}

TEST_CASE("an empty or truncated device list yields only complete devices") {
  CHECK(parse_devices("<dict><key>DeviceList</key><array/></dict>").empty());
  CHECK(parse_devices("").empty());
  CHECK(parse_devices(kDevices.substr(0, 180)).empty());
  CHECK(parse_devices("<key>DeviceID</key><integer>99999999999999999999</integer>").empty());
}

TEST_CASE("result numbers are read") {
  CHECK(parse_result("<key>Number</key><integer>0</integer>") == 0);
  CHECK(parse_result("<key>Number</key>\n\t<integer>3</integer>") == 3);
  CHECK_FALSE(parse_result("<key>Number</key><integer>").has_value());
  CHECK_FALSE(parse_result("").has_value());
}

TEST_CASE("no service on the port is reported as such") {
  auto r = mux_connect(1, 27183, "");
  CHECK(r.error == MuxError::NoService);
  CHECK_FALSE(r.socket.valid());
}
