/* spirv_names.c: see spirv_names.h. SPIR-V is a stream of words; each
 * instruction's first word holds its length (high 16 bits) and opcode. */
#include "spirv_names.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    OP_SOURCE_CONTINUED = 2, OP_SOURCE = 3, OP_SOURCE_EXTENSION = 4, OP_NAME = 5, OP_MEMBER_NAME = 6,
    OP_STRING = 7, OP_EXTENSION = 10, OP_EXT_INST_IMPORT = 11, OP_MEMORY_MODEL = 14, OP_ENTRY_POINT = 15,
    OP_EXECUTION_MODE = 16, OP_CAPABILITY = 17, OP_TYPE_IMAGE = 25, OP_TYPE_SAMPLED_IMAGE = 27, OP_TYPE_STRUCT = 30,
    OP_TYPE_POINTER = 32, OP_VARIABLE = 59, OP_DECORATE = 71, OP_EXECUTION_MODE_ID = 331,
    OP_TYPE_ACCELERATION_STRUCTURE = 5341
};
enum { DECORATION_BUFFER_BLOCK = 3, DECORATION_BINDING = 33, DECORATION_SET = 34 };
enum { STORAGE_UNIFORM_CONSTANT = 0, STORAGE_UNIFORM = 2, STORAGE_BUFFER = 12 };
enum { KIND_STRUCT = 1, KIND_SAMPLED_IMAGE, KIND_ACCELERATION, KIND_STORAGE_IMAGE };
enum { MODEL_VERTEX = 0, MODEL_COMPUTE = 5 };

void bare_spirv_binding_name(char *out, size_t cap, int stage, BareSpirvKind kind, int binding) {
    if (!cap) return;
    const char *v = stage == BARE_SPIRV_VERTEX ? "v" : stage == BARE_SPIRV_COMPUTE ? "c" : "";
    switch (kind) {
    case BARE_SPIRV_BLOCK: snprintf(out, cap, "bare_%sub", v); break;
    case BARE_SPIRV_SCENE: snprintf(out, cap, "bare_%sscene", v); break;
    case BARE_SPIRV_STORAGE: snprintf(out, cap, "bare_%ssb%d", v, binding); break;
    case BARE_SPIRV_IMAGE: snprintf(out, cap, "bare_%simg%d", v, binding); break;
    case BARE_SPIRV_RW_STORAGE: snprintf(out, cap, "bare_%srw%d", v, binding); break;
    default: snprintf(out, cap, "bare_%st%d", v, binding); break;
    }
}

/* Instructions that come before OpName in a module's layout. */
static bool before_names(uint32_t op) {
    switch (op) {
    case OP_CAPABILITY: case OP_EXTENSION: case OP_EXT_INST_IMPORT: case OP_MEMORY_MODEL: case OP_ENTRY_POINT:
    case OP_EXECUTION_MODE: case OP_EXECUTION_MODE_ID: case OP_STRING: case OP_SOURCE_EXTENSION: case OP_SOURCE:
    case OP_SOURCE_CONTINUED: case OP_NAME: case OP_MEMBER_NAME:
        return true;
    default:
        return false;
    }
}

typedef struct Named { uint32_t id; char name[24]; } Named;

uint32_t *bare_spirv_name_bindings(const void *code, size_t size, size_t *out_size) {
    if (!code || size < 20 || size % 4) return NULL;
    size_t n = size / 4;
    const uint32_t *w = code;   /* callers' blobs are byte arrays: copy to be sure of alignment */
    uint32_t *in = malloc(size);
    if (!in) return NULL;
    memcpy(in, code, size);
    w = in;
    if (w[0] != 0x07230203u || w[3] == 0 || w[3] > (1u << 22)) { free(in); return NULL; }
    uint32_t bound = w[3];

    /* Per id: its binding (-1 none), and for types and variables what they are. */
    int32_t  *binding = malloc(bound * sizeof *binding);
    uint32_t *set = calloc(bound, sizeof *set);               /* descriptor set per id */
    uint32_t *pointee = calloc(bound, sizeof *pointee);       /* OpTypePointer: the type it points to */
    uint8_t  *kind = calloc(bound, 1);                        /* KIND_* */
    uint8_t  *buffer_block = calloc(bound, 1);                /* SPIR-V 1.0's storage buffers: Uniform + BufferBlock */
    Named    *names = calloc(bound, sizeof *names);
    int       count = 0;
    int       stage = BARE_SPIRV_FRAGMENT;
    bool      ok = binding && set && pointee && kind && buffer_block && names;
    if (ok) for (uint32_t i = 0; i < bound; i++) binding[i] = -1;

    size_t insert = 0;   /* where the new OpNames go: after the module's own names */
    for (size_t i = 5; ok && i < n;) {
        uint32_t len = w[i] >> 16, op = w[i] & 0xffffu;
        if (len == 0 || i + len > n) { ok = false; break; }
        if (!insert && !before_names(op)) insert = i;
        if (op == OP_ENTRY_POINT && len >= 2)
            stage = w[i + 1] == MODEL_VERTEX ? BARE_SPIRV_VERTEX : w[i + 1] == MODEL_COMPUTE ? BARE_SPIRV_COMPUTE
                                                                                         : BARE_SPIRV_FRAGMENT;
        else if (op == OP_DECORATE && len >= 4 && w[i + 2] == DECORATION_SET && w[i + 1] < bound)
            set[w[i + 1]] = w[i + 3];
        else if (op == OP_DECORATE && len >= 3 && w[i + 2] == DECORATION_BUFFER_BLOCK && w[i + 1] < bound)
            buffer_block[w[i + 1]] = 1;
        else if (op == OP_DECORATE && len >= 4 && w[i + 2] == DECORATION_BINDING && w[i + 1] < bound)
            binding[w[i + 1]] = (int32_t)w[i + 3];
        else if (op == OP_TYPE_STRUCT && len >= 2 && w[i + 1] < bound) kind[w[i + 1]] = KIND_STRUCT;
        else if (op == OP_TYPE_SAMPLED_IMAGE && len >= 3 && w[i + 1] < bound) kind[w[i + 1]] = KIND_SAMPLED_IMAGE;
        else if (op == OP_TYPE_IMAGE && len >= 9 && w[i + 1] < bound && w[i + 7] == 2)   /* Sampled = 2: storage */
            kind[w[i + 1]] = KIND_STORAGE_IMAGE;
        else if (op == OP_TYPE_ACCELERATION_STRUCTURE && len >= 2 && w[i + 1] < bound)
            kind[w[i + 1]] = KIND_ACCELERATION;
        else if (op == OP_TYPE_POINTER && len >= 4 && w[i + 1] < bound) pointee[w[i + 1]] = w[i + 3];
        else if (op == OP_VARIABLE && len >= 4 && w[i + 1] < bound && w[i + 2] < bound && count + 2 <= (int)bound) {
            uint32_t type = w[i + 1], id = w[i + 2], storage = w[i + 3];
            uint32_t target = pointee[type] < bound ? pointee[type] : 0;
            bool block = kind[target] == KIND_STRUCT && (storage == STORAGE_UNIFORM || storage == STORAGE_BUFFER);
            if (binding[id] >= 0 && block) {
                /* SPIRV-Cross names a block after its type: name both */
                bool storage_buffer = storage == STORAGE_BUFFER || buffer_block[target];
                BareSpirvKind k = storage_buffer ? BARE_SPIRV_STORAGE : BARE_SPIRV_BLOCK;
                if (k == BARE_SPIRV_STORAGE && stage == BARE_SPIRV_COMPUTE && set[id] == 1) k = BARE_SPIRV_RW_STORAGE;
                bare_spirv_binding_name(names[count].name, sizeof names[count].name, stage, k, binding[id]);
                names[count++].id = id;
                names[count] = names[count - 1];
                names[count++].id = target;
            } else if (binding[id] >= 0 && storage == STORAGE_UNIFORM_CONSTANT && kind[target] == KIND_SAMPLED_IMAGE) {
                bare_spirv_binding_name(names[count].name, sizeof names[count].name, stage, BARE_SPIRV_TEXTURE,
                                        binding[id]);
                names[count++].id = id;
            } else if (binding[id] >= 0 && storage == STORAGE_UNIFORM_CONSTANT && kind[target] == KIND_STORAGE_IMAGE) {
                bare_spirv_binding_name(names[count].name, sizeof names[count].name, stage, BARE_SPIRV_IMAGE,
                                        binding[id]);
                names[count++].id = id;
            } else if (binding[id] >= 0 && storage == STORAGE_UNIFORM_CONSTANT && kind[target] == KIND_ACCELERATION) {
                bare_spirv_binding_name(names[count].name, sizeof names[count].name, stage, BARE_SPIRV_SCENE, 0);
                names[count++].id = id;
            }
        }
        i += len;
    }
    /* The entry point comes first, so `stage` was known when names were made. */
    uint32_t *out = NULL;
    if (ok && insert) {
        size_t extra = 0;
        for (int k = 0; k < count; k++) extra += 2 + (strlen(names[k].name) + 4) / 4;
        out = malloc((n + extra) * 4);
    }
    if (out) {
        size_t o = 0;
        for (size_t i = 0; i < n;) {
            if (i == insert) {
                for (int k = 0; k < count; k++) {
                    size_t chars = strlen(names[k].name), words = (chars + 4) / 4;
                    out[o++] = (uint32_t)((2 + words) << 16) | OP_NAME;
                    out[o++] = names[k].id;
                    memset(&out[o], 0, words * 4);
                    memcpy(&out[o], names[k].name, chars);
                    o += words;
                }
            }
            uint32_t len = i < 5 ? 1 : w[i] >> 16, op = i < 5 ? 0 : w[i] & 0xffffu;
            bool drop = false;
            if (op == OP_NAME && len >= 2)   /* the old name of an id renamed here */
                for (int k = 0; k < count && !drop; k++) drop = names[k].id == w[i + 1];
            if (!drop) {
                memcpy(&out[o], &w[i], len * 4);
                o += len;
            }
            i += len;
        }
        *out_size = o * 4;
    }
    free(binding);
    free(set);
    free(buffer_block);
    free(pointee);
    free(kind);
    free(names);
    free(in);
    return out;
}
