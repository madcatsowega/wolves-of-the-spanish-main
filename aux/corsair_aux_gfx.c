/*
 * Bare-metal JZ4760B 330 MHz AUX Core 3D Band-Split Strip Rasterizer
 * - Zero FPU, zero divisions, zero DDR2 Z-buffer traffic!
 * - Uses 1-cycle TCSM1 4-row RGB565 + Z16 strips + 4 KB 1-cycle water_tex + 32-slot tri cache
 * - Streams finished strips directly to physical DDR2 via DMAGP1 (zero-copy to GC200!)
 */
#include <stdint.h>
#include "corsair_aux_proto.h"
#include "corsair_aux_dma.h"
#include "corsair_raster_strip.h"

static uint16_t g_tri_tag[32];

void aux_process_gfx_bands(struct corsair_aux_mailbox *mb) {
    uint32_t w = mb->render_w;
    uint32_t h = mb->render_h;
    uint32_t fb_phys = mb->fb_phys;
    uint32_t fb_stride = mb->fb_stride_bytes;
    uint32_t tri_dl_phys = mb->tri_dl_phys;
    uint32_t band_idx_phys = mb->band_idx_phys;
    uint32_t band_start = mb->band_start;
    uint32_t band_end = mb->band_end;
    uint32_t sky_bot = mb->sky_bottom_y;
    uint32_t deep32 = (mb->water_deep_565 & 0xFFFFU) | ((mb->water_deep_565 & 0xFFFFU) << 16);

    uint32_t spec_rgb = mb->spec_rgb;
    int spec_r = (int)((spec_rgb >> 16) & 0xFFU);
    int spec_g = (int)((spec_rgb >> 8)  & 0xFFU);
    int spec_b = (int)(spec_rgb & 0xFFU);
    uint32_t foam_rgb = mb->foam_rgb;
    int foam_r = (int)((foam_rgb >> 16) & 0xFFU);
    int foam_g = (int)((foam_rgb >> 8)  & 0xFFU);
    int foam_b = (int)(foam_rgb & 0xFFU);

    /* Strip row width in bytes rounded up to 16B for aligned DMAGP1 burst */
    uint32_t row_bytes = ((w * 2U) + 15U) & ~15U;
    uint32_t strip_stride = row_bytes >> 1; /* in uint16_t pixels */

    uint16_t *strip_color = CORSAIR_COLOR_VA;
    uint16_t *strip_z16   = CORSAIR_Z16_VA;
    uint16_t *band_idx    = CORSAIR_BIDX_VA;
    CorsairTri *tri_cache = CORSAIR_TRICACHE_VA;
    const uint8_t *wtex   = CORSAIR_WTEX_VA;

    /* Invalidate 32-slot direct-mapped triangle cache for this frame */
    for (int i = 0; i < 32; i++) g_tri_tag[i] = 0xFFFFU;

    uint32_t tris_done = 0;

    for (uint32_t b = band_start; b < band_end && b < CORSAIR_MAX_BANDS; b++) {
        uint32_t cnt = mb->band_counts[b];
        if (cnt > CORSAIR_MAX_BAND_TRIS) cnt = CORSAIR_MAX_BAND_TRIS;

        uint32_t by0 = b * CORSAIR_BAND_H;
        uint32_t by1 = by0 + CORSAIR_BAND_H;
        if (by1 > h) by1 = h;

        /* Skip completely empty sky bands (ZERO DMAGP1 traffic!) */
        if (cnt == 0U && by1 <= sky_bot) continue;

        uint32_t band_smask = 0U;
        if (cnt > 0U) {
            uint32_t idx_pa = band_idx_phys + b * (CORSAIR_MAX_BAND_TRIS * 2U);
            gp1_copy_linear(idx_pa, CORSAIR_BIDX_PA, cnt * 2U);
            for (uint32_t ti = 0; ti < cnt; ti++) band_smask |= band_idx[ti];
        }

        for (uint32_t s = 0, sy = by0; sy < by1; s++, sy += CORSAIR_STRIP_H) {
            uint32_t strip_bit = 1U << (12U + s);
            uint32_t has_tris  = (band_smask & strip_bit);

            /* Skip untouched sky strips (ZERO DMAGP1 read/write!) */
            if (!has_tris && sy < sky_bot) continue;

            uint32_t sh = by1 - sy;
            if (sh > CORSAIR_STRIP_H) sh = CORSAIR_STRIP_H;
            uint32_t total_bytes = row_bytes * sh;
            uint32_t fb_row_pa = fb_phys + sy * fb_stride;

            /* 1. Initialize 4-row color strip: pull sky if above horizon, else fast 1-cycle fill! */
            if (sy < sky_bot) {
                gp1_xfer(fb_row_pa, CORSAIR_COLOR_PA, fb_stride, row_bytes, row_bytes, total_bytes);
            } else {
                uint32_t *c32 = (uint32_t *)strip_color;
                uint32_t words = total_bytes >> 2;
                for (uint32_t i = 0; i < words; i++) c32[i] = deep32;
            }

            if (has_tris) {
                /* 2. Clear 4-row Z16 strip in 1-cycle TCSM1 (ZERO DDR2 Z-traffic!) */
                uint32_t *z32 = (uint32_t *)strip_z16;
                uint32_t zwords = (w * sh + 1U) >> 1;
                for (uint32_t i = 0; i < zwords; i++) z32[i] = 0xFFFFFFFFU;

                /* 3. Rasterize ONLY triangles whose 4-bit strip mask touches [sy, sy + sh)! */
                for (uint32_t ti = 0; ti < cnt; ti++) {
                    uint16_t entry = band_idx[ti];
                    if (!(entry & strip_bit)) continue;
                    uint16_t tid = entry & 0x0FFFU;
                    uint32_t slot = tid & 31U;
                    if (g_tri_tag[slot] != tid) {
                        uint32_t src_pa = tri_dl_phys + ((uint32_t)tid * sizeof(CorsairTri));
                        uint32_t dst_pa = CORSAIR_TRICACHE_PA + (slot * sizeof(CorsairTri));
                        gp1_xfer(src_pa, dst_pa, sizeof(CorsairTri), sizeof(CorsairTri),
                                 sizeof(CorsairTri), sizeof(CorsairTri));
                        g_tri_tag[slot] = tid;
                    }
                    const CorsairTri *tri = &tri_cache[slot];
                    corsair_raster_tri_in_strip(tri, strip_color, strip_z16, wtex,
                                                (int)w, (int)strip_stride, (int)sy, (int)sh,
                                                spec_r, spec_g, spec_b,
                                                foam_r, foam_g, foam_b);
                    tris_done++;
                }
            }

            /* 4. Push finished 4-row RGB565 strip directly to physical DDR2 via DMAGP1! */
            gp1_xfer(CORSAIR_COLOR_PA, fb_row_pa, row_bytes, fb_stride, row_bytes, total_bytes);
        }
    }

    mb->aux_tris_drawn = tris_done;
}
