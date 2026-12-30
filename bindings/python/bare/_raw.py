"""bare.h for ctypes: its structs, constants and functions under their C names, constants without BARE_.
written by bindings/generate.py from include/bare.h: don't edit
"""
from ctypes import (CFUNCTYPE, POINTER, Structure, c_bool, c_char, c_char_p, c_double, c_float, c_int, c_size_t,
                    c_ubyte, c_uint, c_uint8, c_uint32, c_uint64, c_void_p)

from . import _lib


class BareColor(Structure):
    pass

class BareVec2(Structure):
    pass

class BareRect(Structure):
    pass

class BareEdges(Structure):
    pass

class BareShadow(Structure):
    pass

class BareLook(Structure):
    pass

class BareGlass(Structure):
    pass

class BareA11y(Structure):
    pass

class BareContrast(Structure):
    pass

class BareFocusRing(Structure):
    pass

class BareAnim(Structure):
    pass

class BareTexture(Structure):
    pass

class BarePictureOptions(Structure):
    pass

class BareCanvas(Structure):
    pass

class BarePixels(Structure):
    pass

class BareShaderCode(Structure):
    pass

class BarePass(Structure):
    pass

class BareDraw(Structure):
    pass

class BareMesh(Structure):
    pass

class BareCompute(Structure):
    pass

class BareDenoiseGuides(Structure):
    pass

class BareDenoiseInput(Structure):
    pass

class BareDenoiser(Structure):
    pass

class BareDenoise(Structure):
    pass

class BareBox(Structure):
    pass

class BareTextStyle(Structure):
    pass

class BareState(Structure):
    pass

class BareInput(Structure):
    pass

class BareDoc(Structure):
    pass

class BareTextPos(Structure):
    pass

class BareDocChange(Structure):
    pass

class BareTextEdit(Structure):
    pass

class BareHighlight(Structure):
    pass

class BareFinder(Structure):
    pass

class BareLineMark(Structure):
    pass

class BareFold(Structure):
    pass

class BareLineNote(Structure):
    pass

class BareEditor(Structure):
    pass

class BareTheme(Structure):
    pass

class BareWindowOptions(Structure):
    pass

class BareBlurBox(Structure):
    pass

class BareMonitor(Structure):
    pass

class BareVideoOptions(Structure):
    pass

class BareVideoInfo(Structure):
    pass


BareReadFn = CFUNCTYPE(None, c_void_p, POINTER(BarePixels))
BareDenoiser_run = CFUNCTYPE(c_uint32, c_void_p, POINTER(c_void_p), POINTER(BareDenoiseInput))
BareDenoiser_free_state = CFUNCTYPE(None, c_void_p, c_void_p)
BareDocWatcher = CFUNCTYPE(None, c_void_p, POINTER(BareDocChange))
BareHighlighter = CFUNCTYPE(c_int, c_void_p, POINTER(c_char), c_int, POINTER(c_int), POINTER(BareHighlight), c_int)
BareIndenter = CFUNCTYPE(c_int, c_void_p, POINTER(c_char), c_int, c_int, POINTER(c_char), c_int)
BareLineHighlighter = CFUNCTYPE(c_int, c_void_p, POINTER(BareDoc), c_int, POINTER(BareHighlight), c_int)
BareFinder_prepare = CFUNCTYPE(c_void_p, c_void_p, c_char_p, c_int)
BareFinder_match = CFUNCTYPE(c_bool, c_void_p, POINTER(c_char), c_int, c_int, POINTER(c_int), POINTER(c_int))
BareFinder_replace = CFUNCTYPE(c_int, c_void_p, POINTER(c_char), c_int, c_int, c_int, c_char_p, POINTER(c_char), c_int)
BareFinder_failed = CFUNCTYPE(c_void_p, c_void_p)
BareEditorKey = CFUNCTYPE(c_bool, c_void_p, c_int, c_int)
BareStickyLines = CFUNCTYPE(c_int, c_void_p, POINTER(BareDoc), c_int, POINTER(c_int), c_int)
BareFrameFn = CFUNCTYPE(None, c_void_p, c_void_p, c_int, c_int, c_int, c_bool)
bare_run_frame = CFUNCTYPE(None, c_void_p)
bare_frame_inside_frame = CFUNCTYPE(None, c_void_p)

BareColor._fields_ = [
    ("r", c_uint8),
    ("g", c_uint8),
    ("b", c_uint8),
    ("a", c_uint8),
]

BareVec2._fields_ = [
    ("x", c_float),
    ("y", c_float),
]

BareRect._fields_ = [
    ("x", c_float),
    ("y", c_float),
    ("w", c_float),
    ("h", c_float),
]

BareEdges._fields_ = [
    ("top", c_float),
    ("right", c_float),
    ("bottom", c_float),
    ("left", c_float),
]

BareShadow._fields_ = [
    ("x", c_float),
    ("y", c_float),
    ("blur", c_float),
    ("spread", c_float),
    ("color", BareColor),
]

BareLook._fields_ = [
    ("color", BareColor),
    ("border_color", BareColor),
    ("text_color", BareColor),
    ("shadow", BareShadow),
    ("opacity", c_float),
    ("scale", c_float),
    ("radius", c_float),
    ("offset", BareVec2),
]

BareGlass._fields_ = [
    ("refraction", c_float),
    ("depth", c_float),
    ("blur", c_float),
    ("dispersion", c_float),
    ("shine", c_float),
    ("merge", c_float),
    ("zoom", c_float),
    ("light", c_float),
    ("fade", c_float),
    ("tint", BareColor),
    ("level", c_float),
    ("slosh", c_float),
    ("ripple", c_float),
    ("liquid", BareColor),
]

BareA11y._fields_ = [
    ("role", c_int),
    ("label", c_char_p),
    ("value", c_char_p),
    ("help", c_char_p),
    ("keys", c_char_p),
    ("status", c_char_p),
    ("selected", c_bool),
    ("checked", c_bool),
    ("mixed", c_bool),
    ("disabled", c_bool),
    ("read_only", c_bool),
    ("multiple", c_bool),
    ("focused", c_bool),
    ("expand", c_int),
    ("index", c_int),
    ("count", c_int),
    ("level", c_int),
    ("now", c_float),
    ("min", c_float),
    ("max", c_float),
]

BareContrast._fields_ = [
    ("on", c_bool),
    ("window", BareColor),
    ("text", BareColor),
    ("hot", BareColor),
    ("gray", BareColor),
    ("highlight", BareColor),
    ("highlight_text", BareColor),
    ("button", BareColor),
    ("button_text", BareColor),
]

BareFocusRing._fields_ = [
    ("color", BareColor),
    ("width", c_float),
    ("offset", c_float),
    ("always", c_bool),
]

BareAnim._fields_ = [
    ("kind", c_int),
    ("duration", c_float),
    ("bezier", c_float * 4),
    ("response", c_float),
    ("damping", c_float),
]

BareTexture._fields_ = [
    ("width", c_int),
    ("height", c_int),
    ("rgba8", c_void_p),
    ("mipmaps", c_bool),
    ("srgb", c_bool),
    ("repeat", c_bool),
    ("nearest", c_bool),
]

BarePictureOptions._fields_ = [
    ("width", c_int),
    ("height", c_int),
    ("still", c_bool),
    ("frames", c_int),
    ("poster", c_bool),
    ("cached_only", c_bool),
]

BareCanvas._fields_ = [
    ("width", c_int),
    ("height", c_int),
    ("format", c_int),
    ("nearest", c_bool),
    ("repeat", c_bool),
    ("bottom_up", c_bool),
    ("mipmaps", c_bool),
    ("storage", c_bool),
]

BarePixels._fields_ = [
    ("pixels", c_void_p),
    ("width", c_int),
    ("height", c_int),
    ("pitch", c_int),
    ("format", c_int),
]

BareShaderCode._fields_ = [
    ("spirv", POINTER(c_ubyte)),
    ("dxil", POINTER(c_ubyte)),
    ("msl", POINTER(c_ubyte)),
    ("spirv_size", c_uint),
    ("dxil_size", c_uint),
    ("msl_size", c_uint),
    ("samplers", c_int),
    ("uniform_buffers", c_int),
    ("no_uv", c_int),
    ("dxbc", POINTER(c_ubyte)),
    ("dxbc_size", c_uint),
    ("vert_spirv", POINTER(c_ubyte) * 2),
    ("vert_dxil", POINTER(c_ubyte) * 2),
    ("vert_msl", POINTER(c_ubyte) * 2),
    ("vert_dxbc", POINTER(c_ubyte) * 2),
    ("vert_spirv_size", c_uint * 2),
    ("vert_dxil_size", c_uint * 2),
    ("vert_msl_size", c_uint * 2),
    ("vert_dxbc_size", c_uint * 2),
    ("vert_inputs", c_int),
    ("vert_uniform_buffers", c_int),
    ("vert_samplers", c_int),
    ("compute", c_int),
    ("threads", c_int * 3),
    ("buffers", c_int),
    ("outputs", c_int),
    ("rw_buffers", c_int),
]

BarePass._fields_ = [
    ("target", c_uint32),
    ("shader", c_uint32),
    ("inputs", c_uint32 * 16),
    ("params", c_void_p),
    ("params_size", c_int),
    ("blend", c_int),
    ("extra_targets", c_uint32 * 7),
    ("scene", c_uint32),
]

BareDraw._fields_ = [
    ("target", c_uint32),
    ("shader", c_uint32),
    ("inputs", c_uint32 * 16),
    ("params", c_void_p),
    ("params_size", c_int),
    ("blend", c_int),
    ("extra_targets", c_uint32 * 7),
    ("vertices", c_void_p),
    ("vertex_size", c_int),
    ("vertex_count", c_int),
    ("instances", c_void_p),
    ("instance_size", c_int),
    ("instance_count", c_int),
    ("strip", c_bool),
    ("clear", c_bool),
    ("clear_color", c_float * 4),
    ("depth", c_uint32),
    ("depth_test", c_int),
    ("depth_read_only", c_bool),
    ("clear_depth", c_bool),
    ("depth_clear", c_float),
    ("scene", c_uint32),
]

BareMesh._fields_ = [
    ("positions", POINTER(c_float)),
    ("vertex_count", c_int),
    ("indices", POINTER(c_uint32)),
    ("index_count", c_int),
    ("normals", POINTER(c_float)),
    ("transform", c_float * 12),
]

BareCompute._fields_ = [
    ("shader", c_uint32),
    ("inputs", c_uint32 * 16),
    ("buffers", c_uint32 * 8),
    ("outputs", c_uint32 * 8),
    ("rw_buffers", c_uint32 * 8),
    ("params", c_void_p),
    ("params_size", c_int),
    ("groups", c_int * 3),
]

BareDenoiseGuides._fields_ = [
    ("diffuse", c_uint32),
    ("specular", c_uint32),
    ("surface", c_uint32),
    ("depth_motion", c_uint32),
    ("albedo", c_uint32),
    ("emission", c_uint32),
    ("reflection_motion", c_uint32),
]

BareDenoiseInput._fields_ = [
    ("guides", BareDenoiseGuides),
    ("width", c_int),
    ("height", c_int),
    ("reset", c_bool),
    ("strength", c_float),
    ("view", c_int),
    ("frame", c_uint32),
    ("out_width", c_int),
    ("out_height", c_int),
    ("jitter", c_float * 2),
]

BareDenoiser._fields_ = [
    ("name", c_char_p),
    ("user", c_void_p),
    ("run", BareDenoiser_run),
    ("free_state", BareDenoiser_free_state),
]

BareDenoise._fields_ = [
    ("id", c_uint64),
    ("guides", BareDenoiseGuides),
    ("reset", c_bool),
    ("strength", c_float),
    ("view", c_int),
    ("denoiser", POINTER(BareDenoiser)),
    ("width", c_int),
    ("height", c_int),
    ("jitter", c_float * 2),
]

BareBox._fields_ = [
    ("id", c_uint64),
    ("style", POINTER(BareBox)),
    ("width", c_float),
    ("height", c_float),
    ("min_width", c_float),
    ("max_width", c_float),
    ("min_height", c_float),
    ("max_height", c_float),
    ("grow", c_float),
    ("shrink", c_float),
    ("position", c_int),
    ("anchor", c_int),
    ("x", c_float),
    ("y", c_float),
    ("dir", c_int),
    ("align", c_int),
    ("justify", c_int),
    ("gap", c_float),
    ("padding", c_float),
    ("pad", BareEdges),
    ("color", BareColor),
    ("border_color", BareColor),
    ("border", c_float),
    ("radius", c_float),
    ("shadow", BareShadow),
    ("opacity", c_float),
    ("scale", c_float),
    ("offset", BareVec2),
    ("pivot", BareVec2),
    ("glass", BareGlass),
    ("text_color", BareColor),
    ("image", c_uint32),
    ("image_fit", c_int),
    ("hover", BareLook),
    ("press", BareLook),
    ("focus", BareLook),
    ("cursor", c_int),
    ("focusable", c_bool),
    ("passthrough", c_bool),
    ("disabled", c_bool),
    ("window_drag", c_bool),
    ("clip", c_bool),
    ("scroll", c_int),
    ("animate", BareAnim),
    ("animate_layout", BareAnim),
    ("a11y", BareA11y),
    ("label", c_char_p),
]

BareTextStyle._fields_ = [
    ("id", c_uint64),
    ("style", POINTER(BareTextStyle)),
    ("font", c_uint32),
    ("size", c_float),
    ("weight", c_int),
    ("italic", c_bool),
    ("color", BareColor),
    ("background", BareColor),
    ("line_height", c_float),
    ("align", c_int),
    ("nowrap", c_bool),
    ("max_lines", c_int),
    ("ellipsis", c_bool),
    ("word_ellipsis", c_bool),
    ("underline", c_bool),
    ("strike", c_bool),
    ("letter_spacing", c_float),
    ("transform", c_int),
    ("shadow", BareShadow),
    ("tab_size", c_int),
    ("opacity", c_float),
    ("position", c_int),
    ("anchor", c_int),
    ("x", c_float),
    ("y", c_float),
    ("animate", BareAnim),
]

BareState._fields_ = [
    ("hovered", c_bool),
    ("pressed", c_bool),
    ("clicked", c_bool),
    ("double_clicked", c_bool),
    ("right_clicked", c_bool),
    ("right_pressed", c_bool),
    ("middle_clicked", c_bool),
    ("focused", c_bool),
    ("changed", c_bool),
    ("submitted", c_bool),
    ("rect", BareRect),
    ("scroll", BareVec2),
    ("id", c_uint64),
]

BareInput._fields_ = [
    ("id", c_uint64),
    ("style", POINTER(BareBox)),
    ("text_style", POINTER(BareTextStyle)),
    ("width", c_float),
    ("height", c_float),
    ("lines", c_int),
    ("placeholder", c_char_p),
    ("label", c_char_p),
    ("help", c_char_p),
    ("multiline", c_bool),
    ("password", c_bool),
    ("tabs", c_bool),
    ("keep_tab", c_bool),
    ("read_only", c_bool),
    ("disabled", c_bool),
    ("size", c_float),
    ("font", c_uint32),
    ("color", BareColor),
    ("caret", BareColor),
    ("selection", BareColor),
]

BareTextPos._fields_ = [
    ("line", c_int),
    ("col", c_int),
]

BareDocChange._fields_ = [
    ("start", BareTextPos),
    ("old_end", BareTextPos),
    ("new_end", BareTextPos),
    ("old_bytes", c_size_t),
    ("new_bytes", c_size_t),
    ("reset", c_bool),
]

BareTextEdit._fields_ = [
    ("start", BareTextPos),
    ("end", BareTextPos),
    ("text", c_char_p),
    ("len", c_int),
]

BareHighlight._fields_ = [
    ("start", c_int),
    ("end", c_int),
    ("color", BareColor),
    ("background", BareColor),
    ("weight", c_int),
    ("italic", c_bool),
    ("underline", c_bool),
    ("strike", c_bool),
]

BareFinder._fields_ = [
    ("user", c_void_p),
    ("prepare", BareFinder_prepare),
    ("match", BareFinder_match),
    ("replace", BareFinder_replace),
    ("failed", BareFinder_failed),
]

BareLineMark._fields_ = [
    ("line", c_int),
    ("count", c_int),
    ("color", BareColor),
]

BareFold._fields_ = [
    ("line", c_int),
    ("count", c_int),
]

BareLineNote._fields_ = [
    ("line", c_int),
    ("start", c_int),
    ("end", c_int),
    ("color", BareColor),
    ("text", c_char_p),
]

BareEditor._fields_ = [
    ("id", c_uint64),
    ("style", POINTER(BareBox)),
    ("width", c_float),
    ("height", c_float),
    ("font", c_uint32),
    ("size", c_float),
    ("line_height", c_float),
    ("tab_size", c_int),
    ("spaces", c_bool),
    ("line_numbers", c_bool),
    ("wrap", c_bool),
    ("highlight_line", c_bool),
    ("whitespace", c_bool),
    ("read_only", c_bool),
    ("ruler", c_float),
    ("comment", c_char_p),
    ("auto_close", c_char_p),
    ("highlight", BareHighlighter),
    ("highlight_user", c_void_p),
    ("spans", BareLineHighlighter),
    ("spans_user", c_void_p),
    ("spans_version", c_uint64),
    ("finder", POINTER(BareFinder)),
    ("indent", BareIndenter),
    ("indent_user", c_void_p),
    ("minimap", c_bool),
    ("minimap_width", c_float),
    ("marks", POINTER(BareLineMark)),
    ("mark_count", c_int),
    ("mark_lane", c_bool),
    ("overview", c_bool),
    ("folding", c_bool),
    ("folds", POINTER(BareFold)),
    ("fold_count", c_int),
    ("notes", POINTER(BareLineNote)),
    ("note_count", c_int),
    ("pins", POINTER(c_int)),
    ("pin_count", c_int),
    ("pin_color", BareColor),
    ("key", BareEditorKey),
    ("key_user", c_void_p),
    ("sticky", BareStickyLines),
    ("sticky_user", c_void_p),
    ("sticky_color", BareColor),
    ("label", c_char_p),
    ("color", BareColor),
    ("caret", BareColor),
    ("selection", BareColor),
    ("id_", c_int),
]

BareTheme._fields_ = [
    ("background", BareColor),
    ("surface", BareColor),
    ("text", BareColor),
    ("muted", BareColor),
    ("accent", BareColor),
    ("border", BareColor),
    ("selection", BareColor),
    ("panel", BareBox),
    ("card", BareBox),
    ("button", BareBox),
    ("primary", BareBox),
    ("row", BareBox),
    ("input", BareBox),
    ("title", BareTextStyle),
    ("heading", BareTextStyle),
    ("body", BareTextStyle),
    ("caption", BareTextStyle),
]

BareWindowOptions._fields_ = [
    ("width", c_int),
    ("height", c_int),
    ("title", c_char_p),
    ("transparent", c_bool),
    ("frameless", c_bool),
    ("min_width", c_int),
    ("min_height", c_int),
    ("maximized", c_bool),
    ("zoom", c_float),
    ("parent", c_size_t),
    ("no_snapshot", c_bool),
    ("topmost", c_bool),
    ("no_focus", c_bool),
    ("no_taskbar", c_bool),
    ("click_through", c_bool),
    ("hidden", c_bool),
    ("square", c_bool),
    ("fixed", c_bool),
    ("monitor", c_uint32),
    ("anchor", c_int),
    ("x", c_float),
    ("y", c_float),
    ("over_taskbar", c_bool),
    ("desktop_glass", c_bool),
    ("prepared", c_bool),
]

BareBlurBox._fields_ = [
    ("rect", BareRect),
    ("radius", c_float),
    ("opacity", c_float),
    ("id", c_uint64),
]

BareMonitor._fields_ = [
    ("id", c_uint32),
    ("area", BareRect),
    ("work", BareRect),
    ("scale", c_float),
    ("refresh", c_float),
    ("primary", c_bool),
]

BareVideoOptions._fields_ = [
    ("width", c_int),
    ("height", c_int),
]

BareVideoInfo._fields_ = [
    ("ready", c_bool),
    ("failed", c_bool),
    ("duration", c_double),
    ("width", c_int),
    ("height", c_int),
    ("fps", c_float),
]

COLUMN = 0
ROW = 1
STACK = 2
ALIGN_DEFAULT = 0
START = 1
CENTER = 2
END = 3
STRETCH = 4
SPACE_BETWEEN = 5
SPACE_AROUND = 6
SPACE_EVENLY = 7
POSITION_FLOW = 0
ABSOLUTE = 1
TOP_LEFT = 0
TOP = 1
TOP_RIGHT = 2
LEFT = 3
MIDDLE = 4
RIGHT = 5
BOTTOM_LEFT = 6
BOTTOM = 7
BOTTOM_RIGHT = 8
SCROLL_NONE = 0
SCROLL_X = 1
SCROLL_Y = 2
SCROLL_BOTH = 3
FIT_STRETCH = 0
FIT_COVER = 1
CURSOR_DEFAULT = 0
CURSOR_HAND = 1
CURSOR_TEXT = 2
CURSOR_MOVE = 3
CURSOR_RESIZE_EW = 4
CURSOR_RESIZE_NS = 5
CURSOR_NOT_ALLOWED = 6
CURSOR_ARROW = 7
CURSOR_CROSSHAIR = 8
CURSOR_RESIZE_NWSE = 9
CURSOR_RESIZE_NESW = 10
ROLE_NONE = 0
ROLE_BUTTON = 1
ROLE_SPLIT_BUTTON = 2
ROLE_LINK = 3
ROLE_CHECKBOX = 4
ROLE_RADIO = 5
ROLE_EDIT = 6
ROLE_COMBO_BOX = 7
ROLE_SLIDER = 8
ROLE_PROGRESS = 9
ROLE_TEXT = 10
ROLE_IMAGE = 11
ROLE_LIST = 12
ROLE_LIST_ITEM = 13
ROLE_TABLE = 14
ROLE_ROW = 15
ROLE_HEADER = 16
ROLE_HEADER_ITEM = 17
ROLE_TREE = 18
ROLE_TREE_ITEM = 19
ROLE_TAB_LIST = 20
ROLE_TAB = 21
ROLE_MENU_BAR = 22
ROLE_MENU = 23
ROLE_MENU_ITEM = 24
ROLE_TOOLBAR = 25
ROLE_STATUS_BAR = 26
ROLE_TOOLTIP = 27
ROLE_GROUP = 28
ROLE_PANE = 29
ROLE_DIALOG = 30
ROLE_SEPARATOR = 31
ROLE_CELL = 32
ROLE_COUNT = 33
EXPAND_NONE = 0
COLLAPSED = 1
EXPANDED = 2
ANIM_NONE = 0
ANIM_EASE = 1
ANIM_SPRING = 2
REGULAR = 400
MEDIUM = 500
SEMIBOLD = 600
BOLD = 700
RGBA8 = 0
RGBA16F = 1
RG16F = 2
R16F = 3
RGBA32F = 4
DEPTH = 5
BLEND_NONE = 0
BLEND_ADD = 1
BLEND_OVER = 2
BLEND_ALPHA = 3
DEPTH_LESS = 0
DEPTH_LESS_EQUAL = 1
DEPTH_GREATER = 2
DEPTH_GREATER_EQUAL = 3
DEPTH_EQUAL = 4
DEPTH_ALWAYS = 5
DENOISE_RESULT = 0
DENOISE_NOISY = 1
DENOISE_HISTORY = 2
DENOISE_VARIANCE = 3
DENOISE_HIT_DISTANCE = 4
DENOISE_MOTION = 5
DENOISE_SPECULAR = 6
TRANSFORM_NONE = 0
UPPERCASE = 1
LOWERCASE = 2
GLASS_CLEAR = 0
GLASS_FROST = 1
GLASS_LENS = 2
GLASS_DOCK = 3
GLASS_DROP = 4
EDIT_NONE = 0
EDIT_LEFT = 1
EDIT_RIGHT = 2
EDIT_WORD_LEFT = 3
EDIT_WORD_RIGHT = 4
EDIT_LINE_START = 5
EDIT_LINE_END = 6
EDIT_UP = 7
EDIT_DOWN = 8
EDIT_PAGE_UP = 9
EDIT_PAGE_DOWN = 10
EDIT_TEXT_START = 11
EDIT_TEXT_END = 12
EDIT_SELECT_ALL = 13
EDIT_BACKSPACE = 14
EDIT_DELETE = 15
EDIT_DELETE_WORD_LEFT = 16
EDIT_DELETE_WORD_RIGHT = 17
EDIT_DELETE_LINE_LEFT = 18
EDIT_CUT = 19
EDIT_COPY = 20
EDIT_PASTE = 21
EDIT_UNDO = 22
EDIT_REDO = 23
EDIT_ENTER = 24
EDIT_NEWLINE = 25
EDIT_TAB = 26
EDIT_BLUR = 27
EDIT_OVERWRITE = 28
EDIT_FIND = 29
EDIT_REPLACE = 30
EDIT_FIND_NEXT = 31
EDIT_FIND_PREV = 32
EDIT_GOTO_LINE = 33
EDIT_SELECT_NEXT_MATCH = 34
EDIT_SELECT_ALL_MATCHES = 35
EDIT_ADD_CARET_UP = 36
EDIT_ADD_CARET_DOWN = 37
EDIT_MOVE_LINE_UP = 38
EDIT_MOVE_LINE_DOWN = 39
EDIT_COPY_LINE_UP = 40
EDIT_COPY_LINE_DOWN = 41
EDIT_DELETE_LINE = 42
EDIT_LINE_BELOW = 43
EDIT_LINE_ABOVE = 44
EDIT_SELECT_LINE = 45
EDIT_INDENT = 46
EDIT_OUTDENT = 47
EDIT_COMMENT = 48
EDIT_ACTION_COUNT_ = 49
MOD_SHIFT = 1
MOD_CTRL = 2
MOD_ALT = 4
MOD_SUPER = 8
MOD_SHORTCUT = 16
FIND_CASE = 1
FIND_WORD = 2
FIND_REGEX = 4
FIND_REPLACING = 8
EDITOR_BAR_NONE = 0
EDITOR_BAR_FIND = 1
EDITOR_BAR_REPLACE = 2
EDITOR_BAR_GOTO = 3
BACKDROP_RESTING = 0
BACKDROP_LIVE = 1
BACKDROP_OFF = 2
FILE_OPEN = 0
FILE_SAVE = 1
FILE_FOLDER = 2
KEY_NONE = 0
KEY_ESCAPE = 1
KEY_ENTER = 2
KEY_SPACE = 3
KEY_TAB = 4
KEY_BACKSPACE = 5
KEY_DELETE = 6
KEY_INSERT = 7
KEY_HOME = 8
KEY_END = 9
KEY_PAGE_UP = 10
KEY_PAGE_DOWN = 11
KEY_LEFT = 12
KEY_RIGHT = 13
KEY_UP = 14
KEY_DOWN = 15
KEY_SHIFT = 16
KEY_CTRL = 17
KEY_ALT = 18
KEY_SUPER = 19
KEY_A = 20
KEY_B = 21
KEY_C = 22
KEY_D = 23
KEY_E = 24
KEY_F = 25
KEY_G = 26
KEY_H = 27
KEY_I = 28
KEY_J = 29
KEY_K = 30
KEY_L = 31
KEY_M = 32
KEY_N = 33
KEY_O = 34
KEY_P = 35
KEY_Q = 36
KEY_R = 37
KEY_S = 38
KEY_T = 39
KEY_U = 40
KEY_V = 41
KEY_W = 42
KEY_X = 43
KEY_Y = 44
KEY_Z = 45
KEY_0 = 46
KEY_1 = 47
KEY_2 = 48
KEY_3 = 49
KEY_4 = 50
KEY_5 = 51
KEY_6 = 52
KEY_7 = 53
KEY_8 = 54
KEY_9 = 55
KEY_F1 = 56
KEY_F2 = 57
KEY_F3 = 58
KEY_F4 = 59
KEY_F5 = 60
KEY_F6 = 61
KEY_F7 = 62
KEY_F8 = 63
KEY_F9 = 64
KEY_F10 = 65
KEY_F11 = 66
KEY_F12 = 67
KEY_MINUS = 68
KEY_EQUALS = 69
KEY_COMMA = 70
KEY_PERIOD = 71
KEY_SLASH = 72
KEY_SEMICOLON = 73
KEY_APOSTROPHE = 74
KEY_BACKSLASH = 75
KEY_LEFT_BRACKET = 76
KEY_RIGHT_BRACKET = 77
KEY_GRAVE = 78
KEY_COUNT_ = 79
KEY_SHORTCUT = 1000
WHITE = BareColor(r=255, g=255, b=255, a=255)
BLACK = BareColor(r=0, g=0, b=0, a=255)
CLEAR = BareColor(r=255, g=255, b=255, a=0)
ZERO = -0.0
FIT = 0.0
GROW = -1.0
SHADOW_SOFT = BareShadow(y=8, blur=24, color=BareColor(r=0, g=0, b=0, a=70))
SHADOW_SMALL = BareShadow(y=2, blur=6, color=BareColor(r=0, g=0, b=0, a=60))
SHADOW_LARGE = BareShadow(y=20, blur=48, spread=-4, color=BareColor(r=0, g=0, b=0, a=90))
GLASS = BareGlass(refraction=1.0)
GLASS_FROSTED = BareGlass(refraction=0.6, blur=18.0, tint=BareColor(r=255, g=255, b=255, a=30))
LINEAR = (0.0, 0.0, 1.0, 1.0)
EASE_IN = (0.42, 0.0, 1.0, 1.0)
EASE_OUT = (0.0, 0.0, 0.58, 1.0)
EASE_IN_OUT = (0.42, 0.0, 0.58, 1.0)
INSTANT = BareAnim(kind=1, duration=-0.0)
SPRING_SMOOTH = BareAnim(kind=2, response=0.35, damping=1.0)
SPRING_SNAPPY = BareAnim(kind=2, response=0.2, damping=0.85)
SPRING_BOUNCY = BareAnim(kind=2, response=0.45, damping=0.55)
MONO = 1
SANS = 4294967295
MAX_INPUTS = 16
MAX_TARGETS = 8
MAX_STORAGE = 8

# what `import *` takes: the constants
__all__ = [
    "COLUMN",
    "ROW",
    "STACK",
    "ALIGN_DEFAULT",
    "START",
    "CENTER",
    "END",
    "STRETCH",
    "SPACE_BETWEEN",
    "SPACE_AROUND",
    "SPACE_EVENLY",
    "POSITION_FLOW",
    "ABSOLUTE",
    "TOP_LEFT",
    "TOP",
    "TOP_RIGHT",
    "LEFT",
    "MIDDLE",
    "RIGHT",
    "BOTTOM_LEFT",
    "BOTTOM",
    "BOTTOM_RIGHT",
    "SCROLL_NONE",
    "SCROLL_X",
    "SCROLL_Y",
    "SCROLL_BOTH",
    "FIT_STRETCH",
    "FIT_COVER",
    "CURSOR_DEFAULT",
    "CURSOR_HAND",
    "CURSOR_TEXT",
    "CURSOR_MOVE",
    "CURSOR_RESIZE_EW",
    "CURSOR_RESIZE_NS",
    "CURSOR_NOT_ALLOWED",
    "CURSOR_ARROW",
    "CURSOR_CROSSHAIR",
    "CURSOR_RESIZE_NWSE",
    "CURSOR_RESIZE_NESW",
    "ROLE_NONE",
    "ROLE_BUTTON",
    "ROLE_SPLIT_BUTTON",
    "ROLE_LINK",
    "ROLE_CHECKBOX",
    "ROLE_RADIO",
    "ROLE_EDIT",
    "ROLE_COMBO_BOX",
    "ROLE_SLIDER",
    "ROLE_PROGRESS",
    "ROLE_TEXT",
    "ROLE_IMAGE",
    "ROLE_LIST",
    "ROLE_LIST_ITEM",
    "ROLE_TABLE",
    "ROLE_ROW",
    "ROLE_HEADER",
    "ROLE_HEADER_ITEM",
    "ROLE_TREE",
    "ROLE_TREE_ITEM",
    "ROLE_TAB_LIST",
    "ROLE_TAB",
    "ROLE_MENU_BAR",
    "ROLE_MENU",
    "ROLE_MENU_ITEM",
    "ROLE_TOOLBAR",
    "ROLE_STATUS_BAR",
    "ROLE_TOOLTIP",
    "ROLE_GROUP",
    "ROLE_PANE",
    "ROLE_DIALOG",
    "ROLE_SEPARATOR",
    "ROLE_CELL",
    "ROLE_COUNT",
    "EXPAND_NONE",
    "COLLAPSED",
    "EXPANDED",
    "ANIM_NONE",
    "ANIM_EASE",
    "ANIM_SPRING",
    "REGULAR",
    "MEDIUM",
    "SEMIBOLD",
    "BOLD",
    "RGBA8",
    "RGBA16F",
    "RG16F",
    "R16F",
    "RGBA32F",
    "DEPTH",
    "BLEND_NONE",
    "BLEND_ADD",
    "BLEND_OVER",
    "BLEND_ALPHA",
    "DEPTH_LESS",
    "DEPTH_LESS_EQUAL",
    "DEPTH_GREATER",
    "DEPTH_GREATER_EQUAL",
    "DEPTH_EQUAL",
    "DEPTH_ALWAYS",
    "DENOISE_RESULT",
    "DENOISE_NOISY",
    "DENOISE_HISTORY",
    "DENOISE_VARIANCE",
    "DENOISE_HIT_DISTANCE",
    "DENOISE_MOTION",
    "DENOISE_SPECULAR",
    "TRANSFORM_NONE",
    "UPPERCASE",
    "LOWERCASE",
    "GLASS_CLEAR",
    "GLASS_FROST",
    "GLASS_LENS",
    "GLASS_DOCK",
    "GLASS_DROP",
    "EDIT_NONE",
    "EDIT_LEFT",
    "EDIT_RIGHT",
    "EDIT_WORD_LEFT",
    "EDIT_WORD_RIGHT",
    "EDIT_LINE_START",
    "EDIT_LINE_END",
    "EDIT_UP",
    "EDIT_DOWN",
    "EDIT_PAGE_UP",
    "EDIT_PAGE_DOWN",
    "EDIT_TEXT_START",
    "EDIT_TEXT_END",
    "EDIT_SELECT_ALL",
    "EDIT_BACKSPACE",
    "EDIT_DELETE",
    "EDIT_DELETE_WORD_LEFT",
    "EDIT_DELETE_WORD_RIGHT",
    "EDIT_DELETE_LINE_LEFT",
    "EDIT_CUT",
    "EDIT_COPY",
    "EDIT_PASTE",
    "EDIT_UNDO",
    "EDIT_REDO",
    "EDIT_ENTER",
    "EDIT_NEWLINE",
    "EDIT_TAB",
    "EDIT_BLUR",
    "EDIT_OVERWRITE",
    "EDIT_FIND",
    "EDIT_REPLACE",
    "EDIT_FIND_NEXT",
    "EDIT_FIND_PREV",
    "EDIT_GOTO_LINE",
    "EDIT_SELECT_NEXT_MATCH",
    "EDIT_SELECT_ALL_MATCHES",
    "EDIT_ADD_CARET_UP",
    "EDIT_ADD_CARET_DOWN",
    "EDIT_MOVE_LINE_UP",
    "EDIT_MOVE_LINE_DOWN",
    "EDIT_COPY_LINE_UP",
    "EDIT_COPY_LINE_DOWN",
    "EDIT_DELETE_LINE",
    "EDIT_LINE_BELOW",
    "EDIT_LINE_ABOVE",
    "EDIT_SELECT_LINE",
    "EDIT_INDENT",
    "EDIT_OUTDENT",
    "EDIT_COMMENT",
    "MOD_SHIFT",
    "MOD_CTRL",
    "MOD_ALT",
    "MOD_SUPER",
    "MOD_SHORTCUT",
    "FIND_CASE",
    "FIND_WORD",
    "FIND_REGEX",
    "FIND_REPLACING",
    "EDITOR_BAR_NONE",
    "EDITOR_BAR_FIND",
    "EDITOR_BAR_REPLACE",
    "EDITOR_BAR_GOTO",
    "BACKDROP_RESTING",
    "BACKDROP_LIVE",
    "BACKDROP_OFF",
    "FILE_OPEN",
    "FILE_SAVE",
    "FILE_FOLDER",
    "KEY_NONE",
    "KEY_ESCAPE",
    "KEY_ENTER",
    "KEY_SPACE",
    "KEY_TAB",
    "KEY_BACKSPACE",
    "KEY_DELETE",
    "KEY_INSERT",
    "KEY_HOME",
    "KEY_END",
    "KEY_PAGE_UP",
    "KEY_PAGE_DOWN",
    "KEY_LEFT",
    "KEY_RIGHT",
    "KEY_UP",
    "KEY_DOWN",
    "KEY_SHIFT",
    "KEY_CTRL",
    "KEY_ALT",
    "KEY_SUPER",
    "KEY_A",
    "KEY_B",
    "KEY_C",
    "KEY_D",
    "KEY_E",
    "KEY_F",
    "KEY_G",
    "KEY_H",
    "KEY_I",
    "KEY_J",
    "KEY_K",
    "KEY_L",
    "KEY_M",
    "KEY_N",
    "KEY_O",
    "KEY_P",
    "KEY_Q",
    "KEY_R",
    "KEY_S",
    "KEY_T",
    "KEY_U",
    "KEY_V",
    "KEY_W",
    "KEY_X",
    "KEY_Y",
    "KEY_Z",
    "KEY_0",
    "KEY_1",
    "KEY_2",
    "KEY_3",
    "KEY_4",
    "KEY_5",
    "KEY_6",
    "KEY_7",
    "KEY_8",
    "KEY_9",
    "KEY_F1",
    "KEY_F2",
    "KEY_F3",
    "KEY_F4",
    "KEY_F5",
    "KEY_F6",
    "KEY_F7",
    "KEY_F8",
    "KEY_F9",
    "KEY_F10",
    "KEY_F11",
    "KEY_F12",
    "KEY_MINUS",
    "KEY_EQUALS",
    "KEY_COMMA",
    "KEY_PERIOD",
    "KEY_SLASH",
    "KEY_SEMICOLON",
    "KEY_APOSTROPHE",
    "KEY_BACKSLASH",
    "KEY_LEFT_BRACKET",
    "KEY_RIGHT_BRACKET",
    "KEY_GRAVE",
    "KEY_SHORTCUT",
    "WHITE",
    "BLACK",
    "CLEAR",
    "ZERO",
    "FIT",
    "GROW",
    "SHADOW_SOFT",
    "SHADOW_SMALL",
    "SHADOW_LARGE",
    "GLASS",
    "GLASS_FROSTED",
    "LINEAR",
    "EASE_IN",
    "EASE_OUT",
    "EASE_IN_OUT",
    "INSTANT",
    "SPRING_SMOOTH",
    "SPRING_SNAPPY",
    "SPRING_BOUNCY",
    "MONO",
    "SANS",
    "MAX_INPUTS",
    "MAX_TARGETS",
    "MAX_STORAGE",
]

FUNCTIONS = {
    "bare_id": (c_uint64, (c_char_p,)),
    "bare_id_index": (c_uint64, (c_char_p, c_uint32,)),
    "bare_announce": (None, (c_char_p, c_bool,)),
    "bare_a11y_value": (c_bool, (c_uint64, POINTER(c_float),)),
    "bare_system_contrast": (c_bool, (POINTER(BareContrast),)),
    "bare_set_focus_ring": (None, (BareFocusRing,)),
    "bare_set_corner_limit": (None, (c_float,)),
    "bare_font_load": (c_uint32, (c_char_p,)),
    "bare_font_from_memory": (c_uint32, (c_void_p, c_int,)),
    "bare_font_add_face": (None, (c_uint32, c_uint32, c_int, c_bool,)),
    "bare_font_set_default": (None, (c_uint32,)),
    "bare_font_later": (c_uint32, (c_char_p,)),
    "bare_font_add_fallback": (None, (c_uint32,)),
    "bare_image_load": (c_uint32, (c_char_p,)),
    "bare_image_from_pixels": (c_uint32, (c_int, c_int, c_void_p,)),
    "bare_image_from_memory": (c_uint32, (c_void_p, c_int,)),
    "bare_image_decode": (POINTER(c_ubyte), (c_void_p, c_int, POINTER(c_int), POINTER(c_int),)),
    "bare_text_pixels": (POINTER(c_ubyte), (c_char_p, c_uint32, c_float, POINTER(c_int), POINTER(c_int), POINTER(c_int), POINTER(c_int), POINTER(c_float),)),
    "bare_free": (None, (c_void_p,)),
    "bare_image_free": (None, (c_uint32,)),
    "bare_image_size": (BareVec2, (c_uint32,)),
    "bare_image_update": (c_bool, (c_uint32, c_void_p,)),
    "bare_image_frames": (c_uint32, (c_int, c_int, c_int, c_void_p,)),
    "bare_texture_": (c_uint32, (POINTER(BareTexture),)),
    "bare_image_frame": (None, (c_uint32, c_int,)),
    "bare_picture_": (c_uint32, (c_char_p, BarePictureOptions,)),
    "bare_picture_failed": (c_bool, (c_char_p, BarePictureOptions,)),
    "bare_canvas_read": (None, (c_uint32, BareReadFn, c_void_p,)),
    "bare_shader": (c_uint32, (POINTER(BareShaderCode),)),
    "bare_shader_free": (None, (c_uint32,)),
    "bare_ray_tracing": (c_bool, ()),
    "bare_scene": (c_uint32, (POINTER(BareMesh), c_int,)),
    "bare_scene_move": (None, (c_uint32, c_int, POINTER(c_float),)),
    "bare_scene_free": (None, (c_uint32,)),
    "bare_blue_noise": (c_uint32, ()),
    "bare_buffer": (c_uint32, (c_int, c_void_p,)),
    "bare_buffer_update": (None, (c_uint32, c_int, c_void_p, c_int,)),
    "bare_buffer_free": (None, (c_uint32,)),
    "bare_denoise_guides": (None, (POINTER(BareDenoiseGuides), c_int, c_int,)),
    "bare_denoise_jitter": (BareVec2, (c_uint32,)),
    "bare_glass_surface_": (BareState, (c_int, POINTER(BareBox), c_char_p, c_int,)),
    "bare_glass_layer_": (c_int, (c_int, POINTER(BareBox), c_char_p, c_int,)),
    "bare_this": (BareState, ()),
    "bare_scroll_to": (None, (c_uint64, c_float, c_float, c_bool,)),
    "bare_set_middle_scroll": (None, (c_bool,)),
    "bare_edit": (None, (c_uint64, c_int,)),
    "bare_edit_select": (None, (c_uint64, c_int, c_int,)),
    "bare_edit_bind": (None, (c_int, c_int, c_int,)),
    "bare_focus": (None, (c_uint64,)),
    "bare_focused": (c_uint64, ()),
    "bare_doc_create": (POINTER(BareDoc), ()),
    "bare_doc_load": (POINTER(BareDoc), (c_char_p,)),
    "bare_doc_save": (c_bool, (POINTER(BareDoc), c_char_p,)),
    "bare_doc_free": (None, (POINTER(BareDoc),)),
    "bare_doc_set_text": (None, (POINTER(BareDoc), POINTER(c_char), c_int,)),
    "bare_doc_text": (POINTER(c_char), (POINTER(BareDoc), POINTER(c_int),)),
    "bare_doc_lines": (c_int, (POINTER(BareDoc),)),
    "bare_doc_line": (POINTER(c_char), (POINTER(BareDoc), c_int, POINTER(c_int),)),
    "bare_doc_modified": (c_bool, (POINTER(BareDoc),)),
    "bare_doc_version": (c_uint64, (POINTER(BareDoc),)),
    "bare_doc_crlf": (c_bool, (POINTER(BareDoc),)),
    "bare_doc_set_crlf": (None, (POINTER(BareDoc), c_bool,)),
    "bare_doc_bom": (c_bool, (POINTER(BareDoc),)),
    "bare_doc_set_bom": (None, (POINTER(BareDoc), c_bool,)),
    "bare_doc_mark_saved": (None, (POINTER(BareDoc),)),
    "bare_doc_watch": (None, (POINTER(BareDoc), BareDocWatcher, c_void_p,)),
    "bare_doc_insert": (None, (POINTER(BareDoc), c_char_p,)),
    "bare_doc_wrap": (None, (POINTER(BareDoc), c_char_p, c_char_p,)),
    "bare_doc_toggle_prefix": (None, (POINTER(BareDoc), c_char_p,)),
    "bare_doc_select": (None, (POINTER(BareDoc), BareTextPos, BareTextPos,)),
    "bare_doc_caret": (BareTextPos, (POINTER(BareDoc),)),
    "bare_doc_selections": (c_int, (POINTER(BareDoc),)),
    "bare_doc_selected": (POINTER(c_char), (POINTER(BareDoc), POINTER(c_int),)),
    "bare_doc_apply": (c_bool, (POINTER(BareDoc), POINTER(BareTextEdit), c_int,)),
    "bare_doc_fold": (None, (POINTER(BareDoc), c_int, c_int,)),
    "bare_doc_folded": (c_int, (POINTER(BareDoc), c_int,)),
    "bare_doc_unfold_all": (None, (POINTER(BareDoc),)),
    "bare_doc_line_hidden": (c_bool, (POINTER(BareDoc), c_int,)),
    "bare_doc_undo": (c_bool, (POINTER(BareDoc),)),
    "bare_doc_redo": (c_bool, (POINTER(BareDoc),)),
    "bare_doc_find": (c_bool, (POINTER(BareDoc), c_char_p, c_int, BareTextPos, POINTER(BareTextPos), POINTER(BareTextPos),)),
    "bare_doc_fold_many": (None, (POINTER(BareDoc), POINTER(BareFold), c_int,)),
    "bare_editor_open": (None, (POINTER(BareDoc), c_int,)),
    "bare_editor_caret": (c_bool, (POINTER(BareDoc), POINTER(BareRect),)),
    "bare_editor_hover": (c_bool, (POINTER(BareDoc), POINTER(BareTextPos), POINTER(BareRect),)),
    "bare_editor_center": (None, (POINTER(BareDoc),)),
    "bare_editor_focused": (c_bool, (POINTER(BareDoc),)),
    "bare_theme": (POINTER(BareTheme), ()),
    "bare_set_theme": (None, (POINTER(BareTheme),)),
    "bare_theme_dark": (POINTER(BareTheme), ()),
    "bare_theme_light": (POINTER(BareTheme), ()),
    "bare_window": (c_bool, (c_int, c_int, c_char_p,)),
    "bare_prepare": (None, ()),
    "bare_window_transparent": (c_bool, (c_int, c_int, c_char_p,)),
    "bare_window_with_": (c_bool, (POINTER(BareWindowOptions),)),
    "bare_window_early_": (c_bool, (POINTER(BareWindowOptions),)),
    "bare_window_start": (None, ()),
    "bare_window_minimize": (None, ()),
    "bare_window_maximize": (None, ()),
    "bare_window_maximized": (c_bool, ()),
    "bare_window_set_size": (None, (c_int, c_int, c_bool,)),
    "bare_window_close": (None, ()),
    "bare_window_cpu": (None, (c_bool,)),
    "bare_window_cpu_on": (c_bool, ()),
    "bare_window_low_power": (None, (c_bool,)),
    "bare_window_guard_close": (None, (c_bool,)),
    "bare_window_close_asked": (c_bool, ()),
    "bare_window_frames": (c_bool, (BareFrameFn, c_void_p,)),
    "bare_window_backdrop": (c_uint32, ()),
    "bare_window_backdrop_mode": (None, (c_int, c_float,)),
    "bare_window_blur": (c_bool, (POINTER(BareBlurBox), c_int,)),
    "bare_window_new_": (c_uint32, (POINTER(BareWindowOptions),)),
    "bare_use": (c_bool, (c_uint32,)),
    "bare_window_free": (None, (c_uint32,)),
    "bare_window_open": (c_bool, (c_uint32,)),
    "bare_window_show": (None, (c_uint32, c_bool,)),
    "bare_window_shown": (c_bool, (c_uint32,)),
    "bare_window_focus": (None, (c_uint32,)),
    "bare_window_focused": (c_bool, (c_uint32,)),
    "bare_window_resize": (None, (c_uint32, c_float, c_float,)),
    "bare_window_anchor": (None, (c_uint32, c_uint32, c_int, c_float, c_float,)),
    "bare_window_place": (None, (c_uint32, BareRect,)),
    "bare_window_rect": (BareRect, (c_uint32,)),
    "bare_window_click_through": (None, (c_uint32, c_bool,)),
    "bare_window_native": (c_void_p, (c_uint32,)),
    "bare_quit_loop": (None, ()),
    "bare_monitors": (c_int, (POINTER(BareMonitor), c_int,)),
    "bare_monitors_changed": (c_bool, ()),
    "bare_frame": (c_bool, ()),
    "bare_run": (None, (bare_run_frame, c_void_p,)),
    "bare_frame_inside": (None, (bare_frame_inside_frame, c_void_p,)),
    "bare_quit": (None, ()),
    "bare_background": (None, (BareColor,)),
    "bare_title": (None, (c_char_p,)),
    "bare_window_size": (BareVec2, ()),
    "bare_file_dialog": (None, (c_uint64, c_int, c_char_p, c_char_p,)),
    "bare_file_chosen": (c_char_p, (c_uint64,)),
    "bare_file_dropped": (c_char_p, ()),
    "bare_files_over": (c_bool, ()),
    "bare_pixel_scale": (c_float, ()),
    "bare_continuous": (None, (c_bool,)),
    "bare_wake": (None, ()),
    "bare_wake_in": (None, (c_float,)),
    "bare_time": (c_double, ()),
    "bare_dt": (c_float, ()),
    "bare_mouse": (BareVec2, ()),
    "bare_wheel": (BareVec2, ()),
    "bare_text_width": (c_float, (c_char_p, POINTER(BareTextStyle),)),
    "bare_mouse_back": (c_bool, ()),
    "bare_mouse_forward": (c_bool, ()),
    "bare_key_down": (c_bool, (c_int,)),
    "bare_key_pressed": (c_bool, (c_int,)),
    "bare_clipboard": (c_char_p, ()),
    "bare_set_clipboard": (None, (c_char_p,)),
    "bare_sound": (c_uint32, (POINTER(c_float), c_int, c_int, c_int,)),
    "bare_sound_play": (None, (c_uint32, c_float,)),
    "bare_sound_free": (None, (c_uint32,)),
    "bare_sound_load": (c_uint32, (c_char_p,)),
    "bare_sound_play_at": (None, (c_uint32, c_float, c_double,)),
    "bare_sound_loop": (None, (c_uint32, c_float,)),
    "bare_sound_volume": (None, (c_uint32, c_float,)),
    "bare_sound_stop": (None, (c_uint32,)),
    "bare_sound_position": (c_double, (c_uint32,)),
    "bare_sound_length": (c_double, (c_uint32,)),
    "bare_sound_samples": (POINTER(c_float), (c_uint32, POINTER(c_int), POINTER(c_int), POINTER(c_int),)),
    "bare_video_load_": (c_uint32, (c_char_p, BareVideoOptions,)),
    "bare_video_pixels": (POINTER(c_ubyte), (c_uint32, c_double, POINTER(c_int), POINTER(c_int),)),
    "bare_video_info": (BareVideoInfo, (c_uint32,)),
    "bare_video_free": (None, (c_uint32,)),
    "bare_box_": (BareState, (POINTER(BareBox), c_char_p, c_int,)),
    "bare_canvas_": (c_uint32, (POINTER(BareCanvas),)),
    "bare_pass_": (None, (POINTER(BarePass), c_char_p, c_int,)),
    "bare_draw_": (None, (POINTER(BareDraw), c_char_p, c_int,)),
    "bare_compute_": (None, (POINTER(BareCompute), c_char_p, c_int,)),
    "bare_denoise_": (c_uint32, (POINTER(BareDenoise), c_char_p, c_int,)),
    "bare_open_": (c_int, (POINTER(BareBox), c_char_p, c_int,)),
    "bare_close_": (c_int, ()),
    "bare_every_": (c_bool, (c_float, c_char_p, c_int,)),
    "bare_text_": (BareState, (c_char_p, POINTER(BareTextStyle), c_char_p, c_int,)),
    "bare_paragraph_": (c_int, (POINTER(BareTextStyle), c_char_p, c_int,)),
    "bare_paragraph_end_": (c_int, ()),
    "bare_span_": (None, (c_char_p, POINTER(BareTextStyle),)),
    "bare_visible_": (c_int, (c_int, c_float, c_char_p, c_int,)),
    "bare_visible_more_": (c_int, (c_int,)),
    "bare_input_": (BareState, (POINTER(c_char), c_int, POINTER(BareInput), c_char_p, c_int,)),
    "bare_editor_": (BareState, (POINTER(BareDoc), POINTER(BareEditor), c_char_p, c_int,)),
    "bare_button_": (BareState, (c_char_p, POINTER(BareBox), c_char_p, c_int,)),
    "bare_checkbox_": (c_bool, (c_char_p, POINTER(c_bool), POINTER(BareBox), c_char_p, c_int,)),
    "bare_slider_": (c_bool, (POINTER(c_float), c_float, c_float, POINTER(BareBox), c_char_p, c_int,)),
    "bare_slider_int_": (c_bool, (POINTER(c_int), c_float, c_float, POINTER(BareBox), c_char_p, c_int,)),
    "bare_list_item_": (BareState, (c_char_p, c_bool, POINTER(BareBox), c_char_p, c_int,)),
}

lib = _lib.load()
for _name, (_result, _params) in FUNCTIONS.items():
    _function = getattr(lib, _name)
    _function.restype, _function.argtypes = _result, _params
