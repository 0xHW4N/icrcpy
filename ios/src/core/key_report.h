#pragma once
// State of a standard USB keyboard: modifier bits, a reserved byte, up to six other keys.
#include <stdbool.h>
#include <stdint.h>

typedef struct { uint8_t bytes[8]; } KeyReport;

// true: the report changed and has to be sent.
bool key_report_set(KeyReport *r, uint32_t usage, bool down);