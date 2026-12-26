#pragma once
#include "bare.h"

/* Windows 11: blurs what is behind the window `hwnd` inside these boxes (physical pixels, from the corner of its
 * content), done by the system's compositor. n = 0 shows none, and as the first call tells
 * whether it works. False where it isn't supported. Nothing to clean up: it goes
 * with the window. Main thread only. */
bool bare__window_blur(void *hwnd, const BareBlurBox *boxes, int n);
