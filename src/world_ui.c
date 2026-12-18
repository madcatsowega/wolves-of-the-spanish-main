#include "world_ui.h"
#include "hud.h"
#include "music.h"
#include "aux_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

WorldUiState g_world_ui;

/* Cached 320x240 Full-Caribbean Parchment Strategic Overview (toggled with Y on Overworld) */
static rgb565_t g_strat_cache[320 * 240];
static bool     g_strat_cache_valid = false;
static uint32_t g_strat_cache_seed  = 0xFFFFFFFFU;

static inline void wpx(rgb565_t *fb, int w, int h, int stride, int x, int y, rgb565_t c) {
    if ((unsigned)x < (unsigned)w && (unsigned)y < (unsigned)h) {
        fb[y * stride + x] = c;
    }
}

static void wfill(rgb565_t *fb, int w, int h, int stride, int x0, int y0, int bw, int bh, rgb565_t c) {
    int x1 = x0 + bw, y1 = y0 + bh;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++) {
        rgb565_t *row = fb + y * stride;
        for (int x = x0; x < x1; x++) row[x] = c;
    }
}

static void wline(rgb565_t *fb, int w, int h, int stride, int x0, int y0, int x1, int y1, rgb565_t c, bool dotted) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, step = 0;
    for (;;) {
        if (!dotted || ((step & 3) == 0)) wpx(fb, w, h, stride, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
        step++;
    }
}

static const char *month_abbr(int m) {
    static const char *k_m[12] = {
        "JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"
    };
    if (m < 1 || m > 12) return "MAY";
    return k_m[m - 1];
}

static void wrap_rumor(const char *src) {
    memset(g_world_ui.rumor_line1, 0, sizeof(g_world_ui.rumor_line1));
    memset(g_world_ui.rumor_line2, 0, sizeof(g_world_ui.rumor_line2));
    int len = (int)strlen(src);
    if (len <= 44) {
        snprintf(g_world_ui.rumor_line1, sizeof(g_world_ui.rumor_line1), "%s", src);
        return;
    }
    int split = 44;
    while (split > 20 && src[split] != ' ') split--;
    if (src[split] != ' ') split = 44;
    int n1 = clampi(split, 0, 50);
    memcpy(g_world_ui.rumor_line1, src, (size_t)n1);
    g_world_ui.rumor_line1[n1] = '\0';
    const char *p2 = src + split;
    while (*p2 == ' ') p2++;
    snprintf(g_world_ui.rumor_line2, sizeof(g_world_ui.rumor_line2), "%s", p2);
}

void world_ui_init(void) {
    memset(&g_world_ui, 0, sizeof(g_world_ui));
    g_world_ui.nearest_port = -1;
    g_world_ui.dockable_port = -1;
    g_world_ui.hail_fleet_idx = -1;
    g_world_ui.port_idx = 0;
    for (int i = 0; i < CHART_WAKE_LEN; i++) {
        g_world_ui.wake_x[i] = g_world.px;
        g_world_ui.wake_z[i] = g_world.pz;
    }
    g_strat_cache_valid = false;
}

void world_ui_invalidate_chart_cache(void) {
    g_strat_cache_valid = false;
}

void world_ui_set_toast(const char *msg) {
    snprintf(g_world_ui.toast_msg, sizeof(g_world_ui.toast_msg), "%s", msg ? msg : "");
    g_world_ui.toast_timer = 2.6f;
}

void world_ui_tick(float dt) {
    g_world_ui.anim_time += dt;
    if (g_world_ui.toast_timer > 0.0f) g_world_ui.toast_timer -= dt;
}

void world_ui_record_wake(float dt) {
    g_world_ui.wake_timer += dt;
    if (g_world_ui.wake_timer >= 0.14f) {
        g_world_ui.wake_timer = 0.0f;
        g_world_ui.wake_head = (g_world_ui.wake_head + 1) % CHART_WAKE_LEN;
        g_world_ui.wake_x[g_world_ui.wake_head] = g_world.px;
        g_world_ui.wake_z[g_world_ui.wake_head] = g_world.pz;
    }
}

void world_ui_open_port(int port_idx, const VoxelShip *player) {
    g_world_ui.port_idx = clampi(port_idx, 0, g_world.port_count - 1);
    g_world_ui.tab = PORT_TAB_MARKET;
    g_world_ui.cursor = 0;
    g_world_ui.hail_fleet_idx = -1;
    g_world_ui.strategic_map_open = false;
    g_world_ui.req_set_sail = false;
    g_world_ui.req_res_change = false;
    g_world_ui.req_new_world = false;
    if (player) {
        g_world_ui.preview_ship  = player->ship_class;
        g_world_ui.preview_paint = player->style.paint;
        g_world_ui.preview_sail  = player->style.sail_tint;
    }
    char rbuf[112];
    world_get_rumor(g_world_ui.port_idx, rbuf, sizeof(rbuf));
    wrap_rumor(rbuf);
}

void world_ui_open_hail(int fleet_idx) {
    if (fleet_idx < 0 || fleet_idx >= WORLD_MAX_FLEETS || !g_world.fleets[fleet_idx].active) return;
    g_world_ui.hail_fleet_idx = fleet_idx;
    g_world_ui.hail_cursor = world_is_fleet_hostile(&g_world.fleets[fleet_idx]) ? 0 : 2;
    g_world_ui.req_attack_fleet = false;
    g_world_ui.strategic_map_open = false;
}

/* ==================== SPYGLASS HAIL CARD INTERACTION ==================== */
void world_ui_hail_handle_action(UiAction act, const VoxelShip *player) {
    int fi = g_world_ui.hail_fleet_idx;
    if (fi < 0 || fi >= WORLD_MAX_FLEETS || !g_world.fleets[fi].active) {
        g_world_ui.hail_fleet_idx = -1;
        return;
    }
    OverworldFleet *f = &g_world.fleets[fi];

    if (act == UI_ACT_UP) {
        g_world_ui.hail_cursor = (g_world_ui.hail_cursor + 3) % 4;
        return;
    }
    if (act == UI_ACT_DOWN) {
        g_world_ui.hail_cursor = (g_world_ui.hail_cursor + 1) % 4;
        return;
    }
    if (act == UI_ACT_BACK) {
        /* Sail past cleanly with generous 14s grace cooldown! */
        f->cooldown = 14.0f;
        g_world_ui.hail_fleet_idx = -1;
        world_ui_set_toast("HELM AWAY! SAILING PAST...");
        return;
    }
    if (act != UI_ACT_CONFIRM) return;

    int cur = g_world_ui.hail_cursor;
    if (cur == 0) {
        /* ATTACK! -> Launch 3D Multi-Ship Battle */
        g_world_ui.req_attack_fleet = true;
        g_world_ui.req_attack_fleet_idx = fi;
        g_world_ui.hail_fleet_idx = -1;
    } else if (cur == 1) {
        /* DEMAND SURRENDER! Intimidation check: player guns/crew/rank vs target! */
        int p_guns = 8, p_crew = 40;
        float p_spd = 8.0f;
        if (player) ship_class_stats(player->ship_class, &p_guns, &p_crew, &p_spd);
        int e_guns = 6, e_crew = 35;
        float e_spd = 7.0f;
        ship_class_stats(f->lead_class, &e_guns, &e_crew, &e_spd);

        int player_might = p_guns * 3 + g_world.rank * 6 + (player ? (player->crew / 3) : 12);
        int enemy_might  = e_guns * 3 * f->ship_count + (f->kind == FLEET_MERCHANT ? -14 : 18);

        if (f->kind != FLEET_SILVER_TRAIN && player_might >= enemy_might) {
            int tribute = (f->gold_cargo * 65) / 100;
            if (tribute < 120) tribute = 120;
            g_world.gold += tribute;
            int free_c = world_cargo_cap(player) - world_cargo_used();
            int take_g = clampi(f->good_qty / 2, 0, free_c);
            if (take_g > 0) g_world.cargo[f->main_good] += take_g;
            world_on_attack_faction(f->faction, false);
            f->cooldown = 20.0f;
            g_world_ui.hail_fleet_idx = -1;
            char msg[48];
            snprintf(msg, sizeof(msg), "%s SURRENDERED! +%dG!", f->name, tribute);
            world_ui_set_toast(msg);
            aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
        } else {
            /* They refuse & open gunports -> 3D Battle! */
            world_ui_set_toast("THEY REFUSE! CLEAR FOR ACTION!");
            g_world_ui.req_attack_fleet = true;
            g_world_ui.req_attack_fleet_idx = fi;
            g_world_ui.hail_fleet_idx = -1;
        }
    } else if (cur == 2) {
        /* HAIL FOR NEWS */
        if (world_is_fleet_hostile(f)) {
            world_ui_set_toast("HOSTILE SHIP IGNORES YOUR HAIL!");
        } else {
            char rbuf[96];
            int near_p = (g_world_ui.nearest_port >= 0) ? g_world_ui.nearest_port : 0;
            world_get_rumor(near_p, rbuf, sizeof(rbuf));
            /* Compact rumor into toast */
            char tbuf[48];
            snprintf(tbuf, sizeof(tbuf), "%.44s", rbuf);
            world_ui_set_toast(tbuf);
            f->cooldown = 14.0f;
            g_world_ui.hail_fleet_idx = -1;
        }
    } else {
        /* SAIL PAST / EVADE */
        f->cooldown = 14.0f;
        g_world_ui.hail_fleet_idx = -1;
        world_ui_set_toast("SAILED CLEAR OF FLEET!");
    }
}

/* ==================== FULL-CARIBBEAN STRATEGIC PARCHMENT MAP (Y OVERLAY) ==================== */
static inline int strat_sx(float wx) { return 10 + (int)((wx / WORLD_SIZE_X) * 300.0f); }
static inline int strat_sy(float wz) { return 214 - (int)((wz / WORLD_SIZE_Z) * 188.0f); }

static void build_strat_cache(void) {
    const int W = 320, H = 240;
    for (int y = 0; y < H; y++) {
        float vy = ((float)y - 120.0f) / 120.0f;
        for (int x = 0; x < W; x++) {
            float vx = ((float)x - 160.0f) / 160.0f;
            float vig = vx * vx * 0.52f + vy * vy * 0.62f;
            int grain = (((x * 13 ^ y * 29) + (x + y) * 7) & 15) - 7;
            float stain = sinf((float)x * 0.042f + cosf((float)y * 0.036f)) * 4.5f;
            g_strat_cache[y * W + x] = rgb565_pack(
                (int)(226.0f - vig * 34.0f + stain) + (grain >> 1),
                (int)(204.0f - vig * 36.0f + stain * 0.8f) + (grain >> 1),
                (int)(158.0f - vig * 34.0f + stain * 0.5f) + (grain >> 2));
        }
    }

    rgb565_t ink_dk  = rgb565_pack( 62,  42,  24);
    rgb565_t ink_lt  = rgb565_pack(154, 126,  84);
    rgb565_t cream   = rgb565_pack(242, 228, 190);
    rgb565_t rhumb_c = rgb565_pack(178, 152, 110);

    for (int x = 6; x <= 313; x++) {
        rgb565_t chk = ((x >> 3) & 1) ? ink_dk : cream;
        wpx(g_strat_cache, W, H, W, x, 21, ink_dk); wpx(g_strat_cache, W, H, W, x, 22, chk); wpx(g_strat_cache, W, H, W, x, 23, ink_dk);
        wpx(g_strat_cache, W, H, W, x, 216, ink_dk); wpx(g_strat_cache, W, H, W, x, 217, chk); wpx(g_strat_cache, W, H, W, x, 218, ink_dk);
    }
    for (int y = 21; y <= 218; y++) {
        rgb565_t chk = ((y >> 3) & 1) ? ink_dk : cream;
        wpx(g_strat_cache, W, H, W, 6, y, ink_dk); wpx(g_strat_cache, W, H, W, 7, y, chk); wpx(g_strat_cache, W, H, W, 8, y, ink_dk);
        wpx(g_strat_cache, W, H, W, 311, y, ink_dk); wpx(g_strat_cache, W, H, W, 312, y, chk); wpx(g_strat_cache, W, H, W, 313, y, ink_dk);
    }

    static const int hubs[2][2] = { { 104, 126 }, { 232, 116 } };
    for (int hi = 0; hi < 2; hi++) {
        for (int a = 0; a < 16; a++) {
            float ang = (float)a * (TWO_PI_F / 16.0f);
            wline(g_strat_cache, W, H, W, hubs[hi][0], hubs[hi][1],
                  clampi(hubs[hi][0] + (int)(cosf(ang) * 210.0f), 9, 310),
                  clampi(hubs[hi][1] + (int)(sinf(ang) * 170.0f), 24, 215), rhumb_c, true);
        }
    }

    /* Paint all 20 ports + 12 uncharted cays scaled neatly across the 10 km Caribbean */
    rgb565_t shoal_c = rgb565_pack(134, 186, 172);
    rgb565_t land_c  = rgb565_pack( 96, 146,  82);
    rgb565_t coast_c = rgb565_pack( 72,  52,  32);

    for (int i = 0; i < g_world.island_count; i++) {
        const WorldPort *p = &g_world.ports[i];
        int cx = strat_sx(p->x), cy = strat_sy(p->z);
        float br = p->is_port ? clampf(p->radius_m * 0.036f, 4.2f, 8.2f) : 2.6f;
        int box = (int)br + 4;
        for (int dy = -box; dy <= box; dy++) {
            int py = cy + dy;
            if (py < 24 || py > 215) continue;
            for (int dx = -box; dx <= box; dx++) {
                int px = cx + dx;
                if (px < 9 || px > 310) continue;
                float d = sqrtf((float)(dx * dx + dy * dy));
                if (d < br - 0.6f) g_strat_cache[py * W + px] = land_c;
                else if (d < br + 0.4f) g_strat_cache[py * W + px] = coast_c;
                else if (d < br + 2.6f && ((px + py) & 1) == 0) g_strat_cache[py * W + px] = shoal_c;
            }
        }
    }

    hud_draw_text(g_strat_cache, W, H, W, 13, 205,
                  (g_world.world_seed == 0) ? "STRATEGIC CHART 1670" : "UNCHARTED SEAS CHART",
                  ink_lt, rgb565_pack(234, 214, 170));

    g_strat_cache_seed = g_world.world_seed;
    g_strat_cache_valid = true;
}

static void draw_strategic_map(rgb565_t *fb, int w, int h, int stride, const VoxelShip *player) {
    if (!g_strat_cache_valid || g_strat_cache_seed != g_world.world_seed) build_strat_cache();
    for (int y = 0; y < h && y < 240; y++) {
        memcpy(fb + y * stride, g_strat_cache + y * 320, (size_t)(w < 320 ? w : 320) * sizeof(rgb565_t));
    }

    rgb565_t gold   = rgb565_pack(250, 212,  92);
    rgb565_t cream  = rgb565_pack(248, 240, 216);
    rgb565_t sepia  = rgb565_pack( 46,  26,  14);
    rgb565_t ink_sh = rgb565_pack(238, 220, 178);
    rgb565_t shadow = rgb565_pack( 18,  11,   6);
    rgb565_t red_h  = rgb565_pack(214,  44,  36);

    /* Port faction pins & short crisp labels for major ports */
    for (int i = 0; i < g_world.port_count; i++) {
        const WorldPort *p = &g_world.ports[i];
        int cx = strat_sx(p->x), cy = strat_sy(p->z);
        rgb565_t fc = (p->faction == FACTION_ENGLAND) ? red_h :
                      (p->faction == FACTION_SPAIN)   ? gold :
                      (p->faction == FACTION_FRANCE)  ? rgb565_pack(48, 102, 212) :
                      (p->faction == FACTION_HOLLAND) ? rgb565_pack(234, 128, 34) :
                                                        rgb565_pack(24, 24, 30);
        wfill(fb, w, h, stride, cx - 3, cy - 3, 6, 5, rgb565_pack(32, 20, 12));
        wfill(fb, w, h, stride, cx - 2, cy - 2, 4, 3, fc);
        /* Show clean short labels on major capitals & nearby ports to keep 20-port overview legible! */
        if (p->wealth >= 3 || p->faction == FACTION_PIRATES || i == g_world_ui.nearest_port) {
            int tw = (int)strlen(p->name) * 6;
            int lx = clampi(cx - tw / 2, 10, 308 - tw);
            int ly = (cy + 8 < 204) ? (cy + 6) : (cy - 12);
            hud_draw_text(fb, w, h, stride, lx, ly, p->name, (i == g_world_ui.nearest_port) ? red_h : sepia, ink_sh);
        }
    }

    /* Silver Train sighting marker */
    if (g_world.fleets[0].active) {
        int sx = strat_sx(g_world.fleets[0].x), sy = strat_sy(g_world.fleets[0].z);
        wfill(fb, w, h, stride, sx - 2, sy - 2, 5, 5, gold);
        wpx(fb, w, h, stride, sx, sy, red_h);
    }

    /* Pulsing Player Pin & Heading Arrow! */
    int px = strat_sx(g_world.px), py = strat_sy(g_world.pz);
    int pulse = ((int)(g_world_ui.anim_time * 4.0f) & 1) ? 6 : 5;
    for (int dy = -pulse; dy <= pulse; dy++) {
        for (int dx = -pulse; dx <= pulse; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 >= (pulse - 1) * (pulse - 1) && d2 <= pulse * pulse + 1) {
                wpx(fb, w, h, stride, px + dx, py + dy, red_h);
            }
        }
    }
    wfill(fb, w, h, stride, px - 2, py - 2, 5, 5, gold);
    wline(fb, w, h, stride, px, py,
          px + (int)(sinf(g_world.pyaw) * 11.0f),
          py - (int)(cosf(g_world.pyaw) * 11.0f), red_h, false);

    /* Top & Bottom Carved-Oak Bars */
    hud_draw_oak_plaque(fb, w, h, stride, 2, 2, w - 4, 18);
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "CARIBBEAN OVERVIEW  %s %d %d  %dG",
             month_abbr(g_world.month), g_world.day, g_world.year, g_world.gold);
    hud_draw_text(fb, w, h, stride, 10, 7, hdr, gold, shadow);

    hud_draw_oak_plaque(fb, w, h, stride, 2, h - 19, w - 4, 17);
    hud_draw_text(fb, w, h, stride, 10, h - 14,
                  "Y/B:RETURN TO SAILING  SEL:3D SEA  20 PORTS", cream, shadow);
    (void)player;
}

/* ==================== VIVID SCROLLING TOP-DOWN PIRATES! / M&B OVERWORLD ==================== */
#define OW_SCALE 0.068f  /* ~14.7m/px -> 4.7 km x 2.9 km visible sea around centered player! */

static void draw_topdown_ship(rgb565_t *fb, int w, int h, int stride, int cx, int cy, float yaw,
                              rgb565_t hull_c, rgb565_t sail_c, rgb565_t trim_c, bool is_player, bool is_silver) {
    float fx = sinf(yaw), fy = -cosf(yaw);   /* Forward screen vector (+Z world = -Y screen) */
    float rx = cosf(yaw), ry =  sinf(yaw);   /* Starboard screen vector */
    rgb565_t ink = rgb565_pack(22, 16, 12);

    if (is_player || is_silver) {
        int rad = is_player ? 12 : 9;
        rgb565_t halo = is_player ? rgb565_pack(255, 224, 96) : rgb565_pack(255, 194, 52);
        for (int a = 0; a < 24; a++) {
            float ang = (float)a * (TWO_PI_F / 24.0f) + g_world_ui.anim_time * 1.2f;
            int hx = cx + (int)(cosf(ang) * (float)rad);
            int hy = cy + (int)(sinf(ang) * (float)rad);
            wpx(fb, w, h, stride, hx, hy, halo);
        }
    }

    /* Rotated elongated wooden warship hull! */
    int hlen = is_player ? 7 : 5;
    int hwid = is_player ? 3 : 2;
    for (int f = -hlen; f <= hlen; f++) {
        float taper = 1.0f - (fabsf((float)f) / (float)(hlen + 1));
        int hw = (int)((float)hwid * (0.45f + 0.65f * taper) + 0.5f);
        for (int s = -hw; s <= hw; s++) {
            int px = cx + (int)(fx * (float)f + rx * (float)s + 0.5f);
            int py = cy + (int)(fy * (float)f + ry * (float)s + 0.5f);
            bool edge = (abs(s) == hw || abs(f) == hlen);
            wpx(fb, w, h, stride, px, py, edge ? ink : hull_c);
        }
    }

    /* Billowing transverse square sails across main & fore masts! */
    int sw = is_player ? 6 : 4;
    for (int m = 0; m < (is_player ? 2 : 1); m++) {
        float mf = (m == 0) ? 1.5f : -2.2f;
        for (int s = -sw; s <= sw; s++) {
            float belly = (1.0f - (float)(s * s) / (float)(sw * sw + 2)) * 2.1f;
            for (int t = 0; t <= 1; t++) {
                float fl = mf + belly + (float)t * 0.7f;
                int px = cx + (int)(fx * fl + rx * (float)s + 0.5f);
                int py = cy + (int)(fy * fl + ry * (float)s + 0.5f);
                wpx(fb, w, h, stride, px, py, (t == 0) ? sail_c : rgb565_pack(205, 198, 178));
            }
        }
    }

    /* Crisp bow heading arrow for Player (or faction pennant dot for AI fleets) */
    if (is_player) {
        int bx0 = cx + (int)(fx * 9.0f);
        int by0 = cy + (int)(fy * 9.0f);
        int bx1 = cx + (int)(fx * 16.0f);
        int by1 = cy + (int)(fy * 16.0f);
        wline(fb, w, h, stride, bx0, by0, bx1, by1, trim_c, false);
        wpx(fb, w, h, stride, bx1 + 1, by1, rgb565_pack(255, 232, 110));
        wpx(fb, w, h, stride, bx1, by1 + 1, rgb565_pack(255, 232, 110));
    } else {
        wfill(fb, w, h, stride, cx - 1, cy - 1, 3, 3, trim_c);
    }
}

static void draw_spyglass_hail_modal(rgb565_t *fb, int w, int h, int stride, const VoxelShip *player) {
    int fi = g_world_ui.hail_fleet_idx;
    if (fi < 0 || fi >= WORLD_MAX_FLEETS || !g_world.fleets[fi].active) return;
    const OverworldFleet *f = &g_world.fleets[fi];

    rgb565_t gold    = rgb565_pack(250, 212,  92);
    rgb565_t cream   = rgb565_pack(248, 240, 216);
    rgb565_t sepia   = rgb565_pack( 46,  26,  14);
    rgb565_t ink_sh  = rgb565_pack(240, 222, 180);
    rgb565_t shadow  = rgb565_pack( 18,  11,   6);
    rgb565_t green_b = rgb565_pack( 96, 238, 126);
    rgb565_t red_b   = rgb565_pack(242,  84,  68);
    rgb565_t row_hi  = rgb565_pack(104,  58,  28);

    int mw = 252, mh = 152;
    int mx = (w - mw) / 2, my = (h - mh) / 2;
    hud_draw_oak_plaque(fb, w, h, stride, mx, my, mw, mh);
    hud_draw_parchment_scroll(fb, w, h, stride, mx + 12, my + 7, mw - 24, 16);
    hud_draw_text(fb, w, h, stride, mx + 64, my + 12, "SAIL HO! SPYGLASS", sepia, ink_sh);

    /* Fleet Crest, Flag, Class, Attitude & Cargo Intel */
    hud_draw_faction_flag(fb, w, h, stride, mx + 14, my + 30, (int)f->faction, false);
    hud_draw_text(fb, w, h, stride, mx + 31, my + 31, f->name, gold, shadow);

    bool hostile = world_is_fleet_hostile(f);
    hud_draw_text(fb, w, h, stride, mx + 178, my + 31, hostile ? "HOSTILE!" : "NEUTRAL", hostile ? red_b : green_b, shadow);

    int eguns = 6, ecrew = 40; float espd = 7.0f;
    ship_class_stats(f->lead_class, &eguns, &ecrew, &espd);
    char l1[48], l2[48];
    snprintf(l1, sizeof(l1), "%d SHIP%s - %s (%d GUNS)",
             f->ship_count, (f->ship_count > 1) ? "S" : "", ship_class_name(f->lead_class), eguns * f->ship_count);
    snprintf(l2, sizeof(l2), "CARGO: %s  EST. GOLD: %dG", good_name(f->main_good), f->gold_cargo);
    hud_draw_text(fb, w, h, stride, mx + 14, my + 44, l1, cream, shadow);
    hud_draw_text(fb, w, h, stride, mx + 14, my + 55, l2, rgb565_pack(152, 232, 248), shadow);

    /* 4 Tactical Choices on Illuminated Parchment Box */
    hud_draw_parchment_scroll(fb, w, h, stride, mx + 10, my + 67, mw - 20, 68);
    static const char *k_opts[4] = {
        "ATTACK! (3D NAVAL BATTLE)",
        "DEMAND SURRENDER & TRIBUTE",
        "HAIL FOR NEWS & RUMORS",
        "SAIL PAST PEACEFULLY"
    };
    for (int i = 0; i < 4; i++) {
        int ry = my + 74 + i * 14;
        bool sel = (i == g_world_ui.hail_cursor);
        if (sel) {
            wfill(fb, w, h, stride, mx + 18, ry - 2, mw - 36, 12, row_hi);
            hud_draw_text(fb, w, h, stride, mx + 20, ry, ">", gold, shadow);
        }
        hud_draw_text(fb, w, h, stride, mx + 29, ry, k_opts[i], sel ? cream : sepia, sel ? shadow : ink_sh);
    }
    hud_draw_text(fb, w, h, stride, mx + 24, my + mh - 12, "UP/DN:CHOOSE  A:CONFIRM  B:SAIL PAST", gold, shadow);
    (void)player;
}

void world_ui_draw_overworld(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg) {
    (void)gpu_drew_bg;
    const VoxelShip *player = (const VoxelShip *)user;

    if (g_world_ui.strategic_map_open) {
        draw_strategic_map(fb, w, h, stride, player);
        return;
    }

    const int cx_scr = w / 2;
    const int cy_scr = h / 2;
    const float cam_x = g_world.px;
    const float cam_z = g_world.pz;

    /* 1. Vivid Scrolling Caribbean Blue Sea subtly responding to 24h Day/Night & Storm Fronts! */
    int ox = (int)(cam_x * OW_SCALE);
    int oz = (int)(cam_z * OW_SCALE);
    int anim_f = (int)(g_world_ui.anim_time * 9.0f);
    float hr = g_world.time_of_day;
    bool is_night = (hr < 5.8f || hr > 19.2f);
    bool is_dusk  = (!is_night && (hr < 7.2f || hr > 17.2f));
    int st_dim    = (int)(g_world.storm_intensity * 26.0f);

    for (int y = 20; y < h - 19; y++) {
        int r_base = 12 + (y * 10) / h + (is_dusk ? 18 : 0) - (is_night ? 8 : 0);
        int g_base = 56 + (y * 36) / h - (is_night ? 24 : 0) - (st_dim >> 1);
        int b_base = 114 + (y * 42) / h - (is_night ? 40 : 0) - st_dim;
        rgb565_t sea_c = rgb565_pack(r_base, g_base, b_base);
        rgb565_t crest = rgb565_pack(r_base + 40, g_base + 50, b_base + 52);
        rgb565_t foam  = rgb565_pack(166, 224, 240);

        rgb565_t *row = fb + y * stride;
        int wz_px = oz + (cy_scr - y);
        bool wave_row = ((wz_px & 15) == 0);
        for (int x = 0; x < w; x++) {
            int wx_px = ox + (x - cx_scr);
            if (wave_row && (((wx_px + (wz_px >> 1) + anim_f) & 31) < 5)) {
                row[x] = (((wx_px + anim_f) & 31) == 2) ? foam : crest;
            } else {
                row[x] = sea_c;
            }
        }
    }

    /* 2. Drifting Trade-Wind Ribbons across the ocean so wind direction is effortless to read! */
    float wdx = sinf(g_world.wind_yaw), wdy = -cosf(g_world.wind_yaw);
    rgb565_t wind_c = rgb565_pack(112, 186, 224);
    for (int i = 0; i < 14; i++) {
        float t = fmodf(g_world_ui.anim_time * 24.0f + (float)i * 37.0f, 320.0f);
        int sx = ((int)(t * wdx + (float)(i * 73)) % w + w) % w;
        int sy = 24 + (((int)(t * wdy + (float)(i * 47)) % (h - 48) + (h - 48)) % (h - 48));
        wline(fb, w, h, stride, sx, sy, sx + (int)(wdx * 12.0f), sy + (int)(wdy * 12.0f), wind_c, true);
    }

    /* 3. Render Visible Sculpted Caribbean Islands (Turquoise Reefs + Beaches + Emerald Hills + Forts!) */
    rgb565_t reef_c  = rgb565_pack( 34, 168, 178);
    rgb565_t shallow = rgb565_pack( 62, 198, 192);
    rgb565_t sand_c  = rgb565_pack(236, 212, 146);
    rgb565_t grass_c = rgb565_pack( 66, 152,  64);
    rgb565_t hill_c  = rgb565_pack( 42, 118,  48);
    rgb565_t peak_c  = rgb565_pack(124, 118, 104);
    rgb565_t coast_c = rgb565_pack( 46,  38,  26);
    rgb565_t fort_c  = rgb565_pack(204, 192, 166);
    rgb565_t roof_c  = rgb565_pack(198,  66,  44);
    rgb565_t gold    = rgb565_pack(250, 212,  92);
    rgb565_t cream   = rgb565_pack(248, 240, 216);
    rgb565_t shadow  = rgb565_pack( 14,  20,  30);
    rgb565_t green_h = rgb565_pack( 96, 238, 126);
    rgb565_t red_h   = rgb565_pack(242,  82,  66);

    for (int i = 0; i < g_world.island_count; i++) {
        const WorldPort *p = &g_world.ports[i];
        int sx = cx_scr + (int)((p->x - cam_x) * OW_SCALE);
        int sy = cy_scr - (int)((p->z - cam_z) * OW_SCALE);
        float pr = p->radius_m * OW_SCALE;
        int box = (int)(pr * 1.58f) + 8;
        if (sx + box < 0 || sx - box >= w || sy + box < 20 || sy - box >= h - 19) continue;

        /* Render exact 5-morphology island silhouette via shared world_island_coast_r()! */
        for (int dy = -box; dy <= box; dy++) {
            int py = sy + dy;
            if (py < 20 || py >= h - 19) continue;
            rgb565_t *row = fb + py * stride;
            for (int dx = -box; dx <= box; dx++) {
                int px = sx + dx;
                if ((unsigned)px >= (unsigned)w) continue;
                float dist = sqrtf((float)(dx * dx + dy * dy));
                /* Compass angle: +dx = +X(East), -dy = +Z(North) -> matches 3D terrain 1:1! */
                float c_ang = atan2f((float)dx, (float)(-dy));
                float rl = world_island_coast_r(p, c_ang) * OW_SCALE;

                if (dist < rl * 0.34f && pr > 8.5f && p->shape_type != ISL_SHAPE_ATOLL) row[px] = peak_c;
                else if (dist < rl * 0.62f)                row[px] = hill_c;
                else if (dist < rl - 2.1f)                 row[px] = grass_c;
                else if (dist < rl - 0.7f)                 row[px] = sand_c;
                else if (dist < rl + 0.4f)                 row[px] = coast_c;
                else if (dist < rl + 2.8f)                 row[px] = shallow;
                else if (dist < rl + 5.6f && ((px + py) & 1) == 0) row[px] = reef_c;
            }
        }

        /* Harbor Fortress anchored right at bay coastline + Flag + Port Name */
        if (p->is_port) {
            float bay_r = world_island_coast_r(p, p->harbor_ang) * OW_SCALE;
            int hx = sx + (int)(sinf(p->harbor_ang) * (bay_r * 0.85f));
            int hy = sy - (int)(cosf(p->harbor_ang) * (bay_r * 0.85f));
            wfill(fb, w, h, stride, hx - 3, hy - 2, 7, 5, fort_c);
            wfill(fb, w, h, stride, hx - 2, hy - 3, 5, 2, roof_c);

            if (i == g_world_ui.dockable_port) {
                int dr = (int)(pr * 1.45f) + 6;
                for (int a = 0; a < 28; a++) {
                    float ang = (float)a * (TWO_PI_F / 28.0f) + g_world_ui.anim_time * 1.5f;
                    wpx(fb, w, h, stride, sx + (int)(cosf(ang) * (float)dr),
                        sy + (int)(sinf(ang) * (float)dr), green_h);
                }
            }

            int top_r = (int)(world_island_coast_r(p, 0.0f) * OW_SCALE);
            int bot_r = (int)(world_island_coast_r(p, PI_F) * OW_SCALE);
            hud_draw_faction_flag(fb, w, h, stride, sx - 6, sy - top_r - 11, (int)p->faction, false);
            int tw = (int)strlen(p->name) * 6;
            int lx = clampi(sx - tw / 2, 4, w - 4 - tw);
            int ly = clampi(sy + bot_r + 5, 24, h - 28);
            hud_draw_text(fb, w, h, stride, lx, ly, p->name,
                          (i == g_world_ui.dockable_port) ? green_h : gold, shadow);
        } else {
            int bot_r = (int)(world_island_coast_r(p, PI_F) * OW_SCALE);
            int tw = (int)strlen(p->name) * 6;
            int lx = clampi(sx - tw / 2, 4, w - 4 - tw);
            int ly = clampi(sy + bot_r + 4, 24, h - 28);
            hud_draw_text(fb, w, h, stride, lx, ly, p->name, rgb565_pack(184, 224, 214), shadow);
        }
    }

    /* 3.5 Subtle Persistent Living-Ocean Cues on Overworld (Whale Spouts, Unlooted Wrecks & Fish Banks!) */
    {
        rgb565_t spout_c = rgb565_pack(214, 240, 255);
        rgb565_t wreck_c = rgb565_pack(224, 168,  84);
        rgb565_t bank_c  = rgb565_pack(118, 232, 224);
        int today = (g_world.year - 1670) * 360 + (g_world.month - 1) * 30 + g_world.day;
        int blink = ((int)(g_world_ui.anim_time * 3.0f)) & 1;

        for (int i = 0; i < WORLD_MAX_WHALES; i++) {
            const WorldWhalePod *wp = &g_world.whales[i];
            if (!wp->active) continue;
            int wx = cx_scr + (int)((wp->x - cam_x) * OW_SCALE);
            int wy = cy_scr - (int)((wp->z - cam_z) * OW_SCALE);
            if (wx < 4 || wx >= w - 4 || wy < 23 || wy >= h - 22) continue;
            /* Tiny twin misty whale-spout V over a dark indigo ripple */
            wpx(fb, w, h, stride, wx, wy, rgb565_pack(36, 52, 74));
            wpx(fb, w, h, stride, wx - 1, wy - 1, spout_c);
            wpx(fb, w, h, stride, wx + 1, wy - 1, spout_c);
            if (blink) {
                wpx(fb, w, h, stride, wx - 2, wy - 2, spout_c);
                wpx(fb, w, h, stride, wx + 2, wy - 2, spout_c);
            }
        }
        for (int i = 0; i < WORLD_MAX_WRECKS; i++) {
            const WorldWreckSite *wr = &g_world.wrecks[i];
            if (!wr->active || wr->looted) continue;
            int wx = cx_scr + (int)((wr->x - cam_x) * OW_SCALE);
            int wy = cy_scr - (int)((wr->z - cam_z) * OW_SCALE);
            if (wx < 4 || wx >= w - 4 || wy < 23 || wy >= h - 22) continue;
            /* Tiny crossed amber shipwreck/flotsam spar */
            wpx(fb, w, h, stride, wx, wy, wreck_c);
            wpx(fb, w, h, stride, wx - 1, wy - 1, wreck_c);
            wpx(fb, w, h, stride, wx + 1, wy + 1, wreck_c);
            wpx(fb, w, h, stride, wx + 1, wy - 1, wreck_c);
            wpx(fb, w, h, stride, wx - 1, wy + 1, wreck_c);
        }
        for (int i = 0; i < WORLD_MAX_SHOALS; i++) {
            const WorldFishBank *fbk = &g_world.shoals[i];
            if (!fbk->active || today < fbk->depleted_until_day) continue;
            int wx = cx_scr + (int)((fbk->x - cam_x) * OW_SCALE);
            int wy = cy_scr - (int)((fbk->z - cam_z) * OW_SCALE);
            if (wx < 4 || wx >= w - 4 || wy < 23 || wy >= h - 22) continue;
            /* Subtle shimmering silver-aqua fish shoal ring */
            wpx(fb, w, h, stride, wx - 2, wy, bank_c);
            wpx(fb, w, h, stride, wx + 2, wy, bank_c);
            wpx(fb, w, h, stride, wx, wy - 1, bank_c);
            wpx(fb, w, h, stride, wx, wy + 1, bank_c);
        }
    }

    /* 4. Swirling Tropical Storm Fronts */
    for (int s = 0; s < WORLD_MAX_STORMS; s++) {
        int sx = cx_scr + (int)((g_world.storms[s].x - cam_x) * OW_SCALE);
        int sy = cy_scr - (int)((g_world.storms[s].z - cam_z) * OW_SCALE);
        int sr = (int)(g_world.storms[s].radius_m * OW_SCALE);
        if (sx + sr < 0 || sx - sr >= w || sy + sr < 20 || sy - sr >= h - 19) continue;
        for (int arm = 0; arm < 4; arm++) {
            float ba = g_world_ui.anim_time * 1.6f + (float)arm * (TWO_PI_F * 0.25f);
            for (int k = 4; k < sr; k += 2) {
                float a = ba + (float)k * 0.14f;
                int px = sx + (int)(cosf(a) * (float)k);
                int py = sy + (int)(sinf(a) * (float)k);
                if (py >= 20 && py < h - 19) {
                    wpx(fb, w, h, stride, px, py, (k & 2) ? rgb565_pack(212, 226, 242) : rgb565_pack(72, 96, 126));
                    wpx(fb, w, h, stride, px + 1, py, rgb565_pack(56, 76, 104));
                }
            }
        }
    }

    /* 5. Player Foamy White Wake Trail */
    rgb565_t wake_c = rgb565_pack(186, 236, 250);
    for (int i = 0; i < CHART_WAKE_LEN; i++) {
        int wx = cx_scr + (int)((g_world_ui.wake_x[i] - cam_x) * OW_SCALE);
        int wy = cy_scr - (int)((g_world_ui.wake_z[i] - cam_z) * OW_SCALE);
        if (wy >= 22 && wy < h - 21) {
            wpx(fb, w, h, stride, wx, wy, wake_c);
            wpx(fb, w, h, stride, wx + 1, wy, wake_c);
        }
    }

    /* 6. Visible Roaming Caribbean Fleets */
    for (int i = 0; i < WORLD_MAX_FLEETS; i++) {
        const OverworldFleet *f = &g_world.fleets[i];
        if (!f->active) continue;
        int fx = cx_scr + (int)((f->x - cam_x) * OW_SCALE);
        int fy = cy_scr - (int)((f->z - cam_z) * OW_SCALE);
        if (fx < -12 || fx > w + 12 || fy < 16 || fy > h - 14) continue;

        if (f->kind == FLEET_SILVER_TRAIN) {
            draw_topdown_ship(fb, w, h, stride, fx, fy, f->yaw,
                              rgb565_pack(134, 78, 34), rgb565_pack(255, 228, 96), red_h, false, true);
            hud_draw_text(fb, w, h, stride, clampi(fx - 18, 4, w - 42), clampi(fy - 16, 22, h - 30),
                          "SILVER", gold, shadow);
        } else if (f->kind == FLEET_PIRATE_RAIDER) {
            draw_topdown_ship(fb, w, h, stride, fx, fy, f->yaw,
                              rgb565_pack(62, 38, 22), rgb565_pack(36, 36, 44), red_h, false, false);
        } else if (f->kind == FLEET_NAVAL_PATROL) {
            rgb565_t trim = (f->faction == FACTION_ENGLAND) ? red_h :
                            (f->faction == FACTION_SPAIN)   ? gold :
                            (f->faction == FACTION_FRANCE)  ? rgb565_pack(58, 124, 240) :
                                                              rgb565_pack(242, 138, 38);
            draw_topdown_ship(fb, w, h, stride, fx, fy, f->yaw,
                              rgb565_pack(94, 58, 32), cream, trim, false, false);
        } else {
            draw_topdown_ship(fb, w, h, stride, fx, fy, f->yaw,
                              rgb565_pack(124, 82, 42), rgb565_pack(244, 236, 206), green_h, false, false);
        }
    }

    /* 7. Large Unmistakable Centered Player Flagship! */
    draw_topdown_ship(fb, w, h, stride, cx_scr, cy_scr, g_world.pyaw,
                      rgb565_pack(132, 74, 34), rgb565_pack(252, 244, 218), red_h, true, false);

    /* 8. Ornate Brass Trade-Wind Compass Rose (bottom-right) */
    hud_draw_compass_rose(fb, w, h, stride, w - 26, h - 42, 0.0f, g_world.wind_yaw);

    /* 9. Top Carved-Oak Cartographer Header (Date + 24h Clock + Gold + Nearest Port!) */
    hud_draw_oak_plaque(fb, w, h, stride, 2, 2, w - 4, 18);
    int hh = (int)g_world.time_of_day % 24;
    int mm = (int)((g_world.time_of_day - (float)(int)g_world.time_of_day) * 60.0f) % 60;
    char hdr[32];
    snprintf(hdr, sizeof(hdr), "%s %d %02d:%02d", month_abbr(g_world.month), g_world.day, hh, mm);
    hud_draw_text(fb, w, h, stride, 8, 7, hdr, cream, shadow);

    hud_draw_icon_coin(fb, w, h, stride, 92, 7);
    char gbuf[16];
    snprintf(gbuf, sizeof(gbuf), "%dG", g_world.gold);
    hud_draw_text(fb, w, h, stride, 101, 7, gbuf, gold, shadow);

    if (g_world_ui.dockable_port >= 0) {
        char db[32];
        snprintf(db, sizeof(db), "A:DOCK %s", g_world.ports[g_world_ui.dockable_port].name);
        hud_draw_text(fb, w, h, stride, 162, 7, db, green_h, shadow);
    } else if (g_world_ui.nearest_port >= 0) {
        char nb[36];
        snprintf(nb, sizeof(nb), "%s %.1FKM",
                 g_world.ports[g_world_ui.nearest_port].name,
                 g_world_ui.nearest_port_dist * 0.001f);
        hud_draw_text(fb, w, h, stride, 166, 7, nb, gold, shadow);
    }

    /* 10. Bottom Carved-Oak Controls Ribbon */
    hud_draw_oak_plaque(fb, w, h, stride, 2, h - 19, w - 4, 17);
    hud_draw_text(fb, w, h, stride, 9, h - 14,
                  "DPAD:SAIL  A:DOCK/HAIL  Y:MAP  SEL:3D  ST:MENU", cream, shadow);

    /* 11. Spyglass Hail Card Overlay (if active) */
    if (g_world_ui.hail_fleet_idx >= 0) {
        draw_spyglass_hail_modal(fb, w, h, stride, player);
    }

    /* 12. Proper START Pause Menu Overlay (if active) */
    if (g_world_ui.pause_overlay && g_world_ui.pause_overlay->open) {
        hud_draw_pause(fb, w, h, stride, g_world_ui.pause_overlay);
        return;
    }

    /* 13. Wax-Sealed Toast Overlay */
    if (g_world_ui.toast_timer > 0.0f && g_world_ui.toast_msg[0]) {
        int tw = (int)strlen(g_world_ui.toast_msg) * 6 + 24;
        if (tw > w - 16) tw = w - 16;
        int tx = (w - tw) / 2;
        hud_draw_parchment_scroll(fb, w, h, stride, tx, 26, tw, 15);
        hud_draw_text(fb, w, h, stride, tx + 12, 30, g_world_ui.toast_msg,
                      rgb565_pack(46, 26, 14), rgb565_pack(242, 224, 182));
    }
}

/* ==================== PORT TOWN INTERACTION LOGIC ==================== */
static int port_tab_row_count(PortTab tab) {
    switch (tab) {
        case PORT_TAB_MARKET:   return GOOD_COUNT;
        case PORT_TAB_SHIPYARD: return 7;
        case PORT_TAB_TAVERN:   return 4;
        case PORT_TAB_GOVERNOR: return 3;
        case PORT_TAB_CAPTAIN:  return 5;
        default: return 1;
    }
}

static int calc_repair_cost(const VoxelShip *p) {
    float missing = clampf(p->max_hull_hp - p->hull_hp, 0.0f, p->max_hull_hp);
    int sail_dmg = 0;
    for (int i = 0; i < p->sail_count; i++) sail_dmg += p->sail_damage[i];
    int cost = (int)(missing * 1.4f + 0.5f) + sail_dmg * 18;
    if ((missing > 0.5f || sail_dmg > 0) && cost < 15) cost = 15;
    return cost;
}

static int calc_ship_trade_cost(ShipClassId target_cls, const VoxelShip *p) {
    int price = ship_class_price(target_cls);
    int trade = (ship_class_price(p->ship_class) * 60) / 100;
    int net = price - trade;
    return (net < 100) ? 100 : net;
}

void world_ui_port_handle_action(UiAction act, VoxelShip *player, int cur_res_mode) {
    WorldPort *port = &g_world.ports[clampi(g_world_ui.port_idx, 0, g_world.port_count - 1)];
    int rows = port_tab_row_count(g_world_ui.tab);

    if (act == UI_ACT_BACK) {
        world_save_career(player);
        g_world_ui.req_set_sail = true;
        return;
    }
    if (act == UI_ACT_TAB_PREV) {
        g_world_ui.tab = (PortTab)(((int)g_world_ui.tab + PORT_TAB_COUNT - 1) % PORT_TAB_COUNT);
        g_world_ui.cursor = 0;
        return;
    }
    if (act == UI_ACT_TAB_NEXT) {
        g_world_ui.tab = (PortTab)(((int)g_world_ui.tab + 1) % PORT_TAB_COUNT);
        g_world_ui.cursor = 0;
        return;
    }
    if (act == UI_ACT_UP) {
        g_world_ui.cursor = (g_world_ui.cursor + rows - 1) % rows;
        return;
    }
    if (act == UI_ACT_DOWN) {
        g_world_ui.cursor = (g_world_ui.cursor + 1) % rows;
        return;
    }

    int cur = g_world_ui.cursor;

    if (g_world_ui.tab == PORT_TAB_MARKET) {
        GoodId g = (GoodId)clampi(cur, 0, GOOD_COUNT - 1);
        int price = port->prices[g];
        int cap = world_cargo_cap(player);
        int free_c = cap - world_cargo_used();

        if (act == UI_ACT_CONFIRM || act == UI_ACT_RIGHT) {
            int want = (act == UI_ACT_RIGHT) ? 5 : 1;
            int bought = 0;
            for (int k = 0; k < want; k++) {
                if (port->stock[g] > 0 && free_c > 0 && g_world.gold >= price) {
                    g_world.gold -= price;
                    port->stock[g]--;
                    g_world.cargo[g]++;
                    free_c--;
                    bought++;
                }
            }
            if (bought > 0) {
                char msg[48];
                snprintf(msg, sizeof(msg), "BOUGHT %d %s (-%dG)", bought, good_name(g), bought * price);
                world_ui_set_toast(msg);
                aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
            } else if (free_c <= 0) world_ui_set_toast("CARGO HOLD FULL!");
            else if (port->stock[g] <= 0) world_ui_set_toast("PORT OUT OF STOCK!");
            else world_ui_set_toast("NOT ENOUGH GOLD!");
        } else if (act == UI_ACT_LEFT || act == UI_ACT_ALT) {
            int sell_n = (act == UI_ACT_ALT) ? g_world.cargo[g] : ((g_world.cargo[g] > 0) ? 1 : 0);
            if (sell_n > 0) {
                int earn = sell_n * price;
                g_world.cargo[g] -= sell_n;
                port->stock[g] += sell_n;
                g_world.gold += earn;
                char msg[48];
                snprintf(msg, sizeof(msg), "SOLD %d %s (+%dG)", sell_n, good_name(g), earn);
                world_ui_set_toast(msg);
                aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
            } else world_ui_set_toast("NONE IN CARGO HOLD!");
        }
    } else if (g_world_ui.tab == PORT_TAB_SHIPYARD) {
        if (cur == 0 && act == UI_ACT_CONFIRM) {
            int cost = calc_repair_cost(player);
            if (cost == 0) world_ui_set_toast("SHIP ALREADY SHIPSHAPE!");
            else if (g_world.gold >= cost) {
                g_world.gold -= cost;
                ship_voxel_build(player, player->ship_class, &player->style, true);
                world_ui_set_toast("HULL & SAILS REPAIRED!");
                aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
            } else world_ui_set_toast("NOT ENOUGH GOLD!");
        } else if (cur == 1) {
            if (act == UI_ACT_LEFT)  g_world_ui.preview_ship = (ShipClassId)(((int)g_world_ui.preview_ship + SHIP_CLASS_COUNT - 1) % SHIP_CLASS_COUNT);
            if (act == UI_ACT_RIGHT) g_world_ui.preview_ship = (ShipClassId)(((int)g_world_ui.preview_ship + 1) % SHIP_CLASS_COUNT);
            if (act == UI_ACT_CONFIRM) {
                if (g_world_ui.preview_ship == player->ship_class) world_ui_set_toast("ALREADY COMMANDING THIS SHIP!");
                else {
                    int net = calc_ship_trade_cost(g_world_ui.preview_ship, player);
                    if (g_world.gold >= net) {
                        g_world.gold -= net;
                        ship_voxel_build(player, g_world_ui.preview_ship, &player->style, true);
                        char msg[48];
                        snprintf(msg, sizeof(msg), "NEW FLAGSHIP: %s!", ship_class_name(player->ship_class));
                        world_ui_set_toast(msg);
                        aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
                    } else world_ui_set_toast("NOT ENOUGH GOLD!");
                }
            }
        } else if (cur == 2) {
            if (act == UI_ACT_LEFT)  g_world_ui.preview_paint = (HullPaint)(((int)g_world_ui.preview_paint + PAINT_COUNT - 1) % PAINT_COUNT);
            if (act == UI_ACT_RIGHT) g_world_ui.preview_paint = (HullPaint)(((int)g_world_ui.preview_paint + 1) % PAINT_COUNT);
            if (act == UI_ACT_CONFIRM) {
                if (g_world_ui.preview_paint == player->style.paint) world_ui_set_toast("ALREADY PAINTED THIS COLOR!");
                else if (g_world.gold >= 50) {
                    g_world.gold -= 50;
                    player->style.paint = g_world_ui.preview_paint;
                    ship_voxel_build(player, player->ship_class, &player->style, true);
                    world_ui_set_toast("FRESH COAT OF HULL PAINT!");
                } else world_ui_set_toast("NEED 50G FOR PAINT!");
            }
        } else if (cur == 3) {
            if (act == UI_ACT_LEFT)  g_world_ui.preview_sail = (SailTint)(((int)g_world_ui.preview_sail + SAIL_TINT_COUNT - 1) % SAIL_TINT_COUNT);
            if (act == UI_ACT_RIGHT) g_world_ui.preview_sail = (SailTint)(((int)g_world_ui.preview_sail + 1) % SAIL_TINT_COUNT);
            if (act == UI_ACT_CONFIRM) {
                if (g_world_ui.preview_sail == player->style.sail_tint) world_ui_set_toast("ALREADY RIGGED THIS CANVAS!");
                else if (g_world.gold >= 40) {
                    g_world.gold -= 40;
                    player->style.sail_tint = g_world_ui.preview_sail;
                    ship_voxel_build(player, player->ship_class, &player->style, true);
                    world_ui_set_toast("NEW SAIL CANVAS RIGGED!");
                } else world_ui_set_toast("NEED 40G FOR SAILS!");
            }
        } else if (cur == 4 && act == UI_ACT_CONFIRM) {
            if (player->style.copper_bottom) world_ui_set_toast("COPPER ALREADY SHEATHED!");
            else if (g_world.gold >= 450) {
                g_world.gold -= 450;
                player->style.copper_bottom = true;
                ship_voxel_build(player, player->ship_class, &player->style, true);
                world_ui_set_toast("COPPER SHEATHED! +14% SPEED!");
            } else world_ui_set_toast("NEED 450G FOR COPPER!");
        } else if (cur == 5 && act == UI_ACT_CONFIRM) {
            if (player->style.reinforced_hull) world_ui_set_toast("IRON ARMOR ALREADY FITTED!");
            else if (g_world.gold >= 550) {
                g_world.gold -= 550;
                player->style.reinforced_hull = true;
                ship_voxel_build(player, player->ship_class, &player->style, true);
                world_ui_set_toast("IRON RIBS FITTED! +25% HULL!");
            } else world_ui_set_toast("NEED 550G FOR IRON ARMOR!");
        } else if (cur == 6 && act == UI_ACT_CONFIRM) {
            int need = player->max_crew - player->crew;
            if (need <= 0) world_ui_set_toast("CREW ALREADY AT FULL COMPLEMENT!");
            else {
                int hire = clampi(need, 0, port->recruits);
                int max_afford = g_world.gold / 12;
                if (hire > max_afford) hire = max_afford;
                if (hire > 0) {
                    g_world.gold -= hire * 12;
                    port->recruits -= hire;
                    player->crew += hire;
                    char msg[48];
                    snprintf(msg, sizeof(msg), "SIGNED %d SAILORS (-%dG)", hire, hire * 12);
                    world_ui_set_toast(msg);
                } else world_ui_set_toast("NO GOLD OR RECRUITS!");
            }
        }
    } else if (g_world_ui.tab == PORT_TAB_TAVERN) {
        if (cur == 0 && act == UI_ACT_CONFIRM) {
            int need = player->max_crew - player->crew;
            int hire = clampi(need, 0, (port->recruits < 10) ? port->recruits : 10);
            int afford = g_world.gold / 12;
            if (hire > afford) hire = afford;
            if (hire > 0) {
                g_world.gold -= hire * 12;
                port->recruits -= hire;
                player->crew += hire;
                char msg[48];
                snprintf(msg, sizeof(msg), "HIRED %d HANDS (-%dG)!", hire, hire * 12);
                world_ui_set_toast(msg);
            } else if (need <= 0) world_ui_set_toast("BERTHS ARE FULL!");
            else world_ui_set_toast("NEED 12G PER SAILOR!");
        } else if (cur == 1 && act == UI_ACT_CONFIRM) {
            if (g_world.gold >= 15) {
                g_world.gold -= 15;
                char rbuf[112];
                world_get_rumor(g_world_ui.port_idx, rbuf, sizeof(rbuf));
                wrap_rumor(rbuf);
                world_ui_set_toast("FRESH RUMOR FROM THE BARKEEP!");
            } else world_ui_set_toast("NEED 15G FOR A ROUND OF RUM!");
        } else if (cur == 2 && (act == UI_ACT_LEFT || act == UI_ACT_RIGHT || act == UI_ACT_CONFIRM)) {
            int dir = (act == UI_ACT_LEFT) ? -1 : 1;
            MusicMode nm = (MusicMode)(((int)music_get_mode() + dir + MUSIC_MODE_COUNT) % MUSIC_MODE_COUNT);
            music_set_mode(nm);
            g_world.saved_music_mode = (int)nm;
            world_ui_set_toast(music_mode_name(nm));
        } else if (cur == 3 && act == UI_ACT_CONFIRM) {
            world_save_career(player);
            world_ui_set_toast("CREW RESTED & LOG SAVED!");
        }
    } else if (g_world_ui.tab == PORT_TAB_GOVERNOR) {
        FactionId f = port->faction;
        if (cur == 0 && act == UI_ACT_CONFIRM) {
            if (g_world.rep[f] < 0) world_ui_set_toast("GOVERNOR REFUSES HOSTILE CAPTAIN!");
            else if (g_world.marque_faction == (int)f) world_ui_set_toast("ALREADY COMMISSIONED HERE!");
            else {
                g_world.marque_faction = (int)f;
                if (g_world.rep[f] < 20) g_world.rep[f] = 20;
                char msg[48];
                snprintf(msg, sizeof(msg), "LETTER OF MARQUE: %s!", faction_name(f));
                world_ui_set_toast(msg);
            }
        } else if (cur == 1 && act == UI_ACT_CONFIRM) {
            if (g_world.rep[f] >= 0) world_ui_set_toast("NO BOUNTY WITH THIS NATION!");
            else {
                int bribe = (-g_world.rep[f]) * 8;
                if (bribe < 150) bribe = 150;
                if (g_world.gold >= bribe) {
                    g_world.gold -= bribe;
                    g_world.rep[f] = 5;
                    world_ui_set_toast("ROYAL PARDON GRANTED!");
                } else {
                    char msg[48];
                    snprintf(msg, sizeof(msg), "PARDON COSTS %dG!", bribe);
                    world_ui_set_toast(msg);
                }
            }
        } else if (cur == 2 && act == UI_ACT_CONFIRM) {
            world_ui_set_toast("SINK ENEMIES TO EARN HIGHER RANK!");
        }
    } else if (g_world_ui.tab == PORT_TAB_CAPTAIN) {
        if (cur == 0 && act == UI_ACT_CONFIRM) {
            if (world_save_career(player)) world_ui_set_toast("CAREER SAVED TO SD CARD!");
            else world_ui_set_toast("SAVE FAILED!");
        } else if (cur == 1 && (act == UI_ACT_LEFT || act == UI_ACT_RIGHT || act == UI_ACT_CONFIRM)) {
            int dir = (act == UI_ACT_LEFT) ? -1 : 1;
            g_world_ui.req_res_mode = (cur_res_mode + dir + 3) % 3;
            g_world_ui.req_res_change = true;
            g_world.saved_res_mode = g_world_ui.req_res_mode;
        } else if (cur == 2 && act == UI_ACT_CONFIRM) {
            g_world_ui.req_new_world = true;
            g_world_ui.req_new_seed = 0;
        } else if (cur == 3 && act == UI_ACT_CONFIRM) {
            g_world_ui.req_new_world = true;
            g_world_ui.req_new_seed = (uint32_t)(1000 + (rand() % 8999));
        } else if (cur == 4 && act == UI_ACT_CONFIRM) {
            world_save_career(player);
            g_world_ui.req_set_sail = true;
        }
    }
}

/* ==================== ILLUMINATED PORT TOWN HARBOR LEDGER ==================== */
void world_ui_draw_port(rgb565_t *fb, int w, int h, int stride, void *user, bool gpu_drew_bg) {
    (void)gpu_drew_bg;
    const VoxelShip *player = (const VoxelShip *)user;
    const WorldPort *port = &g_world.ports[clampi(g_world_ui.port_idx, 0, g_world.port_count - 1)];

    rgb565_t gold    = rgb565_pack(250, 212,  92);
    rgb565_t cream   = rgb565_pack(248, 240, 216);
    rgb565_t sepia   = rgb565_pack( 46,  26,  14);
    rgb565_t ink_sh  = rgb565_pack(242, 224, 182);
    rgb565_t shadow  = rgb565_pack( 18,  11,   6);
    rgb565_t cyan    = rgb565_pack(118, 236, 248);
    rgb565_t green_h = rgb565_pack( 62, 164,  68);
    rgb565_t green_b = rgb565_pack( 96, 238, 126);
    rgb565_t red_h   = rgb565_pack(184,  38,  30);
    rgb565_t red_b   = rgb565_pack(242,  84,  68);
    rgb565_t row_hi  = rgb565_pack(104,  58,  28);
    rgb565_t rule_c  = rgb565_pack(172, 142,  96);

    hud_draw_oak_plaque(fb, w, h, stride, 0, 0, w, h);

    hud_draw_faction_flag(fb, w, h, stride, 10, 9, (int)port->faction, false);
    hud_draw_text(fb, w, h, stride, 26, 9, port->name, gold, shadow);

    int rep = g_world.rep[port->faction];
    const char *att = (rep >= 40) ? "ALLIED" : ((rep >= 0) ? "FRIENDLY" : "HOSTILE");
    rgb565_t att_c  = (rep >= 40) ? green_b : ((rep >= 0) ? cyan : red_b);
    hud_draw_text(fb, w, h, stride, 122, 9, att, att_c, shadow);

    hud_draw_icon_coin(fb, w, h, stride, 178, 9);
    char gbuf[20];
    snprintf(gbuf, sizeof(gbuf), "%dG", g_world.gold);
    hud_draw_text(fb, w, h, stride, 188, 9, gbuf, gold, shadow);

    char vbuf[24];
    int ccap = player ? world_cargo_cap(player) : 36;
    snprintf(vbuf, sizeof(vbuf), "H:%d/%d", world_cargo_used(), ccap);
    hud_draw_text(fb, w, h, stride, 250, 9, vbuf, cream, shadow);

    static const char *k_tabs[PORT_TAB_COUNT] = {
        "MARKET", "SHIPYARD", "TAVERN", "GOVERNOR", "CAPTAIN"
    };
    int tx = 8;
    for (int t = 0; t < PORT_TAB_COUNT; t++) {
        int tw = 59;
        bool act = ((int)g_world_ui.tab == t);
        if (act) {
            wfill(fb, w, h, stride, tx, 23, tw, 17, rgb565_pack(242, 204, 108));
            wfill(fb, w, h, stride, tx + 1, 24, tw - 2, 16, rgb565_pack(236, 214, 166));
            wfill(fb, w, h, stride, tx + 2, 25, tw - 4, 1, rgb565_pack(184, 140, 58));
            int lx = tx + (tw - (int)strlen(k_tabs[t]) * 6) / 2;
            hud_draw_text(fb, w, h, stride, lx, 28, k_tabs[t], sepia, ink_sh);
        } else {
            hud_draw_oak_plaque(fb, w, h, stride, tx, 24, tw, 15);
            int lx = tx + (tw - (int)strlen(k_tabs[t]) * 6) / 2;
            hud_draw_text(fb, w, h, stride, lx, 28, k_tabs[t], cream, shadow);
        }
        tx += tw + 2;
    }

    int px = 8, py = 43, pw = w - 16, ph = h - 66;
    hud_draw_parchment_scroll(fb, w, h, stride, px, py, pw, ph);
    int cur = g_world_ui.cursor;

    if (g_world_ui.tab == PORT_TAB_MARKET) {
        hud_draw_text(fb, w, h, stride, px + 16, py + 8,  "COMMODITY", sepia, ink_sh);
        hud_draw_text(fb, w, h, stride, px + 96, py + 8,  "PRICE", sepia, ink_sh);
        hud_draw_text(fb, w, h, stride, px + 148, py + 8, "PORT", sepia, ink_sh);
        hud_draw_text(fb, w, h, stride, px + 194, py + 8, "HOLD", sepia, ink_sh);
        hud_draw_text(fb, w, h, stride, px + 240, py + 8, "RATE", sepia, ink_sh);
        wfill(fb, w, h, stride, px + 12, py + 18, pw - 24, 1, rule_c);

        static const int k_base[GOOD_COUNT] = { 22, 34, 42, 28, 78, 115 };
        for (int i = 0; i < GOOD_COUNT; i++) {
            int ry = py + 25 + i * 21;
            bool sel = (i == cur);
            if (sel) {
                wfill(fb, w, h, stride, px + 11, ry - 3, pw - 22, 15, row_hi);
                hud_draw_text(fb, w, h, stride, px + 13, ry, ">", gold, shadow);
            }
            rgb565_t fg = sel ? cream : sepia;
            rgb565_t sh = sel ? shadow : ink_sh;
            hud_draw_text(fb, w, h, stride, px + 22, ry, good_name((GoodId)i), fg, sh);

            char b1[16], b2[16], b3[16];
            snprintf(b1, sizeof(b1), "%dG", port->prices[i]);
            snprintf(b2, sizeof(b2), "%d", port->stock[i]);
            snprintf(b3, sizeof(b3), "%d", g_world.cargo[i]);
            hud_draw_text(fb, w, h, stride, px + 96,  ry, b1, sel ? gold : sepia, sh);
            hud_draw_text(fb, w, h, stride, px + 152, ry, b2, fg, sh);
            hud_draw_text(fb, w, h, stride, px + 198, ry, b3, (g_world.cargo[i] > 0) ? (sel ? green_b : green_h) : fg, sh);

            const char *rate = (port->prices[i] < (k_base[i] * 88) / 100) ? "BARGAIN" :
                               (port->prices[i] > (k_base[i] * 116) / 100) ? "HIGH!" : "FAIR";
            rgb565_t rc = (port->prices[i] < (k_base[i] * 88) / 100) ? (sel ? green_b : green_h) :
                          (port->prices[i] > (k_base[i] * 116) / 100) ? (sel ? red_b : red_h) : fg;
            hud_draw_text(fb, w, h, stride, px + 236, ry, rate, rc, sh);
        }
        hud_draw_text(fb, w, h, stride, px + 18, py + ph - 16,
                      "A:BUY 1  RT:BUY 5  LT:SELL 1  X:SELL ALL", sepia, ink_sh);
    } else if (g_world_ui.tab == PORT_TAB_SHIPYARD) {
        int hp_pct = player ? (int)(player->hull_hp * 100.0f / (player->max_hull_hp + 0.01f) + 0.5f) : 100;
        int rep_cost = player ? calc_repair_cost(player) : 0;
        int net_ship = player ? calc_ship_trade_cost(g_world_ui.preview_ship, player) : 0;
        int crew_need = player ? (player->max_crew - player->crew) : 0;

        char r0[48], r1[48], r2[48], r3[48], r4[48], r5[48], r6[48];
        if (rep_cost > 0) snprintf(r0, sizeof(r0), "REPAIR HULL (%d%%)   %dG", hp_pct, rep_cost);
        else              snprintf(r0, sizeof(r0), "HULL & SAILS 100%% (SHIPSHAPE)");
        if (player && g_world_ui.preview_ship == player->ship_class)
            snprintf(r1, sizeof(r1), "SHIP: <%s> (OWNED)", ship_class_name(g_world_ui.preview_ship));
        else
            snprintf(r1, sizeof(r1), "BUY: <%s> %dG", ship_class_name(g_world_ui.preview_ship), net_ship);
        snprintf(r2, sizeof(r2), "PAINT: <%s> (50G)", hull_paint_name(g_world_ui.preview_paint));
        snprintf(r3, sizeof(r3), "SAILS: <%s> (40G)", sail_tint_name(g_world_ui.preview_sail));
        snprintf(r4, sizeof(r4), "COPPER (+14%% SPD): %s", (player && player->style.copper_bottom) ? "INSTALLED" : "450G");
        snprintf(r5, sizeof(r5), "IRON ARMOR (+25%%): %s", (player && player->style.reinforced_hull) ? "INSTALLED" : "550G");
        snprintf(r6, sizeof(r6), "FILL CREW (%d/%d): %dG",
                 player ? player->crew : 0, player ? player->max_crew : 0, crew_need * 12);

        const char *lines[7] = { r0, r1, r2, r3, r4, r5, r6 };
        for (int i = 0; i < 7; i++) {
            int ry = py + 11 + i * 19;
            bool sel = (i == cur);
            if (sel) {
                wfill(fb, w, h, stride, px + 11, ry - 3, pw - 22, 14, row_hi);
                hud_draw_text(fb, w, h, stride, px + 13, ry, ">", gold, shadow);
            }
            hud_draw_text(fb, w, h, stride, px + 22, ry, lines[i], sel ? cream : sepia, sel ? shadow : ink_sh);
        }
        int sguns = 10, screw = 80; float sspd = 8.0f;
        ship_class_stats(g_world_ui.preview_ship, &sguns, &screw, &sspd);
        char spb[52];
        snprintf(spb, sizeof(spb), "%s: %dGUN %dCREW %dHOLD %.0FKT",
                 ship_class_name(g_world_ui.preview_ship), sguns, screw,
                 ship_class_cargo_cap(g_world_ui.preview_ship), sspd);
        wfill(fb, w, h, stride, px + 12, py + ph - 22, pw - 24, 1, rule_c);
        hud_draw_text(fb, w, h, stride, px + 16, py + ph - 16, spb, red_h, ink_sh);
    } else if (g_world_ui.tab == PORT_TAB_TAVERN) {
        hud_draw_oak_plaque(fb, w, h, stride, px + 12, py + 9, pw - 24, 38);
        hud_draw_text(fb, w, h, stride, px + 19, py + 15, "BARKEEP'S RUMOR:", gold, shadow);
        hud_draw_text(fb, w, h, stride, px + 19, py + 26, g_world_ui.rumor_line1, cream, shadow);
        if (g_world_ui.rumor_line2[0]) hud_draw_text(fb, w, h, stride, px + 19, py + 35, g_world_ui.rumor_line2, cream, shadow);

        char t0[48], t1[48], t2[48], t3[48];
        snprintf(t0, sizeof(t0), "HIRE SAILORS (AVAIL:%d) 12G EA", port->recruits);
        snprintf(t1, sizeof(t1), "BUY ROUND OF RUM & RUMOR (15G)");
        snprintf(t2, sizeof(t2), "SHANTY: <%s>", music_mode_name(music_get_mode()));
        snprintf(t3, sizeof(t3), "REST CREW & SAVE CAPTAIN'S LOG");
        const char *lines[4] = { t0, t1, t2, t3 };
        for (int i = 0; i < 4; i++) {
            int ry = py + 58 + i * 22;
            bool sel = (i == cur);
            if (sel) {
                wfill(fb, w, h, stride, px + 11, ry - 3, pw - 22, 15, row_hi);
                hud_draw_text(fb, w, h, stride, px + 13, ry, ">", gold, shadow);
            }
            hud_draw_text(fb, w, h, stride, px + 22, ry, lines[i], sel ? cream : sepia, sel ? shadow : ink_sh);
        }
        char cb[44];
        snprintf(cb, sizeof(cb), "YOUR CREW: %d / %d HANDS ABOARD",
                 player ? player->crew : 0, player ? player->max_crew : 0);
        hud_draw_text(fb, w, h, stride, px + 18, py + ph - 16, cb, sepia, ink_sh);
    } else if (g_world_ui.tab == PORT_TAB_GOVERNOR) {
        hud_draw_text(fb, w, h, stride, px + 16, py + 8, "CARIBBEAN DIPLOMACY & STANDINGS:", sepia, ink_sh);
        for (int f = 0; f < FACTION_COUNT; f++) {
            int ry = py + 21 + f * 15;
            hud_draw_faction_flag(fb, w, h, stride, px + 16, ry, f, false);
            hud_draw_text(fb, w, h, stride, px + 34, ry + 1, faction_name((FactionId)f), sepia, ink_sh);
            float frac = (float)(g_world.rep[f] + 100) / 200.0f;
            rgb565_t bh = (g_world.rep[f] >= 20) ? green_b : ((g_world.rep[f] < 0) ? red_b : gold);
            rgb565_t bl = (g_world.rep[f] >= 20) ? green_h : ((g_world.rep[f] < 0) ? red_h : rgb565_pack(168, 122, 34));
            hud_draw_nautical_bar(fb, w, h, stride, px + 102, ry + 1, 96, 7, frac, bh, bl);
            char rb[24];
            snprintf(rb, sizeof(rb), "%+d%s", g_world.rep[f], (g_world.marque_faction == f) ? " MARQUE" : "");
            hud_draw_text(fb, w, h, stride, px + 204, ry + 1, rb, (g_world.rep[f] < 0) ? red_h : sepia, ink_sh);
        }
        wfill(fb, w, h, stride, px + 12, py + 99, pw - 24, 1, rule_c);

        char g0[48], g1[48], g2[48];
        snprintf(g0, sizeof(g0), "ACCEPT LETTER OF MARQUE (%s)", faction_name(port->faction));
        int bribe = (g_world.rep[port->faction] < 0) ? ((-g_world.rep[port->faction]) * 8) : 0;
        if (bribe > 0 && bribe < 150) bribe = 150;
        if (bribe > 0) snprintf(g1, sizeof(g1), "PAY ROYAL PARDON BRIBE (%dG)", bribe);
        else           snprintf(g1, sizeof(g1), "STANDING CLEAR (NO BOUNTY)");
        snprintf(g2, sizeof(g2), "RANK: %s (%d SUNK, %d PRIZES)",
                 rank_name(g_world.rank, g_world.marque_faction >= 0),
                 g_world.ships_sunk, g_world.prizes_captured);

        const char *lines[3] = { g0, g1, g2 };
        for (int i = 0; i < 3; i++) {
            int ry = py + 106 + i * 18;
            bool sel = (i == cur);
            if (sel) {
                wfill(fb, w, h, stride, px + 11, ry - 3, pw - 22, 14, row_hi);
                hud_draw_text(fb, w, h, stride, px + 13, ry, ">", gold, shadow);
            }
            hud_draw_text(fb, w, h, stride, px + 22, ry, lines[i], sel ? cream : sepia, sel ? shadow : ink_sh);
        }
    } else {
        static const char *k_res[3] = { "200X150 FAST", "240X180 BALANCED", "320X240 NATIVE" };
        char c1[48], c2[48], c3[48];
        snprintf(c1, sizeof(c1), "3D RESOLUTION: <%s>", k_res[clampi(g_world.saved_res_mode, 0, 2)]);
        snprintf(c2, sizeof(c2), "NEW HISTORICAL 1670 CARIBBEAN");
        snprintf(c3, sizeof(c3), "NEW UNCHARTED SEAS (RANDOM SEED)");
        const char *lines[5] = {
            "SAVE CAREER LOG TO SD CARD",
            c1, c2, c3,
            "WEIGH ANCHOR & SET SAIL!"
        };
        for (int i = 0; i < 5; i++) {
            int ry = py + 18 + i * 24;
            bool sel = (i == cur);
            if (sel) {
                wfill(fb, w, h, stride, px + 11, ry - 3, pw - 22, 16, row_hi);
                hud_draw_text(fb, w, h, stride, px + 13, ry, ">", gold, shadow);
            }
            hud_draw_text(fb, w, h, stride, px + 22, ry, lines[i], sel ? cream : sepia, sel ? shadow : ink_sh);
        }
        char seed_b[48];
        if (g_world.world_seed == 0) snprintf(seed_b, sizeof(seed_b), "WORLD: 1670 CARIBBEAN (20 PORTS)");
        else                         snprintf(seed_b, sizeof(seed_b), "WORLD: UNCHARTED SEAS #%u", g_world.world_seed);
        hud_draw_text(fb, w, h, stride, px + 18, py + ph - 18, seed_b, red_h, ink_sh);
    }

    hud_draw_oak_plaque(fb, w, h, stride, 2, h - 19, w - 4, 17);
    hud_draw_text(fb, w, h, stride, 10, h - 14,
                  "L/R:TABS  UP/DN:ROW  A:ACT  B/SEL:SET SAIL", cream, shadow);

    if (g_world_ui.toast_timer > 0.0f && g_world_ui.toast_msg[0]) {
        int tw = (int)strlen(g_world_ui.toast_msg) * 6 + 24;
        if (tw > w - 16) tw = w - 16;
        int tx0 = (w - tw) / 2;
        hud_draw_parchment_scroll(fb, w, h, stride, tx0, h - 42, tw, 15);
        hud_draw_text(fb, w, h, stride, tx0 + 12, h - 38, g_world_ui.toast_msg, sepia, ink_sh);
    }
}
