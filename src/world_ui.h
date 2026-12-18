#ifndef CORSAIR_WORLD_UI_H
#define CORSAIR_WORLD_UI_H

#include "math3d.h"
#include "world.h"
#include "ship_voxel.h"
#include "hud.h"

typedef enum {
    PORT_TAB_MARKET = 0,
    PORT_TAB_SHIPYARD,
    PORT_TAB_TAVERN,
    PORT_TAB_GOVERNOR,
    PORT_TAB_CAPTAIN,
    PORT_TAB_COUNT
} PortTab;

#define CHART_WAKE_LEN 18

typedef struct {
    /* Scrolling Top-Down Overworld & Strategic Map state */
    float wake_x[CHART_WAKE_LEN];
    float wake_z[CHART_WAKE_LEN];
    int   wake_head;
    float wake_timer;
    float anim_time;
    int   nearest_port;
    float nearest_port_dist;
    int   dockable_port;
    bool  strategic_map_open;   /* Y toggles full 10km Parchment Strategic Overview */

    /* Spyglass Hail Card (pauses Overworld; player chooses Attack / Surrender / Hail / Sail Past!) */
    int   hail_fleet_idx;       /* >= 0 when Spyglass Hail Card is open */
    int   hail_cursor;          /* 0..3 */
    bool  req_attack_fleet;     /* Set true when player chooses ATTACK (or surrender fails!) */
    int   req_attack_fleet_idx;

    /* Port Town UI state */
    int     port_idx;
    PortTab tab;
    int     cursor;
    ShipClassId preview_ship;
    HullPaint   preview_paint;
    SailTint    preview_sail;
    char    rumor_line1[52];
    char    rumor_line2[52];
    char    toast_msg[48];
    float   toast_timer;

    /* Return actions triggered by Port Town UI */
    bool    req_set_sail;
    bool    req_res_change;
    int     req_res_mode;
    bool    req_new_world;
    uint32_t req_new_seed;

    /* Optional Pause Menu overlay when START pressed on Overworld */
    const PauseState *pause_overlay;
} WorldUiState;

extern WorldUiState g_world_ui;

void world_ui_init(void);
void world_ui_invalidate_chart_cache(void);
void world_ui_record_wake(float dt);
void world_ui_open_port(int port_idx, const VoxelShip *player);
void world_ui_open_hail(int fleet_idx);
void world_ui_set_toast(const char *msg);
void world_ui_tick(float dt);

/* Decoupled UI actions */
typedef enum {
    UI_ACT_NONE = 0,
    UI_ACT_UP,
    UI_ACT_DOWN,
    UI_ACT_LEFT,
    UI_ACT_RIGHT,
    UI_ACT_TAB_PREV,
    UI_ACT_TAB_NEXT,
    UI_ACT_CONFIRM,     /* A button */
    UI_ACT_ALT,         /* X button */
    UI_ACT_BACK         /* B / SELECT */
} UiAction;

void world_ui_port_handle_action(UiAction act, VoxelShip *player, int cur_res_mode);
void world_ui_hail_handle_action(UiAction act, const VoxelShip *player);

/* HudDrawFn-compatible full-screen 320x240 write-only renderers! */
void world_ui_draw_overworld(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg);
void world_ui_draw_port(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg);

#endif /* CORSAIR_WORLD_UI_H */
