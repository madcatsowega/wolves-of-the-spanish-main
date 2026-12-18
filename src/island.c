#include "island.h"
#include "world.h"
#include "weather.h"
#include "ocean.h"
#include <string.h>

ScenicIsland  g_island;
HorizonIsland g_horizon_islands[MAX_HORIZON_ISLANDS];

#define ISL_RINGS 10
#define ISL_SEGS  20

typedef struct {
    Vec3 pos;
    Vec3 norm;
    RGB8 col;
} IslVert;

static IslVert g_isl_verts[ISL_RINGS + 1][ISL_SEGS];

static float isl_hash(uint32_t s, int k) {
    uint32_t h = s ^ ((uint32_t)k * 2654435761U);
    h ^= h >> 16; h *= 0x7FEB352DU; h ^= h >> 15;
    return (float)(h & 0xFFFFU) / 65535.0f;
}

static float active_coast_r(float compass_ang) {
    if (g_island.world_idx >= 0 && g_island.world_idx < g_world.island_count) {
        return world_island_coast_r(&g_world.ports[g_island.world_idx], compass_ang);
    }
    float c1 = isl_hash(g_island.seed, 5) * TWO_PI_F;
    float c2 = isl_hash(g_island.seed, 6) * TWO_PI_F;
    return g_island.radius * (1.0f + 0.14f * sinf(compass_ang * 3.0f + c1) + 0.08f * cosf(compass_ang * 5.0f - c2));
}

/* Sculpt height profile matching the 5 distinct non-circular morphologies! */
static float island_height_fn(float lx, float lz, float rn, uint32_t seed, int archetype,
                              int shape_type, float rot_ang, float h_scale, float hx, float hz) {
    if (rn >= 1.0f) return -4.2f;
    float base = cosf(rn * (PI_F * 0.5f));
    base = base * base;

    /* Rotate local normalized coords into island's natural spine frame */
    float nx = lx / g_island.radius;
    float nz = lz / g_island.radius;
    float cr = cosf(-rot_ang), sr = sinf(-rot_ang);
    float rx = nx * cr - nz * sr;
    float rz = nx * sr + nz * cr;

    float ph1 = isl_hash(seed, 1) * TWO_PI_F;
    float ph2 = isl_hash(seed, 2) * TWO_PI_F;
    float crag = (sinf(rx * 8.0f + rz * 6.5f + ph1) * 1.8f +
                  cosf(rx * 13.0f - rz * 10.0f + ph2) * 0.9f) * base * h_scale;

    float dx_h = nx - hx * 0.62f;
    float dz_h = nz - hz * 0.62f;
    float harbor_cove = 7.5f * h_scale * expf(-(dx_h * dx_h + dz_h * dz_h) * 8.0f);

    float h;
    if (shape_type == ISL_SHAPE_RIDGE) {
        /* Long dramatic mountain spine running along rz axis! */
        float spine = 24.0f * h_scale * base * expf(-(rx * rx) * 2.4f);
        float shoulder = 9.0f * h_scale * base;
        h = spine + shoulder + crag - harbor_cove * 0.7f - 1.2f;
    } else if (shape_type == ISL_SHAPE_HORSESHOE) {
        /* Crescent volcanic caldera wrapping deeply around a calm harbor bay! */
        float rim = 22.0f * h_scale * expf(-((rn - 0.54f) * (rn - 0.54f)) * 12.0f) * (1.0f - rn * 0.3f);
        float center_dip = 11.0f * h_scale * expf(-(dx_h * dx_h + dz_h * dz_h) * 5.5f);
        h = rim + 8.0f * h_scale * base + crag - center_dip - 1.3f;
    } else if (shape_type == ISL_SHAPE_TWIN_SADDLE) {
        /* Twin volcanic peaks separated by a lush low sandy palm isthmus! */
        float p1 = 26.0f * h_scale * expf(-((rx) * (rx) * 3.5f + (rz - 0.48f) * (rz - 0.48f) * 4.5f));
        float p2 = 22.0f * h_scale * expf(-((rx) * (rx) * 3.5f + (rz + 0.48f) * (rz + 0.48f) * 4.5f));
        float isthmus = 6.5f * h_scale * base;
        h = p1 + p2 + isthmus + crag * 0.85f - harbor_cove * 0.6f - 1.2f;
    } else if (shape_type == ISL_SHAPE_CITADEL) {
        /* Steep fortified imperial mesa plateau with angular rocky promontories */
        float mesa = clampf((1.0f - rn * 1.04f) * 2.4f, 0.0f, 1.0f);
        mesa = mesa * mesa * (3.0f - 2.0f * mesa) * 19.5f * h_scale;
        float keep_peak = 8.5f * h_scale * expf(-(rx * rx + rz * rz) * 6.5f);
        h = mesa + keep_peak + crag * 0.7f - harbor_cove * 0.8f - 1.2f;
    } else {
        /* Coral Atoll: low golden sandy lagoon crescent & emerald palm rim */
        float rim = 9.2f * h_scale * expf(-((rn - 0.56f) * (rn - 0.56f)) * 16.0f);
        float mound = 5.5f * h_scale * base;
        float lagoon = 3.8f * h_scale * expf(-(nx * nx + nz * nz) * 7.5f);
        h = rim + mound + crag * 0.45f - lagoon - harbor_cove * 0.45f - 1.1f;
    }
    (void)archetype;
    return h;
}

void island_init_seeded(Vec3 pos, float radius_m, float harbor_ang, uint32_t seed,
                        int archetype, int faction, bool is_port, bool visible, int world_idx) {
    g_island.pos = pos;
    g_island.radius = clampf(radius_m, 34.0f, 260.0f);
    g_island.harbor_ang = harbor_ang;
    g_island.world_idx = world_idx;
    if (world_idx >= 0 && world_idx < g_world.island_count) {
        g_island.rot_ang    = g_world.ports[world_idx].rot_ang;
        g_island.shape_type = (int)g_world.ports[world_idx].shape_type;
    } else {
        g_island.rot_ang    = 0.0f;
        g_island.shape_type = ISL_SHAPE_TWIN_SADDLE;
    }
    g_island.height_scale = clampf(0.85f + (g_island.radius - 38.0f) * 0.0072f, 0.9f, 2.25f);
    g_island.seed = seed;
    g_island.archetype = archetype & 3;
    g_island.faction = faction;
    g_island.is_port = is_port;
    g_island.visible = visible;
    g_island.beam_angle = isl_hash(seed, 9) * TWO_PI_F;

    if (!visible) return;

    float hx = sinf(harbor_ang);
    float hz = cosf(harbor_ang);
    float hs = g_island.height_scale;

    for (int r = 0; r <= ISL_RINGS; r++) {
        float rn = (float)r / (float)ISL_RINGS;
        for (int s = 0; s < ISL_SEGS; s++) {
            /* Standard compass angle ang: sin(ang) = +X, cos(ang) = +Z -> matches world_island_coast_r! */
            float ang = ((float)s / (float)ISL_SEGS) * TWO_PI_F;
            float coast_r = active_coast_r(ang);
            float rad = rn * coast_r;
            float lx = sinf(ang) * rad;
            float lz = cosf(ang) * rad;
            float h = island_height_fn(lx, lz, rn, seed, g_island.archetype, g_island.shape_type,
                                       g_island.rot_ang, hs, hx, hz);

            float eps = g_island.radius * 0.05f;
            float rnL = clampf(sqrtf((lx - eps) * (lx - eps) + lz * lz) / (coast_r + 0.1f), 0.0f, 1.0f);
            float rnR = clampf(sqrtf((lx + eps) * (lx + eps) + lz * lz) / (coast_r + 0.1f), 0.0f, 1.0f);
            float rnD = clampf(sqrtf(lx * lx + (lz - eps) * (lz - eps)) / (coast_r + 0.1f), 0.0f, 1.0f);
            float rnU = clampf(sqrtf(lx * lx + (lz + eps) * (lz + eps)) / (coast_r + 0.1f), 0.0f, 1.0f);
            float hL = island_height_fn(lx - eps, lz, rnL, seed, g_island.archetype, g_island.shape_type, g_island.rot_ang, hs, hx, hz);
            float hR = island_height_fn(lx + eps, lz, rnR, seed, g_island.archetype, g_island.shape_type, g_island.rot_ang, hs, hx, hz);
            float hD = island_height_fn(lx, lz - eps, rnD, seed, g_island.archetype, g_island.shape_type, g_island.rot_ang, hs, hx, hz);
            float hU = island_height_fn(lx, lz + eps, rnU, seed, g_island.archetype, g_island.shape_type, g_island.rot_ang, hs, hx, hz);
            Vec3 n = v3_norm(v3(hL - hR, 2.0f * eps, hD - hU));

            RGB8 c;
            if (h < 1.3f) {
                c = (g_island.shape_type == ISL_SHAPE_ATOLL) ? (RGB8){ 228, 216, 166 } : (RGB8){ 194, 174, 120 };
            } else if (h < 4.2f) {
                c = (g_island.shape_type == ISL_SHAPE_ATOLL) ? (RGB8){ 246, 232, 178 } : (RGB8){ 232, 210, 146 };
            } else if (h < 16.5f * hs && n.y > 0.56f) {
                if (g_island.archetype == 2) {
                    c = ((r + s) & 1) ? (RGB8){ 36, 118, 52 } : (RGB8){ 28, 96, 44 };
                } else {
                    c = ((r + s) & 1) ? (RGB8){ 42, 134, 54 } : (RGB8){ 32, 110, 44 };
                }
            } else if (h < 23.0f * hs) {
                c = (g_island.shape_type == ISL_SHAPE_CITADEL) ? (RGB8){ 136, 128, 110 } : (RGB8){ 88, 96, 76 };
            } else {
                c = (g_island.archetype == 0) ? (RGB8){ 92, 86, 84 } : (RGB8){ 116, 110, 102 };
            }

            g_isl_verts[r][s].pos = v3(pos.x + lx, h, pos.z + lz);
            g_isl_verts[r][s].norm = n;
            g_isl_verts[r][s].col = c;
        }
    }
}

void island_init(Vec3 pos) {
    memset(g_horizon_islands, 0, sizeof(g_horizon_islands));
    island_init_seeded(pos, 38.0f, DEG2RAD_F(220.0f), 0x167001U, 0, 0, true, true, -1);
}

/* Stream closest detailed island + realistic sea-curvature-limited horizon silhouettes! */
void island_sync_world(Vec3 player_pos) {
    int best_idx = -1;
    float best_d = 1e9f;

    for (int i = 0; i < g_world.island_count; i++) {
        float dx = g_world.ports[i].x - player_pos.x;
        float dz = g_world.ports[i].z - player_pos.z;
        float d_edge = sqrtf(dx * dx + dz * dz) - g_world.ports[i].radius_m * 1.35f;
        if (d_edge < best_d) { best_d = d_edge; best_idx = i; }
    }

    if (best_idx >= 0 && best_d < 540.0f) {
        const WorldPort *p = &g_world.ports[best_idx];
        bool stale = !g_island.visible ||
                     g_island.world_idx != best_idx ||
                     g_island.seed != p->seed ||
                     fabsf(g_island.pos.x - p->x) > 1.0f ||
                     fabsf(g_island.pos.z - p->z) > 1.0f;
        if (stale) {
            island_init_seeded(v3(p->x, 0.0f, p->z), p->radius_m, p->harbor_ang,
                               p->seed, p->archetype, (int)p->faction, p->is_port, true, best_idx);
        }
    } else {
        g_island.visible = false;
        g_island.world_idx = -1;
    }

    /* Realistic sea-curvature horizon distance:
     * Low atoll (~14m peak) visible out to ~680m; towering 50m volcanic capital visible out to ~1,280m!
     * Gives genuine 360-degree empty open-ocean horizons across the 24 km Caribbean! */
    memset(g_horizon_islands, 0, sizeof(g_horizon_islands));
    int hcount = 0;
    for (int i = 0; i < g_world.island_count && hcount < MAX_HORIZON_ISLANDS; i++) {
        if (g_island.visible && i == g_island.world_idx) continue;
        const WorldPort *p = &g_world.ports[i];
        float hs = clampf(0.85f + (p->radius_m - 38.0f) * 0.0072f, 0.9f, 2.25f);
        float peak_h = (p->shape_type == ISL_SHAPE_ATOLL ? 13.0f : 26.0f) * hs;
        float max_vis = 480.0f + peak_h * 15.0f; /* 675m low cay .. 1,280m towering volcanic capital */

        float dx = p->x - player_pos.x;
        float dz = p->z - player_pos.z;
        if (dx * dx + dz * dz > max_vis * max_vis) continue;

        HorizonIsland *hi = &g_horizon_islands[hcount++];
        hi->active = true;
        hi->pos = v3(p->x, 0.0f, p->z);
        hi->radius = p->radius_m;
        hi->peak_h = peak_h;
        hi->archetype = p->archetype;
        hi->seed = p->seed;
    }
}

void island_update(float dt) {
    g_island.beam_angle += dt * 0.85f;
    if (g_island.beam_angle > TWO_PI_F) g_island.beam_angle -= TWO_PI_F;
}

static void shade_isl(Vec3 wp, Vec3 wn, RGB8 col, const Camera3D *cam, R3DVert *out) {
    float ndotl = clampf(v3_dot(wn, g_weather.sun_dir) * 0.7f + 0.3f, 0.0f, 1.0f);
    float lr = g_weather.ambient_col.x * 0.85f + g_weather.key_light_col.x * ndotl;
    float lg = g_weather.ambient_col.y * 0.85f + g_weather.key_light_col.y * ndotl;
    float lb = g_weather.ambient_col.z * 0.90f + g_weather.key_light_col.z * ndotl;
    if (g_weather.lightning_flash > 0.02f) {
        lr += g_weather.lightning_flash * 0.9f;
        lg += g_weather.lightning_flash * 1.0f;
        lb += g_weather.lightning_flash * 1.15f;
    }

    float r = (float)col.r * lr;
    float g = (float)col.g * lg;
    float b = (float)col.b * lb;

    Vec3 d = v3_sub(wp, cam->pos);
    float dist = sqrtf(v3_dot(d, d));
    float f_start = g_weather.fog_start + 35.0f;
    float f_end   = g_weather.fog_end + 280.0f;
    if (dist > f_start) {
        float ft = clampf((dist - f_start) / (f_end - f_start + 1.0f), 0.0f, 0.88f);
        ft = ft * ft;
        r = lerpf(r, g_weather.fog_col.x, ft);
        g = lerpf(g, g_weather.fog_col.y, ft);
        b = lerpf(b, g_weather.fog_col.z, ft);
    }

    out->view = camera3d_world_to_view(cam, wp);
    out->r = clampf(r, 0.0f, 255.0f);
    out->g = clampf(g, 0.0f, 255.0f);
    out->b = clampf(b, 0.0f, 255.0f);
}

static void draw_lit_box(R3DTarget *t, const Camera3D *cam, Vec3 center, Vec3 half_ext, RGB8 col) {
    float x0 = center.x - half_ext.x, x1 = center.x + half_ext.x;
    float y0 = center.y - half_ext.y, y1 = center.y + half_ext.y;
    float z0 = center.z - half_ext.z, z1 = center.z + half_ext.z;

    Vec3 c[8] = {
        { x0, y0, z0 }, { x1, y0, z0 }, { x1, y1, z0 }, { x0, y1, z0 },
        { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 }
    };
    static const int faces[5][4] = {
        { 0, 3, 2, 1 }, { 5, 6, 7, 4 }, { 4, 7, 3, 0 },
        { 1, 2, 6, 5 }, { 3, 7, 6, 2 }
    };
    static const Vec3 norms[5] = {
        { 0, 0, -1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 }
    };

    for (int f = 0; f < 5; f++) {
        R3DVert v[4];
        for (int k = 0; k < 4; k++) shade_isl(c[faces[f][k]], norms[f], col, cam, &v[k]);
        r3d_draw_tri_gouraud(t, cam, v[0], v[1], v[2], true);
        r3d_draw_tri_gouraud(t, cam, v[0], v[2], v[3], true);
    }
}

/* Sloped 4-sided stone frustum (star-fort bastions & tapered bases: 8-10 tris, no hidden bottom!) */
static void draw_tapered_prism(R3DTarget *t, const Camera3D *cam, Vec3 base_c,
                               float brx, float brz, float trx, float trz, float h,
                               RGB8 col_bot, RGB8 col_top, bool cap_top) {
    Vec3 b[4] = {
        { base_c.x - brx, base_c.y,     base_c.z - brz },
        { base_c.x + brx, base_c.y,     base_c.z - brz },
        { base_c.x + brx, base_c.y,     base_c.z + brz },
        { base_c.x - brx, base_c.y,     base_c.z + brz }
    };
    Vec3 u[4] = {
        { base_c.x - trx, base_c.y + h, base_c.z - trz },
        { base_c.x + trx, base_c.y + h, base_c.z - trz },
        { base_c.x + trx, base_c.y + h, base_c.z + trz },
        { base_c.x - trx, base_c.y + h, base_c.z + trz }
    };
    static const Vec3 sn[4] = {
        { 0.0f, 0.22f, -0.97f }, { 0.97f, 0.22f, 0.0f },
        { 0.0f, 0.22f,  0.97f }, { -0.97f, 0.22f, 0.0f }
    };
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        R3DVert v0, v1, v2, v3;
        shade_isl(b[i], sn[i], col_bot, cam, &v0);
        shade_isl(u[i], sn[i], col_top, cam, &v1);
        shade_isl(u[j], sn[i], col_top, cam, &v2);
        shade_isl(b[j], sn[i], col_bot, cam, &v3);
        r3d_draw_tri_gouraud(t, cam, v0, v1, v2, true);
        r3d_draw_tri_gouraud(t, cam, v0, v2, v3, true);
    }
    if (cap_top) {
        R3DVert c0, c1, c2, c3;
        shade_isl(u[0], v3(0, 1, 0), col_top, cam, &c0);
        shade_isl(u[3], v3(0, 1, 0), col_top, cam, &c1);
        shade_isl(u[2], v3(0, 1, 0), col_top, cam, &c2);
        shade_isl(u[1], v3(0, 1, 0), col_top, cam, &c3);
        r3d_draw_tri_gouraud(t, cam, c0, c1, c2, true);
        r3d_draw_tri_gouraud(t, cam, c0, c2, c3, true);
    }
}

/* Spanish-Colonial pitched terracotta roof pyramid (4 tris! Replaces ugly flat boxes!) */
static void draw_pitched_roof(R3DTarget *t, const Camera3D *cam, Vec3 base_c,
                              float hx, float hz, float peak_h, RGB8 col_eave, RGB8 col_peak) {
    Vec3 c[4] = {
        { base_c.x - hx, base_c.y, base_c.z - hz },
        { base_c.x + hx, base_c.y, base_c.z - hz },
        { base_c.x + hx, base_c.y, base_c.z + hz },
        { base_c.x - hx, base_c.y, base_c.z + hz }
    };
    Vec3 apex = v3(base_c.x, base_c.y + peak_h, base_c.z);
    static const Vec3 rn[4] = {
        { 0.0f, 0.72f, -0.69f }, { 0.69f, 0.72f, 0.0f },
        { 0.0f, 0.72f,  0.69f }, { -0.69f, 0.72f, 0.0f }
    };
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        R3DVert va, vb, vc;
        shade_isl(c[i], rn[i], col_eave, cam, &va);
        shade_isl(apex, rn[i], col_peak, cam, &vb);
        shade_isl(c[j], rn[i], col_eave, cam, &vc);
        r3d_draw_tri_gouraud(t, cam, va, vb, vc, true);
    }
}

/* Tapered 6-sided cylindrical lighthouse tier (12 tris!) */
static void draw_hex_tier(R3DTarget *t, const Camera3D *cam, Vec3 base_c,
                          float r_bot, float r_top, float h, RGB8 col_bot, RGB8 col_top) {
    static const float cs[6] = { 1.0f, 0.5f, -0.5f, -1.0f, -0.5f, 0.5f };
    static const float sn[6] = { 0.0f, 0.866f, 0.866f, 0.0f, -0.866f, -0.866f };
    R3DVert vb[6], vt[6];
    for (int i = 0; i < 6; i++) {
        Vec3 n = v3(cs[i] * 0.97f, 0.22f, sn[i] * 0.97f);
        shade_isl(v3(base_c.x + cs[i] * r_bot, base_c.y,     base_c.z + sn[i] * r_bot), n, col_bot, cam, &vb[i]);
        shade_isl(v3(base_c.x + cs[i] * r_top, base_c.y + h, base_c.z + sn[i] * r_top), n, col_top, cam, &vt[i]);
    }
    for (int i = 0; i < 6; i++) {
        int j = (i + 1) % 6;
        r3d_draw_tri_gouraud(t, cam, vb[j], vt[j], vt[i], true);
        r3d_draw_tri_gouraud(t, cam, vb[j], vt[i], vb[i], true);
    }
}

/* Conical 6-sided cupola dome (6 tris!) */
static void draw_hex_cone(R3DTarget *t, const Camera3D *cam, Vec3 base_c,
                          float r_bot, float h, RGB8 col_eave, RGB8 col_peak) {
    static const float cs[6] = { 1.0f, 0.5f, -0.5f, -1.0f, -0.5f, 0.5f };
    static const float sn[6] = { 0.0f, 0.866f, 0.866f, 0.0f, -0.866f, -0.866f };
    R3DVert vb[6], va;
    shade_isl(v3(base_c.x, base_c.y + h, base_c.z), v3(0, 1, 0), col_peak, cam, &va);
    for (int i = 0; i < 6; i++) {
        Vec3 n = v3(cs[i] * 0.72f, 0.69f, sn[i] * 0.72f);
        shade_isl(v3(base_c.x + cs[i] * r_bot, base_c.y, base_c.z + sn[i] * r_bot), n, col_eave, cam, &vb[i]);
    }
    for (int i = 0; i < 6; i++) {
        int j = (i + 1) % 6;
        r3d_draw_tri_gouraud(t, cam, vb[j], va, vb[i], true);
    }
}

static void render_horizon_silhouettes(R3DTarget *t, const Camera3D *cam) {
    for (int hi = 0; hi < MAX_HORIZON_ISLANDS; hi++) {
        const HorizonIsland *h = &g_horizon_islands[hi];
        if (!h->active) continue;
        Vec3 iv = camera3d_world_to_view(cam, h->pos);
        if (iv.z < 120.0f) continue;

        float haze = clampf((iv.z - 220.0f) / 1080.0f, 0.42f, 0.88f);
        /* Subtle sea-curvature horizon dip + deep submerged base (-6m) so distant peaks are 100% planted in the sea! */
        float curv_dip = clampf((iv.z - 320.0f) * 0.0065f, 0.0f, 7.5f);
        RGB8 base_c = (RGB8){ 44, 86, 66 };
        RGB8 peak_c = (RGB8){ 76, 94, 98 };
        float r0 = lerpf((float)base_c.r * g_weather.ambient_col.x, g_weather.fog_col.x, clampf(haze + 0.10f, 0.0f, 0.94f));
        float g0 = lerpf((float)base_c.g * g_weather.ambient_col.y, g_weather.fog_col.y, clampf(haze + 0.10f, 0.0f, 0.94f));
        float b0 = lerpf((float)base_c.b * g_weather.ambient_col.z, g_weather.fog_col.z, clampf(haze + 0.10f, 0.0f, 0.94f));
        float r1 = lerpf((float)peak_c.r * g_weather.key_light_col.x, g_weather.sky_horizon.x, haze * 0.86f);
        float g1 = lerpf((float)peak_c.g * g_weather.key_light_col.y, g_weather.sky_horizon.y, haze * 0.86f);
        float b1 = lerpf((float)peak_c.b * g_weather.key_light_col.z, g_weather.sky_horizon.z, haze * 0.86f);

        R3DVert apex;
        apex.view = camera3d_world_to_view(cam, v3(h->pos.x, h->peak_h - curv_dip, h->pos.z));
        apex.r = clampf(r1, 0, 255); apex.g = clampf(g1, 0, 255); apex.b = clampf(b1, 0, 255);

        const int SEGS = 10;
        R3DVert ring[10];
        for (int s = 0; s < SEGS; s++) {
            float a = ((float)s / (float)SEGS) * TWO_PI_F;
            float rr = h->radius * (1.0f + 0.16f * sinf(a * 3.0f + (float)(h->seed & 7U)));
            ring[s].view = camera3d_world_to_view(cam, v3(h->pos.x + sinf(a) * rr, -6.0f - curv_dip, h->pos.z + cosf(a) * rr));
            ring[s].r = clampf(r0, 0, 255); ring[s].g = clampf(g0, 0, 255); ring[s].b = clampf(b0, 0, 255);
        }
        for (int s = 0; s < SEGS; s++) {
            int sn = (s + 1) % SEGS;
            r3d_draw_tri_gouraud(t, cam, apex, ring[sn], ring[s], false);
        }
    }
}

static float sample_local_h(float lx, float lz) {
    float ang = atan2f(lx, lz);
    float cr  = active_coast_r(ang);
    float rn  = clampf(sqrtf(lx * lx + lz * lz) / (cr + 0.1f), 0.0f, 1.0f);
    float hx  = sinf(g_island.harbor_ang);
    float hz  = cosf(g_island.harbor_ang);
    return island_height_fn(lx, lz, rn, g_island.seed, g_island.archetype,
                            g_island.shape_type, g_island.rot_ang, g_island.height_scale, hx, hz);
}

void island_render(R3DTarget *t, const Camera3D *cam) {
    render_horizon_silhouettes(t, cam);
    if (!g_island.visible) return;

    Vec3 iv = camera3d_world_to_view(cam, g_island.pos);
    if (iv.z < -g_island.radius * 1.6f - 15.0f) return;

    /* 1. Render detailed shaped island terrain mesh (winding matches +sin(a), +cos(a)) */
    R3DVert shaded[ISL_RINGS + 1][ISL_SEGS];
    for (int r = 0; r <= ISL_RINGS; r++) {
        for (int s = 0; s < ISL_SEGS; s++) {
            shade_isl(g_isl_verts[r][s].pos, g_isl_verts[r][s].norm,
                      g_isl_verts[r][s].col, cam, &shaded[r][s]);
        }
    }
    for (int r = 0; r < ISL_RINGS; r++) {
        for (int s = 0; s < ISL_SEGS; s++) {
            int sn = (s + 1) % ISL_SEGS;
            r3d_draw_tri_gouraud(t, cam, shaded[r][s], shaded[r + 1][sn], shaded[r][sn], true);
            r3d_draw_tri_gouraud(t, cam, shaded[r][s], shaded[r + 1][s], shaded[r + 1][sn], true);
        }
    }

    float hx = sinf(g_island.harbor_ang), hz = cosf(g_island.harbor_ang);
    float rx = hz, rz = -hx;
    float R_bay = active_coast_r(g_island.harbor_ang);
    float tm = ocean_get_time();

    if (g_island.is_port) {
        float isl_dist = sqrtf(iv.x * iv.x + iv.y * iv.y + iv.z * iv.z);

        /* 2. Crenellated Stone Star-Fort perched on the headland flanking the bay! */
        float fa = g_island.harbor_ang - 0.32f;
        float fr = active_coast_r(fa) * 0.72f;
        float fx_l = sinf(fa) * fr, fz_l = cosf(fa) * fr;
        float fy   = clampf(sample_local_h(fx_l, fz_l), 2.4f, 16.0f);
        Vec3 fort_base = v3(g_island.pos.x + fx_l, fy - 0.8f, g_island.pos.z + fz_l);
        float fsc = clampf(g_island.radius / 85.0f, 0.9f, 1.85f);

        /* Sloped stone bastion ramparts + warm limestone parapet + twin tapered corner turrets + pitched keep */
        draw_tapered_prism(t, cam, fort_base,
                           6.4f * fsc, 5.8f * fsc, 5.1f * fsc, 4.6f * fsc, 5.8f * fsc,
                           (RGB8){ 142, 132, 114 }, (RGB8){ 194, 182, 158 }, true);
        /* Flanking sloped watchtowers with pointed terracotta sentry roofs */
        for (int ti = -1; ti <= 1; ti += 2) {
            Vec3 tw = v3(fort_base.x + (float)ti * 4.5f * fsc, fort_base.y + 4.0f * fsc, fort_base.z - 3.6f * fsc);
            draw_tapered_prism(t, cam, tw,
                               1.65f * fsc, 1.65f * fsc, 1.35f * fsc, 1.35f * fsc, 3.6f * fsc,
                               (RGB8){ 158, 146, 128 }, (RGB8){ 186, 176, 154 }, false);
            draw_pitched_roof(t, cam, v3(tw.x, tw.y + 3.6f * fsc, tw.z),
                              1.55f * fsc, 1.55f * fsc, 1.8f * fsc,
                              (RGB8){ 176, 62, 42 }, (RGB8){ 208, 86, 56 });
        }
        /* Central fort command keep with pitched terracotta roof */
        Vec3 keep_b = v3(fort_base.x, fort_base.y + 5.7f * fsc, fort_base.z);
        draw_tapered_prism(t, cam, keep_b,
                           3.2f * fsc, 2.7f * fsc, 3.0f * fsc, 2.5f * fsc, 2.4f * fsc,
                           (RGB8){ 198, 188, 166 }, (RGB8){ 214, 204, 182 }, false);
        draw_pitched_roof(t, cam, v3(keep_b.x, keep_b.y + 2.4f * fsc, keep_b.z),
                          3.3f * fsc, 2.8f * fsc, 2.1f * fsc,
                          (RGB8){ 182, 62, 42 }, (RGB8){ 212, 86, 54 });
        if (g_weather.lanterns_on) {
            Vec3 gate_l = v3(fort_base.x + hx * 5.2f * fsc, fort_base.y + 3.8f * fsc, fort_base.z + hz * 5.2f * fsc);
            r3d_draw_billboard_disc(t, cam, gate_l, 1.4f, 255, 196, 78, 225, true, true);
        }

        /* Fluttering National Faction Banner atop the Harbor Fortress */
        {
            Vec3 pole_b = v3(fort_base.x, fort_base.y + 9.6f * fsc, fort_base.z);
            Vec3 pole_t = v3(pole_b.x, pole_b.y + 7.2f * fsc, pole_b.z);
            draw_lit_box(t, cam, v3(pole_b.x, pole_b.y + 3.5f * fsc, pole_b.z),
                         v3(0.22f, 3.5f * fsc, 0.22f), (RGB8){ 124, 96, 62 });

            RGB8 fcol = (RGB8){ 204, 42, 36 };
            if (g_island.faction == 1)      fcol = (RGB8){ 242, 194, 46 };
            else if (g_island.faction == 2) fcol = (RGB8){ 46, 94, 198 };
            else if (g_island.faction == 3) fcol = (RGB8){ 232, 128, 38 };
            else if (g_island.faction == 4) fcol = (RGB8){ 28, 28, 36 };

            float wx = g_weather.wind_dir.x, wz = g_weather.wind_dir.z;
            float flap = fsin(tm * 5.2f) * 0.75f;
            float fl = 5.2f * fsc, fh = 2.6f * fsc;
            R3DVert fv[4];
            shade_isl(pole_t, v3(0, 1, 0), fcol, cam, &fv[0]);
            shade_isl(v3(pole_t.x, pole_t.y - fh, pole_t.z), v3(0, 1, 0), fcol, cam, &fv[1]);
            shade_isl(v3(pole_t.x + wx * fl - wz * flap, pole_t.y - fh * 0.9f, pole_t.z + wz * fl + wx * flap), v3(0, 1, 0), fcol, cam, &fv[2]);
            shade_isl(v3(pole_t.x + wx * fl + wz * flap, pole_t.y - 0.1f, pole_t.z + wz * fl - wx * flap), v3(0, 1, 0), fcol, cam, &fv[3]);
            r3d_draw_quad_gouraud(t, cam, fv[0], fv[1], fv[2], fv[3], false);
        }

        /* 2.5 Spanish-Colonial Harbor Town: Pitched-Roof Stucco Cottages + Whitewashed Church Steeple! */
        int n_cot = (g_island.radius >= 165.0f) ? 5 : 3;
        for (int ci = 0; ci < n_cot; ci++) {
            float ca = g_island.harbor_ang + ((float)ci - (float)(n_cot - 1) * 0.5f) * 0.12f;
            float cr = active_coast_r(ca) * 0.80f;
            float cx_l = sinf(ca) * cr, cz_l = cosf(ca) * cr;
            float cy   = clampf(sample_local_h(cx_l, cz_l), 1.0f, 9.0f) - 0.4f;
            Vec3 cp = v3(g_island.pos.x + cx_l, cy, g_island.pos.z + cz_l);
            bool is_steeple = (ci == n_cot / 2);
            float h_wall = is_steeple ? 6.2f : (2.9f + (float)(ci & 1) * 0.7f);
            float w_rad  = is_steeple ? 2.1f : 2.35f;
            RGB8 wall_c = is_steeple ? (RGB8){ 246, 240, 224 }
                                     : ((ci & 1) ? (RGB8){ 238, 222, 186 } : (RGB8){ 228, 218, 200 });
            draw_tapered_prism(t, cam, cp, w_rad, w_rad * 0.88f, w_rad * 0.96f, w_rad * 0.84f, h_wall,
                               (RGB8){ (uint8_t)(wall_c.r - 22), (uint8_t)(wall_c.g - 22), (uint8_t)(wall_c.b - 20) },
                               wall_c, false);
            draw_pitched_roof(t, cam, v3(cp.x, cp.y + h_wall, cp.z),
                              w_rad * 1.12f, w_rad * 1.00f, is_steeple ? 4.2f : 1.9f,
                              (RGB8){ 176, 62, 40 }, (RGB8){ 214, 88, 54 });
            if (g_weather.lanterns_on) {
                Vec3 win = v3(cp.x + hx * (w_rad + 0.3f), cp.y + h_wall * 0.58f, cp.z + hz * (w_rad + 0.3f));
                r3d_draw_billboard_disc(t, cam, win, 0.95f, 255, 192, 74, 215, true, true);
            }
        }

        /* 2.7 Wooden Harbor Pier / Jetty + Dock Lantern + Bobbing Moored Sloop (LOD < 245m) */
        if (isl_dist < 245.0f) {
            float shore_r = R_bay * 0.88f;
            float pier_len = 15.5f;
            Vec3 p_in  = v3(g_island.pos.x + hx * shore_r, 1.35f, g_island.pos.z + hz * shore_r);
            Vec3 p_out = v3(g_island.pos.x + hx * (shore_r + pier_len), 1.35f, g_island.pos.z + hz * (shore_r + pier_len));
            float pw = 1.65f;
            /* Planked timber deck quad */
            R3DVert dp[4];
            shade_isl(v3(p_in.x  - rx * pw, p_in.y,  p_in.z  - rz * pw), v3(0, 1, 0), (RGB8){ 136, 98, 62 }, cam, &dp[0]);
            shade_isl(v3(p_in.x  + rx * pw, p_in.y,  p_in.z  + rz * pw), v3(0, 1, 0), (RGB8){ 126, 90, 56 }, cam, &dp[1]);
            shade_isl(v3(p_out.x + rx * pw, p_out.y, p_out.z + rz * pw), v3(0, 1, 0), (RGB8){ 112, 78, 48 }, cam, &dp[2]);
            shade_isl(v3(p_out.x - rx * pw, p_out.y, p_out.z - rz * pw), v3(0, 1, 0), (RGB8){ 122, 86, 54 }, cam, &dp[3]);
            r3d_draw_quad_gouraud(t, cam, dp[0], dp[1], dp[2], dp[3], false);
            /* Pier wooden support pilings + bollard post at tip */
            for (int pi = 1; pi <= 2; pi++) {
                float pf = (float)pi * 0.48f;
                float px = lerpf(p_in.x, p_out.x, pf);
                float pz = lerpf(p_in.z, p_out.z, pf);
                for (int s = -1; s <= 1; s += 2) {
                    Vec3 pb = v3(px + rx * (float)s * 1.45f, -1.6f, pz + rz * (float)s * 1.45f);
                    R3DVert pv[4];
                    shade_isl(v3(pb.x - 0.22f, pb.y, pb.z), v3(hx, 0, hz), (RGB8){ 88, 62, 38 }, cam, &pv[0]);
                    shade_isl(v3(pb.x + 0.22f, pb.y, pb.z), v3(hx, 0, hz), (RGB8){ 74, 52, 32 }, cam, &pv[1]);
                    shade_isl(v3(pb.x + 0.22f, pb.y + 3.4f, pb.z), v3(hx, 0, hz), (RGB8){ 108, 76, 46 }, cam, &pv[2]);
                    shade_isl(v3(pb.x - 0.22f, pb.y + 3.4f, pb.z), v3(hx, 0, hz), (RGB8){ 118, 84, 52 }, cam, &pv[3]);
                    r3d_draw_quad_gouraud(t, cam, pv[0], pv[1], pv[2], pv[3], false);
                }
            }
            if (g_weather.lanterns_on) {
                r3d_draw_billboard_disc(t, cam, v3(p_out.x, p_out.y + 1.45f, p_out.z),
                                        1.25f, 255, 204, 88, 235, true, true);
            }
            /* Miniature anchored harbor sloop gently bobbing beside the wooden pier! */
            float sx = p_out.x + rx * 4.4f - hx * 3.5f;
            float sz = p_out.z + rz * 4.4f - hz * 3.5f;
            float sy = ocean_get_height(sx, sz) + 0.12f;
            float bob = fsin(tm * 2.1f) * 0.14f;
            draw_tapered_prism(t, cam, v3(sx, sy - 0.45f + bob, sz),
                               1.05f, 2.1f, 1.35f, 2.75f, 1.05f,
                               (RGB8){ 92, 60, 36 }, (RGB8){ 136, 92, 54 }, true);
            /* Mast + furled lateen sail triangle */
            R3DVert sm[3];
            shade_isl(v3(sx, sy + 0.55f + bob, sz), v3(0, 1, 0), (RGB8){ 116, 84, 52 }, cam, &sm[0]);
            shade_isl(v3(sx, sy + 6.4f + bob, sz),  v3(0, 1, 0), (RGB8){ 240, 232, 214 }, cam, &sm[1]);
            shade_isl(v3(sx + rx * 0.4f, sy + 1.6f + bob, sz + rz * 0.4f + 1.9f), v3(0, 1, 0), (RGB8){ 224, 214, 194 }, cam, &sm[2]);
            r3d_draw_tri_gouraud(t, cam, sm[0], sm[1], sm[2], false);
        }

        /* 3. Iconic Tapered Red-and-White Striped Cylindrical Cliffside Lighthouse! */
        float la = g_island.harbor_ang + 0.42f;
        float lr = active_coast_r(la) * 0.80f;
        float lx_l = sinf(la) * lr, lz_l = cosf(la) * lr;
        float ly   = clampf(sample_local_h(lx_l, lz_l), 2.5f, 18.0f) - 0.6f;
        Vec3 lh_base = v3(g_island.pos.x + lx_l, ly, g_island.pos.z + lz_l);
        /* 3 stacked tapered hexagonal bands + glass lantern room + conical crimson cupola dome! */
        draw_hex_tier(t, cam, lh_base,                                    2.55f, 2.20f, 5.2f, (RGB8){ 226, 220, 206 }, (RGB8){ 244, 238, 226 });
        draw_hex_tier(t, cam, v3(lh_base.x, lh_base.y + 5.2f, lh_base.z), 2.20f, 1.88f, 4.4f, (RGB8){ 186,  42,  34 }, (RGB8){ 208,  52,  40 });
        draw_hex_tier(t, cam, v3(lh_base.x, lh_base.y + 9.6f, lh_base.z), 1.88f, 1.62f, 3.8f, (RGB8){ 234, 228, 216 }, (RGB8){ 248, 244, 234 });
        /* Lantern gallery glass drum (amber-lit at night, warm brass-slate by day) */
        RGB8 gl_c = g_weather.lanterns_on ? (RGB8){ 255, 224, 118 } : (RGB8){ 88, 96, 108 };
        draw_hex_tier(t, cam, v3(lh_base.x, lh_base.y + 13.4f, lh_base.z), 1.52f, 1.52f, 1.25f, gl_c, gl_c);
        /* Lantern gallery cupola roof */
        draw_hex_cone(t, cam, v3(lh_base.x, lh_base.y + 14.6f, lh_base.z), 1.95f, 2.2f, (RGB8){ 176, 38, 30 }, (RGB8){ 216, 64, 46 });

        Vec3 lamp = v3(lh_base.x, lh_base.y + 14.0f, lh_base.z);
        if (g_weather.lanterns_on) {
            r3d_draw_billboard_disc(t, cam, lamp, 2.7f, 255, 224, 110, 240, true, true);
            float bx = cosf(g_island.beam_angle), bz = sinf(g_island.beam_angle);
            Vec3 far_c = v3(lamp.x + bx * 64.0f, lamp.y - 6.0f, lamp.z + bz * 64.0f);
            Vec3 perp = v3(-bz * 8.5f, 0.0f, bx * 8.5f);
            R3DVert b0, b1, b2;
            b0.view = camera3d_world_to_view(cam, lamp);
            b1.view = camera3d_world_to_view(cam, v3_add(far_c, perp));
            b2.view = camera3d_world_to_view(cam, v3_sub(far_c, perp));
            b0.r = 255; b0.g = 225; b0.b = 115;
            b1.r = 95;  b1.g = 75;  b1.b = 25;
            b2.r = 95;  b2.g = 75;  b2.b = 25;
            r3d_draw_tri_alpha(t, cam, b0, b1, b2, 72, true);
        }
    }

    /* 3.5 Jagged Dark Basalt Sea-Stacks & Animated White Surf Rings off the Headlands! */
    for (int ri = 0; ri < 3; ri++) {
        static const float rock_ang_off[3] = { -0.78f, 0.86f, 1.52f };
        float ra = g_island.harbor_ang + rock_ang_off[ri];
        float rr = active_coast_r(ra) * (1.06f + 0.06f * (float)(ri & 1));
        float rkx = g_island.pos.x + sinf(ra) * rr;
        float rkz = g_island.pos.z + cosf(ra) * rr;
        float rk_rad = 3.2f + (float)(ri % 2) * 1.4f;
        float rk_h   = 5.8f + (float)((ri * 3) % 4) * 1.6f;
        draw_pitched_roof(t, cam, v3(rkx, -1.5f, rkz), rk_rad, rk_rad * 0.82f, rk_h,
                          (RGB8){ 52, 56, 62 }, (RGB8){ 92, 96, 98 });
        /* Pulsing animated white surf ring lapping around the sea-stack waterline */
        float surf_r = rk_rad * (1.18f + 0.14f * fsin(tm * 2.6f + (float)ri * 2.1f));
        float surf_y = ocean_get_height(rkx, rkz) + 0.14f;
        R3DVert sv[4];
        int sr = (int)g_weather.water_foam.x, sg = (int)g_weather.water_foam.y, sb = (int)g_weather.water_foam.z;
        static const float ox[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
        static const float oz[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
        for (int k = 0; k < 4; k++) {
            sv[k].view = camera3d_world_to_view(cam, v3(rkx + ox[k] * surf_r, surf_y, rkz + oz[k] * surf_r));
            sv[k].r = (float)sr; sv[k].g = (float)sg; sv[k].b = (float)sb;
        }
        r3d_draw_tri_alpha(t, cam, sv[0], sv[1], sv[2], 125, false);
        r3d_draw_tri_alpha(t, cam, sv[0], sv[2], sv[3], 125, false);
    }

    /* 4. Swaying Caribbean Palm Groves lining the shaped coastline! */
    float wind_sway = clampf(g_weather.wind_speed / 16.0f, 0.4f, 1.8f);
    for (int pi = 0; pi < 8; pi++) {
        float pa = g_island.harbor_ang + ((float)pi - 3.5f) * 0.28f;
        float pr = active_coast_r(pa) * (0.83f + 0.04f * (float)(pi & 1));
        float px = g_island.pos.x + sinf(pa) * pr;
        float pz = g_island.pos.z + cosf(pa) * pr;
        float py = clampf(sample_local_h(px - g_island.pos.x, pz - g_island.pos.z), 1.2f, 8.0f);

        float lean = 0.85f + 0.35f * sinf((float)pi * 2.1f);
        float sway = fsin(tm * 2.4f + (float)pi * 1.3f) * 0.48f * wind_sway;
        float top_x = px + g_weather.wind_dir.x * (lean + sway);
        float top_y = py + 5.8f + 0.7f * (float)(pi & 1);
        float top_z = pz + g_weather.wind_dir.z * (lean + sway);

        R3DVert tr[4];
        shade_isl(v3(px - 0.32f, py - 0.5f, pz), v3(0, 0.5f, -0.8f), (RGB8){ 126, 92, 58 }, cam, &tr[0]);
        shade_isl(v3(px + 0.32f, py - 0.5f, pz), v3(0, 0.5f, -0.8f), (RGB8){ 104, 74, 46 }, cam, &tr[1]);
        shade_isl(v3(top_x + 0.16f, top_y, top_z), v3(0, 0.5f, -0.8f), (RGB8){ 116, 84, 52 }, cam, &tr[2]);
        shade_isl(v3(top_x - 0.16f, top_y, top_z), v3(0, 0.5f, -0.8f), (RGB8){ 134, 98, 62 }, cam, &tr[3]);
        r3d_draw_quad_gouraud(t, cam, tr[0], tr[1], tr[2], tr[3], false);

        R3DVert crown;
        shade_isl(v3(top_x, top_y + 0.15f, top_z), v3(0, 1, 0), (RGB8){ 66, 166, 62 }, cam, &crown);
        for (int fi = 0; fi < 5; fi++) {
            float fa = (float)fi * (TWO_PI_F / 5.0f) + (float)pi * 0.7f;
            float fx = cosf(fa), fz = sinf(fa);
            float fsway = fsin(tm * 3.8f + (float)pi + (float)fi) * 0.25f * wind_sway;
            Vec3 mid_l = v3(top_x + fx * 1.4f - fz * 0.55f, top_y + 0.65f + fsway, top_z + fz * 1.4f + fx * 0.55f);
            Vec3 tip   = v3(top_x + fx * 3.1f + g_weather.wind_dir.x * sway * 0.6f,
                            top_y - 0.75f + fsway,
                            top_z + fz * 3.1f + g_weather.wind_dir.z * sway * 0.6f);
            R3DVert v_mid, v_tip;
            RGB8 fcol = (fi & 1) ? (RGB8){ 46, 148, 52 } : (RGB8){ 64, 174, 62 };
            shade_isl(mid_l, v3(fx * 0.3f, 0.9f, fz * 0.3f), fcol, cam, &v_mid);
            shade_isl(tip,   v3(fx * 0.6f, 0.6f, fz * 0.6f), (RGB8){ 36, 122, 44 }, cam, &v_tip);
            r3d_draw_tri_gouraud(t, cam, crown, v_mid, v_tip, false);
        }
    }

    /* 5. Circling Seagulls wheeling over the harbor cove */
    if (g_weather.rain_amount < 0.7f) {
        float cove_x = g_island.pos.x + hx * (R_bay * 0.95f);
        float cove_z = g_island.pos.z + hz * (R_bay * 0.95f);
        for (int gi = 0; gi < 6; gi++) {
            float orbit_r = 22.0f + (float)(gi % 3) * 11.0f;
            float speed = (gi & 1) ? 0.24f : -0.19f;
            float ang = tm * speed + (float)gi * 1.15f;
            float gx = cove_x + cosf(ang) * orbit_r;
            float gz = cove_z + sinf(ang) * orbit_r;
            float gy = 17.0f + (float)(gi % 3) * 4.5f + fsin(tm * 1.4f + (float)gi) * 1.6f;

            float dir_s = (speed > 0.0f) ? 1.0f : -1.0f;
            Vec3 fwd = v3(-sinf(ang) * dir_s, 0.0f, cosf(ang) * dir_s);
            Vec3 wing_ax = v3(cosf(ang) * dir_s, 0.0f, sinf(ang) * dir_s);
            float flap = fsin(tm * 7.8f + (float)gi * 2.1f) * 0.55f;

            Vec3 body = v3(gx, gy, gz);
            Vec3 tail = v3_sub(body, v3_scale(fwd, 0.75f));
            Vec3 nose = v3_add(body, v3_scale(fwd, 0.65f));
            Vec3 wl   = v3_add(v3_add(body, v3_scale(wing_ax, -1.65f)), v3(0.0f, flap, 0.0f));
            Vec3 wr   = v3_add(v3_add(body, v3_scale(wing_ax,  1.65f)), v3(0.0f, flap, 0.0f));

            R3DVert vn, vt, vwl, vwr;
            shade_isl(nose, v3(0, 1, 0), (RGB8){ 248, 246, 240 }, cam, &vn);
            shade_isl(tail, v3(0, 1, 0), (RGB8){ 210, 214, 222 }, cam, &vt);
            shade_isl(wl,   v3(0, 1, 0), (RGB8){ 238, 238, 242 }, cam, &vwl);
            shade_isl(wr,   v3(0, 1, 0), (RGB8){ 238, 238, 242 }, cam, &vwr);
            r3d_draw_tri_gouraud(t, cam, vn, vt, vwl, false);
            r3d_draw_tri_gouraud(t, cam, vn, vwr, vt, false);
        }
    }
    (void)rx; (void)rz;
}
