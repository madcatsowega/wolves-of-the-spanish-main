#include "ocean.h"
#include "weather.h"
#include "world.h"
#include "island.h"
#include <stdlib.h>
#include <string.h>

static float g_ocean_time = 0.0f;

typedef struct {
    float dx, dz;
    float k;
    float amp;
    float speed;
    float steep;
} GerstnerWave;

static const GerstnerWave k_waves[4] = {
    {  0.766f,  0.643f, 0.120f, 0.88f, 1.05f, 0.52f },
    { -0.454f,  0.891f, 0.215f, 0.46f, 1.48f, 0.45f },
    {  0.940f, -0.342f, 0.410f, 0.21f, 2.15f, 0.38f },
    { -0.819f, -0.574f, 0.720f, 0.09f, 2.95f, 0.30f }
};

#define OCEAN_COLS  20
#define OCEAN_RINGS 17  /* 16 wave rings (1.6m..245m) + 1 far-sea horizon skirt (245m..1750m) */
static R3DVert g_grid[(OCEAN_RINGS + 1) * (OCEAN_COLS + 1)];

#define MAX_RAIN 110
typedef struct { float x, y, speed, len; } RainDrop;
static RainDrop g_rain[MAX_RAIN];

#define MAX_WIND_RIBBONS 22
typedef struct { float x, y, speed, len; } WindRibbon;
static WindRibbon g_wind_fx[MAX_WIND_RIBBONS];

void ocean_init(void) {
    g_ocean_time = 1.5f;
    for (int i = 0; i < MAX_RAIN; i++) {
        g_rain[i].x = (float)(rand() % R3D_MAX_W);
        g_rain[i].y = (float)(rand() % R3D_MAX_H);
        g_rain[i].speed = 230.0f + (float)(rand() % 140);
        g_rain[i].len = 6.0f + (float)(rand() % 9);
    }
    for (int i = 0; i < MAX_WIND_RIBBONS; i++) {
        g_wind_fx[i].x = (float)(rand() % R3D_MAX_W);
        g_wind_fx[i].y = (float)(16 + rand() % (R3D_MAX_H - 36));
        g_wind_fx[i].speed = 42.0f + (float)(rand() % 48);
        g_wind_fx[i].len = 7.0f + (float)(rand() % 10);
    }
}

void ocean_update(float dt) {
    g_ocean_time += dt * g_weather.wave_speed;
    if (g_weather.rain_amount > 0.05f) {
        int active = (int)(g_weather.rain_amount * MAX_RAIN);
        for (int i = 0; i < active; i++) {
            g_rain[i].y += g_rain[i].speed * dt;
            g_rain[i].x -= (65.0f + g_weather.wind_speed * 2.2f) * dt;
            if (g_rain[i].y >= R3D_MAX_H) {
                g_rain[i].y -= R3D_MAX_H;
                g_rain[i].x = (float)(rand() % (R3D_MAX_W + 60));
            }
            if (g_rain[i].x < -12.0f) g_rain[i].x += R3D_MAX_W + 24.0f;
        }
    }
    float wind_sc = clampf(g_weather.wind_speed / 14.0f, 0.4f, 2.6f);
    for (int i = 0; i < MAX_WIND_RIBBONS; i++) {
        g_wind_fx[i].x += g_wind_fx[i].speed * wind_sc * dt;
        g_wind_fx[i].y += (6.0f * wind_sc) * dt;
        if (g_wind_fx[i].x > (float)R3D_MAX_W + 14.0f) {
            g_wind_fx[i].x = -12.0f;
            g_wind_fx[i].y = (float)(16 + rand() % (R3D_MAX_H - 36));
        }
        if (g_wind_fx[i].y > (float)R3D_MAX_H - 18.0f) g_wind_fx[i].y = 18.0f;
    }
}

float ocean_get_time(void) {
    return g_ocean_time;
}

void ocean_sample_gerstner(float wx, float wz, Vec3 *out_pos, Vec3 *out_norm, float *out_foam) {
    float scale = g_weather.wave_amp;
    float t = g_ocean_time;

    float px = wx, py = 0.0f, pz = wz;
    float nx = 0.0f, ny = 1.0f, nz = 0.0f;
    float crest_acc = 0.0f;

    for (int i = 0; i < 4; i++) {
        const GerstnerWave *w = &k_waves[i];
        float a = w->amp * scale;
        float phase = w->k * (w->dx * wx + w->dz * wz) + w->speed * t;
        float s, c;
        fsincos(phase, &s, &c);

        float qa = w->steep * a;
        px += w->dx * qa * c;
        py += a * s;
        pz += w->dz * qa * c;

        float wa = w->k * a;
        nx -= w->dx * wa * c;
        nz -= w->dz * wa * c;
        ny -= w->steep * wa * s;

        if (s > 0.0f) crest_acc += s * w->steep;
    }

    if (out_pos) { out_pos->x = px; out_pos->y = py; out_pos->z = pz; }
    if (out_norm) {
        if (ny < 0.22f) ny = 0.22f;
        float inv_len = fast_rsqrtf(nx * nx + ny * ny + nz * nz);
        out_norm->x = nx * inv_len;
        out_norm->y = ny * inv_len;
        out_norm->z = nz * inv_len;
    }
    if (out_foam) {
        float storm_bias = (scale - 0.85f) * 0.48f;
        float f = (crest_acc * (0.76f + storm_bias) - 0.56f) * 2.3f;
        *out_foam = clampf(f, 0.0f, 1.0f);
    }
}

/* 2-iteration exact inverse-Gerstner height: solves displaced (wx, wz) -> exact visual wave height! */
float ocean_get_height(float wx, float wz) {
    float sx = wx, sz = wz;
    Vec3 p;
    for (int iter = 0; iter < 2; iter++) {
        ocean_sample_gerstner(sx, sz, &p, NULL, NULL);
        sx -= (p.x - wx);
        sz -= (p.z - wz);
    }
    ocean_sample_gerstner(sx, sz, &p, NULL, NULL);
    return p.y;
}

static void draw_lightning_bolt(R3DTarget *t, int start_x, int end_y, float flash) {
    if (flash < 0.25f) return;
    int x = start_x;
    uint32_t h = (uint32_t)(g_weather.lightning_x * 9973.0f) ^ 0x5A3C19U;
    for (int y = 0; y < end_y; y++) {
        if ((y & 3) == 0) {
            h = h * 1664525u + 1013904223u;
            int step = ((int)((h >> 24) % 5)) - 2;
            x = clampi(x + step, 4, t->w - 5);
        }
        rgb565_t *row = t->color + y * t->stride;
        row[x] = rgb565_pack(255, 255, 255);
        row[x - 1] = rgb565_blend(row[x - 1], 190, 225, 255, (int)(flash * 210.0f));
        row[x + 1] = rgb565_blend(row[x + 1], 190, 225, 255, (int)(flash * 210.0f));
        if ((y & 7) == 0) {
            r3d_bloom_add_disc(t, (float)x, (float)y, 9.0f, 195, 225, 255, flash * 0.95f);
        }
    }
}

int ocean_render_sky(R3DTarget *t, const Camera3D *cam) {
    const int w = t->w;
    const int h = t->h;
    const float inv_focal = 1.0f / cam->focal;
    const float cloud_drift = g_ocean_time * 0.14f;

    Vec3 sun_v = v3(
        v3_dot(g_weather.sun_dir, cam->right),
        v3_dot(g_weather.sun_dir, cam->up),
        v3_dot(g_weather.sun_dir, cam->forward)
    );
    bool sun_vis = (sun_v.z > 0.08f && g_weather.sun_disc_size > 0.05f);
    float sun_sx = 0.0f, sun_sy = 0.0f;
    if (sun_vis) {
        sun_sx = cam->half_w + (sun_v.x * cam->focal) / sun_v.z;
        sun_sy = cam->half_h - (sun_v.y * cam->focal) / sun_v.z;
    }

    Vec3 r_step = v3_scale(cam->right, inv_focal);
    Vec3 u_step = v3_scale(cam->up, -inv_focal);

    float yaw_base = cam->yaw;
    float flash = g_weather.lightning_flash;

    int horizon_y = (int)(cam->half_h + (cam->forward.y / (fabsf(cam->up.y) + 0.001f)) * cam->focal);
    int sky_bottom = clampi(horizon_y + 20, 0, h);

    for (int y = 0; y < sky_bottom; y += 2) {
        rgb565_t *row0 = t->color + y * t->stride;
        rgb565_t *row1 = (y + 1 < sky_bottom) ? (t->color + (y + 1) * t->stride) : NULL;
        const uint8_t *bayer0 = g_bayer4x4[y & 3];
        const uint8_t *bayer1 = g_bayer4x4[(y + 1) & 3];
        float dy = (float)y - cam->half_h;

        Vec3 row_ray = v3_add(cam->forward, v3_scale(u_step, dy));
        Vec3 ray_left = v3_add(row_ray, v3_scale(r_step, -cam->half_w));

        float inv_ray_mid = fast_rsqrtf(v3_dot(row_ray, row_ray) + 1e-5f);
        float elev_clamped = clampf(row_ray.y * inv_ray_mid, 0.0f, 1.0f);

        Vec3 base_col;
        if (elev_clamped < 0.26f) {
            float kt = elev_clamped * (1.0f / 0.26f);
            float smooth = kt * kt * (3.0f - 2.0f * kt);
            base_col = v3_lerp(g_weather.sky_horizon, g_weather.sky_mid, smooth);
        } else {
            float kt = (elev_clamped - 0.26f) * (1.0f / 0.74f);
            base_col = v3_lerp(g_weather.sky_mid, g_weather.sky_zenith, kt);
        }

        float cloud_inv_y = (elev_clamped > 0.035f) ? (1.0f / (elev_clamped + 0.08f)) : 12.0f;
        float cloud_fade = clampf((elev_clamped - 0.03f) * (1.0f / 0.14f), 0.0f, 1.0f);

        Vec3 cur_ray = ray_left;
        Vec3 r_step4 = v3_scale(r_step, 4.0f);
        float inv_rl_row = inv_ray_mid;

        /* Hoist linear per-step sky invariants out of the 4-px horizontal loop! */
        float sun_dot = (ray_left.x * g_weather.sun_dir.x +
                         ray_left.y * g_weather.sun_dir.y +
                         ray_left.z * g_weather.sun_dir.z) * inv_rl_row;
        float sun_dot_step = (r_step4.x * g_weather.sun_dir.x +
                              r_step4.y * g_weather.sun_dir.y +
                              r_step4.z * g_weather.sun_dir.z) * inv_rl_row;
        float mie_row_k = (0.28f + 0.55f * (1.0f - elev_clamped)) *
                          ((g_weather.sun_disc_size < 0.1f) ? 0.22f : 1.0f);

        bool do_clouds = (g_weather.cloud_cover > 0.05f && cloud_fade > 0.01f);
        float c_scale = cloud_inv_y * 0.48f;
        float cu = ray_left.x * c_scale + cloud_drift * 0.42f;
        float cv = ray_left.z * c_scale + cloud_drift * 0.20f;
        float dcu = r_step4.x * c_scale;
        float dcv = r_step4.z * c_scale;
        float belt = 0.06f * (1.0f - fabsf(elev_clamped - 0.28f) * 2.2f);
        if (belt < 0.0f) belt = 0.0f;
        float thresh = 1.00f - g_weather.cloud_cover * 0.76f;
        float storm_dark = 1.0f - g_weather.rain_amount * 0.34f;
        float csh_r = g_weather.cloud_shadow_col.x * storm_dark;
        float csh_g = g_weather.cloud_shadow_col.y * storm_dark;
        float csh_b = g_weather.cloud_shadow_col.z * (0.94f + 0.06f * storm_dark);
        float clit_dr = g_weather.cloud_lit_col.x - csh_r;
        float clit_dg = g_weather.cloud_lit_col.y - csh_g;
        float clit_db = g_weather.cloud_lit_col.z - csh_b;

        bool do_mw = (g_weather.star_intensity > 0.25f && elev_clamped > 0.14f);
        float mw_axis = (ray_left.x * 0.58f - ray_left.z * 0.52f + ray_left.y * 0.62f) * inv_rl_row - 0.18f;
        float mw_step = (r_step4.x * 0.58f - r_step4.z * 0.52f + r_step4.y * 0.62f) * inv_rl_row;
        float mw_base_a = g_weather.star_intensity * (1.0f - g_weather.cloud_cover * 0.85f) * 0.26f;
        float fl_row = (flash > 0.01f) ? (flash * (0.45f + 0.40f * elev_clamped)) : 0.0f;

        int b0_rb[4], b0_g[4], b1_rb[4], b1_g[4];
        for (int bi = 0; bi < 4; bi++) {
            b0_rb[bi] = ((int)bayer0[bi] >> 1) - 4;
            b0_g[bi]  = ((int)bayer0[bi] >> 2) - 2;
            b1_rb[bi] = ((int)bayer1[bi] >> 1) - 4;
            b1_g[bi]  = ((int)bayer1[bi] >> 2) - 2;
        }

        int prev_r = (int)base_col.x, prev_g = (int)base_col.y, prev_b = (int)base_col.z;
        for (int x = 0; x <= w; x += 4) {
            float r = base_col.x, g = base_col.y, b = base_col.z;

            if (sun_dot > 0.35f) {
                float sd = (sun_dot - 0.35f) * (1.0f / 0.65f);
                if (sd > 1.0f) sd = 1.0f;
                float mie = sd * sd * mie_row_k;
                r += (g_weather.sun_glow_col.x - r) * mie;
                g += (g_weather.sun_glow_col.y - g) * mie;
                b += (g_weather.sun_glow_col.z - b) * mie;
            }

            if (do_clouds) {
                /* 3-octave sculpted cumulus cloud banks with domain warp & puffy cauliflower tops */
                float warp = fsin(cu * 1.1f - cv * 0.9f) * 0.45f;
                float n1 = fsin((cu + warp) * 1.75f + cv * 0.65f) * fcos((cv - warp) * 1.45f - cu * 0.55f);
                float n2 = fsin(cu * 3.7f - cv * 2.9f + 1.4f + warp) * 0.42f;
                float n3 = fcos(cu * 7.2f + cv * 5.8f - cloud_drift * 0.6f) * 0.18f;
                float dens = (n1 * 0.92f + n2 + n3) * 0.48f + 0.50f + belt;
                if (dens > thresh) {
                    float depth = dens - thresh;
                    float c_alpha = clampf(depth * 2.85f, 0.0f, 0.93f) * cloud_fade;
                    float top_hi = clampf(n2 * 0.85f + n3 * 1.2f + 0.36f, 0.0f, 1.0f);
                    float sun_lit = clampf(0.28f + sun_dot * 0.52f + top_hi * 0.42f - depth * 0.35f, 0.0f, 1.0f);
                    float cr = csh_r + clit_dr * sun_lit;
                    float cg = csh_g + clit_dg * sun_lit;
                    float cb = csh_b + clit_db * sun_lit;
                    if (sun_dot > 0.68f && depth < 0.24f) {
                        float edge = (1.0f - depth * 4.1f) * ((sun_dot - 0.68f) * 3.1f);
                        if (edge > 0.75f) edge = 0.75f;
                        float es = edge * 0.65f;
                        cr += (g_weather.sun_glow_col.x - cr) * es;
                        cg += (g_weather.sun_glow_col.y - cg) * es;
                        cb += (g_weather.sun_glow_col.z - cb) * es;
                    }
                    r += (cr - r) * c_alpha;
                    g += (cg - g) * c_alpha;
                    b += (cb - b) * c_alpha;
                }
            }

            if (do_mw) {
                float mw_d = fabsf(mw_axis);
                if (mw_d < 0.24f) {
                    float mw = 1.0f - mw_d * (1.0f / 0.24f);
                    float wisps = 0.65f + 0.35f * fsin((cur_ray.x + cur_ray.z) * inv_rl_row * 14.0f);
                    float mw_a = mw * mw * wisps * mw_base_a;
                    r += (132.0f - r) * mw_a;
                    g += (148.0f - g) * mw_a;
                    b += (208.0f - b) * mw_a;
                }
            }

            if (fl_row > 0.0f) {
                r += (235.0f - r) * fl_row;
                g += (245.0f - g) * fl_row;
                b += (255.0f - b) * fl_row;
            }

            int nr = (int)r, ng = (int)g, nb = (int)b;
            if (x > 0) {
                int x0 = x - 4;
                int x1 = (x < w) ? x : w;
                int dr = (nr - prev_r) >> 2;
                int dg = (ng - prev_g) >> 2;
                int db = (nb - prev_b) >> 2;
                int cr = prev_r, cg = prev_g, cb = prev_b;
                for (int px = x0; px < x1; px++) {
                    int bidx = px & 3;
                    int ri = cr + b0_rb[bidx];
                    int gi = cg + b0_g[bidx];
                    int bi = cb + b0_rb[bidx];
                    if (__builtin_expect((unsigned)(ri | gi | bi) > 255U, 0)) {
                        if ((unsigned)ri > 255U) ri = (ri < 0) ? 0 : 255;
                        if ((unsigned)gi > 255U) gi = (gi < 0) ? 0 : 255;
                        if ((unsigned)bi > 255U) bi = (bi < 0) ? 0 : 255;
                    }
                    row0[px] = (rgb565_t)(((ri & 0xF8) << 8) | ((gi & 0xFC) << 3) | (bi >> 3));
                    if (row1) {
                        int r1 = cr + b1_rb[bidx];
                        int g1 = cg + b1_g[bidx];
                        int b1 = cb + b1_rb[bidx];
                        if (__builtin_expect((unsigned)(r1 | g1 | b1) > 255U, 0)) {
                            if ((unsigned)r1 > 255U) r1 = (r1 < 0) ? 0 : 255;
                            if ((unsigned)g1 > 255U) g1 = (g1 < 0) ? 0 : 255;
                            if ((unsigned)b1 > 255U) b1 = (b1 < 0) ? 0 : 255;
                        }
                        row1[px] = (rgb565_t)(((r1 & 0xF8) << 8) | ((g1 & 0xFC) << 3) | (b1 >> 3));
                    }
                    cr += dr; cg += dg; cb += db;
                }
            }
            prev_r = nr; prev_g = ng; prev_b = nb;
            sun_dot += sun_dot_step;
            cu += dcu;
            cv += dcv;
            mw_axis += mw_step;
            cur_ray.x += r_step4.x;
            cur_ray.z += r_step4.z;
        }

        if (g_weather.star_intensity > 0.05f && elev_clamped > 0.08f) {
            int sy_hash = (int)(cam->pitch * 180.0f) + y;
            int yaw_off = (int)(yaw_base * 180.0f);
            float st_base = g_weather.star_intensity * clampf((elev_clamped - 0.08f) * 3.8f, 0.0f, 1.0f);
            float tw_t = g_ocean_time * 3.2f;
            for (int x = 0; x < w; x++) {
                uint32_t sh = ((uint32_t)(yaw_off + x) * 73856093u) ^ ((uint32_t)sy_hash * 19349663u);
                if ((sh & 191u) == 0u) {
                    /* Subtle atmospheric star twinkle + realistic sapphire / ivory / golden-amber hues */
                    float tw = 0.72f + 0.28f * fsin(tw_t + (float)((sh >> 8) & 63u) * 0.45f);
                    int alpha = (int)(st_base * tw * (155.0f + (float)((sh >> 14) & 95u)));
                    if (alpha > 255) alpha = 255;
                    int sr = (sh & 512u) ? 255 : ((sh & 1024u) ? 255 : 196);
                    int sg = (sh & 512u) ? 246 : ((sh & 1024u) ? 218 : 222);
                    int sb = (sh & 512u) ? 255 : ((sh & 1024u) ? 168 : 255);
                    row0[x] = rgb565_blend(row0[x], sr, sg, sb, alpha);
                    /* Bright navigational stars (Sirius / Polaris) get a subtle 3-pixel sparkle cross */
                    if ((sh & 4095u) == 0u && x > 0 && x + 1 < w) {
                        int ha = alpha >> 1;
                        row0[x - 1] = rgb565_blend(row0[x - 1], sr, sg, sb, ha);
                        row0[x + 1] = rgb565_blend(row0[x + 1], sr, sg, sb, ha);
                        if (row1) row1[x] = rgb565_blend(row1[x], sr, sg, sb, ha);
                    }
                }
            }
        }
    }

    if (sun_vis) {
        float rad = (7.5f * g_weather.sun_disc_size) * ((float)w / 320.0f);
        float glow_rad = rad * 2.8f;
        int x0 = clampi((int)(sun_sx - glow_rad), 0, w - 1);
        int x1 = clampi((int)(sun_sx + glow_rad), 0, w - 1);
        int y0 = clampi((int)(sun_sy - glow_rad), 0, clampi(horizon_y + 4, 0, h - 1));
        int y1 = clampi((int)(sun_sy + glow_rad), 0, clampi(horizon_y + 4, 0, h - 1));
        float r2_core = rad * rad;
        float r2_glow = glow_rad * glow_rad;
        bool is_moon = (g_weather.star_intensity > 0.5f);

        for (int y = y0; y <= y1; y++) {
            float dy = (float)y - sun_sy;
            rgb565_t *row = t->color + y * t->stride;
            for (int x = x0; x <= x1; x++) {
                float dx = (float)x - sun_sx;
                float d2 = dx * dx + dy * dy;
                if (d2 <= r2_core) {
                    if (is_moon) {
                        /* Shaded Silver Moon with subtle lunar maria & soft limb darkening */
                        float nx = dx / (rad + 0.001f);
                        float ny = dy / (rad + 0.001f);
                        float limb = 1.0f - (nx * nx + ny * ny) * 0.14f;
                        float maria = 0.90f + 0.10f * fsin(nx * 4.8f + ny * 2.6f) * fcos(ny * 4.2f - nx * 2.1f);
                        float cres = (nx < -0.52f) ? 0.72f : 1.0f;
                        float sh = clampf(limb * maria * cres, 0.58f, 1.0f);
                        row[x] = rgb565_pack((int)(234 * sh), (int)(244 * sh), (int)(255 * sh));
                    } else {
                        row[x] = rgb565_pack(255, 254, 240);
                    }
                } else if (d2 <= r2_glow) {
                    float f = 1.0f - (d2 - r2_core) / (r2_glow - r2_core);
                    int a = (int)(f * f * (is_moon ? 148.0f : 215.0f));
                    row[x] = rgb565_blend(row[x],
                                          (int)g_weather.sun_glow_col.x,
                                          (int)g_weather.sun_glow_col.y,
                                          (int)g_weather.sun_glow_col.z, a);
                }
            }
        }

        r3d_bloom_add_disc(t, sun_sx, sun_sy, rad * 3.6f,
                           (int)g_weather.sun_glow_col.x,
                           (int)g_weather.sun_glow_col.y,
                           (int)g_weather.sun_glow_col.z,
                           is_moon ? 0.68f : 1.12f);
        if (!is_moon && g_weather.sun_elevation < 0.36f) {
            /* Warm sunset horizon glow + subtle horizontal anamorphic sun-glare & bokeh flare orbs! */
            r3d_bloom_add_disc(t, sun_sx - rad * 2.5f, (float)horizon_y - 2.0f, rad * 4.2f,
                               255, 130, 42, 0.54f);
            r3d_bloom_add_disc(t, sun_sx + rad * 2.5f, (float)horizon_y - 2.0f, rad * 4.2f,
                               255, 130, 42, 0.54f);
            /* Anamorphic golden streak across the sun disc */
            float streak_y = clampf(sun_sy, 4.0f, (float)(horizon_y - 1));
            r3d_bloom_add_disc(t, sun_sx - rad * 4.0f, streak_y, rad * 2.2f, 255, 182, 86, 0.28f);
            r3d_bloom_add_disc(t, sun_sx + rad * 4.0f, streak_y, rad * 2.2f, 255, 182, 86, 0.28f);
            /* Subtle warm translucent bokeh orbs opposite sun through screen center */
            float fx = cam->half_w - sun_sx;
            float fy = cam->half_h - sun_sy;
            r3d_bloom_add_disc(t, cam->half_w + fx * 0.42f, cam->half_h + fy * 0.42f, rad * 1.45f,
                               255, 196, 118, 0.22f);
            r3d_bloom_add_disc(t, cam->half_w + fx * 0.85f, cam->half_h + fy * 0.85f, rad * 0.95f,
                               255, 152, 88, 0.18f);
        }
    }

    if (flash > 0.25f) {
        draw_lightning_bolt(t, (int)(g_weather.lightning_x * (float)w), clampi(horizon_y, 20, h - 1), flash);
    }
    return sky_bottom;
}

/* Soft crepuscular sun-shafts angling down from the sun through sunset/tropical clouds! */
void ocean_render_godrays(R3DTarget *t, const Camera3D *cam) {
    if (g_weather.sun_disc_size < 0.25f || g_weather.star_intensity > 0.4f) return;
    Vec3 sun_v = v3(
        v3_dot(g_weather.sun_dir, cam->right),
        v3_dot(g_weather.sun_dir, cam->up),
        v3_dot(g_weather.sun_dir, cam->forward)
    );
    if (sun_v.z < 0.22f) return;

    /* Anchor 4 volumetric light beams 165m out toward the sun (depth-tested cleanly behind ships/island!) */
    Vec3 sun_anchor = v3_add(cam->pos, v3_scale(g_weather.sun_dir, 165.0f));
    float ray_alpha = (g_weather.sun_elevation < 0.32f) ? 46.0f : 26.0f;
    float sway = fsin(g_ocean_time * 0.45f) * 3.5f;

    static const float ang_off[4] = { -28.0f, -10.0f, 11.0f, 29.0f };
    for (int i = 0; i < 4; i++) {
        float off = ang_off[i] + sway * ((i & 1) ? 0.6f : -0.6f);
        Vec3 top_p = v3_add(sun_anchor, v3_scale(cam->right, off * 0.18f));
        Vec3 bot_c = v3(sun_anchor.x + cam->right.x * off, -2.0f, sun_anchor.z + cam->right.z * off);
        Vec3 spread = v3_scale(cam->right, 7.5f + (float)(i & 1) * 3.0f);

        R3DVert v0, v1, v2;
        v0.view = camera3d_world_to_view(cam, top_p);
        v1.view = camera3d_world_to_view(cam, v3_sub(bot_c, spread));
        v2.view = camera3d_world_to_view(cam, v3_add(bot_c, spread));
        v0.r = g_weather.sun_glow_col.x; v0.g = g_weather.sun_glow_col.y; v0.b = g_weather.sun_glow_col.z;
        v1.r = g_weather.sun_glow_col.x * 0.15f; v1.g = g_weather.sun_glow_col.y * 0.12f; v1.b = g_weather.sun_glow_col.z * 0.08f;
        v2.r = v1.r; v2.g = v1.g; v2.b = v1.b;
        r3d_draw_tri_alpha(t, cam, v0, v1, v2, (int)ray_alpha, true);
    }
}

void ocean_render_water(R3DTarget *t, const Camera3D *cam, const OceanSceneHints *hints) {
    const float half_fov_pad = cam->fov_x * 0.72f + 0.25f;
    const float min_r = 1.6f;
    const float max_r = 235.0f;

    float sh_fx[OCEAN_MAX_SHIPS], sh_fz[OCEAN_MAX_SHIPS], sh_rx[OCEAN_MAX_SHIPS], sh_rz[OCEAN_MAX_SHIPS];
    float wk_min_x[OCEAN_MAX_SHIPS], wk_max_x[OCEAN_MAX_SHIPS];
    float wk_min_z[OCEAN_MAX_SHIPS], wk_max_z[OCEAN_MAX_SHIPS];
    int nships = hints ? hints->ship_count : 0;
    if (nships > OCEAN_MAX_SHIPS) nships = OCEAN_MAX_SHIPS;
    for (int s = 0; s < nships; s++) {
        sh_fx[s] = sinf(hints->ships[s].yaw);
        sh_fz[s] = cosf(hints->ships[s].yaw);
        sh_rx[s] = sh_fz[s];
        sh_rz[s] = -sh_fx[s];
        float mnx = 1e9f, mxx = -1e9f, mnz = 1e9f, mxz = -1e9f;
        for (int wi = 0; wi < hints->ships[s].wake_count; wi++) {
            float x = hints->ships[s].wake[wi].x;
            float z = hints->ships[s].wake[wi].z;
            float r = 2.4f + hints->ships[s].wake[wi].age * 5.2f;
            if (x - r < mnx) mnx = x - r;
            if (x + r > mxx) mxx = x + r;
            if (z - r < mnz) mnz = z - r;
            if (z + r > mxz) mxz = z + r;
        }
        wk_min_x[s] = mnx; wk_max_x[s] = mxx;
        wk_min_z[s] = mnz; wk_max_z[s] = mxz;
    }

    float fog_start = g_weather.fog_start;
    float fog_inv_range = 1.0f / (g_weather.fog_end - fog_start + 1.0f);
    float flash = g_weather.lightning_flash;
    float muzzle = g_weather.muzzle_flash;
    Vec3 sun = g_weather.sun_dir;

    float base_yaw = cam->yaw;
    float origin_x = cam->pos.x - sinf(base_yaw) * 2.5f;
    float origin_z = cam->pos.z - cosf(base_yaw) * 2.5f;

    /* Tile-aligned UV base (multiple of 64) prevents 16.16 int32 overflow across the 24 km Caribbean! */
    float uv_base_u = floorf((cam->pos.x * 3.4f) * (1.0f / 64.0f)) * 64.0f;
    float uv_base_v = floorf((cam->pos.z * 3.4f) * (1.0f / 64.0f)) * 64.0f;

    float ring_dist[OCEAN_RINGS + 1];
    for (int r = 0; r < OCEAN_RINGS; r++) {
        float ft = (float)r / (float)(OCEAN_RINGS - 1);
        /* Pack finer rings into 1.6m..85m foreground to eliminate affine UV/Gouraud warp! */
        ring_dist[r] = min_r + (max_r - min_r) * (ft * ft * (0.20f + 0.80f * ft));
    }
    /* Far-sea horizon skirt stretches past every distant horizon island (1,750m) -> ZERO floating islands! */
    ring_dist[OCEAN_RINGS] = 1750.0f;

    float col_step = (2.0f * half_fov_pad) / (float)OCEAN_COLS;
    float col_sin[2][OCEAN_COLS + 1];
    float col_cos[2][OCEAN_COLS + 1];
    for (int st = 0; st < 2; st++) {
        float stag = st ? (col_step * 0.45f) : 0.0f;
        for (int c = 0; c <= OCEAN_COLS; c++) {
            float fc = ((float)c / (float)OCEAN_COLS) * 2.0f - 1.0f;
            float ang = base_yaw + fc * half_fov_pad + ((c > 0 && c < OCEAN_COLS) ? stag : 0.0f);
            fsincos(ang, &col_sin[st][c], &col_cos[st][c]);
        }
    }

    /* Hoist 4-wave Gerstner per-frame invariants out of the 378-vertex loop! */
    float gw_kdx[4], gw_kdz[4], gw_wt[4], gw_amp[4], gw_qax[4], gw_qaz[4], gw_wax[4], gw_waz[4], gw_was[4], gw_st[4];
    float wave_scale = g_weather.wave_amp;
    float wave_t = g_ocean_time;
    float foam_k = 0.76f + (wave_scale - 0.85f) * 0.48f;
    for (int i = 0; i < 4; i++) {
        const GerstnerWave *w = &k_waves[i];
        float a  = w->amp * wave_scale;
        float qa = w->steep * a;
        float wa = w->k * a;
        gw_kdx[i] = w->k * w->dx;
        gw_kdz[i] = w->k * w->dz;
        gw_wt[i]  = w->speed * wave_t;
        gw_amp[i] = a;
        gw_qax[i] = w->dx * qa;
        gw_qaz[i] = w->dz * qa;
        gw_wax[i] = w->dx * wa;
        gw_waz[i] = w->dz * wa;
        gw_was[i] = w->steep * wa;
        gw_st[i]  = w->steep;
    }
    float inv_wave_145 = 1.0f / (wave_scale * 1.45f + 0.1f);
    float inv_wave_115 = 1.0f / (wave_scale * 1.15f + 0.1f);
    float spec_mult    = (g_weather.sun_disc_size > 0.05f) ? 260.0f : 72.0f;
    bool  has_island_reef = (hints && hints->island_radius > 1.0f);
    float max_isl_r2 = has_island_reef ? ((hints->island_radius * 1.62f + 74.0f) * (hints->island_radius * 1.62f + 74.0f)) : 0.0f;

    for (int r = 0; r <= OCEAN_RINGS; r++) {
        float dist = ring_dist[r];
        bool is_skirt = (r == OCEAN_RINGS);
        float horizon_damp = is_skirt ? 0.0f : (1.0f - clampf((dist - 125.0f) * 0.01f, 0.0f, 1.0f));
        int st_idx = (!is_skirt && (r & 1)) ? 1 : 0;

        for (int c = 0; c <= OCEAN_COLS; c++) {
            float wx = origin_x + col_sin[st_idx][c] * dist;
            float wz = origin_z + col_cos[st_idx][c] * dist;

            if (is_skirt) {
                /* Outermost far-sea horizon skirt always uses fog_col & 0 spec/foam: skip all wave/lighting math! */
                R3DVert *gv = &g_grid[r * (OCEAN_COLS + 1) + c];
                gv->view = camera3d_world_to_view(cam, v3(wx, 0.0f, wz));
                if (gv->view.z >= 0.75f) {
                    float iz = 1.0f / gv->view.z;
                    gv->inv_z = iz;
                    gv->sx = cam->half_w + gv->view.x * cam->focal * iz;
                    gv->sy = cam->half_h - gv->view.y * cam->focal * iz;
                }
                gv->r = clampf(g_weather.fog_col.x, 0.0f, 255.0f);
                gv->g = clampf(g_weather.fog_col.y, 0.0f, 255.0f);
                gv->b = clampf(g_weather.fog_col.z, 0.0f, 255.0f);
                gv->u = 0.0f; gv->v = 0.0f; gv->spec = 0.0f; gv->foam = 0.0f;
                continue;
            }

            Vec3 wp, wn;
            float foam = 0.0f;
            if (horizon_damp > 0.02f) {
                float px = wx, py = 0.0f, pz = wz;
                float nx = 0.0f, ny = 1.0f, nz = 0.0f;
                float crest_acc = 0.0f;
                for (int wi = 0; wi < 4; wi++) {
                    float s, cv;
                    fsincos(gw_kdx[wi] * wx + gw_kdz[wi] * wz + gw_wt[wi], &s, &cv);
                    px += gw_qax[wi] * cv;
                    py += gw_amp[wi] * s;
                    pz += gw_qaz[wi] * cv;
                    nx -= gw_wax[wi] * cv;
                    nz -= gw_waz[wi] * cv;
                    ny -= gw_was[wi] * s;
                    if (s > 0.0f) crest_acc += s * gw_st[wi];
                }
                if (ny < 0.22f) ny = 0.22f;
                float inv_nl = fast_rsqrtf(nx * nx + ny * ny + nz * nz);
                nx *= inv_nl; ny *= inv_nl; nz *= inv_nl;
                wp.x = wx + (px - wx) * horizon_damp;
                wp.y = py * horizon_damp;
                wp.z = wz + (pz - wz) * horizon_damp;
                float bnx = nx * horizon_damp;
                float bny = 1.0f + (ny - 1.0f) * horizon_damp;
                float bnz = nz * horizon_damp;
                float inv_bn = fast_rsqrtf(bnx * bnx + bny * bny + bnz * bnz);
                wn = v3(bnx * inv_bn, bny * inv_bn, bnz * inv_bn);
                foam = clampf((crest_acc * foam_k - 0.56f) * 2.3f, 0.0f, 1.0f) * horizon_damp;
            } else {
                wp = v3(wx, 0.0f, wz);
                wn = v3(0.0f, 1.0f, 0.0f);
                foam = 0.0f;
            }

            /* Hull water-displacement cutout: gently depress vertices inside ANY ship's beam
             * so ocean triangles hug the copper hull outside and NEVER clip through the wooden deck! */
            float hull_dip = 0.0f;
            for (int si = 0; si < nships; si++) {
                const OceanShipHint *sh = &hints->ships[si];
                float sdx = wp.x - sh->pos.x;
                float sdz = wp.z - sh->pos.z;
                if (sdx * sdx + sdz * sdz < 110.0f) {
                    float along  = sdx * sh_fx[si] + sdz * sh_fz[si];
                    float across = fabsf(sdx * sh_rx[si] + sdz * sh_rz[si]);
                    float hl = sh->length * 0.44f;
                    float hb = sh->beam * 0.44f;
                    if (fabsf(along) < hl && across < hb) {
                        float ax = 1.0f - across / hb;
                        float az = 1.0f - fabsf(along) / hl;
                        float dip = ax * az * 1.55f;
                        if (dip > hull_dip) hull_dip = dip;
                    }
                }
            }
            wp.y -= hull_dip;

            Vec3 to_cam = v3_sub(cam->pos, wp);
            float cam_d2 = v3_dot(to_cam, to_cam) + 1e-4f;
            float inv_cd = fast_rsqrtf(cam_d2);
            float cam_dist = cam_d2 * inv_cd;
            Vec3 V = v3_scale(to_cam, inv_cd);

            /* 1. Deep sapphire trough -> tropical turquoise mid */
            float h_norm = clampf((wp.y * inv_wave_145) * 0.5f + 0.5f, 0.0f, 1.0f);
            Vec3 col = v3_lerp(g_weather.water_deep, g_weather.water_mid, h_norm);

            /* 2. Crystal turquoise shallow shoals + vibrant submerged Coral Reef shelves & breaking surf! */
            if (has_island_reef) {
                float idx = wp.x - hints->island_pos.x;
                float idz = wp.z - hints->island_pos.z;
                float id2 = idx * idx + idz * idz;
                if (id2 < max_isl_r2) {
                    float idist = id2 * fast_rsqrtf(id2 + 1e-4f);
                    float ang_i = atan2f(idx, idz);
                    float coast_r = hints->island_radius;
                    float reef = 0.0f;
                    if (g_island.visible && g_island.world_idx >= 0 && g_island.world_idx < g_world.island_count) {
                        const WorldPort *wp_isl = &g_world.ports[g_island.world_idx];
                        coast_r = world_island_coast_r(wp_isl, ang_i);
                        reef = world_island_reef_strength(wp_isl, ang_i, idist - coast_r);
                    }
                    float shore = idist - coast_r;
                    if ((shore < 28.0f && shore > -4.0f) || reef > 0.06f) {
                        float shoal = (shore < 28.0f) ? (1.0f - clampf(shore * (1.0f / 28.0f), 0.0f, 1.0f)) : 0.0f;
                        float shallow_f = (reef > shoal) ? reef : shoal;
                        /* Translucent sandy seabed & warm amber/rose/teal coral reef heads! */
                        float coral = fsin(wp.x * 0.28f + wp.z * 0.19f) * fcos(wp.z * 0.31f - wp.x * 0.17f);
                        float coral2 = fsin(wp.x * 0.55f - wp.z * 0.47f);
                        Vec3 shoal_col = g_weather.water_subsurface;
                        if (g_weather.star_intensity < 0.35f && g_weather.rain_amount < 0.35f) {
                            if (shore < 10.0f) {
                                /* Golden sand glowing through shallow clear water */
                                Vec3 sand_glow = v3(148.0f, 214.0f, 168.0f);
                                shoal_col = v3_lerp(shoal_col, sand_glow, (1.0f - clampf(shore * 0.1f, 0.0f, 1.0f)) * 0.65f);
                            }
                            if (reef > 0.14f) {
                                /* Vibrant submerged Caribbean coral heads (warm ochre/rose-coral & emerald sea-fans!) */
                                if (coral > 0.18f) {
                                    Vec3 coral_col = (coral2 > 0.15f) ? v3(168.0f, 108.0f, 88.0f) : v3(132.0f, 128.0f, 74.0f);
                                    shoal_col = v3_lerp(shoal_col, coral_col, clampf((coral - 0.18f) * 1.15f * reef, 0.0f, 0.72f));
                                } else if (coral < -0.25f) {
                                    shoal_col = v3_lerp(shoal_col, v3(16.0f, 76.0f, 92.0f), clampf((-coral - 0.25f) * 0.95f * reef, 0.0f, 0.65f));
                                }
                            } else if (coral > 0.35f) {
                                shoal_col = v3_lerp(shoal_col, v3(18.0f, 62.0f, 78.0f), (coral - 0.35f) * 0.85f);
                            }
                        }
                        col = v3_lerp(col, shoal_col, clampf(shallow_f * 0.78f, 0.0f, 0.85f));
                        /* Breaking white shoreline surf + treacherous reef-shelf whitewater! */
                        if (shore < 5.2f) {
                            float surf = 1.0f - clampf(fabsf(shore - 1.4f) * (1.0f / 3.8f), 0.0f, 1.0f);
                            float pulse = 0.62f + 0.38f * fsin(g_ocean_time * 2.4f + idist * 0.5f);
                            foam = clampf(foam + surf * pulse * 0.95f, 0.0f, 1.0f);
                        }
                        if (reef > 0.42f) {
                            float rsurf = clampf((reef - 0.42f) * 1.75f, 0.0f, 1.0f);
                            float rpulse = 0.45f + 0.55f * fsin(g_ocean_time * 3.1f - idist * 0.38f + ang_i * 4.0f);
                            foam = clampf(foam + rsurf * rpulse * 0.88f, 0.0f, 1.0f);
                        }
                    }
                }
            }

            /* 3. Subsurface Scattering — backlit emerald/cyan glow through thin wave crests! */
            float back_scatter = clampf(-(V.x * sun.x + V.y * sun.y + V.z * sun.z) * 0.5f + 0.5f, 0.0f, 1.0f);
            float sss = clampf(wp.y * inv_wave_115, 0.0f, 1.0f);
            sss = sss * sss * (0.35f + 0.65f * back_scatter) * (1.0f - clampf(cam_dist * (1.0f / 95.0f), 0.0f, 1.0f));
            col = v3_lerp(col, g_weather.water_subsurface, sss * 0.80f);

            /* 4. Schlick Fresnel Sky Reflection */
            float ndotv = clampf(v3_dot(wn, V), 0.0f, 1.0f);
            float om = 1.0f - ndotv;
            float fresnel = 0.06f + 0.78f * (om * om * om);
            Vec3 sky_ref = g_weather.sky_horizon;
            float sun_az = clampf(-(V.x * sun.x + V.y * sun.y + V.z * sun.z), 0.0f, 1.0f);
            sky_ref = v3_lerp(sky_ref, g_weather.sun_glow_col, sun_az * sun_az * 0.45f);
            col = v3_lerp(col, sky_ref, fresnel * 0.82f);

            /* 5. Smooth Blinn-Phong Sun/Moon Specular (ndoth^12 per-vertex -> per-pixel ripple tex sharpens glints!) */
            Vec3 H = v3_norm(v3_add(sun, V));
            float ndoth = clampf(v3_dot(wn, H), 0.0f, 1.0f);
            float sp2 = ndoth * ndoth;
            float sp4 = sp2 * sp2;
            float sp12 = sp4 * sp4 * sp4;
            float spec_val = sp12 * spec_mult;

            if (spec_val > 150.0f && cam_dist < 140.0f && ((r + c) & 1) == 0) {
                Vec3 vp_tmp = camera3d_world_to_view(cam, wp);
                if (vp_tmp.z > 2.0f) {
                    float sx = cam->half_w + (vp_tmp.x * cam->focal) / vp_tmp.z;
                    float sy = cam->half_h - (vp_tmp.y * cam->focal) / vp_tmp.z;
                    float bstr = clampf((spec_val - 150.0f) / 140.0f, 0.0f, 1.0f) * 0.50f;
                    r3d_bloom_add_disc(t, sx, sy, 6.0f,
                                       (int)g_weather.water_spec_col.x,
                                       (int)g_weather.water_spec_col.y,
                                       (int)g_weather.water_spec_col.z, bstr);
                }
            }

            /* 6. Per-Ship Hull Shadow, Bow Wave, Curved Trailing V-Wakes & Shimmering Lantern Reflections */
            if (cam_dist < 105.0f) {
                for (int si = 0; si < nships; si++) {
                    const OceanShipHint *sh = &hints->ships[si];
                    float sdx = wp.x - sh->pos.x;
                    float sdz = wp.z - sh->pos.z;
                    float sd2 = sdx * sdx + sdz * sdz;

                    if (sd2 < 240.0f) {
                        float along  = sdx * sh_fx[si] + sdz * sh_fz[si];
                        float across = fabsf(sdx * sh_rx[si] + sdz * sh_rz[si]);
                        float hl = sh->length * 0.54f;
                        float hb = sh->beam * 0.72f;

                        /* Ambient hull water shadow */
                        if (fabsf(along) < hl && across < hb) {
                            float sh_f = (1.0f - fabsf(along) / hl) * (1.0f - across / hb);
                            col = v3_scale(col, 1.0f - sh_f * 0.44f);
                        }

                        /* Foaming bow wave & waterline collar */
                        if (sh->speed > 0.6f && along > hl * 0.20f && along < hl + 4.8f) {
                            float bt = (along - hl * 0.20f) / (hl * 0.80f + 4.8f);
                            float bw = sh->beam * 0.40f + (1.0f - bt) * 3.0f;
                            if (across < bw) {
                                float bf = 1.0f - fabsf(across - bw * 0.55f) / (bw * 0.62f);
                                if (bf > 0.0f) {
                                    foam = clampf(foam + bf * (1.0f - bt * 0.65f) * 0.92f, 0.0f, 1.0f);
                                }
                            }
                        }

                        /* Shimmering warm lantern reflections */
                        if (g_weather.lanterns_on && sh->lantern_count > 0) {
                            float glow = 0.0f;
                            for (int li = 0; li < sh->lantern_count; li++) {
                                float ldx = wp.x - sh->lantern_pos[li].x;
                                float ldz = wp.z - sh->lantern_pos[li].z;
                                float d2 = ldx * ldx + ldz * ldz + 6.0f;
                                if (d2 < 85.0f) {
                                    float wave_shimmer = clampf(0.45f + wn.x * 1.1f + wn.z * 0.8f, 0.10f, 1.15f);
                                    float weight = (li == 0) ? 2.4f : 0.72f;
                                    glow += (weight / d2) * wave_shimmer;
                                }
                            }
                            if (glow > 0.015f) {
                                glow = clampf(glow, 0.0f, 0.50f);
                                col.x += (255.0f - col.x) * glow * 0.85f;
                                col.y += (148.0f - col.y) * glow * 0.68f;
                                col.z += (38.0f  - col.z) * glow * 0.30f;
                                spec_val += glow * 48.0f;
                            }
                        }
                    }

                    /* Curved trailing breadcrumb V-Wake foam ribbon (fast AABB culled!) */
                    if (sh->wake_count > 0 &&
                        wp.x >= wk_min_x[si] && wp.x <= wk_max_x[si] &&
                        wp.z >= wk_min_z[si] && wp.z <= wk_max_z[si]) {
                        for (int wi = 0; wi < sh->wake_count; wi++) {
                            const OceanWakePt *wk = &sh->wake[wi];
                            float dx = wp.x - wk->x;
                            float dz = wp.z - wk->z;
                            float wd2 = dx * dx + dz * dz;
                            float rad = 2.4f + wk->age * 5.2f;
                            if (wd2 < rad * rad) {
                                float dist_w = wd2 * fast_rsqrtf(wd2 + 0.05f);
                                float edge = dist_w / rad;
                                /* Brighter twin V-arms on edges + soft center wash */
                                float arm = 0.45f + 0.55f * edge;
                                float wf = (1.0f - wk->age) * (1.0f - edge * edge) * arm * clampf(wk->speed / 6.5f, 0.25f, 1.0f);
                                foam = clampf(foam + wf * 0.95f, 0.0f, 1.0f);
                            }
                        }
                    }
                }
            }

            /* 7. Cannon Muzzle Flash golden glow across nearby water */
            if (muzzle > 0.02f) {
                float mdx = wp.x - g_weather.muzzle_pos.x;
                float mdz = wp.z - g_weather.muzzle_pos.z;
                float d2 = mdx * mdx + mdz * mdz + 18.0f;
                if (d2 < 450.0f) {
                    float mg = clampf((28.0f / d2) * muzzle, 0.0f, 0.52f);
                    col.x += (255.0f - col.x) * mg;
                    col.y += (178.0f - col.y) * mg * 0.82f;
                    col.z += (52.0f  - col.z) * mg * 0.38f;
                }
            }

            /* 8. Hurricane lightning flash */
            if (flash > 0.01f) {
                float lf = flash * 0.62f;
                col.x += (220.0f - col.x) * lf;
                col.y += (238.0f - col.y) * lf;
                col.z += (255.0f - col.z) * lf;
            }

            /* 9. Atmospheric distance fog (outermost far-sea skirt melts seamlessly into horizon haze!) */
            if (is_skirt) {
                col = g_weather.fog_col;
                spec_val = 0.0f;
                foam = 0.0f;
            } else if (cam_dist > fog_start) {
                float ft = clampf((cam_dist - fog_start) * fog_inv_range, 0.0f, 1.0f);
                ft = ft * ft;
                col = v3_lerp(col, g_weather.fog_col, ft);
                spec_val *= (1.0f - ft);
                foam *= (1.0f - ft);
            }

            /* Subtle base-foam brightening + pass crisp lacy cellular foam mask to per-pixel shader! */
            if (foam > 0.05f) {
                col = v3_lerp(col, g_weather.water_foam, foam * 0.28f);
            }

            R3DVert *gv = &g_grid[r * (OCEAN_COLS + 1) + c];
            gv->view = camera3d_world_to_view(cam, wp);
            if (gv->view.z >= 0.75f) {
                float iz = 1.0f / gv->view.z;
                gv->inv_z = iz;
                gv->sx = cam->half_w + gv->view.x * cam->focal * iz;
                gv->sy = cam->half_h - gv->view.y * cam->focal * iz;
            }
            gv->r = clampf(col.x, 0.0f, 255.0f);
            gv->g = clampf(col.y, 0.0f, 255.0f);
            gv->b = clampf(col.z, 0.0f, 255.0f);
            gv->u = wp.x * 3.4f - uv_base_u;
            gv->v = wp.z * 3.4f - uv_base_v;
            gv->spec = clampf(spec_val, 0.0f, 255.0f);
            gv->foam = clampf(foam * 255.0f, 0.0f, 255.0f);
        }
    }

    float scroll_u = fmodf(g_ocean_time * 3.8f, 64.0f);
    float scroll_v = fmodf(g_ocean_time * 2.6f, 64.0f);
    int sr = (int)g_weather.water_spec_col.x;
    int sg = (int)g_weather.water_spec_col.y;
    int sb = (int)g_weather.water_spec_col.z;

    for (int r = 0; r < OCEAN_RINGS; r++) {
        int row0 = r * (OCEAN_COLS + 1);
        int row1 = (r + 1) * (OCEAN_COLS + 1);
        for (int c = 0; c < OCEAN_COLS; c++) {
            const R3DVert *v00 = &g_grid[row0 + c];
            const R3DVert *v10 = &g_grid[row0 + c + 1];
            const R3DVert *v01 = &g_grid[row1 + c];
            const R3DVert *v11 = &g_grid[row1 + c + 1];

            if (v00->view.z < 0.75f && v10->view.z < 0.75f &&
                v01->view.z < 0.75f && v11->view.z < 0.75f) {
                continue;
            }
            bool all_proj = (v00->view.z >= 0.75f && v10->view.z >= 0.75f &&
                             v01->view.z >= 0.75f && v11->view.z >= 0.75f);
            if (r == OCEAN_RINGS - 1) {
                /* Outermost far-sea skirt (235m -> 1750m): smooth Gouraud horizon (zero UV aliasing + faster!) */
                if (all_proj) {
                    r3d_draw_tri_gouraud_proj(t, v00, v01, v10, true);
                    r3d_draw_tri_gouraud_proj(t, v10, v01, v11, true);
                } else {
                    r3d_draw_tri_gouraud(t, cam, *v00, *v01, *v10, true);
                    r3d_draw_tri_gouraud(t, cam, *v10, *v01, *v11, true);
                }
            } else if ((r + c) & 1) {
                /* Alternating diamond triangulation (/ \) breaks up directional grid Mach bands! */
                if (all_proj) {
                    r3d_draw_tri_water_proj(t, v00, v01, v11, scroll_u, scroll_v);
                    r3d_draw_tri_water_proj(t, v00, v11, v10, scroll_u, scroll_v);
                } else {
                    r3d_draw_tri_water(t, cam, *v00, *v01, *v11, scroll_u, scroll_v, sr, sg, sb);
                    r3d_draw_tri_water(t, cam, *v00, *v11, *v10, scroll_u, scroll_v, sr, sg, sb);
                }
            } else {
                if (all_proj) {
                    r3d_draw_tri_water_proj(t, v00, v01, v10, scroll_u, scroll_v);
                    r3d_draw_tri_water_proj(t, v10, v01, v11, scroll_u, scroll_v);
                } else {
                    r3d_draw_tri_water(t, cam, *v00, *v01, *v10, scroll_u, scroll_v, sr, sg, sb);
                    r3d_draw_tri_water(t, cam, *v10, *v01, *v11, scroll_u, scroll_v, sr, sg, sb);
                }
            }
        }
    }
}

void ocean_render_weather_fx(R3DTarget *t, const Camera3D *cam) {
    (void)cam;
    float sx_scale = (float)t->w / (float)R3D_MAX_W;
    float sy_scale = (float)t->h / (float)R3D_MAX_H;

    /* Subtle airborne wind-ribbon streaks so you feel the trade winds & gales! */
    int nwind = clampi((int)((g_weather.wind_speed - 8.0f) * 0.85f), 0, MAX_WIND_RIBBONS);
    int w_alpha = clampi((int)(34.0f + g_weather.wind_speed * 1.4f), 28, 86);
    for (int i = 0; i < nwind; i++) {
        int x0 = (int)(g_wind_fx[i].x * sx_scale);
        int y0 = (int)(g_wind_fx[i].y * sy_scale);
        int len = (int)(g_wind_fx[i].len * sx_scale);
        if (len < 3) len = 3;
        for (int k = 0; k < len; k++) {
            int px = x0 + k;
            int py = y0 + (k >> 2);
            if (px >= 0 && px < t->w && py >= 0 && py < t->h) {
                rgb565_t *p = &t->color[py * t->stride + px];
                *p = rgb565_blend(*p, 224, 238, 248, w_alpha);
            }
        }
    }

    if (g_weather.rain_amount <= 0.05f) return;

    int active = (int)(g_weather.rain_amount * MAX_RAIN);
    int r_col = (g_weather.lightning_flash > 0.2f) ? 235 : 175;
    int g_col = (g_weather.lightning_flash > 0.2f) ? 245 : 200;
    int b_col = (g_weather.lightning_flash > 0.2f) ? 255 : 220;

    for (int i = 0; i < active; i++) {
        int x0 = (int)(g_rain[i].x * sx_scale);
        int y0 = (int)(g_rain[i].y * sy_scale);
        int len = (int)(g_rain[i].len * sy_scale);
        if (len < 2) len = 2;

        for (int k = 0; k < len; k++) {
            int px = x0 - (k >> 1);
            int py = y0 + k;
            if (px >= 0 && px < t->w && py >= 0 && py < t->h) {
                rgb565_t *p = &t->color[py * t->stride + px];
                *p = rgb565_blend(*p, r_col, g_col, b_col, 118);
            }
        }
    }
}
