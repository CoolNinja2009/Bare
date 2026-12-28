"""Bare: native user interfaces.

    import bare
    bare.window(1920, 1080, "My App")
    while bare.frame():
        bare.box(width=300, height=200, radius=16, color=bare.rgb(40, 120, 255))
    bare.quit()
"""
from . import _raw as raw
from ._raw import *                 # noqa: F401,F403   the constants: GROW, CENTER, KEY_A, SHADOW_SOFT, ...
from ._raw import lib               # noqa: F401
from .doc import *                  # noqa: F401,F403
from .elements import *             # noqa: F401,F403
from .media import *                # noqa: F401,F403
from .widgets import *              # noqa: F401,F403
from .app import *               # noqa: F401,F403
