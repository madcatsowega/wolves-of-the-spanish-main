#ifndef CORSAIR_AUX_BRIDGE_H
#define CORSAIR_AUX_BRIDGE_H

#include <stdint.h>
#include <stdbool.h>
#include "../aux/corsair_aux_proto.h"

/* Triple-buffered FB + Double-buffered DL DMA arena (1,308 KB total, 4 KB aligned) */
#define AUX_FB_SLOTS        3
#define AUX_DL_SLOTS        2
#define DMA_FB_STRIDE_SIZE  0x26000U /* 155,648 B: 320x240 RGB565 (stride 640B) */
#define DMA_TRIS_SLOT_SIZE  0x60000U /* 393,216 B: 3072 x 128B CorsairTri */
#define DMA_BIDX_SLOT_SIZE  0x08000U /*  32,768 B: 15 x 1024 x uint16_t */

#define DMA_OFF_FB_SLOT(s)       ((uint32_t)(s) * DMA_FB_STRIDE_SIZE)
#define DMA_OFF_TRIS_SLOT(s)     (0x072000U + (uint32_t)(s) * DMA_TRIS_SLOT_SIZE)
#define DMA_OFF_BAND_IDX_SLOT(s) (0x132000U + (uint32_t)(s) * DMA_BIDX_SLOT_SIZE)
#define DMA_OFF_WTEX             0x142000U /*   4,096 B: 64x64 packed ripple+lacy-foam tex */
#define DMA_OFF_AUDIO_PCM        0x143000U /*   8,192 B: 2 x 1024 stereo int16 PCM */
#define DMA_OFF_SONG             0x145000U /*   4,096 B: Packed 24-voice symphonic song staging */
#define DMA_OFF_WAVES            0x146000U /*   4,096 B: 6-bank 16-bit studio wavetable staging */
#define DMA_TOTAL_BYTES          0x147000U /* 1,308 KB total */

#define DMA_OFF_FB               DMA_OFF_FB_SLOT(0)
#define DMA_OFF_TRIS             DMA_OFF_TRIS_SLOT(0)
#define DMA_OFF_BAND_IDX         DMA_OFF_BAND_IDX_SLOT(0)

#define CORSAIR_DL_CAP      3072U

typedef struct {
    bool      hw_active;
    bool      audio_active;
    int       cur_fb_slot;
    int       cur_dl_slot;
    uint16_t *fb_virt_slot[AUX_FB_SLOTS];
    uint32_t  fb_phys_slot[AUX_FB_SLOTS];
    CorsairTri *tris_virt_slot[AUX_DL_SLOTS];
    uint32_t  tris_phys_slot[AUX_DL_SLOTS];
    uint16_t *band_idx_virt_slot[AUX_DL_SLOTS];
    uint32_t  band_idx_phys_slot[AUX_DL_SLOTS];
    uint16_t *fb_virt;
    uint32_t  fb_phys;
    CorsairTri *tris_virt;
    uint32_t  tris_phys;
    uint16_t *band_idx_virt; /* [CORSAIR_MAX_BANDS][CORSAIR_MAX_BAND_TRIS] */
    uint32_t  band_idx_phys;
    int       split_band;    /* Dynamic auto-balanced split band (Core 0: [0..split), AUX: [split..N)) */
    float     last_aux_wait_ms;
    float     last_core0_rast_ms;
    uint32_t  last_aux_tris;
} AuxBridge;

extern AuxBridge g_aux_bridge;

bool aux_bridge_init(const uint8_t *water_tex_4k);
void aux_bridge_shutdown(void);

/* Select active FB slot [0..2] & DL slot [0..1] for Core 0 writing & next AUX kick */
void aux_bridge_select_slot(int fb_slot, int dl_slot);

/* Flush Core 0's rasterized top rows [0 .. core0_rows_end) of fb_slot to physical DDR2 */
void aux_bridge_flush_core0_rows(int fb_slot, int fb_stride_bytes, int core0_rows_end);

/* Sync active DL + sky rows & kick AUX on bands [band_start .. band_end) asynchronously */
bool aux_bridge_kick_gfx(int render_w, int render_h, int fb_stride_bytes,
                         int band_start, int band_end, int sky_bottom_y,
                         uint16_t water_deep_565, uint32_t spec_rgb, uint32_t foam_rgb,
                         const uint32_t *band_counts, uint32_t tri_count);

/* Wait for in-flight async AUX GFX job and record last_aux_wait_ms / last_aux_tris */
void aux_bridge_wait_gfx(void);

/* Flush Core 0's top bands to DDR2 and wait for AUX's bottom bands to complete (sync path) */
void aux_bridge_finish_gfx(int fb_stride_bytes, int core0_rows_end);

/* Ensure AUX is 100% idle before sleeping/flipping or exiting */
void aux_bridge_wait_idle(void);

/* Invalidate Core 0 L1 D-cache for FB rows written by AUX (used by --selftest) */
void aux_bridge_sync_fb_from_device(int start_y, int end_y, int fb_stride_bytes);

/* Audio & 8-ch Maritime Music Synth controls (22.05 kHz stereo powered by 330 MHz AUX) */
void aux_audio_start(void);
void aux_audio_stop(void);
void aux_audio_set_env(float wave_amp, float wind_knots, float rain_amount);
void aux_audio_trigger(uint32_t sfx_mask, int pan_signed128);
void aux_music_load_song(const uint8_t *song_buf, uint32_t song_bytes);
void aux_music_set_volume(int vol_0_255);

#endif /* CORSAIR_AUX_BRIDGE_H */
