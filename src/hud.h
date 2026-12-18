#ifndef CORSAIR_HUD_H
#define CORSAIR_HUD_H

#include "math3d.h"

typedef struct {
    bool        has_save;
    char        save_summary[48];
    int         cursor;            /* 0..3 */
    bool        options_open;
    int         opt_cursor;        /* 0..4 */
    const char *opt_vals[5];       /* Res, Audio Src, Music, Weather, Bloom */
} TitleState;

#define PAUSE_ITEM_COUNT 10
typedef struct {
    bool        open;
    int         cursor;            /* 0..9 */
    const char *vals[PAUSE_ITEM_COUNT];
    const char *toast_msg;
} PauseState;

typedef struct {
    float fps;
    float frame_ms;
    float gpu_ms;
    int   tris;
    int   render_w;
    int   render_h;
    float ship_yaw;
    float wind_yaw;
    float wind_eff;
    float ship_speed;
    float sail_furl;
    float time_of_day;       /* 0.0 .. 24.0 */
    float storm_intensity;   /* 0.0 .. 1.0 */
    int   player_hp_pct;
    int   player_crew;
    int   target_hp_pct;
    int   target_sail_pct;
    int   target_crew;
    float reload_port_frac;  /* 1.0 = loaded, 0..1 = reloading */
    float reload_stbd_frac;
    bool  in_arc_port;
    bool  in_arc_stbd;
    bool  enemy_surrendered;
    bool  can_board;
    bool  player_sinking;
    int   enemy_ai_type;     /* FactionId 0..4 */
    int   ammo_type;         /* 0=Round, 1=Chain, 2=Grape */
    int   gold;
    int   victories;
    bool  free_look;
    bool  bloom_on;
    bool  aux_on;
    bool  show_perf;
    int   aim_cam_side;      /* 0=none, -1=PORT AIM, +1=STBD AIM */
    int   aim_range_m;       /* Live ballistic splash range in meters (18..66m) */
    int   alive_enemies;     /* Active hostile ships in current fleet/convoy */
    int   port_faction;      /* FactionId of nearest harbor (0..4) */
    bool  can_moor;          /* True when close enough to harbor island & safe to dock */
    const char *port_name;   /* Nearest port name or "OPEN CARIBBEAN" */
    bool  spyglass_on;       /* Y: 3D Brass Spyglass zoomed telescope view */
    const char *spyglass_title;
    const char *spyglass_sub;
    const PauseState *pause; /* Non-NULL & pause->open when START Pause Menu is active */
    bool  menu_open;
    int   menu_cursor;
    const char *menu_vals[7];
    const char *ammo_label;
    const char *enemy_name;
    const char *cam_label;
    const char *weather_label;
    const char *toast_msg;
} HudState;

/* Reusable handcrafted nautical pixel-art chrome (shared by 3D HUD, Title, Pause, Overworld & Port UI!) */
void hud_draw_text(rgb565_t *fb, int w, int h, int stride,
                   int x, int y, const char *s, rgb565_t col, rgb565_t shadow);
void hud_draw_text_2x(rgb565_t *fb, int w, int h, int stride,
                      int x, int y, const char *s, rgb565_t col, rgb565_t shadow);
void hud_draw_oak_plaque(rgb565_t *fb, int w, int h, int stride, int x0, int y0, int pw, int ph);
void hud_draw_parchment_scroll(rgb565_t *fb, int w, int h, int stride, int x0, int y0, int sw, int sh);
void hud_draw_nautical_bar(rgb565_t *fb, int w, int h, int stride,
                           int x, int y, int bw, int bh, float frac,
                           rgb565_t hi_col, rgb565_t lo_col);
void hud_draw_faction_flag(rgb565_t *fb, int w, int h, int stride, int x, int y, int faction_id, bool surrendered);
void hud_draw_icon_shield(rgb565_t *fb, int w, int h, int stride, int x, int y);
void hud_draw_icon_sail(rgb565_t *fb, int w, int h, int stride, int x, int y);
void hud_draw_icon_skull(rgb565_t *fb, int w, int h, int stride, int x, int y);
void hud_draw_icon_coin(rgb565_t *fb, int w, int h, int stride, int x, int y);
void hud_draw_compass_rose(rgb565_t *fb, int w, int h, int stride, int cx, int cy, float yaw, float wind_yaw);

/* Draws crisp 320x240 square-pixel nautical HUD + optional 3D Spyglass & Pause Menu */
void hud_draw_native(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg);

/* Live 3D Title Screen overlay (renders over the animated rolling sunset ocean!) */
void hud_draw_title(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg);

/* Proper START Pause / Captain's Settings Overlay (shared by 3D Direct-Sail & Scrolling Overworld!) */
void hud_draw_pause(rgb565_t *fb, int w, int h, int stride, const PauseState *ps);

#endif /* CORSAIR_HUD_H */
