#include "sealife.h"
#include "ocean.h"
#include "weather.h"
#include "world.h"
#include "island.h"
#include "aux_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_BOW_DOLPHINS 3
#define MAX_SHARKS       3
#define MAX_MANTAS       3
#define MAX_FLYFISH      4

typedef struct {
    bool  active;
    float side;       /* -1 = port bow, +1 = stbd bow */
    float fwd_off;
    float lat_off;
    float phase;
    float speed;
    Vec3  pos;
    float yaw;
    float pitch;
} BowDolphin;

typedef struct {
    bool  active;
    Vec3  center;
    float radius;
    float angle;
    float speed;
} SharkFin;

typedef struct {
    bool  active;
    Vec3  center;
    float radius;
    float angle;
    float speed;
    float size;
} MantaRay;

typedef struct {
    bool  active;
    Vec3  pos;
    Vec3  vel;
    float life;
} FlyFish;

typedef struct {
    BowDolphin dolphins[MAX_BOW_DOLPHINS];
    float      dolphin_ride_t;
    SharkFin   sharks[MAX_SHARKS];
    MantaRay   mantas[MAX_MANTAS];
    FlyFish    flyfish[MAX_FLYFISH];
    float      flyfish_cd;
    float      fish_progress;
    int        fishing_bank_idx;
    int        last_island_idx;
    int        last_breach_whale;
    float      time;
    /* Optional showcase override */
    bool       showcase_whale;
    Vec3       showcase_whale_pos;
    float      showcase_whale_yaw;
} SeaLifeState;

static SeaLifeState g_sl;

static uint32_t g_sl_rng = 0x5EA11FE1U;
static float sl_randf(void) {
    uint32_t x = g_sl_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g_sl_rng = x;
    return (float)(x & 0xFFFFU) / 65535.0f;
}

static int world_abs_day(void) {
    return (g_world.year - 1670) * 360 + (g_world.month - 1) * 30 + g_world.day;
}

static void sl_shade(Vec3 wp, Vec3 wn, RGB8 col, const Camera3D *cam, R3DVert *out) {
    float ndotl = clampf(v3_dot(wn, g_weather.sun_dir) * 0.65f + 0.35f, 0.0f, 1.0f);
    float lr = g_weather.ambient_col.x * 0.85f + g_weather.key_light_col.x * ndotl;
    float lg = g_weather.ambient_col.y * 0.85f + g_weather.key_light_col.y * ndotl;
    float lb = g_weather.ambient_col.z * 0.90f + g_weather.key_light_col.z * ndotl;
    float r = (float)col.r * lr;
    float g = (float)col.g * lg;
    float b = (float)col.b * lb;

    Vec3 d = v3_sub(wp, cam->pos);
    float dist = sqrtf(v3_dot(d, d) + 0.01f);
    float f_start = g_weather.fog_start + 25.0f;
    float f_end   = g_weather.fog_end + 220.0f;
    if (dist > f_start) {
        float ft = clampf((dist - f_start) / (f_end - f_start + 1.0f), 0.0f, 0.86f);
        ft = ft * ft;
        r = lerpf(r, g_weather.fog_col.x, ft);
        g = lerpf(g, g_weather.fog_col.y, ft);
        b = lerpf(b, g_weather.fog_col.z, ft);
    }
    out->view = camera3d_world_to_view(cam, wp);
    out->r = clampf(r, 0.0f, 255.0f);
    out->g = clampf(g, 0.0f, 255.0f);
    out->b = clampf(b, 0.0f, 255.0f);
}

static void draw_foam_ring(R3DTarget *t, const Camera3D *cam, Vec3 p, float rad, int alpha) {
    if (alpha < 10) return;
    R3DVert v[4];
    v[0].view = camera3d_world_to_view(cam, v3(p.x - rad, p.y, p.z));
    v[1].view = camera3d_world_to_view(cam, v3(p.x, p.y, p.z - rad));
    v[2].view = camera3d_world_to_view(cam, v3(p.x + rad, p.y, p.z));
    v[3].view = camera3d_world_to_view(cam, v3(p.x, p.y, p.z + rad));
    for (int k = 0; k < 4; k++) {
        v[k].r = g_weather.water_foam.x;
        v[k].g = g_weather.water_foam.y;
        v[k].b = g_weather.water_foam.z;
    }
    r3d_draw_tri_alpha(t, cam, v[0], v[1], v[2], alpha, false);
    r3d_draw_tri_alpha(t, cam, v[0], v[2], v[3], alpha, false);
}

static void draw_seabird(R3DTarget *t, const Camera3D *cam, Vec3 center, float orbit_r,
                         float height, float speed, int idx, float tm) {
    float ang = tm * speed + (float)idx * 2.09f;
    float gx = center.x + cosf(ang) * orbit_r;
    float gz = center.z + sinf(ang) * orbit_r;
    float gy = height + fsin(tm * 1.9f + (float)idx * 1.4f) * 1.4f;

    float dir_s = (speed >= 0.0f) ? 1.0f : -1.0f;
    Vec3 fwd  = v3(-sinf(ang) * dir_s, 0.0f, cosf(ang) * dir_s);
    Vec3 wing = v3( cosf(ang) * dir_s, 0.0f, sinf(ang) * dir_s);
    float flap = fsin(tm * 8.4f + (float)idx * 2.3f) * 0.52f;

    Vec3 body = v3(gx, gy, gz);
    R3DVert vn, vt, vwl, vwr;
    sl_shade(v3_add(body, v3_scale(fwd,  0.65f)), v3(0, 1, 0), (RGB8){ 248, 246, 240 }, cam, &vn);
    sl_shade(v3_sub(body, v3_scale(fwd,  0.72f)), v3(0, 1, 0), (RGB8){ 204, 210, 220 }, cam, &vt);
    sl_shade(v3_add(v3_add(body, v3_scale(wing, -1.6f)), v3(0, flap, 0)), v3(0, 1, 0), (RGB8){ 238, 240, 244 }, cam, &vwl);
    sl_shade(v3_add(v3_add(body, v3_scale(wing,  1.6f)), v3(0, flap, 0)), v3(0, 1, 0), (RGB8){ 238, 240, 244 }, cam, &vwr);
    r3d_draw_tri_gouraud(t, cam, vn, vt, vwl, false);
    r3d_draw_tri_gouraud(t, cam, vn, vwr, vt, false);
}

static void sync_island_mantas(int isl_idx) {
    g_sl.last_island_idx = isl_idx;
    for (int i = 0; i < MAX_MANTAS; i++) g_sl.mantas[i].active = false;
    if (isl_idx < 0 || isl_idx >= g_world.island_count) return;
    const WorldPort *p = &g_world.ports[isl_idx];

    for (int i = 0; i < MAX_MANTAS; i++) {
        float ma = p->harbor_ang + ((float)i - 1.0f) * 0.58f;
        float mr = world_island_coast_r(p, ma) + 12.0f + (float)i * 6.0f;
        g_sl.mantas[i].active = true;
        g_sl.mantas[i].center = v3(p->x + sinf(ma) * mr, 0.0f, p->z + cosf(ma) * mr);
        g_sl.mantas[i].radius = 5.5f + (float)i * 2.2f;
        g_sl.mantas[i].angle  = (float)i * 2.1f;
        g_sl.mantas[i].speed  = (i & 1) ? 0.42f : -0.36f;
        g_sl.mantas[i].size   = 1.25f + (float)(i & 1) * 0.35f;
    }
}

void sealife_init(void) {
    memset(&g_sl, 0, sizeof(g_sl));
    g_sl.last_island_idx   = -1;
    g_sl.fishing_bank_idx  = -1;
    g_sl.last_breach_whale = -1;
    g_sl.flyfish_cd        = 28.0f;
}

void sealife_reset_for_showcase(Vec3 player_pos, float player_yaw) {
    sealife_init();
    float fx = sinf(player_yaw), fz = cosf(player_yaw);
    float rx = fz, rz = -fx;

    g_sl.dolphin_ride_t = 12.0f;
    for (int i = 0; i < 2; i++) {
        BowDolphin *d = &g_sl.dolphins[i];
        d->active = true;
        d->side = (i == 0) ? -1.0f : 1.0f;
        d->fwd_off = 9.5f + (float)i * 2.2f;
        d->lat_off = 5.4f + (float)i * 1.4f;
        d->phase = 1.25f + (float)i * 0.45f;
        d->speed = 2.6f;
        d->pos = v3(player_pos.x + fx * d->fwd_off + rx * d->side * d->lat_off,
                    ocean_get_height(player_pos.x, player_pos.z) + 1.15f,
                    player_pos.z + fz * d->fwd_off + rz * d->side * d->lat_off);
        d->yaw = player_yaw;
        d->pitch = 0.35f;
    }
    g_sl.showcase_whale     = true;
    g_sl.showcase_whale_pos = v3(player_pos.x + fx * 62.0f - rx * 28.0f, 0.0f, player_pos.z + fz * 62.0f - rz * 28.0f);
    g_sl.showcase_whale_yaw = player_yaw + 1.15f;
}

const char *sealife_update(float dt, VoxelShip *player, const VoxelShip *all_ships, int ship_count,
                           bool in_combat, char *toast_buf, int toast_cap) {
    if (!player) return NULL;
    g_sl.time += dt;
    if (toast_buf && toast_cap > 0) toast_buf[0] = '\0';

    int cur_isl = g_island.visible ? g_island.world_idx : -1;
    if (cur_isl != g_sl.last_island_idx) sync_island_mantas(cur_isl);

    float fx = sinf(player->yaw), fz = cosf(player->yaw);
    float rx = fz, rz = -fx;

    /* 1. Spatial Coastal-Channel Dolphin Pods (triggered when sailing through a pod's home waters!) */
    if (in_combat || g_weather.rain_amount > 0.55f) {
        for (int i = 0; i < MAX_BOW_DOLPHINS; i++) g_sl.dolphins[i].active = false;
        g_sl.dolphin_ride_t = 0.0f;
    } else if (g_sl.dolphin_ride_t > 0.0f) {
        g_sl.dolphin_ride_t -= dt;
        for (int i = 0; i < MAX_BOW_DOLPHINS; i++) {
            BowDolphin *d = &g_sl.dolphins[i];
            if (!d->active) continue;
            d->phase += dt * d->speed;
            float arc = sinf(d->phase);
            float tx = player->pos.x + fx * (d->fwd_off + cosf(d->phase * 0.5f) * 1.4f) + rx * d->side * d->lat_off;
            float tz = player->pos.z + fz * (d->fwd_off + cosf(d->phase * 0.5f) * 1.4f) + rz * d->side * d->lat_off;
            float wh = ocean_get_height(tx, tz);
            d->pos = v3(tx, wh + arc * 1.45f - 0.12f, tz);
            d->yaw = player->yaw + d->side * 0.08f * cosf(d->phase * 0.5f);
            d->pitch = cosf(d->phase) * 0.65f;
        }
        if (g_sl.dolphin_ride_t <= 0.0f) {
            for (int i = 0; i < MAX_BOW_DOLPHINS; i++) g_sl.dolphins[i].active = false;
        }
    } else if (player->speed > 2.5f) {
        /* Check if player sailed into one of the 10 persistent WorldDolphinPods */
        for (int i = 0; i < WORLD_MAX_DOLPHINS; i++) {
            WorldDolphinPod *dp = &g_world.dolphins[i];
            if (!dp->active || dp->cooldown > 0.0f) continue;
            float dx = dp->x - player->pos.x, dz = dp->z - player->pos.z;
            if (dx * dx + dz * dz < 185.0f * 185.0f) {
                dp->cooldown = 120.0f; /* Natural rest before pod rides again */
                g_sl.dolphin_ride_t = 14.0f;
                int cnt = 2 + (i & 1);
                for (int k = 0; k < cnt; k++) {
                    BowDolphin *d = &g_sl.dolphins[k];
                    d->active  = true;
                    d->side    = (k == 1) ? 1.0f : -1.0f;
                    d->fwd_off = 8.0f + (float)k * 2.5f;
                    d->lat_off = 4.6f + (float)k * 1.4f;
                    d->phase   = (float)k * 1.6f;
                    d->speed   = 2.45f + (float)k * 0.18f;
                    d->pos     = player->pos;
                    d->yaw     = player->yaw;
                }
                break;
            }
        }
    }

    /* 2. Persistent Open-Ocean Migrating Humpback Whales (6 pods across 24 km x 16 km!) */
    if (!in_combat) {
        for (int i = 0; i < WORLD_MAX_WHALES; i++) {
            WorldWhalePod *wp = &g_world.whales[i];
            if (!wp->active) continue;
            float dx = wp->x - player->pos.x, dz = wp->z - player->pos.z;
            float d2 = dx * dx + dz * dz;
            if (!wp->rewarded && d2 < 65.0f * 65.0f) {
                wp->rewarded = true;
                g_world.gold += 90;
                aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
                if (toast_buf && !toast_buf[0]) {
                    snprintf(toast_buf, (size_t)toast_cap, "HUMPBACK WHALE! +90G RARE AMBERGRIS!");
                }
            }
            if (d2 < 190.0f * 190.0f && wp->cycle_phase > 13.6f && wp->cycle_phase < 14.2f &&
                g_sl.last_breach_whale != i) {
                g_sl.last_breach_whale = i;
                aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
            } else if (g_sl.last_breach_whale == i && wp->cycle_phase < 10.0f) {
                g_sl.last_breach_whale = -1;
            }
        }
    }

    /* 3. Circling Sharks (ONLY around sinking ships in combat OR nearby Reef Shipwrecks!) */
    bool has_shark_anchor = false;
    Vec3 shark_anchor = v3(0, 0, 0);
    for (int si = 1; si < ship_count; si++) {
        if (all_ships[si].active && all_ships[si].sinking && all_ships[si].sink_timer < 12.0f) {
            shark_anchor = all_ships[si].pos;
            has_shark_anchor = true;
            break;
        }
    }
    if (!has_shark_anchor) {
        for (int wi = 0; wi < WORLD_MAX_WRECKS; wi++) {
            const WorldWreckSite *w = &g_world.wrecks[wi];
            if (!w->active || !w->is_reef_wreck) continue;
            float dx = w->x - player->pos.x, dz = w->z - player->pos.z;
            if (dx * dx + dz * dz < 220.0f * 220.0f) {
                shark_anchor = v3(w->x, 0.0f, w->z);
                has_shark_anchor = true;
                break;
            }
        }
    }
    for (int i = 0; i < MAX_SHARKS; i++) {
        SharkFin *sh = &g_sl.sharks[i];
        if (has_shark_anchor) {
            if (!sh->active) {
                sh->active = true;
                sh->radius = 9.5f + (float)i * 4.2f;
                sh->angle  = (float)i * 2.15f;
                sh->speed  = (i & 1) ? 0.52f : -0.44f;
            }
            sh->center = shark_anchor;
            sh->angle += sh->speed * dt;
        } else {
            sh->active = false;
        }
    }

    /* 4. Gliding Shallow-Water Manta Rays */
    for (int i = 0; i < MAX_MANTAS; i++) {
        if (g_sl.mantas[i].active) g_sl.mantas[i].angle += g_sl.mantas[i].speed * dt;
    }

    /* 5. Occasional Midday Silver Flying Fish bursts */
    if (!in_combat && g_weather.star_intensity < 0.35f && g_weather.rain_amount < 0.35f) {
        bool any_fly = false;
        for (int i = 0; i < MAX_FLYFISH; i++) {
            FlyFish *ff = &g_sl.flyfish[i];
            if (!ff->active) continue;
            any_fly = true;
            ff->pos = v3_add(ff->pos, v3_scale(ff->vel, dt));
            ff->vel.y -= 4.2f * dt;
            ff->life -= dt;
            if (ff->life <= 0.0f) ff->active = false;
        }
        if (!any_fly) {
            g_sl.flyfish_cd -= dt;
            if (g_sl.flyfish_cd <= 0.0f && player->speed > 2.2f) {
                g_sl.flyfish_cd = 28.0f + sl_randf() * 32.0f;
                float side = (sl_randf() > 0.5f) ? 1.0f : -1.0f;
                Vec3 orig = v3(player->pos.x + fx * 11.0f + rx * side * 6.0f,
                               ocean_get_height(player->pos.x, player->pos.z) + 0.15f,
                               player->pos.z + fz * 11.0f + rz * side * 6.0f);
                for (int i = 0; i < MAX_FLYFISH; i++) {
                    FlyFish *ff = &g_sl.flyfish[i];
                    ff->active = true;
                    ff->pos = v3_add(orig, v3((sl_randf() - 0.5f) * 2.5f, 0.1f, (sl_randf() - 0.5f) * 2.5f));
                    ff->vel = v3(rx * side * (6.5f + sl_randf() * 3.0f) + fx * 3.5f,
                                 2.1f + sl_randf() * 0.9f,
                                 rz * side * (6.5f + sl_randf() * 3.0f) + fz * 3.5f);
                    ff->life = 1.05f + sl_randf() * 0.35f;
                }
            }
        }
    }

    /* 6. Persistent Reef Shipwrecks & Open-Sea Flotsam Salvage! */
    for (int i = 0; i < WORLD_MAX_WRECKS; i++) {
        WorldWreckSite *w = &g_world.wrecks[i];
        if (!w->active || w->looted) continue;
        float dx = w->x - player->pos.x, dz = w->z - player->pos.z;
        float grab_r = w->is_reef_wreck ? 24.0f : 19.0f;
        if (dx * dx + dz * dz < grab_r * grab_r) {
            w->looted = true;
            g_world.gold += w->gold_val;
            float rep = w->is_reef_wreck ? (player->max_hull_hp * 0.15f) : (player->max_hull_hp * 0.08f);
            player->hull_hp = clampf(player->hull_hp + rep, 0.0f, player->max_hull_hp);
            int cap_free = world_cargo_cap(player) - world_cargo_used();
            int add_q = (w->good_qty < cap_free) ? w->good_qty : cap_free;
            if (add_q > 0) g_world.cargo[w->good_id] += add_q;
            aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
            if (toast_buf && !toast_buf[0]) {
                if (add_q > 0) {
                    snprintf(toast_buf, (size_t)toast_cap, "SALVAGED +%dG & +%d %s!",
                             w->gold_val, add_q, good_name((GoodId)w->good_id));
                } else {
                    snprintf(toast_buf, (size_t)toast_cap, "SALVAGED +%dG & HULL PLANKS!", w->gold_val);
                }
            }
        }
    }

    /* 7. Persistent Coastal Fishing Banks (Restock naturally 2 in-game days after fished!) */
    int today = world_abs_day();
    bool in_bank = false;
    for (int i = 0; i < WORLD_MAX_SHOALS && !in_combat; i++) {
        WorldFishBank *fb = &g_world.shoals[i];
        if (!fb->active || today < fb->depleted_until_day) continue;
        float dx = fb->x - player->pos.x, dz = fb->z - player->pos.z;
        if (dx * dx + dz * dz < 24.0f * 24.0f) {
            in_bank = true;
            if (g_sl.fishing_bank_idx != i) { g_sl.fishing_bank_idx = i; g_sl.fish_progress = 0.0f; }
            if (player->speed < 4.8f) {
                g_sl.fish_progress += dt;
                if (g_sl.fish_progress >= 2.0f) {
                    int crew_heal = 3;
                    if (player->crew + crew_heal > player->max_crew) crew_heal = player->max_crew - player->crew;
                    player->crew += crew_heal;
                    g_world.gold += 25;
                    fb->depleted_until_day = today + 2;
                    g_sl.fish_progress = 0.0f;
                    aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
                    if (toast_buf && !toast_buf[0]) {
                        if (crew_heal > 0)
                            snprintf(toast_buf, (size_t)toast_cap, "FRESH CATCH! +%d CREW & +25G!", crew_heal);
                        else
                            snprintf(toast_buf, (size_t)toast_cap, "FRESH CATCH! CREW FED & +25G!");
                    }
                }
            } else {
                g_sl.fish_progress = clampf(g_sl.fish_progress - dt * 0.5f, 0.0f, 2.0f);
            }
            break;
        }
    }
    if (!in_bank) { g_sl.fishing_bank_idx = -1; g_sl.fish_progress = 0.0f; }

    return (toast_buf && toast_buf[0]) ? toast_buf : NULL;
}

static void render_one_whale(R3DTarget *t, const Camera3D *cam, Vec3 pos, float yaw, float phase) {
    Vec3 wv = camera3d_world_to_view(cam, pos);
    if (wv.z < 6.0f || wv.z > 300.0f) return;

    float sea_y = ocean_get_height(pos.x, pos.z);
    float fx = sinf(yaw), fz = cosf(yaw);
    float rx = fz, rz = -fx;

    if (phase < 11.0f) {
        /* Surface glide: dark arched whale back + glistening misty blowhole spout! */
        float surge = fsin(phase * 1.4f) * 0.45f;
        Vec3 c = v3(pos.x, sea_y + 0.35f + surge, pos.z);
        R3DVert vh, vt, vl, vr, vtop;
        sl_shade(v3(c.x + fx * 5.2f, c.y - 0.5f, c.z + fz * 5.2f), v3(0, 1, 0), (RGB8){ 44, 58, 76 }, cam, &vh);
        sl_shade(v3(c.x - fx * 5.5f, c.y - 0.6f, c.z - fz * 5.5f), v3(0, 1, 0), (RGB8){ 36, 48, 66 }, cam, &vt);
        sl_shade(v3(c.x - rx * 1.8f, c.y - 0.5f, c.z - rz * 1.8f), v3(0, 1, 0), (RGB8){ 56, 72, 92 }, cam, &vl);
        sl_shade(v3(c.x + rx * 1.8f, c.y - 0.5f, c.z + rz * 1.8f), v3(0, 1, 0), (RGB8){ 56, 72, 92 }, cam, &vr);
        sl_shade(v3(c.x, c.y + 1.05f, c.z), v3(0, 1, 0), (RGB8){ 64, 80, 102 }, cam, &vtop);
        r3d_draw_tri_gouraud(t, cam, vh, vtop, vl, false);
        r3d_draw_tri_gouraud(t, cam, vh, vr, vtop, false);
        r3d_draw_tri_gouraud(t, cam, vtop, vt, vl, false);
        r3d_draw_tri_gouraud(t, cam, vtop, vr, vt, false);

        float sp_t = fmodf(phase, 3.6f);
        if (sp_t < 1.9f) {
            float f = sp_t / 1.9f;
            Vec3 blow = v3(c.x + fx * 2.8f, sea_y + 1.1f, c.z + fz * 2.8f);
            for (int k = 0; k < 3; k++) {
                float h = (1.6f + (float)k * 2.1f) * clampf(f * 2.2f, 0.2f, 1.0f);
                int a = (int)((1.0f - f) * (185.0f - (float)k * 25.0f));
                r3d_draw_billboard_disc(t, cam,
                                        v3(blow.x + g_weather.wind_dir.x * h * 0.25f, blow.y + h,
                                           blow.z + g_weather.wind_dir.z * h * 0.25f),
                                        0.95f + (float)k * 0.55f + f * 0.8f,
                                        236, 246, 255, a, false, false);
            }
        }
    } else if (phase < 14.6f) {
        /* DRAMATIC FULL BREACH: curved indigo whale leaping 6m into the sky! */
        float bt = (phase - 11.0f) / 3.6f;
        float arc = sinf(bt * PI_F);
        float pitch = (0.55f - bt) * 1.45f;
        float cp = cosf(pitch), sp = sinf(pitch);
        Vec3 fwd = v3(fx * cp, sp, fz * cp);
        Vec3 up  = v3(-fx * sp, cp, -fz * sp);
        Vec3 rt  = v3(rx, 0.0f, rz);
        Vec3 c   = v3(pos.x, sea_y + arc * 5.8f - 1.2f, pos.z);

        Vec3 head = v3_add(c, v3_scale(fwd,  5.6f));
        Vec3 tail = v3_sub(c, v3_scale(fwd,  5.4f));
        Vec3 back = v3_add(c, v3_scale(up,   1.65f));
        Vec3 bel  = v3_sub(c, v3_scale(up,   1.35f));
        Vec3 pl   = v3_sub(c, v3_scale(rt,   3.6f));
        Vec3 pr   = v3_add(c, v3_scale(rt,   3.6f));
        Vec3 fl_l = v3_add(v3_sub(tail, v3_scale(fwd, 1.4f)), v3_scale(rt, -2.2f));
        Vec3 fl_r = v3_add(v3_sub(tail, v3_scale(fwd, 1.4f)), v3_scale(rt,  2.2f));

        R3DVert vh, vt, vbk, vbl, vpl, vpr, vfl, vfr;
        sl_shade(head, fwd, (RGB8){ 42, 56, 76 }, cam, &vh);
        sl_shade(tail, v3(0, 1, 0), (RGB8){ 36, 48, 66 }, cam, &vt);
        sl_shade(back, up,  (RGB8){ 52, 68, 92 }, cam, &vbk);
        sl_shade(bel,  v3(0, -1, 0), (RGB8){ 214, 224, 232 }, cam, &vbl);
        sl_shade(pl,   up,  (RGB8){ 66, 82, 102 }, cam, &vpl);
        sl_shade(pr,   up,  (RGB8){ 66, 82, 102 }, cam, &vpr);
        sl_shade(fl_l, up,  (RGB8){ 40, 52, 70 }, cam, &vfl);
        sl_shade(fl_r, up,  (RGB8){ 40, 52, 70 }, cam, &vfr);

        r3d_draw_tri_gouraud(t, cam, vh, vbk, vpl, false);
        r3d_draw_tri_gouraud(t, cam, vh, vpr, vbk, false);
        r3d_draw_tri_gouraud(t, cam, vh, vpl, vbl, false);
        r3d_draw_tri_gouraud(t, cam, vh, vbl, vpr, false);
        r3d_draw_tri_gouraud(t, cam, vbk, vt, vpl, false);
        r3d_draw_tri_gouraud(t, cam, vbk, vpr, vt, false);
        r3d_draw_tri_gouraud(t, cam, vt, vfl, vfr, false);

        if (bt > 0.65f) {
            float sf = (bt - 0.65f) / 0.35f;
            draw_foam_ring(t, cam, v3(pos.x, sea_y + 0.18f, pos.z), 3.2f + sf * 7.5f, (int)((1.0f - sf * 0.6f) * 205.0f));
            for (int k = 0; k < 3; k++) {
                r3d_draw_billboard_disc(t, cam,
                                        v3(pos.x + ((float)k - 1.0f) * 2.2f, sea_y + 1.2f + sf * 4.5f, pos.z),
                                        1.9f + sf * 1.4f, 240, 248, 255, (int)((1.0f - sf * 0.7f) * 210.0f), false, false);
            }
        }
    } else if (phase < 18.8f) {
        /* Graceful vertical tail fluke dive beneath the waves */
        float dt_f = clampf(1.0f - (phase - 14.6f) / 4.2f, 0.0f, 1.0f);
        float h = dt_f * 3.8f;
        if (h > 0.25f) {
            Vec3 base = v3(pos.x, sea_y - 0.2f, pos.z);
            R3DVert vb, vl, vr, vm;
            sl_shade(base, v3(0, 1, 0), (RGB8){ 36, 48, 66 }, cam, &vb);
            sl_shade(v3(base.x - rx * 2.6f, base.y + h, base.z - rz * 2.6f), v3(0, 1, 0), (RGB8){ 48, 62, 82 }, cam, &vl);
            sl_shade(v3(base.x + rx * 2.6f, base.y + h, base.z + rz * 2.6f), v3(0, 1, 0), (RGB8){ 48, 62, 82 }, cam, &vr);
            sl_shade(v3(base.x, base.y + h * 0.72f, base.z), v3(0, 1, 0), (RGB8){ 198, 210, 224 }, cam, &vm);
            r3d_draw_tri_gouraud(t, cam, vb, vl, vm, false);
            r3d_draw_tri_gouraud(t, cam, vb, vm, vr, false);
            draw_foam_ring(t, cam, v3(base.x, sea_y + 0.14f, base.z), 3.5f, (int)(dt_f * 145.0f));
        }
    }
}

void sealife_render(R3DTarget *t, const Camera3D *cam, bool in_combat) {
    float tm = g_sl.time;

    /* 1. Bow-Riding Leaping Dolphins */
    if (!in_combat) {
        for (int i = 0; i < MAX_BOW_DOLPHINS; i++) {
            const BowDolphin *d = &g_sl.dolphins[i];
            if (!d->active) continue;
            float wh = ocean_get_height(d->pos.x, d->pos.z);
            if (d->pos.y < wh - 0.35f) continue;

            float fy = sinf(d->yaw), fz = cosf(d->yaw);
            float cp = cosf(d->pitch), sp = sinf(d->pitch);
            Vec3 fwd = v3(fy * cp, sp, fz * cp);
            Vec3 up  = v3(-fy * sp, cp, -fz * sp);
            Vec3 rt  = v3(fz, 0.0f, -fy);

            Vec3 nose = v3_add(d->pos, v3_scale(fwd,  1.25f));
            Vec3 tail = v3_sub(d->pos, v3_scale(fwd,  1.20f));
            Vec3 top  = v3_add(d->pos, v3_scale(up,   0.38f));
            Vec3 fin  = v3_add(v3_sub(d->pos, v3_scale(fwd, 0.15f)), v3_scale(up, 0.68f));
            Vec3 bl   = v3_sub(d->pos, v3_scale(rt,   0.26f));
            Vec3 br   = v3_add(d->pos, v3_scale(rt,   0.26f));

            R3DVert vn, vt, vtop, vfin, vbl, vbr;
            sl_shade(nose, fwd, (RGB8){ 116, 148, 178 }, cam, &vn);
            sl_shade(tail, v3(0, 1, 0), (RGB8){ 88, 118, 150 }, cam, &vt);
            sl_shade(top,  up,  (RGB8){ 102, 134, 166 }, cam, &vtop);
            sl_shade(fin,  up,  (RGB8){  72,  98, 128 }, cam, &vfin);
            sl_shade(bl,   v3(0, -1, 0), (RGB8){ 198, 214, 228 }, cam, &vbl);
            sl_shade(br,   v3(0, -1, 0), (RGB8){ 198, 214, 228 }, cam, &vbr);

            r3d_draw_tri_gouraud(t, cam, vn, vtop, vbl, false);
            r3d_draw_tri_gouraud(t, cam, vn, vbr, vtop, false);
            r3d_draw_tri_gouraud(t, cam, vtop, vt, vbl, false);
            r3d_draw_tri_gouraud(t, cam, vtop, vbr, vt, false);
            r3d_draw_tri_gouraud(t, cam, vtop, vfin, vt, false);
            if (fabsf(d->pos.y - wh) < 0.45f) {
                draw_foam_ring(t, cam, v3(d->pos.x, wh + 0.12f, d->pos.z), 1.35f, 150);
            }
        }
    }

    /* 2. Persistent Migrating Open-Ocean Humpback Whales */
    if (!in_combat) {
        if (g_sl.showcase_whale) {
            render_one_whale(t, cam, g_sl.showcase_whale_pos, g_sl.showcase_whale_yaw, 12.4f);
        }
        for (int i = 0; i < WORLD_MAX_WHALES; i++) {
            const WorldWhalePod *wp = &g_world.whales[i];
            if (!wp->active) continue;
            float dx = wp->x - cam->pos.x, dz = wp->z - cam->pos.z;
            if (dx * dx + dz * dz > 320.0f * 320.0f) continue;
            render_one_whale(t, cam, v3(wp->x, 0.0f, wp->z), wp->yaw, wp->cycle_phase);
        }
    }

    /* 3. Circling Shark Dorsal Fins */
    for (int i = 0; i < MAX_SHARKS; i++) {
        const SharkFin *sh = &g_sl.sharks[i];
        if (!sh->active) continue;
        float sx = sh->center.x + cosf(sh->angle) * sh->radius;
        float sz = sh->center.z + sinf(sh->angle) * sh->radius;
        Vec3 sv = camera3d_world_to_view(cam, v3(sx, 0.0f, sz));
        if (sv.z < 2.0f || sv.z > 135.0f) continue;

        float sy = ocean_get_height(sx, sz);
        float dir = (sh->speed >= 0.0f) ? 1.0f : -1.0f;
        float fx = -sinf(sh->angle) * dir, fz = cosf(sh->angle) * dir;
        R3DVert v0, v1, v2;
        sl_shade(v3(sx + fx * 0.65f, sy - 0.15f, sz + fz * 0.65f), v3(0, 1, 0), (RGB8){ 46, 56, 68 }, cam, &v0);
        sl_shade(v3(sx - fx * 0.55f, sy - 0.15f, sz - fz * 0.55f), v3(0, 1, 0), (RGB8){ 38, 48, 58 }, cam, &v1);
        sl_shade(v3(sx - fx * 0.25f, sy + 0.78f, sz - fz * 0.25f), v3(0, 1, 0), (RGB8){ 68, 80, 94 }, cam, &v2);
        r3d_draw_tri_gouraud(t, cam, v0, v1, v2, false);
    }

    /* 4. Gliding Manta Ray Silhouettes in Crystal Turquoise Reef Shallows */
    if (!in_combat && g_weather.star_intensity < 0.35f && g_weather.rain_amount < 0.40f) {
        for (int i = 0; i < MAX_MANTAS; i++) {
            const MantaRay *m = &g_sl.mantas[i];
            if (!m->active) continue;
            float mx = m->center.x + cosf(m->angle) * m->radius;
            float mz = m->center.z + sinf(m->angle) * m->radius;
            Vec3 mv = camera3d_world_to_view(cam, v3(mx, 0.0f, mz));
            if (mv.z < 2.0f || mv.z > 95.0f) continue;
            float my = ocean_get_height(mx, mz) + 0.06f;
            float dir = (m->speed >= 0.0f) ? 1.0f : -1.0f;
            float fx = -sinf(m->angle) * dir, fz = cosf(m->angle) * dir;
            float rx = fz, rz = -fx;
            float s = m->size;
            float wing_y = fsin(tm * 3.4f + (float)i * 1.8f) * 0.14f;
            R3DVert v[4];
            v[0].view = camera3d_world_to_view(cam, v3(mx + fx * s, my, mz + fz * s));
            v[1].view = camera3d_world_to_view(cam, v3(mx - rx * s * 1.45f, my + wing_y, mz - rz * s * 1.45f));
            v[2].view = camera3d_world_to_view(cam, v3(mx - fx * s * 1.35f, my, mz - fz * s * 1.35f));
            v[3].view = camera3d_world_to_view(cam, v3(mx + rx * s * 1.45f, my + wing_y, mz + rz * s * 1.45f));
            for (int k = 0; k < 4; k++) { v[k].r = 18.0f; v[k].g = 62.0f; v[k].b = 76.0f; }
            r3d_draw_tri_alpha(t, cam, v[0], v[1], v[2], 145, false);
            r3d_draw_tri_alpha(t, cam, v[0], v[2], v[3], 145, false);
        }
    }

    /* 5. Darting Midday Silver Flying Fish */
    if (!in_combat) {
        for (int i = 0; i < MAX_FLYFISH; i++) {
            const FlyFish *ff = &g_sl.flyfish[i];
            if (!ff->active) continue;
            float wh = ocean_get_height(ff->pos.x, ff->pos.z);
            if (ff->pos.y < wh) continue;
            r3d_draw_billboard_disc(t, cam, ff->pos, 0.28f, 224, 242, 255, 220, false, false);
        }
    }

    /* 6. Persistent World Reef Shipwrecks & Open-Sea Flotsam */
    for (int i = 0; i < WORLD_MAX_WRECKS; i++) {
        const WorldWreckSite *w = &g_world.wrecks[i];
        if (!w->active || (!w->is_reef_wreck && w->looted)) continue;
        float dx = w->x - cam->pos.x, dz = w->z - cam->pos.z;
        if (dx * dx + dz * dz > 260.0f * 260.0f) continue;
        Vec3 wv = camera3d_world_to_view(cam, v3(w->x, 0.0f, w->z));
        if (wv.z < 2.0f || wv.z > 250.0f) continue;

        float sy = ocean_get_height(w->x, w->z);
        float fx = sinf(w->yaw), fz = cosf(w->yaw);
        float rx = fz, rz = -fx;

        if (w->is_reef_wreck) {
            Vec3 prow  = v3(w->x + fx * 5.8f, sy + 2.8f, w->z + fz * 5.8f);
            Vec3 stern = v3(w->x - fx * 4.5f, sy - 0.8f, w->z - fz * 4.5f);
            Vec3 port  = v3(w->x - rx * 2.2f, sy + 1.5f, w->z - rz * 2.2f);
            Vec3 stbd  = v3(w->x + rx * 2.2f, sy + 0.2f, w->z + rz * 2.2f);
            R3DVert vp, vs, vpl, vsb;
            sl_shade(prow,  v3(0, 1, 0), (RGB8){ 104, 72, 44 }, cam, &vp);
            sl_shade(stern, v3(0, 1, 0), (RGB8){  64, 44, 28 }, cam, &vs);
            sl_shade(port,  v3(0, 1, 0), (RGB8){  92, 62, 38 }, cam, &vpl);
            sl_shade(stbd,  v3(0, 1, 0), (RGB8){  78, 52, 32 }, cam, &vsb);
            r3d_draw_tri_gouraud(t, cam, vp, vpl, vs, false);
            r3d_draw_tri_gouraud(t, cam, vp, vs, vsb, false);

            R3DVert mb, mt, ms;
            sl_shade(v3(w->x, sy + 0.5f, w->z), v3(0, 1, 0), (RGB8){ 88, 62, 38 }, cam, &mb);
            sl_shade(v3(w->x + rx * 2.1f, sy + 7.2f, w->z + rz * 2.1f), v3(0, 1, 0), (RGB8){ 112, 82, 52 }, cam, &mt);
            sl_shade(v3(w->x + rx * 2.8f + fx * 1.4f, sy + 3.6f, w->z + rz * 2.8f + fz * 1.4f),
                     v3(0, 1, 0), (RGB8){ 212, 200, 178 }, cam, &ms);
            r3d_draw_tri_gouraud(t, cam, mb, mt, ms, false);
            draw_foam_ring(t, cam, v3(w->x, sy + 0.14f, w->z), 5.6f + fsin(tm * 2.3f) * 0.7f, 130);
        }

        if (!w->looted) {
            float bob = fsin(tm * 3.2f + (float)i * 1.7f) * 0.18f;
            float cx = w->x + (w->is_reef_wreck ? rx * 5.2f : 0.0f);
            float cz = w->z + (w->is_reef_wreck ? rz * 5.2f : 0.0f);
            float cy = ocean_get_height(cx, cz) + 0.25f + bob;
            R3DVert c[4];
            sl_shade(v3(cx - 0.75f, cy,        cz), v3(0, 1, 0), (RGB8){ 142, 98, 52 }, cam, &c[0]);
            sl_shade(v3(cx + 0.75f, cy,        cz), v3(0, 1, 0), (RGB8){ 126, 84, 44 }, cam, &c[1]);
            sl_shade(v3(cx + 0.75f, cy + 1.0f, cz), v3(0, 1, 0), (RGB8){ 198, 150, 74 }, cam, &c[2]);
            sl_shade(v3(cx - 0.75f, cy + 1.0f, cz), v3(0, 1, 0), (RGB8){ 214, 168, 86 }, cam, &c[3]);
            r3d_draw_quad_gouraud(t, cam, c[0], c[1], c[2], c[3], false);
            r3d_draw_billboard_disc(t, cam, v3(cx, cy + 1.15f, cz), 0.55f, 255, 220, 110, 140, true, false);
            if (!in_combat) {
                for (int bi = 0; bi < 2; bi++) {
                    draw_seabird(t, cam, v3(cx, 0, cz), 8.5f + (float)bi * 3.5f, 11.0f + (float)bi * 2.5f,
                                 bi ? -0.45f : 0.52f, i * 3 + bi, tm);
                }
            }
        }
    }

    /* 7. Persistent Coastal Silver Fishing Banks */
    if (!in_combat) {
        int today = world_abs_day();
        for (int i = 0; i < WORLD_MAX_SHOALS; i++) {
            const WorldFishBank *fb = &g_world.shoals[i];
            if (!fb->active || today < fb->depleted_until_day) continue;
            float dx = fb->x - cam->pos.x, dz = fb->z - cam->pos.z;
            if (dx * dx + dz * dz > 240.0f * 240.0f) continue;
            Vec3 sv = camera3d_world_to_view(cam, v3(fb->x, 0.0f, fb->z));
            if (sv.z < 3.0f || sv.z > 230.0f) continue;

            float sy = ocean_get_height(fb->x, fb->z);
            float r1 = 4.2f + fsin(tm * 3.8f + (float)i * 2.0f) * 1.4f;
            draw_foam_ring(t, cam, v3(fb->x, sy + 0.14f, fb->z), r1, 135);
            float jump = fsin(tm * 6.5f + (float)i * 1.7f);
            if (jump > 0.25f) {
                r3d_draw_billboard_disc(t, cam,
                                        v3(fb->x + fcos(tm * 2.1f) * 2.6f, sy + jump * 0.95f,
                                           fb->z + fsin(tm * 2.1f) * 2.6f),
                                        0.32f, 215, 245, 255, 225, false, false);
            }
            for (int bi = 0; bi < 3; bi++) {
                draw_seabird(t, cam, v3(fb->x, 0.0f, fb->z), 9.0f + (float)bi * 3.8f, 9.5f + (float)bi * 3.0f,
                             (bi & 1) ? -0.58f : 0.48f, 10 + i * 3 + bi, tm);
            }
        }
    }
}

bool sealife_scan_spyglass(const Camera3D *cam, char *title_out, int title_cap,
                           char *sub_out, int sub_cap) {
    if (!cam || !title_out || !sub_out) return false;
    float lfx = sinf(cam->yaw), lfz = cosf(cam->yaw);
    float best_dot = 0.94f;
    bool found = false;

    for (int i = 0; i < WORLD_MAX_WHALES; i++) {
        const WorldWhalePod *wp = &g_world.whales[i];
        if (!wp->active) continue;
        float dx = wp->x - cam->pos.x, dz = wp->z - cam->pos.z;
        float d = sqrtf(dx * dx + dz * dz + 0.01f);
        float dot = (dx * lfx + dz * lfz) / d;
        if (d < 420.0f && dot > best_dot) {
            best_dot = dot; found = true;
            snprintf(title_out, (size_t)title_cap, "HUMPBACK WHALE POD");
            snprintf(sub_out, (size_t)sub_cap, "%.0FM  OPEN SEA  %s", d,
                     wp->rewarded ? "OBSERVED" : "SAIL CLOSE FOR AMBERGRIS");
        }
    }
    for (int i = 0; i < WORLD_MAX_WRECKS; i++) {
        const WorldWreckSite *w = &g_world.wrecks[i];
        if (!w->active || w->looted) continue;
        float dx = w->x - cam->pos.x, dz = w->z - cam->pos.z;
        float d = sqrtf(dx * dx + dz * dz + 0.01f);
        float dot = (dx * lfx + dz * lfz) / d;
        if (d < 360.0f && dot > best_dot) {
            best_dot = dot; found = true;
            snprintf(title_out, (size_t)title_cap, w->is_reef_wreck ? "CORAL REEF SHIPWRECK" : "FLOATING FLOTSAM");
            snprintf(sub_out, (size_t)sub_cap, "%.0FM  SAIL CLOSE TO SALVAGE", d);
        }
    }
    int today = world_abs_day();
    for (int i = 0; i < WORLD_MAX_SHOALS; i++) {
        const WorldFishBank *fb = &g_world.shoals[i];
        if (!fb->active || today < fb->depleted_until_day) continue;
        float dx = fb->x - cam->pos.x, dz = fb->z - cam->pos.z;
        float d = sqrtf(dx * dx + dz * dz + 0.01f);
        float dot = (dx * lfx + dz * lfz) / d;
        if (d < 320.0f && dot > best_dot) {
            best_dot = dot; found = true;
            snprintf(title_out, (size_t)title_cap, "SILVER FISH BANK");
            snprintf(sub_out, (size_t)sub_cap, "%.0FM  SLOW DOWN TO CAST NETS", d);
        }
    }
    return found;
}
