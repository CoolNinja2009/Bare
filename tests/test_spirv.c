/* test_spirv.c: naming SPIR-V bindings for backends that bind by name (Diligent),
 * on the shader blobs Bare ships. */
#include "bare_test.h"
#include "backend/spirv_names.h"
#include "bare_shaders.h"
#include "probe_shaders.h"
#include <stdlib.h>
#include <string.h>

/* Whether the module is well formed (lengths add up) and names `id`-less `name` somewhere. */
static int count_name(const uint32_t *w, size_t bytes, const char *name, int *ok) {
    size_t n = bytes / 4;
    int found = 0;
    *ok = n > 5 && w[0] == 0x07230203u;
    for (size_t i = 5; *ok && i < n;) {
        uint32_t len = w[i] >> 16, op = w[i] & 0xffffu;
        if (!len || i + len > n) { *ok = 0; break; }
        if (op == 5 && len >= 3 && !strcmp((const char *)&w[i + 2], name)) found++;
        i += len;
    }
    return found;
}

TEST(names_the_box_shader) {
    size_t size = 0;
    uint32_t *f = bare_spirv_name_bindings(bare_frag_spirv, sizeof bare_frag_spirv, &size);
    CHECK(f != NULL);
    int ok = 0;
    CHECK(count_name(f, size, "bare_t0", &ok) == 1);
    CHECK(ok);
    CHECK(count_name(f, size, "bare_ub", &ok) == 0);
    free(f);
    uint32_t *v = bare_spirv_name_bindings(bare_vert_spirv, sizeof bare_vert_spirv, &size);
    CHECK(v != NULL);
    CHECK(count_name(v, size, "bare_vub", &ok) == 2);   /* the block's variable and its type */
    CHECK(ok);
    CHECK(count_name(v, size, "bare_t0", &ok) == 0);
    free(v);
}

TEST(names_glass_uniforms_and_backdrop) {
    size_t size = 0;
    uint32_t *f = bare_spirv_name_bindings(glass_frag_spirv, sizeof glass_frag_spirv, &size);
    CHECK(f != NULL);
    int ok = 0;
    CHECK(count_name(f, size, "bare_ub", &ok) == 2);
    CHECK(count_name(f, size, "bare_t0", &ok) == 1);
    CHECK(ok);
    free(f);
}

TEST(renaming_twice_keeps_one_name) {
    size_t a = 0, b = 0;
    uint32_t *once = bare_spirv_name_bindings(glass_frag_spirv, sizeof glass_frag_spirv, &a);
    CHECK(once != NULL);
    uint32_t *twice = bare_spirv_name_bindings(once, a, &b);
    CHECK(twice != NULL);
    int ok = 0;
    CHECK(a == b);
    CHECK(count_name(twice, b, "bare_t0", &ok) == 1);
    CHECK(ok);
    free(once);
    free(twice);
}

TEST(rejects_what_isnt_spirv) {
    size_t size = 0;
    unsigned char junk[64] = { 1, 2, 3 };
    CHECK(bare_spirv_name_bindings(junk, sizeof junk, &size) == NULL);
    CHECK(bare_spirv_name_bindings(bare_frag_spirv, 7, &size) == NULL);
    CHECK(bare_spirv_name_bindings(NULL, 0, &size) == NULL);
    unsigned char cut[sizeof bare_frag_spirv / 2 & ~3u];
    memcpy(cut, bare_frag_spirv, sizeof cut);   /* an instruction runs past the end */
    CHECK(bare_spirv_name_bindings(cut, sizeof cut, &size) == NULL);
}

TEST(names_a_ray_query_shader) {
    CHECK(rt_probe_shader.spirv != NULL);
    CHECK(rt_probe_shader.dxil == NULL && rt_probe_shader.msl == NULL);   /* Vulkan only */
    CHECK(rt_probe_shader.samplers == 1 && rt_probe_shader.uniform_buffers == 1);
    size_t size = 0;
    uint32_t *f = bare_spirv_name_bindings(rt_probe_shader.spirv, rt_probe_shader.spirv_size, &size);
    CHECK(f != NULL);
    int ok = 0;
    CHECK(count_name(f, size, "bare_scene", &ok) == 1);
    CHECK(count_name(f, size, "bare_sb17", &ok) == 2);   /* the buffer and its block type */
    CHECK(count_name(f, size, "bare_sb18", &ok) == 2);
    CHECK(count_name(f, size, "bare_sb19", &ok) == 2);   /* last frame's transforms: hit.prev_position */
    CHECK(count_name(f, size, "bare_t0", &ok) == 1);
    CHECK(count_name(f, size, "bare_ub", &ok) == 2);
    CHECK(ok);
    free(f);
}

TEST(names_a_compute_shader) {
    const BareShaderCode *c = &compute_probe_shader;
    CHECK(c->compute == 1 && c->threads[0] == 8 && c->threads[1] == 4 && c->threads[2] == 1);
    CHECK(c->samplers == 2 && c->buffers == 1 && c->outputs == 1 && c->rw_buffers == 1 && c->uniform_buffers == 1);
    CHECK(c->dxil && c->msl && c->spirv);
    size_t size = 0;
    uint32_t *f = bare_spirv_name_bindings(c->spirv, c->spirv_size, &size);
    CHECK(f != NULL);
    int ok = 0;
    CHECK(count_name(f, size, "bare_ct0", &ok) == 1);
    CHECK(count_name(f, size, "bare_ct1", &ok) == 1);
    CHECK(count_name(f, size, "bare_csb2", &ok) == 2);   /* read-only, after the inputs; and its block type */
    CHECK(count_name(f, size, "bare_cimg0", &ok) == 1);
    CHECK(count_name(f, size, "bare_crw1", &ok) == 2);   /* read-write, after the outputs (SPIR-V 1.0 BufferBlock) */
    CHECK(count_name(f, size, "bare_cub", &ok) == 2);
    CHECK(ok);
    free(f);
}

TEST(binding_names) {
    char name[24];
    bare_spirv_binding_name(name, sizeof name, false, BARE_SPIRV_TEXTURE, 3);
    CHECK(!strcmp(name, "bare_t3"));
    bare_spirv_binding_name(name, sizeof name, true, BARE_SPIRV_BLOCK, 9);
    CHECK(!strcmp(name, "bare_vub"));
    bare_spirv_binding_name(name, sizeof name, true, BARE_SPIRV_SCENE, 16);
    CHECK(!strcmp(name, "bare_vscene"));
    bare_spirv_binding_name(name, sizeof name, false, BARE_SPIRV_STORAGE, 18);
    CHECK(!strcmp(name, "bare_sb18"));
    bare_spirv_binding_name(name, sizeof name, BARE_SPIRV_COMPUTE, BARE_SPIRV_RW_STORAGE, 2);
    CHECK(!strcmp(name, "bare_crw2"));
    bare_spirv_binding_name(name, sizeof name, BARE_SPIRV_COMPUTE, BARE_SPIRV_IMAGE, 0);
    CHECK(!strcmp(name, "bare_cimg0"));
    bare_spirv_binding_name(name, 4, false, BARE_SPIRV_STORAGE, 18);
    CHECK(!strcmp(name, "bar"));
}

int main(void) {
    RUN(names_the_box_shader);
    RUN(names_glass_uniforms_and_backdrop);
    RUN(renaming_twice_keeps_one_name);
    RUN(rejects_what_isnt_spirv);
    RUN(names_a_ray_query_shader);
    RUN(names_a_compute_shader);
    RUN(binding_names);
    return test_report();
}
