#pragma once
#include <stdbool.h>
#include <stddef.h>

// The iPhone's clipboard, text only. Its contents must never be logged.
bool clipboard_set(const char *utf8, size_t size);
void clipboard_watch(void);  // tells the PC what is copied within the next second, or that nothing was
void clipboard_stop(void);   // the PC is gone
