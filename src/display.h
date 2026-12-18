#ifndef CORSAIR_DISPLAY_H
#define CORSAIR_DISPLAY_H

#include "math3d.h"
#include "raster3d.h"
#include "hud.h"

#define DISP_NATIVE_W 320
#define DISP_NATIVE_H 240

typedef struct {
    bool  use_gc200;
    bool  scene_is_aux_dma;
    bool  bloom_enabled;
    float lanczos_sharpness;
    int   render_w;
    int   render_h;
    int   scene_stride;
    int   cur_fb_slot;
    rgb565_t *scene_buf;
    rgb565_t *bloom_buf;
    float last_gpu_ms;
    float last_present_ms;
} DisplayCtx;

typedef void (*HudDrawFn)(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg);

bool display_init(DisplayCtx *d, int render_w, int render_h);
void display_select_slot(DisplayCtx *d, int fb_slot);
void display_set_resolution(DisplayCtx *d, int render_w, int render_h);
void display_present(DisplayCtx *d, float bloom_strength, HudDrawFn hud_fn, void *hud_user);
void display_present_async_3d(DisplayCtx *d, int fb_slot, int render_w, int render_h,
                              float bloom_strength, const HudState *hs);
void display_present_wait_idle(void);
void display_present_ui(DisplayCtx *d, HudDrawFn ui_fn, void *ui_user);
void display_shutdown(DisplayCtx *d);

#ifdef HOST_BUILD
bool display_host_save_ppm(DisplayCtx *d, const char *path, float bloom_strength,
                           HudDrawFn hud_fn, void *hud_user);
#endif

#endif /* CORSAIR_DISPLAY_H */
