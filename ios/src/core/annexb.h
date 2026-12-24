#pragma once
#include <stddef.h>
#include <stdint.h>

// VideoToolbox puts a 4-byte length before every unit; the PC expects a start code there.
size_t annexb_size(const uint8_t *avcc, size_t n);  // bytes annexb_write needs, 0 if the input is broken
size_t annexb_write(const uint8_t *avcc, size_t n, uint8_t *out);