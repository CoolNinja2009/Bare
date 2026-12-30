"""Values that bare.h gives as macros a C parser can't evaluate. bare_abi (bindings/abi/abi.c) checks each one against C."""
from dataclasses import dataclass


@dataclass(frozen=True)
class Constant:
    name: str
    type: str          # "int", "float", "float[4]", or a type of bare.h
    value: object      # a number, a list of numbers, or a dict of fields (fields left out are 0)


def _color(r, g, b, a=255):
    return {"r": r, "g": g, "b": b, "a": a}


def _spring(response, damping):
    return {"kind": 2, "response": response, "damping": damping}


CONSTANTS = [
    Constant("BARE_WHITE", "BareColor", _color(255, 255, 255)),
    Constant("BARE_BLACK", "BareColor", _color(0, 0, 0)),
    Constant("BARE_CLEAR", "BareColor", _color(255, 255, 255, 0)),
    Constant("BARE_ZERO", "float", -0.0),
    Constant("BARE_FIT", "float", 0.0),
    Constant("BARE_GROW", "float", -1.0),
    Constant("BARE_SHADOW_SOFT", "BareShadow", {"y": 8, "blur": 24, "color": _color(0, 0, 0, 70)}),
    Constant("BARE_SHADOW_SMALL", "BareShadow", {"y": 2, "blur": 6, "color": _color(0, 0, 0, 60)}),
    Constant("BARE_SHADOW_LARGE", "BareShadow", {"y": 20, "blur": 48, "spread": -4, "color": _color(0, 0, 0, 90)}),
    Constant("BARE_GLASS", "BareGlass", {"refraction": 1.0}),
    Constant("BARE_GLASS_FROSTED", "BareGlass", {"refraction": 0.6, "blur": 18.0, "tint": _color(255, 255, 255, 30)}),
    Constant("BARE_LINEAR", "float[4]", [0.0, 0.0, 1.0, 1.0]),
    Constant("BARE_EASE_IN", "float[4]", [0.42, 0.0, 1.0, 1.0]),
    Constant("BARE_EASE_OUT", "float[4]", [0.0, 0.0, 0.58, 1.0]),
    Constant("BARE_EASE_IN_OUT", "float[4]", [0.42, 0.0, 0.58, 1.0]),
    Constant("BARE_INSTANT", "BareAnim", {"kind": 1, "duration": -0.0}),
    Constant("BARE_SPRING_SMOOTH", "BareAnim", _spring(0.35, 1.0)),
    Constant("BARE_SPRING_SNAPPY", "BareAnim", _spring(0.20, 0.85)),
    Constant("BARE_SPRING_BOUNCY", "BareAnim", _spring(0.45, 0.55)),
    Constant("BARE_MONO", "BareFont", 1),
    Constant("BARE_SANS", "BareFont", 0xFFFFFFFF),
]

# Macros that each language writes by hand in its own way. A macro that is new in bare.h stops the generator until
# somebody decides which list it belongs to.
IGNORED = set("""
    BARE_H
    BARE_RGB BARE_RGBA BARE_HEX BARE_ID BARE_IDI BARE_PERCENT BARE_BEZIER BARE_EASE BARE_SPRING
    BARE_PARAMS BARE_VERTICES BARE_INSTANCES BARE_DENOISE_TARGETS
    bare_texture bare_picture bare_canvas bare_pass bare_draw bare_compute bare_denoise
    bare_box bare_row bare_column bare_stack bare_glass_stack bare_glass_surface bare_glass_layer
    bare_text bare_textf bare_paragraph bare_span bare_visible bare_input bare_editor
    bare_button bare_checkbox bare_slider bare_list_item bare_every
    bare_window_with bare_window_early bare_window_new bare_video_load
""".split())
