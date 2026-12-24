#pragma once
#include <stdbool.h>

#include "iosm_protocol.h"

// Result code for the answer. *valid = false: not our program, close without answering.
uint32_t iosm_check_hello(const IosmHello *h, bool video_busy, bool control_busy, bool *valid);