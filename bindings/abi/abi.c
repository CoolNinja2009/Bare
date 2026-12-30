/* written by bindings/generate.py from include/bare.h: don't edit
 *
 * Prints how this compiler lays bare.h out, a fact on each line, for the
 * tests of the other languages to compare with their own. */
#include "bare.h"
#include <stddef.h>
#include <stdio.h>

#define SIZE(type)          printf("size " #type " %u\n", (unsigned)sizeof(type))
#define OFFSET(type, field) printf("offset " #type "." #field " %u\n", (unsigned)offsetof(type, field))
#define VALUE(name, value)  printf("value " name " %.17g\n", (double)(value))

static void part0(void) {
    SIZE(BareColor);
    OFFSET(BareColor, r);
    OFFSET(BareColor, g);
    OFFSET(BareColor, b);
    OFFSET(BareColor, a);
}

static void part1(void) {
    SIZE(BareVec2);
    OFFSET(BareVec2, x);
    OFFSET(BareVec2, y);
}

static void part2(void) {
    SIZE(BareRect);
    OFFSET(BareRect, x);
    OFFSET(BareRect, y);
    OFFSET(BareRect, w);
    OFFSET(BareRect, h);
}

static void part3(void) {
    SIZE(BareEdges);
    OFFSET(BareEdges, top);
    OFFSET(BareEdges, right);
    OFFSET(BareEdges, bottom);
    OFFSET(BareEdges, left);
}

static void part4(void) {
    SIZE(BareShadow);
    OFFSET(BareShadow, x);
    OFFSET(BareShadow, y);
    OFFSET(BareShadow, blur);
    OFFSET(BareShadow, spread);
    OFFSET(BareShadow, color);
}

static void part5(void) {
    SIZE(BareLook);
    OFFSET(BareLook, color);
    OFFSET(BareLook, border_color);
    OFFSET(BareLook, text_color);
    OFFSET(BareLook, shadow);
    OFFSET(BareLook, opacity);
    OFFSET(BareLook, scale);
    OFFSET(BareLook, radius);
    OFFSET(BareLook, offset);
}

static void part6(void) {
    SIZE(BareGlass);
    OFFSET(BareGlass, refraction);
    OFFSET(BareGlass, depth);
    OFFSET(BareGlass, blur);
    OFFSET(BareGlass, dispersion);
    OFFSET(BareGlass, shine);
    OFFSET(BareGlass, merge);
    OFFSET(BareGlass, zoom);
    OFFSET(BareGlass, light);
    OFFSET(BareGlass, fade);
    OFFSET(BareGlass, tint);
    OFFSET(BareGlass, level);
    OFFSET(BareGlass, slosh);
    OFFSET(BareGlass, ripple);
    OFFSET(BareGlass, liquid);
}

static void part7(void) {
    SIZE(BareA11y);
    OFFSET(BareA11y, role);
    OFFSET(BareA11y, label);
    OFFSET(BareA11y, value);
    OFFSET(BareA11y, help);
    OFFSET(BareA11y, keys);
    OFFSET(BareA11y, status);
    OFFSET(BareA11y, selected);
    OFFSET(BareA11y, checked);
    OFFSET(BareA11y, mixed);
    OFFSET(BareA11y, disabled);
    OFFSET(BareA11y, read_only);
    OFFSET(BareA11y, multiple);
    OFFSET(BareA11y, focused);
    OFFSET(BareA11y, expand);
    OFFSET(BareA11y, index);
    OFFSET(BareA11y, count);
    OFFSET(BareA11y, level);
    OFFSET(BareA11y, now);
    OFFSET(BareA11y, min);
    OFFSET(BareA11y, max);
}

static void part8(void) {
    SIZE(BareContrast);
    OFFSET(BareContrast, on);
    OFFSET(BareContrast, window);
    OFFSET(BareContrast, text);
    OFFSET(BareContrast, hot);
    OFFSET(BareContrast, gray);
    OFFSET(BareContrast, highlight);
    OFFSET(BareContrast, highlight_text);
    OFFSET(BareContrast, button);
    OFFSET(BareContrast, button_text);
}

static void part9(void) {
    SIZE(BareFocusRing);
    OFFSET(BareFocusRing, color);
    OFFSET(BareFocusRing, width);
    OFFSET(BareFocusRing, offset);
    OFFSET(BareFocusRing, always);
}

static void part10(void) {
    SIZE(BareAnim);
    OFFSET(BareAnim, kind);
    OFFSET(BareAnim, duration);
    OFFSET(BareAnim, bezier);
    OFFSET(BareAnim, response);
    OFFSET(BareAnim, damping);
}

static void part11(void) {
    SIZE(BareTexture);
    OFFSET(BareTexture, width);
    OFFSET(BareTexture, height);
    OFFSET(BareTexture, rgba8);
    OFFSET(BareTexture, mipmaps);
    OFFSET(BareTexture, srgb);
    OFFSET(BareTexture, repeat);
    OFFSET(BareTexture, nearest);
}

static void part12(void) {
    SIZE(BarePictureOptions);
    OFFSET(BarePictureOptions, width);
    OFFSET(BarePictureOptions, height);
    OFFSET(BarePictureOptions, still);
    OFFSET(BarePictureOptions, frames);
    OFFSET(BarePictureOptions, poster);
    OFFSET(BarePictureOptions, cached_only);
}

static void part13(void) {
    SIZE(BareCanvas);
    OFFSET(BareCanvas, width);
    OFFSET(BareCanvas, height);
    OFFSET(BareCanvas, format);
    OFFSET(BareCanvas, nearest);
    OFFSET(BareCanvas, repeat);
    OFFSET(BareCanvas, bottom_up);
    OFFSET(BareCanvas, mipmaps);
    OFFSET(BareCanvas, storage);
}

static void part14(void) {
    SIZE(BarePixels);
    OFFSET(BarePixels, pixels);
    OFFSET(BarePixels, width);
    OFFSET(BarePixels, height);
    OFFSET(BarePixels, pitch);
    OFFSET(BarePixels, format);
}

static void part15(void) {
    SIZE(BareShaderCode);
    OFFSET(BareShaderCode, spirv);
    OFFSET(BareShaderCode, dxil);
    OFFSET(BareShaderCode, msl);
    OFFSET(BareShaderCode, spirv_size);
    OFFSET(BareShaderCode, dxil_size);
    OFFSET(BareShaderCode, msl_size);
    OFFSET(BareShaderCode, samplers);
    OFFSET(BareShaderCode, uniform_buffers);
    OFFSET(BareShaderCode, no_uv);
    OFFSET(BareShaderCode, dxbc);
    OFFSET(BareShaderCode, dxbc_size);
    OFFSET(BareShaderCode, vert_spirv);
    OFFSET(BareShaderCode, vert_dxil);
    OFFSET(BareShaderCode, vert_msl);
    OFFSET(BareShaderCode, vert_dxbc);
    OFFSET(BareShaderCode, vert_spirv_size);
    OFFSET(BareShaderCode, vert_dxil_size);
    OFFSET(BareShaderCode, vert_msl_size);
    OFFSET(BareShaderCode, vert_dxbc_size);
    OFFSET(BareShaderCode, vert_inputs);
    OFFSET(BareShaderCode, vert_uniform_buffers);
    OFFSET(BareShaderCode, vert_samplers);
    OFFSET(BareShaderCode, compute);
    OFFSET(BareShaderCode, threads);
    OFFSET(BareShaderCode, buffers);
    OFFSET(BareShaderCode, outputs);
    OFFSET(BareShaderCode, rw_buffers);
}

static void part16(void) {
    SIZE(BarePass);
    OFFSET(BarePass, target);
    OFFSET(BarePass, shader);
    OFFSET(BarePass, inputs);
    OFFSET(BarePass, params);
    OFFSET(BarePass, params_size);
    OFFSET(BarePass, blend);
    OFFSET(BarePass, extra_targets);
    OFFSET(BarePass, scene);
}

static void part17(void) {
    SIZE(BareDraw);
    OFFSET(BareDraw, target);
    OFFSET(BareDraw, shader);
    OFFSET(BareDraw, inputs);
    OFFSET(BareDraw, params);
    OFFSET(BareDraw, params_size);
    OFFSET(BareDraw, blend);
    OFFSET(BareDraw, extra_targets);
    OFFSET(BareDraw, vertices);
    OFFSET(BareDraw, vertex_size);
    OFFSET(BareDraw, vertex_count);
    OFFSET(BareDraw, instances);
    OFFSET(BareDraw, instance_size);
    OFFSET(BareDraw, instance_count);
    OFFSET(BareDraw, strip);
    OFFSET(BareDraw, clear);
    OFFSET(BareDraw, clear_color);
    OFFSET(BareDraw, depth);
    OFFSET(BareDraw, depth_test);
    OFFSET(BareDraw, depth_read_only);
    OFFSET(BareDraw, clear_depth);
    OFFSET(BareDraw, depth_clear);
    OFFSET(BareDraw, scene);
}

static void part18(void) {
    SIZE(BareMesh);
    OFFSET(BareMesh, positions);
    OFFSET(BareMesh, vertex_count);
    OFFSET(BareMesh, indices);
    OFFSET(BareMesh, index_count);
    OFFSET(BareMesh, normals);
    OFFSET(BareMesh, transform);
}

static void part19(void) {
    SIZE(BareCompute);
    OFFSET(BareCompute, shader);
    OFFSET(BareCompute, inputs);
    OFFSET(BareCompute, buffers);
    OFFSET(BareCompute, outputs);
    OFFSET(BareCompute, rw_buffers);
    OFFSET(BareCompute, params);
    OFFSET(BareCompute, params_size);
    OFFSET(BareCompute, groups);
}

static void part20(void) {
    SIZE(BareDenoiseGuides);
    OFFSET(BareDenoiseGuides, diffuse);
    OFFSET(BareDenoiseGuides, specular);
    OFFSET(BareDenoiseGuides, surface);
    OFFSET(BareDenoiseGuides, depth_motion);
    OFFSET(BareDenoiseGuides, albedo);
    OFFSET(BareDenoiseGuides, emission);
    OFFSET(BareDenoiseGuides, reflection_motion);
}

static void part21(void) {
    SIZE(BareDenoiseInput);
    OFFSET(BareDenoiseInput, guides);
    OFFSET(BareDenoiseInput, width);
    OFFSET(BareDenoiseInput, height);
    OFFSET(BareDenoiseInput, reset);
    OFFSET(BareDenoiseInput, strength);
    OFFSET(BareDenoiseInput, view);
    OFFSET(BareDenoiseInput, frame);
    OFFSET(BareDenoiseInput, out_width);
    OFFSET(BareDenoiseInput, out_height);
    OFFSET(BareDenoiseInput, jitter);
}

static void part22(void) {
    SIZE(BareDenoiser);
    OFFSET(BareDenoiser, name);
    OFFSET(BareDenoiser, user);
    OFFSET(BareDenoiser, run);
    OFFSET(BareDenoiser, free_state);
}

static void part23(void) {
    SIZE(BareDenoise);
    OFFSET(BareDenoise, id);
    OFFSET(BareDenoise, guides);
    OFFSET(BareDenoise, reset);
    OFFSET(BareDenoise, strength);
    OFFSET(BareDenoise, view);
    OFFSET(BareDenoise, denoiser);
    OFFSET(BareDenoise, width);
    OFFSET(BareDenoise, height);
    OFFSET(BareDenoise, jitter);
}

static void part24(void) {
    SIZE(BareBox);
    OFFSET(BareBox, id);
    OFFSET(BareBox, style);
    OFFSET(BareBox, width);
    OFFSET(BareBox, height);
    OFFSET(BareBox, min_width);
    OFFSET(BareBox, max_width);
    OFFSET(BareBox, min_height);
    OFFSET(BareBox, max_height);
    OFFSET(BareBox, grow);
    OFFSET(BareBox, shrink);
    OFFSET(BareBox, position);
    OFFSET(BareBox, anchor);
    OFFSET(BareBox, x);
    OFFSET(BareBox, y);
    OFFSET(BareBox, dir);
    OFFSET(BareBox, align);
    OFFSET(BareBox, justify);
    OFFSET(BareBox, gap);
    OFFSET(BareBox, padding);
    OFFSET(BareBox, pad);
    OFFSET(BareBox, color);
    OFFSET(BareBox, border_color);
    OFFSET(BareBox, border);
    OFFSET(BareBox, radius);
    OFFSET(BareBox, shadow);
    OFFSET(BareBox, opacity);
    OFFSET(BareBox, scale);
    OFFSET(BareBox, offset);
    OFFSET(BareBox, pivot);
    OFFSET(BareBox, glass);
    OFFSET(BareBox, text_color);
    OFFSET(BareBox, image);
    OFFSET(BareBox, image_fit);
    OFFSET(BareBox, hover);
    OFFSET(BareBox, press);
    OFFSET(BareBox, focus);
    OFFSET(BareBox, cursor);
    OFFSET(BareBox, focusable);
    OFFSET(BareBox, passthrough);
    OFFSET(BareBox, disabled);
    OFFSET(BareBox, window_drag);
    OFFSET(BareBox, clip);
    OFFSET(BareBox, scroll);
    OFFSET(BareBox, animate);
    OFFSET(BareBox, animate_layout);
    OFFSET(BareBox, a11y);
    OFFSET(BareBox, label);
}

static void part25(void) {
    SIZE(BareTextStyle);
    OFFSET(BareTextStyle, id);
    OFFSET(BareTextStyle, style);
    OFFSET(BareTextStyle, font);
    OFFSET(BareTextStyle, size);
    OFFSET(BareTextStyle, weight);
    OFFSET(BareTextStyle, italic);
    OFFSET(BareTextStyle, color);
    OFFSET(BareTextStyle, background);
    OFFSET(BareTextStyle, line_height);
    OFFSET(BareTextStyle, align);
    OFFSET(BareTextStyle, nowrap);
    OFFSET(BareTextStyle, max_lines);
    OFFSET(BareTextStyle, ellipsis);
    OFFSET(BareTextStyle, word_ellipsis);
    OFFSET(BareTextStyle, underline);
    OFFSET(BareTextStyle, strike);
    OFFSET(BareTextStyle, letter_spacing);
    OFFSET(BareTextStyle, transform);
    OFFSET(BareTextStyle, shadow);
    OFFSET(BareTextStyle, tab_size);
    OFFSET(BareTextStyle, opacity);
    OFFSET(BareTextStyle, position);
    OFFSET(BareTextStyle, anchor);
    OFFSET(BareTextStyle, x);
    OFFSET(BareTextStyle, y);
    OFFSET(BareTextStyle, animate);
}

static void part26(void) {
    SIZE(BareState);
    OFFSET(BareState, hovered);
    OFFSET(BareState, pressed);
    OFFSET(BareState, clicked);
    OFFSET(BareState, double_clicked);
    OFFSET(BareState, right_clicked);
    OFFSET(BareState, right_pressed);
    OFFSET(BareState, middle_clicked);
    OFFSET(BareState, focused);
    OFFSET(BareState, changed);
    OFFSET(BareState, submitted);
    OFFSET(BareState, rect);
    OFFSET(BareState, scroll);
    OFFSET(BareState, id);
}

static void part27(void) {
    SIZE(BareInput);
    OFFSET(BareInput, id);
    OFFSET(BareInput, style);
    OFFSET(BareInput, text_style);
    OFFSET(BareInput, width);
    OFFSET(BareInput, height);
    OFFSET(BareInput, lines);
    OFFSET(BareInput, placeholder);
    OFFSET(BareInput, label);
    OFFSET(BareInput, help);
    OFFSET(BareInput, multiline);
    OFFSET(BareInput, password);
    OFFSET(BareInput, tabs);
    OFFSET(BareInput, keep_tab);
    OFFSET(BareInput, read_only);
    OFFSET(BareInput, disabled);
    OFFSET(BareInput, size);
    OFFSET(BareInput, font);
    OFFSET(BareInput, color);
    OFFSET(BareInput, caret);
    OFFSET(BareInput, selection);
}

static void part28(void) {
    SIZE(BareTextPos);
    OFFSET(BareTextPos, line);
    OFFSET(BareTextPos, col);
}

static void part29(void) {
    SIZE(BareDocChange);
    OFFSET(BareDocChange, start);
    OFFSET(BareDocChange, old_end);
    OFFSET(BareDocChange, new_end);
    OFFSET(BareDocChange, old_bytes);
    OFFSET(BareDocChange, new_bytes);
    OFFSET(BareDocChange, reset);
}

static void part30(void) {
    SIZE(BareTextEdit);
    OFFSET(BareTextEdit, start);
    OFFSET(BareTextEdit, end);
    OFFSET(BareTextEdit, text);
    OFFSET(BareTextEdit, len);
}

static void part31(void) {
    SIZE(BareHighlight);
    OFFSET(BareHighlight, start);
    OFFSET(BareHighlight, end);
    OFFSET(BareHighlight, color);
    OFFSET(BareHighlight, background);
    OFFSET(BareHighlight, weight);
    OFFSET(BareHighlight, italic);
    OFFSET(BareHighlight, underline);
    OFFSET(BareHighlight, strike);
}

static void part32(void) {
    SIZE(BareFinder);
    OFFSET(BareFinder, user);
    OFFSET(BareFinder, prepare);
    OFFSET(BareFinder, match);
    OFFSET(BareFinder, replace);
    OFFSET(BareFinder, failed);
}

static void part33(void) {
    SIZE(BareLineMark);
    OFFSET(BareLineMark, line);
    OFFSET(BareLineMark, count);
    OFFSET(BareLineMark, color);
}

static void part34(void) {
    SIZE(BareFold);
    OFFSET(BareFold, line);
    OFFSET(BareFold, count);
}

static void part35(void) {
    SIZE(BareLineNote);
    OFFSET(BareLineNote, line);
    OFFSET(BareLineNote, start);
    OFFSET(BareLineNote, end);
    OFFSET(BareLineNote, color);
    OFFSET(BareLineNote, text);
}

static void part36(void) {
    SIZE(BareEditor);
    OFFSET(BareEditor, id);
    OFFSET(BareEditor, style);
    OFFSET(BareEditor, width);
    OFFSET(BareEditor, height);
    OFFSET(BareEditor, font);
    OFFSET(BareEditor, size);
    OFFSET(BareEditor, line_height);
    OFFSET(BareEditor, tab_size);
    OFFSET(BareEditor, spaces);
    OFFSET(BareEditor, line_numbers);
    OFFSET(BareEditor, wrap);
    OFFSET(BareEditor, highlight_line);
    OFFSET(BareEditor, whitespace);
    OFFSET(BareEditor, read_only);
    OFFSET(BareEditor, ruler);
    OFFSET(BareEditor, comment);
    OFFSET(BareEditor, auto_close);
    OFFSET(BareEditor, highlight);
    OFFSET(BareEditor, highlight_user);
    OFFSET(BareEditor, spans);
    OFFSET(BareEditor, spans_user);
    OFFSET(BareEditor, spans_version);
    OFFSET(BareEditor, finder);
    OFFSET(BareEditor, indent);
    OFFSET(BareEditor, indent_user);
    OFFSET(BareEditor, minimap);
    OFFSET(BareEditor, minimap_width);
    OFFSET(BareEditor, marks);
    OFFSET(BareEditor, mark_count);
    OFFSET(BareEditor, mark_lane);
    OFFSET(BareEditor, overview);
    OFFSET(BareEditor, folding);
    OFFSET(BareEditor, folds);
    OFFSET(BareEditor, fold_count);
    OFFSET(BareEditor, notes);
    OFFSET(BareEditor, note_count);
    OFFSET(BareEditor, pins);
    OFFSET(BareEditor, pin_count);
    OFFSET(BareEditor, pin_color);
    OFFSET(BareEditor, key);
    OFFSET(BareEditor, key_user);
    OFFSET(BareEditor, sticky);
    OFFSET(BareEditor, sticky_user);
    OFFSET(BareEditor, sticky_color);
    OFFSET(BareEditor, label);
    OFFSET(BareEditor, color);
    OFFSET(BareEditor, caret);
    OFFSET(BareEditor, selection);
    OFFSET(BareEditor, id_);
}

static void part37(void) {
    SIZE(BareTheme);
    OFFSET(BareTheme, background);
    OFFSET(BareTheme, surface);
    OFFSET(BareTheme, text);
    OFFSET(BareTheme, muted);
    OFFSET(BareTheme, accent);
    OFFSET(BareTheme, border);
    OFFSET(BareTheme, selection);
    OFFSET(BareTheme, panel);
    OFFSET(BareTheme, card);
    OFFSET(BareTheme, button);
    OFFSET(BareTheme, primary);
    OFFSET(BareTheme, row);
    OFFSET(BareTheme, input);
    OFFSET(BareTheme, title);
    OFFSET(BareTheme, heading);
    OFFSET(BareTheme, body);
    OFFSET(BareTheme, caption);
}

static void part38(void) {
    SIZE(BareWindowOptions);
    OFFSET(BareWindowOptions, width);
    OFFSET(BareWindowOptions, height);
    OFFSET(BareWindowOptions, title);
    OFFSET(BareWindowOptions, transparent);
    OFFSET(BareWindowOptions, frameless);
    OFFSET(BareWindowOptions, min_width);
    OFFSET(BareWindowOptions, min_height);
    OFFSET(BareWindowOptions, maximized);
    OFFSET(BareWindowOptions, zoom);
    OFFSET(BareWindowOptions, parent);
    OFFSET(BareWindowOptions, no_snapshot);
    OFFSET(BareWindowOptions, topmost);
    OFFSET(BareWindowOptions, no_focus);
    OFFSET(BareWindowOptions, no_taskbar);
    OFFSET(BareWindowOptions, click_through);
    OFFSET(BareWindowOptions, hidden);
    OFFSET(BareWindowOptions, square);
    OFFSET(BareWindowOptions, fixed);
    OFFSET(BareWindowOptions, monitor);
    OFFSET(BareWindowOptions, anchor);
    OFFSET(BareWindowOptions, x);
    OFFSET(BareWindowOptions, y);
    OFFSET(BareWindowOptions, over_taskbar);
    OFFSET(BareWindowOptions, desktop_glass);
    OFFSET(BareWindowOptions, prepared);
}

static void part39(void) {
    SIZE(BareBlurBox);
    OFFSET(BareBlurBox, rect);
    OFFSET(BareBlurBox, radius);
    OFFSET(BareBlurBox, opacity);
    OFFSET(BareBlurBox, id);
}

static void part40(void) {
    SIZE(BareMonitor);
    OFFSET(BareMonitor, id);
    OFFSET(BareMonitor, area);
    OFFSET(BareMonitor, work);
    OFFSET(BareMonitor, scale);
    OFFSET(BareMonitor, refresh);
    OFFSET(BareMonitor, primary);
}

static void part41(void) {
    SIZE(BareVideoOptions);
    OFFSET(BareVideoOptions, width);
    OFFSET(BareVideoOptions, height);
}

static void part42(void) {
    SIZE(BareVideoInfo);
    OFFSET(BareVideoInfo, ready);
    OFFSET(BareVideoInfo, failed);
    OFFSET(BareVideoInfo, duration);
    OFFSET(BareVideoInfo, width);
    OFFSET(BareVideoInfo, height);
    OFFSET(BareVideoInfo, fps);
}

static void part43(void) {
    VALUE("BARE_COLUMN", BARE_COLUMN);
    VALUE("BARE_ROW", BARE_ROW);
    VALUE("BARE_STACK", BARE_STACK);
}

static void part44(void) {
    VALUE("BARE_ALIGN_DEFAULT", BARE_ALIGN_DEFAULT);
    VALUE("BARE_START", BARE_START);
    VALUE("BARE_CENTER", BARE_CENTER);
    VALUE("BARE_END", BARE_END);
    VALUE("BARE_STRETCH", BARE_STRETCH);
    VALUE("BARE_SPACE_BETWEEN", BARE_SPACE_BETWEEN);
    VALUE("BARE_SPACE_AROUND", BARE_SPACE_AROUND);
    VALUE("BARE_SPACE_EVENLY", BARE_SPACE_EVENLY);
}

static void part45(void) {
    VALUE("BARE_POSITION_FLOW", BARE_POSITION_FLOW);
    VALUE("BARE_ABSOLUTE", BARE_ABSOLUTE);
}

static void part46(void) {
    VALUE("BARE_TOP_LEFT", BARE_TOP_LEFT);
    VALUE("BARE_TOP", BARE_TOP);
    VALUE("BARE_TOP_RIGHT", BARE_TOP_RIGHT);
    VALUE("BARE_LEFT", BARE_LEFT);
    VALUE("BARE_MIDDLE", BARE_MIDDLE);
    VALUE("BARE_RIGHT", BARE_RIGHT);
    VALUE("BARE_BOTTOM_LEFT", BARE_BOTTOM_LEFT);
    VALUE("BARE_BOTTOM", BARE_BOTTOM);
    VALUE("BARE_BOTTOM_RIGHT", BARE_BOTTOM_RIGHT);
}

static void part47(void) {
    VALUE("BARE_SCROLL_NONE", BARE_SCROLL_NONE);
    VALUE("BARE_SCROLL_X", BARE_SCROLL_X);
    VALUE("BARE_SCROLL_Y", BARE_SCROLL_Y);
    VALUE("BARE_SCROLL_BOTH", BARE_SCROLL_BOTH);
}

static void part48(void) {
    VALUE("BARE_FIT_STRETCH", BARE_FIT_STRETCH);
    VALUE("BARE_FIT_COVER", BARE_FIT_COVER);
}

static void part49(void) {
    VALUE("BARE_CURSOR_DEFAULT", BARE_CURSOR_DEFAULT);
    VALUE("BARE_CURSOR_HAND", BARE_CURSOR_HAND);
    VALUE("BARE_CURSOR_TEXT", BARE_CURSOR_TEXT);
    VALUE("BARE_CURSOR_MOVE", BARE_CURSOR_MOVE);
    VALUE("BARE_CURSOR_RESIZE_EW", BARE_CURSOR_RESIZE_EW);
    VALUE("BARE_CURSOR_RESIZE_NS", BARE_CURSOR_RESIZE_NS);
    VALUE("BARE_CURSOR_NOT_ALLOWED", BARE_CURSOR_NOT_ALLOWED);
    VALUE("BARE_CURSOR_ARROW", BARE_CURSOR_ARROW);
    VALUE("BARE_CURSOR_CROSSHAIR", BARE_CURSOR_CROSSHAIR);
    VALUE("BARE_CURSOR_RESIZE_NWSE", BARE_CURSOR_RESIZE_NWSE);
    VALUE("BARE_CURSOR_RESIZE_NESW", BARE_CURSOR_RESIZE_NESW);
}

static void part50(void) {
    VALUE("BARE_ROLE_NONE", BARE_ROLE_NONE);
    VALUE("BARE_ROLE_BUTTON", BARE_ROLE_BUTTON);
    VALUE("BARE_ROLE_SPLIT_BUTTON", BARE_ROLE_SPLIT_BUTTON);
    VALUE("BARE_ROLE_LINK", BARE_ROLE_LINK);
    VALUE("BARE_ROLE_CHECKBOX", BARE_ROLE_CHECKBOX);
    VALUE("BARE_ROLE_RADIO", BARE_ROLE_RADIO);
    VALUE("BARE_ROLE_EDIT", BARE_ROLE_EDIT);
    VALUE("BARE_ROLE_COMBO_BOX", BARE_ROLE_COMBO_BOX);
    VALUE("BARE_ROLE_SLIDER", BARE_ROLE_SLIDER);
    VALUE("BARE_ROLE_PROGRESS", BARE_ROLE_PROGRESS);
    VALUE("BARE_ROLE_TEXT", BARE_ROLE_TEXT);
    VALUE("BARE_ROLE_IMAGE", BARE_ROLE_IMAGE);
    VALUE("BARE_ROLE_LIST", BARE_ROLE_LIST);
    VALUE("BARE_ROLE_LIST_ITEM", BARE_ROLE_LIST_ITEM);
    VALUE("BARE_ROLE_TABLE", BARE_ROLE_TABLE);
    VALUE("BARE_ROLE_ROW", BARE_ROLE_ROW);
    VALUE("BARE_ROLE_HEADER", BARE_ROLE_HEADER);
    VALUE("BARE_ROLE_HEADER_ITEM", BARE_ROLE_HEADER_ITEM);
    VALUE("BARE_ROLE_TREE", BARE_ROLE_TREE);
    VALUE("BARE_ROLE_TREE_ITEM", BARE_ROLE_TREE_ITEM);
    VALUE("BARE_ROLE_TAB_LIST", BARE_ROLE_TAB_LIST);
    VALUE("BARE_ROLE_TAB", BARE_ROLE_TAB);
    VALUE("BARE_ROLE_MENU_BAR", BARE_ROLE_MENU_BAR);
    VALUE("BARE_ROLE_MENU", BARE_ROLE_MENU);
    VALUE("BARE_ROLE_MENU_ITEM", BARE_ROLE_MENU_ITEM);
    VALUE("BARE_ROLE_TOOLBAR", BARE_ROLE_TOOLBAR);
    VALUE("BARE_ROLE_STATUS_BAR", BARE_ROLE_STATUS_BAR);
    VALUE("BARE_ROLE_TOOLTIP", BARE_ROLE_TOOLTIP);
    VALUE("BARE_ROLE_GROUP", BARE_ROLE_GROUP);
    VALUE("BARE_ROLE_PANE", BARE_ROLE_PANE);
    VALUE("BARE_ROLE_DIALOG", BARE_ROLE_DIALOG);
    VALUE("BARE_ROLE_SEPARATOR", BARE_ROLE_SEPARATOR);
    VALUE("BARE_ROLE_CELL", BARE_ROLE_CELL);
    VALUE("BARE_ROLE_COUNT", BARE_ROLE_COUNT);
}

static void part51(void) {
    VALUE("BARE_EXPAND_NONE", BARE_EXPAND_NONE);
    VALUE("BARE_COLLAPSED", BARE_COLLAPSED);
    VALUE("BARE_EXPANDED", BARE_EXPANDED);
}

static void part52(void) {
    VALUE("BARE_ANIM_NONE", BARE_ANIM_NONE);
    VALUE("BARE_ANIM_EASE", BARE_ANIM_EASE);
    VALUE("BARE_ANIM_SPRING", BARE_ANIM_SPRING);
}

static void part53(void) {
    VALUE("BARE_REGULAR", BARE_REGULAR);
    VALUE("BARE_MEDIUM", BARE_MEDIUM);
    VALUE("BARE_SEMIBOLD", BARE_SEMIBOLD);
    VALUE("BARE_BOLD", BARE_BOLD);
}

static void part54(void) {
    VALUE("BARE_RGBA8", BARE_RGBA8);
    VALUE("BARE_RGBA16F", BARE_RGBA16F);
    VALUE("BARE_RG16F", BARE_RG16F);
    VALUE("BARE_R16F", BARE_R16F);
    VALUE("BARE_RGBA32F", BARE_RGBA32F);
    VALUE("BARE_DEPTH", BARE_DEPTH);
}

static void part55(void) {
    VALUE("BARE_BLEND_NONE", BARE_BLEND_NONE);
    VALUE("BARE_BLEND_ADD", BARE_BLEND_ADD);
    VALUE("BARE_BLEND_OVER", BARE_BLEND_OVER);
    VALUE("BARE_BLEND_ALPHA", BARE_BLEND_ALPHA);
}

static void part56(void) {
    VALUE("BARE_DEPTH_LESS", BARE_DEPTH_LESS);
    VALUE("BARE_DEPTH_LESS_EQUAL", BARE_DEPTH_LESS_EQUAL);
    VALUE("BARE_DEPTH_GREATER", BARE_DEPTH_GREATER);
    VALUE("BARE_DEPTH_GREATER_EQUAL", BARE_DEPTH_GREATER_EQUAL);
    VALUE("BARE_DEPTH_EQUAL", BARE_DEPTH_EQUAL);
    VALUE("BARE_DEPTH_ALWAYS", BARE_DEPTH_ALWAYS);
}

static void part57(void) {
    VALUE("BARE_DENOISE_RESULT", BARE_DENOISE_RESULT);
    VALUE("BARE_DENOISE_NOISY", BARE_DENOISE_NOISY);
    VALUE("BARE_DENOISE_HISTORY", BARE_DENOISE_HISTORY);
    VALUE("BARE_DENOISE_VARIANCE", BARE_DENOISE_VARIANCE);
    VALUE("BARE_DENOISE_HIT_DISTANCE", BARE_DENOISE_HIT_DISTANCE);
    VALUE("BARE_DENOISE_MOTION", BARE_DENOISE_MOTION);
    VALUE("BARE_DENOISE_SPECULAR", BARE_DENOISE_SPECULAR);
}

static void part58(void) {
    VALUE("BARE_TRANSFORM_NONE", BARE_TRANSFORM_NONE);
    VALUE("BARE_UPPERCASE", BARE_UPPERCASE);
    VALUE("BARE_LOWERCASE", BARE_LOWERCASE);
}

static void part59(void) {
    VALUE("BARE_GLASS_CLEAR", BARE_GLASS_CLEAR);
    VALUE("BARE_GLASS_FROST", BARE_GLASS_FROST);
    VALUE("BARE_GLASS_LENS", BARE_GLASS_LENS);
    VALUE("BARE_GLASS_DOCK", BARE_GLASS_DOCK);
    VALUE("BARE_GLASS_DROP", BARE_GLASS_DROP);
}

static void part60(void) {
    VALUE("BARE_EDIT_NONE", BARE_EDIT_NONE);
    VALUE("BARE_EDIT_LEFT", BARE_EDIT_LEFT);
    VALUE("BARE_EDIT_RIGHT", BARE_EDIT_RIGHT);
    VALUE("BARE_EDIT_WORD_LEFT", BARE_EDIT_WORD_LEFT);
    VALUE("BARE_EDIT_WORD_RIGHT", BARE_EDIT_WORD_RIGHT);
    VALUE("BARE_EDIT_LINE_START", BARE_EDIT_LINE_START);
    VALUE("BARE_EDIT_LINE_END", BARE_EDIT_LINE_END);
    VALUE("BARE_EDIT_UP", BARE_EDIT_UP);
    VALUE("BARE_EDIT_DOWN", BARE_EDIT_DOWN);
    VALUE("BARE_EDIT_PAGE_UP", BARE_EDIT_PAGE_UP);
    VALUE("BARE_EDIT_PAGE_DOWN", BARE_EDIT_PAGE_DOWN);
    VALUE("BARE_EDIT_TEXT_START", BARE_EDIT_TEXT_START);
    VALUE("BARE_EDIT_TEXT_END", BARE_EDIT_TEXT_END);
    VALUE("BARE_EDIT_SELECT_ALL", BARE_EDIT_SELECT_ALL);
    VALUE("BARE_EDIT_BACKSPACE", BARE_EDIT_BACKSPACE);
    VALUE("BARE_EDIT_DELETE", BARE_EDIT_DELETE);
    VALUE("BARE_EDIT_DELETE_WORD_LEFT", BARE_EDIT_DELETE_WORD_LEFT);
    VALUE("BARE_EDIT_DELETE_WORD_RIGHT", BARE_EDIT_DELETE_WORD_RIGHT);
    VALUE("BARE_EDIT_DELETE_LINE_LEFT", BARE_EDIT_DELETE_LINE_LEFT);
    VALUE("BARE_EDIT_CUT", BARE_EDIT_CUT);
    VALUE("BARE_EDIT_COPY", BARE_EDIT_COPY);
    VALUE("BARE_EDIT_PASTE", BARE_EDIT_PASTE);
    VALUE("BARE_EDIT_UNDO", BARE_EDIT_UNDO);
    VALUE("BARE_EDIT_REDO", BARE_EDIT_REDO);
    VALUE("BARE_EDIT_ENTER", BARE_EDIT_ENTER);
    VALUE("BARE_EDIT_NEWLINE", BARE_EDIT_NEWLINE);
    VALUE("BARE_EDIT_TAB", BARE_EDIT_TAB);
    VALUE("BARE_EDIT_BLUR", BARE_EDIT_BLUR);
    VALUE("BARE_EDIT_OVERWRITE", BARE_EDIT_OVERWRITE);
    VALUE("BARE_EDIT_FIND", BARE_EDIT_FIND);
    VALUE("BARE_EDIT_REPLACE", BARE_EDIT_REPLACE);
    VALUE("BARE_EDIT_FIND_NEXT", BARE_EDIT_FIND_NEXT);
    VALUE("BARE_EDIT_FIND_PREV", BARE_EDIT_FIND_PREV);
    VALUE("BARE_EDIT_GOTO_LINE", BARE_EDIT_GOTO_LINE);
    VALUE("BARE_EDIT_SELECT_NEXT_MATCH", BARE_EDIT_SELECT_NEXT_MATCH);
    VALUE("BARE_EDIT_SELECT_ALL_MATCHES", BARE_EDIT_SELECT_ALL_MATCHES);
    VALUE("BARE_EDIT_ADD_CARET_UP", BARE_EDIT_ADD_CARET_UP);
    VALUE("BARE_EDIT_ADD_CARET_DOWN", BARE_EDIT_ADD_CARET_DOWN);
    VALUE("BARE_EDIT_MOVE_LINE_UP", BARE_EDIT_MOVE_LINE_UP);
    VALUE("BARE_EDIT_MOVE_LINE_DOWN", BARE_EDIT_MOVE_LINE_DOWN);
    VALUE("BARE_EDIT_COPY_LINE_UP", BARE_EDIT_COPY_LINE_UP);
    VALUE("BARE_EDIT_COPY_LINE_DOWN", BARE_EDIT_COPY_LINE_DOWN);
    VALUE("BARE_EDIT_DELETE_LINE", BARE_EDIT_DELETE_LINE);
    VALUE("BARE_EDIT_LINE_BELOW", BARE_EDIT_LINE_BELOW);
    VALUE("BARE_EDIT_LINE_ABOVE", BARE_EDIT_LINE_ABOVE);
    VALUE("BARE_EDIT_SELECT_LINE", BARE_EDIT_SELECT_LINE);
    VALUE("BARE_EDIT_INDENT", BARE_EDIT_INDENT);
    VALUE("BARE_EDIT_OUTDENT", BARE_EDIT_OUTDENT);
    VALUE("BARE_EDIT_COMMENT", BARE_EDIT_COMMENT);
    VALUE("BARE_EDIT_ACTION_COUNT_", BARE_EDIT_ACTION_COUNT_);
}

static void part61(void) {
    VALUE("BARE_MOD_SHIFT", BARE_MOD_SHIFT);
    VALUE("BARE_MOD_CTRL", BARE_MOD_CTRL);
    VALUE("BARE_MOD_ALT", BARE_MOD_ALT);
    VALUE("BARE_MOD_SUPER", BARE_MOD_SUPER);
    VALUE("BARE_MOD_SHORTCUT", BARE_MOD_SHORTCUT);
}

static void part62(void) {
    VALUE("BARE_FIND_CASE", BARE_FIND_CASE);
    VALUE("BARE_FIND_WORD", BARE_FIND_WORD);
    VALUE("BARE_FIND_REGEX", BARE_FIND_REGEX);
    VALUE("BARE_FIND_REPLACING", BARE_FIND_REPLACING);
}

static void part63(void) {
    VALUE("BARE_EDITOR_BAR_NONE", BARE_EDITOR_BAR_NONE);
    VALUE("BARE_EDITOR_BAR_FIND", BARE_EDITOR_BAR_FIND);
    VALUE("BARE_EDITOR_BAR_REPLACE", BARE_EDITOR_BAR_REPLACE);
    VALUE("BARE_EDITOR_BAR_GOTO", BARE_EDITOR_BAR_GOTO);
}

static void part64(void) {
    VALUE("BARE_BACKDROP_RESTING", BARE_BACKDROP_RESTING);
    VALUE("BARE_BACKDROP_LIVE", BARE_BACKDROP_LIVE);
    VALUE("BARE_BACKDROP_OFF", BARE_BACKDROP_OFF);
}

static void part65(void) {
    VALUE("BARE_FILE_OPEN", BARE_FILE_OPEN);
    VALUE("BARE_FILE_SAVE", BARE_FILE_SAVE);
    VALUE("BARE_FILE_FOLDER", BARE_FILE_FOLDER);
}

static void part66(void) {
    VALUE("BARE_KEY_NONE", BARE_KEY_NONE);
    VALUE("BARE_KEY_ESCAPE", BARE_KEY_ESCAPE);
    VALUE("BARE_KEY_ENTER", BARE_KEY_ENTER);
    VALUE("BARE_KEY_SPACE", BARE_KEY_SPACE);
    VALUE("BARE_KEY_TAB", BARE_KEY_TAB);
    VALUE("BARE_KEY_BACKSPACE", BARE_KEY_BACKSPACE);
    VALUE("BARE_KEY_DELETE", BARE_KEY_DELETE);
    VALUE("BARE_KEY_INSERT", BARE_KEY_INSERT);
    VALUE("BARE_KEY_HOME", BARE_KEY_HOME);
    VALUE("BARE_KEY_END", BARE_KEY_END);
    VALUE("BARE_KEY_PAGE_UP", BARE_KEY_PAGE_UP);
    VALUE("BARE_KEY_PAGE_DOWN", BARE_KEY_PAGE_DOWN);
    VALUE("BARE_KEY_LEFT", BARE_KEY_LEFT);
    VALUE("BARE_KEY_RIGHT", BARE_KEY_RIGHT);
    VALUE("BARE_KEY_UP", BARE_KEY_UP);
    VALUE("BARE_KEY_DOWN", BARE_KEY_DOWN);
    VALUE("BARE_KEY_SHIFT", BARE_KEY_SHIFT);
    VALUE("BARE_KEY_CTRL", BARE_KEY_CTRL);
    VALUE("BARE_KEY_ALT", BARE_KEY_ALT);
    VALUE("BARE_KEY_SUPER", BARE_KEY_SUPER);
    VALUE("BARE_KEY_A", BARE_KEY_A);
    VALUE("BARE_KEY_B", BARE_KEY_B);
    VALUE("BARE_KEY_C", BARE_KEY_C);
    VALUE("BARE_KEY_D", BARE_KEY_D);
    VALUE("BARE_KEY_E", BARE_KEY_E);
    VALUE("BARE_KEY_F", BARE_KEY_F);
    VALUE("BARE_KEY_G", BARE_KEY_G);
    VALUE("BARE_KEY_H", BARE_KEY_H);
    VALUE("BARE_KEY_I", BARE_KEY_I);
    VALUE("BARE_KEY_J", BARE_KEY_J);
    VALUE("BARE_KEY_K", BARE_KEY_K);
    VALUE("BARE_KEY_L", BARE_KEY_L);
    VALUE("BARE_KEY_M", BARE_KEY_M);
    VALUE("BARE_KEY_N", BARE_KEY_N);
    VALUE("BARE_KEY_O", BARE_KEY_O);
    VALUE("BARE_KEY_P", BARE_KEY_P);
    VALUE("BARE_KEY_Q", BARE_KEY_Q);
    VALUE("BARE_KEY_R", BARE_KEY_R);
    VALUE("BARE_KEY_S", BARE_KEY_S);
    VALUE("BARE_KEY_T", BARE_KEY_T);
    VALUE("BARE_KEY_U", BARE_KEY_U);
    VALUE("BARE_KEY_V", BARE_KEY_V);
    VALUE("BARE_KEY_W", BARE_KEY_W);
    VALUE("BARE_KEY_X", BARE_KEY_X);
    VALUE("BARE_KEY_Y", BARE_KEY_Y);
    VALUE("BARE_KEY_Z", BARE_KEY_Z);
    VALUE("BARE_KEY_0", BARE_KEY_0);
    VALUE("BARE_KEY_1", BARE_KEY_1);
    VALUE("BARE_KEY_2", BARE_KEY_2);
    VALUE("BARE_KEY_3", BARE_KEY_3);
    VALUE("BARE_KEY_4", BARE_KEY_4);
    VALUE("BARE_KEY_5", BARE_KEY_5);
    VALUE("BARE_KEY_6", BARE_KEY_6);
    VALUE("BARE_KEY_7", BARE_KEY_7);
    VALUE("BARE_KEY_8", BARE_KEY_8);
    VALUE("BARE_KEY_9", BARE_KEY_9);
    VALUE("BARE_KEY_F1", BARE_KEY_F1);
    VALUE("BARE_KEY_F2", BARE_KEY_F2);
    VALUE("BARE_KEY_F3", BARE_KEY_F3);
    VALUE("BARE_KEY_F4", BARE_KEY_F4);
    VALUE("BARE_KEY_F5", BARE_KEY_F5);
    VALUE("BARE_KEY_F6", BARE_KEY_F6);
    VALUE("BARE_KEY_F7", BARE_KEY_F7);
    VALUE("BARE_KEY_F8", BARE_KEY_F8);
    VALUE("BARE_KEY_F9", BARE_KEY_F9);
    VALUE("BARE_KEY_F10", BARE_KEY_F10);
    VALUE("BARE_KEY_F11", BARE_KEY_F11);
    VALUE("BARE_KEY_F12", BARE_KEY_F12);
    VALUE("BARE_KEY_MINUS", BARE_KEY_MINUS);
    VALUE("BARE_KEY_EQUALS", BARE_KEY_EQUALS);
    VALUE("BARE_KEY_COMMA", BARE_KEY_COMMA);
    VALUE("BARE_KEY_PERIOD", BARE_KEY_PERIOD);
    VALUE("BARE_KEY_SLASH", BARE_KEY_SLASH);
    VALUE("BARE_KEY_SEMICOLON", BARE_KEY_SEMICOLON);
    VALUE("BARE_KEY_APOSTROPHE", BARE_KEY_APOSTROPHE);
    VALUE("BARE_KEY_BACKSLASH", BARE_KEY_BACKSLASH);
    VALUE("BARE_KEY_LEFT_BRACKET", BARE_KEY_LEFT_BRACKET);
    VALUE("BARE_KEY_RIGHT_BRACKET", BARE_KEY_RIGHT_BRACKET);
    VALUE("BARE_KEY_GRAVE", BARE_KEY_GRAVE);
    VALUE("BARE_KEY_COUNT_", BARE_KEY_COUNT_);
    VALUE("BARE_KEY_SHORTCUT", BARE_KEY_SHORTCUT);
}

static void part67(void) {
    BareColor c = BARE_WHITE;
    VALUE("BARE_WHITE.r", c.r);
    VALUE("BARE_WHITE.g", c.g);
    VALUE("BARE_WHITE.b", c.b);
    VALUE("BARE_WHITE.a", c.a);
}

static void part68(void) {
    BareColor c = BARE_BLACK;
    VALUE("BARE_BLACK.r", c.r);
    VALUE("BARE_BLACK.g", c.g);
    VALUE("BARE_BLACK.b", c.b);
    VALUE("BARE_BLACK.a", c.a);
}

static void part69(void) {
    BareColor c = BARE_CLEAR;
    VALUE("BARE_CLEAR.r", c.r);
    VALUE("BARE_CLEAR.g", c.g);
    VALUE("BARE_CLEAR.b", c.b);
    VALUE("BARE_CLEAR.a", c.a);
}

static void part70(void) {
    VALUE("BARE_ZERO", BARE_ZERO);
}

static void part71(void) {
    VALUE("BARE_FIT", BARE_FIT);
}

static void part72(void) {
    VALUE("BARE_GROW", BARE_GROW);
}

static void part73(void) {
    BareShadow c = BARE_SHADOW_SOFT;
    VALUE("BARE_SHADOW_SOFT.x", c.x);
    VALUE("BARE_SHADOW_SOFT.y", c.y);
    VALUE("BARE_SHADOW_SOFT.blur", c.blur);
    VALUE("BARE_SHADOW_SOFT.spread", c.spread);
    VALUE("BARE_SHADOW_SOFT.color.r", c.color.r);
    VALUE("BARE_SHADOW_SOFT.color.g", c.color.g);
    VALUE("BARE_SHADOW_SOFT.color.b", c.color.b);
    VALUE("BARE_SHADOW_SOFT.color.a", c.color.a);
}

static void part74(void) {
    BareShadow c = BARE_SHADOW_SMALL;
    VALUE("BARE_SHADOW_SMALL.x", c.x);
    VALUE("BARE_SHADOW_SMALL.y", c.y);
    VALUE("BARE_SHADOW_SMALL.blur", c.blur);
    VALUE("BARE_SHADOW_SMALL.spread", c.spread);
    VALUE("BARE_SHADOW_SMALL.color.r", c.color.r);
    VALUE("BARE_SHADOW_SMALL.color.g", c.color.g);
    VALUE("BARE_SHADOW_SMALL.color.b", c.color.b);
    VALUE("BARE_SHADOW_SMALL.color.a", c.color.a);
}

static void part75(void) {
    BareShadow c = BARE_SHADOW_LARGE;
    VALUE("BARE_SHADOW_LARGE.x", c.x);
    VALUE("BARE_SHADOW_LARGE.y", c.y);
    VALUE("BARE_SHADOW_LARGE.blur", c.blur);
    VALUE("BARE_SHADOW_LARGE.spread", c.spread);
    VALUE("BARE_SHADOW_LARGE.color.r", c.color.r);
    VALUE("BARE_SHADOW_LARGE.color.g", c.color.g);
    VALUE("BARE_SHADOW_LARGE.color.b", c.color.b);
    VALUE("BARE_SHADOW_LARGE.color.a", c.color.a);
}

static void part76(void) {
    BareGlass c = BARE_GLASS;
    VALUE("BARE_GLASS.refraction", c.refraction);
    VALUE("BARE_GLASS.depth", c.depth);
    VALUE("BARE_GLASS.blur", c.blur);
    VALUE("BARE_GLASS.dispersion", c.dispersion);
    VALUE("BARE_GLASS.shine", c.shine);
    VALUE("BARE_GLASS.merge", c.merge);
    VALUE("BARE_GLASS.zoom", c.zoom);
    VALUE("BARE_GLASS.light", c.light);
    VALUE("BARE_GLASS.fade", c.fade);
    VALUE("BARE_GLASS.tint.r", c.tint.r);
    VALUE("BARE_GLASS.tint.g", c.tint.g);
    VALUE("BARE_GLASS.tint.b", c.tint.b);
    VALUE("BARE_GLASS.tint.a", c.tint.a);
    VALUE("BARE_GLASS.level", c.level);
    VALUE("BARE_GLASS.slosh", c.slosh);
    VALUE("BARE_GLASS.ripple", c.ripple);
    VALUE("BARE_GLASS.liquid.r", c.liquid.r);
    VALUE("BARE_GLASS.liquid.g", c.liquid.g);
    VALUE("BARE_GLASS.liquid.b", c.liquid.b);
    VALUE("BARE_GLASS.liquid.a", c.liquid.a);
}

static void part77(void) {
    BareGlass c = BARE_GLASS_FROSTED;
    VALUE("BARE_GLASS_FROSTED.refraction", c.refraction);
    VALUE("BARE_GLASS_FROSTED.depth", c.depth);
    VALUE("BARE_GLASS_FROSTED.blur", c.blur);
    VALUE("BARE_GLASS_FROSTED.dispersion", c.dispersion);
    VALUE("BARE_GLASS_FROSTED.shine", c.shine);
    VALUE("BARE_GLASS_FROSTED.merge", c.merge);
    VALUE("BARE_GLASS_FROSTED.zoom", c.zoom);
    VALUE("BARE_GLASS_FROSTED.light", c.light);
    VALUE("BARE_GLASS_FROSTED.fade", c.fade);
    VALUE("BARE_GLASS_FROSTED.tint.r", c.tint.r);
    VALUE("BARE_GLASS_FROSTED.tint.g", c.tint.g);
    VALUE("BARE_GLASS_FROSTED.tint.b", c.tint.b);
    VALUE("BARE_GLASS_FROSTED.tint.a", c.tint.a);
    VALUE("BARE_GLASS_FROSTED.level", c.level);
    VALUE("BARE_GLASS_FROSTED.slosh", c.slosh);
    VALUE("BARE_GLASS_FROSTED.ripple", c.ripple);
    VALUE("BARE_GLASS_FROSTED.liquid.r", c.liquid.r);
    VALUE("BARE_GLASS_FROSTED.liquid.g", c.liquid.g);
    VALUE("BARE_GLASS_FROSTED.liquid.b", c.liquid.b);
    VALUE("BARE_GLASS_FROSTED.liquid.a", c.liquid.a);
}

static void part78(void) {
    float c[] = { BARE_LINEAR };
    VALUE("BARE_LINEAR[0]", c[0]);
    VALUE("BARE_LINEAR[1]", c[1]);
    VALUE("BARE_LINEAR[2]", c[2]);
    VALUE("BARE_LINEAR[3]", c[3]);
}

static void part79(void) {
    float c[] = { BARE_EASE_IN };
    VALUE("BARE_EASE_IN[0]", c[0]);
    VALUE("BARE_EASE_IN[1]", c[1]);
    VALUE("BARE_EASE_IN[2]", c[2]);
    VALUE("BARE_EASE_IN[3]", c[3]);
}

static void part80(void) {
    float c[] = { BARE_EASE_OUT };
    VALUE("BARE_EASE_OUT[0]", c[0]);
    VALUE("BARE_EASE_OUT[1]", c[1]);
    VALUE("BARE_EASE_OUT[2]", c[2]);
    VALUE("BARE_EASE_OUT[3]", c[3]);
}

static void part81(void) {
    float c[] = { BARE_EASE_IN_OUT };
    VALUE("BARE_EASE_IN_OUT[0]", c[0]);
    VALUE("BARE_EASE_IN_OUT[1]", c[1]);
    VALUE("BARE_EASE_IN_OUT[2]", c[2]);
    VALUE("BARE_EASE_IN_OUT[3]", c[3]);
}

static void part82(void) {
    BareAnim c = BARE_INSTANT;
    VALUE("BARE_INSTANT.kind", c.kind);
    VALUE("BARE_INSTANT.duration", c.duration);
    VALUE("BARE_INSTANT.bezier[0]", c.bezier[0]);
    VALUE("BARE_INSTANT.bezier[1]", c.bezier[1]);
    VALUE("BARE_INSTANT.bezier[2]", c.bezier[2]);
    VALUE("BARE_INSTANT.bezier[3]", c.bezier[3]);
    VALUE("BARE_INSTANT.response", c.response);
    VALUE("BARE_INSTANT.damping", c.damping);
}

static void part83(void) {
    BareAnim c = BARE_SPRING_SMOOTH;
    VALUE("BARE_SPRING_SMOOTH.kind", c.kind);
    VALUE("BARE_SPRING_SMOOTH.duration", c.duration);
    VALUE("BARE_SPRING_SMOOTH.bezier[0]", c.bezier[0]);
    VALUE("BARE_SPRING_SMOOTH.bezier[1]", c.bezier[1]);
    VALUE("BARE_SPRING_SMOOTH.bezier[2]", c.bezier[2]);
    VALUE("BARE_SPRING_SMOOTH.bezier[3]", c.bezier[3]);
    VALUE("BARE_SPRING_SMOOTH.response", c.response);
    VALUE("BARE_SPRING_SMOOTH.damping", c.damping);
}

static void part84(void) {
    BareAnim c = BARE_SPRING_SNAPPY;
    VALUE("BARE_SPRING_SNAPPY.kind", c.kind);
    VALUE("BARE_SPRING_SNAPPY.duration", c.duration);
    VALUE("BARE_SPRING_SNAPPY.bezier[0]", c.bezier[0]);
    VALUE("BARE_SPRING_SNAPPY.bezier[1]", c.bezier[1]);
    VALUE("BARE_SPRING_SNAPPY.bezier[2]", c.bezier[2]);
    VALUE("BARE_SPRING_SNAPPY.bezier[3]", c.bezier[3]);
    VALUE("BARE_SPRING_SNAPPY.response", c.response);
    VALUE("BARE_SPRING_SNAPPY.damping", c.damping);
}

static void part85(void) {
    BareAnim c = BARE_SPRING_BOUNCY;
    VALUE("BARE_SPRING_BOUNCY.kind", c.kind);
    VALUE("BARE_SPRING_BOUNCY.duration", c.duration);
    VALUE("BARE_SPRING_BOUNCY.bezier[0]", c.bezier[0]);
    VALUE("BARE_SPRING_BOUNCY.bezier[1]", c.bezier[1]);
    VALUE("BARE_SPRING_BOUNCY.bezier[2]", c.bezier[2]);
    VALUE("BARE_SPRING_BOUNCY.bezier[3]", c.bezier[3]);
    VALUE("BARE_SPRING_BOUNCY.response", c.response);
    VALUE("BARE_SPRING_BOUNCY.damping", c.damping);
}

static void part86(void) {
    VALUE("BARE_MONO", BARE_MONO);
}

static void part87(void) {
    VALUE("BARE_SANS", BARE_SANS);
}

static void part88(void) {
    VALUE("BARE_MAX_INPUTS", BARE_MAX_INPUTS);
}

static void part89(void) {
    VALUE("BARE_MAX_TARGETS", BARE_MAX_TARGETS);
}

static void part90(void) {
    VALUE("BARE_MAX_STORAGE", BARE_MAX_STORAGE);
}

int main(void) {
    part0();
    part1();
    part2();
    part3();
    part4();
    part5();
    part6();
    part7();
    part8();
    part9();
    part10();
    part11();
    part12();
    part13();
    part14();
    part15();
    part16();
    part17();
    part18();
    part19();
    part20();
    part21();
    part22();
    part23();
    part24();
    part25();
    part26();
    part27();
    part28();
    part29();
    part30();
    part31();
    part32();
    part33();
    part34();
    part35();
    part36();
    part37();
    part38();
    part39();
    part40();
    part41();
    part42();
    part43();
    part44();
    part45();
    part46();
    part47();
    part48();
    part49();
    part50();
    part51();
    part52();
    part53();
    part54();
    part55();
    part56();
    part57();
    part58();
    part59();
    part60();
    part61();
    part62();
    part63();
    part64();
    part65();
    part66();
    part67();
    part68();
    part69();
    part70();
    part71();
    part72();
    part73();
    part74();
    part75();
    part76();
    part77();
    part78();
    part79();
    part80();
    part81();
    part82();
    part83();
    part84();
    part85();
    part86();
    part87();
    part88();
    part89();
    part90();
    return 0;
}
