#pragma once
#include <stdbool.h>

// Whether this connection came over the USB cable, not from another program on the iPhone.
bool peer_is_usb(int fd);