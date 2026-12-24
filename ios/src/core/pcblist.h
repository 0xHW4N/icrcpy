#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Reads the answer of sysctl net.inet.tcp.pcblist_n. True only if the socket that connected from
// peer_port to my_port belongs to the iOS kernel. That is how connections over USB arrive;
// sockets of programs carry their process. Anything missing or unclear counts as "no".
bool pcblist_peer_is_kernel(const uint8_t *list, size_t size, uint16_t peer_port, uint16_t my_port);