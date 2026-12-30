"""What each call takes, for editors and type checkers. Nothing of this is used when a program runs.
written by bindings/generate.py from include/bare.h: don't edit
"""
from __future__ import annotations

from typing import Any, Callable, Mapping, Sequence, SupportsIndex, TypedDict, Union

from . import _raw

Color = Union[_raw.BareColor, Sequence[int]]
Callback = Callable[..., Any]


class Vec2Options(TypedDict, total=False):
    x: float
    y: float


class RectOptions(TypedDict, total=False):
    x: float
    y: float
    w: float
    h: float


class EdgesOptions(TypedDict, total=False):
    top: float
    right: float
    bottom: float
    left: float


class ShadowOptions(TypedDict, total=False):
    x: float
    y: float
    blur: float
    spread: float
    color: Color


class LookOptions(TypedDict, total=False):
    color: Color
    border_color: Color
    text_color: Color
    shadow: Union[_raw.BareShadow, Mapping[str, Any], Sequence[float]]
    opacity: float
    scale: float
    radius: float
    offset: Union[_raw.BareVec2, Mapping[str, Any], Sequence[float]]


class GlassOptions(TypedDict, total=False):
    refraction: float
    depth: float
    blur: float
    dispersion: float
    shine: float
    merge: float
    zoom: float
    light: float
    fade: float
    tint: Color
    level: float
    slosh: float
    ripple: float
    liquid: Color


class A11yOptions(TypedDict, total=False):
    role: int
    label: str
    value: str
    help: str
    keys: str
    status: str
    selected: bool
    checked: bool
    mixed: bool
    disabled: bool
    read_only: bool
    multiple: bool
    focused: bool
    expand: int
    index: int
    count: int
    level: int
    now: float
    min: float
    max: float


class ContrastOptions(TypedDict, total=False):
    on: bool
    window: Color
    text: Color
    hot: Color
    gray: Color
    highlight: Color
    highlight_text: Color
    button: Color
    button_text: Color


class FocusRingOptions(TypedDict, total=False):
    color: Color
    width: float
    offset: float
    always: bool


class AnimOptions(TypedDict, total=False):
    kind: int
    duration: float
    bezier: Any
    response: float
    damping: float


class TextureRest(TypedDict, total=False):
    mipmaps: bool
    srgb: bool
    repeat: bool
    nearest: bool


class TextureOptions(TextureRest, total=False):
    width: int
    height: int
    rgba8: Any


class PictureOptionsOptions(TypedDict, total=False):
    width: int
    height: int
    still: bool
    frames: int
    poster: bool
    cached_only: bool


class CanvasOptions(TypedDict, total=False):
    width: int
    height: int
    format: int
    nearest: bool
    repeat: bool
    bottom_up: bool
    mipmaps: bool
    storage: bool


class PixelsOptions(TypedDict, total=False):
    pixels: Any
    width: int
    height: int
    pitch: int
    format: int


class ShaderCodeOptions(TypedDict, total=False):
    spirv: Any
    dxil: Any
    msl: Any
    spirv_size: int
    dxil_size: int
    msl_size: int
    samplers: int
    uniform_buffers: int
    no_uv: int
    dxbc: Any
    dxbc_size: int
    vert_spirv: Any
    vert_dxil: Any
    vert_msl: Any
    vert_dxbc: Any
    vert_spirv_size: Any
    vert_dxil_size: Any
    vert_msl_size: Any
    vert_dxbc_size: Any
    vert_inputs: int
    vert_uniform_buffers: int
    vert_samplers: int
    compute: int
    threads: Any
    buffers: int
    outputs: int
    rw_buffers: int


class PassOptions(TypedDict, total=False):
    target: int
    shader: int
    inputs: Any
    params: Any
    params_size: int
    blend: int
    extra_targets: Any
    scene: int


class DrawOptions(TypedDict, total=False):
    target: int
    shader: int
    inputs: Any
    params: Any
    params_size: int
    blend: int
    extra_targets: Any
    vertices: Any
    vertex_size: int
    vertex_count: int
    instances: Any
    instance_size: int
    instance_count: int
    strip: bool
    clear: bool
    clear_color: Any
    depth: int
    depth_test: int
    depth_read_only: bool
    clear_depth: bool
    depth_clear: float
    scene: int


class MeshOptions(TypedDict, total=False):
    positions: Any
    vertex_count: int
    indices: Any
    index_count: int
    normals: Any
    transform: Any


class ComputeOptions(TypedDict, total=False):
    shader: int
    inputs: Any
    buffers: Any
    outputs: Any
    rw_buffers: Any
    params: Any
    params_size: int
    groups: Any


class DenoiseGuidesOptions(TypedDict, total=False):
    diffuse: int
    specular: int
    surface: int
    depth_motion: int
    albedo: int
    emission: int
    reflection_motion: int


class DenoiseInputOptions(TypedDict, total=False):
    guides: Union[_raw.BareDenoiseGuides, Mapping[str, Any], Sequence[float]]
    width: int
    height: int
    reset: bool
    strength: float
    view: int
    frame: int
    out_width: int
    out_height: int
    jitter: Any


class DenoiserOptions(TypedDict, total=False):
    name: str
    user: Any
    run: Callback
    free_state: Callback


class DenoiseOptions(TypedDict, total=False):
    id: int
    guides: Union[_raw.BareDenoiseGuides, Mapping[str, Any], Sequence[float]]
    reset: bool
    strength: float
    view: int
    denoiser: _raw.BareDenoiser
    width: int
    height: int
    jitter: Any


class BoxOptions(TypedDict, total=False):
    id: int
    style: _raw.BareBox
    width: float
    height: float
    min_width: float
    max_width: float
    min_height: float
    max_height: float
    grow: float
    shrink: float
    position: int
    anchor: int
    x: float
    y: float
    dir: int
    align: int
    justify: int
    gap: float
    padding: float
    pad: Union[_raw.BareEdges, Mapping[str, Any], Sequence[float]]
    color: Color
    border_color: Color
    border: float
    radius: float
    shadow: Union[_raw.BareShadow, Mapping[str, Any], Sequence[float]]
    opacity: float
    scale: float
    offset: Union[_raw.BareVec2, Mapping[str, Any], Sequence[float]]
    pivot: Union[_raw.BareVec2, Mapping[str, Any], Sequence[float]]
    glass: Union[_raw.BareGlass, Mapping[str, Any], Sequence[float]]
    text_color: Color
    image: SupportsIndex
    image_fit: int
    hover: Union[_raw.BareLook, Mapping[str, Any], Sequence[float]]
    press: Union[_raw.BareLook, Mapping[str, Any], Sequence[float]]
    focus: Union[_raw.BareLook, Mapping[str, Any], Sequence[float]]
    cursor: int
    focusable: bool
    passthrough: bool
    disabled: bool
    window_drag: bool
    clip: bool
    scroll: int
    animate: Union[_raw.BareAnim, Mapping[str, Any], Sequence[float]]
    animate_layout: Union[_raw.BareAnim, Mapping[str, Any], Sequence[float]]
    a11y: Union[_raw.BareA11y, Mapping[str, Any], Sequence[float]]


class LabelledBoxOptions(BoxOptions, total=False):
    label: str


class TextStyleOptions(TypedDict, total=False):
    id: int
    style: _raw.BareTextStyle
    font: int
    size: float
    weight: int
    italic: bool
    color: Color
    background: Color
    line_height: float
    align: int
    nowrap: bool
    max_lines: int
    ellipsis: bool
    word_ellipsis: bool
    underline: bool
    strike: bool
    letter_spacing: float
    transform: int
    shadow: Union[_raw.BareShadow, Mapping[str, Any], Sequence[float]]
    tab_size: int
    opacity: float
    position: int
    anchor: int
    x: float
    y: float
    animate: Union[_raw.BareAnim, Mapping[str, Any], Sequence[float]]


class StateOptions(TypedDict, total=False):
    hovered: bool
    pressed: bool
    clicked: bool
    double_clicked: bool
    right_clicked: bool
    right_pressed: bool
    middle_clicked: bool
    focused: bool
    changed: bool
    submitted: bool
    rect: Union[_raw.BareRect, Mapping[str, Any], Sequence[float]]
    scroll: Union[_raw.BareVec2, Mapping[str, Any], Sequence[float]]
    id: int


class InputOptions(TypedDict, total=False):
    id: int
    style: _raw.BareBox
    text_style: _raw.BareTextStyle
    width: float
    height: float
    lines: int
    placeholder: str
    label: str
    help: str
    multiline: bool
    password: bool
    tabs: bool
    keep_tab: bool
    read_only: bool
    disabled: bool
    size: float
    font: int
    color: Color
    caret: Color
    selection: Color


class TextPosOptions(TypedDict, total=False):
    line: int
    col: int


class DocChangeOptions(TypedDict, total=False):
    start: Union[_raw.BareTextPos, Mapping[str, Any], Sequence[float]]
    old_end: Union[_raw.BareTextPos, Mapping[str, Any], Sequence[float]]
    new_end: Union[_raw.BareTextPos, Mapping[str, Any], Sequence[float]]
    old_bytes: int
    new_bytes: int
    reset: bool


class TextEditOptions(TypedDict, total=False):
    start: Union[_raw.BareTextPos, Mapping[str, Any], Sequence[float]]
    end: Union[_raw.BareTextPos, Mapping[str, Any], Sequence[float]]
    text: str
    len: int


class HighlightOptions(TypedDict, total=False):
    start: int
    end: int
    color: Color
    background: Color
    weight: int
    italic: bool
    underline: bool
    strike: bool


class FinderOptions(TypedDict, total=False):
    user: Any
    prepare: Callback
    match: Callback
    replace: Callback
    failed: Callback


class LineMarkOptions(TypedDict, total=False):
    line: int
    count: int
    color: Color


class FoldOptions(TypedDict, total=False):
    line: int
    count: int


class LineNoteOptions(TypedDict, total=False):
    line: int
    start: int
    end: int
    color: Color
    text: str


class EditorOptions(TypedDict, total=False):
    id: int
    style: _raw.BareBox
    width: float
    height: float
    font: int
    size: float
    line_height: float
    tab_size: int
    spaces: bool
    line_numbers: bool
    wrap: bool
    highlight_line: bool
    whitespace: bool
    read_only: bool
    ruler: float
    comment: str
    auto_close: str
    highlight: Callback
    highlight_user: Any
    spans: Callback
    spans_user: Any
    spans_version: int
    finder: Any
    indent: Callback
    indent_user: Any
    minimap: bool
    minimap_width: float
    marks: Sequence[Any]
    mark_count: int
    mark_lane: bool
    overview: bool
    folding: bool
    folds: _raw.BareFold
    fold_count: int
    notes: _raw.BareLineNote
    note_count: int
    pins: Any
    pin_count: int
    pin_color: Color
    key: Callback
    key_user: Any
    sticky: Callback
    sticky_user: Any
    sticky_color: Color
    label: str
    color: Color
    caret: Color
    selection: Color
    id_: int


class ThemeOptions(TypedDict, total=False):
    background: Color
    surface: Color
    text: Color
    muted: Color
    accent: Color
    border: Color
    selection: Color
    panel: Union[_raw.BareBox, Mapping[str, Any], Sequence[float]]
    card: Union[_raw.BareBox, Mapping[str, Any], Sequence[float]]
    button: Union[_raw.BareBox, Mapping[str, Any], Sequence[float]]
    primary: Union[_raw.BareBox, Mapping[str, Any], Sequence[float]]
    row: Union[_raw.BareBox, Mapping[str, Any], Sequence[float]]
    input: Union[_raw.BareBox, Mapping[str, Any], Sequence[float]]
    title: Union[_raw.BareTextStyle, Mapping[str, Any], Sequence[float]]
    heading: Union[_raw.BareTextStyle, Mapping[str, Any], Sequence[float]]
    body: Union[_raw.BareTextStyle, Mapping[str, Any], Sequence[float]]
    caption: Union[_raw.BareTextStyle, Mapping[str, Any], Sequence[float]]


class WindowOptionsRest(TypedDict, total=False):
    transparent: bool
    frameless: bool
    min_width: int
    min_height: int
    maximized: bool
    zoom: float
    parent: int
    no_snapshot: bool
    topmost: bool
    no_focus: bool
    no_taskbar: bool
    click_through: bool
    hidden: bool
    square: bool
    fixed: bool
    monitor: int
    anchor: int
    x: float
    y: float
    over_taskbar: bool
    desktop_glass: bool
    prepared: bool


class WindowOptionsOptions(WindowOptionsRest, total=False):
    width: int
    height: int
    title: str


class BlurBoxOptions(TypedDict, total=False):
    rect: Union[_raw.BareRect, Mapping[str, Any], Sequence[float]]
    radius: float
    opacity: float
    id: int


class MonitorOptions(TypedDict, total=False):
    id: int
    area: Union[_raw.BareRect, Mapping[str, Any], Sequence[float]]
    work: Union[_raw.BareRect, Mapping[str, Any], Sequence[float]]
    scale: float
    refresh: float
    primary: bool


class VideoOptionsOptions(TypedDict, total=False):
    width: int
    height: int


class VideoInfoOptions(TypedDict, total=False):
    ready: bool
    failed: bool
    duration: float
    width: int
    height: int
    fps: float

