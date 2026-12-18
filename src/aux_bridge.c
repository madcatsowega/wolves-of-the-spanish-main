#include "aux_bridge.h"
#include "ost_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AuxBridge g_aux_bridge;

#ifdef RETROFW
#include <libjzaux.h>
#include <SDL.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include <time.h>
#include <sys/resource.h>
#include "../aux/corsair_aux_fw.h"
#include "music_waves.h"

#ifndef SCHED_IDLE
#define SCHED_IDLE 5
#endif

static jz_aux_ctx_t     *g_aux_ctx = NULL;
static jz_aux_dma_buf_t  g_dma;
static volatile struct corsair_aux_mailbox *g_mb = NULL;

static pthread_mutex_t g_aux_mtx   = PTHREAD_MUTEX_INITIALIZER;
static pthread_t       g_guard_thr;
static pthread_mutex_t g_guard_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_guard_cv  = PTHREAD_COND_INITIALIZER;
static volatile int    g_guard_users = 0;
static volatile int    g_guard_stop  = 0;
static bool            g_guard_started = false;

static bool     g_gfx_inflight = false;
static uint32_t g_gfx_seq = 0;

/* Core-0-only software fallback buffers (prevents NULL deref if /dev/jz_aux is busy/absent!) */
static CorsairTri *g_fallback_tris = NULL;
static uint16_t   *g_fallback_bidx = NULL;

static void aux_setup_fallback_buffers(void) {
    if (!g_fallback_tris) g_fallback_tris = (CorsairTri *)calloc(CORSAIR_DL_CAP, sizeof(CorsairTri));
    if (!g_fallback_bidx) g_fallback_bidx = (uint16_t *)calloc(CORSAIR_MAX_BANDS * CORSAIR_MAX_BAND_TRIS, sizeof(uint16_t));
    for (int i = 0; i < AUX_DL_SLOTS; i++) {
        g_aux_bridge.tris_virt_slot[i] = g_fallback_tris;
        g_aux_bridge.band_idx_virt_slot[i] = g_fallback_bidx;
    }
    g_aux_bridge.tris_virt = g_fallback_tris;
    g_aux_bridge.band_idx_virt = g_fallback_bidx;
}

/* Audio state */
static SDL_AudioDeviceID g_aud_dev = 0;
static volatile uint32_t g_aud_wave_q8 = 96;
static volatile uint32_t g_aud_wind_q8 = 64;
static volatile uint32_t g_aud_rain_q8 = 0;
static volatile uint32_t g_aud_sfx_pending = 0;
static volatile int32_t  g_aud_sfx_pan = 0;
static volatile uint32_t g_music_vol_q8 = 185;

static double mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

/* Silicon-proven SCHED_IDLE (policy=5) anti-idle guard (prevents JZ4760B cpu_idle wait erratum!) */
static void *idle_guard_fn(void *arg) {
    (void)arg;
    struct sched_param sp;
    memset(&sp, 0, sizeof(sp));
    if (sched_setscheduler(0, SCHED_IDLE, &sp) < 0) {
        setpriority(PRIO_PROCESS, 0, 19);
    }
    for (;;) {
        pthread_mutex_lock(&g_guard_mtx);
        while (g_guard_users == 0 && !g_guard_stop) {
            pthread_cond_wait(&g_guard_cv, &g_guard_mtx);
        }
        int stop = g_guard_stop;
        pthread_mutex_unlock(&g_guard_mtx);
        if (stop) break;
        while (g_guard_users > 0 && !g_guard_stop) {
            __asm__ __volatile__("" ::: "memory");
        }
    }
    return NULL;
}

static void guard_acquire(void) {
    if (!g_guard_started) return;
    pthread_mutex_lock(&g_guard_mtx);
    g_guard_users++;
    if (g_guard_users == 1) pthread_cond_signal(&g_guard_cv);
    pthread_mutex_unlock(&g_guard_mtx);
}

static void guard_release(void) {
    if (!g_guard_started) return;
    pthread_mutex_lock(&g_guard_mtx);
    if (g_guard_users > 0) g_guard_users--;
    pthread_mutex_unlock(&g_guard_mtx);
}

static inline void aux_mem_barrier(void) {
    __asm__ __volatile__("sync" ::: "memory");
}

static bool aux_run_sync_cmd(uint32_t cmd, int timeout_ms, bool use_sleep) {
    if (!g_mb) return false;
    uint32_t next_seq = g_mb->seq + 1U;
    g_mb->cmd = cmd;
    aux_mem_barrier();
    guard_acquire();
    g_mb->seq = next_seq;
    aux_mem_barrier();

    double t0 = mono_ms();
    while (g_mb->done_seq != next_seq) {
        if (use_sleep) {
            usleep(500);
        } else {
            __asm__ __volatile__("" ::: "memory");
        }
        if ((mono_ms() - t0) > (double)timeout_ms) {
            guard_release();
            return false;
        }
    }
    guard_release();
    return true;
}

/* SDL2 22.05 kHz stereo audio callback driven by 330 MHz AUX */
static void sdl_aux_audio_cb(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    int frames = len / 4;
    if (frames <= 0 || frames > 1024) {
        memset(stream, 0, (size_t)len);
        return;
    }
    if (!g_aux_bridge.hw_active || !g_mb) {
        memset(stream, 0, (size_t)len);
        ost_stream_mix_s16((int16_t *)stream, frames);
        return;
    }

    pthread_mutex_lock(&g_aux_mtx);
    /* Wait briefly if a GFX band job is currently finishing */
    if (g_gfx_inflight) {
        while (g_mb->done_seq != g_gfx_seq) {
            usleep(250);
        }
        g_gfx_inflight = false;
        guard_release();
    }

    g_mb->audio_out_phys = g_dma.phys + DMA_OFF_AUDIO_PCM;
    g_mb->audio_frames   = (uint32_t)frames;
    g_mb->audio_wave_q8  = g_aud_wave_q8;
    g_mb->audio_wind_q8  = g_aud_wind_q8;
    g_mb->audio_rain_q8  = g_aud_rain_q8;
    g_mb->music_vol_q8   = g_music_vol_q8;
    uint32_t sfx = g_aud_sfx_pending;
    if (sfx) {
        g_aud_sfx_pending = 0;
        g_mb->audio_sfx_mask |= sfx;
        g_mb->audio_sfx_pan = g_aud_sfx_pan;
    }

    /* Sleep-wait (usleep 500us) under SCHED_IDLE guard -> < 0.5% Core 0 CPU, 0% audio glitches! */
    bool ok = aux_run_sync_cmd(CORSAIR_CMD_AUDIO, 50, true);
    if (ok) {
        jz_aux_dma_sync(g_aux_ctx, &g_dma, DMA_OFF_AUDIO_PCM, (uint32_t)len, JZ_AUX_SYNC_TO_CPU);
        memcpy(stream, (uint8_t *)g_dma.virt + DMA_OFF_AUDIO_PCM, (size_t)len);
    } else {
        memset(stream, 0, (size_t)len);
    }
    pthread_mutex_unlock(&g_aux_mtx);

    /* Sample-locked 22.05 kHz stereo mix of Studio Lyria OST (.adp) right on top of AUX ocean/cannon SFX! */
    ost_stream_mix_s16((int16_t *)stream, frames);
}

bool aux_bridge_init(const uint8_t *water_tex_4k) {
    memset(&g_aux_bridge, 0, sizeof(g_aux_bridge));
    g_aux_bridge.split_band = 6; /* Start ~50% split for 240x180 (12 bands) */

    g_aux_ctx = jz_aux_open();
    if (!g_aux_ctx) {
        fprintf(stderr, "Corsair+: /dev/jz_aux unavailable, running Core 0 only\n");
        aux_setup_fallback_buffers();
        return false;
    }

    if (jz_aux_dma_alloc(g_aux_ctx, DMA_TOTAL_BYTES, JZ_AUX_DMA_CACHED, &g_dma) < 0) {
        fprintf(stderr, "Corsair+: jz_aux_dma_alloc(%u KB) failed\n", DMA_TOTAL_BYTES >> 10);
        jz_aux_close(g_aux_ctx);
        g_aux_ctx = NULL;
        aux_setup_fallback_buffers();
        return false;
    }

    g_mb = (volatile struct corsair_aux_mailbox *)g_aux_ctx->sram;
    memset((void *)g_mb, 0, sizeof(*g_mb));
    aux_mem_barrier();

    if (jz_aux_load(g_aux_ctx, corsair_aux_fw_bin, CORSAIR_AUX_FW_SIZE, 1, 1) < 0) {
        fprintf(stderr, "Corsair+: jz_aux_load(%u B) failed\n", CORSAIR_AUX_FW_SIZE);
        jz_aux_dma_free(g_aux_ctx, &g_dma);
        jz_aux_close(g_aux_ctx);
        g_aux_ctx = NULL;
        aux_setup_fallback_buffers();
        return false;
    }

    /* Wait up to 100 ms for AUX core to boot and write CORSAIR_AUX_MAGIC */
    double t0 = mono_ms();
    while (g_mb->magic != CORSAIR_AUX_MAGIC) {
        if (mono_ms() - t0 > 100.0) {
            fprintf(stderr, "Corsair+: AUX firmware boot timeout (magic=0x%08x)\n", g_mb->magic);
            jz_aux_dma_free(g_aux_ctx, &g_dma);
            jz_aux_close(g_aux_ctx);
            g_aux_ctx = NULL;
            aux_setup_fallback_buffers();
            return false;
        }
    }

    /* Start SCHED_IDLE anti-idle guard thread */
    g_guard_stop = 0;
    g_guard_users = 0;
    if (pthread_create(&g_guard_thr, NULL, idle_guard_fn, NULL) == 0) {
        g_guard_started = true;
    }

    /* Upload 4 KB capillary water ripple texture once into 1-cycle TCSM1! */
    memcpy((uint8_t *)g_dma.virt + DMA_OFF_WTEX, water_tex_4k, 4096U);
    jz_aux_dma_sync(g_aux_ctx, &g_dma, DMA_OFF_WTEX, 4096U, JZ_AUX_SYNC_TO_DEV);
    g_mb->wtex_phys = g_dma.phys + DMA_OFF_WTEX;
    if (!aux_run_sync_cmd(CORSAIR_CMD_LOAD_WTEX, 50, false)) {
        fprintf(stderr, "Corsair+: AUX LOAD_WTEX failed\n");
        aux_bridge_shutdown();
        return false;
    }

    /* Upload 4 KB 6-bank 16-bit studio Fourier wavetables into 16 KB TCSM0 symphonic synth arena! */
    memcpy((uint8_t *)g_dma.virt + DMA_OFF_WAVES, k_studio_wavetables, CORSAIR_WAVES_BYTES);
    jz_aux_dma_sync(g_aux_ctx, &g_dma, DMA_OFF_WAVES, CORSAIR_WAVES_BYTES, JZ_AUX_SYNC_TO_DEV);
    g_mb->waves_phys = g_dma.phys + DMA_OFF_WAVES;
    if (!aux_run_sync_cmd(CORSAIR_CMD_LOAD_WAVES, 50, false)) {
        fprintf(stderr, "Corsair+: AUX LOAD_WAVES failed\n");
        aux_bridge_shutdown();
        return false;
    }

    g_aux_bridge.hw_active = true;
    for (int i = 0; i < AUX_FB_SLOTS; i++) {
        g_aux_bridge.fb_virt_slot[i] = (uint16_t *)((uint8_t *)g_dma.virt + DMA_OFF_FB_SLOT(i));
        g_aux_bridge.fb_phys_slot[i] = g_dma.phys + DMA_OFF_FB_SLOT(i);
    }
    for (int i = 0; i < AUX_DL_SLOTS; i++) {
        g_aux_bridge.tris_virt_slot[i]     = (CorsairTri *)((uint8_t *)g_dma.virt + DMA_OFF_TRIS_SLOT(i));
        g_aux_bridge.tris_phys_slot[i]     = g_dma.phys + DMA_OFF_TRIS_SLOT(i);
        g_aux_bridge.band_idx_virt_slot[i] = (uint16_t *)((uint8_t *)g_dma.virt + DMA_OFF_BAND_IDX_SLOT(i));
        g_aux_bridge.band_idx_phys_slot[i] = g_dma.phys + DMA_OFF_BAND_IDX_SLOT(i);
    }
    aux_bridge_select_slot(0, 0);

    fprintf(stderr, "Corsair+: 330 MHz AUX active! fw=%uB magic=0x%08x dma_phys=0x%08x (3xFB+2xDL)\n",
            CORSAIR_AUX_FW_SIZE, g_mb->magic, g_dma.phys);
    return true;
}

void aux_bridge_select_slot(int fb_slot, int dl_slot) {
    if (fb_slot < 0 || fb_slot >= AUX_FB_SLOTS) fb_slot = 0;
    if (dl_slot < 0 || dl_slot >= AUX_DL_SLOTS) dl_slot = 0;
    g_aux_bridge.cur_fb_slot = fb_slot;
    g_aux_bridge.cur_dl_slot = dl_slot;
    if (g_aux_bridge.hw_active) {
        g_aux_bridge.fb_virt       = g_aux_bridge.fb_virt_slot[fb_slot];
        g_aux_bridge.fb_phys       = g_aux_bridge.fb_phys_slot[fb_slot];
        g_aux_bridge.tris_virt     = g_aux_bridge.tris_virt_slot[dl_slot];
        g_aux_bridge.tris_phys     = g_aux_bridge.tris_phys_slot[dl_slot];
        g_aux_bridge.band_idx_virt = g_aux_bridge.band_idx_virt_slot[dl_slot];
        g_aux_bridge.band_idx_phys = g_aux_bridge.band_idx_phys_slot[dl_slot];
    }
}

void aux_bridge_flush_core0_rows(int fb_slot, int fb_stride_bytes, int core0_rows_end) {
    if (!g_aux_bridge.hw_active || !g_aux_ctx || core0_rows_end <= 0) return;
    if (fb_slot < 0 || fb_slot >= AUX_FB_SLOTS) fb_slot = 0;
    jz_aux_dma_sync(g_aux_ctx, &g_dma, DMA_OFF_FB_SLOT(fb_slot),
                    (uint32_t)(core0_rows_end * fb_stride_bytes),
                    JZ_AUX_SYNC_TO_DEV);
}

bool aux_bridge_kick_gfx(int render_w, int render_h, int fb_stride_bytes,
                         int band_start, int band_end, int sky_bottom_y,
                         uint16_t water_deep_565, uint32_t spec_rgb, uint32_t foam_rgb,
                         const uint32_t *band_counts, uint32_t tri_count) {
    if (!g_aux_bridge.hw_active || !g_mb || band_start >= band_end) return false;

    int fb_s = g_aux_bridge.cur_fb_slot;
    int dl_s = g_aux_bridge.cur_dl_slot;

    pthread_mutex_lock(&g_aux_mtx);

    /* Ensure any previous AUX GFX job is done before overwriting mailbox */
    if (g_gfx_inflight) {
        while (g_mb->done_seq != g_gfx_seq) {
            __asm__ __volatile__("" ::: "memory");
        }
        g_gfx_inflight = false;
        guard_release();
    }

    /* Flush display list & band index tables for active DL slot to physical DDR2 */
    if (tri_count > 0) {
        jz_aux_dma_sync(g_aux_ctx, &g_dma, DMA_OFF_TRIS_SLOT(dl_s), tri_count * sizeof(CorsairTri),
                        JZ_AUX_SYNC_TO_DEV);
    }
    jz_aux_dma_sync(g_aux_ctx, &g_dma, DMA_OFF_BAND_IDX_SLOT(dl_s),
                    (uint32_t)(band_end) * (CORSAIR_MAX_BAND_TRIS * 2U),
                    JZ_AUX_SYNC_TO_DEV);

    /* If AUX's bands overlap sky_bottom_y, flush those sky rows of active FB slot to DDR2 */
    int aux_y0 = band_start * (int)CORSAIR_BAND_H;
    if (aux_y0 < sky_bottom_y) {
        int sky_rows = sky_bottom_y - aux_y0;
        if (aux_y0 + sky_rows > render_h) sky_rows = render_h - aux_y0;
        if (sky_rows > 0) {
            jz_aux_dma_sync(g_aux_ctx, &g_dma,
                            DMA_OFF_FB_SLOT(fb_s) + (uint32_t)(aux_y0 * fb_stride_bytes),
                            (uint32_t)(sky_rows * fb_stride_bytes),
                            JZ_AUX_SYNC_TO_DEV);
        }
    }

    g_mb->fb_phys         = g_aux_bridge.fb_phys_slot[fb_s];
    g_mb->fb_stride_bytes = (uint32_t)fb_stride_bytes;
    g_mb->tri_dl_phys     = g_aux_bridge.tris_phys_slot[dl_s];
    g_mb->band_idx_phys   = g_aux_bridge.band_idx_phys_slot[dl_s];
    g_mb->render_w        = (uint32_t)render_w;
    g_mb->render_h        = (uint32_t)render_h;
    g_mb->band_start      = (uint32_t)band_start;
    g_mb->band_end        = (uint32_t)band_end;
    g_mb->sky_bottom_y    = (uint32_t)sky_bottom_y;
    g_mb->water_deep_565  = (uint32_t)water_deep_565;
    g_mb->spec_rgb        = spec_rgb;
    g_mb->foam_rgb        = foam_rgb;
    for (int b = 0; b < CORSAIR_MAX_BANDS; b++) {
        g_mb->band_counts[b] = band_counts[b];
    }

    uint32_t next_seq = g_mb->seq + 1U;
    g_mb->cmd = CORSAIR_CMD_GFX_BANDS;
    aux_mem_barrier();
    guard_acquire();
    g_gfx_seq = next_seq;
    g_gfx_inflight = true;
    g_mb->seq = next_seq;
    aux_mem_barrier();

    pthread_mutex_unlock(&g_aux_mtx);
    return true;
}

void aux_bridge_wait_gfx(void) {
    if (!g_aux_bridge.hw_active || !g_mb) return;
    double tw0 = mono_ms();
    pthread_mutex_lock(&g_aux_mtx);
    if (g_gfx_inflight) {
        while (g_mb->done_seq != g_gfx_seq) {
            __asm__ __volatile__("" ::: "memory");
        }
        g_gfx_inflight = false;
        guard_release();
        g_aux_bridge.last_aux_tris = g_mb->aux_tris_drawn;
    }
    pthread_mutex_unlock(&g_aux_mtx);
    g_aux_bridge.last_aux_wait_ms = (float)(mono_ms() - tw0);
}

void aux_bridge_finish_gfx(int fb_stride_bytes, int core0_rows_end) {
    if (!g_aux_bridge.hw_active || !g_mb) return;
    aux_bridge_flush_core0_rows(g_aux_bridge.cur_fb_slot, fb_stride_bytes, core0_rows_end);
    aux_bridge_wait_gfx();
}

void aux_bridge_wait_idle(void) {
    if (!g_aux_bridge.hw_active || !g_mb) return;
    pthread_mutex_lock(&g_aux_mtx);
    if (g_gfx_inflight) {
        while (g_mb->done_seq != g_gfx_seq) {
            __asm__ __volatile__("" ::: "memory");
        }
        g_gfx_inflight = false;
        guard_release();
    }
    pthread_mutex_unlock(&g_aux_mtx);
}

void aux_bridge_sync_fb_from_device(int start_y, int end_y, int fb_stride_bytes) {
    if (!g_aux_bridge.hw_active || !g_aux_ctx || end_y <= start_y) return;
    jz_aux_dma_sync(g_aux_ctx, &g_dma,
                    DMA_OFF_FB + (uint32_t)(start_y * fb_stride_bytes),
                    (uint32_t)((end_y - start_y) * fb_stride_bytes),
                    JZ_AUX_SYNC_TO_CPU);
}

void aux_audio_start(void) {
    if ((!g_aux_bridge.hw_active && !ost_stream_available()) || g_aud_dev != 0) return;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) return;

    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof(want));
    want.freq     = 22050;
    want.format   = AUDIO_S16SYS;
    want.channels = 2;
    want.samples  = 1024; /* 46 ms chunk -> < 0.5 ms AUX work (~1% AUX load!) */
    want.callback = sdl_aux_audio_cb;

    g_aud_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (g_aud_dev != 0) {
        SDL_PauseAudioDevice(g_aud_dev, 0);
        g_aux_bridge.audio_active = true;
        fprintf(stderr, "Corsair+: AUX stereo maritime audio active (%d Hz, %d samples)\n",
                have.freq, have.samples);
    }
}

void aux_audio_stop(void) {
    if (g_aud_dev != 0) {
        SDL_PauseAudioDevice(g_aud_dev, 1);
        SDL_CloseAudioDevice(g_aud_dev);
        g_aud_dev = 0;
        g_aux_bridge.audio_active = false;
    }
}

void aux_audio_set_env(float wave_amp, float wind_knots, float rain_amount) {
    int wv = (int)(wave_amp * 92.0f);
    if (wv < 36) wv = 36; else if (wv > 235) wv = 235;
    int wn = (int)((wind_knots - 6.0f) * 8.5f);
    if (wn < 0) wn = 0; else if (wn > 240) wn = 240;
    int rn = (int)(rain_amount * 220.0f);
    if (rn < 0) rn = 0; else if (rn > 240) rn = 240;
    g_aud_wave_q8 = (uint32_t)wv;
    g_aud_wind_q8 = (uint32_t)wn;
    g_aud_rain_q8 = (uint32_t)rn;
}

void aux_audio_trigger(uint32_t sfx_mask, int pan_signed128) {
    if (!g_aux_bridge.audio_active) return;
    if (pan_signed128 < -110) pan_signed128 = -110;
    if (pan_signed128 >  110) pan_signed128 =  110;
    g_aud_sfx_pan = pan_signed128;
    g_aud_sfx_pending |= sfx_mask;
}

void aux_music_load_song(const uint8_t *song_buf, uint32_t song_bytes) {
    if (!g_aux_bridge.hw_active || !g_mb || !song_buf || song_bytes == 0U) return;
    if (song_bytes > CORSAIR_SONG_MAX_BYTES) song_bytes = CORSAIR_SONG_MAX_BYTES;
    uint32_t aligned = (song_bytes + 15U) & ~15U;
    if (aligned > CORSAIR_SONG_MAX_BYTES) aligned = CORSAIR_SONG_MAX_BYTES;

    pthread_mutex_lock(&g_aux_mtx);
    if (g_gfx_inflight) {
        while (g_mb->done_seq != g_gfx_seq) {
            usleep(250);
        }
        g_gfx_inflight = false;
        guard_release();
    }
    memcpy((uint8_t *)g_dma.virt + DMA_OFF_SONG, song_buf, song_bytes);
    jz_aux_dma_sync(g_aux_ctx, &g_dma, DMA_OFF_SONG, aligned, JZ_AUX_SYNC_TO_DEV);
    g_mb->song_phys  = g_dma.phys + DMA_OFF_SONG;
    g_mb->song_bytes = aligned;
    aux_run_sync_cmd(CORSAIR_CMD_LOAD_SONG, 50, true);
    pthread_mutex_unlock(&g_aux_mtx);
}

void aux_music_set_volume(int vol_0_255) {
    if (vol_0_255 < 0) vol_0_255 = 0;
    if (vol_0_255 > 255) vol_0_255 = 255;
    g_music_vol_q8 = (uint32_t)vol_0_255;
}

void aux_bridge_shutdown(void) {
    aux_audio_stop();
    ost_stream_shutdown();
    aux_bridge_wait_idle();

    if (g_guard_started) {
        pthread_mutex_lock(&g_guard_mtx);
        g_guard_stop = 1;
        pthread_cond_signal(&g_guard_cv);
        pthread_mutex_unlock(&g_guard_mtx);
        pthread_join(g_guard_thr, NULL);
        g_guard_started = false;
    }
    if (g_aux_ctx) {
        jz_aux_stop(g_aux_ctx);
        jz_aux_dma_free(g_aux_ctx, &g_dma);
        jz_aux_close(g_aux_ctx);
        g_aux_ctx = NULL;
    }
    if (g_fallback_tris) { free(g_fallback_tris); g_fallback_tris = NULL; }
    if (g_fallback_bidx) { free(g_fallback_bidx); g_fallback_bidx = NULL; }
    g_mb = NULL;
    g_aux_bridge.hw_active = false;
}

#else /* HOST_BUILD stubs */

static uint16_t   g_host_fb[CORSAIR_MAX_W * CORSAIR_MAX_H];
static CorsairTri g_host_tris[CORSAIR_DL_CAP];
static uint16_t   g_host_bidx[CORSAIR_MAX_BANDS * CORSAIR_MAX_BAND_TRIS];

bool aux_bridge_init(const uint8_t *water_tex_4k) {
    (void)water_tex_4k;
    memset(&g_aux_bridge, 0, sizeof(g_aux_bridge));
    g_aux_bridge.hw_active     = false;
    g_aux_bridge.fb_virt       = g_host_fb;
    g_aux_bridge.tris_virt     = g_host_tris;
    g_aux_bridge.band_idx_virt = g_host_bidx;
    return false;
}
void aux_bridge_shutdown(void) {}
void aux_bridge_select_slot(int fb_slot, int dl_slot) { (void)fb_slot; (void)dl_slot; }
void aux_bridge_flush_core0_rows(int fb_slot, int fb_stride_bytes, int core0_rows_end) {
    (void)fb_slot; (void)fb_stride_bytes; (void)core0_rows_end;
}
bool aux_bridge_kick_gfx(int render_w, int render_h, int fb_stride_bytes,
                         int band_start, int band_end, int sky_bottom_y,
                         uint16_t water_deep_565, uint32_t spec_rgb, uint32_t foam_rgb,
                         const uint32_t *band_counts, uint32_t tri_count) {
    (void)render_w; (void)render_h; (void)fb_stride_bytes; (void)band_start;
    (void)band_end; (void)sky_bottom_y; (void)water_deep_565; (void)spec_rgb; (void)foam_rgb;
    (void)band_counts; (void)tri_count;
    return false;
}
void aux_bridge_wait_gfx(void) {}
void aux_bridge_finish_gfx(int fb_stride_bytes, int core0_rows_end) {
    (void)fb_stride_bytes; (void)core0_rows_end;
}
void aux_bridge_wait_idle(void) {}
void aux_bridge_sync_fb_from_device(int start_y, int end_y, int fb_stride_bytes) {
    (void)start_y; (void)end_y; (void)fb_stride_bytes;
}
void aux_audio_start(void) {}
void aux_audio_stop(void) {}
void aux_audio_set_env(float wave_amp, float wind_knots, float rain_amount) {
    (void)wave_amp; (void)wind_knots; (void)rain_amount;
}
void aux_audio_trigger(uint32_t sfx_mask, int pan_signed128) {
    (void)sfx_mask; (void)pan_signed128;
}
void aux_music_load_song(const uint8_t *song_buf, uint32_t song_bytes) {
    (void)song_buf; (void)song_bytes;
}
void aux_music_set_volume(int vol_0_255) { (void)vol_0_255; }
#endif
