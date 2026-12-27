/* id.c: FNV-1a hashing for element IDs (ARCHITECTURE §4). */
#include "internal.h"

#define FNV_PRIME 0x100000001b3ull

uint64_t bare__hash_bytes(uint64_t h, const void *data, size_t size) {
    const unsigned char *p = data;
    for (size_t i = 0; i < size; i++) {
        h ^= p[i];
        h *= FNV_PRIME;
    }
    return h;
}

uint64_t bare__hash_str(uint64_t h, const char *s) {
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= FNV_PRIME;
    }
    return h;
}

uint64_t bare__hash_u64(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v >> (i * 8)) & 0xff;
        h *= FNV_PRIME;
    }
    return h;
}

/* 0 is reserved for "automatic", so a hash that lands on 0 is nudged. */
static BareId nonzero(uint64_t h) { return h ? h : 1; }

BareId bare__id_of(const char *name, bool has_index, uint32_t index) {
    uint64_t h = bare__hash_str(BARE__FNV_OFFSET, name ? name : "");
    if (!has_index) return nonzero(h);
    h ^= 0xff;                       /* separates ("a", 1) from bare_id("a\x01") */
    h *= FNV_PRIME;
    return nonzero(bare__hash_u64(h, index));
}

/* While a test watches, the name is kept too: a hash can't be printed. */
static BareId named(BareId id, const char *name, bool has_index, uint32_t index) {
    BareContext *ctx = bare_ctx_current();   /* none before the first window */
    if (ctx && ctx->shared->id_names) bare__id_remember(ctx, id, name ? name : "", has_index, index);
    return id;
}

BareId bare_id(const char *name) { return named(bare__id_of(name, false, 0), name, false, 0); }

BareId bare_id_index(const char *name, uint32_t index) { return named(bare__id_of(name, true, index), name, true, index); }
