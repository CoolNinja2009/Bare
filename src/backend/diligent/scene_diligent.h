/* scene_diligent.h: ray tracing scenes for renderer_diligent.c (bare_rt).
 * Each BareScene becomes one bottom-level acceleration structure per mesh, a
 * top-level one over them (instance custom index = mesh index) and the two
 * storage buffers shaders/bare_rt.glsl reads (triangles, meshes). */
#ifndef BARE_SCENE_DILIGENT_H
#define BARE_SCENE_DILIGENT_H

#include "bare/bare_core.h"
#include "RenderDevice.h"
#include "DeviceContext.h"

/* Whether the device can run ray queries in shaders; scene ops are ignored if not. */
bool bare__dg_scenes_init(IRenderDevice *device, IDeviceContext *ctx);
void bare__dg_scenes_shutdown(void);
void bare__dg_scene_op(const BareGpuOp *op);   /* BARE_GPU_SCENE_* */

/* Sets the scene's top level and buffers into a pipeline's variables
 * ([0] bare_scene, [1] bare_sb17 triangles, [2] bare_sb18 meshes, [3]
 * bare_sb19 last frame's transforms; NULL ones are skipped), first rebuilding
 * the top level if a mesh moved. False if there is no such scene. */
bool bare__dg_scene_bind(uint32_t id, IShaderResourceVariable *const vars[4]);

/* A new frame: what each scene was traced with last frame becomes its
 * "previous" transforms (BareHit.prev_position). */
void bare__dg_scenes_frame(void);

#endif
