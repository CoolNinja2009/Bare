/* pathtrace.h: what pathtrace.c and dataset.c share. */
#ifndef PATHTRACE_H
#define PATHTRACE_H

#include "bare.h"
#include <stdbool.h>
#include <stdint.h>

/* 0-4 the walls, then the light, the box, the sphere, the ball, two plants, a head and its hair. Meshes a
 * scene doesn't use wait far below the room. */
enum { MESHES = 13, LIGHT = 5, BOX = 6, SPHERE = 7, BALL = 8, PLANT = 9, PLANT2 = 10, HEAD = 11, HAIR = 12 };
#define PT_HIDDEN_Y (-1000.0f)

typedef struct Camera { float pos[4], right[4], up[4], fwd[4]; } Camera;   /* camera.glsl */

typedef struct Params {   /* trace.glsl */
    Camera cam, prev;
    float frame[4], size[4];
    float light_corner[4], light_u[4], light_v[4];
    float albedo[MESHES][4];     /* rgb, w = kind (0 diffuse, 1 metal, 2 glass, 3 coated) */
    float emission[MESHES][4];   /* rgb radiance, w = roughness (metal, coat) */
    float shape[MESHES][4];      /* x radius of curvature (0 = flat), y pattern, z its scale, w transmission */
    float albedo2[MESHES][4];    /* the pattern's second colour */
} Params;

/* Patterns (shape y), in world space, so only on meshes that don't move during a shot. */
enum { PATTERN_NONE, PATTERN_CHECKER, PATTERN_STRIPES, PATTERN_BLOTCHES, PATTERN_TINTS /* per triangle group */ };

/* props.c: growable meshes, the room's shapes, foliage and hair. */
typedef struct Mesh { float *pos, *nrm; uint32_t *idx; int nv, ni, cv, ci; } Mesh;
uint32_t mesh_vertex(Mesh *m, const float p[3], const float n[3]);   /* n NULL: no normal (flat mesh) */
void     mesh_tri(Mesh *m, uint32_t a, uint32_t b, uint32_t c);
void     mesh_quad(Mesh *m, const float a[3], const float u[3], const float v[3]);
void     mesh_box(Mesh *m, float sx, float sy, float sz);
void     mesh_sphere(Mesh *m, float r);
void     mesh_free(Mesh *m);
void     prop_plant(Mesh *m, int seed);                                /* on y = 0, up to ~0.8 m */
void     prop_hair(Mesh *head, Mesh *hair, int seed, float radius);  /* a head at the origin facing +z */
int      prop_hair_triangles(int seed);                              /* per strand */
#define  PT_HEAD_RADIUS 0.11f

Camera pt_orbit(float yaw, float pitch, float dist);
void   pt_translate(float t[12], float x, float y, float z, float yaw);
void   pt_transform(float t[12], float x, float y, float z, float yaw, float pitch, float roll);   /* Ry Rx Rz */
void   pt_place_ball(BareScene scene, float t);

/* ---- dataset.c: training data for a learned denoiser (docs/DENOISER.md §9) ---- */

/* A shot: one seeded variation of the room (colours, materials, the light, where the box and the
 * sphere stand) and a camera path, both functions of the shot's own clock. */
typedef struct Shot {
    int   seed;
    float yaw[4], pitch[4], dist[4];   /* the orbit: base, amplitude, rate (rad/s), phase */
    float pan_yaw[4], pan_pitch[4];    /* the view turned away from the room's middle, the same way */
    float ball_rate, ball_phase;       /* the ball's clock runs at this rate; 0 = it stands still */
    float centre[3];                   /* what the camera orbits (the room's middle, or a close-up's subject) */
    bool  plant[2], head;              /* which props stand in the room */
    float plant_at[2][3], sway[2][4];  /* x, z, yaw; sway amplitude, rate, phase, gustiness */
    float head_at[3], turn[4], nod[4]; /* centre; turn and nod as waves (see yaw) */
} Shot;

void   shot_make(Shot *s, int seed, Params *p, BareScene scene);   /* materials into p, placements into scene */
Camera shot_camera(const Shot *s, float t);
void   shot_animate(const Shot *s, BareScene scene, float t);   /* the ball, the plants' sway, the head */
void   pt_hide(BareScene scene, int mesh);

/* Writes canvases read back with bare_canvas_read as raw files, one per canvas and frame
 * (<dir>/<name>_<frame>.raw, rows top first, no padding), with meta.json describing them and
 * frames.jsonl the camera of every frame. */
void dump_open(const char *dir, int seed, int spp, int width, int height);
void dump_read(BareImage canvas, const char *name, int frame);   /* name must be a string literal */
void dump_frame_info(int frame, float t, const Params *p);
int  dump_pending(void);    /* reads asked for whose pixels haven't arrived (they do at the next bare_frame) */
bool dump_close(void);      /* false if anything failed to write */

#endif
