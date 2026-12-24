#pragma once
#include <stdbool.h>

#include "iosm_protocol.h"

bool input_init(void);                 // once; false if this iOS lacks something we need
void input_open(void);                 // a PC takes over: plug in the virtual keyboard
void input_send(const IosmControl *);  // touch and key messages, from one thread
void input_close(void);                // unplug it, so that the on-screen keyboard comes back