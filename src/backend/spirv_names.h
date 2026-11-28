/* spirv_names.h: names a SPIR-V module's bindings, for backends that bind by
 * name (Diligent). Plain C, no platform headers, so it is tested headlessly.
 *
 * Bare's shaders follow SDL3 GPU's binding rules (an input's binding is its
 * index) and come out of glslc / shadercross without debug names. Diligent
 * finds resources by name, so each binding gets one:
 *
 *   sampler2D at binding b     "bare_t<b>"  (fragment), "bare_vt<b>"  (vertex)
 *   the uniform block          "bare_ub"    (fragment), "bare_vub"    (vertex)
 *   an acceleration structure  "bare_scene" (fragment), "bare_vscene" (vertex)
 *   a storage buffer at b      "bare_sb<b>" (fragment), "bare_vsb<b>" (vertex)
 *
 * and in a compute shader (bare_compute; sets as SDL3 GPU has them):
 *
 *   sampler2D at binding b                 "bare_ct<b>"
 *   storage buffer at b, set 0 (read-only) "bare_csb<b>"
 *   storage image at b (set 1)             "bare_cimg<b>"
 *   storage buffer at b, set 1 (read-write) "bare_crw<b>"
 *   the uniform block                      "bare_cub"
 *
 * Any names those ids had are dropped. Names are per stage so a program's
 * vertex and fragment halves never collide. */
#ifndef BARE_SPIRV_NAMES_H
#define BARE_SPIRV_NAMES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A new copy of `code` (size bytes) with the names above, malloc'd; its size
 * in bytes in *out_size. NULL if the module isn't SPIR-V it understands. */
uint32_t *bare_spirv_name_bindings(const void *code, size_t size, size_t *out_size);

typedef enum BareSpirvKind {
    BARE_SPIRV_TEXTURE,   /* a sampler2D */
    BARE_SPIRV_BLOCK,     /* the uniform block (binding ignored) */
    BARE_SPIRV_SCENE,     /* the acceleration structure (binding ignored) */
    BARE_SPIRV_STORAGE,   /* a storage buffer (read-only in compute) */
    BARE_SPIRV_IMAGE,     /* a storage image (compute) */
    BARE_SPIRV_RW_STORAGE /* a read-write storage buffer (compute) */
} BareSpirvKind;

typedef enum BareSpirvStage { BARE_SPIRV_FRAGMENT = 0, BARE_SPIRV_VERTEX = 1, BARE_SPIRV_COMPUTE = 2 } BareSpirvStage;

/* The name a binding got in that stage (0 fragment, 1 vertex, as a bool did
 * before compute). Writes at most `cap` bytes, always terminated. */
void bare_spirv_binding_name(char *out, size_t cap, int stage, BareSpirvKind kind, int binding);

#endif
