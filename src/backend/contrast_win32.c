/* contrast_win32.c: Windows high contrast (SPI_GETHIGHCONTRAST) and the colours of the contrast theme
 * (GetSysColor). No state and no thread: bare_system_contrast calls it on the main thread. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "contrast.h"

static BareColor sys(int index) {
    DWORD c = GetSysColor(index);
    return (BareColor){ GetRValue(c), GetGValue(c), GetBValue(c), 255 };
}

bool bare__contrast_system(BareContrast *out) {
    HIGHCONTRASTW hc = { sizeof hc };
    bool on = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
    if (out) {
        out->on = on;
        out->window = sys(COLOR_WINDOW);
        out->text = sys(COLOR_WINDOWTEXT);
        out->hot = sys(COLOR_HOTLIGHT);
        out->gray = sys(COLOR_GRAYTEXT);
        out->highlight = sys(COLOR_HIGHLIGHT);
        out->highlight_text = sys(COLOR_HIGHLIGHTTEXT);
        out->button = sys(COLOR_BTNFACE);
        out->button_text = sys(COLOR_BTNTEXT);
    }
    return on;
}
