#include "raster3d.h"
#include "aux_bridge.h"
#include "../aux/corsair_raster_strip.h"
#include <string.h>
#include <time.h>

float g_sin_lut[TRIG_LUT_SIZE];
float g_cos_lut[TRIG_LUT_SIZE];

uint8_t g_water_ripple_tex[WATER_TEX_SIZE * WATER_TEX_SIZE];
uint8_t g_water_foam_tex[WATER_TEX_SIZE * WATER_TEX_SIZE];

/* 2.5 KB L1-D$-resident 4-row Z16 strip buffer for Core 0 (ZERO 153 KB DDR2 Z-traffic!) */
static uint16_t g_core0_strip_z16[CORSAIR_STRIP_H * CORSAIR_MAX_W];

static inline int fast_ceil_half(float v) {
    float x = v + 0.4999f;
    int i = (int)x;
    return (x < (float)i) ? (i - 1) : i;
}

static double r3d_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

void r3d_init(void) {
    math3d_init();

    for (int y = 0; y < WATER_TEX_SIZE; y++) {
        float fy = (float)y * (TWO_PI_F / (float)WATER_TEX_SIZE);
        for (int x = 0; x < WATER_TEX_SIZE; x++) {
            float fx = (float)x * (TWO_PI_F / (float)WATER_TEX_SIZE);

            float w1 = sinf(fx * 2.0f + fy * 1.0f);
            float w2 = sinf(fx * 3.0f - fy * 2.0f + 1.3f);
            float w3 = cosf(fx * 1.0f + fy * 4.0f + 0.7f);
            float w4 = sinf(fx * 5.0f + fy * 3.0f + 2.1f);
            float rip = 0.5f + 0.22f * w1 + 0.16f * w2 + 0.14f * w3 + 0.10f * w4;
            float ridge = 1.0f - fabsf(w1 + 0.6f * w2);
            if (ridge < 0.0f) ridge = 0.0f;
            rip += ridge * ridge * 0.28f;
            int r4 = clampi((int)(clampf(rip, 0.0f, 1.0f) * 15.5f), 0, 15);

            /* Organic lacy cellular seafoam web (bright bubbles + dark water holes) */
            float f1 = sinf(fx * 3.0f + fy * 2.0f) * cosf(fx * 2.0f - fy * 4.0f);
            float f2 = sinf(fx * 5.0f - fy * 5.0f + 1.1f);
            float f3 = cosf(fx * 4.0f + fy * 7.0f + 2.4f);
            float web = 1.0f - fabsf(f1 * 1.1f + 0.45f * f2);
            float foam = clampf(web * web * 0.85f + 0.28f * (f3 * 0.5f + 0.5f), 0.0f, 1.0f);
            int f4 = clampi((int)(foam * 15.5f), 0, 15);

            /* Pack BOTH into 1 byte (4 KB total in 1-cycle TCSM1: hi4=ripple, lo4=lacy foam!) */
            g_water_ripple_tex[y * WATER_TEX_SIZE + x] = (uint8_t)((r4 << 4) | f4);
            g_water_foam_tex[y * WATER_TEX_SIZE + x] = (uint8_t)(f4 * 17);
        }
    }
}

void r3d_begin(R3DTarget *t, rgb565_t *color, rgb565_t *bloom, int w, int h, int stride) {
    t->color = color;
    t->bloom = bloom;
    t->w = w;
    t->h = h;
    t->stride = stride;
    t->tris_drawn = 0;
    t->tris_culled = 0;
    t->dl_count = 0;
    memset(t->band_counts, 0, sizeof(t->band_counts));
    if (bloom) {
        memset(bloom, 0, R3D_BLOOM_W * R3D_BLOOM_H * sizeof(rgb565_t));
    }
}

void r3d_bloom_add_disc(R3DTarget *t, float sx, float sy, float radius_px,
                        int r, int g, int b, float intensity) {
    if (!t->bloom || intensity <= 0.01f) return;
    float bx_c = sx * ((float)R3D_BLOOM_W / (float)t->w);
    float by_c = sy * ((float)R3D_BLOOM_H / (float)t->h);
    float br   = radius_px * ((float)R3D_BLOOM_W / (float)t->w);
    if (br < 1.1f) br = 1.1f;

    int x0 = (int)(bx_c - br - 1.0f);
    int x1 = (int)(bx_c + br + 1.0f);
    int y0 = (int)(by_c - br - 1.0f);
    int y1 = (int)(by_c + br + 1.0f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= R3D_BLOOM_W) x1 = R3D_BLOOM_W - 1;
    if (y1 >= R3D_BLOOM_H) y1 = R3D_BLOOM_H - 1;

    float inv_r2 = 1.0f / (br * br);
    for (int y = y0; y <= y1; y++) {
        float dy = ((float)y + 0.5f) - by_c;
        rgb565_t *row = t->bloom + y * R3D_BLOOM_W;
        for (int x = x0; x <= x1; x++) {
            float dx = ((float)x + 0.5f) - bx_c;
            float d2 = (dx * dx + dy * dy) * inv_r2;
            if (d2 >= 1.0f) continue;
            float w = (1.0f - d2);
            w = w * w * intensity;
            rgb565_t add = rgb565_pack((int)(r * w), (int)(g * w), (int)(b * w));
            row[x] = rgb565_add_sat(row[x], add);
        }
    }
}

static inline R3DVert lerp_vert(const R3DVert *a, const R3DVert *b, float t) {
    R3DVert o;
    o.view.x = a->view.x + (b->view.x - a->view.x) * t;
    o.view.y = a->view.y + (b->view.y - a->view.y) * t;
    o.view.z = a->view.z + (b->view.z - a->view.z) * t;
    o.r    = a->r    + (b->r    - a->r)    * t;
    o.g    = a->g    + (b->g    - a->g)    * t;
    o.b    = a->b    + (b->b    - a->b)    * t;
    o.u    = a->u    + (b->u    - a->u)    * t;
    o.v    = a->v    + (b->v    - a->v)    * t;
    o.spec = a->spec + (b->spec - a->spec) * t;
    o.foam = a->foam + (b->foam - a->foam) * t;
    o.sx = o.sy = o.inv_z = 0.0f;
    return o;
}

static inline void project_vert(const Camera3D *cam, R3DVert *v) {
    float iz = 1.0f / v->view.z;
    v->inv_z = iz;
    v->sx = cam->half_w + v->view.x * cam->focal * iz;
    v->sy = cam->half_h - v->view.y * cam->focal * iz;
}

static int clip_near(R3DVert v0, R3DVert v1, R3DVert v2, R3DVert out[4]) {
    const float z_near = 0.75f;
    if (v0.view.z >= z_near && v1.view.z >= z_near && v2.view.z >= z_near) {
        out[0] = v0; out[1] = v1; out[2] = v2;
        return 3;
    }
    if (v0.view.z < z_near && v1.view.z < z_near && v2.view.z < z_near) {
        return 0;
    }
    R3DVert in[3] = { v0, v1, v2 };
    int count = 0;
    for (int i = 0; i < 3; i++) {
        const R3DVert *a = &in[i];
        const R3DVert *b = &in[(i + 1) % 3];
        bool ia = (a->view.z >= z_near);
        bool ib = (b->view.z >= z_near);
        if (ia) {
            out[count++] = *a;
            if (!ib) {
                float t = (z_near - a->view.z) / (b->view.z - a->view.z);
                out[count++] = lerp_vert(a, b, t);
            }
        } else if (ib) {
            float t = (z_near - a->view.z) / (b->view.z - a->view.z);
            out[count++] = lerp_vert(a, b, t);
        }
    }
    return count;
}

/* Pre-step a projected screen-space triangle into a 128-byte pure-integer CorsairTri & bin it! */
static void emit_proj_tri(R3DTarget *t, const R3DVert *p0, const R3DVert *p1, const R3DVert *p2,
                          uint8_t kind, uint8_t param, bool cull_backface,
                          float scroll_u, float scroll_v) {
    float area = (p1->sx - p0->sx) * (p2->sy - p0->sy) - (p2->sx - p0->sx) * (p1->sy - p0->sy);
    if (cull_backface && area <= 0.0f) { t->tris_culled++; return; }
    if (fabsf(area) < 0.25f) return;

    if ((p0->sx < 0.0f && p1->sx < 0.0f && p2->sx < 0.0f) ||
        (p0->sx >= (float)t->w && p1->sx >= (float)t->w && p2->sx >= (float)t->w) ||
        (p0->sy < 0.0f && p1->sy < 0.0f && p2->sy < 0.0f) ||
        (p0->sy >= (float)t->h && p1->sy >= (float)t->h && p2->sy >= (float)t->h)) {
        return;
    }

    const R3DVert *v0 = p0, *v1 = p1, *v2 = p2;
    if (v1->sy < v0->sy) { const R3DVert *tmp = v0; v0 = v1; v1 = tmp; }
    if (v2->sy < v0->sy) { const R3DVert *tmp = v0; v0 = v2; v2 = tmp; }
    if (v2->sy < v1->sy) { const R3DVert *tmp = v1; v1 = v2; v2 = tmp; }

    int y0 = fast_ceil_half(v0->sy);
    int y1 = fast_ceil_half(v1->sy);
    int y2 = fast_ceil_half(v2->sy);
    if (y0 >= t->h || y2 <= 0 || y0 >= y2) return;

    float dy02 = v2->sy - v0->sy;
    if (dy02 < 1e-4f) return;
    if (t->dl_count >= CORSAIR_DL_CAP) return;

    uint32_t tid = t->dl_count++;
    CorsairTri *ct = &g_aux_bridge.tris_virt[tid];

    float inv_dy02 = 1.0f / dy02;
    float dy01 = v1->sy - v0->sy;
    float dy12 = v2->sy - v1->sy;

    float z0 = (float)r3d_encode_z_inv(v0->inv_z);
    float z1 = (float)r3d_encode_z_inv(v1->inv_z);
    float z2 = (float)r3d_encode_z_inv(v2->inv_z);

    /* Plane gradients (recompute signed area after Y-sort!) */
    float sarea = (v1->sx - v0->sx) * dy02 - (v2->sx - v0->sx) * dy01;
    if (fabsf(sarea) < 0.05f) { t->dl_count--; return; }
    float inv_area = 1.0f / sarea;

    /* Clamp top start to y >= 0 so y0 is always valid in screen space */
    int y_top = (y0 < 0) ? 0 : y0;
    int y_bot = (y2 > t->h) ? t->h : y2;
    int y_mid = (y1 < y_top) ? y_top : ((y1 > y_bot) ? y_bot : y1);

    float dx_a_f = (v2->sx - v0->sx) * inv_dy02;
    float dz_a_f = (z2 - z0)         * inv_dy02;
    float dr_a_f = (v2->r - v0->r)   * inv_dy02;
    float dg_a_f = (v2->g - v0->g)   * inv_dy02;
    float db_a_f = (v2->b - v0->b)   * inv_dy02;

    /* Only divide short edges that actually have scanlines! */
    float dx_b0_f = (y_mid > y_top && dy01 > 1e-4f) ? ((v1->sx - v0->sx) / dy01) : 0.0f;
    float dx_b1_f = (y_bot > y_mid && dy12 > 1e-4f) ? ((v2->sx - v1->sx) / dy12) : 0.0f;

    float pre_a  = ((float)y_top + 0.5f) - v0->sy;
    float pre_b1 = ((float)y_mid + 0.5f) - v1->sy;

    ct->y0    = (int16_t)y_top;
    ct->y1    = (int16_t)y_mid;
    ct->y2    = (int16_t)y_bot;
    ct->kind  = kind;
    ct->param = param;

    ct->xa0   = (int32_t)((v0->sx + dx_a_f  * pre_a)  * 65536.0f);
    ct->xb0   = (int32_t)((v0->sx + dx_b0_f * pre_a)  * 65536.0f);
    ct->xb1   = (int32_t)((v1->sx + dx_b1_f * pre_b1) * 65536.0f);

    ct->z0    = (int32_t)((z0    + dz_a_f * pre_a) * 16384.0f);
    ct->r0    = (int32_t)((v0->r + dr_a_f * pre_a) * 65536.0f);
    ct->g0    = (int32_t)((v0->g + dg_a_f * pre_a) * 65536.0f);
    ct->b0    = (int32_t)((v0->b + db_a_f * pre_a) * 65536.0f);

    ct->dx_a  = (int32_t)(dx_a_f  * 65536.0f);
    ct->dz_a  = (int32_t)(dz_a_f  * 16384.0f);
    ct->dr_a  = (int32_t)(dr_a_f  * 65536.0f);
    ct->dg_a  = (int32_t)(dg_a_f  * 65536.0f);
    ct->db_a  = (int32_t)(db_a_f  * 65536.0f);
    ct->dx_b0 = (int32_t)(dx_b0_f * 65536.0f);
    ct->dx_b1 = (int32_t)(dx_b1_f * 65536.0f);

    float inv_a_16 = inv_area * 65536.0f;
    ct->dz_dx = (int32_t)((((z1 - z0)       * dy02 - (z2 - z0)       * dy01) * inv_area) * 16384.0f);
    ct->dr_dx = (int32_t)((((v1->r - v0->r) * dy02 - (v2->r - v0->r) * dy01) * inv_a_16));
    ct->dg_dx = (int32_t)((((v1->g - v0->g) * dy02 - (v2->g - v0->g) * dy01) * inv_a_16));
    ct->db_dx = (int32_t)((((v1->b - v0->b) * dy02 - (v2->b - v0->b) * dy01) * inv_a_16));

    if (kind == CORSAIR_TRI_WATER) {
        float du_a_f = (v2->u - v0->u)       * inv_dy02;
        float dv_a_f = (v2->v - v0->v)       * inv_dy02;
        float ds_a_f = (v2->spec - v0->spec) * inv_dy02;
        float df_a_f = (v2->foam - v0->foam) * inv_dy02;
        ct->u0    = (int32_t)((v0->u    + scroll_u + du_a_f * pre_a) * 65536.0f);
        ct->v0    = (int32_t)((v0->v    + scroll_v + dv_a_f * pre_a) * 65536.0f);
        ct->s0    = (int32_t)((v0->spec            + ds_a_f * pre_a) * 65536.0f);
        ct->f0    = (int32_t)((v0->foam            + df_a_f * pre_a) * 65536.0f);
        ct->du_a  = (int32_t)(du_a_f * 65536.0f);
        ct->dv_a  = (int32_t)(dv_a_f * 65536.0f);
        ct->ds_a  = (int32_t)(ds_a_f * 65536.0f);
        ct->df_a  = (int32_t)(df_a_f * 65536.0f);
        ct->du_dx = (int32_t)((((v1->u - v0->u)       * dy02 - (v2->u - v0->u)       * dy01) * inv_a_16));
        ct->dv_dx = (int32_t)((((v1->v - v0->v)       * dy02 - (v2->v - v0->v)       * dy01) * inv_a_16));
        ct->ds_dx = (int32_t)((((v1->spec - v0->spec) * dy02 - (v2->spec - v0->spec) * dy01) * inv_a_16));
        ct->df_dx = (int32_t)((((v1->foam - v0->foam) * dy02 - (v2->foam - v0->foam) * dy01) * inv_a_16));
    }

    /* Bin triangle index into every 16-row horizontal band it overlaps,
     * packing a 4-bit per-strip visibility mask into bits [15:12] (tid < 4096)! */
    int b0 = y_top >> 4;
    int b1 = (y_bot - 1) >> 4;
    if (b1 >= (int)CORSAIR_MAX_BANDS) b1 = (int)CORSAIR_MAX_BANDS - 1;
    for (int b = b0; b <= b1; b++) {
        uint32_t c = t->band_counts[b];
        if (c < CORSAIR_MAX_BAND_TRIS) {
            int by0 = b << 4;
            int s0 = (y_top > by0) ? ((y_top - by0) >> 2) : 0;
            int s1 = (y_bot - 1 < by0 + 15) ? (((y_bot - 1) - by0) >> 2) : 3;
            uint32_t smask = ((2U << s1) - (1U << s0)) & 0x0FU;
            g_aux_bridge.band_idx_virt[b * CORSAIR_MAX_BAND_TRIS + c] = (uint16_t)(tid | (smask << 12));
            t->band_counts[b] = c + 1U;
        }
    }
    t->tris_drawn++;
}

void r3d_draw_tri_gouraud_proj(R3DTarget *t, const R3DVert *v0, const R3DVert *v1, const R3DVert *v2, bool cull_backface) {
    emit_proj_tri(t, v0, v1, v2, CORSAIR_TRI_GOURAUD, 255, cull_backface, 0, 0);
}

void r3d_draw_tri_water_proj(R3DTarget *t, const R3DVert *v0, const R3DVert *v1, const R3DVert *v2,
                             float tex_scroll_u, float tex_scroll_v) {
    uint8_t wflags = 0;
    if (v0->spec > 24.0f || v1->spec > 24.0f || v2->spec > 24.0f) wflags |= CORSAIR_WATER_HAS_SPEC;
    if (v0->foam > 12.0f || v1->foam > 12.0f || v2->foam > 12.0f) wflags |= CORSAIR_WATER_HAS_FOAM;
    emit_proj_tri(t, v0, v1, v2, CORSAIR_TRI_WATER, wflags, true, tex_scroll_u, tex_scroll_v);
}

void r3d_draw_tri_gouraud(R3DTarget *t, const Camera3D *cam,
                          R3DVert v0, R3DVert v1, R3DVert v2, bool cull_backface) {
    R3DVert clipped[4];
    int n = clip_near(v0, v1, v2, clipped);
    if (n < 3) return;
    for (int i = 0; i < n; i++) project_vert(cam, &clipped[i]);
    emit_proj_tri(t, &clipped[0], &clipped[1], &clipped[2], CORSAIR_TRI_GOURAUD, 255, cull_backface, 0, 0);
    if (n == 4) {
        emit_proj_tri(t, &clipped[0], &clipped[2], &clipped[3], CORSAIR_TRI_GOURAUD, 255, cull_backface, 0, 0);
    }
}

void r3d_draw_quad_gouraud_ptr(R3DTarget *t, const Camera3D *cam,
                               R3DVert *v, bool cull_backface) {
    if (v[0].view.z >= 0.75f && v[1].view.z >= 0.75f && v[2].view.z >= 0.75f && v[3].view.z >= 0.75f) {
        project_vert(cam, &v[0]);
        project_vert(cam, &v[1]);
        project_vert(cam, &v[2]);
        project_vert(cam, &v[3]);
        emit_proj_tri(t, &v[0], &v[1], &v[2], CORSAIR_TRI_GOURAUD, 255, cull_backface, 0, 0);
        emit_proj_tri(t, &v[0], &v[2], &v[3], CORSAIR_TRI_GOURAUD, 255, cull_backface, 0, 0);
        return;
    }
    r3d_draw_tri_gouraud(t, cam, v[0], v[1], v[2], cull_backface);
    r3d_draw_tri_gouraud(t, cam, v[0], v[2], v[3], cull_backface);
}

void r3d_draw_quad_gouraud(R3DTarget *t, const Camera3D *cam,
                           R3DVert v0, R3DVert v1, R3DVert v2, R3DVert v3, bool cull_backface) {
    if (v0.view.z >= 0.75f && v1.view.z >= 0.75f && v2.view.z >= 0.75f && v3.view.z >= 0.75f) {
        project_vert(cam, &v0);
        project_vert(cam, &v1);
        project_vert(cam, &v2);
        project_vert(cam, &v3);
        emit_proj_tri(t, &v0, &v1, &v2, CORSAIR_TRI_GOURAUD, 255, cull_backface, 0, 0);
        emit_proj_tri(t, &v0, &v2, &v3, CORSAIR_TRI_GOURAUD, 255, cull_backface, 0, 0);
        return;
    }
    r3d_draw_tri_gouraud(t, cam, v0, v1, v2, cull_backface);
    r3d_draw_tri_gouraud(t, cam, v0, v2, v3, cull_backface);
}

void r3d_draw_tri_water(R3DTarget *t, const Camera3D *cam,
                        R3DVert v0, R3DVert v1, R3DVert v2,
                        float tex_scroll_u, float tex_scroll_v,
                        int spec_r, int spec_g, int spec_b) {
    (void)spec_r; (void)spec_g; (void)spec_b;
    R3DVert clipped[4];
    int n = clip_near(v0, v1, v2, clipped);
    if (n < 3) return;
    for (int i = 0; i < n; i++) project_vert(cam, &clipped[i]);
    uint8_t wflags = 0;
    if (v0.spec > 24.0f || v1.spec > 24.0f || v2.spec > 24.0f) wflags |= CORSAIR_WATER_HAS_SPEC;
    if (v0.foam > 12.0f || v1.foam > 12.0f || v2.foam > 12.0f) wflags |= CORSAIR_WATER_HAS_FOAM;
    emit_proj_tri(t, &clipped[0], &clipped[1], &clipped[2], CORSAIR_TRI_WATER, wflags, true, tex_scroll_u, tex_scroll_v);
    if (n == 4) {
        emit_proj_tri(t, &clipped[0], &clipped[2], &clipped[3], CORSAIR_TRI_WATER, wflags, true, tex_scroll_u, tex_scroll_v);
    }
}

void r3d_draw_tri_alpha(R3DTarget *t, const Camera3D *cam,
                        R3DVert v0, R3DVert v1, R3DVert v2,
                        int alpha256, bool additive) {
    R3DVert clipped[4];
    int n = clip_near(v0, v1, v2, clipped);
    if (n < 3) return;
    for (int i = 0; i < n; i++) project_vert(cam, &clipped[i]);
    uint8_t kind = additive ? CORSAIR_TRI_ADD : CORSAIR_TRI_ALPHA;
    uint8_t a8 = (uint8_t)clampi(alpha256, 0, 255);
    emit_proj_tri(t, &clipped[0], &clipped[1], &clipped[2], kind, a8, false, 0, 0);
    if (n == 4) {
        emit_proj_tri(t, &clipped[0], &clipped[2], &clipped[3], kind, a8, false, 0, 0);
    }
}

/* Emit a depth-tested diamond/octagon billboard directly into the dual-core DL + bloom! */
void r3d_draw_billboard_disc(R3DTarget *t, const Camera3D *cam, Vec3 world_pos,
                             float world_radius, int r, int g, int b,
                             int alpha256, bool additive, bool emit_bloom) {
    Vec3 vp = camera3d_world_to_view(cam, world_pos);
    if (vp.z < 0.70f) return;

    float iz = 1.0f / vp.z;
    float sx = cam->half_w + vp.x * cam->focal * iz;
    float sy = cam->half_h - vp.y * cam->focal * iz;
    float rad = world_radius * cam->focal * iz;
    if (rad < 0.8f) return;
    if (rad > 48.0f) rad = 48.0f;
    if (sx + rad < 0.0f || sx - rad >= (float)t->w || sy + rad < 0.0f || sy - rad >= (float)t->h) return;

    /* 4-triangle soft diamond fan (bright center fading to 0 at edges -> smooth puff/halo!) */
    R3DVert vc, v[4];
    vc.view = vp; vc.inv_z = iz; vc.sx = sx; vc.sy = sy; vc.r = (float)r; vc.g = (float)g; vc.b = (float)b;
    float dx[4] = { 0.0f, rad, 0.0f, -rad };
    float dy[4] = { -rad, 0.0f, rad, 0.0f };
    float edge_scale = additive ? 0.08f : 0.65f;
    for (int k = 0; k < 4; k++) {
        v[k].view = vp;
        v[k].inv_z = iz;
        v[k].sx = sx + dx[k];
        v[k].sy = sy + dy[k];
        v[k].r = (float)r * edge_scale;
        v[k].g = (float)g * edge_scale;
        v[k].b = (float)b * edge_scale;
    }

    uint8_t kind = additive ? CORSAIR_TRI_ADD : (alpha256 >= 245 ? CORSAIR_TRI_GOURAUD : CORSAIR_TRI_ALPHA);
    uint8_t a8 = (uint8_t)clampi(alpha256, 0, 255);
    for (int k = 0; k < 4; k++) {
        emit_proj_tri(t, &vc, &v[k], &v[(k + 1) & 3], kind, a8, false, 0, 0);
    }

    if (emit_bloom && t->bloom) {
        r3d_bloom_add_disc(t, sx, sy, rad * 1.9f, r, g, b, (float)alpha256 / 255.0f);
    }
}

/* Core 0 4-row L1-hot Z16 strip rasterizer (100% bit-exact with 330 MHz AUX firmware!) */
void r3d_raster_bands_core0(const R3DTarget *t, int band_start, int band_end,
                            int sky_bottom_y, rgb565_t water_deep_565,
                            int spec_r, int spec_g, int spec_b,
                            int foam_r, int foam_g, int foam_b) {
    uint32_t deep32 = (uint32_t)water_deep_565 | ((uint32_t)water_deep_565 << 16);
    const CorsairTri *tris = g_aux_bridge.tris_virt;

    for (int b = band_start; b < band_end && b < (int)CORSAIR_MAX_BANDS; b++) {
        uint32_t cnt = t->band_counts[b];
        const uint16_t *bidx = g_aux_bridge.band_idx_virt + b * CORSAIR_MAX_BAND_TRIS;

        int by0 = b * (int)CORSAIR_BAND_H;
        int by1 = by0 + (int)CORSAIR_BAND_H;
        if (by1 > t->h) by1 = t->h;

        /* Skip completely empty sky bands (0 tris above horizon!) */
        if (cnt == 0U && by1 <= sky_bottom_y) continue;

        /* Precompute combined 4-strip occupancy mask for this band */
        uint32_t band_smask = 0U;
        for (uint32_t ti = 0; ti < cnt; ti++) band_smask |= bidx[ti];

        for (int s = 0, sy = by0; sy < by1; s++, sy += (int)CORSAIR_STRIP_H) {
            uint32_t strip_bit = 1U << (12 + s);
            if (!(band_smask & strip_bit) && sy < sky_bottom_y) continue;

            int sh = by1 - sy;
            if (sh > (int)CORSAIR_STRIP_H) sh = (int)CORSAIR_STRIP_H;
            uint16_t *strip_color = t->color + sy * t->stride;

            if (sy >= sky_bottom_y) {
                for (int r = 0; r < sh; r++) {
                    uint32_t *row32 = (uint32_t *)(strip_color + r * t->stride);
                    int w2 = t->w >> 1;
                    for (int x = 0; x < w2; x++) row32[x] = deep32;
                }
            }

            if (!(band_smask & strip_bit)) continue;

            memset(g_core0_strip_z16, 0xFF, (size_t)(t->w * sh) * sizeof(uint16_t));

            for (uint32_t ti = 0; ti < cnt; ti++) {
                uint16_t entry = bidx[ti];
                if (!(entry & strip_bit)) continue;
                const CorsairTri *tri = &tris[entry & 0x0FFFU];
                corsair_raster_tri_in_strip(tri, strip_color, g_core0_strip_z16,
                                            g_water_ripple_tex, t->w, t->stride, sy, sh,
                                            spec_r, spec_g, spec_b,
                                            foam_r, foam_g, foam_b);
            }
        }
    }
}

void r3d_flush_bands(R3DTarget *t, int sky_bottom_y, rgb565_t water_deep_565,
                     int spec_r, int spec_g, int spec_b,
                     int foam_r, int foam_g, int foam_b, bool use_aux) {
    int num_bands = (t->h + (int)CORSAIR_BAND_H - 1) / (int)CORSAIR_BAND_H;
    if (num_bands > (int)CORSAIR_MAX_BANDS) num_bands = (int)CORSAIR_MAX_BANDS;

    if (use_aux && g_aux_bridge.hw_active && num_bands >= 4) {
        static int s_last_num_bands = 0;
        static int s_imbalance = 0;
        int min_split = (num_bands * 25) / 100;
        int max_split = (num_bands * 82) / 100;
        if (s_last_num_bands != num_bands) {
            g_aux_bridge.split_band = (num_bands * 52) / 100;
            s_last_num_bands = num_bands;
            s_imbalance = 0;
        }
        int split = clampi(g_aux_bridge.split_band, min_split, max_split);

        uint32_t spec_rgb = ((uint32_t)clampi(spec_r, 0, 255) << 16) |
                            ((uint32_t)clampi(spec_g, 0, 255) << 8)  |
                            ((uint32_t)clampi(spec_b, 0, 255));
        uint32_t foam_rgb = ((uint32_t)clampi(foam_r, 0, 255) << 16) |
                            ((uint32_t)clampi(foam_g, 0, 255) << 8)  |
                            ((uint32_t)clampi(foam_b, 0, 255));
        int stride_bytes = t->stride * 2;

        bool kicked = aux_bridge_kick_gfx(t->w, t->h, stride_bytes,
                                          split, num_bands, sky_bottom_y,
                                          water_deep_565, spec_rgb, foam_rgb,
                                          t->band_counts, t->dl_count);

        double tc0 = r3d_mono_ms();
        r3d_raster_bands_core0(t, 0, kicked ? split : num_bands,
                               sky_bottom_y, water_deep_565,
                               spec_r, spec_g, spec_b,
                               foam_r, foam_g, foam_b);
        double core0_ms = r3d_mono_ms() - tc0;
        g_aux_bridge.last_core0_rast_ms = (float)core0_ms;

        if (kicked) {
            int core0_rows = split * (int)CORSAIR_BAND_H;
            if (core0_rows > t->h) core0_rows = t->h;
            aux_bridge_finish_gfx(stride_bytes, core0_rows);

            float wait_ms = g_aux_bridge.last_aux_wait_ms;
            if (wait_ms > 2.5f && split < max_split) {
                if (++s_imbalance >= 4) { g_aux_bridge.split_band = split + 1; s_imbalance = 0; }
            } else if (wait_ms < 0.25f && core0_ms > 5.0f && split > min_split) {
                if (--s_imbalance <= -4) { g_aux_bridge.split_band = split - 1; s_imbalance = 0; }
            } else {
                s_imbalance = 0;
            }
        }
    } else {
        r3d_raster_bands_core0(t, 0, num_bands, sky_bottom_y, water_deep_565,
                               spec_r, spec_g, spec_b,
                               foam_r, foam_g, foam_b);
    }
}
