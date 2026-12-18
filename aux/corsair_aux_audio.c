/*
 * Bare-metal JZ4760B 330 MHz AUX Core Stereo Maritime Audio Synthesizer (22.05 kHz S16_LE)
 * - Pure 32-bit integer synthesis (zero FPU, zero divisions, < 0.4 ms per 1024-frame buffer!)
 * - Rolling stereo ocean swells, howling rigging wind, driving rain, booming broadside cannons,
 *   splintering oak hulls, towering splashes, and distant hurricane thunderclaps.
 */
#include <stdint.h>
#include "corsair_aux_proto.h"
#include "corsair_aux_dma.h"
#include "corsair_aux_synth.h"

static CorsairSynth g_synth;
static uint32_t g_rng = 0x13579BDFU;

static void copy_u32(uint32_t *dst, const uint32_t *src, uint32_t bytes) {
    uint32_t words = bytes >> 2;
    for (uint32_t i = 0; i < words; i++) dst[i] = src[i];
}

void aux_load_waves(struct corsair_aux_mailbox *mb) {
    /* Pull 4 KB studio Fourier wavetables from DDR2 -> TCSM1 scratch -> TCSM0 (16 KB symphonic arena!) */
    gp1_copy_linear(mb->waves_phys, CORSAIR_AUDIO_PA, CORSAIR_WAVES_BYTES);
    copy_u32((uint32_t *)CORSAIR_TCSM0_WAVES_VA, (const uint32_t *)CORSAIR_AUDIO_VA, CORSAIR_WAVES_BYTES);
    synth_init_mem(&g_synth, CORSAIR_TCSM0_WAVES_VA, CORSAIR_TCSM0_REVERB_VA);
}

void aux_load_song(struct corsair_aux_mailbox *mb) {
    uint32_t nb = mb->song_bytes;
    if (nb == 0U || nb > CORSAIR_SONG_MAX_BYTES) {
        g_synth.playing = 0U;
        return;
    }
    nb = (nb + 15U) & ~15U;
    if (nb > CORSAIR_SONG_MAX_BYTES) nb = CORSAIR_SONG_MAX_BYTES;
    gp1_copy_linear(mb->song_phys, CORSAIR_AUDIO_PA, nb);
    copy_u32((uint32_t *)CORSAIR_TCSM0_SONG_VA, (const uint32_t *)CORSAIR_AUDIO_VA, nb);
    synth_reset_song(&g_synth, CORSAIR_TCSM0_SONG_VA);
}

/* Ocean surf dual-channel low-pass filter states + swell LFO phase */
static int32_t g_surf_l1 = 0, g_surf_l2 = 0;
static int32_t g_surf_r1 = 0, g_surf_r2 = 0;
static uint32_t g_swell_phase = 0;

/* Howling wind resonator */
static int32_t g_wind_lp = 0;
static int32_t g_wind_bp = 0;
static uint32_t g_wind_phase = 0;

/* Rain high-pass state */
static int32_t g_rain_prev = 0;

/* One-shot maritime SFX envelopes */
static int32_t g_cannon_env = 0;
static int32_t g_cannon_lp = 0;
static int32_t g_cannon_pan = 0;

static int32_t g_splinter_env = 0;
static int32_t g_splinter_pan = 0;

static int32_t g_splash_env = 0;
static int32_t g_splash_lp = 0;

static int32_t g_thunder_env = 0;
static int32_t g_thunder_lp1 = 0, g_thunder_lp2 = 0;

static inline int32_t next_noise15(void) {
    g_rng = g_rng * 1664525U + 1013904223U;
    return (int32_t)((g_rng >> 17) & 0x7FFFU) - 16384; /* -16384 .. +16383 */
}

/* Fast triangle LFO [0..255] from 32-bit phase */
static inline int32_t tri_lfo8(uint32_t ph) {
    uint32_t x = (ph >> 23) & 511U;
    return (x < 256U) ? (int32_t)x : (int32_t)(511U - x);
}

void aux_process_audio(struct corsair_aux_mailbox *mb) {
    uint32_t frames = mb->audio_frames;
    if (frames == 0U) return;
    if (frames > 1024U) frames = 1024U;

    uint32_t sfx = mb->audio_sfx_mask;
    if (sfx) {
        mb->audio_sfx_mask = 0U;
        int32_t pan = mb->audio_sfx_pan; /* -128..+127 */
        if (sfx & CORSAIR_SFX_CANNON) {
            g_cannon_env = 32000;
            g_cannon_pan = pan;
        }
        if (sfx & CORSAIR_SFX_SPLINTER) {
            g_splinter_env = 26000;
            g_splinter_pan = pan;
        }
        if (sfx & CORSAIR_SFX_SPLASH) {
            g_splash_env = 22000;
        }
        if (sfx & CORSAIR_SFX_THUNDER) {
            g_thunder_env = 30000;
        }
    }

    int32_t wave_gain  = (int32_t)(mb->audio_wave_q8 & 0xFFU);
    int32_t wind_gain  = (int32_t)(mb->audio_wind_q8 & 0xFFU);
    int32_t rain_gain  = (int32_t)(mb->audio_rain_q8 & 0xFFU);
    int32_t music_vol  = (int32_t)(mb->music_vol_q8  & 0xFFU);

    int16_t *out = CORSAIR_AUDIO_VA;

    for (uint32_t i = 0; i < frames; i++) {
        int32_t nL = next_noise15();
        int32_t nR = next_noise15();

        /* 1. Rolling Stereo Ocean Swell & Surf (deep 2-pole brownian sea wash) */
        g_swell_phase += 31500U; /* ~6 second ocean breathing cycle at 22050 Hz */
        int32_t swell_l = 96 + ((tri_lfo8(g_swell_phase) * 150) >> 8);
        int32_t swell_r = 96 + ((tri_lfo8(g_swell_phase + 0x58000000U) * 150) >> 8);

        g_surf_l1 += (nL - g_surf_l1) >> 4;
        g_surf_l2 += (g_surf_l1 - g_surf_l2) >> 5;
        g_surf_r1 += (nR - g_surf_r1) >> 4;
        g_surf_r2 += (g_surf_r1 - g_surf_r2) >> 5;

        int32_t mixL = (((g_surf_l2 * swell_l) >> 8) * wave_gain) >> 7;
        int32_t mixR = (((g_surf_r2 * swell_r) >> 8) * wave_gain) >> 7;

        /* 2. Howling Rigging Wind (sweeping resonant whistle in squalls/hurricanes) */
        if (wind_gain > 32) {
            g_wind_phase += 19000U;
            int32_t pitch_mod = 4 + (tri_lfo8(g_wind_phase) >> 5); /* 4..11 */
            int32_t wn = (nL + nR) >> 2;
            g_wind_lp += (wn - g_wind_lp) >> 3;
            g_wind_bp += ((g_wind_lp - g_wind_bp) * pitch_mod) >> 6;
            int32_t w_sig = ((g_wind_lp - g_wind_bp) * (wind_gain - 32)) >> 9;
            mixL += w_sig;
            mixR += w_sig;
        }

        /* 3. Driving Storm Rain (soft stereo high-frequency shimmer) */
        if (rain_gain > 8) {
            int32_t hp = nL - g_rain_prev;
            g_rain_prev = nL;
            int32_t rL = (hp * rain_gain) >> 10;
            int32_t rR = ((nR - g_rain_prev) * rain_gain) >> 10;
            mixL += rL;
            mixR += rR;
        }

        /* 4. Booming Broadside Cannon Blast (sub-bass thump + black-powder crackle) */
        if (g_cannon_env > 16) {
            int32_t raw = nL;
            g_cannon_lp += (raw - g_cannon_lp) >> 4;
            int32_t boom = ((g_cannon_lp * 3 + (raw >> 2)) * g_cannon_env) >> 14;
            int32_t pL = 128 - g_cannon_pan;
            int32_t pR = 128 + g_cannon_pan;
            mixL += (boom * pL) >> 7;
            mixR += (boom * pR) >> 7;
            /* Fast crack + long rumbling decay */
            g_cannon_env -= (g_cannon_env >> 11) + 2;
        }

        /* 5. Shattering Oak Voxel Splinters (sharp crisp crack!) */
        if (g_splinter_env > 16) {
            int32_t crack = (nR * g_splinter_env) >> 15;
            int32_t pL = 128 - g_splinter_pan;
            int32_t pR = 128 + g_splinter_pan;
            mixL += (crack * pL) >> 7;
            mixR += (crack * pR) >> 7;
            g_splinter_env -= (g_splinter_env >> 9) + 4;
        }

        /* 6. Water Plume Splash */
        if (g_splash_env > 16) {
            g_splash_lp += (nL - g_splash_lp) >> 2;
            int32_t sp = (g_splash_lp * g_splash_env) >> 15;
            mixL += sp;
            mixR += sp;
            g_splash_env -= (g_splash_env >> 11) + 2;
        }

        /* 7. Hurricane Rolling Thunderclap */
        if (g_thunder_env > 16) {
            g_thunder_lp1 += (nL - g_thunder_lp1) >> 5;
            g_thunder_lp2 += (g_thunder_lp1 - g_thunder_lp2) >> 5;
            int32_t th = (g_thunder_lp2 * g_thunder_env) >> 13;
            mixL += th;
            mixR += th;
            g_thunder_env -= (g_thunder_env >> 13) + 1;
        }

        /* 8. 16-Voice Symphonic Maritime Music Synthesizer + Stereo Concert-Hall Reverb! */
        synth_step_sample(&g_synth, music_vol, &mixL, &mixR);

        /* Warm analog soft-saturation master clipper -> S16_LE */
        out[i * 2U]      = (int16_t)synth_soft_clip(mixL);
        out[i * 2U + 1U] = (int16_t)synth_soft_clip(mixR);
    }

    /* Push stereo PCM directly to physical DDR2 via DMAGP1 */
    gp1_copy_linear(CORSAIR_AUDIO_PA, mb->audio_out_phys, frames * 4U);
}
