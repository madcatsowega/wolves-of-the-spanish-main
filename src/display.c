#include "display.h"
#include "hud.h"
#include "aux_bridge.h"
#include "ocean.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef RETROFW
#include <SDL.h>
#include <libgc200.h>
#include <pthread.h>
#include <time.h>

extern int SDL_RetroFW_PrepareBackbuffer(SDL_Window *window,
                                         Uint32 *out_phys,
                                         void **out_virt,
                                         int *out_w,
                                         int *out_h,
                                         int *out_stride);
extern int SDL_RetroFW_FlipBackbuffer(SDL_Window *window);

static SDL_Window     *g_win = NULL;
static SDL_Renderer   *g_ren = NULL;
static SDL_Texture    *g_tex = NULL;
static gc200_ctx_t    *g_gc  = NULL;
static gc200_surface_t g_scene_surf[AUX_FB_SLOTS];
static gc200_surface_t g_bloom_src[AUX_FB_SLOTS];
static gc200_surface_t g_bloom_tmp;
static gc200_surface_t g_bloom_out;
static gc200_surface_t g_scale_tmp;
static bool            g_scene_owned = false;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

/* Async Present / GC200 Worker Thread: hides GC200 9-tap bloom (~10 ms) & VSync flip behind Core 0 + AUX! */
typedef struct {
    DisplayCtx *d;
    int         fb_slot;
    int         render_w;
    int         render_h;
    float       bloom_strength;
    bool        bloom_enabled;
    bool        scene_is_aux_dma;
    HudState    hs;
    char        enemy_name[32];
    char        toast_msg[64];
    char        spy_title[64];
    char        spy_sub[64];
    char        port_name[32];
    PauseState  pause_copy;
    bool        has_pause;
} AsyncPresentJob;

static pthread_t       g_pres_thr;
static pthread_mutex_t g_pres_mtx     = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_pres_job_cv  = PTHREAD_COND_INITIALIZER;
static pthread_cond_t  g_pres_done_cv = PTHREAD_COND_INITIALIZER;
static bool            g_pres_started = false;
static bool            g_pres_stop    = false;
static bool            g_pres_busy    = false;
static AsyncPresentJob g_pres_job;

static void present_exec_gc200(DisplayCtx *d, int fb_slot, int render_w, int render_h,
                               float bloom_strength, bool bloom_enabled, bool scene_is_aux_dma,
                               bool draw_weather_fx, HudDrawFn hud_fn, void *hud_user, bool wait_aux) {
    double tp0 = now_ms();
    if (!scene_is_aux_dma) {
        gc200_sync_surface(g_gc, &g_scene_surf[fb_slot], GC200_SYNC_TO_DEVICE);
    }
    if (bloom_enabled && bloom_strength > 0.02f) {
        gc200_sync_surface(g_gc, &g_bloom_src[fb_slot], GC200_SYNC_TO_DEVICE);
    }

    Uint32 fb_phys = 0;
    void *fb_virt = NULL;
    int fb_w = 0, fb_h = 0, fb_stride = 0;
    if (SDL_RetroFW_PrepareBackbuffer(g_win, &fb_phys, &fb_virt, &fb_w, &fb_h, &fb_stride) == 0 && fb_phys != 0) {
        gc200_surface_t fb;
        gc200_wrap_external(fb_phys, fb_virt, fb_w, fb_h, fb_stride, GC200_FMT_RGB565, &fb);

        gc200_begin(g_gc);
        gc200_set_dither(g_gc, 1);

        if (bloom_enabled && bloom_strength > 0.02f) {
            gc200_blur_upscale(g_gc, &g_bloom_src[fb_slot], &g_bloom_tmp, &g_bloom_out,
                               0, 0, R3D_BLOOM_W, R3D_BLOOM_H,
                               0, 0, R3D_BLOOM_W, R3D_BLOOM_H,
                               GC200_KERNEL_GAUSSIAN_WIDE, GC200_BLEND_NONE, 255);
            gc200_barrier(g_gc);
        }

        if (render_w == fb_w && render_h == fb_h) {
            gc200_set_dest(g_gc, &fb);
            gc200_blit(g_gc, &g_scene_surf[fb_slot], 0, 0, 0, 0, fb_w, fb_h,
                       GC200_BLEND_NONE, 255, 0x00FFFFFFU);
        } else {
            gc200_set_dest(g_gc, &fb);
            gc200_stretch_blit(g_gc, &g_scene_surf[fb_slot],
                               0, 0, render_w, render_h,
                               0, 0, fb_w, fb_h,
                               GC200_BLEND_NONE, 255, 0x00FFFFFFU);
        }

        if (bloom_enabled && bloom_strength > 0.02f) {
            int op = clampi((int)(bloom_strength * 215.0f), 0, 255);
            gc200_barrier(g_gc);
            gc200_set_dest(g_gc, &fb);
            gc200_stretch_blit(g_gc, &g_bloom_out,
                               0, 0, R3D_BLOOM_W, R3D_BLOOM_H,
                               0, 0, fb_w, fb_h,
                               GC200_BLEND_ADD, (uint8_t)op, 0x00FFFFFFU);
        }

        gc200_flush(g_gc);
        d->last_gpu_ms = (float)(now_ms() - tp0);

        if (fb_virt) {
            if (draw_weather_fx) {
                R3DTarget wt;
                memset(&wt, 0, sizeof(wt));
                wt.color = (rgb565_t *)fb_virt;
                wt.w = fb_w;
                wt.h = fb_h;
                wt.stride = fb_stride >> 1;
                ocean_render_weather_fx(&wt, NULL);
            }
            if (hud_fn) {
                hud_fn((rgb565_t *)fb_virt, fb_w, fb_h, fb_stride >> 1, hud_user, true);
            }
        }

        /* Sync path waits for AUX idle; async ping-pong runs safely under SCHED_IDLE guard! */
        if (wait_aux) aux_bridge_wait_idle();
        SDL_RetroFW_FlipBackbuffer(g_win);
    }
    d->last_present_ms = (float)(now_ms() - tp0);
}

static void *present_worker_fn(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&g_pres_mtx);
        while (!g_pres_busy && !g_pres_stop) {
            pthread_cond_wait(&g_pres_job_cv, &g_pres_mtx);
        }
        if (g_pres_stop) {
            pthread_mutex_unlock(&g_pres_mtx);
            break;
        }
        AsyncPresentJob job = g_pres_job;
        pthread_mutex_unlock(&g_pres_mtx);

        /* Re-anchor mutable string pointers to stack copy */
        job.hs.enemy_name     = job.enemy_name;
        job.hs.toast_msg      = job.toast_msg;
        job.hs.spyglass_title = job.spy_title;
        job.hs.spyglass_sub   = job.spy_sub;
        job.hs.port_name      = job.port_name;
        job.hs.pause          = job.has_pause ? &job.pause_copy : NULL;

        present_exec_gc200(job.d, job.fb_slot, job.render_w, job.render_h,
                           job.bloom_strength, job.bloom_enabled, job.scene_is_aux_dma,
                           true, hud_draw_native, &job.hs, false);

        pthread_mutex_lock(&g_pres_mtx);
        g_pres_busy = false;
        pthread_cond_signal(&g_pres_done_cv);
        pthread_mutex_unlock(&g_pres_mtx);
    }
    return NULL;
}
#else
static rgb565_t g_host_bloom[R3D_BLOOM_W * R3D_BLOOM_H];
#endif

bool display_init(DisplayCtx *d, int render_w, int render_h) {
    memset(d, 0, sizeof(*d));
    d->bloom_enabled = true;
    d->lanczos_sharpness = 0.35f;
    d->render_w = clampi(render_w, 160, R3D_MAX_W);
    d->render_h = clampi(render_h, 120, R3D_MAX_H);

#ifdef RETROFW
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_JOYSTICK) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_ShowCursor(SDL_DISABLE);
    if (SDL_NumJoysticks() > 0) SDL_JoystickOpen(0);

    g_win = SDL_CreateWindow("Wolves of the Spanish Main",
                             SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                             DISP_NATIVE_W, DISP_NATIVE_H, SDL_WINDOW_SHOWN);
    if (!g_win) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }

    g_gc = gc200_open();
    if (g_gc) {
        bool scene_ok = false;
        if (g_aux_bridge.hw_active && g_aux_bridge.fb_phys_slot[0] != 0) {
            /* Zero-copy physical wrap of all 3 AUX DMAGP1 DDR2 FB slots! */
            for (int s = 0; s < AUX_FB_SLOTS; s++) {
                gc200_wrap_external(g_aux_bridge.fb_phys_slot[s], g_aux_bridge.fb_virt_slot[s],
                                    R3D_MAX_W, R3D_MAX_H, R3D_MAX_W * 2,
                                    GC200_FMT_RGB565, &g_scene_surf[s]);
            }
            g_scene_owned = false;
            d->scene_is_aux_dma = true;
            scene_ok = true;
        } else if (gc200_alloc_surface(g_gc, R3D_MAX_W, R3D_MAX_H, GC200_FMT_RGB565, 0, &g_scene_surf[0]) == 0) {
            for (int s = 1; s < AUX_FB_SLOTS; s++) g_scene_surf[s] = g_scene_surf[0];
            g_scene_owned = true;
            d->scene_is_aux_dma = false;
            scene_ok = true;
        }

        bool bloom_ok = true;
        for (int s = 0; s < AUX_FB_SLOTS; s++) {
            if (gc200_alloc_surface(g_gc, R3D_BLOOM_W, R3D_BLOOM_H, GC200_FMT_RGB565, 0, &g_bloom_src[s]) != 0) {
                bloom_ok = false;
            }
        }
        if (scene_ok && bloom_ok &&
            gc200_alloc_surface(g_gc, R3D_BLOOM_W, R3D_BLOOM_H, GC200_FMT_RGB565, 0, &g_bloom_tmp) == 0 &&
            gc200_alloc_surface(g_gc, R3D_BLOOM_W, R3D_BLOOM_H, GC200_FMT_RGB565, 0, &g_bloom_out) == 0 &&
            gc200_alloc_surface(g_gc, DISP_NATIVE_W, R3D_MAX_H, GC200_FMT_RGB565, 0, &g_scale_tmp) == 0) {
            d->use_gc200 = true;
            d->scene_stride = g_scene_surf[0].stride >> 1;
            display_select_slot(d, 0);
            gc200_set_lanczos_sharpness(g_gc, d->lanczos_sharpness);

            g_pres_stop = false;
            g_pres_busy = false;
            if (pthread_create(&g_pres_thr, NULL, present_worker_fn, NULL) == 0) {
                g_pres_started = true;
            }

            struct gc200_info info;
            if (gc200_get_info(g_gc, &info) == 0) {
                fprintf(stderr, "SpanishMain: GC200 model=0x%x rev=0x%x clk=%uMHz zero_copy_aux=%d async=%d\n",
                        info.model, info.revision, info.clock_mhz,
                        d->scene_is_aux_dma ? 1 : 0, g_pres_started ? 1 : 0);
            }
            return true;
        }
        if (g_scene_owned) gc200_free_surface(g_gc, &g_scene_surf[0]);
        gc200_close(g_gc);
        g_gc = NULL;
    }

    g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_SOFTWARE);
    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                              R3D_MAX_W, R3D_MAX_H);
    d->scene_buf = g_aux_bridge.fb_virt ? g_aux_bridge.fb_virt : (rgb565_t *)calloc(R3D_MAX_W * R3D_MAX_H, sizeof(rgb565_t));
    d->scene_stride = R3D_MAX_W;
    d->bloom_buf = NULL;
    return true;
#else
    d->use_gc200 = false;
    d->scene_buf = g_aux_bridge.fb_virt;
    d->scene_stride = R3D_MAX_W;
    d->bloom_buf = g_host_bloom;
    return true;
#endif
}

void display_select_slot(DisplayCtx *d, int fb_slot) {
    if (fb_slot < 0 || fb_slot >= AUX_FB_SLOTS) fb_slot = 0;
    d->cur_fb_slot = fb_slot;
#ifdef RETROFW
    if (d->use_gc200) {
        d->scene_buf = (rgb565_t *)g_scene_surf[fb_slot].virt;
        d->bloom_buf = (rgb565_t *)g_bloom_src[fb_slot].virt;
    }
#endif
}

void display_set_resolution(DisplayCtx *d, int render_w, int render_h) {
    display_present_wait_idle();
    d->render_w = clampi(render_w, 160, R3D_MAX_W);
    d->render_h = clampi(render_h, 120, R3D_MAX_H);
}

void display_present_wait_idle(void) {
#ifdef RETROFW
    if (!g_pres_started) return;
    pthread_mutex_lock(&g_pres_mtx);
    while (g_pres_busy) {
        pthread_cond_wait(&g_pres_done_cv, &g_pres_mtx);
    }
    pthread_mutex_unlock(&g_pres_mtx);
#endif
}

void display_present_async_3d(DisplayCtx *d, int fb_slot, int render_w, int render_h,
                              float bloom_strength, const HudState *hs) {
#ifdef RETROFW
    if (!d->use_gc200 || !g_gc || !g_win || !g_pres_started) {
        display_select_slot(d, fb_slot);
        display_present(d, bloom_strength, hud_draw_native, (void *)hs);
        return;
    }
    pthread_mutex_lock(&g_pres_mtx);
    while (g_pres_busy) {
        pthread_cond_wait(&g_pres_done_cv, &g_pres_mtx);
    }
    g_pres_job.d                = d;
    g_pres_job.fb_slot          = fb_slot;
    g_pres_job.render_w         = render_w;
    g_pres_job.render_h         = render_h;
    g_pres_job.bloom_strength   = bloom_strength;
    g_pres_job.bloom_enabled    = d->bloom_enabled;
    g_pres_job.scene_is_aux_dma = d->scene_is_aux_dma;
    g_pres_job.hs               = *hs;
    snprintf(g_pres_job.enemy_name, sizeof(g_pres_job.enemy_name), "%s", hs->enemy_name ? hs->enemy_name : "");
    snprintf(g_pres_job.toast_msg,  sizeof(g_pres_job.toast_msg),  "%s", hs->toast_msg  ? hs->toast_msg  : "");
    snprintf(g_pres_job.spy_title,  sizeof(g_pres_job.spy_title),  "%s", hs->spyglass_title ? hs->spyglass_title : "");
    snprintf(g_pres_job.spy_sub,    sizeof(g_pres_job.spy_sub),    "%s", hs->spyglass_sub   ? hs->spyglass_sub   : "");
    snprintf(g_pres_job.port_name,  sizeof(g_pres_job.port_name),  "%s", hs->port_name  ? hs->port_name  : "");
    g_pres_job.has_pause = (hs->pause != NULL);
    if (hs->pause) g_pres_job.pause_copy = *hs->pause;
    g_pres_busy = true;
    pthread_cond_signal(&g_pres_job_cv);
    pthread_mutex_unlock(&g_pres_mtx);
#else
    (void)d; (void)fb_slot; (void)render_w; (void)render_h; (void)bloom_strength; (void)hs;
#endif
}

void display_present(DisplayCtx *d, float bloom_strength, HudDrawFn hud_fn, void *hud_user) {
#ifdef RETROFW
    display_present_wait_idle();
    if (d->use_gc200 && g_gc && g_win) {
        present_exec_gc200(d, d->cur_fb_slot, d->render_w, d->render_h,
                           bloom_strength, d->bloom_enabled, d->scene_is_aux_dma,
                           false, hud_fn, hud_user, true);
        return;
    }

    if (g_ren && g_tex) {
        SDL_Rect src_r = { 0, 0, d->render_w, d->render_h };
        SDL_UpdateTexture(g_tex, &src_r, d->scene_buf, d->scene_stride * 2);
        SDL_RenderCopy(g_ren, g_tex, &src_r, NULL);
        SDL_RenderPresent(g_ren);
    }
#else
    (void)d; (void)bloom_strength; (void)hud_fn; (void)hud_user;
#endif
}

/* Zero-overhead 60 FPS presentation for full-screen 320x240 2D UI (Sea Chart & Port Town) */
void display_present_ui(DisplayCtx *d, HudDrawFn ui_fn, void *ui_user) {
#ifdef RETROFW
    display_present_wait_idle();
    if (d->use_gc200 && g_gc && g_win) {
        Uint32 fb_phys = 0;
        void *fb_virt = NULL;
        int fb_w = 0, fb_h = 0, fb_stride = 0;
        if (SDL_RetroFW_PrepareBackbuffer(g_win, &fb_phys, &fb_virt, &fb_w, &fb_h, &fb_stride) == 0 && fb_virt) {
            if (ui_fn) {
                ui_fn((rgb565_t *)fb_virt, fb_w, fb_h, fb_stride >> 1, ui_user, false);
            }
            aux_bridge_wait_idle();
            SDL_RetroFW_FlipBackbuffer(g_win);
        }
        return;
    }
    if (g_ren && g_tex && d->scene_buf) {
        if (ui_fn) ui_fn(d->scene_buf, DISP_NATIVE_W, DISP_NATIVE_H, d->scene_stride, ui_user, false);
        SDL_Rect src_r = { 0, 0, DISP_NATIVE_W, DISP_NATIVE_H };
        SDL_UpdateTexture(g_tex, &src_r, d->scene_buf, d->scene_stride * 2);
        SDL_RenderCopy(g_ren, g_tex, &src_r, NULL);
        SDL_RenderPresent(g_ren);
    }
#else
    (void)d; (void)ui_fn; (void)ui_user;
#endif
}

void display_shutdown(DisplayCtx *d) {
#ifdef RETROFW
    if (g_pres_started) {
        display_present_wait_idle();
        pthread_mutex_lock(&g_pres_mtx);
        g_pres_stop = true;
        pthread_cond_signal(&g_pres_job_cv);
        pthread_mutex_unlock(&g_pres_mtx);
        pthread_join(g_pres_thr, NULL);
        g_pres_started = false;
    }
    if (g_gc) {
        gc200_free_surface(g_gc, &g_scale_tmp);
        gc200_free_surface(g_gc, &g_bloom_out);
        gc200_free_surface(g_gc, &g_bloom_tmp);
        for (int s = 0; s < AUX_FB_SLOTS; s++) {
            gc200_free_surface(g_gc, &g_bloom_src[s]);
        }
        if (g_scene_owned) gc200_free_surface(g_gc, &g_scene_surf[0]);
        gc200_close(g_gc);
        g_gc = NULL;
    }
    if (g_tex) { SDL_DestroyTexture(g_tex); g_tex = NULL; }
    if (g_ren) { SDL_DestroyRenderer(g_ren); g_ren = NULL; }
    if (g_win) { SDL_DestroyWindow(g_win); g_win = NULL; }
    SDL_Quit();
#endif
    (void)d;
}

#ifdef HOST_BUILD
bool display_host_save_ppm(DisplayCtx *d, const char *path, float bloom_strength,
                           HudDrawFn hud_fn, void *hud_user) {
    static const float kw[9] = { 0.0285f, 0.0672f, 0.1240f, 0.1790f, 0.2026f, 0.1790f, 0.1240f, 0.0672f, 0.0285f };
    float tmp[R3D_BLOOM_H][R3D_BLOOM_W][3];
    float out_b[R3D_BLOOM_H][R3D_BLOOM_W][3];

    if (d->bloom_enabled && d->bloom_buf && bloom_strength > 0.02f) {
        for (int y = 0; y < R3D_BLOOM_H; y++) {
            for (int x = 0; x < R3D_BLOOM_W; x++) {
                float r = 0, g = 0, b = 0;
                for (int k = -4; k <= 4; k++) {
                    int sx = clampi(x + k, 0, R3D_BLOOM_W - 1);
                    rgb565_t p = d->bloom_buf[y * R3D_BLOOM_W + sx];
                    float w = kw[k + 4];
                    r += (float)(((p >> 11) & 31) << 3) * w;
                    g += (float)(((p >> 5)  & 63) << 2) * w;
                    b += (float)((p & 31) << 3) * w;
                }
                tmp[y][x][0] = r; tmp[y][x][1] = g; tmp[y][x][2] = b;
            }
        }
        for (int y = 0; y < R3D_BLOOM_H; y++) {
            for (int x = 0; x < R3D_BLOOM_W; x++) {
                float r = 0, g = 0, b = 0;
                for (int k = -4; k <= 4; k++) {
                    int sy = clampi(y + k, 0, R3D_BLOOM_H - 1);
                    float w = kw[k + 4];
                    r += tmp[sy][x][0] * w;
                    g += tmp[sy][x][1] * w;
                    b += tmp[sy][x][2] * w;
                }
                out_b[y][x][0] = r; out_b[y][x][1] = g; out_b[y][x][2] = b;
            }
        }
    } else {
        memset(out_b, 0, sizeof(out_b));
    }

    rgb565_t *fb320 = (rgb565_t *)malloc(DISP_NATIVE_W * DISP_NATIVE_H * sizeof(rgb565_t));
    if (!fb320) return false;

    float b_gain = (d->bloom_enabled) ? (bloom_strength * 0.85f) : 0.0f;
    for (int y = 0; y < DISP_NATIVE_H; y++) {
        float sy = ((float)y + 0.5f) * ((float)d->render_h / (float)DISP_NATIVE_H) - 0.5f;
        int iy = clampi((int)sy, 0, d->render_h - 1);
        int iy1 = clampi(iy + 1, 0, d->render_h - 1);
        float fy = clampf(sy - (float)iy, 0.0f, 1.0f);

        float by = ((float)y + 0.5f) * ((float)R3D_BLOOM_H / (float)DISP_NATIVE_H) - 0.5f;
        int b0 = clampi((int)by, 0, R3D_BLOOM_H - 1);
        int b1 = clampi(b0 + 1, 0, R3D_BLOOM_H - 1);
        float bfy = clampf(by - (float)b0, 0.0f, 1.0f);

        for (int x = 0; x < DISP_NATIVE_W; x++) {
            float sx = ((float)x + 0.5f) * ((float)d->render_w / (float)DISP_NATIVE_W) - 0.5f;
            int ix = clampi((int)sx, 0, d->render_w - 1);
            int ix1 = clampi(ix + 1, 0, d->render_w - 1);
            float fx = clampf(sx - (float)ix, 0.0f, 1.0f);

            rgb565_t p00 = d->scene_buf[iy  * d->scene_stride + ix];
            rgb565_t p10 = d->scene_buf[iy  * d->scene_stride + ix1];
            rgb565_t p01 = d->scene_buf[iy1 * d->scene_stride + ix];
            rgb565_t p11 = d->scene_buf[iy1 * d->scene_stride + ix1];

            float r = lerpf(lerpf(((p00 >> 11) & 31) << 3, ((p10 >> 11) & 31) << 3, fx),
                            lerpf(((p01 >> 11) & 31) << 3, ((p11 >> 11) & 31) << 3, fx), fy);
            float g = lerpf(lerpf(((p00 >> 5)  & 63) << 2, ((p10 >> 5)  & 63) << 2, fx),
                            lerpf(((p01 >> 5)  & 63) << 2, ((p11 >> 5)  & 63) << 2, fx), fy);
            float b = lerpf(lerpf((p00 & 31) << 3,         (p10 & 31) << 3,         fx),
                            lerpf((p01 & 31) << 3,         (p11 & 31) << 3,         fx), fy);

            if (b_gain > 0.01f) {
                float bx = ((float)x + 0.5f) * ((float)R3D_BLOOM_W / (float)DISP_NATIVE_W) - 0.5f;
                int bx0 = clampi((int)bx, 0, R3D_BLOOM_W - 1);
                int bx1 = clampi(bx0 + 1, 0, R3D_BLOOM_W - 1);
                float bfx = clampf(bx - (float)bx0, 0.0f, 1.0f);
                float br = lerpf(lerpf(out_b[b0][bx0][0], out_b[b0][bx1][0], bfx),
                                 lerpf(out_b[b1][bx0][0], out_b[b1][bx1][0], bfx), bfy);
                float bg = lerpf(lerpf(out_b[b0][bx0][1], out_b[b0][bx1][1], bfx),
                                 lerpf(out_b[b1][bx0][1], out_b[b1][bx1][1], bfx), bfy);
                float bb = lerpf(lerpf(out_b[b0][bx0][2], out_b[b0][bx1][2], bfx),
                                 lerpf(out_b[b1][bx0][2], out_b[b1][bx1][2], bfx), bfy);
                r += br * b_gain;
                g += bg * b_gain;
                b += bb * b_gain;
            }
            fb320[y * DISP_NATIVE_W + x] = rgb565_dither((int)r, (int)g, (int)b, x, y);
        }
    }

    if (hud_fn) {
        hud_fn(fb320, DISP_NATIVE_W, DISP_NATIVE_H, DISP_NATIVE_W, hud_user, false);
    }

    const int pw = 640, ph = 480;
    FILE *fp = fopen(path, "wb");
    if (!fp) { free(fb320); return false; }
    fprintf(fp, "P6\n%d %d\n255\n", pw, ph);
    for (int y = 0; y < ph; y++) {
        for (int x = 0; x < pw; x++) {
            rgb565_t p = fb320[(y >> 1) * DISP_NATIVE_W + (x >> 1)];
            uint8_t rgb[3] = {
                (uint8_t)(((p >> 11) & 31) << 3),
                (uint8_t)(((p >> 5)  & 63) << 2),
                (uint8_t)((p & 31) << 3)
            };
            fwrite(rgb, 1, 3, fp);
        }
    }
    fclose(fp);
    free(fb320);
    return true;
}
#endif
