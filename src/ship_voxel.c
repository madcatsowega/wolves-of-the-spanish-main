#include "ship_voxel.h"
#include "weather.h"
#include "aux_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *ship_class_name(ShipClassId cls) {
    switch (cls) {
        case SHIP_SLOOP:      return "BERMUDA SLOOP";
        case SHIP_SCHOONER:   return "SCHOONER";
        case SHIP_XEBEC:      return "BARBARY XEBEC";
        case SHIP_BRIGANTINE: return "BRIGANTINE";
        case SHIP_FLUYT:      return "MERCHANT FLUYT";
        case SHIP_BOMB_KETCH: return "BOMB KETCH";
        case SHIP_CORVETTE:   return "WAR CORVETTE";
        case SHIP_FRIGATE:    return "FAST FRIGATE";
        case SHIP_INDIAMAN:   return "EAST INDIAMAN";
        case SHIP_GALLEON:    return "WAR GALLEON";
        case SHIP_MANOWAR:    return "MAN-O-WAR";
        default:              return "WAR GALLEON";
    }
}

const char *hull_paint_name(HullPaint p) {
    switch (p) {
        case PAINT_CORSAIR:    return "CORSAIR BLACK";
        case PAINT_ROYAL_NAVY: return "ROYAL NAVY";
        case PAINT_SPANISH:    return "SPANISH GOLD";
        case PAINT_FRENCH:     return "FRENCH AZURE";
        case PAINT_DUTCH:      return "DUTCH OAK";
        default:               return "CORSAIR";
    }
}

const char *sail_tint_name(SailTint t) {
    switch (t) {
        case SAIL_IVORY:     return "IVORY CANVAS";
        case SAIL_WEATHERED: return "TANNED PIRATE";
        case SAIL_CRIMSON:   return "CRIMSON CORSAIR";
        case SAIL_BLACK:     return "MIDNIGHT BLACK";
        default:             return "IVORY";
    }
}

const char *ammo_type_name(AmmoType a) {
    switch (a) {
        case AMMO_ROUND: return "ROUND";
        case AMMO_CHAIN: return "CHAIN";
        case AMMO_GRAPE: return "GRAPE";
        default:         return "ROUND";
    }
}

/* Base RGB888 colors per voxel material (rich historical maritime palette) */
static const RGB8 k_mat_rgb[MAT_COUNT] = {
    [MAT_EMPTY]         = {   0,   0,   0 },
    [MAT_COPPER_HULL]   = { 132,  52,  36 }, /* Patinated copper sheathing */
    [MAT_OAK_DARK]      = {  76,  48,  28 }, /* Weathered English oak */
    [MAT_OAK_MID]       = { 112,  74,  44 }, /* Warm teak bulwarks */
    [MAT_DECK_PLANK]    = { 154, 114,  72 }, /* Sun-bleached deck planks */
    [MAT_OAK_LIGHT]     = { 166, 122,  74 }, /* Spars, rails & yards */
    [MAT_HULL_BLACK]    = {  38,  40,  46 }, /* Tarred gun-deck strake */
    [MAT_HULL_OCHRE]    = { 218, 170,  72 }, /* Nelson checker ochre band */
    [MAT_HULL_BLUE]     = {  46,  76, 128 }, /* French Royal Navy slate azure */
    [MAT_HULL_GREEN]    = {  44, 102,  66 }, /* Dutch merchant emerald trim */
    [MAT_HULL_CRIMSON]  = { 142,  38,  34 }, /* Spanish imperial burgundy hull */
    [MAT_GUNPORT_RED]   = { 172,  36,  30 }, /* Crimson inner gunport */
    [MAT_GOLD_TRIM]     = { 246, 198,  56 }, /* Gilded stern carving & figurehead */
    [MAT_CANNON_IRON]   = {  46,  50,  58 }, /* Cast iron 18-pounders */
    [MAT_CABIN_GLASS]   = {  84, 124, 152 }, /* Stern gallery leaded panes */
    [MAT_LANTERN_GLOW]  = { 255, 212,  92 }, /* Warm oil lantern */
    [MAT_RIGGING]       = {  44,  38,  34 }, /* Tarred shrouds */
    [MAT_CHARRED_WOOD]  = {  34,  26,  22 }, /* Cannon-blasted splinter edge */
    [MAT_BURNING_EMBER] = { 255, 112,  24 }  /* Glowing ember rim on fresh craters */
};

static const Vec3 k_face_normals[6] = {
    {  1,  0,  0 }, { -1,  0,  0 },
    {  0,  1,  0 }, {  0, -1,  0 },
    {  0,  0,  1 }, {  0,  0, -1 }
};

/* ---------------- Ship Transform Helpers ---------------- */
typedef struct {
    Vec3 rx, ry, rz; /* local X (right), Y (up), Z (forward) in world space */
} ShipBasis;

static ShipBasis ship_get_basis(const VoxelShip *s) {
    float cy = cosf(s->yaw),   sy = sinf(s->yaw);
    float cp = cosf(s->pitch), sp = sinf(s->pitch);
    float tot_roll = s->roll + s->list_roll;
    float cr = cosf(tot_roll), sr = sinf(tot_roll);

    /* Apply Roll (Z), then Pitch (X), then Yaw (Y) */
    ShipBasis b;
    /* Local X = (1,0,0) -> roll(cr, sr, 0) -> pitch(cr, sr*cp, sr*sp) -> yaw */
    float x1 = cr, y1 = sr * cp, z1 = sr * sp;
    b.rx = v3(x1 * cy + z1 * sy, y1, -x1 * sy + z1 * cy);

    /* Local Y = (0,1,0) -> roll(-sr, cr, 0) -> pitch(-sr, cr*cp, cr*sp) -> yaw */
    float x2 = -sr, y2 = cr * cp, z2 = cr * sp;
    b.ry = v3(x2 * cy + z2 * sy, y2, -x2 * sy + z2 * cy);

    /* Local Z = (0,0,1) -> roll(0,0,1) -> pitch(0, -sp, cp) -> yaw */
    float y3 = -sp, z3 = cp;
    b.rz = v3(z3 * sy, y3, z3 * cy);
    return b;
}

static inline Vec3 ship_local_to_world(const VoxelShip *s, const ShipBasis *b, Vec3 l) {
    return v3(
        s->pos.x + l.x * b->rx.x + l.y * b->ry.x + l.z * b->rz.x,
        s->pos.y + l.x * b->rx.y + l.y * b->ry.y + l.z * b->rz.y,
        s->pos.z + l.x * b->rx.z + l.y * b->ry.z + l.z * b->rz.z
    );
}

static inline Vec3 ship_dir_to_world(const ShipBasis *b, Vec3 d) {
    return v3(
        d.x * b->rx.x + d.y * b->ry.x + d.z * b->rz.x,
        d.x * b->rx.y + d.y * b->ry.y + d.z * b->rz.y,
        d.x * b->rx.z + d.y * b->ry.z + d.z * b->rz.z
    );
}

static inline Vec3 ship_world_to_local(const VoxelShip *s, const ShipBasis *b, Vec3 w) {
    Vec3 d = v3_sub(w, s->pos);
    return v3(v3_dot(d, b->rx), v3_dot(d, b->ry), v3_dot(d, b->rz));
}

/* ---------------- Voxel Grid Helpers ---------------- */
static inline bool vox_solid(const VoxelShip *s, int x, int y, int z) {
    if (x < 0 || x >= SHIP_GX || y < 0 || y >= SHIP_GY || z < 0 || z >= SHIP_GZ) return false;
    return s->voxels[y][z][x] != MAT_EMPTY;
}

static inline void vox_set(VoxelShip *s, int x, int y, int z, uint8_t mat) {
    if (x < 0 || x >= SHIP_GX || y < 0 || y >= SHIP_GY || z < 0 || z >= SHIP_GZ) return;
    s->voxels[y][z][x] = mat;
}

/* Baked Minecraft/Teardown-style vertex AO for a single quad corner (0..3 occluders) */
static uint8_t compute_corner_ao(const VoxelShip *s, int nx, int ny, int nz,
                                 int ux, int uy, int uz, int vx, int vy, int vz) {
    int s1 = vox_solid(s, nx + ux, ny + uy, nz + uz) ? 1 : 0;
    int s2 = vox_solid(s, nx + vx, ny + vy, nz + vz) ? 1 : 0;
    int cr = vox_solid(s, nx + ux + vx, ny + uy + vy, nz + uz + vz) ? 1 : 0;
    int occ = (s1 && s2) ? 3 : (s1 + s2 + cr);
    static const uint8_t ao_lut[4] = { 255, 212, 168, 126 };
    return ao_lut[occ];
}

/* ---------------- Fast Chunk Greedy Mesher ---------------- */
static void remesh_chunk(VoxelShip *s, int cx, int cy, int cz) {
    ShipChunk *ch = &s->chunks[cy][cz][cx];
    ch->quad_count = 0;
    ch->dirty = false;

    int x0 = cx * SHIP_CHUNK_SZ, x1 = x0 + SHIP_CHUNK_SZ;
    int y0 = cy * SHIP_CHUNK_SZ, y1 = y0 + SHIP_CHUNK_SZ;
    int z0 = cz * SHIP_CHUNK_SZ, z1 = z0 + SHIP_CHUNK_SZ;
    if (x1 > SHIP_GX) x1 = SHIP_GX;
    if (y1 > SHIP_GY) y1 = SHIP_GY;
    if (z1 > SHIP_GZ) z1 = SHIP_GZ;

    float vs = s->voxel_size;
    float px = s->pivot.x, py = s->pivot.y, pz = s->pivot.z;

    ch->center = v3(
        ((float)(x0 + x1) * 0.5f - px) * vs,
        ((float)(y0 + y1) * 0.5f - py) * vs,
        ((float)(z0 + z1) * 0.5f - pz) * vs
    );
    float rx = (float)(x1 - x0) * 0.5f * vs;
    float ry = (float)(y1 - y0) * 0.5f * vs;
    float rz = (float)(z1 - z0) * 0.5f * vs;
    ch->radius = sqrtf(rx * rx + ry * ry + rz * rz) + 0.15f;

    /* For each of the 6 axis-aligned face directions, greedy-merge coplanar quads in 2D slices! */
    for (int face = 0; face < 6; face++) {
        int axis = face >> 1;      /* 0:X, 1:Y, 2:Z */
        int sign = (face & 1) ? -1 : 1;
        int u_ax = (axis == 0) ? 2 : 0; /* Z for X-faces, X for Y/Z-faces */
        int v_ax = (axis == 1) ? 2 : 1; /* Z for Y-faces, Y for X/Z-faces */

        int d_min = (axis == 0) ? x0 : ((axis == 1) ? y0 : z0);
        int d_max = (axis == 0) ? x1 : ((axis == 1) ? y1 : z1);
        int u_min = (u_ax == 0) ? x0 : ((u_ax == 1) ? y0 : z0);
        int u_max = (u_ax == 0) ? x1 : ((u_ax == 1) ? y1 : z1);
        int v_min = (v_ax == 0) ? x0 : ((v_ax == 1) ? y0 : z0);
        int v_max = (v_ax == 0) ? x1 : ((v_ax == 1) ? y1 : z1);

        int du = u_max - u_min;
        int dv = v_max - v_min;

        for (int d = d_min; d < d_max; d++) {
            uint64_t mask[SHIP_CHUNK_SZ][SHIP_CHUNK_SZ];
            uint8_t  ao_pack[SHIP_CHUNK_SZ][SHIP_CHUNK_SZ][4];
            memset(mask, 0, sizeof(mask));

            for (int vi = 0; vi < dv; vi++) {
                for (int ui = 0; ui < du; ui++) {
                    int p[3];
                    p[axis] = d;
                    p[u_ax] = u_min + ui;
                    p[v_ax] = v_min + vi;
                    uint8_t m = s->voxels[p[1]][p[2]][p[0]];
                    if (m == MAT_EMPTY) continue;

                    int n[3] = { p[0], p[1], p[2] };
                    n[axis] += sign;
                    if (vox_solid(s, n[0], n[1], n[2])) continue;

                    int u_vec[3] = { 0, 0, 0 }; u_vec[u_ax] = 1;
                    int v_vec[3] = { 0, 0, 0 }; v_vec[v_ax] = 1;

                    uint8_t a0 = compute_corner_ao(s, n[0], n[1], n[2], -u_vec[0], -u_vec[1], -u_vec[2], -v_vec[0], -v_vec[1], -v_vec[2]);
                    uint8_t a1 = compute_corner_ao(s, n[0], n[1], n[2],  u_vec[0],  u_vec[1],  u_vec[2], -v_vec[0], -v_vec[1], -v_vec[2]);
                    uint8_t a2 = compute_corner_ao(s, n[0], n[1], n[2],  u_vec[0],  u_vec[1],  u_vec[2],  v_vec[0],  v_vec[1],  v_vec[2]);
                    uint8_t a3 = compute_corner_ao(s, n[0], n[1], n[2], -u_vec[0], -u_vec[1], -u_vec[2],  v_vec[0],  v_vec[1],  v_vec[2]);

                    /* Subtle plank/plate variation along Y or Z for crisp visual grain */
                    uint8_t svar = (uint8_t)(((p[1] * 3 + (p[2] >> 1) + p[0]) & 3));
                    if (m == MAT_OAK_DARK || m == MAT_OAK_MID || m == MAT_DECK_PLANK) {
                        svar = (uint8_t)(p[1] & 1); /* Horizontal strake planks! */
                    } else if (m == MAT_COPPER_HULL) {
                        svar = (uint8_t)(((p[2] >> 1) + p[1]) & 1);
                    } else {
                        svar = 0;
                    }

                    ao_pack[vi][ui][0] = a0;
                    ao_pack[vi][ui][1] = a1;
                    ao_pack[vi][ui][2] = a2;
                    ao_pack[vi][ui][3] = a3;
                    mask[vi][ui] = (uint64_t)m | ((uint64_t)svar << 8) |
                                   ((uint64_t)a0 << 16) | ((uint64_t)a1 << 24) |
                                   ((uint64_t)a2 << 32) | ((uint64_t)a3 << 40);
                }
            }

            /* Greedy 2D rectangle extraction */
            for (int vi = 0; vi < dv; vi++) {
                for (int ui = 0; ui < du; ui++) {
                    uint64_t key = mask[vi][ui];
                    if (key == 0) continue;

                    int w_span = 1;
                    while (ui + w_span < du && mask[vi][ui + w_span] == key) w_span++;

                    int h_span = 1;
                    bool done = false;
                    while (vi + h_span < dv && !done) {
                        for (int k = 0; k < w_span; k++) {
                            if (mask[vi + h_span][ui + k] != key) {
                                done = true;
                                break;
                            }
                        }
                        if (!done) h_span++;
                    }

                    for (int yk = 0; yk < h_span; yk++)
                        for (int xk = 0; xk < w_span; xk++)
                            mask[vi + yk][ui + xk] = 0;

                    if (ch->quad_count >= MAX_CHUNK_QUADS) continue;

                    /* Emit 4 quad corners in outward-normal winding: (q1-q0) x (q2-q0) == +face_normal */
                    float fd = (float)(d + (sign > 0 ? 1 : 0));
                    float fu0 = (float)(u_min + ui);
                    float fu1 = (float)(u_min + ui + w_span);
                    float fv0 = (float)(v_min + vi);
                    float fv1 = (float)(v_min + vi + h_span);

                    float c0[3], c1[3], c2[3], c3[3];
                    c0[axis] = c1[axis] = c2[axis] = c3[axis] = fd;
                    c0[u_ax] = fu0; c0[v_ax] = fv0;
                    c1[u_ax] = fu1; c1[v_ax] = fv0;
                    c2[u_ax] = fu1; c2[v_ax] = fv1;
                    c3[u_ax] = fu0; c3[v_ax] = fv1;

                    /* Check cross(c1-c0, c2-c0) against face normal; flip order if needed */
                    Vec3 e1 = v3(c1[0] - c0[0], c1[1] - c0[1], c1[2] - c0[2]);
                    Vec3 e2 = v3(c2[0] - c0[0], c2[1] - c0[1], c2[2] - c0[2]);
                    Vec3 cr = v3_cross(e1, e2);
                    bool flip = (v3_dot(cr, k_face_normals[face]) < 0.0f);

                    VoxelQuad *q = &ch->quads[ch->quad_count++];
                    q->face = (uint8_t)face;
                    q->mat = (uint8_t)(key & 0xFF);
                    q->shade_var = (uint8_t)((key >> 8) & 0xFF);

                    float *pts[4] = { c0, flip ? c3 : c1, c2, flip ? c1 : c3 };
                    uint8_t aos[4] = {
                        ao_pack[vi][ui][0],
                        flip ? ao_pack[vi][ui][3] : ao_pack[vi][ui][1],
                        ao_pack[vi][ui][2],
                        flip ? ao_pack[vi][ui][1] : ao_pack[vi][ui][3]
                    };

                    for (int k = 0; k < 4; k++) {
                        q->x[k] = (pts[k][0] - px) * vs;
                        q->y[k] = (pts[k][1] - py) * vs;
                        q->z[k] = (pts[k][2] - pz) * vs;
                        q->ao[k] = aos[k];
                    }
                }
            }
        }
    }
}

void ship_voxel_remesh_dirty(VoxelShip *s) {
    for (int cy = 0; cy < SHIP_CY; cy++)
        for (int cz = 0; cz < SHIP_CZ; cz++)
            for (int cx = 0; cx < SHIP_CX; cx++)
                if (s->chunks[cy][cz][cx].dirty)
                    remesh_chunk(s, cx, cy, cz);
}

static void mark_all_dirty(VoxelShip *s) {
    int count = 0;
    for (int y = 0; y < SHIP_GY; y++)
        for (int z = 0; z < SHIP_GZ; z++)
            for (int x = 0; x < SHIP_GX; x++)
                if (s->voxels[y][z][x] != MAT_EMPTY) count++;
    s->total_voxels = count;
    s->intact_voxels = count;

    for (int cy = 0; cy < SHIP_CY; cy++)
        for (int cz = 0; cz < SHIP_CZ; cz++)
            for (int cx = 0; cx < SHIP_CX; cx++)
                s->chunks[cy][cz][cx].dirty = true;
    ship_voxel_remesh_dirty(s);
}

static void add_lantern(VoxelShip *s, int x, int y, int z) {
    vox_set(s, x, y, z, MAT_LANTERN_GLOW);
    if (s->lantern_count < MAX_SHIP_LANTERNS) {
        s->lantern_local[s->lantern_count++] = v3(
            ((float)x + 0.5f - s->pivot.x) * s->voxel_size,
            ((float)y + 0.5f - s->pivot.y) * s->voxel_size,
            ((float)z + 0.5f - s->pivot.z) * s->voxel_size
        );
    }
}

static void add_square_sail_mesh(VoxelShip *s, int mast_idx, float mz_vox,
                                 float y_top_vox, float y_bot_vox,
                                 float half_w_top, float half_w_bot, bool pirate) {
    if (s->sail_count >= MAX_SHIP_SAILS) return;
    ShipSail *sl = &s->sails[s->sail_count++];
    sl->active = true;
    sl->mast_idx = mast_idx;
    sl->is_triangular = false;
    sl->belly_scale = 1.0f;
    sl->is_pirate = pirate;

    float vs = s->voxel_size;
    float cx = (float)s->pivot.x;
    float z = ((mz_vox + 0.9f) - s->pivot.z) * vs;
    float yt = (y_top_vox - s->pivot.y) * vs;
    float yb = (y_bot_vox - s->pivot.y) * vs;

    sl->top_l = v3((-half_w_top) * vs, yt, z);
    sl->top_r = v3(( half_w_top) * vs, yt, z);
    sl->bot_l = v3((-half_w_bot) * vs, yb, z + 0.15f);
    sl->bot_r = v3(( half_w_bot) * vs, yb, z + 0.15f);
    (void)cx;
}

static void add_jib_sail_mesh(VoxelShip *s, float z_mast, float y_mast,
                              float z_tip, float y_tip, float z_base, float y_base, bool pirate) {
    if (s->sail_count >= MAX_SHIP_SAILS) return;
    ShipSail *sl = &s->sails[s->sail_count++];
    sl->active = true;
    sl->mast_idx = 2; /* tied to foremast */
    sl->is_triangular = true;
    sl->belly_scale = 0.75f;
    sl->is_pirate = pirate;

    float vs = s->voxel_size;
    sl->top_l = v3(0.0f, (y_mast - s->pivot.y) * vs, (z_mast - s->pivot.z) * vs);
    sl->top_r = sl->top_l;
    sl->bot_l = v3(0.0f, (y_base - s->pivot.y) * vs, (z_base - s->pivot.z) * vs);
    sl->bot_r = v3(0.0f, (y_tip  - s->pivot.y) * vs, (z_tip  - s->pivot.z) * vs);
}

/* Helper: sweeping Mediterranean Lateen / Fore-and-Aft Gaff Sail (angled along ship Z!) */
static void add_lateen_sail_mesh(VoxelShip *s, int mast_idx, float mz_vox,
                                 float y_peak_vox, float z_fore_vox, float y_fore_vox,
                                 float z_aft_vox, float y_aft_vox, bool pirate) {
    if (s->sail_count >= MAX_SHIP_SAILS) return;
    ShipSail *sl = &s->sails[s->sail_count++];
    sl->active = true;
    sl->mast_idx = mast_idx;
    sl->is_triangular = true;
    sl->belly_scale = 0.95f;
    sl->is_pirate = pirate;

    float vs = s->voxel_size;
    /* Peak of lateen yard angled gracefully aft & high */
    sl->top_l = v3(0.0f, (y_peak_vox - s->pivot.y) * vs, (z_aft_vox  - s->pivot.z) * vs);
    sl->top_r = sl->top_l;
    sl->bot_l = v3(0.0f, (y_aft_vox  - s->pivot.y) * vs, (z_aft_vox + 0.5f - s->pivot.z) * vs);
    sl->bot_r = v3(0.0f, (y_fore_vox - s->pivot.y) * vs, (z_fore_vox - s->pivot.z) * vs);
    (void)mz_vox;
}

/* ---------------- Unified Parametric 11-Class Modular Voxel Ship Builder ---------------- */
typedef struct {
    int   z_min, z_max;
    float max_beam;
    int   waist_h, stern_h, bow_h;
    int   deck_y, stern_deck_y;
    bool  twin_gundeck;
    bool  is_lateen;       /* Sweeping triangular lateen/gaff sails (Xebec & Schooner!) */
    bool  has_bow_mortar;  /* Huge open foredeck brass siege mortar (Bomb Ketch!) */
    int   mast_count;      /* 1, 2, or 3 */
    int   mz[3], mb[3], mt[3];
    int   w_lo[3], w_tp[3];
    int   bowsprit_len;
    float voxel_size;
    float pivot_y;
    float base_speed;
    float base_hp;
    int   base_crew;
    int   guns_per_side;
    float reload_s;
} ShipBlueprint;

static const ShipBlueprint k_blueprints[SHIP_CLASS_COUNT] = {
    /* 0: BERMUDA SLOOP — nimble 1-mast pirate starter! */
    [SHIP_SLOOP] = {
        .z_min = 12, .z_max = 34, .max_beam = 3.4f,
        .waist_h = 5, .stern_h = 7, .bow_h = 6, .deck_y = 4, .stern_deck_y = 6,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = false, .mast_count = 1,
        .mz = { 0, 22, 0 }, .mb = { 0, 4, 0 }, .mt = { 0, 26, 0 },
        .w_lo = { 0, 5, 0 }, .w_tp = { 0, 3, 0 },
        .bowsprit_len = 6, .voxel_size = 0.38f, .pivot_y = 2.9f,
        .base_speed = 9.4f, .base_hp = 65.0f, .base_crew = 32, .guns_per_side = 2, .reload_s = 2.9f
    },
    /* 1: CORSAIR SCHOONER — blazing-fast narrow 2-mast fore-and-aft blockade runner! */
    [SHIP_SCHOONER] = {
        .z_min = 10, .z_max = 38, .max_beam = 3.4f,
        .waist_h = 5, .stern_h = 7, .bow_h = 6, .deck_y = 4, .stern_deck_y = 6,
        .twin_gundeck = false, .is_lateen = true, .has_bow_mortar = false, .mast_count = 2,
        .mz = { 0, 18, 29 }, .mb = { 0, 4, 4 }, .mt = { 0, 27, 25 },
        .w_lo = { 0, 3, 3 }, .w_tp = { 0, 2, 2 },
        .bowsprit_len = 8, .voxel_size = 0.38f, .pivot_y = 2.9f,
        .base_speed = 9.8f, .base_hp = 72.0f, .base_crew = 38, .guns_per_side = 3, .reload_s = 2.8f
    },
    /* 2: BARBARY XEBEC — razor-sharp Mediterranean 3-mast Lateen upwind hunter (+25% upwind!) */
    [SHIP_XEBEC] = {
        .z_min = 6, .z_max = 40, .max_beam = 3.8f,
        .waist_h = 5, .stern_h = 8, .bow_h = 7, .deck_y = 4, .stern_deck_y = 7,
        .twin_gundeck = false, .is_lateen = true, .has_bow_mortar = false, .mast_count = 3,
        .mz = { 12, 22, 32 }, .mb = { 7, 4, 4 }, .mt = { 21, 28, 24 },
        .w_lo = { 2, 3, 2 }, .w_tp = { 1, 2, 1 },
        .bowsprit_len = 7, .voxel_size = 0.39f, .pivot_y = 2.9f,
        .base_speed = 9.6f, .base_hp = 82.0f, .base_crew = 54, .guns_per_side = 4, .reload_s = 3.0f
    },
    /* 3: BRIGANTINE — sleek 2-mast corsair raider! */
    [SHIP_BRIGANTINE] = {
        .z_min = 9, .z_max = 37, .max_beam = 4.0f,
        .waist_h = 6, .stern_h = 8, .bow_h = 7, .deck_y = 5, .stern_deck_y = 7,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = false, .mast_count = 2,
        .mz = { 0, 18, 30 }, .mb = { 0, 5, 5 }, .mt = { 0, 27, 24 },
        .w_lo = { 0, 5, 4 }, .w_tp = { 0, 3, 2 },
        .bowsprit_len = 6, .voxel_size = 0.39f, .pivot_y = 3.1f,
        .base_speed = 9.0f, .base_hp = 85.0f, .base_crew = 46, .guns_per_side = 3, .reload_s = 3.2f
    },
    /* 4: MERCHANT FLUYT — wide pot-bellied cargo hauler! */
    [SHIP_FLUYT] = {
        .z_min = 8, .z_max = 37, .max_beam = 5.6f,
        .waist_h = 7, .stern_h = 10, .bow_h = 7, .deck_y = 6, .stern_deck_y = 9,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = false, .mast_count = 3,
        .mz = { 13, 23, 32 }, .mb = { 9, 6, 6 }, .mt = { 21, 27, 23 },
        .w_lo = { 4, 5, 4 }, .w_tp = { 2, 3, 2 },
        .bowsprit_len = 5, .voxel_size = 0.40f, .pivot_y = 3.4f,
        .base_speed = 7.2f, .base_hp = 95.0f, .base_crew = 40, .guns_per_side = 3, .reload_s = 4.4f
    },
    /* 5: BOMB KETCH — sturdy 2-master w/ massive open-foredeck brass siege mortar! */
    [SHIP_BOMB_KETCH] = {
        .z_min = 8, .z_max = 36, .max_beam = 4.9f,
        .waist_h = 6, .stern_h = 9, .bow_h = 7, .deck_y = 5, .stern_deck_y = 8,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = true, .mast_count = 2,
        .mz = { 12, 21, 0 }, .mb = { 8, 5, 0 }, .mt = { 21, 28, 0 },
        .w_lo = { 4, 5, 0 }, .w_tp = { 2, 3, 0 },
        .bowsprit_len = 6, .voxel_size = 0.40f, .pivot_y = 3.2f,
        .base_speed = 7.6f, .base_hp = 115.0f, .base_crew = 50, .guns_per_side = 3, .reload_s = 3.8f
    },
    /* 6: WAR CORVETTE — flush-deck 3-mast Royal Navy pirate hunter! */
    [SHIP_CORVETTE] = {
        .z_min = 7, .z_max = 38, .max_beam = 4.1f,
        .waist_h = 6, .stern_h = 7, .bow_h = 6, .deck_y = 5, .stern_deck_y = 6,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = false, .mast_count = 3,
        .mz = { 13, 23, 32 }, .mb = { 6, 5, 5 }, .mt = { 22, 29, 25 },
        .w_lo = { 4, 5, 4 }, .w_tp = { 2, 3, 2 },
        .bowsprit_len = 7, .voxel_size = 0.39f, .pivot_y = 3.1f,
        .base_speed = 9.1f, .base_hp = 96.0f, .base_crew = 56, .guns_per_side = 4, .reload_s = 3.3f
    },
    /* 7: FAST FRIGATE — sleek 3-mast warship! */
    [SHIP_FRIGATE] = {
        .z_min = 6, .z_max = 38, .max_beam = 4.4f,
        .waist_h = 6, .stern_h = 9, .bow_h = 7, .deck_y = 5, .stern_deck_y = 8,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = false, .mast_count = 3,
        .mz = { 13, 23, 32 }, .mb = { 8, 5, 5 }, .mt = { 22, 29, 25 },
        .w_lo = { 4, 5, 4 }, .w_tp = { 2, 3, 2 },
        .bowsprit_len = 6, .voxel_size = 0.40f, .pivot_y = 3.2f,
        .base_speed = 8.6f, .base_hp = 108.0f, .base_crew = 62, .guns_per_side = 4, .reload_s = 3.6f
    },
    /* 8: EAST INDIAMAN — broad armed treasure carrack w/ ornate gilded stern! */
    [SHIP_INDIAMAN] = {
        .z_min = 4, .z_max = 40, .max_beam = 5.7f,
        .waist_h = 8, .stern_h = 12, .bow_h = 9, .deck_y = 7, .stern_deck_y = 11,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = false, .mast_count = 3,
        .mz = { 11, 22, 33 }, .mb = { 11, 7, 7 }, .mt = { 25, 32, 28 },
        .w_lo = { 5, 6, 5 }, .w_tp = { 3, 3, 2 },
        .bowsprit_len = 7, .voxel_size = 0.42f, .pivot_y = 3.8f,
        .base_speed = 7.5f, .base_hp = 165.0f, .base_crew = 76, .guns_per_side = 4, .reload_s = 4.0f
    },
    /* 9: WAR GALLEON — towering gilded stern castle & heavy broadside! */
    [SHIP_GALLEON] = {
        .z_min = 4, .z_max = 39, .max_beam = 5.2f,
        .waist_h = 7, .stern_h = 11, .bow_h = 8, .deck_y = 6, .stern_deck_y = 10,
        .twin_gundeck = false, .is_lateen = false, .has_bow_mortar = false, .mast_count = 3,
        .mz = { 11, 22, 33 }, .mb = { 10, 6, 7 }, .mt = { 25, 32, 28 },
        .w_lo = { 5, 6, 5 }, .w_tp = { 2, 3, 2 },
        .bowsprit_len = 8, .voxel_size = 0.42f, .pivot_y = 3.6f,
        .base_speed = 8.2f, .base_hp = 145.0f, .base_crew = 84, .guns_per_side = 5, .reload_s = 3.5f
    },
    /* 10: 1ST-RATE MAN-O-WAR — colossal twin-gundeck floating fortress! */
    [SHIP_MANOWAR] = {
        .z_min = 2, .z_max = 41, .max_beam = 6.0f,
        .waist_h = 9, .stern_h = 13, .bow_h = 10, .deck_y = 8, .stern_deck_y = 12,
        .twin_gundeck = true, .is_lateen = false, .has_bow_mortar = false, .mast_count = 3,
        .mz = { 10, 22, 34 }, .mb = { 12, 8, 8 }, .mt = { 27, 33, 30 },
        .w_lo = { 5, 6, 5 }, .w_tp = { 3, 4, 3 },
        .bowsprit_len = 6, .voxel_size = 0.44f, .pivot_y = 4.1f,
        .base_speed = 7.3f, .base_hp = 220.0f, .base_crew = 124, .guns_per_side = 6, .reload_s = 3.9f
    }
};

void ship_class_stats(ShipClassId cls, int *out_guns, int *out_crew, float *out_speed) {
    if (cls < 0 || cls >= SHIP_CLASS_COUNT) cls = SHIP_GALLEON;
    const ShipBlueprint *bp = &k_blueprints[cls];
    if (out_guns)  *out_guns  = bp->guns_per_side * 2;
    if (out_crew)  *out_crew  = bp->base_crew;
    if (out_speed) *out_speed = bp->base_speed;
}

void ship_voxel_build(VoxelShip *s, ShipClassId cls, const ShipStyle *style, bool is_player) {
    if (cls < 0 || cls >= SHIP_CLASS_COUNT) cls = SHIP_GALLEON;
    const ShipBlueprint *bp = &k_blueprints[cls];
    ShipStyle st = style ? *style : (ShipStyle){ is_player ? PAINT_CORSAIR : PAINT_ROYAL_NAVY,
                                                  is_player ? SAIL_WEATHERED : SAIL_IVORY, true, false };

    /* Preserve live world transform & name if rebuilding a ship in-place at the Shipyard! */
    Vec3  old_pos = s->pos;
    float old_yaw = s->yaw;
    char  old_name[28];
    memcpy(old_name, s->name, sizeof(old_name));
    bool  keep_tf = (s->total_voxels > 0);

    memset(s, 0, sizeof(VoxelShip));
    s->active     = true;
    s->is_ally    = is_player;
    s->is_pirate  = is_player;
    s->ship_class = cls;
    s->style      = st;
    s->voxel_size = bp->voxel_size;
    s->pivot      = v3(9.0f, bp->pivot_y, 22.0f);
    s->sail_furl  = 0.78f;
    s->target_speed = bp->base_speed * (st.copper_bottom ? 1.14f : 1.0f);
    s->speed      = s->target_speed * 0.72f;
    s->length_m   = (float)(bp->z_max - bp->z_min) * bp->voxel_size;
    s->beam_m     = bp->max_beam * 2.0f * bp->voxel_size;
    s->max_hull_hp = bp->base_hp * (st.reinforced_hull ? 1.25f : 1.0f);
    s->hull_hp    = s->max_hull_hp;
    s->max_crew   = bp->base_crew;
    s->crew       = bp->base_crew;
    s->guns_per_side = bp->guns_per_side;
    s->base_reload_s = bp->reload_s;
    s->ammo       = AMMO_ROUND;
    s->gun_elev   = 0.45f;
    s->wind_eff   = 1.0f;
    s->sail_pct   = 100.0f;
    if (keep_tf) {
        s->pos = old_pos;
        s->yaw = old_yaw;
        memcpy(s->name, old_name, sizeof(s->name));
    } else {
        snprintf(s->name, sizeof(s->name), "%s", is_player ? "BLACK CORSAIR" : ship_class_name(cls));
    }

    /* Choose livery palette from ShipStyle */
    uint8_t mat_bottom = st.copper_bottom ? MAT_COPPER_HULL : MAT_OAK_DARK;
    uint8_t mat_strake = MAT_HULL_BLACK;
    uint8_t mat_band   = MAT_OAK_DARK;
    uint8_t mat_upper  = MAT_OAK_MID;
    uint8_t mat_trim   = MAT_GOLD_TRIM;
    switch (st.paint) {
        case PAINT_CORSAIR:    mat_strake = MAT_HULL_BLACK;   mat_band = MAT_OAK_DARK;     mat_upper = MAT_OAK_MID;     mat_trim = MAT_GOLD_TRIM;  break;
        case PAINT_ROYAL_NAVY: mat_strake = MAT_HULL_BLACK;   mat_band = MAT_HULL_OCHRE;   mat_upper = MAT_OAK_MID;     mat_trim = MAT_GOLD_TRIM;  break;
        case PAINT_SPANISH:    mat_strake = MAT_HULL_CRIMSON; mat_band = MAT_GOLD_TRIM;    mat_upper = MAT_HULL_CRIMSON;mat_trim = MAT_GOLD_TRIM;  break;
        case PAINT_FRENCH:     mat_strake = MAT_HULL_BLUE;    mat_band = MAT_OAK_LIGHT;    mat_upper = MAT_HULL_BLUE;   mat_trim = MAT_GOLD_TRIM;  break;
        case PAINT_DUTCH:      mat_strake = MAT_OAK_DARK;     mat_band = MAT_HULL_GREEN;   mat_upper = MAT_OAK_MID;     mat_trim = MAT_OAK_LIGHT;  break;
        default: break;
    }

    const int cx = 9;
    int z_stern_end = bp->z_min + 6;
    int z_bow_start = bp->z_max - 7;

    for (int z = bp->z_min; z <= bp->z_max; z++) {
        float t_bow   = (z > z_bow_start) ? ((float)(z - z_bow_start) / 7.5f) : 0.0f;
        float t_stern = (z < z_stern_end) ? ((float)(z_stern_end - z) / 6.5f) : 0.0f;
        float stern_pinch = (cls == SHIP_FLUYT) ? 0.32f : 0.22f;
        float beam_f = bp->max_beam * (1.0f - t_bow * t_bow * 0.85f) * (1.0f - t_stern * stern_pinch);
        int base_hw = (int)(beam_f + 0.5f);
        if (base_hw < 1) base_hw = 1;
        if (base_hw > 7) base_hw = 7;

        int hull_h = bp->waist_h;
        if (z <= z_stern_end) hull_h = bp->stern_h;
        else if (z <= z_stern_end + 3) hull_h = (bp->stern_h + bp->waist_h) >> 1;
        else if (z >= z_bow_start) hull_h = bp->bow_h;

        int deck_here = (z <= z_stern_end) ? bp->stern_deck_y :
                        ((z >= z_bow_start) ? (bp->bow_h - 1) : bp->deck_y);

        for (int y = 0; y <= hull_h; y++) {
            int hw = base_hw;
            if (y == 0) hw = (hw > 2) ? hw - 2 : 1;
            else if (y == 1) hw = (hw > 1) ? hw - 1 : 1;
            /* Historic tumblehome inward curve above gun deck (extra pronounced on Fluyt & Man-o-War!) */
            if (y >= bp->deck_y + 1 && hw > 3) hw -= 1;
            if (cls == SHIP_FLUYT && y >= bp->deck_y + 2 && hw > 2) hw -= 1;

            for (int dx = -hw; dx <= hw; dx++) {
                int x = cx + dx;
                bool is_wall   = (abs(dx) == hw || z == bp->z_min || z == bp->z_max);
                bool is_bottom = (y == 0);
                bool is_rail   = (y == hull_h && is_wall);

                if (is_wall || is_bottom) {
                    uint8_t mat = mat_upper;
                    if (y <= 2) mat = mat_bottom;
                    else if (y == 3 || y == 5 || (bp->twin_gundeck && y == 7)) mat = mat_strake;
                    else if (y == 4 || y == 6) mat = mat_band;
                    else if (is_rail) mat = st.reinforced_hull ? MAT_CANNON_IRON : MAT_OAK_LIGHT;

                    if (z == bp->z_min && (y == hull_h || y == hull_h - 3)) mat = mat_trim;
                    vox_set(s, x, y, z, mat);
                } else if (y == deck_here) {
                    vox_set(s, x, y, z, MAT_DECK_PLANK);
                } else if (y < deck_here) {
                    vox_set(s, x, y, z, MAT_OAK_DARK);
                }
            }
        }
    }

    /* Place Broadside Gunports & Protruding Cast-Iron Cannons evenly along waist */
    int gun_z0 = z_stern_end + 2;
    int gun_z1 = z_bow_start - 1;
    int ng = bp->guns_per_side;
    for (int gi = 0; gi < ng; gi++) {
        int gz = (ng > 1) ? (gun_z0 + (gi * (gun_z1 - gun_z0)) / (ng - 1)) : ((gun_z0 + gun_z1) >> 1);
        float t_bow = (gz > z_bow_start) ? ((float)(gz - z_bow_start) / 7.5f) : 0.0f;
        int hw = (int)(bp->max_beam * (1.0f - t_bow * t_bow * 0.85f) + 0.5f);
        if (hw > 7) hw = 7;
        int gy1 = bp->deck_y - 1;
        vox_set(s, cx - hw, gy1, gz, MAT_GUNPORT_RED);
        vox_set(s, cx + hw, gy1, gz, MAT_GUNPORT_RED);
        vox_set(s, cx - hw - 1, gy1, gz, MAT_CANNON_IRON);
        vox_set(s, cx + hw + 1, gy1, gz, MAT_CANNON_IRON);
        if (bp->twin_gundeck) {
            int gy2 = bp->deck_y - 3;
            vox_set(s, cx - hw, gy2, gz, MAT_GUNPORT_RED);
            vox_set(s, cx + hw, gy2, gz, MAT_GUNPORT_RED);
            vox_set(s, cx - hw - 1, gy2, gz, MAT_CANNON_IRON);
            vox_set(s, cx + hw + 1, gy2, gz, MAT_CANNON_IRON);
        }
    }

    /* Ornate Captain's Stern Gallery Windows + Gold Scrollwork */
    int sw = clampi((int)(bp->max_beam * 0.62f), 1, 4);
    for (int dx = -sw; dx <= sw; dx++) {
        vox_set(s, cx + dx, bp->stern_h - 2, bp->z_min, (abs(dx) & 1) ? MAT_CABIN_GLASS : mat_trim);
        if (bp->stern_h >= 10) {
            vox_set(s, cx + dx, bp->stern_h - 4, bp->z_min, ((abs(dx) & 1) == 0) ? MAT_CABIN_GLASS : MAT_OAK_DARK);
        }
    }

    /* Glowing Oil Lanterns (Great Stern Lantern + Waist Lamps + Bow Lamp) */
    vox_set(s, cx, bp->stern_h + 1, bp->z_min - 1, mat_trim);
    add_lantern(s, cx, bp->stern_h + 2, bp->z_min - 1);
    if (sw >= 2) {
        add_lantern(s, cx - 2, bp->stern_h + 1, bp->z_min);
        add_lantern(s, cx + 2, bp->stern_h + 1, bp->z_min);
    }
    int waist_hw = clampi((int)(bp->max_beam) - 1, 2, 5);
    add_lantern(s, cx - waist_hw, bp->waist_h + 1, 22);
    add_lantern(s, cx + waist_hw, bp->waist_h + 1, 22);
    add_lantern(s, cx, bp->bow_h + 1, bp->z_max - 1);

    /* Swept Bowsprit & Gilded Figurehead */
    vox_set(s, cx, bp->bow_h - 1, bp->z_max + 1, mat_trim);
    vox_set(s, cx, bp->bow_h,     bp->z_max + 1, mat_trim);
    for (int i = 0; i < bp->bowsprit_len; i++) {
        vox_set(s, cx, bp->bow_h + (i >> 1), bp->z_max + i, MAT_OAK_LIGHT);
    }

    /* Bomb Ketch Heavy Foredeck Brass & Iron Siege Mortar! */
    if (bp->has_bow_mortar) {
        int mz_m = 29;
        int my_m = bp->deck_y + 1;
        /* Heavy oak mortar bed + rotating iron carriage */
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++)
                vox_set(s, cx + dx, my_m, mz_m + dz, MAT_OAK_DARK);
        /* Angled colossal brass-banded siege mortar barrel! */
        vox_set(s, cx, my_m + 1, mz_m - 1, MAT_CANNON_IRON);
        vox_set(s, cx, my_m + 1, mz_m,     MAT_GOLD_TRIM);
        vox_set(s, cx, my_m + 2, mz_m,     MAT_CANNON_IRON);
        vox_set(s, cx, my_m + 2, mz_m + 1, MAT_GOLD_TRIM);
        vox_set(s, cx, my_m + 3, mz_m + 1, MAT_CANNON_IRON);
        vox_set(s, cx - 1, my_m + 1, mz_m, MAT_CANNON_IRON);
        vox_set(s, cx + 1, my_m + 1, mz_m, MAT_CANNON_IRON);
    }

    /* Masts, Fighting Tops, Yardarms & Subdivided 3D Billowing Cloth Sails (Square or Lateen!) */
    int front_mast_z = 22;
    int front_mast_top = 24;
    for (int mi = 0; mi < 3; mi++) {
        if (bp->mt[mi] == 0) {
            s->masts[mi].detached = true; /* Unused mast slot on 1-mast Sloop / 2-mast Brigantine/Schooner/Ketch */
            continue;
        }
        s->masts[mi].detached = false;
        s->masts[mi].mast_z = bp->mz[mi];
        s->masts[mi].base_y = bp->mb[mi];
        s->masts[mi].top_y  = bp->mt[mi];
        front_mast_z = bp->mz[mi];
        front_mast_top = bp->mt[mi];

        for (int y = bp->mb[mi]; y <= bp->mt[mi]; y++) {
            vox_set(s, cx, y, bp->mz[mi], MAT_OAK_LIGHT);
        }

        if (bp->is_lateen) {
            /* Sweeping diagonal Lateen / Gaff spar & billowing triangular fore-and-aft sail! */
            int y_mid = (bp->mb[mi] + bp->mt[mi]) >> 1;
            for (int k = -4; k <= 4; k++) {
                vox_set(s, cx, y_mid + (k >> 1), bp->mz[mi] - k, MAT_OAK_LIGHT);
            }
            add_lateen_sail_mesh(s, mi, (float)bp->mz[mi],
                                 (float)(bp->mt[mi] + 1),
                                 (float)(bp->mz[mi] + 5), (float)(bp->mb[mi] + 3),
                                 (float)(bp->mz[mi] - 5), (float)(bp->mb[mi] + 2), is_player);
        } else {
            int top_y = bp->mb[mi] + ((bp->mt[mi] - bp->mb[mi]) * 5) / 8;
            if (cls >= SHIP_CORVETTE || mi == 1) {
                for (int dx = -1; dx <= 1; dx++)
                    for (int dz = -1; dz <= 1; dz++)
                        vox_set(s, cx + dx, top_y, bp->mz[mi] + dz, MAT_OAK_DARK);
            }
            int y_lo  = bp->mb[mi] + 2;
            int y_hi  = top_y - 1;
            int y_top = bp->mt[mi] - 2;
            int w_lo  = bp->w_lo[mi];
            int w_tp  = bp->w_tp[mi];
            for (int dx = -w_lo; dx <= w_lo; dx++) vox_set(s, cx + dx, y_hi,  bp->mz[mi], MAT_OAK_LIGHT);
            for (int dx = -w_tp; dx <= w_tp; dx++) vox_set(s, cx + dx, y_top, bp->mz[mi], MAT_OAK_LIGHT);

            add_square_sail_mesh(s, mi, (float)bp->mz[mi], (float)y_hi, (float)y_lo,
                                 (float)w_lo, (float)w_lo + 0.4f, is_player);
            add_square_sail_mesh(s, mi, (float)bp->mz[mi], (float)y_top, (float)(top_y + 1),
                                 (float)w_tp + 0.35f, (float)w_lo - 0.5f, is_player);
        }
    }

    /* Triangular Fore Jib Sail stretching to the Bowsprit (Twin jibs on Schooner!) */
    add_jib_sail_mesh(s, (float)front_mast_z + 0.5f, (float)(front_mast_top - 3),
                      (float)(bp->z_max + bp->bowsprit_len - 1), (float)(bp->bow_h + 2.5f),
                      (float)(bp->z_max + 0.5f), (float)(bp->bow_h + 0.5f), is_player);
    if (cls == SHIP_SCHOONER) {
        add_jib_sail_mesh(s, (float)front_mast_z + 0.5f, (float)(front_mast_top - 1),
                          (float)(bp->z_max + bp->bowsprit_len + 1), (float)(bp->bow_h + 3.2f),
                          (float)(bp->z_max + 3.0f), (float)(bp->bow_h + 1.4f), is_player);
    }

    mark_all_dirty(s);
}

void ship_voxel_build_galleon(VoxelShip *s, bool pirate) {
    ShipStyle st = { pirate ? PAINT_CORSAIR : PAINT_SPANISH,
                     pirate ? SAIL_WEATHERED : SAIL_IVORY, true, false };
    ship_voxel_build(s, SHIP_GALLEON, &st, pirate);
}

void ship_voxel_build_frigate(VoxelShip *s, bool pirate) {
    ShipStyle st = { pirate ? PAINT_CORSAIR : PAINT_ROYAL_NAVY,
                     pirate ? SAIL_WEATHERED : SAIL_IVORY, true, false };
    ship_voxel_build(s, SHIP_FRIGATE, &st, pirate);
}

/* ---------------- Dynamic Particles & Broadside Combat FX ---------------- */
#define MAX_CANNONBALLS 72
#define MAX_SPLINTERS 140
#define MAX_SMOKE 110
#define MAX_BROADSIDE_Q 8

typedef struct {
    bool active;
    VoxelShip *shooter;
    bool starboard;
    AmmoType ammo;
    int  next_gun;
    int  total_guns;
    float timer;
} BroadsideQueue;

typedef struct {
    bool active;
    Vec3 pos, vel;
    bool from_player;
    AmmoType ammo;
    float spin;
    float life;
} Cannonball;

typedef struct {
    bool active;
    Vec3 pos, vel;
    RGB8 col;
    float size;
    float life;
    bool is_ember;
} SplinterFx;

typedef struct {
    bool active;
    Vec3 pos, vel;
    float radius;
    float life, max_life;
    bool is_splash;
    bool is_fire;
    bool is_ring;
} PuffFx;

static Cannonball     g_balls[MAX_CANNONBALLS];
static SplinterFx     g_splinters[MAX_SPLINTERS];
static PuffFx         g_puffs[MAX_SMOKE];
static BroadsideQueue g_bqueues[MAX_BROADSIDE_Q];
static CombatHitEvent g_pending_hit;

void fx_init(void) {
    memset(g_balls, 0, sizeof(g_balls));
    memset(g_splinters, 0, sizeof(g_splinters));
    memset(g_puffs, 0, sizeof(g_puffs));
    memset(g_bqueues, 0, sizeof(g_bqueues));
    memset(&g_pending_hit, 0, sizeof(g_pending_hit));
}

bool fx_pop_hit_event(CombatHitEvent *out) {
    if (g_pending_hit.kind == HIT_EV_NONE) return false;
    if (out) *out = g_pending_hit;
    g_pending_hit.kind = HIT_EV_NONE;
    return true;
}

static void push_hit_event(HitEventKind kind, const VoxelShip *victim) {
    /* Higher-priority events (RAKING / MAST_SNAP) win over lower ones */
    if (kind == HIT_EV_NONE) return;
    if (g_pending_hit.kind == HIT_EV_NONE || kind == HIT_EV_RAKING || kind == HIT_EV_MAST_SNAP) {
        g_pending_hit.kind = kind;
        g_pending_hit.victim_is_player = victim->is_ally;
        snprintf(g_pending_hit.victim_name, sizeof(g_pending_hit.victim_name), "%s", victim->name);
    }
}

static void spawn_puff_ex(Vec3 pos, Vec3 vel, float radius, float life, bool is_splash, bool is_fire, bool is_ring) {
    for (int i = 0; i < MAX_SMOKE; i++) {
        if (!g_puffs[i].active) {
            g_puffs[i].active = true;
            g_puffs[i].pos = pos;
            g_puffs[i].vel = vel;
            g_puffs[i].radius = radius;
            g_puffs[i].life = life;
            g_puffs[i].max_life = life;
            g_puffs[i].is_splash = is_splash;
            g_puffs[i].is_fire = is_fire;
            g_puffs[i].is_ring = is_ring;
            return;
        }
    }
}

static void spawn_puff(Vec3 pos, Vec3 vel, float radius, float life, bool is_splash, bool is_fire) {
    spawn_puff_ex(pos, vel, radius, life, is_splash, is_fire, false);
}

static void spawn_splinter(Vec3 pos, Vec3 vel, RGB8 col, float size, bool ember) {
    for (int i = 0; i < MAX_SPLINTERS; i++) {
        if (!g_splinters[i].active) {
            g_splinters[i].active = true;
            g_splinters[i].pos = pos;
            g_splinters[i].vel = vel;
            g_splinters[i].col = col;
            g_splinters[i].size = size;
            g_splinters[i].life = 1.6f + (float)(rand() % 18) * 0.1f;
            g_splinters[i].is_ember = ember;
            return;
        }
    }
}

/* Helper to compute effective sail integrity [0..100] from intact masts & canvas tears */
float ship_voxel_sail_integrity(const VoxelShip *s) {
    if (s->sail_count <= 0) return 0.0f;
    float tot = 0.0f;
    for (int i = 0; i < s->sail_count; i++) {
        if (!s->sails[i].active) continue;
        float dmg = (float)s->sail_damage[i];
        tot += clampf(1.0f - dmg * 0.25f, 0.20f, 1.0f);
    }
    return clampf((tot / (float)s->sail_count) * 100.0f, 0.0f, 100.0f);
}

static void snap_mast(VoxelShip *s, int mi, float fall_dir) {
    if (mi < 0 || mi >= 3 || s->masts[mi].detached) return;
    int mz = s->masts[mi].mast_z;
    s->masts[mi].detached = true;
    s->masts[mi].fall_angle = 0.0f;
    s->masts[mi].fall_dir = fall_dir;
    s->masts[mi].sink_timer = 0.0f;
    for (int y = s->masts[mi].base_y + 2; y < SHIP_GY; y++) {
        for (int z = mz - 1; z <= mz + 1; z++) {
            for (int x = 0; x < SHIP_GX; x++) {
                if (s->voxels[y][z][x] != MAT_EMPTY) {
                    s->voxels[y][z][x] = MAT_EMPTY;
                    s->chunks[y / SHIP_CHUNK_SZ][z / SHIP_CHUNK_SZ][x / SHIP_CHUNK_SZ].dirty = true;
                }
            }
        }
    }
    for (int si = 0; si < s->sail_count; si++) {
        if (s->sails[si].mast_idx == mi) s->sails[si].active = false;
    }
}

/* Carve a real voxel blast crater & apply Age-of-Sail Round/Chain/Grape + RAKING FIRE + Deck Fire! */
void ship_voxel_hit_world(VoxelShip *s, Vec3 world_hit, Vec3 shot_vel, AmmoType ammo) {
    ShipBasis b = ship_get_basis(s);
    Vec3 lp = ship_world_to_local(s, &b, world_hit);

    /* RAKING FIRE detection: shot travelling lengthwise through vulnerable Bow or Stern Gallery! */
    float vlx = fabsf(v3_dot(shot_vel, b.rx));
    float vlz = fabsf(v3_dot(shot_vel, b.rz));
    bool is_raking = (vlz > vlx * 1.30f + 2.0f) && (ammo == AMMO_ROUND || ammo == AMMO_GRAPE);

    float radius_m = (ammo == AMMO_ROUND) ? (is_raking ? 2.05f : 1.65f)
                   : ((ammo == AMMO_CHAIN) ? 1.15f : 0.65f);
    float vx = lp.x / s->voxel_size + s->pivot.x;
    float vy = lp.y / s->voxel_size + s->pivot.y;
    float vz = lp.z / s->voxel_size + s->pivot.z;
    float r_vox = radius_m / s->voxel_size;
    float r2 = r_vox * r_vox;
    float char_r2 = (r_vox + 1.35f) * (r_vox + 1.35f);

    int x0 = clampi((int)(vx - r_vox - 2), 0, SHIP_GX - 1);
    int x1 = clampi((int)(vx + r_vox + 2), 0, SHIP_GX - 1);
    int y0 = clampi((int)(vy - r_vox - 2), 0, SHIP_GY - 1);
    int y1 = clampi((int)(vy + r_vox + 2), 0, SHIP_GY - 1);
    int z0 = clampi((int)(vz - r_vox - 2), 0, SHIP_GZ - 1);
    int z1 = clampi((int)(vz + r_vox + 2), 0, SHIP_GZ - 1);

    int destroyed = 0;
    for (int y = y0; y <= y1; y++) {
        for (int z = z0; z <= z1; z++) {
            for (int x = x0; x <= x1; x++) {
                uint8_t m = s->voxels[y][z][x];
                if (m == MAT_EMPTY) continue;
                float dx = (float)x - vx;
                float dy = (float)y - vy;
                float dz = (float)z - vz;
                float d2 = dx * dx + dy * dy + dz * dz;
                if (d2 <= r2) {
                    s->voxels[y][z][x] = MAT_EMPTY;
                    s->intact_voxels--;
                    destroyed++;
                    if ((destroyed & 1) == 0) {
                        Vec3 sv = v3(
                            ((float)(rand() % 100) - 50.0f) * 0.20f,
                            4.5f + (float)(rand() % 60) * 0.14f,
                            ((float)(rand() % 100) - 50.0f) * 0.20f
                        );
                        spawn_splinter(world_hit, sv, k_mat_rgb[m], 0.36f, (destroyed % 5) == 0);
                    }
                    int cx = x / SHIP_CHUNK_SZ, cy = y / SHIP_CHUNK_SZ, cz = z / SHIP_CHUNK_SZ;
                    for (int dyc = -1; dyc <= 1; dyc++)
                        for (int dzc = -1; dzc <= 1; dzc++)
                            for (int dxc = -1; dxc <= 1; dxc++) {
                                int ncx = cx + dxc, ncy = cy + dyc, ncz = cz + dzc;
                                if (ncx >= 0 && ncx < SHIP_CX && ncy >= 0 && ncy < SHIP_CY && ncz >= 0 && ncz < SHIP_CZ)
                                    s->chunks[ncy][ncz][ncx].dirty = true;
                            }
                } else if (d2 <= char_r2 && m != MAT_LANTERN_GLOW && ammo != AMMO_GRAPE) {
                    s->voxels[y][z][x] = ((x + y + z) & 3) == 0 ? MAT_BURNING_EMBER : MAT_CHARRED_WOOD;
                    s->chunks[y / SHIP_CHUNK_SZ][z / SHIP_CHUNK_SZ][x / SHIP_CHUNK_SZ].dirty = true;
                }
            }
        }
    }

    /* Apply tactical hull / crew / sail / mast damage by ammo type (+ Raking Fire 1.9x crit!) */
    bool snapped_any = false;
    if (ammo == AMMO_ROUND) {
        s->hull_hp -= is_raking ? 19.5f : 10.5f;
        s->crew -= is_raking ? (3 + (rand() % 4)) : (1 + (rand() % 2));
        if (vy < 6.0f) {
            s->list_roll = clampf(s->list_roll + (lp.x > 0.0f ? 0.036f : -0.036f), -0.36f, 0.36f);
        }
        if (is_raking) push_hit_event(HIT_EV_RAKING, s);
        /* Lucky hot-shot / raking hit sparks a deck fire! */
        if (s->fire_timer <= 0.1f && ((is_raking && (rand() % 3) == 0) || (rand() % 11) == 0)) {
            s->fire_timer = 7.5f;
            push_hit_event(HIT_EV_DECK_FIRE, s);
        }
    } else if (ammo == AMMO_CHAIN) {
        s->hull_hp -= 3.8f;
        s->crew -= (rand() & 1);
        for (int si = 0; si < s->sail_count; si++) {
            if (!s->sails[si].active) continue;
            float scz = (s->sails[si].top_l.z + s->sails[si].bot_r.z) * 0.5f;
            if (fabsf(lp.z - scz) < 6.5f) {
                int nd = (int)s->sail_damage[si] + 2;
                s->sail_damage[si] = (uint8_t)(nd > 3 ? 3 : nd);
            }
        }
        int best_m = -1;
        float best_dz = 4.2f;
        for (int mi = 0; mi < 3; mi++) {
            if (s->masts[mi].detached) continue;
            float mz_m = ((float)s->masts[mi].mast_z - s->pivot.z) * s->voxel_size;
            float dz = fabsf(lp.z - mz_m);
            if (dz < best_dz) { best_dz = dz; best_m = mi; }
        }
        if (best_m >= 0 && (lp.y > 2.2f || (rand() % 3) == 0)) {
            snap_mast(s, best_m, (lp.x >= 0.0f) ? -1.0f : 1.0f);
            snapped_any = true;
            destroyed = 1;
        }
    } else { /* AMMO_GRAPE: sweeps decks -> massive crew casualties (double on Raking Fire!) */
        s->hull_hp -= 1.6f;
        s->crew -= is_raking ? (7 + (rand() % 6)) : (3 + (rand() % 4));
        if (is_raking) push_hit_event(HIT_EV_RAKING, s);
    }

    if (s->crew < 0) s->crew = 0;
    if (s->hull_hp < 0.0f) s->hull_hp = 0.0f;

    if (destroyed > 0) {
        for (int mi = 0; mi < 3; mi++) {
            if (s->masts[mi].detached) continue;
            int mz = s->masts[mi].mast_z;
            int broken = 0;
            for (int y = s->masts[mi].base_y; y <= s->masts[mi].base_y + 5; y++) {
                if (!vox_solid(s, 9, y, mz)) broken++;
            }
            if (broken >= 2) {
                snap_mast(s, mi, (lp.x >= 0.0f) ? -1.0f : 1.0f);
                snapped_any = true;
            }
        }
        ship_voxel_remesh_dirty(s);
    }
    if (snapped_any) push_hit_event(HIT_EV_MAST_SNAP, s);

    /* High impacts also tear nearby canvas on Round Shot */
    if (ammo == AMMO_ROUND) {
        for (int si = 0; si < s->sail_count; si++) {
            if (!s->sails[si].active) continue;
            float scz = (s->sails[si].top_l.z + s->sails[si].bot_r.z) * 0.5f;
            float scy = (s->sails[si].top_l.y + s->sails[si].bot_l.y) * 0.5f;
            if (fabsf(lp.z - scz) < 4.5f && fabsf(lp.y - scy) < 5.5f) {
                if (s->sail_damage[si] < 3) s->sail_damage[si]++;
            }
        }
    }

    s->sail_pct = ship_voxel_sail_integrity(s);

    /* Check Sinking or Surrender (enemy ships strike colors when crippled or crew decimated!) */
    if (s->hull_hp <= 0.0f && !s->sinking) {
        s->sinking = true;
        s->surrendered = false;
        s->sink_timer = 0.0f;
        aux_audio_trigger(CORSAIR_SFX_THUNDER, 0);
    } else if (!s->is_pirate && !s->sinking && !s->surrendered) {
        int masts_down = (s->masts[0].detached ? 1 : 0) + (s->masts[1].detached ? 1 : 0) + (s->masts[2].detached ? 1 : 0);
        if (s->hull_hp < s->max_hull_hp * 0.24f || s->crew <= 10 || masts_down >= 2) {
            s->surrendered = true;
        }
    }

    /* Blazing fireball + billowing smoke at impact */
    if (ammo == AMMO_GRAPE) {
        spawn_puff(world_hit, v3(0, 1.8f, 0), 0.9f, 0.25f, false, true);
    } else {
        spawn_puff(world_hit, v3(0, 1.5f, 0), 1.6f, 0.38f, false, true);
        for (int k = 0; k < 3; k++) {
            spawn_puff(
                v3_add(world_hit, v3(((float)(rand() % 20) - 10.0f) * 0.1f, 0.5f, ((float)(rand() % 20) - 10.0f) * 0.1f)),
                v3(((float)(rand() % 20) - 10.0f) * 0.18f, 2.2f + (float)k * 0.5f, ((float)(rand() % 20) - 10.0f) * 0.18f),
                1.35f, 2.0f, false, false
            );
        }
        g_weather.muzzle_flash = 0.90f;
        g_weather.muzzle_pos = world_hit;
        aux_audio_trigger(CORSAIR_SFX_SPLINTER, 35);
    }
}

void ship_voxel_blast_world(VoxelShip *s, Vec3 world_hit, float radius_m) {
    (void)radius_m;
    ship_voxel_hit_world(s, world_hit, v3(1.0f, 0.0f, 0.0f), AMMO_ROUND);
}

/* Exact kinematic splash distance matching fire_single_gun() for live water aiming arcs! */
float ship_voxel_get_gun_range(const VoxelShip *s) {
    float el = clampf(s->gun_elev, 0.0f, 1.0f);
    float vh, vy;
    if (s->ammo == AMMO_GRAPE) {
        vh = lerpf(24.0f, 30.0f, el);
        vy = lerpf(1.6f,  4.8f,  el);
    } else if (s->ammo == AMMO_CHAIN) {
        vh = lerpf(26.0f, 34.0f, el);
        vy = lerpf(3.2f,  9.2f,  el);
    } else {
        vh = lerpf(29.0f, 39.0f, el);
        vy = lerpf(1.9f,  8.6f,  el);
    }
    const float g = 11.5f;
    const float h0 = 1.2f;
    float t_air = (vy + sqrtf(vy * vy + 2.0f * g * h0)) / g;
    return clampf(vh * t_air + s->beam_m * 0.5f, 14.0f, 72.0f);
}

static void fire_single_gun(VoxelShip *shooter, bool starboard, int gun_idx, AmmoType ammo) {
    if (!shooter || !shooter->active || shooter->sinking) return;
    ShipBasis b = ship_get_basis(shooter);
    float side = starboard ? 1.0f : -1.0f;
    Vec3 dir = v3_scale(b.rx, side);

    if (gun_idx == 0 || gun_idx == 2 || gun_idx == 4) {
        aux_audio_trigger(CORSAIR_SFX_CANNON, starboard ? 72 : -72);
    }

    shooter->roll_vel -= side * 0.13f;

    int ng = shooter->guns_per_side > 0 ? shooter->guns_per_side : 5;
    float span = shooter->length_m * 0.44f;
    float frac = (ng > 1) ? ((float)gun_idx / (float)(ng - 1)) - 0.5f : 0.0f;
    float lz = frac * span;
    Vec3 muzzle = ship_local_to_world(shooter, &b, v3(side * (shooter->beam_m * 0.58f), 0.95f, lz));

    float el = clampf(shooter->gun_elev, 0.0f, 1.0f);
    int pellets = (ammo == AMMO_GRAPE) ? 3 : 1;
    float spd_base, elev_base;
    if (ammo == AMMO_GRAPE) {
        spd_base  = lerpf(24.0f, 30.0f, el);
        elev_base = lerpf(1.6f,  4.8f,  el);
    } else if (ammo == AMMO_CHAIN) {
        spd_base  = lerpf(26.0f, 34.0f, el);
        elev_base = lerpf(3.2f,  9.2f,  el);
    } else {
        spd_base  = lerpf(29.0f, 39.0f, el);
        elev_base = lerpf(1.9f,  8.6f,  el);
    }

    for (int p = 0; p < pellets; p++) {
        float spread = (ammo == AMMO_GRAPE) ? 0.34f : 0.08f;
        for (int bi = 0; bi < MAX_CANNONBALLS; bi++) {
            if (!g_balls[bi].active) {
                g_balls[bi].active = true;
                g_balls[bi].pos = muzzle;
                float spd = spd_base + ((float)(rand() % 10) - 5.0f) * 0.32f;
                g_balls[bi].vel = v3(
                    dir.x * spd + ((float)(rand() % 20) - 10.0f) * spread + shooter->speed * b.rz.x * 0.25f,
                    elev_base + ((float)(rand() % 14) - 7.0f) * (ammo == AMMO_GRAPE ? 0.18f : 0.08f),
                    dir.z * spd + ((float)(rand() % 20) - 10.0f) * spread + shooter->speed * b.rz.z * 0.25f
                );
                g_balls[bi].from_player = shooter->is_ally;
                g_balls[bi].ammo = ammo;
                g_balls[bi].spin = (float)(rand() % 60) * 0.1f;
                g_balls[bi].life = (ammo == AMMO_GRAPE) ? 1.45f : 4.2f;
                break;
            }
        }
    }

    /* Muzzle flash fireball + billowing broadside cannon smoke + persistent downwind gunsmoke bank! */
    spawn_puff(muzzle, v3_scale(dir, 3.0f), 1.38f, 0.22f, false, true);
    spawn_puff(v3_add(muzzle, v3_scale(dir, 1.0f)),
               v3(dir.x * 4.8f + g_weather.wind_dir.x * 2.5f, 1.8f, dir.z * 4.8f + g_weather.wind_dir.z * 2.5f),
               1.45f, 2.5f, false, false);
    if ((gun_idx & 1) == 0) {
        /* Slow-dissipating lingering downwind powder smoke bank rolling across the waves! */
        spawn_puff(v3_add(muzzle, v3_scale(dir, 1.9f)),
                   v3(dir.x * 1.8f + g_weather.wind_dir.x * 3.2f, 0.9f, dir.z * 1.8f + g_weather.wind_dir.z * 3.2f),
                   1.85f, 4.6f, false, false);
    }

    g_weather.muzzle_flash = 1.0f;
    g_weather.muzzle_pos = muzzle;
}

bool fx_fire_broadside(VoxelShip *shooter, bool starboard, AmmoType ammo) {
    if (!shooter || !shooter->active || shooter->sinking || shooter->surrendered) return false;
    float *r_timer = starboard ? &shooter->reload_stbd : &shooter->reload_port;
    if (*r_timer > 0.01f) return false;

    float crew_frac = clampf((float)shooter->crew / (float)(shooter->max_crew > 0 ? shooter->max_crew : 50), 0.25f, 1.0f);
    *r_timer = shooter->base_reload_s / (0.45f + 0.55f * crew_frac);

    int ng = shooter->guns_per_side > 0 ? shooter->guns_per_side : 5;
    fire_single_gun(shooter, starboard, 0, ammo);

    /* Bomb Ketch signature: heavy bow siege mortar ALSO lobs a plunging explosive shell! */
    if (shooter->ship_class == SHIP_BOMB_KETCH) {
        ShipBasis mb = ship_get_basis(shooter);
        float side = starboard ? 1.0f : -1.0f;
        float m_dist = ship_voxel_get_gun_range(shooter);
        Vec3 m_orig = ship_local_to_world(shooter, &mb, v3(0.0f, 2.2f, 2.8f));
        Vec3 m_tgt  = v3_add(m_orig, v3_scale(mb.rx, side * m_dist));
        fx_fire_mortar(m_orig, m_tgt, shooter->is_ally);
    }
    if (ng > 1) {
        for (int i = 0; i < MAX_BROADSIDE_Q; i++) {
            if (!g_bqueues[i].active) {
                g_bqueues[i].active = true;
                g_bqueues[i].shooter = shooter;
                g_bqueues[i].starboard = starboard;
                g_bqueues[i].ammo = ammo;
                g_bqueues[i].next_gun = 1;
                g_bqueues[i].total_guns = ng;
                g_bqueues[i].timer = 0.065f;
                return true;
            }
        }
    }
    return true;
}

void fx_fire_mortar(Vec3 origin, Vec3 target_pos, bool from_player_team) {
    Vec3 d = v3_sub(target_pos, origin);
    float flight_t = 3.0f;
    Vec3 vel = v3(
        d.x / flight_t + ((float)(rand() % 20) - 10.0f) * 0.32f,
        (d.y + 0.5f * 11.5f * flight_t * flight_t) / flight_t,
        d.z / flight_t + ((float)(rand() % 20) - 10.0f) * 0.32f
    );
    for (int bi = 0; bi < MAX_CANNONBALLS; bi++) {
        if (!g_balls[bi].active) {
            g_balls[bi].active = true;
            g_balls[bi].pos = origin;
            g_balls[bi].vel = vel;
            g_balls[bi].from_player = from_player_team;
            g_balls[bi].ammo = AMMO_ROUND;
            g_balls[bi].spin = 0.0f;
            g_balls[bi].life = 4.2f;
            break;
        }
    }
    spawn_puff(origin, v3(0.0f, 3.0f, 0.0f), 1.8f, 0.35f, false, true);
    spawn_puff(origin, v3(g_weather.wind_dir.x * 2.0f, 2.4f, g_weather.wind_dir.z * 2.0f), 2.1f, 2.6f, false, false);
}

void fx_update(float dt, VoxelShip *ships, int ship_count) {
    /* Advance staggered rolling broadside queues */
    for (int qi = 0; qi < MAX_BROADSIDE_Q; qi++) {
        if (!g_bqueues[qi].active) continue;
        g_bqueues[qi].timer -= dt;
        while (g_bqueues[qi].active && g_bqueues[qi].timer <= 0.0f) {
            fire_single_gun(g_bqueues[qi].shooter, g_bqueues[qi].starboard,
                            g_bqueues[qi].next_gun, g_bqueues[qi].ammo);
            g_bqueues[qi].next_gun++;
            if (g_bqueues[qi].next_gun >= g_bqueues[qi].total_guns) {
                g_bqueues[qi].active = false;
            } else {
                g_bqueues[qi].timer += 0.065f;
            }
        }
    }

    /* Update cannonballs -> check hit against ANY active opposing ship in the 8-ship fleet! */
    for (int i = 0; i < MAX_CANNONBALLS; i++) {
        if (!g_balls[i].active) continue;
        g_balls[i].pos = v3_add(g_balls[i].pos, v3_scale(g_balls[i].vel, dt));
        g_balls[i].vel.y -= 11.5f * dt;
        g_balls[i].spin += dt * 16.0f;
        g_balls[i].life -= dt;

        bool hit = false;
        for (int vi = 0; vi < ship_count; vi++) {
            VoxelShip *v = &ships[vi];
            if (!v->active || v->sink_timer > 4.5f) continue;
            if (g_balls[i].from_player == v->is_ally) continue;
            /* Fast bounding-sphere pre-reject before local basis math */
            float dx = g_balls[i].pos.x - v->pos.x;
            float dz = g_balls[i].pos.z - v->pos.z;
            if (dx * dx + dz * dz > 160.0f) continue;
            ShipBasis b = ship_get_basis(v);
            Vec3 lp = ship_world_to_local(v, &b, g_balls[i].pos);
            float max_y = (g_balls[i].ammo == AMMO_CHAIN) ? 13.5f : 10.5f;
            if (fabsf(lp.x) < v->beam_m * 0.72f && lp.y > -1.5f && lp.y < max_y && fabsf(lp.z) < v->length_m * 0.56f) {
                ship_voxel_hit_world(v, g_balls[i].pos, g_balls[i].vel, g_balls[i].ammo);
                hit = true;
                break;
            }
        }
        if (hit) {
            g_balls[i].active = false;
            continue;
        }

        /* Water impact -> dramatic multi-tier tapering water-geyser column + expanding surface foam ring! */
        float wh = ocean_get_height(g_balls[i].pos.x, g_balls[i].pos.z);
        if (g_balls[i].pos.y <= wh) {
            Vec3 sp = v3(g_balls[i].pos.x, wh + 0.25f, g_balls[i].pos.z);
            if (g_balls[i].ammo == AMMO_GRAPE) {
                spawn_puff(sp, v3(0.0f, 3.2f, 0.0f), 0.62f, 0.78f, true, false);
            } else {
                /* 5-tier tapering vertical plume + flat expanding surface foam ring */
                for (int k = 0; k < 5; k++) {
                    float t_rad = 1.38f - (float)k * 0.16f;
                    float vy    = 4.4f + (float)k * 2.15f;
                    spawn_puff(v3(sp.x, sp.y + (float)k * 0.35f, sp.z),
                               v3(((float)(rand() % 20) - 10.0f) * 0.18f + g_weather.wind_dir.x * 0.9f,
                                  vy,
                                  ((float)(rand() % 20) - 10.0f) * 0.18f + g_weather.wind_dir.z * 0.9f),
                               t_rad, 1.12f, true, false);
                }
                spawn_puff_ex(v3(sp.x, wh + 0.16f, sp.z), v3(0.0f, 0.0f, 0.0f), 0.9f, 1.45f, false, false, true);
            }
            if (g_balls[i].ammo != AMMO_GRAPE) aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
            g_balls[i].active = false;
            continue;
        }
        if (g_balls[i].life <= 0.0f) g_balls[i].active = false;
    }

    for (int i = 0; i < MAX_SPLINTERS; i++) {
        if (!g_splinters[i].active) continue;
        g_splinters[i].pos = v3_add(g_splinters[i].pos, v3_scale(g_splinters[i].vel, dt));
        g_splinters[i].vel.y -= 10.5f * dt;
        float wh = ocean_get_height(g_splinters[i].pos.x, g_splinters[i].pos.z);
        if (g_splinters[i].pos.y < wh) {
            g_splinters[i].pos.y = wh;
            g_splinters[i].vel.y *= -0.25f;
            g_splinters[i].vel.x *= 0.78f;
            g_splinters[i].vel.z *= 0.78f;
        }
        g_splinters[i].life -= dt;
        if (g_splinters[i].life <= 0.0f) g_splinters[i].active = false;
    }

    for (int i = 0; i < MAX_SMOKE; i++) {
        if (!g_puffs[i].active) continue;
        g_puffs[i].pos = v3_add(g_puffs[i].pos, v3_scale(g_puffs[i].vel, dt));
        if (g_puffs[i].is_ring) {
            g_puffs[i].pos.y = ocean_get_height(g_puffs[i].pos.x, g_puffs[i].pos.z) + 0.16f;
            g_puffs[i].radius += dt * 3.1f;
        } else if (g_puffs[i].is_splash) {
            g_puffs[i].vel.y -= 10.5f * dt;
            g_puffs[i].radius += dt * 1.25f;
        } else if (g_puffs[i].is_fire) {
            g_puffs[i].radius += dt * 3.8f;
        } else {
            g_puffs[i].vel = v3_scale(g_puffs[i].vel, 1.0f - dt * 0.42f);
            g_puffs[i].vel.x += g_weather.wind_dir.x * dt * 0.55f;
            g_puffs[i].vel.z += g_weather.wind_dir.z * dt * 0.55f;
            g_puffs[i].radius += dt * 1.45f;
        }
        g_puffs[i].life -= dt;
        if (g_puffs[i].life <= 0.0f) g_puffs[i].active = false;
    }
}

void fx_render(R3DTarget *t, const Camera3D *cam) {
    /* Cannonballs: Round (heavy iron), Chain (twin spinning linked balls!), Grape (glowing shrapnel!) */
    for (int i = 0; i < MAX_CANNONBALLS; i++) {
        if (!g_balls[i].active) continue;
        if (g_balls[i].ammo == AMMO_CHAIN) {
            float cs = fcos(g_balls[i].spin) * 0.58f;
            float sn = fsin(g_balls[i].spin) * 0.58f;
            Vec3 p1 = v3_add(g_balls[i].pos, v3(cs, sn, 0.0f));
            Vec3 p2 = v3_sub(g_balls[i].pos, v3(cs, sn, 0.0f));
            r3d_draw_billboard_disc(t, cam, p1, 0.32f, 26, 32, 42, 255, false, false);
            r3d_draw_billboard_disc(t, cam, p2, 0.32f, 26, 32, 42, 255, false, false);
            r3d_draw_billboard_disc(t, cam, g_balls[i].pos, 0.26f, 175, 210, 255, 175, true, true);
        } else if (g_balls[i].ammo == AMMO_GRAPE) {
            r3d_draw_billboard_disc(t, cam, g_balls[i].pos, 0.24f, 255, 195, 85, 240, true, true);
        } else {
            r3d_draw_billboard_disc(t, cam, g_balls[i].pos, 0.42f, 28, 30, 36, 255, false, false);
            Vec3 trail = v3_sub(g_balls[i].pos, v3_scale(g_balls[i].vel, 0.025f));
            r3d_draw_billboard_disc(t, cam, trail, 0.32f, 255, 160, 60, 140, true, true);
        }
    }

    /* Spinning wooden voxel splinters & glowing embers */
    for (int i = 0; i < MAX_SPLINTERS; i++) {
        if (!g_splinters[i].active) continue;
        if (g_splinters[i].is_ember) {
            r3d_draw_billboard_disc(t, cam, g_splinters[i].pos, 0.34f, 255, 130, 32, 230, true, true);
        } else {
            r3d_draw_billboard_disc(t, cam, g_splinters[i].pos, g_splinters[i].size,
                                    g_splinters[i].col.r, g_splinters[i].col.g, g_splinters[i].col.b,
                                    255, false, false);
        }
    }

    /* Billowing gunsmoke, fireballs, white water geysers & expanding surface splash rings */
    for (int i = 0; i < MAX_SMOKE; i++) {
        if (!g_puffs[i].active) continue;
        float frac = clampf(g_puffs[i].life / g_puffs[i].max_life, 0.0f, 1.0f);
        if (g_puffs[i].is_ring) {
            /* Flat expanding horizontal foam ring right on the ocean surface (2 tris!) */
            float r = g_puffs[i].radius;
            Vec3 p = g_puffs[i].pos;
            R3DVert rv[4];
            rv[0].view = camera3d_world_to_view(cam, v3(p.x - r, p.y, p.z));
            rv[1].view = camera3d_world_to_view(cam, v3(p.x, p.y, p.z - r));
            rv[2].view = camera3d_world_to_view(cam, v3(p.x + r, p.y, p.z));
            rv[3].view = camera3d_world_to_view(cam, v3(p.x, p.y, p.z + r));
            for (int k = 0; k < 4; k++) {
                rv[k].r = g_weather.water_foam.x;
                rv[k].g = g_weather.water_foam.y;
                rv[k].b = g_weather.water_foam.z;
            }
            int ra = (int)(frac * frac * 175.0f);
            r3d_draw_tri_alpha(t, cam, rv[0], rv[1], rv[2], ra, false);
            r3d_draw_tri_alpha(t, cam, rv[0], rv[2], rv[3], ra, false);
        } else if (g_puffs[i].is_fire) {
            r3d_draw_billboard_disc(t, cam, g_puffs[i].pos, g_puffs[i].radius,
                                    255, 185, 55, (int)(frac * 245.0f), true, true);
        } else if (g_puffs[i].is_splash) {
            r3d_draw_billboard_disc(t, cam, g_puffs[i].pos, g_puffs[i].radius,
                                    (int)g_weather.water_foam.x,
                                    (int)g_weather.water_foam.y,
                                    (int)g_weather.water_foam.z,
                                    (int)(frac * 215.0f), false, false);
        } else {
            /* Lit warm lingering gunsmoke (catches sunset / muzzle flash!) */
            int sr = (int)clampf(202.0f * (0.45f + 0.55f * g_weather.key_light_col.x), 72.0f, 255.0f);
            int sg = (int)clampf(198.0f * (0.45f + 0.55f * g_weather.key_light_col.y), 72.0f, 250.0f);
            int sb = (int)clampf(192.0f * (0.45f + 0.55f * g_weather.key_light_col.z), 78.0f, 245.0f);
            r3d_draw_billboard_disc(t, cam, g_puffs[i].pos, g_puffs[i].radius,
                                    sr, sg, sb, (int)(frac * 165.0f), false, false);
        }
    }
}

/* ---------------- 4-Point Gerstner Buoyancy + True Point-of-Sail Wind Physics ---------------- */
void ship_voxel_update(VoxelShip *s, float dt, float steer_input) {
    if (s->reload_port > 0.0f) { s->reload_port -= dt; if (s->reload_port < 0.0f) s->reload_port = 0.0f; }
    if (s->reload_stbd > 0.0f) { s->reload_stbd -= dt; if (s->reload_stbd < 0.0f) s->reload_stbd = 0.0f; }

    float fx = sinf(s->yaw), fz = cosf(s->yaw);
    float rx = fz, rz = -fx;

    /* Dramatic sinking animation under the Gerstner waves! */
    if (s->sinking) {
        s->sink_timer += dt;
        s->speed *= clampf(1.0f - dt * 1.4f, 0.0f, 1.0f);
        s->sail_furl = clampf(s->sail_furl - dt * 0.45f, 0.0f, 1.0f);
        s->pos.x += fx * s->speed * dt;
        s->pos.z += fz * s->speed * dt;
        float wh = ocean_get_height(s->pos.x, s->pos.z);
        s->pos.y = wh - 0.14f - s->sink_timer * 1.45f;
        s->pitch = clampf(s->pitch + dt * 0.16f, -0.45f, 0.65f);
        s->roll  = clampf(s->roll + (s->list_roll >= 0.0f ? 0.22f : -0.22f) * dt, -0.95f, 0.95f);
        if (s->sink_timer < 4.5f && (rand() % 5) == 0) {
            spawn_puff(v3(s->pos.x + ((float)(rand() % 20) - 10.0f) * 0.35f,
                          wh + 0.25f,
                          s->pos.z + ((float)(rand() % 20) - 10.0f) * 0.35f),
                       v3(0.0f, 2.2f, 0.0f), 1.35f, 1.1f, true, false);
        }
        return;
    }

    if (s->surrendered) {
        s->sail_furl = clampf(s->sail_furl - dt * 0.65f, 0.0f, 1.0f);
        steer_input = 0.0f;
    }

    /* True Point-of-Sail Polar Curve (Lateen Xebec & Schooner slice +25% faster upwind!) */
    float wdot = fx * g_weather.wind_dir.x + fz * g_weather.wind_dir.z;
    float wind_eff;
    if (wdot >= 0.35f) {
        wind_eff = lerpf(1.18f, 1.00f, (wdot - 0.35f) / 0.65f);
    } else if (wdot >= -0.55f) {
        wind_eff = lerpf(0.60f, 1.18f, (wdot + 0.55f) / 0.90f);
    } else {
        wind_eff = lerpf(0.18f, 0.60f, clampf((wdot + 0.92f) / 0.37f, 0.0f, 1.0f));
    }
    if ((s->ship_class == SHIP_XEBEC || s->ship_class == SHIP_SCHOONER) && wdot < 0.0f) {
        wind_eff = clampf(wind_eff + 0.25f, 0.42f, 1.15f);
    }
    s->wind_eff = wind_eff;
    s->sail_pct = ship_voxel_sail_integrity(s);
    float sail_factor = (0.12f + 0.88f * (s->sail_pct * 0.01f)) * s->sail_furl;
    float wind_spd_bonus = clampf(0.72f + g_weather.wind_speed * 0.022f, 0.80f, 1.32f);

    float desired = s->target_speed * (0.08f + 0.92f * sail_factor * wind_eff) * wind_spd_bonus;
    if (s->surrendered) desired = 0.0f;
    s->speed += (desired - s->speed) * clampf(dt * 1.45f, 0.0f, 1.0f);

    /* Battle Sails (30..65% furl) give +35% nimbler combat turn rate! */
    float battle_turn_bonus = 1.0f + 0.35f * clampf(1.0f - fabsf(s->sail_furl - 0.45f) * 2.2f, 0.0f, 1.0f);
    float turn_rate = 0.60f * battle_turn_bonus * clampf(0.45f + s->speed / 9.5f, 0.38f, 1.25f);
    s->yaw += steer_input * turn_rate * dt;

    fx = sinf(s->yaw); fz = cosf(s->yaw);
    rx = fz; rz = -fx;

    s->pos.x += fx * s->speed * dt;
    s->pos.z += fz * s->speed * dt;

    /* Sample exact 2-iteration inverse-Gerstner ocean surface at bow, stern, port, starboard */
    float half_l = s->length_m * 0.44f;
    float half_b = s->beam_m * 0.56f;
    float bow_x = s->pos.x + fx * half_l, bow_z = s->pos.z + fz * half_l;
    float h_bow   = ocean_get_height(bow_x, bow_z);
    float h_stern = ocean_get_height(s->pos.x - fx * half_l, s->pos.z - fz * half_l);
    float h_stbd  = ocean_get_height(s->pos.x + rx * half_b, s->pos.z + rz * half_b);
    float h_port  = ocean_get_height(s->pos.x - rx * half_b, s->pos.z - rz * half_b);

    float target_y = (h_bow + h_stern + h_stbd + h_port) * 0.25f - 0.14f;
    s->pos.y += (target_y - s->pos.y) * clampf(dt * 7.2f, 0.0f, 1.0f);

    /* Spring-damped pitch & roll tightly synced to real wave slopes + wind heel */
    float target_pitch = atan2f(h_bow - h_stern, half_l * 2.0f) * 0.92f;
    float wind_heel = (g_weather.wind_dir.x * rx + g_weather.wind_dir.z * rz) * 0.055f * s->sail_furl;
    float target_roll  = atan2f(h_port - h_stbd, half_b * 2.0f) * 0.90f + wind_heel - steer_input * 0.07f;

    s->pitch_vel += ((target_pitch - s->pitch) * 18.0f - s->pitch_vel * 4.4f) * dt;
    s->roll_vel  += ((target_roll  - s->roll)  * 15.0f - s->roll_vel  * 3.9f) * dt;
    s->pitch = clampf(s->pitch + s->pitch_vel * dt, -0.36f, 0.36f);
    s->roll  = clampf(s->roll  + s->roll_vel  * dt, -0.44f, 0.44f);

    /* Bow-plunge sea spray burst when cutting into an oncoming wave crest! */
    if (s->bow_spray_cd > 0.0f) s->bow_spray_cd -= dt;
    float bow_y = s->pos.y + sinf(-s->pitch) * half_l;
    if (s->speed > 2.2f && (h_bow - bow_y) > 0.24f && s->bow_spray_cd <= 0.0f) {
        s->bow_spray_cd = 0.22f;
        float sp_mag = clampf((h_bow - bow_y) * 2.2f + s->speed * 0.25f, 1.8f, 5.5f);
        for (int side = -1; side <= 1; side += 2) {
            Vec3 origin = v3(bow_x + rx * (float)side * 1.1f, h_bow + 0.35f, bow_z + rz * (float)side * 1.1f);
            Vec3 vel = v3(
                rx * (float)side * sp_mag * 0.85f + fx * s->speed * 0.35f + g_weather.wind_dir.x * 1.2f,
                sp_mag * 0.95f + 1.2f,
                rz * (float)side * sp_mag * 0.85f + fz * s->speed * 0.35f + g_weather.wind_dir.z * 1.2f
            );
            spawn_puff(origin, vel, 0.72f, 0.78f, true, false);
        }
        /* Heavy gale swell: extra high bowsprit mist burst arcing over the forecastle! */
        if (g_weather.wave_amp > 1.15f) {
            spawn_puff(v3(bow_x, h_bow + 0.6f, bow_z),
                       v3(fx * s->speed * 0.2f + g_weather.wind_dir.x * 2.8f,
                          sp_mag * 1.18f + 1.8f,
                          fz * s->speed * 0.2f + g_weather.wind_dir.z * 2.8f),
                       0.92f, 0.92f, true, false);
        }
    }

    /* Record curved stern wake breadcrumbs for realistic turning V-wakes! */
    for (int i = 0; i < s->wake_count; ) {
        s->wake[i].age += dt * 0.16f;
        if (s->wake[i].age >= 1.0f) {
            s->wake[i] = s->wake[s->wake_count - 1];
            s->wake_count--;
        } else {
            i++;
        }
    }
    s->wake_timer -= dt;
    if (s->speed > 0.9f && s->wake_timer <= 0.0f) {
        s->wake_timer = 0.24f;
        if (s->wake_count >= OCEAN_WAKE_PTS) {
            /* Drop oldest wake point */
            int old_i = 0;
            for (int i = 1; i < s->wake_count; i++) {
                if (s->wake[i].age > s->wake[old_i].age) old_i = i;
            }
            s->wake[old_i] = s->wake[s->wake_count - 1];
            s->wake_count--;
        }
        OceanWakePt *wp = &s->wake[s->wake_count++];
        wp->x = s->pos.x - fx * (half_l * 0.95f);
        wp->z = s->pos.z - fz * (half_l * 0.95f);
        wp->age = 0.0f;
        wp->speed = s->speed;
    }

    /* Deck Fire hazard: flickering flames & dark smoke until crew extinguishes it! */
    if (s->fire_timer > 0.0f && !s->sinking) {
        s->fire_timer -= dt * (1.0f + g_weather.rain_amount * 1.4f);
        s->hull_hp -= 1.8f * dt;
        if (s->hull_hp <= 0.0f) { s->hull_hp = 0.0f; s->sinking = true; s->surrendered = false; s->sink_timer = 0.0f; }
        if ((rand() % 9) == 0) {
            Vec3 fp = v3(s->pos.x + ((float)(rand() % 20) - 10.0f) * 0.25f,
                         s->pos.y + 2.4f,
                         s->pos.z + ((float)(rand() % 20) - 10.0f) * 0.35f);
            spawn_puff(fp, v3(g_weather.wind_dir.x * 2.0f, 2.8f, g_weather.wind_dir.z * 2.0f), 1.0f, 0.35f, false, true);
            spawn_puff(fp, v3(g_weather.wind_dir.x * 2.5f, 3.6f, g_weather.wind_dir.z * 2.5f), 1.3f, 1.5f, false, false);
        }
    }

    /* Update any snapped masts toppling into the sea */
    for (int mi = 0; mi < 3; mi++) {
        if (s->masts[mi].detached && s->masts[mi].fall_angle < 1.55f) {
            s->masts[mi].fall_angle += dt * 1.15f;
            if (s->masts[mi].fall_angle >= 1.55f) {
                ShipBasis b = ship_get_basis(s);
                Vec3 splash = ship_local_to_world(s, &b,
                    v3(s->masts[mi].fall_dir * 6.5f, 0.0f, ((float)s->masts[mi].mast_z - s->pivot.z) * s->voxel_size));
                splash.y = ocean_get_height(splash.x, splash.z);
                for (int k = 0; k < 5; k++) {
                    spawn_puff(splash, v3(((float)(rand() % 20) - 10.0f) * 0.3f, 5.5f + k * 1.5f,
                                          ((float)(rand() % 20) - 10.0f) * 0.3f),
                               1.6f, 1.3f, true, false);
                }
            }
        }
    }
}

void ship_voxel_fill_ocean_hints(const VoxelShip *s, OceanShipHint *out) {
    if (!s->active || (s->sinking && s->sink_timer > 3.5f)) {
        memset(out, 0, sizeof(*out));
        return;
    }
    ShipBasis b = ship_get_basis(s);
    out->pos = s->pos;
    out->yaw = s->yaw;
    out->speed = s->speed;
    out->length = s->length_m;
    out->beam = s->beam_m;
    out->lantern_count = s->lantern_count;
    for (int i = 0; i < s->lantern_count; i++) {
        out->lantern_pos[i] = ship_local_to_world(s, &b, s->lantern_local[i]);
    }
    out->wake_count = s->wake_count;
    for (int i = 0; i < s->wake_count; i++) {
        out->wake[i] = s->wake[i];
    }
}

/* (Per-vertex lighting hoisted into ship_voxel_render face_light[6] + local lantern pass) */

/* ---------------- Mirrored Ripple Water Reflection of Sails & Lanterns ---------------- */
void ship_voxel_render_reflection(R3DTarget *t, const Camera3D *cam, const VoxelShip *s) {
    if (!s->active || s->sinking) return;
    /* Fast frustum & distance cull (skip water reflection beyond 62m for 8-ship fleet speed!) */
    Vec3 mv_t = camera3d_world_to_view(cam, s->pos);
    if (mv_t.z < -12.0f || mv_t.z > 62.0f) return;

    /* Render a subtle rippled inverted sail reflection directly on the water plane */
    ShipBasis b = ship_get_basis(s);
    float tm = ocean_get_time();

    for (int si = 0; si < s->sail_count; si++) {
        const ShipSail *sl = &s->sails[si];
        if (!sl->active || s->sail_furl < 0.1f) continue;

        Vec3 w0 = ship_local_to_world(s, &b, sl->top_l);
        Vec3 w1 = ship_local_to_world(s, &b, sl->top_r);
        Vec3 w2 = ship_local_to_world(s, &b, sl->bot_r);
        Vec3 w3 = ship_local_to_world(s, &b, sl->bot_l);

        /* Project reflection onto gently rippled horizontal sea plane near ship waterline */
        float wy = s->pos.y - 0.15f;
        Vec3 p[4] = { w0, w1, w2, w3 };
        R3DVert rv[4];
        float refl_r = clampf(215.0f * (0.35f + 0.65f * g_weather.key_light_col.x), 30.0f, 255.0f);
        float refl_g = clampf(205.0f * (0.35f + 0.65f * g_weather.key_light_col.y), 30.0f, 245.0f);
        float refl_b = clampf(188.0f * (0.35f + 0.65f * g_weather.key_light_col.z), 35.0f, 240.0f);
        if (sl->is_pirate) { refl_r *= 0.92f; refl_g *= 0.88f; refl_b *= 0.82f; }

        for (int k = 0; k < 4; k++) {
            /* Mirror Y below waterline & push slightly along wave shimmer */
            float h_above = p[k].y - wy;
            float rip_x = fsin(tm * 3.6f + p[k].z * 0.9f + (float)k) * 0.45f;
            Vec3 rp = v3(p[k].x + rip_x, wy - h_above * 0.65f, p[k].z);
            /* Pull mirrored point slightly toward camera plane so it blends ON the water */
            rv[k].view = camera3d_world_to_view(cam, rp);
            rv[k].view.z -= 0.08f;
            rv[k].r = refl_r;
            rv[k].g = refl_g;
            rv[k].b = refl_b;
        }
        /* Wait: real water surface already wrote Z! Draw sail shadow/reflection only on water pixels
         * by flattening onto slightly above water plane along reflected sightline */
        for (int k = 0; k < 4; k++) {
            float h_above = p[k].y - wy;
            if (h_above < 0.2f) h_above = 0.2f;
            /* Intersect sight ray from mirrored point to camera with water plane y = wy */
            float denom = cam->pos.y - (wy - h_above * 0.72f);
            float frac = (denom > 0.2f) ? ((cam->pos.y - wy) / denom) : 0.5f;
            frac = clampf(frac, 0.1f, 1.0f);
            float rip = fsin(tm * 3.8f + p[k].z * 0.7f + h_above * 0.4f) * 0.45f;
            Vec3 hit = v3(
                lerpf(cam->pos.x, p[k].x, frac) + rip,
                ocean_get_height(lerpf(cam->pos.x, p[k].x, frac), lerpf(cam->pos.z, p[k].z, frac)) + 0.14f,
                lerpf(cam->pos.z, p[k].z, frac)
            );
            rv[k].view = camera3d_world_to_view(cam, hit);
        }

        int alpha = (g_weather.rain_amount > 0.4f) ? 38 : 66;
        if (sl->is_triangular) {
            r3d_draw_tri_alpha(t, cam, rv[0], rv[2], rv[3], alpha, false);
        } else {
            r3d_draw_tri_alpha(t, cam, rv[0], rv[1], rv[2], alpha, false);
            r3d_draw_tri_alpha(t, cam, rv[0], rv[2], rv[3], alpha, false);
        }
    }
}

/* Helper: thin tarred-hemp rigging rope quad between two ship-local endpoints */
static void draw_rigging_rope(R3DTarget *t, const Camera3D *cam,
                              Vec3 mv_x, Vec3 mv_y, Vec3 mv_z, Vec3 mv_t,
                              Vec3 a_loc, Vec3 b_loc, float half_w,
                              float r, float g, float bl) {
    Vec3 va = v3(
        mv_t.x + a_loc.x * mv_x.x + a_loc.y * mv_y.x + a_loc.z * mv_z.x,
        mv_t.y + a_loc.x * mv_x.y + a_loc.y * mv_y.y + a_loc.z * mv_z.y,
        mv_t.z + a_loc.x * mv_x.z + a_loc.y * mv_y.z + a_loc.z * mv_z.z
    );
    Vec3 vb = v3(
        mv_t.x + b_loc.x * mv_x.x + b_loc.y * mv_y.x + b_loc.z * mv_z.x,
        mv_t.y + b_loc.x * mv_x.y + b_loc.y * mv_y.y + b_loc.z * mv_z.y,
        mv_t.z + b_loc.x * mv_x.z + b_loc.y * mv_y.z + b_loc.z * mv_z.z
    );
    if (va.z < 0.8f && vb.z < 0.8f) return;

    /* Screen-perpendicular ribbon offset in camera XY plane */
    float dx = vb.x - va.x;
    float dy = vb.y - va.y;
    float len2 = dx * dx + dy * dy;
    float px = half_w, py = 0.0f;
    if (len2 > 1e-5f) {
        float inv = half_w * fast_rsqrtf(len2);
        px = -dy * inv;
        py =  dx * inv;
    }

    R3DVert q[4];
    q[0].view = v3(va.x - px, va.y - py, va.z);
    q[1].view = v3(va.x + px, va.y + py, va.z);
    q[2].view = v3(vb.x + px, vb.y + py, vb.z);
    q[3].view = v3(vb.x - px, vb.y - py, vb.z);
    for (int k = 0; k < 4; k++) { q[k].r = r; q[k].g = g; q[k].b = bl; }
    r3d_draw_quad_gouraud(t, cam, q[0], q[1], q[2], q[3], false);
}

/* ---------------- Main Voxel Hull + Billowing Cloth Sail + Rigging + Lantern Render ---------------- */
void ship_voxel_render(R3DTarget *t, const Camera3D *cam, const VoxelShip *s) {
    if (!s->active || (s->sinking && s->sink_timer > 6.5f)) return;
    /* Fast ship-level frustum cull */
    Vec3 mv_t = camera3d_world_to_view(cam, s->pos);
    if (mv_t.z < -14.0f) return;

    ShipBasis b = ship_get_basis(s);
    float tm = ocean_get_time();

    /* Compute ship-center fog factor ONCE (saves ~8,000 sqrtf calls per frame!) */
    Vec3 dship = v3_sub(s->pos, cam->pos);
    float ship_dist = sqrtf(v3_dot(dship, dship));
    float fog_t = 0.0f;
    if (ship_dist > g_weather.fog_start) {
        fog_t = clampf((ship_dist - g_weather.fog_start) / (g_weather.fog_end - g_weather.fog_start + 1.0f), 0.0f, 1.0f);
        fog_t *= fog_t;
    }

    /* Precompute camera position in SHIP-LOCAL space for instant 3-cycle local backface culling! */
    Vec3 cam_local = ship_world_to_local(s, &b, cam->pos);

    /* Precompute the 6 world normals + 6 base directional+ambient face light multipliers ONCE per ship! */
    Vec3 wn[6];
    Vec3 face_light[6];
    float mf = g_weather.muzzle_flash * 0.35f;
    float lf = g_weather.lightning_flash * 0.75f;
    for (int f = 0; f < 6; f++) {
        wn[f] = ship_dir_to_world(&b, k_face_normals[f]);
        float ndotl = v3_dot(wn[f], g_weather.sun_dir);
        float diff = clampf(ndotl * 0.65f + 0.35f, 0.0f, 1.0f);
        diff *= diff;
        float up_f = wn[f].y * 0.5f + 0.5f;
        float lr = g_weather.ambient_col.x * (0.65f + 0.55f * up_f) + g_weather.key_light_col.x * diff;
        float lg = g_weather.ambient_col.y * (0.65f + 0.55f * up_f) + g_weather.key_light_col.y * diff;
        float lb = g_weather.ambient_col.z * (0.70f + 0.55f * up_f) + g_weather.key_light_col.z * diff;
        if (wn[f].y < 0.1f) {
            float bounce = clampf(-wn[f].y, 0.0f, 1.0f) * 0.22f;
            lr += (g_weather.water_subsurface.x * (1.0f / 255.0f)) * bounce;
            lg += (g_weather.water_subsurface.y * (1.0f / 255.0f)) * bounce;
            lb += (g_weather.water_subsurface.z * (1.0f / 255.0f)) * bounce;
        }
        lr += mf * 1.0f + lf * 0.85f;
        lg += mf * 0.65f + lf * 0.95f;
        lb += mf * 0.20f + lf * 1.15f;
        face_light[f] = v3(lr, lg, lb);
    }

    /* Precompute Ship-Local -> Camera-View 3x4 affine matrix ONCE (saves 18 muls/vertex!) */
    Vec3 mv_x = v3(v3_dot(b.rx, cam->right), v3_dot(b.rx, cam->up), v3_dot(b.rx, cam->forward));
    Vec3 mv_y = v3(v3_dot(b.ry, cam->right), v3_dot(b.ry, cam->up), v3_dot(b.ry, cam->forward));
    Vec3 mv_z = v3(v3_dot(b.rz, cam->right), v3_dot(b.rz, cam->up), v3_dot(b.rz, cam->forward));

    float frust_kx = (cam->half_w / cam->focal) * 1.08f;
    float frust_ky = (cam->half_h / cam->focal) * 1.08f;

    bool do_lanterns = (g_weather.lanterns_on && s->lantern_count > 0);
    float lan_flick = 0.86f + 0.14f * fsin(tm * 13.0f);

    /* 1. Render all greedy-meshed voxel chunks (chunk frustum cull + local backface cull!) */
    for (int cy = 0; cy < SHIP_CY; cy++) {
        for (int cz = 0; cz < SHIP_CZ; cz++) {
            for (int cx = 0; cx < SHIP_CX; cx++) {
                const ShipChunk *ch = &s->chunks[cy][cz][cx];
                if (ch->quad_count == 0) continue;

                /* Fast chunk-sphere frustum cull (~8 ops skips entire offscreen chunks!) */
                float cvz = mv_t.z + ch->center.x * mv_x.z + ch->center.y * mv_y.z + ch->center.z * mv_z.z;
                if (cvz + ch->radius < 0.75f) continue;
                float cvx = mv_t.x + ch->center.x * mv_x.x + ch->center.y * mv_y.x + ch->center.z * mv_z.x;
                if (fabsf(cvx) - ch->radius > cvz * frust_kx + 0.5f) continue;
                float cvy = mv_t.y + ch->center.x * mv_x.y + ch->center.y * mv_y.y + ch->center.z * mv_z.y;
                if (fabsf(cvy) - ch->radius > cvz * frust_ky + 0.5f) continue;

                for (int qi = 0; qi < ch->quad_count; qi++) {
                    const VoxelQuad *q = &ch->quads[qi];
                    /* Instant 1-compare local-space backface cull! */
                    uint8_t f = q->face;
                    if      (f == 0 && cam_local.x < q->x[0]) continue;
                    else if (f == 1 && cam_local.x > q->x[0]) continue;
                    else if (f == 2 && cam_local.y < q->y[0]) continue;
                    else if (f == 3 && cam_local.y > q->y[0]) continue;
                    else if (f == 4 && cam_local.z < q->z[0]) continue;
                    else if (f == 5 && cam_local.z > q->z[0]) continue;

                    uint8_t mat = q->mat;
                    RGB8 base = k_mat_rgb[mat];
                    if (q->shade_var) {
                        base.r = (uint8_t)clampi((int)base.r - 12, 0, 255);
                        base.g = (uint8_t)clampi((int)base.g - 10, 0, 255);
                        base.b = (uint8_t)clampi((int)base.b - 8,  0, 255);
                    }

                    /* Quad center in ship-local space for fast lantern splash */
                    float lcx = (q->x[0] + q->x[2]) * 0.5f;
                    float lcy = (q->y[0] + q->y[2]) * 0.5f;
                    float lcz = (q->z[0] + q->z[2]) * 0.5f;

                    float qr, qg, qb;
                    bool is_emissive = false;
                    if (mat == MAT_LANTERN_GLOW && g_weather.lanterns_on) {
                        qr = 255.0f * lan_flick; qg = 216.0f * lan_flick; qb = 98.0f * lan_flick;
                        is_emissive = true;
                    } else if (mat == MAT_CABIN_GLASS && g_weather.lanterns_on) {
                        qr = 255.0f * lan_flick; qg = 178.0f * lan_flick; qb = 64.0f * lan_flick;
                        is_emissive = true;
                    } else if (mat == MAT_BURNING_EMBER) {
                        qr = 255.0f; qg = 104.0f; qb = 20.0f;
                        is_emissive = true;
                    } else {
                        float lr = face_light[f].x;
                        float lg = face_light[f].y;
                        float lb = face_light[f].z;
                        if (do_lanterns) {
                            /* Evaluate lantern splash ONCE per quad in ship-local space (zero world transforms!) */
                            for (int li = 0; li < s->lantern_count; li++) {
                                float dx = s->lantern_local[li].x - lcx;
                                float dy = s->lantern_local[li].y - lcy;
                                float dz = s->lantern_local[li].z - lcz;
                                float d2 = dx * dx + dy * dy + dz * dz + 1.8f;
                                if (d2 < 18.0f) {
                                    float att = ((li == 0) ? 1.55f : 0.75f) / d2;
                                    lr += att * 0.95f;
                                    lg += att * 0.52f;
                                    lb += att * 0.14f;
                                }
                            }
                        }
                        qr = (float)base.r * lr;
                        qg = (float)base.g * lg;
                        qb = (float)base.b * lb;
                    }

                    R3DVert v[4];
                    for (int k = 0; k < 4; k++) {
                        float lx = q->x[k], ly = q->y[k], lz = q->z[k];
                        v[k].view.x = mv_t.x + lx * mv_x.x + ly * mv_y.x + lz * mv_z.x;
                        v[k].view.y = mv_t.y + lx * mv_x.y + ly * mv_y.y + lz * mv_z.y;
                        v[k].view.z = mv_t.z + lx * mv_x.z + ly * mv_y.z + lz * mv_z.z;

                        float ao = is_emissive ? 1.0f : ((float)q->ao[k] * (1.0f / 255.0f));
                        float r = qr * ao, g = qg * ao, bl = qb * ao;
                        if (fog_t > 0.005f) {
                            r  = lerpf(r,  g_weather.fog_col.x, fog_t);
                            g  = lerpf(g,  g_weather.fog_col.y, fog_t);
                            bl = lerpf(bl, g_weather.fog_col.z, fog_t);
                        }
                        v[k].r = clampf(r, 0.0f, 255.0f);
                        v[k].g = clampf(g, 0.0f, 255.0f);
                        v[k].b = clampf(bl, 0.0f, 255.0f);
                    }

                    r3d_draw_quad_gouraud(t, cam, v[0], v[1], v[2], v[3], true);

                    if ((mat == MAT_CABIN_GLASS && g_weather.lanterns_on) || mat == MAT_BURNING_EMBER) {
                        float vz = (v[0].view.z + v[2].view.z) * 0.5f;
                        if (vz > 1.0f) {
                            float iz = cam->focal / vz;
                            float sx = cam->half_w + ((v[0].view.x + v[2].view.x) * 0.5f) * iz;
                            float sy = cam->half_h - ((v[0].view.y + v[2].view.y) * 0.5f) * iz;
                            if (mat == MAT_BURNING_EMBER)
                                r3d_bloom_add_disc(t, sx, sy, 5.5f, 255, 110, 25, 0.72f);
                            else
                                r3d_bloom_add_disc(t, sx, sy, 7.5f, 255, 180, 62, 0.65f);
                        }
                    }
                }
            }
        }
    }

    /* 1.5 Tarred Standing Rigging: Shrouds & Stays (Near LOD < 62m for 8-ship fleet scalability!) */
    if (ship_dist < 62.0f) {
        float vs = s->voxel_size;
        float r_col_r = clampf(lerpf(42.0f * (0.4f + 0.6f * g_weather.key_light_col.x), g_weather.fog_col.x, fog_t), 0.0f, 255.0f);
        float r_col_g = clampf(lerpf(36.0f * (0.4f + 0.6f * g_weather.key_light_col.y), g_weather.fog_col.y, fog_t), 0.0f, 255.0f);
        float r_col_b = clampf(lerpf(32.0f * (0.4f + 0.6f * g_weather.key_light_col.z), g_weather.fog_col.z, fog_t), 0.0f, 255.0f);
        float rope_hw = (ship_dist > 40.0f) ? 0.085f : 0.062f;

        Vec3 mast_tops[3];
        for (int mi = 0; mi < 3; mi++) {
            int top_vy = s->masts[mi].base_y + ((s->masts[mi].top_y - s->masts[mi].base_y) * 5) / 8;
            float mz = ((float)s->masts[mi].mast_z - s->pivot.z) * vs;
            float ty = ((float)top_vy - s->pivot.y) * vs;
            float peak_y = ((float)s->masts[mi].top_y - s->pivot.y) * vs;
            float rail_y = ((float)s->masts[mi].base_y + 1.0f - s->pivot.y) * vs;
            float hb = s->beam_m * 0.48f;
            mast_tops[mi] = v3(0.0f, peak_y, mz);
            if (s->masts[mi].detached) continue;

            /* Port & starboard shrouds from hull rail up to fighting top */
            draw_rigging_rope(t, cam, mv_x, mv_y, mv_z, mv_t,
                              v3(-hb, rail_y, mz - 0.35f), v3(-0.32f, ty, mz), rope_hw, r_col_r, r_col_g, r_col_b);
            draw_rigging_rope(t, cam, mv_x, mv_y, mv_z, mv_t,
                              v3( hb, rail_y, mz - 0.35f), v3( 0.32f, ty, mz), rope_hw, r_col_r, r_col_g, r_col_b);
        }
        /* Inter-mast stays & forestay down to bowsprit tip */
        if (!s->masts[0].detached && !s->masts[1].detached) {
            draw_rigging_rope(t, cam, mv_x, mv_y, mv_z, mv_t,
                              mast_tops[0], v3(0.0f, mast_tops[1].y * 0.85f, mast_tops[1].z),
                              rope_hw, r_col_r, r_col_g, r_col_b);
        }
        if (!s->masts[1].detached && !s->masts[2].detached) {
            draw_rigging_rope(t, cam, mv_x, mv_y, mv_z, mv_t,
                              mast_tops[1], v3(0.0f, mast_tops[2].y * 0.90f, mast_tops[2].z),
                              rope_hw, r_col_r, r_col_g, r_col_b);
        }
        if (!s->masts[2].detached) {
            Vec3 bowsprit_tip = v3(0.0f, (11.5f - s->pivot.y) * vs, (45.5f - s->pivot.z) * vs);
            draw_rigging_rope(t, cam, mv_x, mv_y, mv_z, mv_t,
                              mast_tops[2], bowsprit_tip, rope_hw, r_col_r, r_col_g, r_col_b);
        }
    }

    /* 2. Render Billowing 3D Cloth Sails with Wind-Responsive Luffing, Tears & Backlit Sun Translucency! */
    float wind_f = clampf(g_weather.wind_speed / 16.0f, 0.45f, 1.55f);
    /* Local wind direction */
    float w_lx = v3_dot(g_weather.wind_dir, b.rx);
    float w_lz = v3_dot(g_weather.wind_dir, b.rz);
    /* Head-to-wind luffing vs broad-reach full belly! */
    float luff = clampf((-w_lz - 0.15f) * 1.25f, 0.0f, 1.0f);
    float fill = clampf(w_lz * 0.58f + 0.74f, 0.22f, 1.18f) * (1.0f - luff * 0.45f);

    bool drew_emblem = false;
    for (int si = 0; si < s->sail_count; si++) {
        const ShipSail *sl = &s->sails[si];
        if (!sl->active || s->sail_furl < 0.06f) continue;

        /* 3-Tier Distance LOD cloth sails: 3x2 near (<58m), 2x1 mid (<115m), 1x1 far! */
        const int SU = (ship_dist < 58.0f) ? 3 : ((ship_dist < 115.0f) ? 2 : 1);
        const int SV = (ship_dist < 58.0f) ? 2 : 1;
        R3DVert grid[3][4];

        for (int iv = 0; iv <= SV; iv++) {
            float fv = ((float)iv / (float)SV) * s->sail_furl;
            float v_pin = sinf(((float)iv / (float)SV) * PI_F); /* 0 at top/bottom yards, 1 at center */

            for (int iu = 0; iu <= SU; iu++) {
                float fu = (float)iu / (float)SU;
                float u_pin = sinf(fu * PI_F);

                Vec3 lp;
                if (sl->is_triangular) {
                    Vec3 bot = v3_lerp(sl->bot_l, sl->bot_r, fu);
                    lp = v3_lerp(sl->top_l, bot, fv);
                } else {
                    Vec3 top = v3_lerp(sl->top_l, sl->top_r, fu);
                    Vec3 bot = v3_lerp(sl->bot_l, sl->bot_r, fu);
                    lp = v3_lerp(top, bot, fv);
                }

                /* Billow forward/sideways with wind + gentle fabric flutter + rapid luffing when head-to-wind */
                float belly = (0.35f + 0.65f * u_pin) * v_pin * fill * wind_f * sl->belly_scale * s->sail_furl;
                float ripple = fsin(tm * 4.4f + (float)iu * 1.1f + (float)iv * 0.9f + (float)si) * 0.14f * wind_f * v_pin;
                if (luff > 0.05f) {
                    ripple += fsin(tm * 14.5f + (float)iu * 2.3f + (float)si * 1.7f) * 0.24f * luff * v_pin;
                }

                if (sl->is_triangular) {
                    lp.x += (w_lx * 0.75f + 0.45f) * belly + ripple;
                } else {
                    lp.z += (belly * 1.25f) + ripple;
                    lp.x += w_lx * belly * 0.35f;
                }

                /* Approximate curved sail normal for rich 3D pillow shading! */
                Vec3 ln = sl->is_triangular
                    ? v3_norm(v3(1.0f, (0.5f - fv) * 0.4f, (fu - 0.5f) * 0.5f))
                    : v3_norm(v3((fu - 0.5f) * 0.85f, (0.5f - (float)iv / (float)SV) * 0.95f, 1.0f));
                Vec3 wnorm = ship_dir_to_world(&b, ln);

                /* Custom Sail Cloth Tint (Ivory / Weathered Pirate / Crimson Corsair / Midnight Black!) */
                RGB8 canvas;
                switch (s->style.sail_tint) {
                    case SAIL_WEATHERED: canvas = (RGB8){ 226, 210, 178 }; break;
                    case SAIL_CRIMSON:   canvas = (RGB8){ 198,  58,  46 }; break;
                    case SAIL_BLACK:     canvas = (RGB8){  48,  52,  62 }; break;
                    default:             canvas = (RGB8){ 244, 238, 224 }; break;
                }
                if (iu == 2 && !sl->is_triangular) {
                    canvas.r = (uint8_t)clampi((int)canvas.r - 14, 0, 255);
                    canvas.g = (uint8_t)clampi((int)canvas.g - 14, 0, 255);
                    canvas.b = (uint8_t)clampi((int)canvas.b - 12, 0, 255);
                }

                /* Two-sided translucent sail lighting: front diffuse + warm backlit glow! */
                float ndotl = v3_dot(wnorm, g_weather.sun_dir);
                float front = clampf(ndotl, 0.0f, 1.0f);
                float back  = clampf(-ndotl, 0.0f, 1.0f) * 0.74f; /* Translucent sunlight shining THROUGH canvas! */
                float ao = 0.78f + 0.22f * v_pin;

                float lr = g_weather.ambient_col.x * 0.85f + g_weather.key_light_col.x * (front * 0.92f + back * 1.14f);
                float lg = g_weather.ambient_col.y * 0.85f + g_weather.key_light_col.y * (front * 0.92f + back * 0.96f);
                float lb = g_weather.ambient_col.z * 0.90f + g_weather.key_light_col.z * (front * 0.88f + back * 0.72f);

                if (g_weather.muzzle_flash > 0.02f) {
                    lr += g_weather.muzzle_flash * 0.9f;
                    lg += g_weather.muzzle_flash * 0.6f;
                    lb += g_weather.muzzle_flash * 0.2f;
                }
                if (g_weather.lightning_flash > 0.02f) {
                    lr += g_weather.lightning_flash * 0.95f;
                    lg += g_weather.lightning_flash * 1.05f;
                    lb += g_weather.lightning_flash * 1.20f;
                }

                float rr = (float)canvas.r * lr * ao;
                float rg = (float)canvas.g * lg * ao;
                float rb = (float)canvas.b * lb * ao;

                if (fog_t > 0.005f) {
                    rr = lerpf(rr, g_weather.fog_col.x, fog_t);
                    rg = lerpf(rg, g_weather.fog_col.y, fog_t);
                    rb = lerpf(rb, g_weather.fog_col.z, fog_t);
                }

                /* Fast precomputed affine local->view (zero extra world transform or sqrtf!) */
                grid[iv][iu].view.x = mv_t.x + lp.x * mv_x.x + lp.y * mv_y.x + lp.z * mv_z.x;
                grid[iv][iu].view.y = mv_t.y + lp.x * mv_x.y + lp.y * mv_y.y + lp.z * mv_z.y;
                grid[iv][iu].view.z = mv_t.z + lp.x * mv_x.z + lp.y * mv_y.z + lp.z * mv_z.z;
                grid[iv][iu].r = clampf(rr, 0.0f, 255.0f);
                grid[iv][iu].g = clampf(rg, 0.0f, 255.0f);
                grid[iv][iu].b = clampf(rb, 0.0f, 255.0f);
            }
        }

        /* Double-sided cloth sails with deterministic cannon battle tear cutouts! */
        uint8_t dmg = s->sail_damage[si];
        for (int iv = 0; iv < SV; iv++) {
            for (int iu = 0; iu < SU; iu++) {
                if (dmg >= 1 && iu == 1 && iv == 1) continue;
                if (dmg >= 2 && iu == 2 && iv == 0) continue;
                if (dmg >= 3 && iu == 0 && iv == 1) continue;
                r3d_draw_tri_gouraud(t, cam, grid[iv][iu], grid[iv + 1][iu], grid[iv + 1][iu + 1], false);
                r3d_draw_tri_gouraud(t, cam, grid[iv][iu], grid[iv + 1][iu + 1], grid[iv][iu + 1], false);
            }
        }

        /* Painted Heraldic National / Pirate Sail Emblem on mainmast course sail (near LOD, +2..4 tris!) */
        if (!drew_emblem && sl->mast_idx == 1 && !sl->is_triangular && SU == 3 && SV == 2 &&
            s->sail_furl > 0.38f && dmg == 0) {
            drew_emblem = true;
            /* Sample center billowed belly patch right off grid[0..2][1..2] */
            Vec3 c_tl = v3_lerp(grid[0][1].view, grid[1][1].view, 0.32f);
            Vec3 c_tr = v3_lerp(grid[0][2].view, grid[1][2].view, 0.32f);
            Vec3 c_bl = v3_lerp(grid[1][1].view, grid[2][1].view, 0.68f);
            Vec3 c_br = v3_lerp(grid[1][2].view, grid[2][2].view, 0.68f);
            c_tl.z -= 0.10f; c_tr.z -= 0.10f; c_bl.z -= 0.10f; c_br.z -= 0.10f;

            RGB8 ec;
            bool is_saltire = false;
            bool is_cross   = false;
            if (s->is_pirate || s->style.paint == PAINT_CORSAIR) {
                is_saltire = true;
                ec = (s->style.sail_tint == SAIL_BLACK || s->style.sail_tint == SAIL_CRIMSON)
                     ? (RGB8){ 238, 228, 206 } : (RGB8){ 162, 32, 34 };
            } else if (s->style.paint == PAINT_SPANISH) {
                is_saltire = true;
                ec = (RGB8){ 186, 32, 34 };
            } else if (s->style.paint == PAINT_ROYAL_NAVY) {
                is_cross = true;
                ec = (RGB8){ 194, 34, 38 };
            } else if (s->style.paint == PAINT_FRENCH) {
                ec = (RGB8){ 44, 88, 192 };
            } else {
                ec = (RGB8){ 224, 118, 28 };
            }

            /* Inherit sail's live sun/backlit lighting ratio from center vertex! */
            float lum_r = clampf(grid[1][1].r / 220.0f, 0.25f, 1.25f);
            float lum_g = clampf(grid[1][1].g / 215.0f, 0.25f, 1.25f);
            float lum_b = clampf(grid[1][1].b / 205.0f, 0.25f, 1.25f);
            float er = clampf(lerpf((float)ec.r * lum_r, g_weather.fog_col.x, fog_t), 0.0f, 255.0f);
            float eg = clampf(lerpf((float)ec.g * lum_g, g_weather.fog_col.y, fog_t), 0.0f, 255.0f);
            float eb = clampf(lerpf((float)ec.b * lum_b, g_weather.fog_col.z, fog_t), 0.0f, 255.0f);

            R3DVert ev[4];
            for (int k = 0; k < 4; k++) { ev[k].r = er; ev[k].g = eg; ev[k].b = eb; }

            if (is_saltire) {
                /* Diagonal Bar 1: TL -> BR */
                ev[0].view = v3_lerp(c_tl, c_tr, 0.18f);
                ev[1].view = v3_lerp(c_tl, c_bl, 0.18f);
                ev[2].view = v3_lerp(c_br, c_bl, 0.18f);
                ev[3].view = v3_lerp(c_br, c_tr, 0.18f);
                r3d_draw_quad_gouraud(t, cam, ev[0], ev[1], ev[2], ev[3], false);
                /* Diagonal Bar 2: TR -> BL */
                ev[0].view = v3_lerp(c_tr, c_tl, 0.18f);
                ev[1].view = v3_lerp(c_tr, c_br, 0.18f);
                ev[2].view = v3_lerp(c_bl, c_br, 0.18f);
                ev[3].view = v3_lerp(c_bl, c_tl, 0.18f);
                r3d_draw_quad_gouraud(t, cam, ev[0], ev[1], ev[2], ev[3], false);
            } else if (is_cross) {
                /* Vertical Bar */
                ev[0].view = v3_lerp(c_tl, c_tr, 0.40f);
                ev[1].view = v3_lerp(c_bl, c_br, 0.40f);
                ev[2].view = v3_lerp(c_bl, c_br, 0.60f);
                ev[3].view = v3_lerp(c_tl, c_tr, 0.60f);
                r3d_draw_quad_gouraud(t, cam, ev[0], ev[1], ev[2], ev[3], false);
                /* Horizontal Bar */
                ev[0].view = v3_lerp(c_tl, c_bl, 0.40f);
                ev[1].view = v3_lerp(c_tl, c_bl, 0.60f);
                ev[2].view = v3_lerp(c_tr, c_br, 0.60f);
                ev[3].view = v3_lerp(c_tr, c_br, 0.40f);
                r3d_draw_quad_gouraud(t, cam, ev[0], ev[1], ev[2], ev[3], false);
            } else {
                /* Royal Diamond Crest (French Azure / Dutch Orange) */
                ev[0].view = v3_lerp(c_tl, c_tr, 0.50f);
                ev[1].view = v3_lerp(c_tl, c_bl, 0.50f);
                ev[2].view = v3_lerp(c_bl, c_br, 0.50f);
                ev[3].view = v3_lerp(c_tr, c_br, 0.50f);
                r3d_draw_quad_gouraud(t, cam, ev[0], ev[1], ev[2], ev[3], false);
            }
        }
    }

    /* 3. Multi-Segment Rippling Mainmast Jolly Roger / Naval Ensign! */
    if (!s->masts[1].detached) {
        Vec3 base_p = v3(0.0f, ((float)s->masts[1].top_y - s->pivot.y) * s->voxel_size,
                         ((float)s->masts[1].mast_z - s->pivot.z) * s->voxel_size);
        Vec3 tip_dir = v3_norm(v3(w_lx, -0.04f, w_lz));
        Vec3 side_dir = v3(-tip_dir.z, 0.0f, tip_dir.x);
        float flag_len = 2.6f;
        float flag_h   = 0.42f;
        R3DVert ftop[4], fbot[4];

        for (int k = 0; k < 4; k++) {
            float u = (float)k * (1.0f / 3.0f);
            float wave = fsin(tm * 10.5f - u * 4.8f) * (0.28f * u * wind_f);
            float taper = 1.0f - u * 0.25f;
            Vec3 pt = v3_add(base_p, v3(
                tip_dir.x * (flag_len * u) + side_dir.x * wave,
                flag_h * taper - u * 0.12f,
                tip_dir.z * (flag_len * u) + side_dir.z * wave
            ));
            Vec3 pb = v3_add(base_p, v3(
                tip_dir.x * (flag_len * u) + side_dir.x * wave,
                -flag_h * taper - u * 0.12f,
                tip_dir.z * (flag_len * u) + side_dir.z * wave
            ));
            float shade = 0.78f + 0.22f * fcos(tm * 10.5f - u * 4.8f);
            float fr, fg, fb;
            if (s->surrendered) {
                /* Struck colors -> crisp White Flag of Surrender! */
                fr = 248.0f * shade; fg = 246.0f * shade; fb = 240.0f * shade;
            } else if (s->is_pirate) {
                /* Black Jolly Roger with pale bone-white center skull band */
                if (k == 1 || k == 2) { fr = 155.0f * shade; fg = 152.0f * shade; fb = 146.0f * shade; }
                else                  { fr =  26.0f * shade; fg =  28.0f * shade; fb =  34.0f * shade; }
            } else {
                /* Crimson & gold royal naval ensign */
                fr = 220.0f * shade;
                fg = (k == 1) ? 180.0f * shade : 42.0f * shade;
                fb = 38.0f * shade;
            }
            ftop[k].view = v3(
                mv_t.x + pt.x * mv_x.x + pt.y * mv_y.x + pt.z * mv_z.x,
                mv_t.y + pt.x * mv_x.y + pt.y * mv_y.y + pt.z * mv_z.y,
                mv_t.z + pt.x * mv_x.z + pt.y * mv_y.z + pt.z * mv_z.z
            );
            fbot[k].view = v3(
                mv_t.x + pb.x * mv_x.x + pb.y * mv_y.x + pb.z * mv_z.x,
                mv_t.y + pb.x * mv_x.y + pb.y * mv_y.y + pb.z * mv_z.y,
                mv_t.z + pb.x * mv_x.z + pb.y * mv_y.z + pb.z * mv_z.z
            );
            ftop[k].r = fbot[k].r = clampf(lerpf(fr, g_weather.fog_col.x, fog_t), 0.0f, 255.0f);
            ftop[k].g = fbot[k].g = clampf(lerpf(fg, g_weather.fog_col.y, fog_t), 0.0f, 255.0f);
            ftop[k].b = fbot[k].b = clampf(lerpf(fb, g_weather.fog_col.z, fog_t), 0.0f, 255.0f);
        }
        for (int k = 0; k < 3; k++) {
            r3d_draw_quad_gouraud(t, cam, ftop[k], fbot[k], fbot[k + 1], ftop[k + 1], false);
        }
    }

    /* 3.5 Fluttering Foremast Swallowtail Commissioning Pennant (near LOD < 62m, +4 tris!) */
    if (!s->masts[2].detached && ship_dist < 62.0f && !s->surrendered) {
        Vec3 base_p = v3(0.0f, ((float)s->masts[2].top_y - s->pivot.y) * s->voxel_size,
                         ((float)s->masts[2].mast_z - s->pivot.z) * s->voxel_size);
        Vec3 tip_dir = v3_norm(v3(w_lx, -0.05f, w_lz));
        Vec3 side_dir = v3(-tip_dir.z, 0.0f, tip_dir.x);
        float p_len = 2.4f, p_h = 0.24f;
        R3DVert pt[3], pb[3];
        RGB8 pcol = s->is_pirate ? (RGB8){ 198, 42, 38 }
                  : (s->style.paint == PAINT_SPANISH ? (RGB8){ 244, 198, 52 }
                  : (s->style.paint == PAINT_FRENCH  ? (RGB8){ 52, 108, 212 }
                  : (s->style.paint == PAINT_DUTCH   ? (RGB8){ 238, 130, 36 }
                                                     : (RGB8){ 234, 48, 44 })));
        for (int k = 0; k < 3; k++) {
            float u = (float)k * 0.5f;
            float wave = fsin(tm * 12.0f - u * 4.2f + 1.5f) * (0.24f * u * wind_f);
            float taper = 1.0f - u * 0.78f;
            Vec3 v_t = v3_add(base_p, v3(tip_dir.x * (p_len * u) + side_dir.x * wave,
                                         p_h * taper - u * 0.14f,
                                         tip_dir.z * (p_len * u) + side_dir.z * wave));
            Vec3 v_b = v3_add(base_p, v3(tip_dir.x * (p_len * u) + side_dir.x * wave,
                                         -p_h * taper - u * 0.14f,
                                         tip_dir.z * (p_len * u) + side_dir.z * wave));
            float sh = 0.80f + 0.20f * fcos(tm * 12.0f - u * 4.2f);
            pt[k].view = v3(mv_t.x + v_t.x * mv_x.x + v_t.y * mv_y.x + v_t.z * mv_z.x,
                            mv_t.y + v_t.x * mv_x.y + v_t.y * mv_y.y + v_t.z * mv_z.y,
                            mv_t.z + v_t.x * mv_x.z + v_t.y * mv_y.z + v_t.z * mv_z.z);
            pb[k].view = v3(mv_t.x + v_b.x * mv_x.x + v_b.y * mv_y.x + v_b.z * mv_z.x,
                            mv_t.y + v_b.x * mv_x.y + v_b.y * mv_y.y + v_b.z * mv_z.y,
                            mv_t.z + v_b.x * mv_x.z + v_b.y * mv_y.z + v_b.z * mv_z.z);
            pt[k].r = pb[k].r = clampf(lerpf((float)pcol.r * sh, g_weather.fog_col.x, fog_t), 0.0f, 255.0f);
            pt[k].g = pb[k].g = clampf(lerpf((float)pcol.g * sh, g_weather.fog_col.y, fog_t), 0.0f, 255.0f);
            pt[k].b = pb[k].b = clampf(lerpf((float)pcol.b * sh, g_weather.fog_col.z, fog_t), 0.0f, 255.0f);
        }
        r3d_draw_quad_gouraud(t, cam, pt[0], pb[0], pb[1], pt[1], false);
        r3d_draw_quad_gouraud(t, cam, pt[1], pb[1], pb[2], pt[2], false);
    }

    /* 3.7 Animated Voxel Deck Crew Figures (scales with live s->crew / s->max_crew, < 48m LOD, <= +8 tris!) */
    if (ship_dist < 48.0f && !s->sinking && s->crew > 0) {
        int max_c = (s->max_crew > 0) ? s->max_crew : 50;
        int n_crew = clampi((s->crew * 4 + max_c - 1) / max_c, 1, 4);
        float deck_y = ((float)s->masts[1].base_y - s->pivot.y) * s->voxel_size + 0.18f;
        /* Stations: Quarterdeck Helmsman, Port Waist Gunner, Starboard Gunner, Foredeck Lookout */
        static const float st_x[4] = {  0.0f, -0.32f,  0.32f,  0.05f };
        static const float st_z[4] = { -0.34f, -0.04f,  0.06f,  0.28f };
        static const float st_y[4] = {  0.65f,  0.00f,  0.00f,  0.35f };
        RGB8 coat = s->is_pirate ? (RGB8){ 186, 46, 44 }
                  : (s->style.paint == PAINT_ROYAL_NAVY ? (RGB8){ 38, 66, 138 }
                  : (s->style.paint == PAINT_SPANISH    ? (RGB8){ 176, 44, 38 }
                  : (s->style.paint == PAINT_FRENCH     ? (RGB8){ 46, 86, 178 }
                                                        : (RGB8){ 196, 110, 38 })));
        float l_r = g_weather.ambient_col.x * 0.85f + g_weather.key_light_col.x * 0.65f;
        float l_g = g_weather.ambient_col.y * 0.85f + g_weather.key_light_col.y * 0.65f;
        float l_b = g_weather.ambient_col.z * 0.90f + g_weather.key_light_col.z * 0.65f;

        for (int ci = 0; ci < n_crew; ci++) {
            float sway = fsin(tm * 3.4f + (float)ci * 2.1f) * 0.18f;
            float lx = st_x[ci] * s->beam_m + sway;
            float ly = deck_y + st_y[ci];
            float lz = st_z[ci] * s->length_m;
            Vec3 vc = v3(mv_t.x + lx * mv_x.x + ly * mv_y.x + lz * mv_z.x,
                         mv_t.y + lx * mv_x.y + ly * mv_y.y + lz * mv_z.y,
                         mv_t.z + lx * mv_x.z + ly * mv_y.z + lz * mv_z.z);
            if (vc.z < 1.2f) continue;
            float hw = 0.24f, hh = 0.88f;
            R3DVert cv[4];
            cv[0].view = v3(vc.x - hw, vc.y,      vc.z);
            cv[1].view = v3(vc.x + hw, vc.y,      vc.z);
            cv[2].view = v3(vc.x + hw * 0.72f, vc.y + hh, vc.z);
            cv[3].view = v3(vc.x - hw * 0.72f, vc.y + hh, vc.z);
            /* Bottom vertices: uniform coat; Top vertices: sunlit face/hat tint! */
            cv[0].r = cv[1].r = clampf(lerpf((float)coat.r * l_r, g_weather.fog_col.x, fog_t), 0.0f, 255.0f);
            cv[0].g = cv[1].g = clampf(lerpf((float)coat.g * l_g, g_weather.fog_col.y, fog_t), 0.0f, 255.0f);
            cv[0].b = cv[1].b = clampf(lerpf((float)coat.b * l_b, g_weather.fog_col.z, fog_t), 0.0f, 255.0f);
            cv[2].r = cv[3].r = clampf(lerpf(232.0f * l_r, g_weather.fog_col.x, fog_t), 0.0f, 255.0f);
            cv[2].g = cv[3].g = clampf(lerpf(192.0f * l_g, g_weather.fog_col.y, fog_t), 0.0f, 255.0f);
            cv[2].b = cv[3].b = clampf(lerpf(154.0f * l_b, g_weather.fog_col.z, fog_t), 0.0f, 255.0f);
            r3d_draw_quad_gouraud(t, cam, cv[0], cv[1], cv[2], cv[3], false);
        }
    }

    /* 4. Glowing Lantern Coronas (Additive + GC200 9-Tap Bloom!) */
    if (g_weather.lanterns_on) {
        for (int li = 0; li < s->lantern_count; li++) {
            Vec3 lp = ship_local_to_world(s, &b, s->lantern_local[li]);
            float fl = 0.88f + 0.12f * fsin(tm * 13.0f + (float)li * 2.1f);
            float rad = (li == 0) ? 0.85f : 0.55f;
            r3d_draw_billboard_disc(t, cam, lp, rad * fl, 255, 188, 68, 155, true, true);
        }
    }
}
