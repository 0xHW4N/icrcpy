#pragma once

// Watches rotation and whether the screen is on, and tells the PC about changes. Main thread.
void display_state_init(void (*screen_turned_on)(void));
void display_state_send(void);  // both values, for a PC that has just connected; any thread