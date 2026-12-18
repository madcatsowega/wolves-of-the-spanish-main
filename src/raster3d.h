#ifndef CORSAIR_RASTER3D_H
#define CORSAIR_RASTER3D_H

#include "math3d.h"
#include "../aux/corsair_aux_proto.h"

#define R3D_MAX_W 320
#define R3D_MAX_H 240
#define R3D_BLOOM_W 80
#define R3D_BLOOM_H 60

typedef struct {
    Vec3  view;          /* Camera-space position (+Z forward) */
    float sx, sy;        /* Projected screen space */
    float inv_z;
    float r, g, b;       /* 0..255 Gouraud RGB */
    float u, v;          /* Water texture coordinates */
    float spec;          /* 0..255 extra specular/glitter */
    float foam;          /* 0..255 lacy cellular seafoam intensity */
} R3DVert;

typedef struct {
    rgb565_t *color;     /* w * h RGB565 (zero-copy DMA FB when AUX active!) */
    rgb565_t *bloom;     /* R3D_BLOOM_W * R3D_BLOOM_H emissive map */
    int w;
    int h;
    int stride;          /* pixels per row in color */
    int tris_drawn;
    int tris_culled;
    uint32_t dl_count;
    uint32_t band_counts[CORSAIR_MAX_BANDS];
} R3DTarget;

#define WATER_TEX_SIZE 64
#define WATER_TEX_MASK 63
extern uint8_t g_water_ripple_tex[WATER_TEX_SIZE * WATER_TEX_SIZE];
extern uint8_t g_water_foam_tex[WATER_TEX_SIZE * WATER_TEX_SIZE];

void r3d_init(void);
void r3d_begin(R3DTarget *t, rgb565_t *color, rgb565_t *bloom, int w, int h, int stride);

static inline uint16_t r3d_encode_z_inv(float inv_z) {
    /* z_near = 0.75m gives +35% higher Z16 depth precision at ship distances (15..45m)! */
    float q = 65535.0f * (1.0f - 0.72f * inv_z);
    if (q < 0.0f) return 0;
    if (q > 65535.0f) return 65535;
    return (uint16_t)q;
}

static inline uint16_t r3d_encode_z(float z) {
    return r3d_encode_z_inv(1.0f / (z + 0.001f));
}

void r3d_bloom_add_disc(R3DTarget *t, float sx, float sy, float radius_px,
                        int r, int g, int b, float intensity);

/* Enqueue camera-space triangles & quads into binned pure-integer display list */
void r3d_draw_tri_gouraud(R3DTarget *t, const Camera3D *cam,
                          R3DVert v0, R3DVert v1, R3DVert v2, bool cull_backface);

/* Fast path for voxel quads: projects 4 verts once instead of 6 (zero struct-copy pointer API)! */
void r3d_draw_quad_gouraud(R3DTarget *t, const Camera3D *cam,
                           R3DVert v0, R3DVert v1, R3DVert v2, R3DVert v3, bool cull_backface);
void r3d_draw_quad_gouraud_ptr(R3DTarget *t, const Camera3D *cam,
                               R3DVert *v, bool cull_backface);

void r3d_draw_tri_water(R3DTarget *t, const Camera3D *cam,
                        R3DVert v0, R3DVert v1, R3DVert v2,
                        float tex_scroll_u, float tex_scroll_v,
                        int spec_r, int spec_g, int spec_b);

/* Zero-copy pre-projected fast paths for shared-vertex ocean grids (1/z computed ONCE per grid vertex!) */
void r3d_draw_tri_gouraud_proj(R3DTarget *t, const R3DVert *v0, const R3DVert *v1, const R3DVert *v2, bool cull_backface);
void r3d_draw_tri_water_proj(R3DTarget *t, const R3DVert *v0, const R3DVert *v1, const R3DVert *v2,
                             float tex_scroll_u, float tex_scroll_v);

void r3d_draw_tri_alpha(R3DTarget *t, const Camera3D *cam,
                        R3DVert v0, R3DVert v1, R3DVert v2,
                        int alpha256, bool additive);

/* Emits depth-tested 2-triangle alpha/additive billboard into the display list + bloom */
void r3d_draw_billboard_disc(R3DTarget *t, const Camera3D *cam, Vec3 world_pos,
                             float world_radius, int r, int g, int b,
                             int alpha256, bool additive, bool emit_bloom);

/* Execute binned display list across Core 0 (L1-hot 4-row Z16) + 330 MHz AUX (TCSM1 4-row Z16)! */
void r3d_flush_bands(R3DTarget *t, int sky_bottom_y, rgb565_t water_deep_565,
                     int spec_r, int spec_g, int spec_b,
                     int foam_r, int foam_g, int foam_b, bool use_aux);

/* Core 0 reference band rasterizer (used directly for top bands and bit-exact AUX self-test) */
void r3d_raster_bands_core0(const R3DTarget *t, int band_start, int band_end,
                            int sky_bottom_y, rgb565_t water_deep_565,
                            int spec_r, int spec_g, int spec_b,
                            int foam_r, int foam_g, int foam_b);

#endif /* CORSAIR_RASTER3D_H */
