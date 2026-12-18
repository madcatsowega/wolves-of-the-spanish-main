#ifndef CORSAIR_MATH3D_H
#define CORSAIR_MATH3D_H

#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#define PI_F 3.14159265358979323846f
#define TWO_PI_F 6.28318530717958647692f
#define DEG2RAD_F(d) ((d) * (PI_F / 180.0f))

typedef uint16_t rgb565_t;

typedef struct {
    float x, y, z;
} Vec3;

typedef struct {
    float m[16]; /* row-major 4x4 */
} Mat4;

typedef struct {
    uint8_t r, g, b;
} RGB8;

/* Fast LUT trig (2048 entries -> 0.17 deg precision, zero libm overhead) */
#define TRIG_LUT_BITS 11
#define TRIG_LUT_SIZE (1 << TRIG_LUT_BITS)
#define TRIG_LUT_MASK (TRIG_LUT_SIZE - 1)

extern float g_sin_lut[TRIG_LUT_SIZE];
extern float g_cos_lut[TRIG_LUT_SIZE];

static inline void math3d_init(void) {
    for (int i = 0; i < TRIG_LUT_SIZE; i++) {
        float a = (float)i * (TWO_PI_F / (float)TRIG_LUT_SIZE);
        g_sin_lut[i] = sinf(a);
        g_cos_lut[i] = cosf(a);
    }
}

static inline float fsin(float rad) {
    int idx = (int)(rad * (float)TRIG_LUT_SIZE / TWO_PI_F);
    return g_sin_lut[idx & TRIG_LUT_MASK];
}

static inline float fcos(float rad) {
    int idx = (int)(rad * (float)TRIG_LUT_SIZE / TWO_PI_F);
    return g_cos_lut[idx & TRIG_LUT_MASK];
}

static inline void fsincos(float rad, float *out_s, float *out_c) {
    int idx = (int)(rad * (float)TRIG_LUT_SIZE / TWO_PI_F) & TRIG_LUT_MASK;
    *out_s = g_sin_lut[idx];
    *out_c = g_cos_lut[idx];
}

static inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline int clampi(int v, int lo, int hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline Vec3 v3(float x, float y, float z) {
    Vec3 r = { x, y, z };
    return r;
}

static inline Vec3 v3_add(Vec3 a, Vec3 b) {
    return v3(a.x + b.x, a.y + b.y, a.z + b.z);
}

static inline Vec3 v3_sub(Vec3 a, Vec3 b) {
    return v3(a.x - b.x, a.y - b.y, a.z - b.z);
}

static inline Vec3 v3_scale(Vec3 a, float s) {
    return v3(a.x * s, a.y * s, a.z * s);
}

static inline float v3_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static inline Vec3 v3_cross(Vec3 a, Vec3 b) {
    return v3(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

/* Fast inverse square root (1 Newton-Raphson step: ~0.15% accuracy, 5x faster than sqrtf+div on MIPS32) */
static inline float fast_rsqrtf(float x) {
    union { float f; uint32_t i; } u;
    float x2 = x * 0.5f;
    u.f = x;
    u.i = 0x5f3759dfU - (u.i >> 1);
    u.f = u.f * (1.5f - (x2 * u.f * u.f));
    return u.f;
}

static inline Vec3 v3_norm(Vec3 a) {
    float l2 = v3_dot(a, a);
    if (l2 < 1e-8f) return v3(0.0f, 1.0f, 0.0f);
    float inv = fast_rsqrtf(l2);
    return v3(a.x * inv, a.y * inv, a.z * inv);
}

static inline Vec3 v3_lerp(Vec3 a, Vec3 b, float t) {
    return v3(a.x + (b.x - a.x) * t,
              a.y + (b.y - a.y) * t,
              a.z + (b.z - a.z) * t);
}

/* 4x4 ordered Bayer matrix (values 0..15) for banding-free RGB565 */
static const uint8_t g_bayer4x4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 }
};

static inline rgb565_t rgb565_pack(int r, int g, int b) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (rgb565_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* Bayer-dithered RGB888 -> RGB565: eliminates sky & water gradient bands */
static inline rgb565_t rgb565_dither(int r, int g, int b, int x, int y) {
    int d = (int)g_bayer4x4[y & 3][x & 3];
    int dr = r + (d >> 1) - 4;
    int dg = g + (d >> 2) - 2;
    int db = b + (d >> 1) - 4;
    if (dr < 0) dr = 0; else if (dr > 255) dr = 255;
    if (dg < 0) dg = 0; else if (dg > 255) dg = 255;
    if (db < 0) db = 0; else if (db > 255) db = 255;
    return (rgb565_t)(((dr & 0xF8) << 8) | ((dg & 0xFC) << 3) | (db >> 3));
}

static inline rgb565_t rgb565_add_sat(rgb565_t a, rgb565_t b) {
    int r = ((a >> 11) & 31) + ((b >> 11) & 31);
    int g = ((a >> 5)  & 63) + ((b >> 5)  & 63);
    int bl = (a & 31) + (b & 31);
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (bl > 31) bl = 31;
    return (rgb565_t)((r << 11) | (g << 5) | bl);
}

static inline rgb565_t rgb565_blend(rgb565_t dst, int sr, int sg, int sb, int alpha256) {
    int dr = ((dst >> 11) & 31) << 3;
    int dg = ((dst >> 5)  & 63) << 2;
    int db = (dst & 31) << 3;
    int r = dr + (((sr - dr) * alpha256) >> 8);
    int g = dg + (((sg - dg) * alpha256) >> 8);
    int b = db + (((sb - db) * alpha256) >> 8);
    return (rgb565_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* Camera struct for true 6-DOF orbit & chase */
typedef struct {
    Vec3 pos;
    Vec3 forward;
    Vec3 right;
    Vec3 up;
    float yaw;
    float pitch;
    float fov_x;
    float focal;
    float half_w;
    float half_h;
    int   w;
    int   h;
    float orbit_yaw;
    float orbit_pitch;
    float orbit_dist;
    bool  free_look;
    float shake;
} Camera3D;

static inline void camera3d_build_basis(Camera3D *c, int w, int h, float fov_deg) {
    c->w = w;
    c->h = h;
    c->half_w = (float)w * 0.5f;
    c->half_h = (float)h * 0.5f;
    c->fov_x = DEG2RAD_F(fov_deg);
    c->focal = c->half_w / tanf(c->fov_x * 0.5f);

    float cy = cosf(c->yaw),   sy = sinf(c->yaw);
    float cp = cosf(c->pitch), sp = sinf(c->pitch);

    /* Forward looks into +Z when yaw=0, pitch=0; positive pitch looks UP */
    c->forward = v3(sy * cp, sp, cy * cp);
    c->right   = v3(cy, 0.0f, -sy);
    c->up      = v3_cross(c->forward, c->right);
}

/* Transform world point to camera space: +X right, +Y up, +Z forward */
static inline Vec3 camera3d_world_to_view(const Camera3D *c, Vec3 p) {
    float dx = p.x - c->pos.x;
    float dy = p.y - c->pos.y;
    float dz = p.z - c->pos.z;
    return v3(
        dx * c->right.x   + dy * c->right.y   + dz * c->right.z,
        dx * c->up.x      + dy * c->up.y      + dz * c->up.z,
        dx * c->forward.x + dy * c->forward.y + dz * c->forward.z
    );
}

#endif /* CORSAIR_MATH3D_H */
