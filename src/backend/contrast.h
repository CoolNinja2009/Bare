/* contrast.h: the system's high-contrast mode and colours (contrast_win32.c). */
#pragma once
#include "bare.h"

/* Fills out from the system and returns whether high contrast is on. */
bool bare__contrast_system(BareContrast *out);
