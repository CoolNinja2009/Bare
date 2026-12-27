/* In place of Diligent's renderer: bare_rt links without downloading Diligent (CMakeLists.txt, bare_rt_links). It never draws. */
#include "bare/bare_backend.h"

BareRenderer bare__diligent_renderer(void);
BareRenderer bare__diligent_renderer(void) { return (BareRenderer){ 0 }; }
