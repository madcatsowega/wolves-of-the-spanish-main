#ifndef CORSAIR_AUX_PROTO_H
#define CORSAIR_AUX_PROTO_H

#include <stdint.h>

/* JZ4760B verified AHB1 addresses */
#define CORSAIR_AUX_SRAM_ADDR   0x132D0000U
#define CORSAIR_AUX_TCSM0_PA    0x132B0000U
#define CORSAIR_AUX_TCSM1_PA    0x132C0000U
#define CORSAIR_AUX_TCSM1_VA    0xF4000000U

#define CORSAIR_AUX_MAGIC       0x434F5237U /* "COR7" (24-Voice 16-Inst Studio Synth + Band Raster) */

/* Commands sent via SRAM mailbox */
#define CORSAIR_CMD_NONE        0U
#define CORSAIR_CMD_LOAD_WTEX   1U /* Pull 4 KB packed ripple+foam tex into 1-cycle TCSM1 */
#define CORSAIR_CMD_GFX_BANDS   2U /* Rasterize bands [band_start .. band_end) into DMA FB */
#define CORSAIR_CMD_AUDIO       3U /* Mix 1024 stereo 22.05 kHz SFX + 16-Voice Symphonic Synth */
#define CORSAIR_CMD_LOAD_SONG   4U /* Pull up to 4 KB packed symphonic song into TCSM0 */
#define CORSAIR_CMD_LOAD_WAVES  5U /* Pull 4 KB 6-bank 16-bit studio wavetables into TCSM0 */
#define CORSAIR_CMD_HALT        9U

/* Triangle modes */
#define CORSAIR_TRI_GOURAUD     0U
#define CORSAIR_TRI_WATER       1U
#define CORSAIR_TRI_ALPHA       2U
#define CORSAIR_TRI_ADD         3U

#define CORSAIR_MAX_W           320U
#define CORSAIR_MAX_H           240U
#define CORSAIR_BAND_H          16U
#define CORSAIR_STRIP_H         4U
#define CORSAIR_MAX_BANDS       15U  /* 240 / 16 */
#define CORSAIR_MAX_TRIS        3072U
#define CORSAIR_MAX_BAND_TRIS   1024U /* Doubled: zero band-overflow hull holes! */

/*
 * 32 KB 1-cycle TCSM1 Arena Layout (0xF4000000 .. 0xF4007FFF):
 *   0x0000 .. 0x42FF (17,152 B): Firmware .text/.rodata/.data/.bss + >2 KB stack headroom!
 *   0x4300 .. 0x52FF ( 4,096 B): water_tex_packed[64*64] (hi4=ripple, lo4=lacy foam!)
 *   0x5300 .. 0x5CFF ( 2,560 B): strip_color[4][320] RGB565
 *   0x5D00 .. 0x66FF ( 2,560 B): strip_z16[4][320]   Z16 (ZERO DDR2 Z traffic!)
 *   0x6700 .. 0x6EFF ( 2,048 B): band_idx[1024]      uint16_t triangle list for current band
 *   0x6F00 .. 0x7EFF ( 4,096 B): tri_buf[32]         32 x 128B triangle DMA scratch
 *   0x7FC0 .. 0x7FFF (    64 B): DMAGP1 16-byte descriptor node
 */
#define CORSAIR_WTEX_OFF        0x4300U
#define CORSAIR_COLOR_OFF       0x5300U
#define CORSAIR_Z16_OFF         0x5D00U
#define CORSAIR_BIDX_OFF        0x6700U
#define CORSAIR_TRICACHE_OFF    0x6F00U
#define CORSAIR_AUDIO_OFF       0x5300U /* Reuses color+z16 scratch during CMD_AUDIO (4096 B) */
#define CORSAIR_DESC_OFF        0x7FC0U

/*
 * 16 KB TCSM0 Symphonic Synth Arena (0x132B0000 .. 0x132B3FFF):
 *   0x0000 .. 0x1FFF (8,192 B): True 4-Comb + 2-Allpass Stereo Concert-Hall Reverb ring
 *   0x2000 .. 0x2FFF (4,096 B): 6 x 256-sample 16-bit Multi-Harmonic Studio Wavetables
 *   0x3000 .. 0x3FFF (4,096 B): Active Symphonic Song (16 B header + up to 1,020 events!)
 */
#define CORSAIR_TCSM0_REVERB_VA ((int16_t *)(CORSAIR_AUX_TCSM0_PA + 0x0000U))
#define CORSAIR_TCSM0_WAVES_VA  ((int16_t *)(CORSAIR_AUX_TCSM0_PA + 0x2000U))
#define CORSAIR_TCSM0_SONG_VA   ((uint8_t *)(CORSAIR_AUX_TCSM0_PA + 0x3000U))
#define CORSAIR_SONG_MAX_BYTES  4096U
#define CORSAIR_WAVES_BYTES     4096U

#define CORSAIR_WTEX_VA         ((uint8_t *)(CORSAIR_AUX_TCSM1_VA + CORSAIR_WTEX_OFF))
#define CORSAIR_WTEX_PA         (CORSAIR_AUX_TCSM1_PA + CORSAIR_WTEX_OFF)
#define CORSAIR_COLOR_VA        ((uint16_t *)(CORSAIR_AUX_TCSM1_VA + CORSAIR_COLOR_OFF))
#define CORSAIR_COLOR_PA        (CORSAIR_AUX_TCSM1_PA + CORSAIR_COLOR_OFF)
#define CORSAIR_Z16_VA          ((uint16_t *)(CORSAIR_AUX_TCSM1_VA + CORSAIR_Z16_OFF))
#define CORSAIR_BIDX_VA         ((uint16_t *)(CORSAIR_AUX_TCSM1_VA + CORSAIR_BIDX_OFF))
#define CORSAIR_BIDX_PA         (CORSAIR_AUX_TCSM1_PA + CORSAIR_BIDX_OFF)
#define CORSAIR_TRICACHE_VA     ((CorsairTri *)(CORSAIR_AUX_TCSM1_VA + CORSAIR_TRICACHE_OFF))
#define CORSAIR_TRICACHE_PA     (CORSAIR_AUX_TCSM1_PA + CORSAIR_TRICACHE_OFF)
#define CORSAIR_AUDIO_VA        ((int16_t *)(CORSAIR_AUX_TCSM1_VA + CORSAIR_AUDIO_OFF))
#define CORSAIR_AUDIO_PA        (CORSAIR_AUX_TCSM1_PA + CORSAIR_AUDIO_OFF)
#define CORSAIR_DESC_VA         ((volatile uint32_t *)(CORSAIR_AUX_TCSM1_VA + CORSAIR_DESC_OFF))
#define CORSAIR_DESC_PA         (CORSAIR_AUX_TCSM1_PA + CORSAIR_DESC_OFF)

/* 24-Voice 16-Instrument Studio Maritime Synth Patches ("S7" auto-allocated w/ built-in duration!) */
#define CORSAIR_INST_FIDDLE      0U  /* Solo Bowed Violin / Irish Fiddle (vibrato + SVF) */
#define CORSAIR_INST_STRINGS     1U  /* Lush 3-Oscillator Detuned Symphonic String Section */
#define CORSAIR_INST_LUTE        2U  /* Warm Nylon Spanish / Flamenco Guitar & Baroque Lute */
#define CORSAIR_INST_HARPSICHORD 3U  /* Baroque 8'+4' Coupled Harpsichord */
#define CORSAIR_INST_WHISTLE     4U  /* Breathy Irish Tin Whistle / Wooden Alto Flute */
#define CORSAIR_INST_CONCERTINA  5U  /* Dual-Reed Sea-Shanty Accordion / Concertina */
#define CORSAIR_INST_BRASS       6U  /* Heroic French Horn & War Brass w/ Dynamic SVF Swell */
#define CORSAIR_INST_CELLO_BASS  7U  /* Deep Bowed Cello + Sub-Octave Contrabass */
#define CORSAIR_INST_HARP        8U  /* Shimmering Concert Celtic Harp */
#define CORSAIR_INST_MANDOLIN    9U  /* Crisp Bright Plucked Renaissance Mandolin */
#define CORSAIR_INST_PIZZICATO   10U /* Tight Woody Orchestral Pizzicato Strings */
#define CORSAIR_INST_MARIMBA     11U /* Resonant Wooden Tropical Marimba (1x + 4x mallet ping) */
#define CORSAIR_INST_TUBA        12U /* Towering Low Orchestral Trombone / Tuba */
#define CORSAIR_INST_TREMOLO     13U /* Brooding 10 Hz Rapid-Bowed Tremolo Strings */
#define CORSAIR_INST_BELL        14U /* Deep Bronze Ship's Bell / Cathedral Chime */
#define CORSAIR_INST_PERC        15U /* 9-Piece Studio Percussion (Timp/Snr/Bodh/Tamb/Cast/Cajon/Crsh/Anvil/Bell) */

#define CORSAIR_SONG_MAGIC       0x5337U /* "S7" (24-voice auto-allocated duration-packed!) */
#define CORSAIR_SONG_MAX_EVENTS  1020U

typedef struct {
    uint16_t magic;            /* CORSAIR_SONG_MAGIC */
    uint16_t num_events;       /* <= CORSAIR_SONG_MAX_EVENTS (1020 full-duration notes!) */
    uint16_t samples_per_tick; /* 22050 Hz samples per tick */
    uint16_t loop_tick;        /* Tick count to loop seamlessly */
    uint8_t  reverb_mix;       /* 0..170 Concert-hall stereo Schroeder reverb wet */
    uint8_t  master_gain;      /* 0..255 song gain */
    uint8_t  pad[6];
} CorsairSongHeader;

typedef struct {
    uint8_t delta_tick;        /* Ticks since previous note (0 = simultaneous chord/layer!) */
    uint8_t inst_vel;          /* [7:4]=inst(0..15), [3:0]=vel(1..15) */
    uint8_t note;              /* MIDI 24..95 (PERC: 36=timp,38=snr,40=bodh,42=tamb,44=cast,46=cajon,49=crsh,52=anvil,54=bell) */
    uint8_t pan_dur;           /* [7:5]=pan3(0=L..4=C..7=R), [4:0]=dur_code(0=oneshot,1..24=ticks,25..31=28..64t) */
} CorsairSongEvent;

/* Water param flags */
#define CORSAIR_WATER_HAS_SPEC  (1U << 0)
#define CORSAIR_WATER_HAS_FOAM  (1U << 1)

/* Pre-stepped pure-integer screen-space triangle (EXACTLY 128 bytes = 8 x 16B DMAGP1 burst!) */
typedef struct __attribute__((aligned(16))) {
    int16_t  y0, y1, y2;          /* Sorted scanline Y range [y0, y2), split at y1 */
    uint8_t  kind;                /* CORSAIR_TRI_* */
    uint8_t  param;               /* alpha256 (ALPHA/ADD) or CORSAIR_WATER_HAS_* bitmask */

    int32_t  xa0, xb0, xb1;       /* 16.16 X at start of long edge (y0), top short (y0), bot short (y1) */
    int32_t  z0, r0, g0, b0;      /* Z (16.14), R/G/B (16.16) at y0 on long edge */

    int32_t  dx_a, dz_a, dr_a, dg_a, db_a; /* Per-scanline increments along long edge */
    int32_t  dx_b0, dx_b1;        /* Per-scanline X increments along top/bottom short edges */
    int32_t  dz_dx, dr_dx, dg_dx, db_dx;   /* Constant horizontal plane gradients */

    /* Water texture, specular glitter & lacy cellular foam fields (fills exact 128 B!) */
    int32_t  u0, v0, s0;          /* 16.16 U, V (pre-scrolled), Spec at y0 on long edge */
    int32_t  du_a, dv_a, ds_a;    /* Per-scanline increments along long edge */
    int32_t  du_dx, dv_dx, ds_dx; /* Constant horizontal gradients */
    int32_t  f0, df_a, df_dx;     /* 16.16 lacy foam mask [0..255] along edge & across span */
} CorsairTri;

/* Audio SFX triggers */
#define CORSAIR_SFX_CANNON      (1U << 0)
#define CORSAIR_SFX_SPLINTER    (1U << 1)
#define CORSAIR_SFX_SPLASH      (1U << 2)
#define CORSAIR_SFX_THUNDER     (1U << 3)
#define CORSAIR_SFX_CREAK       (1U << 4)

struct corsair_aux_mailbox {
    volatile uint32_t magic;
    volatile uint32_t status;
    volatile uint32_t seq;
    volatile uint32_t done_seq;
    volatile uint32_t cmd;

    /* GFX band job params */
    volatile uint32_t fb_phys;
    volatile uint32_t fb_stride_bytes;
    volatile uint32_t tri_dl_phys;
    volatile uint32_t band_idx_phys;
    volatile uint32_t wtex_phys;
    volatile uint32_t render_w;
    volatile uint32_t render_h;
    volatile uint32_t band_start;
    volatile uint32_t band_end;
    volatile uint32_t sky_bottom_y;
    volatile uint32_t water_deep_565;
    volatile uint32_t spec_rgb;         /* 0x00RRGGBB water specular color */
    volatile uint32_t foam_rgb;         /* 0x00RRGGBB lacy seafoam color */
    volatile uint32_t band_counts[CORSAIR_MAX_BANDS];

    /* Audio & Music Synth job params */
    volatile uint32_t audio_out_phys;
    volatile uint32_t audio_frames;
    volatile uint32_t audio_wind_q8;
    volatile uint32_t audio_wave_q8;
    volatile uint32_t audio_rain_q8;
    volatile uint32_t audio_sfx_mask;
    volatile int32_t  audio_sfx_pan;
    volatile uint32_t song_phys;        /* Physical DDR2 addr of packed CorsairSongHeader + events */
    volatile uint32_t song_bytes;       /* <= 4096 B */
    volatile uint32_t waves_phys;       /* Physical DDR2 addr of 4 KB 6-bank studio wavetables */
    volatile uint32_t music_vol_q8;     /* 0 = muted, 255 = full music volume */

    /* Telemetry counters */
    volatile uint32_t aux_tris_drawn;
    volatile uint32_t aux_gfx_jobs;
    volatile uint32_t aux_aud_jobs;
};

#endif /* CORSAIR_AUX_PROTO_H */
