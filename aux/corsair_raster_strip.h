#ifndef CORSAIR_RASTER_STRIP_H
#define CORSAIR_RASTER_STRIP_H

#include <stdint.h>
#include "corsair_aux_proto.h"

/*
 * Shared Pure-Integer 4-Row Strip Rasterizer (ZERO float, ZERO division, ZERO int32 Z-overflow!)
 * - Packed 4 KB water_tex: high nibble = capillary ripple [0..15], low nibble = lacy foam [0..15]
 * - 64-bit safe horizontal pre-stepping (MIPS mult + shift -> zero overflow on wide near-plane tris!)
 */

/* Pre-offset 4x4 Bayer dither tables: rb = (d>>1)-4, g = (d>>2)-2 (saves 4 ops/pixel!) */
static const int8_t k_strip_bayer_rb[4][4] = {
    { -4,  0, -3,  1 },
    {  2, -2,  3, -1 },
    { -3,  1, -4,  0 },
    {  3, -1,  2, -2 }
};
static const int8_t k_strip_bayer_g[4][4] = {
    { -2,  0, -2,  0 },
    {  1, -1,  1, -1 },
    { -2,  0, -2,  0 },
    {  1, -1,  1, -1 }
};

static inline uint16_t strip_z16_from_fp(int32_t cz) {
    /* Branchless max(cz, 0) >> 14 */
    int32_t zc = cz & ~(cz >> 31);
    return (uint16_t)((uint32_t)zc >> 14);
}

static inline uint16_t strip_pack_rgb_fast(int r, int g, int b) {
    if (__builtin_expect((unsigned)(r | g | b) > 255U, 0)) {
        if ((unsigned)r > 255U) r = (r < 0) ? 0 : 255;
        if ((unsigned)g > 255U) g = (g < 0) ? 0 : 255;
        if ((unsigned)b > 255U) b = (b < 0) ? 0 : 255;
    }
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* Overflow-proof 16.16 horizontal pre-step: (dx_fp16 * grad) >> 16 using native 64-bit mult */
static inline int32_t step_fp16(int32_t dx_fp16, int32_t grad) {
    return (int32_t)(((int64_t)dx_fp16 * (int64_t)grad) >> 16);
}

static inline uint16_t strip_rgb565_add_sat(uint16_t a, int sr, int sg, int sb) {
    int r = ((a >> 11) & 31) + (sr >> 3);
    int g = ((a >> 5)  & 63) + (sg >> 2);
    int b = (a & 31)         + (sb >> 3);
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint16_t strip_rgb565_blend(uint16_t dst, int sr, int sg, int sb, int alpha256) {
    int dr = ((dst >> 11) & 31) << 3;
    int dg = ((dst >> 5)  & 63) << 2;
    int db = (dst & 31) << 3;
    int r = dr + (((sr - dr) * alpha256) >> 8);
    int g = dg + (((sg - dg) * alpha256) >> 8);
    int b = db + (((sb - db) * alpha256) >> 8);
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static inline void corsair_raster_tri_in_strip(
    const CorsairTri *tri,
    uint16_t *strip_color,
    uint16_t *strip_z16,
    const uint8_t *water_tex,
    int w,
    int strip_stride,
    int strip_y,
    int strip_h,
    int spec_r, int spec_g, int spec_b,
    int foam_r, int foam_g, int foam_b)
{
    int ty0 = (int)tri->y0;
    int ty1 = (int)tri->y1;
    int ty2 = (int)tri->y2;
    int sy_end = strip_y + strip_h;

    if (ty2 <= strip_y || ty0 >= sy_end) return;

    int ys = (ty0 > strip_y) ? ty0 : strip_y;
    int ye = (ty2 < sy_end)  ? ty2 : sy_end;
    if (ys >= ye) return;

    int skip_a = ys - ty0;
    int32_t xa = tri->xa0 + tri->dx_a * skip_a;
    int32_t za = tri->z0  + tri->dz_a * skip_a;
    int32_t ra = tri->r0  + tri->dr_a * skip_a;
    int32_t ga = tri->g0  + tri->dg_a * skip_a;
    int32_t ba = tri->b0  + tri->db_a * skip_a;

    int32_t ua = 0, va = 0, sa = 0, fa = 0;
    uint32_t kind = tri->kind;
    if (kind == CORSAIR_TRI_WATER) {
        ua = tri->u0 + tri->du_a * skip_a;
        va = tri->v0 + tri->dv_a * skip_a;
        sa = tri->s0 + tri->ds_a * skip_a;
        fa = tri->f0 + tri->df_a * skip_a;
    }

    int32_t dz_dx = tri->dz_dx;
    int32_t dr_dx = tri->dr_dx;
    int32_t dg_dx = tri->dg_dx;
    int32_t db_dx = tri->db_dx;

    for (int y = ys; y < ye; y++) {
        int32_t xb;
        if (y < ty1) {
            xb = tri->xb0 + tri->dx_b0 * (y - ty0);
        } else {
            xb = tri->xb1 + tri->dx_b1 * (y - ty1);
        }

        int32_t xl = (xa < xb) ? xa : xb;
        int32_t xr = (xa < xb) ? xb : xa;

        int x_start = (xl + 0x7FFF) >> 16;
        int x_end   = (xr + 0x7FFF) >> 16;
        if (x_start < 0) x_start = 0;
        if (x_end > w) x_end = w;

        if (x_start < x_end) {
            int32_t dx_fp = ((x_start << 16) + 0x8000) - xa;
            int32_t cz = za + step_fp16(dx_fp, dz_dx);
            int32_t cr = ra + step_fp16(dx_fp, dr_dx);
            int32_t cg = ga + step_fp16(dx_fp, dg_dx);
            int32_t cb = ba + step_fp16(dx_fp, db_dx);

            int local_y = y - strip_y;
            uint16_t *crow = strip_color + local_y * strip_stride;
            uint16_t *zrow = strip_z16   + local_y * w;
            const int8_t *brb = k_strip_bayer_rb[y & 3];
            const int8_t *bg  = k_strip_bayer_g[y & 3];

            if (kind == CORSAIR_TRI_GOURAUD) {
                for (int x = x_start; x < x_end; x++) {
                    uint16_t z16 = strip_z16_from_fp(cz);
                    if (z16 < zrow[x]) {
                        zrow[x] = z16;
                        int xi = x & 3;
                        int drb = brb[xi];
                        crow[x] = strip_pack_rgb_fast((cr >> 16) + drb,
                                                      (cg >> 16) + bg[xi],
                                                      (cb >> 16) + drb);
                    }
                    cz += dz_dx; cr += dr_dx; cg += dg_dx; cb += db_dx;
                }
            } else if (kind == CORSAIR_TRI_WATER) {
                int32_t du_dx = tri->du_dx;
                int32_t dv_dx = tri->dv_dx;
                int32_t cu = ua + step_fp16(dx_fp, du_dx);
                int32_t cv = va + step_fp16(dx_fp, dv_dx);
                uint32_t wflags = tri->param;

                if (wflags == 0U) {
                    /* Fast plain ocean span (capillary ripples only) */
                    for (int x = x_start; x < x_end; x++) {
                        uint16_t z16 = strip_z16_from_fp(cz);
                        if (z16 < zrow[x]) {
                            zrow[x] = z16;
                            int u1 = (cu >> 16) & 63;
                            int v1 = (cv >> 16) & 63;
                            int rip = (int)(water_tex[(v1 << 6) + u1] >> 4);
                            int mod = (rip - 8) << 1;
                            int xi = x & 3;
                            int drb = mod + brb[xi];
                            crow[x] = strip_pack_rgb_fast((cr >> 16) + drb,
                                                          (cg >> 16) + mod + bg[xi],
                                                          (cb >> 16) + drb);
                        }
                        cz += dz_dx; cr += dr_dx; cg += dg_dx; cb += db_dx;
                        cu += du_dx; cv += dv_dx;
                    }
                } else if (wflags == CORSAIR_WATER_HAS_FOAM) {
                    /* Foam-only ocean span (no specular stepping/glint checks!) */
                    int32_t df_dx = tri->df_dx;
                    int32_t cf = fa + step_fp16(dx_fp, df_dx);
                    for (int x = x_start; x < x_end; x++) {
                        uint16_t z16 = strip_z16_from_fp(cz);
                        if (z16 < zrow[x]) {
                            zrow[x] = z16;
                            uint8_t tex = water_tex[(((cv >> 16) & 63) << 6) + ((cu >> 16) & 63)];
                            int mod = ((int)(tex >> 4) - 8) << 1;
                            int r = (cr >> 16) + mod;
                            int g = (cg >> 16) + mod;
                            int b = (cb >> 16) + mod;
                            int fv = cf >> 16;
                            if (fv > 12) {
                                int fmix = (fv * ((int)(tex & 15U) + 4)) >> 4;
                                if (fmix > 64) {
                                    int fa8 = (fmix - 64) << 1;
                                    if (fa8 > 240) fa8 = 240;
                                    r += ((foam_r - r) * fa8) >> 8;
                                    g += ((foam_g - g) * fa8) >> 8;
                                    b += ((foam_b - b) * fa8) >> 8;
                                }
                            }
                            int xi = x & 3;
                            int drb = brb[xi];
                            crow[x] = strip_pack_rgb_fast(r + drb, g + bg[xi], b + drb);
                        }
                        cz += dz_dx; cr += dr_dx; cg += dg_dx; cb += db_dx;
                        cu += du_dx; cv += dv_dx; cf += df_dx;
                    }
                } else if (wflags == CORSAIR_WATER_HAS_SPEC) {
                    /* Specular-glint-only ocean span (no foam stepping/cellular checks!) */
                    int32_t ds_dx = tri->ds_dx;
                    int32_t cs = sa + step_fp16(dx_fp, ds_dx);
                    for (int x = x_start; x < x_end; x++) {
                        uint16_t z16 = strip_z16_from_fp(cz);
                        if (z16 < zrow[x]) {
                            zrow[x] = z16;
                            int rip = (int)(water_tex[(((cv >> 16) & 63) << 6) + ((cu >> 16) & 63)] >> 4);
                            int mod = (rip - 8) << 1;
                            int r = (cr >> 16) + mod;
                            int g = (cg >> 16) + mod;
                            int b = (cb >> 16) + mod;
                            int sp = cs >> 16;
                            if (sp > 24) {
                                int glint = sp + ((rip - 9) << 5);
                                if (glint > 96) {
                                    int gi = glint - 96;
                                    if (gi > 255) gi = 255;
                                    r += (spec_r * gi) >> 8;
                                    g += (spec_g * gi) >> 8;
                                    b += (spec_b * gi) >> 8;
                                }
                            }
                            int xi = x & 3;
                            int drb = brb[xi];
                            crow[x] = strip_pack_rgb_fast(r + drb, g + bg[xi], b + drb);
                        }
                        cz += dz_dx; cr += dr_dx; cg += dg_dx; cb += db_dx;
                        cu += du_dx; cv += dv_dx; cs += ds_dx;
                    }
                } else {
                    /* Full Storm-Ocean span: capillary ripples + lacy cellular foam + dancing sun glitter! */
                    int32_t ds_dx = tri->ds_dx;
                    int32_t df_dx = tri->df_dx;
                    int32_t cs = sa + step_fp16(dx_fp, ds_dx);
                    int32_t cf = fa + step_fp16(dx_fp, df_dx);

                    for (int x = x_start; x < x_end; x++) {
                        uint16_t z16 = strip_z16_from_fp(cz);
                        if (z16 < zrow[x]) {
                            zrow[x] = z16;
                            uint8_t tex = water_tex[(((cv >> 16) & 63) << 6) + ((cu >> 16) & 63)];
                            int rip   = (int)(tex >> 4);
                            int lfoam = (int)(tex & 15U);
                            int mod = (rip - 8) << 1;
                            int r = (cr >> 16) + mod;
                            int g = (cg >> 16) + mod;
                            int b = (cb >> 16) + mod;

                            int fv = cf >> 16;
                            if (fv > 12) {
                                int fmix = (fv * (lfoam + 4)) >> 4;
                                if (fmix > 64) {
                                    int fa8 = (fmix - 64) << 1;
                                    if (fa8 > 240) fa8 = 240;
                                    r += ((foam_r - r) * fa8) >> 8;
                                    g += ((foam_g - g) * fa8) >> 8;
                                    b += ((foam_b - b) * fa8) >> 8;
                                }
                            }

                            int sp = cs >> 16;
                            if (sp > 24) {
                                int glint = sp + ((rip - 9) << 5);
                                if (glint > 96) {
                                    int gi = glint - 96;
                                    if (gi > 255) gi = 255;
                                    r += (spec_r * gi) >> 8;
                                    g += (spec_g * gi) >> 8;
                                    b += (spec_b * gi) >> 8;
                                }
                            }

                            int xi = x & 3;
                            int drb = brb[xi];
                            crow[x] = strip_pack_rgb_fast(r + drb, g + bg[xi], b + drb);
                        }
                        cz += dz_dx; cr += dr_dx; cg += dg_dx; cb += db_dx;
                        cu += du_dx; cv += dv_dx; cs += ds_dx; cf += df_dx;
                    }
                }
            } else {
                int alpha256 = (int)tri->param;
                if (kind == CORSAIR_TRI_ADD) {
                    for (int x = x_start; x < x_end; x++) {
                        uint16_t z16 = strip_z16_from_fp(cz);
                        if (z16 < zrow[x]) {
                            int r = cr >> 16; if ((unsigned)r > 255U) r = (r < 0) ? 0 : 255;
                            int g = cg >> 16; if ((unsigned)g > 255U) g = (g < 0) ? 0 : 255;
                            int b = cb >> 16; if ((unsigned)b > 255U) b = (b < 0) ? 0 : 255;
                            crow[x] = strip_rgb565_add_sat(crow[x], (r * alpha256) >> 8,
                                                           (g * alpha256) >> 8, (b * alpha256) >> 8);
                        }
                        cz += dz_dx; cr += dr_dx; cg += dg_dx; cb += db_dx;
                    }
                } else {
                    for (int x = x_start; x < x_end; x++) {
                        uint16_t z16 = strip_z16_from_fp(cz);
                        if (z16 < zrow[x]) {
                            int r = cr >> 16; if ((unsigned)r > 255U) r = (r < 0) ? 0 : 255;
                            int g = cg >> 16; if ((unsigned)g > 255U) g = (g < 0) ? 0 : 255;
                            int b = cb >> 16; if ((unsigned)b > 255U) b = (b < 0) ? 0 : 255;
                            crow[x] = strip_rgb565_blend(crow[x], r, g, b, alpha256);
                        }
                        cz += dz_dx; cr += dr_dx; cg += dg_dx; cb += db_dx;
                    }
                }
            }
        }

        xa += tri->dx_a;
        za += tri->dz_a;
        ra += tri->dr_a;
        ga += tri->dg_a;
        ba += tri->db_a;
        if (kind == CORSAIR_TRI_WATER) {
            ua += tri->du_a;
            va += tri->dv_a;
            sa += tri->ds_a;
            fa += tri->df_a;
        }
    }
}

#endif /* CORSAIR_RASTER_STRIP_H */
