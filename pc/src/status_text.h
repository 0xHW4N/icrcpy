#pragma once
#include "session.h"
#include "strings.h"

// What to tell the user instead of (or on top of) the picture. Empty while streaming.
const wchar_t* status_message(Lang lang, Status s);
