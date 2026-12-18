#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef RETROFW
#include <SDL.h>
#endif

#include "math3d.h"
#include "weather.h"
#include "raster3d.h"
#include "ocean.h"
#include "ship_voxel.h"
#include "combat.h"
#include "world.h"
#include "world_ui.h"
#include "music.h"
#include "island.h"
#include "sealife.h"
#include "display.h"
#include "hud.h"
#include "aux_bridge.h"

typedef enum {
    STATE_TITLE = 0,
    STATE_SEA_3D,
    STATE_SEA_CHART,
    STATE_PORT
} GameState;

#ifndef HOST_BUILD
static GameState  g_state = STATE_TITLE;
#endif
static bool       g_spyglass_on = false;
static VoxelShip  g_ships[MAX_SCENE_SHIPS];
#define g_player  (g_ships[0])
static Camera3D   g_cam;
static DisplayCtx g_disp;

typedef enum {
    CAM_CHASE = 0,
    CAM_HELM,
    CAM_PORT_AIM,
    CAM_STBD_AIM,
    CAM_FREELOOK,
    CAM_MODE_COUNT
} CamMode;

static CamMode g_cam_mode = CAM_CHASE;

static const char *cam_mode_name(CamMode m) {
    switch (m) {
        case CAM_CHASE:    return "CHASE CAM";
        case CAM_HELM:     return "HELM CAM";
        case CAM_PORT_AIM: return "PORT AIM";
        case CAM_STBD_AIM: return "STBD AIM";
        case CAM_FREELOOK: return "FREE LOOK";
        default:           return "CHASE CAM";
    }
}

#ifndef HOST_BUILD
static char  g_toast[48] = {0};
static float g_toast_timer = 0.0f;

static void set_toast(const char *msg) {
    snprintf(g_toast, sizeof(g_toast), "%s", msg);
    g_toast_timer = 2.0f;
}
#endif

static double mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static void init_world(void) {
    weather_init(WEATHER_GOLDEN_SUNSET);
    ocean_init();
    fx_init();
    combat_init();
    sealife_init();

    island_init(v3(26.0f, 0.0f, 88.0f));

    memset(g_ships, 0, sizeof(g_ships));
    ship_voxel_build_galleon(&g_player, true);
    g_player.pos = v3(0.0f, 0.0f, 0.0f);
    g_player.yaw = DEG2RAD_F(24.0f);

    combat_spawn_wave(g_ships, MAX_SCENE_SHIPS, g_island.pos, g_island.radius);
    g_ships[1].pos = v3(19.0f, 0.0f, 22.0f);
    g_ships[1].yaw = DEG2RAD_F(20.0f);

    memset(&g_cam, 0, sizeof(g_cam));
    g_cam.orbit_yaw = DEG2RAD_F(8.0f);
    g_cam.orbit_pitch = DEG2RAD_F(-10.0f);
    g_cam.orbit_dist = 27.5f;
    g_cam.free_look = false;
    g_cam_mode = CAM_CHASE;
}

#ifndef HOST_BUILD
/* Seamless Unified Open-World 3D Direct-Sail Entry (zero coordinate teleporting!) */
static void enter_sea_3d_unified(int forced_fleet_idx) {
    fx_init();
    g_world.active_fleet_idx = forced_fleet_idx;

    g_player.pos = v3(g_world.px, 0.0f, g_world.pz);
    g_player.yaw = g_world.pyaw;
    g_player.speed = 3.8f;
    g_player.sail_furl = 0.65f;
    g_player.sinking = false;
    g_player.sink_timer = 0.0f;
    g_player.reload_port = 0.0f;
    g_player.reload_stbd = 0.0f;

    /* Stream the closest detailed 3D island (45m..225m) + up to 4 distant horizon peaks! */
    island_sync_world(g_player.pos);
    sealife_init();

    if (g_world.in_storm) {
        weather_set_preset(WEATHER_HURRICANE, false);
    } else if (g_weather.target_preset == WEATHER_HURRICANE) {
        weather_set_preset(WEATHER_GOLDEN_SUNSET, false);
    }

    g_combat.open_world_mode = true;
    g_combat.gold = g_world.gold;
    float isl_r = g_island.visible ? g_island.radius : 0.0f;
    if (forced_fleet_idx >= 0 && forced_fleet_idx < WORLD_MAX_FLEETS && g_world.fleets[forced_fleet_idx].active) {
        combat_spawn_overworld_encounter(g_ships, MAX_SCENE_SHIPS, &g_world.fleets[forced_fleet_idx],
                                         g_island.pos, isl_r, false, false);
    } else {
        combat_clear_enemies(g_ships, MAX_SCENE_SHIPS);
    }

    g_cam.orbit_yaw = g_player.yaw + DEG2RAD_F(-22.0f);
    g_cam.orbit_pitch = DEG2RAD_F(-10.0f);
    g_cam.orbit_dist = 27.0f;
    g_cam.free_look = false;
    g_cam_mode = CAM_CHASE;
    g_state = STATE_SEA_3D;
}

static bool player_can_open_chart(void) {
    if (g_player.sinking) return false;
    for (int i = 1; i < MAX_SCENE_SHIPS; i++) {
        if (!g_ships[i].active || g_ships[i].sinking || g_ships[i].surrendered) continue;
        if (g_combat.ai[i].passive) continue;
        float ex = g_ships[i].pos.x - g_player.pos.x;
        float ez = g_ships[i].pos.z - g_player.pos.z;
        if (ex * ex + ez * ez < 55.0f * 55.0f) return false;
    }
    return true;
}
#endif

static void update_camera(float dt) {
    Vec3 focus = v3(g_player.pos.x, g_player.pos.y + 3.2f, g_player.pos.z);

    if (g_spyglass_on) {
        /* Unobstructed Crow's Nest 360-degree Masthead Spyglass! Pan cleanly with D-Pad! */
        float cy = cosf(g_cam.orbit_yaw), sy = sinf(g_cam.orbit_yaw);
        float cp = cosf(g_cam.orbit_pitch), sp = sinf(g_cam.orbit_pitch);
        g_cam.pos = v3(g_player.pos.x, g_player.pos.y + 11.2f, g_player.pos.z);
        focus = v3(g_cam.pos.x + sy * cp * 120.0f,
                   g_cam.pos.y + sp * 120.0f,
                   g_cam.pos.z + cy * cp * 120.0f);
    } else if (g_cam_mode == CAM_HELM || g_cam_mode == CAM_PORT_AIM || g_cam_mode == CAM_STBD_AIM) {
        float cy = cosf(g_player.yaw), sy = sinf(g_player.yaw);
        float cp = cosf(g_player.pitch), sp = sinf(g_player.pitch);
        float cr = cosf(g_player.roll + g_player.list_roll), sr = sinf(g_player.roll + g_player.list_roll);

        Vec3 rx = v3(cr * cy + (sr * sp) * sy, sr * cp, -cr * sy + (sr * sp) * cy);
        Vec3 ry = v3(-sr * cy + (cr * sp) * sy, cr * cp, sr * sy + (cr * sp) * cy);
        Vec3 rz = v3(cp * sy, -sp, cp * cy);

        Vec3 lpos, ltgt;
        if (g_cam_mode == CAM_HELM) {
            /* Captain's port quarterdeck rail view: clear sightline past sails down the deck & over the sea! */
            lpos = v3(-(g_player.beam_m * 0.72f + 0.3f), 3.35f, -(g_player.length_m * 0.54f));
            ltgt = v3( 0.85f, 2.35f, 22.0f);
        } else if (g_cam_mode == CAM_PORT_AIM) {
            /* Dedicated Port Broadside Aim Cam: right at the port rail, 100% unobstructed view down L arc! */
            lpos = v3(-(g_player.beam_m * 0.52f + 0.35f), 3.25f, -2.4f);
            ltgt = v3(-36.0f, 1.45f, -2.4f);
        } else {
            /* Dedicated Starboard Broadside Aim Cam: right at the stbd rail, 100% unobstructed view down R arc! */
            lpos = v3( (g_player.beam_m * 0.52f + 0.35f), 3.25f, -2.4f);
            ltgt = v3( 36.0f, 1.45f, -2.4f);
        }
        g_cam.pos = v3(
            g_player.pos.x + lpos.x * rx.x + lpos.y * ry.x + lpos.z * rz.x,
            g_player.pos.y + lpos.x * rx.y + lpos.y * ry.y + lpos.z * rz.y,
            g_player.pos.z + lpos.x * rx.z + lpos.y * ry.z + lpos.z * rz.z
        );
        focus = v3(
            g_player.pos.x + ltgt.x * rx.x + ltgt.y * ry.x + ltgt.z * rz.x,
            g_player.pos.y + ltgt.x * rx.y + ltgt.y * ry.y + ltgt.z * rz.y,
            g_player.pos.z + ltgt.x * rx.z + ltgt.y * ry.z + ltgt.z * rz.z
        );
    } else {
        if (g_cam_mode == CAM_CHASE) {
            float target_yaw = g_player.yaw + DEG2RAD_F(-22.0f);
            float diff = target_yaw - g_cam.orbit_yaw;
            while (diff > PI_F)  diff -= TWO_PI_F;
            while (diff < -PI_F) diff += TWO_PI_F;
            g_cam.orbit_yaw += diff * clampf(dt * 2.2f, 0.0f, 1.0f);
            float target_dist = 25.5f + clampf(g_player.speed * 0.32f, 0.0f, 3.2f);
            g_cam.orbit_dist += (target_dist - g_cam.orbit_dist) * clampf(dt * 2.5f, 0.0f, 1.0f);
        }

        float cy = cosf(g_cam.orbit_yaw), sy = sinf(g_cam.orbit_yaw);
        float cp = cosf(g_cam.orbit_pitch), sp = sinf(g_cam.orbit_pitch);
        g_cam.pos = v3(
            focus.x - sy * cp * g_cam.orbit_dist,
            focus.y - sp * g_cam.orbit_dist,
            focus.z - cy * cp * g_cam.orbit_dist
        );
    }

    float min_cam_y = ocean_get_height(g_cam.pos.x, g_cam.pos.z) + 1.35f;
    if (g_cam.pos.y < min_cam_y) g_cam.pos.y = min_cam_y;

    Vec3 look = v3_sub(focus, g_cam.pos);
    g_cam.yaw = atan2f(look.x, look.z);
    float horiz = sqrtf(look.x * look.x + look.z * look.z);
    g_cam.pitch = atan2f(look.y, horiz);

    if (g_cam.shake > 0.001f) {
        g_cam.yaw   += ((float)(rand() % 100) - 50.0f) * 0.0005f * g_cam.shake;
        g_cam.pitch += ((float)(rand() % 100) - 50.0f) * 0.0005f * g_cam.shake;
        g_cam.shake -= dt * 2.6f;
        if (g_cam.shake < 0.0f) g_cam.shake = 0.0f;
    }
}

typedef struct {
    double sky_ms;
    double geom_ms;
    double rast_ms;
    double aux_wait_ms;
} SceneProf;

static int build_scene_dl(R3DTarget *t, SceneProf *prof) {
    double t0 = 0, t1 = 0;
    float fov = g_spyglass_on ? 26.0f : 66.0f;
    camera3d_build_basis(&g_cam, g_disp.render_w, g_disp.render_h, fov);
    r3d_begin(t, g_disp.scene_buf, g_disp.bloom_buf,
              g_disp.render_w, g_disp.render_h, g_disp.scene_stride);

    /* 1. Sky dome, clouds, blazing sun/moon, stars & lightning */
    if (prof) t0 = mono_ms();
    int sky_bot = ocean_render_sky(t, &g_cam);
    if (prof) { t1 = mono_ms(); prof->sky_ms += t1 - t0; t0 = t1; }

    /* 2. Emit ocean (up to 8 ships' hull cutouts & wakes), god-rays, island, reflections, fleet & FX! */
    OceanSceneHints hints;
    memset(&hints, 0, sizeof(hints));
    for (int i = 0; i < MAX_SCENE_SHIPS && hints.ship_count < OCEAN_MAX_SHIPS; i++) {
        if (!g_ships[i].active) continue;
        ship_voxel_fill_ocean_hints(&g_ships[i], &hints.ships[hints.ship_count++]);
    }
    hints.island_pos = g_island.pos;
    hints.island_radius = g_island.visible ? g_island.radius : 0.0f;
    ocean_render_godrays(t, &g_cam);
    ocean_render_water(t, &g_cam, &hints);
    island_render(t, &g_cam);
    sealife_render(t, &g_cam, g_combat.alive_enemies > 0);
    for (int i = 0; i < MAX_SCENE_SHIPS; i++) {
        if (g_ships[i].active) ship_voxel_render_reflection(t, &g_cam, &g_ships[i]);
    }
    for (int i = 0; i < MAX_SCENE_SHIPS; i++) {
        if (g_ships[i].active) ship_voxel_render(t, &g_cam, &g_ships[i]);
    }
    combat_render(t, &g_cam, g_ships, MAX_SCENE_SHIPS);
    fx_render(t, &g_cam);
    if (prof) { t1 = mono_ms(); prof->geom_ms += t1 - t0; }

    return sky_bot;
}

static void render_scene(R3DTarget *t, SceneProf *prof, bool use_aux) {
    int sky_bot = build_scene_dl(t, prof);

    double t0 = prof ? mono_ms() : 0.0;
    rgb565_t deep565 = rgb565_pack((int)g_weather.water_deep.x,
                                   (int)g_weather.water_deep.y,
                                   (int)g_weather.water_deep.z);
    r3d_flush_bands(t, sky_bot, deep565,
                    (int)g_weather.water_spec_col.x,
                    (int)g_weather.water_spec_col.y,
                    (int)g_weather.water_spec_col.z,
                    (int)g_weather.water_foam.x,
                    (int)g_weather.water_foam.y,
                    (int)g_weather.water_foam.z,
                    use_aux);
    /* Driving hurricane rain & airborne wind ribbons on top of finalized RGB565 frame */
    ocean_render_weather_fx(t, &g_cam);
    if (prof) {
        prof->rast_ms += mono_ms() - t0;
        prof->aux_wait_ms += g_aux_bridge.last_aux_wait_ms;
    }
}

#ifdef HOST_BUILD
static int run_host_showcase(void) {
    r3d_init();
    aux_bridge_init(g_water_ripple_tex);
    if (!display_init(&g_disp, 320, 240)) return 1;
    init_world();

    struct {
        WeatherPreset preset;
        const char   *filename;
        float         orbit_yaw_deg;
        float         orbit_pitch_deg;
        float         orbit_dist;
        bool          do_broadside;
        bool          force_lightning;
        CamMode       cam_mode;
    } shots[5] = {
        { WEATHER_TROPICAL_NOON, "build/shot_1_noon.ppm",       -18.0f, -10.5f, 27.0f, false, false, CAM_FREELOOK },
        { WEATHER_GOLDEN_SUNSET, "build/shot_2_sunset.ppm",     -16.0f,  -8.0f, 29.0f, true,  false, CAM_FREELOOK },
        { WEATHER_MOONLIT_NIGHT, "build/shot_3_night.ppm",       32.0f,  -8.5f, 26.5f, false, false, CAM_FREELOOK },
        { WEATHER_HURRICANE,     "build/shot_4_hurricane.ppm",    6.0f, -12.0f, 31.0f, true,  true,  CAM_FREELOOK },
        { WEATHER_GOLDEN_SUNSET, "build/shot_5_stbd_aim.ppm",     0.0f,   0.0f, 25.0f, false, false, CAM_STBD_AIM }
    };

    for (int i = 0; i < 5; i++) {
        init_world();
        weather_set_preset(shots[i].preset, true);
        g_cam_mode = shots[i].cam_mode;
        g_cam.free_look = (g_cam_mode == CAM_FREELOOK);
        g_cam.orbit_yaw = DEG2RAD_F(shots[i].orbit_yaw_deg);
        g_cam.orbit_pitch = DEG2RAD_F(shots[i].orbit_pitch_deg);
        g_cam.orbit_dist = shots[i].orbit_dist;

        /* Distinct scenic geography & ship choreography per shot (zero ships ramming islands!) */
        if (i == 0) {
            /* Tropical Noon: Cruising parallel past a Coral Atoll & Lighthouse with leaping dolphins! */
            island_init_seeded(v3(-62.0f, 0.0f, 118.0f), 42.0f, DEG2RAD_F(135.0f), 0x167001U, 1, 0, true, true, -1);
            g_player.pos = v3(0.0f, 0.0f, 0.0f);
            g_player.yaw = DEG2RAD_F(12.0f);
            g_ships[1].active = false;
            g_combat.alive_enemies = 0;
        } else if (i == 1) {
            /* Golden Sunset Broadside: Open-sea duel with a Spanish Galleon, distant Twin-Peak island! */
            island_init_seeded(v3(-105.0f, 0.0f, 165.0f), 48.0f, DEG2RAD_F(140.0f), 0x167002U, 0, 1, true, true, -1);
            g_player.pos = v3(0.0f, 0.0f, 0.0f);
            g_player.yaw = DEG2RAD_F(8.0f);
            ShipStyle sp_st = { PAINT_SPANISH, SAIL_IVORY, false, false };
            ship_voxel_build(&g_ships[1], SHIP_GALLEON, &sp_st, false);
            snprintf(g_ships[1].name, sizeof(g_ships[1].name), "SAN FELIPE");
            g_ships[1].pos = v3(18.0f, 0.0f, 22.0f);
            g_ships[1].yaw = DEG2RAD_F(10.0f);
            g_ships[1].active = true;
            g_combat.alive_enemies = 1;
        } else if (i == 2) {
            /* Starlit Night: Glowing lanterns gliding past a Citadel Fortress & sweeping Lighthouse Beam! */
            island_init_seeded(v3(68.0f, 0.0f, 125.0f), 42.0f, DEG2RAD_F(225.0f), 0x167003U, 3, 2, true, true, -1);
            g_player.pos = v3(0.0f, 0.0f, 0.0f);
            g_player.yaw = DEG2RAD_F(-10.0f);
            g_ships[1].pos = v3(-26.0f, 0.0f, 28.0f);
            g_ships[1].yaw = DEG2RAD_F(-14.0f);
            g_ships[1].active = true;
            g_combat.alive_enemies = 1;
        } else if (i == 3) {
            /* TRUE 3-Ship Open-Ocean Hurricane Fleet Battle (Player + Royal Frigate + Spanish Brigantine!) */
            g_island.visible = false; /* Pure open-ocean tempest -> plenty of tri headroom for 3 full warships! */
            g_player.pos = v3(0.0f, 0.0f, 0.0f);
            g_player.yaw = DEG2RAD_F(6.0f);

            ShipStyle rn_st = { PAINT_ROYAL_NAVY, SAIL_IVORY, true, false };
            ship_voxel_build(&g_ships[1], SHIP_FRIGATE, &rn_st, false);
            snprintf(g_ships[1].name, sizeof(g_ships[1].name), "HMS RESOLUTE");
            g_ships[1].pos = v3(19.0f, 0.0f, 17.0f);
            g_ships[1].yaw = DEG2RAD_F(14.0f);
            g_ships[1].active = true;

            ShipStyle sp_st = { PAINT_SPANISH, SAIL_WEATHERED, false, false };
            ship_voxel_build(&g_ships[2], SHIP_BRIGANTINE, &sp_st, false);
            snprintf(g_ships[2].name, sizeof(g_ships[2].name), "SANTA CRUZ");
            g_ships[2].pos = v3(-17.0f, 0.0f, 34.0f);
            g_ships[2].yaw = DEG2RAD_F(-18.0f);
            g_ships[2].active = true;
            g_combat.alive_enemies = 2;
        } else {
            /* Starboard Broadside Aim Cam over open sunset water */
            island_init_seeded(v3(135.0f, 0.0f, 40.0f), 40.0f, DEG2RAD_F(260.0f), 0x167004U, 0, 0, true, true, -1);
            g_player.pos = v3(0.0f, 0.0f, 0.0f);
            g_player.yaw = DEG2RAD_F(0.0f);
            g_ships[1].pos = v3(28.0f, 0.0f, 2.0f);
            g_ships[1].yaw = DEG2RAD_F(4.0f);
        }

        for (int f = 0; f < 32; f++) {
            ocean_update(0.033f);
            island_update(0.033f);
            ship_voxel_update(&g_player, 0.033f, 0.0f);
            for (int si = 1; si < MAX_SCENE_SHIPS; si++) {
                if (g_ships[si].active) ship_voxel_update(&g_ships[si], 0.033f, 0.0f);
            }
            fx_update(0.033f, g_ships, MAX_SCENE_SHIPS);
        }

        if (shots[i].do_broadside) {
            ship_voxel_hit_world(&g_ships[1], v3(g_ships[1].pos.x - 1.4f, g_ships[1].pos.y + 1.8f, g_ships[1].pos.z + 1.5f), v3(1, 0, 0), AMMO_ROUND);
            g_player.reload_stbd = 0.0f;
            fx_fire_broadside(&g_player, true, (i == 3) ? AMMO_CHAIN : AMMO_ROUND);
            if (i == 3 && g_ships[2].active) {
                g_ships[2].reload_stbd = 0.0f;
                fx_fire_broadside(&g_ships[2], true, AMMO_ROUND);
            }
            for (int f = 0; f < 9; f++) {
                ocean_update(0.033f);
                ship_voxel_update(&g_player, 0.033f, 0.0f);
                for (int si = 1; si < MAX_SCENE_SHIPS; si++) {
                    if (g_ships[si].active) ship_voxel_update(&g_ships[si], 0.033f, 0.0f);
                }
                fx_update(0.033f, g_ships, MAX_SCENE_SHIPS);
                combat_update_fleet(g_ships, MAX_SCENE_SHIPS, g_island.pos, g_island.visible ? g_island.radius : 0.0f, 0.033f, NULL, 0);
            }
        } else {
            combat_update_fleet(g_ships, MAX_SCENE_SHIPS, g_island.pos, g_island.visible ? g_island.radius : 0.0f, 0.033f, NULL, 0);
        }
        if (shots[i].force_lightning) {
            g_weather.lightning_flash = 0.72f;
            g_weather.lightning_x = 0.74f;
        }

        update_camera(0.033f);

        R3DTarget rt;
        if (i == 0) {
            /* Show living bow-riding dolphins & breaching whale in Tropical Noon showcase shot! */
            int saved_alive = g_combat.alive_enemies;
            g_combat.alive_enemies = 0;
            sealife_reset_for_showcase(g_player.pos, g_player.yaw);
            (void)saved_alive;
        }
        double t0 = mono_ms();
        render_scene(&rt, NULL, false);
        float ms = (float)(mono_ms() - t0);

        HudState hs;
        memset(&hs, 0, sizeof(hs));
        hs.fps = (ms > 0.01f) ? (1000.0f / ms) : 999.0f;
        hs.frame_ms = ms;
        hs.tris = rt.tris_drawn;
        hs.render_w = g_disp.render_w;
        hs.render_h = g_disp.render_h;
        hs.ship_yaw = g_player.yaw;
        hs.wind_yaw = atan2f(g_weather.wind_dir.x, g_weather.wind_dir.z);
        hs.wind_eff = g_player.wind_eff;
        hs.ship_speed = g_player.speed;
        hs.sail_furl = g_player.sail_furl;
        const VoxelShip *tgt = (g_combat.target_idx >= 1 && g_combat.target_idx < MAX_SCENE_SHIPS && g_ships[g_combat.target_idx].active)
                             ? &g_ships[g_combat.target_idx] : &g_ships[1];
        hs.player_hp_pct = (int)(g_player.hull_hp * 100.0f / (g_player.max_hull_hp + 0.01f) + 0.5f);
        hs.player_crew = g_player.crew;
        hs.target_hp_pct = (int)(tgt->hull_hp * 100.0f / (tgt->max_hull_hp + 0.01f) + 0.5f);
        hs.target_sail_pct = (int)(tgt->sail_pct + 0.5f);
        hs.target_crew = tgt->crew;
        hs.reload_port_frac = clampf(1.0f - g_player.reload_port / g_player.base_reload_s, 0.0f, 1.0f);
        hs.reload_stbd_frac = clampf(1.0f - g_player.reload_stbd / g_player.base_reload_s, 0.0f, 1.0f);
        hs.in_arc_port = g_combat.in_arc_port;
        hs.in_arc_stbd = g_combat.in_arc_stbd;
        hs.enemy_surrendered = tgt->surrendered;
        hs.can_board = (combat_find_boardable(g_ships, MAX_SCENE_SHIPS) >= 0);
        hs.player_sinking = g_player.sinking;
        hs.enemy_ai_type = (g_combat.target_idx >= 1) ? (int)g_combat.ai[g_combat.target_idx].personality : 0;
        hs.ammo_type = (int)g_player.ammo;
        hs.gold = g_combat.gold;
        hs.victories = g_combat.ships_sunk + g_combat.prizes_captured;
        hs.free_look = (g_cam_mode == CAM_FREELOOK);
        hs.ammo_label = ammo_type_name(g_player.ammo);
        hs.enemy_name = tgt->name;
        hs.cam_label = cam_mode_name(g_cam_mode);
        hs.bloom_on = g_disp.bloom_enabled;
        hs.aux_on = false;
        hs.show_perf = false;
        hs.aim_cam_side = (g_cam_mode == CAM_PORT_AIM) ? -1 : ((g_cam_mode == CAM_STBD_AIM) ? 1 : 0);
        hs.aim_range_m = (int)(ship_voxel_get_gun_range(&g_player) + 0.5f);
        hs.alive_enemies = g_combat.alive_enemies;
        static const float shot_hrs[5] = { 12.5f, 17.8f, 23.2f, 15.4f, 17.6f };
        hs.time_of_day = shot_hrs[i];
        hs.weather_label = weather_name(shots[i].preset);
        hs.toast_msg = shots[i].do_broadside ? "BROADSIDE HIT!" : "";

        display_host_save_ppm(&g_disp, shots[i].filename, g_weather.bloom_strength, hud_draw_native, &hs);
        printf("Rendered %-28s | %.2f ms | tris=%d (culled=%d) | enemy_hull=%d%%\n",
               shots[i].filename, ms, rt.tris_drawn, rt.tris_culled, hs.target_hp_pct);
    }

    /* Alpha 0.2 Visual Showcase: Live 3D Title Screen, 5-Shape 24km Overworld, 3D Brass Spyglass & Pause Menu! */
    world_init(0, &g_player);
    world_ui_init();

    /* Shot 6: Live 3D Sunset Title Screen orbiting anchored Brigantine off Port Royal! */
    weather_update_dynamic(0.033f, 17.8f, 0.0f, g_world.wind_yaw, 0);
    Vec3 t_anc = world_port_anchorage(&g_world.ports[0], 115.0f);
    g_player.pos = t_anc;
    g_player.yaw = g_world.ports[0].harbor_ang + DEG2RAD_F(150.0f);
    combat_clear_enemies(g_ships, MAX_SCENE_SHIPS);
    island_sync_world(g_player.pos);
    g_cam_mode = CAM_FREELOOK; g_cam.free_look = true;
    g_cam.orbit_yaw = g_player.yaw + DEG2RAD_F(-34.0f);
    g_cam.orbit_pitch = DEG2RAD_F(-8.0f);
    g_cam.orbit_dist = 24.5f;
    for (int f = 0; f < 10; f++) { ocean_update(0.033f); ship_voxel_update(&g_player, 0.033f, 0.0f); }
    update_camera(0.033f);
    R3DTarget rt6;
    render_scene(&rt6, NULL, false);
    TitleState ts_shot;
    memset(&ts_shot, 0, sizeof(ts_shot));
    ts_shot.has_save = true;
    snprintf(ts_shot.save_summary, sizeof(ts_shot.save_summary), "BRIGANTINE  650G  5/1670");
    ts_shot.cursor = 0;
    display_host_save_ppm(&g_disp, "build/shot_6_title.ppm", g_weather.bloom_strength, hud_draw_title, &ts_shot);
    printf("Rendered build/shot_6_title.ppm   | Live 3D Golden Sunset Title Screen\n");

    /* Shot 7: 24km 5-Shape Scrolling Overworld near Tortuga / Port-au-Prince Horseshoe Bays! */
    g_world.px = g_world.ports[1].x + 280.0f;
    g_world.pz = g_world.ports[1].z - 520.0f;
    g_world.pyaw = DEG2RAD_F(35.0f);
    world_ui_init();
    for (int step = 0; step < 18; step++) {
        world_update_sim(0.05f, 38.0f, 0.0f, 0.9f, true, &g_player);
        world_ui_record_wake(0.05f);
        world_ui_tick(0.05f);
    }
    g_world_ui.nearest_port  = world_find_nearest_port(g_world.px, g_world.pz, 12000.0f, &g_world_ui.nearest_port_dist);
    g_world_ui.dockable_port = world_find_dockable_port(g_world.px, g_world.pz);
    display_host_save_ppm(&g_disp, "build/shot_7_overworld.ppm", 0.0f, world_ui_draw_overworld, &g_player);
    printf("Rendered build/shot_7_overworld.ppm | 24km 5-Shape Scrolling Overworld (Horseshoe Bays)\n");

    /* Shot 8: Working Y 3D Brass Spyglass (Crow's Nest 2.5x unobstructed zoom on Port Royal Fortress!) */
    weather_update_dynamic(0.033f, 13.5f, 0.0f, g_world.wind_yaw, 0);
    g_player.pos = world_port_anchorage(&g_world.ports[0], 195.0f);
    g_player.yaw = g_world.ports[0].harbor_ang + PI_F;
    island_sync_world(g_player.pos);
    g_cam.orbit_yaw = g_player.yaw;
    g_cam.orbit_pitch = DEG2RAD_F(-2.0f);
    g_spyglass_on = true;
    update_camera(0.033f);
    R3DTarget rt8;
    render_scene(&rt8, NULL, false);
    g_spyglass_on = false;
    HudState hs8;
    memset(&hs8, 0, sizeof(hs8));
    hs8.spyglass_on = true;
    hs8.spyglass_title = "PORT ROYAL (ENGLAND)";
    hs8.spyglass_sub   = "HARBOR PORT  0.4KM  FRIENDLY";
    display_host_save_ppm(&g_disp, "build/shot_8_spyglass3d.ppm", g_weather.bloom_strength, hud_draw_native, &hs8);
    printf("Rendered build/shot_8_spyglass3d.ppm | 3D Brass Spyglass 2.5x Zoom Lens\n");

    /* Shot 9: Proper START Pause Menu over 3D Harbor */
    PauseState ps9;
    memset(&ps9, 0, sizeof(ps9));
    ps9.open = true; ps9.cursor = 3;
    ps9.vals[2] = "240X180"; ps9.vals[3] = "STUDIO OST"; ps9.vals[4] = "AUTO SCORE";
    ps9.vals[5] = "DYNAMIC 24H"; ps9.vals[6] = "ON"; ps9.vals[7] = "OFF";
    hs8.spyglass_on = false; hs8.pause = &ps9; hs8.gold = 650; hs8.time_of_day = 15.6f;
    hs8.player_hp_pct = 100; hs8.player_crew = 46; hs8.port_name = "PORT ROYAL";
    hs8.reload_port_frac = 1.0f; hs8.reload_stbd_frac = 1.0f;
    display_host_save_ppm(&g_disp, "build/shot_9_pause.ppm", g_weather.bloom_strength, hud_draw_native, &hs8);
    printf("Rendered build/shot_9_pause.ppm   | Proper START Captain's Menu\n");

    display_shutdown(&g_disp);
    return 0;
}

static int run_host_demo_reel(void) {
    r3d_init();
    aux_bridge_init(g_water_ripple_tex);
    if (!display_init(&g_disp, 320, 240)) return 1;

    char path[128];
    int fidx = 0;

    /* Clip 1 (36 frames = 1.8s): Live 3D Golden-Sunset Title Screen ("WOLVES OF THE SPANISH MAIN") */
    world_init(0, &g_player);
    world_ui_init();
    g_player.pos = world_port_anchorage(&g_world.ports[0], 115.0f);
    g_player.yaw = g_world.ports[0].harbor_ang + DEG2RAD_F(145.0f);
    g_player.sail_furl = 0.0f;
    island_sync_world(g_player.pos);
    combat_clear_enemies(g_ships, MAX_SCENE_SHIPS);
    g_cam_mode = CAM_FREELOOK; g_cam.free_look = true;
    g_cam.orbit_yaw = g_player.yaw + DEG2RAD_F(24.0f);
    g_cam.orbit_pitch = DEG2RAD_F(-8.5f);
    g_cam.orbit_dist = 24.5f;
    TitleState ts;
    memset(&ts, 0, sizeof(ts));
    ts.has_save = false; ts.cursor = 1;
    for (int f = 0; f < 36; f++) {
        weather_update_dynamic(0.05f, 17.75f, 0.0f, g_world.wind_yaw, 0);
        ocean_update(0.05f);
        island_update(0.05f);
        ship_voxel_update(&g_player, 0.05f, 0.0f);
        g_cam.orbit_yaw += 0.018f;
        update_camera(0.05f);
        R3DTarget rt;
        render_scene(&rt, NULL, false);
        snprintf(path, sizeof(path), "build/reel/frame_%03d.ppm", fidx++);
        display_host_save_ppm(&g_disp, path, g_weather.bloom_strength, hud_draw_title, &ts);
    }

    /* Clip 2 (54 frames = 2.7s): Open-Sea Golden Sunset Fleet Battle (distant port horizon, ZERO beaching!) */
    init_world();
    weather_set_preset(WEATHER_GOLDEN_SUNSET, true);
    /* Place scenic lighthouse/fort island far off port horizon so ships sail in wide-open deep water! */
    island_init_seeded(v3(-105.0f, 0.0f, 175.0f), 46.0f, DEG2RAD_F(135.0f), 0x167002U, 0, 1, true, true, -1);
    g_player.pos = v3(0.0f, 0.0f, 0.0f);
    g_player.yaw = DEG2RAD_F(8.0f);
    ShipStyle rn_r = { PAINT_ROYAL_NAVY, SAIL_IVORY, true, false };
    ship_voxel_build(&g_ships[1], SHIP_FRIGATE, &rn_r, false);
    snprintf(g_ships[1].name, sizeof(g_ships[1].name), "HMS RESOLUTE");
    g_ships[1].pos = v3(20.0f, 0.0f, 16.0f);
    g_ships[1].yaw = DEG2RAD_F(10.0f);
    g_ships[1].active = true;

    ShipStyle sp_r = { PAINT_SPANISH, SAIL_WEATHERED, false, false };
    ship_voxel_build(&g_ships[2], SHIP_BRIGANTINE, &sp_r, false);
    snprintf(g_ships[2].name, sizeof(g_ships[2].name), "SANTA CRUZ");
    g_ships[2].pos = v3(-18.0f, 0.0f, 34.0f);
    g_ships[2].yaw = DEG2RAD_F(2.0f);
    g_ships[2].active = true;
    g_combat.alive_enemies = 2;

    g_cam_mode = CAM_FREELOOK; g_cam.free_look = true;
    g_cam.orbit_yaw = DEG2RAD_F(-16.0f);
    g_cam.orbit_pitch = DEG2RAD_F(-9.5f);
    g_cam.orbit_dist = 28.5f;
    for (int f = 0; f < 18; f++) {
        ocean_update(0.04f);
        island_update(0.04f);
        ship_voxel_update(&g_player, 0.04f, 0.0f);
        ship_voxel_update(&g_ships[1], 0.04f, 0.0f);
        ship_voxel_update(&g_ships[2], 0.04f, 0.0f);
    }
    for (int f = 0; f < 54; f++) {
        if (f == 8) {
            fx_fire_broadside(&g_player, true, AMMO_ROUND);
        }
        if (f == 22) {
            ship_voxel_hit_world(&g_ships[1],
                v3(g_ships[1].pos.x - 1.2f, g_ships[1].pos.y + 2.0f, g_ships[1].pos.z + 1.0f),
                v3(1, 0, 0), AMMO_ROUND);
        }
        if (f == 28) {
            fx_fire_broadside(&g_ships[2], true, AMMO_ROUND);
        }
        if (f == 34) {
            fx_fire_broadside(&g_ships[1], false, AMMO_ROUND);
        }
        ocean_update(0.05f);
        island_update(0.05f);
        ship_voxel_update(&g_player, 0.05f, 0.03f);
        ship_voxel_update(&g_ships[1], 0.05f, -0.04f);
        ship_voxel_update(&g_ships[2], 0.05f, 0.05f);
        fx_update(0.05f, g_ships, MAX_SCENE_SHIPS);
        g_cam.orbit_yaw += 0.012f;
        update_camera(0.05f);
        R3DTarget rt;
        render_scene(&rt, NULL, false);

        HudState hs;
        memset(&hs, 0, sizeof(hs));
        hs.ship_yaw = g_player.yaw;
        hs.wind_yaw = atan2f(g_weather.wind_dir.x, g_weather.wind_dir.z);
        hs.ship_speed = g_player.speed;
        hs.sail_furl = g_player.sail_furl;
        hs.time_of_day = 17.8f;
        hs.player_hp_pct = 96;
        hs.player_crew = g_player.crew;
        hs.target_hp_pct = (int)(g_ships[1].hull_hp * 100.0f / (g_ships[1].max_hull_hp + 0.01f));
        hs.target_sail_pct = (int)(g_ships[1].sail_pct + 0.5f);
        hs.target_crew = g_ships[1].crew;
        hs.reload_port_frac = 1.0f;
        hs.reload_stbd_frac = clampf(1.0f - g_player.reload_stbd / g_player.base_reload_s, 0.0f, 1.0f);
        hs.in_arc_stbd = true;
        hs.gold = 650;
        hs.alive_enemies = 2;
        hs.enemy_name = g_ships[1].name;
        hs.port_name = "CARIBBEAN SEA";
        hs.toast_msg = (f >= 22 && f <= 42) ? "BROADSIDE HIT!" : "";
        snprintf(path, sizeof(path), "build/reel/frame_%03d.ppm", fidx++);
        display_host_save_ppm(&g_disp, path, g_weather.bloom_strength, hud_draw_native, &hs);
    }

    /* Clip 3 (30 frames = 1.5s): Smooth Open-Strait Overworld Sailing past Tortuga & Port-au-Prince (ZERO collision!) */
    world_init(0, &g_player);
    world_ui_init();
    /* Open Windward Strait south of Tortuga (13850, 10200), sailing cleanly East-Southeast between the islands! */
    g_world.px = g_world.ports[1].x - 380.0f;
    g_world.pz = g_world.ports[1].z - 420.0f;
    g_world.pyaw = DEG2RAD_F(96.0f);
    for (int f = 0; f < 30; f++) {
        world_update_sim(0.05f, 38.0f, 0.0f, 1.0f, true, &g_player);
        world_ui_tick(0.05f);
        world_ui_record_wake(0.05f);
        g_world_ui.nearest_port  = world_find_nearest_port(g_world.px, g_world.pz, 12000.0f, &g_world_ui.nearest_port_dist);
        g_world_ui.dockable_port = world_find_dockable_port(g_world.px, g_world.pz);
        snprintf(path, sizeof(path), "build/reel/frame_%03d.ppm", fidx++);
        display_host_save_ppm(&g_disp, path, 0.0f, world_ui_draw_overworld, &g_player);
    }

    display_shutdown(&g_disp);
    printf("Rendered %d demo-reel frames into build/reel/\n", fidx);
    return 0;
}
#else

/* Bit-exact Silicon Self-Test: compares Core 0 vs 330 MHz AUX across the entire bottom band! */
static int run_aux_selftest(void) {
    if (!g_aux_bridge.hw_active) {
        printf("SELFTEST FAIL: AUX not active!\n");
        return 1;
    }
    init_world();
    weather_set_preset(WEATHER_GOLDEN_SUNSET, true);
    for (int f = 0; f < 20; f++) {
        ocean_update(0.033f);
        ship_voxel_update(&g_player, 0.033f, 0.0f);
        for (int si = 1; si < MAX_SCENE_SHIPS; si++) {
            if (g_ships[si].active) ship_voxel_update(&g_ships[si], 0.033f, 0.0f);
        }
    }
    update_camera(0.033f);

    R3DTarget rt;
    int sky_bot = build_scene_dl(&rt, NULL);
    rgb565_t deep565 = rgb565_pack((int)g_weather.water_deep.x,
                                   (int)g_weather.water_deep.y,
                                   (int)g_weather.water_deep.z);
    int sr = (int)g_weather.water_spec_col.x;
    int sg = (int)g_weather.water_spec_col.y;
    int sb = (int)g_weather.water_spec_col.z;
    int fr = (int)g_weather.water_foam.x;
    int fg = (int)g_weather.water_foam.y;
    int fb = (int)g_weather.water_foam.z;

    int num_bands = (rt.h + (int)CORSAIR_BAND_H - 1) / (int)CORSAIR_BAND_H;
    int split = num_bands / 2;
    int y_split = split * (int)CORSAIR_BAND_H;

    /* 1. Reference render on Core 0 */
    r3d_raster_bands_core0(&rt, 0, num_bands, sky_bot, deep565, sr, sg, sb, fr, fg, fb);
    uint16_t *ref_fb = (uint16_t *)malloc((size_t)(rt.h * rt.stride) * sizeof(uint16_t));
    memcpy(ref_fb, rt.color, (size_t)(rt.h * rt.stride) * sizeof(uint16_t));

    /* 2. Re-render sky + run AUX on [split .. num_bands) */
    sky_bot = build_scene_dl(&rt, NULL);
    g_aux_bridge.split_band = split;
    r3d_flush_bands(&rt, sky_bot, deep565, sr, sg, sb, fr, fg, fb, true);
    aux_bridge_sync_fb_from_device(y_split, rt.h, rt.stride * 2);

    int total_px = 0, diffs = 0;
    for (int y = y_split; y < rt.h; y++) {
        for (int x = 0; x < rt.w; x++) {
            total_px++;
            uint16_t a = ref_fb[y * rt.stride + x];
            uint16_t b = rt.color[y * rt.stride + x];
            if (a != b) {
                if (diffs < 5) {
                    printf("  DIFF at (%d,%d): core0=0x%04x aux=0x%04x\n", x, y, a, b);
                }
                diffs++;
            }
        }
    }
    free(ref_fb);
    printf("AUX SELFTEST (%dx%d bands %d..%d): %d/%d bit-exact (diffs=%d, aux_tris=%u)\n",
           rt.w, rt.h, split, num_bands, total_px - diffs, total_px, diffs, g_aux_bridge.last_aux_tris);
    return (diffs == 0) ? 0 : 1;
}
#endif

int main(int argc, char **argv) {
    srand(1337);
#ifdef HOST_BUILD
    if (argc > 1 && strcmp(argv[1], "--demo-reel") == 0) {
        return run_host_demo_reel();
    }
    return run_host_showcase();
#else
    int  bench_frames = 0;
    bool do_selftest = false;
    bool use_aux = true;
    int  init_w = 240, init_h = 180;

    for (int a = 1; a < argc; a++) {
        if (strcmp(argv[a], "--bench") == 0 && a + 1 < argc) bench_frames = atoi(argv[++a]);
        else if (strcmp(argv[a], "--selftest") == 0) do_selftest = true;
        else if (strcmp(argv[a], "--no-aux") == 0) use_aux = false;
        else if (strcmp(argv[a], "--320") == 0) { init_w = 320; init_h = 240; }
        else if (strcmp(argv[a], "--200") == 0) { init_w = 200; init_h = 150; }
    }

    r3d_init();
    aux_bridge_init(g_water_ripple_tex);

    if (!display_init(&g_disp, init_w, init_h)) {
        aux_bridge_shutdown();
        return 1;
    }

    if (do_selftest) {
        int rc = run_aux_selftest();
        display_shutdown(&g_disp);
        aux_bridge_shutdown();
        return rc;
    }

    init_world();
    /* Start Studio Lyria OST (.adp) + 330 MHz AUX stereo ocean surf, wind, cannon SFX & 16-Voice Synth! */
    if (bench_frames == 0) {
        music_init();
        aux_audio_start();
    }

    bool running = true;
    bool show_perf = false;
    float combat_music_timer = 0.0f;
    int  res_mode = (init_w == 320) ? 2 : ((init_w == 200) ? 0 : 1);
    int  weather_lock = 0; /* 0 = Continuous 24h Dynamic + Gradual Storms! */
    TitleState title_st;
    PauseState pause_st;
    memset(&title_st, 0, sizeof(title_st));
    memset(&pause_st, 0, sizeof(pause_st));
    static const char *k_res_names[3] = { "200X150", "240X180", "320X240" };

    if (bench_frames == 0) {
        world_init(0, &g_player);
        world_ui_init();
        title_st.has_save = world_has_saved_career(title_st.save_summary, sizeof(title_st.save_summary));
        title_st.cursor   = title_st.has_save ? 0 : 1;
        /* Live 3D Golden-Sunset Title Backdrop orbiting anchored ship off Port Royal! */
        Vec3 anc = world_port_anchorage(&g_world.ports[0], 120.0f);
        g_player.pos = anc;
        g_player.yaw = g_world.ports[0].harbor_ang + DEG2RAD_F(145.0f);
        g_player.sail_furl = 0.72f;
        combat_clear_enemies(g_ships, MAX_SCENE_SHIPS);
        island_sync_world(g_player.pos);
        g_cam_mode = CAM_FREELOOK;
        g_cam.free_look = true;
        g_cam.orbit_yaw = g_player.yaw + DEG2RAD_F(-35.0f);
        g_cam.orbit_pitch = DEG2RAD_F(-9.0f);
        g_cam.orbit_dist = 25.0f;
        g_state = STATE_TITLE;
    } else {
        g_state = STATE_SEA_3D;
    }

    Uint32 last_ticks = SDL_GetTicks();
    float fps_smooth = 30.0f;
    SceneProf prof = {0};
    double bench_t0 = mono_ms();
    double gpu_acc = 0.0, present_acc = 0.0;
    int frame_idx = 0;
    int tris_acc = 0;
    char spy_title[44] = {0}, spy_sub[44] = {0};

    /* True Triple-Buffered Tri-Core Ping-Pong Pipeline state (Core 0 + 330 MHz AUX + 197 MHz GC200!) */
    int      pipe_fb_slot    = 0;
    int      pipe_dl_slot    = 0;
    bool     pipe_has_aux    = false;
    int      pipe_split      = 0; /* 0 = AUX rasterizes 100% of frame while Core 0 builds next frame! */
    int      pipe_imbalance  = 0;
    int      pipe_last_bands = 0;
    int      prev_fb_slot    = 0;
    int      prev_w          = 0;
    int      prev_h          = 0;
    float    prev_bloom      = 0.0f;
    HudState prev_hs;
    char     prev_enemy_name[32] = {0};
    char     prev_toast[64]      = {0};
    char     prev_spy_t[44]      = {0};
    char     prev_spy_s[44]      = {0};
    memset(&prev_hs, 0, sizeof(prev_hs));

    while (running) {
        Uint32 now = SDL_GetTicks();
        float dt = (float)(now - last_ticks) * 0.001f;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0.001f) dt = 0.001f;
        last_ticks = now;

        world_ui_tick(dt);

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = false;
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode sym = ev.key.keysym.sym;

                /* ==================== LIVE 3D TITLE SCREEN INPUT ==================== */
                if (g_state == STATE_TITLE) {
                    if (title_st.options_open) {
                        if (sym == SDLK_UP)   title_st.opt_cursor = (title_st.opt_cursor + 4) % 5;
                        if (sym == SDLK_DOWN) title_st.opt_cursor = (title_st.opt_cursor + 1) % 5;
                        if (sym == SDLK_LALT || sym == SDLK_ESCAPE) title_st.options_open = false;
                        if (sym == SDLK_LEFT || sym == SDLK_RIGHT || sym == SDLK_LCTRL) {
                            int dir = (sym == SDLK_LEFT) ? -1 : 1;
                            if (title_st.opt_cursor == 0) {
                                res_mode = (res_mode + dir + 3) % 3;
                                g_world.saved_res_mode = res_mode;
                                if (res_mode == 0) display_set_resolution(&g_disp, 200, 150);
                                else if (res_mode == 1) display_set_resolution(&g_disp, 240, 180);
                                else display_set_resolution(&g_disp, 320, 240);
                            } else if (title_st.opt_cursor == 1) {
                                MusicSource ns = (music_get_source() == MUSIC_SRC_OST) ? MUSIC_SRC_SYNTH : MUSIC_SRC_OST;
                                music_set_source(ns);
                            } else if (title_st.opt_cursor == 2) {
                                MusicMode nm = (MusicMode)(((int)music_get_mode() + dir + MUSIC_MODE_COUNT) % MUSIC_MODE_COUNT);
                                music_set_mode(nm);
                                g_world.saved_music_mode = (int)nm;
                            } else if (title_st.opt_cursor == 3) {
                                weather_lock = (weather_lock + dir + 5) % 5;
                                g_world.saved_weather_mode = weather_lock;
                            } else if (title_st.opt_cursor == 4) {
                                g_disp.bloom_enabled = !g_disp.bloom_enabled;
                                g_world.saved_bloom = g_disp.bloom_enabled ? 1 : 0;
                            }
                        }
                    } else {
                        if (sym == SDLK_UP)   title_st.cursor = (title_st.cursor + 3) % 4;
                        if (sym == SDLK_DOWN) title_st.cursor = (title_st.cursor + 1) % 4;
                        if (sym == SDLK_LCTRL || sym == SDLK_RETURN) {
                            if (title_st.cursor == 0 && title_st.has_save) {
                                if (world_load_career(&g_player)) {
                                    res_mode = clampi(g_world.saved_res_mode, 0, 2);
                                    if (res_mode == 0) display_set_resolution(&g_disp, 200, 150);
                                    else if (res_mode == 2) display_set_resolution(&g_disp, 320, 240);
                                    else display_set_resolution(&g_disp, 240, 180);
                                    weather_lock = clampi(g_world.saved_weather_mode, 0, 4);
                                    g_disp.bloom_enabled = (g_world.saved_bloom != 0);
                                    if (g_aux_bridge.hw_active)
                                        music_set_mode((MusicMode)clampi(g_world.saved_music_mode, 0, MUSIC_MODE_COUNT - 1));
                                    world_ui_init();
                                    g_world_ui.nearest_port  = world_find_nearest_port(g_world.px, g_world.pz, 12000.0f, &g_world_ui.nearest_port_dist);
                                    g_world_ui.dockable_port = world_find_dockable_port(g_world.px, g_world.pz);
                                    enter_sea_3d_unified(-1);
                                    set_toast("VOYAGE RESUMED! SEL:OVERWORLD");
                                }
                            } else if (title_st.cursor == 1 || (title_st.cursor == 0 && !title_st.has_save)) {
                                world_init(0, &g_player);
                                g_world.saved_res_mode = res_mode;
                                g_world.saved_weather_mode = weather_lock;
                                g_world.saved_bloom = g_disp.bloom_enabled ? 1 : 0;
                                world_ui_invalidate_chart_cache();
                                world_ui_init();
                                enter_sea_3d_unified(-1);
                                set_toast("PORT ROYAL - A:MOOR  SEL:OVERWORLD");
                            } else if (title_st.cursor == 2) {
                                world_init((uint32_t)(1000 + (SDL_GetTicks() % 8999U)), &g_player);
                                g_world.saved_res_mode = res_mode;
                                g_world.saved_weather_mode = weather_lock;
                                g_world.saved_bloom = g_disp.bloom_enabled ? 1 : 0;
                                world_ui_invalidate_chart_cache();
                                world_ui_init();
                                enter_sea_3d_unified(-1);
                                set_toast("UNCHARTED SEAS! SEL:OVERWORLD");
                            } else if (title_st.cursor == 3) {
                                title_st.options_open = true;
                                title_st.opt_cursor = 0;
                            }
                        }
                    }
                    continue;
                }

                /* ==================== PROPER START PAUSE MENU INPUT ==================== */
                if (pause_st.open) {
                    if (sym == SDLK_RETURN || sym == SDLK_LALT || sym == SDLK_ESCAPE) {
                        pause_st.open = false;
                        pause_st.toast_msg = NULL;
                    } else if (sym == SDLK_UP) {
                        pause_st.cursor = (pause_st.cursor + PAUSE_ITEM_COUNT - 1) % PAUSE_ITEM_COUNT;
                    } else if (sym == SDLK_DOWN) {
                        pause_st.cursor = (pause_st.cursor + 1) % PAUSE_ITEM_COUNT;
                    } else if (sym == SDLK_LEFT || sym == SDLK_RIGHT || sym == SDLK_LCTRL) {
                        int dir = (sym == SDLK_LEFT) ? -1 : 1;
                        int pc = pause_st.cursor;
                        if (pc == 0 && sym == SDLK_LCTRL) {
                            pause_st.open = false;
                        } else if (pc == 1 && sym == SDLK_LCTRL) {
                            if (world_save_career(&g_player)) pause_st.toast_msg = "CAREER SAVED TO SD CARD!";
                            else pause_st.toast_msg = "SAVE FAILED!";
                        } else if (pc == 2) {
                            res_mode = (res_mode + dir + 3) % 3;
                            g_world.saved_res_mode = res_mode;
                            if (res_mode == 0) display_set_resolution(&g_disp, 200, 150);
                            else if (res_mode == 1) display_set_resolution(&g_disp, 240, 180);
                            else display_set_resolution(&g_disp, 320, 240);
                        } else if (pc == 3) {
                            MusicSource ns = (music_get_source() == MUSIC_SRC_OST) ? MUSIC_SRC_SYNTH : MUSIC_SRC_OST;
                            music_set_source(ns);
                        } else if (pc == 4) {
                            MusicMode nm = (MusicMode)(((int)music_get_mode() + dir + MUSIC_MODE_COUNT) % MUSIC_MODE_COUNT);
                            music_set_mode(nm);
                            g_world.saved_music_mode = (int)nm;
                        } else if (pc == 5) {
                            weather_lock = (weather_lock + dir + 5) % 5;
                            g_world.saved_weather_mode = weather_lock;
                        } else if (pc == 6) {
                            g_disp.bloom_enabled = !g_disp.bloom_enabled;
                            g_world.saved_bloom = g_disp.bloom_enabled ? 1 : 0;
                        } else if (pc == 7) {
                            show_perf = !show_perf;
                        } else if (pc == 8 && sym == SDLK_LCTRL) {
                            world_save_career(&g_player);
                            pause_st.open = false;
                            g_spyglass_on = false;
                            title_st.has_save = world_has_saved_career(title_st.save_summary, sizeof(title_st.save_summary));
                            title_st.cursor = title_st.has_save ? 0 : 1;
                            title_st.options_open = false;
                            g_cam_mode = CAM_FREELOOK; g_cam.free_look = true;
                            g_state = STATE_TITLE;
                        } else if (pc == 9 && sym == SDLK_LCTRL) {
                            world_save_career(&g_player);
                            running = false;
                        }
                    }
                    continue;
                }

                if (g_state == STATE_PORT) {
                    UiAction act = UI_ACT_NONE;
                    if      (sym == SDLK_UP)        act = UI_ACT_UP;
                    else if (sym == SDLK_DOWN)      act = UI_ACT_DOWN;
                    else if (sym == SDLK_LEFT)      act = UI_ACT_LEFT;
                    else if (sym == SDLK_RIGHT)     act = UI_ACT_RIGHT;
                    else if (sym == SDLK_TAB)       act = UI_ACT_TAB_PREV;
                    else if (sym == SDLK_BACKSPACE) act = UI_ACT_TAB_NEXT;
                    else if (sym == SDLK_LCTRL)     act = UI_ACT_CONFIRM;
                    else if (sym == SDLK_SPACE)     act = UI_ACT_ALT;
                    else if (sym == SDLK_LALT || sym == SDLK_ESCAPE) act = UI_ACT_BACK;

                    if (act != UI_ACT_NONE) {
                        world_ui_port_handle_action(act, &g_player, res_mode);
                        if (g_world_ui.req_res_change) {
                            g_world_ui.req_res_change = false;
                            res_mode = g_world_ui.req_res_mode;
                            if (res_mode == 0) { display_set_resolution(&g_disp, 200, 150); world_ui_set_toast("RES: 200X150 FAST"); }
                            else if (res_mode == 1) { display_set_resolution(&g_disp, 240, 180); world_ui_set_toast("RES: 240X180 BALANCED"); }
                            else { display_set_resolution(&g_disp, 320, 240); world_ui_set_toast("RES: 320X240 NATIVE"); }
                        }
                        if (g_world_ui.req_new_world) {
                            g_world_ui.req_new_world = false;
                            world_init(g_world_ui.req_new_seed, &g_player);
                            world_ui_invalidate_chart_cache();
                            world_ui_init();
                            world_save_career(&g_player);
                            g_state = STATE_SEA_CHART;
                            world_ui_set_toast(g_world.world_seed == 0 ? "1670 CARIBBEAN READY!" : "UNCHARTED SEAS GENERATED!");
                        } else if (g_world_ui.req_set_sail) {
                            g_world_ui.req_set_sail = false;
                            const WorldPort *dp = &g_world.ports[clampi(g_world_ui.port_idx, 0, g_world.port_count - 1)];
                            Vec3 anc = world_port_anchorage(dp, 72.0f);
                            g_world.px = anc.x; g_world.pz = anc.z; g_world.pyaw = dp->harbor_ang;
                            enter_sea_3d_unified(-1);
                            set_toast("WEIGH ANCHOR! SEL:OVERWORLD");
                        }
                    }
                    continue;
                }

                if (g_state == STATE_SEA_CHART) {
                    if (g_world_ui.hail_fleet_idx >= 0) {
                        UiAction act = UI_ACT_NONE;
                        if      (sym == SDLK_UP)    act = UI_ACT_UP;
                        else if (sym == SDLK_DOWN)  act = UI_ACT_DOWN;
                        else if (sym == SDLK_LCTRL) act = UI_ACT_CONFIRM;
                        else if (sym == SDLK_LALT || sym == SDLK_ESCAPE) act = UI_ACT_BACK;
                        if (act != UI_ACT_NONE) {
                            world_ui_hail_handle_action(act, &g_player);
                            if (g_world_ui.req_attack_fleet) {
                                int fi = g_world_ui.req_attack_fleet_idx;
                                g_world_ui.req_attack_fleet = false;
                                enter_sea_3d_unified(fi);
                                combat_music_timer = 24.0f;
                                char emsg[48];
                                snprintf(emsg, sizeof(emsg), "CLEAR FOR ACTION! %s!", g_world.fleets[fi].name);
                                set_toast(emsg);
                            }
                        }
                        continue;
                    }

                    if (g_world_ui.strategic_map_open) {
                        if (sym == SDLK_LSHIFT || sym == SDLK_LALT) {
                            g_world_ui.strategic_map_open = false;
                        } else if (sym == SDLK_ESCAPE) {
                            g_world_ui.strategic_map_open = false;
                            enter_sea_3d_unified(-1);
                            set_toast(g_world_ui.dockable_port >= 0 ? g_world.ports[g_world_ui.dockable_port].name : "DIRECT SAIL 3D");
                        } else if (sym == SDLK_RETURN) {
                            g_world_ui.strategic_map_open = false;
                            pause_st.open = true; pause_st.cursor = 0; pause_st.toast_msg = NULL;
                        }
                        continue;
                    }

                    if (sym == SDLK_LSHIFT) {
                        g_world_ui.strategic_map_open = true;
                    } else if (sym == SDLK_LCTRL) {
                        int dp = world_find_dockable_port(g_world.px, g_world.pz);
                        if (dp >= 0) {
                            world_ui_open_port(dp, &g_player);
                            g_state = STATE_PORT;
                        } else {
                            int near_f = -1;
                            float best_d2 = 520.0f * 520.0f;
                            for (int fi = 0; fi < WORLD_MAX_FLEETS; fi++) {
                                if (!g_world.fleets[fi].active) continue;
                                float dx = g_world.fleets[fi].x - g_world.px;
                                float dz = g_world.fleets[fi].z - g_world.pz;
                                float d2 = dx * dx + dz * dz;
                                if (d2 < best_d2) { best_d2 = d2; near_f = fi; }
                            }
                            if (near_f >= 0) {
                                world_ui_open_hail(near_f);
                            } else {
                                enter_sea_3d_unified(-1);
                                set_toast("DIRECT SAIL 3D");
                            }
                        }
                    } else if (sym == SDLK_ESCAPE) {
                        enter_sea_3d_unified(-1);
                        int np = world_find_dockable_port(g_world.px, g_world.pz);
                        set_toast(np >= 0 ? g_world.ports[np].name : "DIRECT SAIL 3D");
                    } else if (sym == SDLK_RETURN) {
                        pause_st.open = true; pause_st.cursor = 0; pause_st.toast_msg = NULL;
                    }
                    continue;
                }

                /* ==================== STATE_SEA_3D CONTROLS (PURE GAMEPLAY — ZERO DEV CLUTTER!) ==================== */
                switch (sym) {
                    case SDLK_SPACE:
                        g_spyglass_on = false;
                        g_cam_mode = (CamMode)((g_cam_mode + 1) % CAM_MODE_COUNT);
                        g_cam.free_look = (g_cam_mode == CAM_FREELOOK);
                        set_toast(cam_mode_name(g_cam_mode));
                        break;
                    case SDLK_LSHIFT:
                        /* Y: Toggle Working 3D Crow's Nest Brass Spyglass (2.5x zoom & 360° horizon ID!) */
                        g_spyglass_on = !g_spyglass_on;
                        if (g_spyglass_on) {
                            g_cam.orbit_yaw = g_player.yaw;
                            g_cam.orbit_pitch = DEG2RAD_F(-2.0f);
                            g_cam.free_look = true;
                            g_cam_mode = CAM_FREELOOK;
                        } else {
                            g_cam.free_look = false;
                            g_cam_mode = CAM_CHASE;
                        }
                        break;
                    case SDLK_TAB:
                        if (fx_fire_broadside(&g_player, false, g_player.ammo)) {
                            g_cam.shake = 0.55f;
                            combat_music_timer = 18.0f;
                            set_toast("PORT BROADSIDE!");
                        } else if (!g_player.sinking) {
                            set_toast("PORT RELOADING...");
                        }
                        break;
                    case SDLK_BACKSPACE:
                        if (fx_fire_broadside(&g_player, true, g_player.ammo)) {
                            g_cam.shake = 0.55f;
                            combat_music_timer = 18.0f;
                            set_toast("STARBOARD BROADSIDE!");
                        } else if (!g_player.sinking) {
                            set_toast("STBD RELOADING...");
                        }
                        break;
                    case SDLK_LCTRL: {
                        if (g_spyglass_on) { g_spyglass_on = false; g_cam_mode = CAM_CHASE; g_cam.free_look = false; break; }
                        char bmsg[48];
                        int dp = world_find_dockable_port(g_player.pos.x, g_player.pos.z);
                        if (combat_try_board(g_ships, MAX_SCENE_SHIPS, bmsg, sizeof(bmsg))) {
                            set_toast(bmsg);
                        } else if (g_combat.alive_enemies == 0 && dp >= 0 && !g_player.sinking) {
                            world_ui_open_port(dp, &g_player);
                            g_state = STATE_PORT;
                        } else {
                            g_player.ammo = (AmmoType)((g_player.ammo + 1) % AMMO_COUNT);
                            if (g_player.ammo == AMMO_ROUND)      set_toast("AMMO: ROUND SHOT (HULL)");
                            else if (g_player.ammo == AMMO_CHAIN) set_toast("AMMO: CHAIN SHOT (SAILS)");
                            else                                  set_toast("AMMO: GRAPE SHOT (CREW)");
                        }
                        break;
                    }
                    case SDLK_LALT:
                        if (g_spyglass_on) {
                            g_spyglass_on = false; g_cam_mode = CAM_CHASE; g_cam.free_look = false;
                        } else if (g_combat.alive_enemies > 1) {
                            combat_cycle_target(g_ships, MAX_SCENE_SHIPS);
                            if (g_combat.target_idx >= 1) {
                                char tmsg[48];
                                snprintf(tmsg, sizeof(tmsg), "TARGET: %s", g_ships[g_combat.target_idx].name);
                                set_toast(tmsg);
                            }
                        } else if (g_combat.alive_enemies == 0) {
                            set_toast("CLEAR SEAS - SEL:OVERWORLD");
                        }
                        break;
                    case SDLK_RETURN:
                        /* START: Proper Captain's Menu! */
                        g_spyglass_on = false;
                        pause_st.open = true;
                        pause_st.cursor = 0;
                        pause_st.toast_msg = NULL;
                        break;
                    case SDLK_ESCAPE:
                        g_spyglass_on = false;
                        if (g_player.sinking) {
                            g_world.gold = (g_world.gold / 2);
                            if (g_world.gold < 250) g_world.gold = 250;
                            g_combat.gold = g_world.gold;
                            Vec3 anc = world_port_anchorage(&g_world.ports[0], 72.0f);
                            g_world.px = anc.x; g_world.pz = anc.z; g_world.pyaw = g_world.ports[0].harbor_ang;
                            ship_voxel_build(&g_player, g_player.ship_class, &g_player.style, true);
                            combat_clear_enemies(g_ships, MAX_SCENE_SHIPS);
                            world_ui_open_port(0, &g_player);
                            world_ui_set_toast("RESCUED & TOWED TO PORT ROYAL!");
                            g_state = STATE_PORT;
                        } else if (player_can_open_chart()) {
                            if (g_world.active_fleet_idx >= 0 && g_world.active_fleet_idx < WORLD_MAX_FLEETS) {
                                g_world.fleets[g_world.active_fleet_idx].cooldown = 14.0f;
                                g_world.active_fleet_idx = -1;
                            }
                            g_world.px = g_player.pos.x;
                            g_world.pz = g_player.pos.z;
                            g_world.pyaw = g_player.yaw;
                            g_world_ui.strategic_map_open = false;
                            g_world_ui.hail_fleet_idx = -1;
                            g_state = STATE_SEA_CHART;
                        } else {
                            set_toast("SAIL CLEAR (>55M) TO DISENGAGE!");
                        }
                        break;
                    default: break;
                }
            }
        }

        const Uint8 *ks = SDL_GetKeyboardState(NULL);
        if (ks[SDL_SCANCODE_RETURN] && ks[SDL_SCANCODE_ESCAPE]) {
            if (bench_frames == 0 && g_state != STATE_TITLE) world_save_career(&g_player);
            running = false;
            continue;
        }

        /* Sync live option display strings for Title Options & Pause Menu */
        title_st.opt_vals[0] = k_res_names[res_mode];
        title_st.opt_vals[1] = music_source_name(music_get_source());
        title_st.opt_vals[2] = music_mode_name(music_get_mode());
        title_st.opt_vals[3] = weather_mode_name(weather_lock);
        title_st.opt_vals[4] = g_disp.bloom_enabled ? "ON" : "OFF";

        pause_st.vals[0] = ""; pause_st.vals[1] = "";
        pause_st.vals[2] = k_res_names[res_mode];
        pause_st.vals[3] = music_source_name(music_get_source());
        pause_st.vals[4] = music_mode_name(music_get_mode());
        pause_st.vals[5] = weather_mode_name(weather_lock);
        pause_st.vals[6] = g_disp.bloom_enabled ? "ON" : "OFF";
        pause_st.vals[7] = show_perf ? "ON" : "OFF";
        pause_st.vals[8] = ""; pause_st.vals[9] = "";
        g_world_ui.pause_overlay = pause_st.open ? &pause_st : NULL;

        /* Drain async tri-core pipeline cleanly before any non-3D UI or Pause state */
        if (g_state != STATE_SEA_3D || pause_st.open) {
            if (pipe_has_aux) {
                aux_bridge_wait_gfx();
                display_present_wait_idle();
                pipe_has_aux = false;
                aux_bridge_select_slot(0, 0);
                display_select_slot(&g_disp, 0);
            }
        }

        /* ==================== STATE 0: LIVE 3D ANIMATED TITLE SCREEN ==================== */
        if (g_state == STATE_TITLE) {
            weather_update_dynamic(dt, 17.75f, 0.0f, g_world.wind_yaw, weather_lock);
            ocean_update(dt);
            island_update(dt);
            g_player.sail_furl = 0.0f;
            ship_voxel_update(&g_player, dt, 0.0f);
            g_cam.orbit_yaw += dt * 0.14f;
            g_cam.orbit_pitch = DEG2RAD_F(-8.5f);
            g_cam.orbit_dist = 24.5f;
            update_camera(dt);
            aux_audio_set_env(g_weather.wave_amp, g_weather.wind_speed, 0.0f);
            music_update_context(MUSIC_CTX_TITLE);
            R3DTarget rt_t;
            render_scene(&rt_t, NULL, use_aux);
            display_present(&g_disp, g_weather.bloom_strength, hud_draw_title, &title_st);
            continue;
        }

        /* ==================== STATE 2: VIVID SCROLLING TOP-DOWN OVERWORLD ==================== */
        if (g_state == STATE_SEA_CHART) {
            if (!pause_st.open && g_world_ui.hail_fleet_idx < 0 && !g_world_ui.strategic_map_open) {
                float dx = (ks[SDL_SCANCODE_RIGHT] ? 1.0f : 0.0f) - (ks[SDL_SCANCODE_LEFT] ? 1.0f : 0.0f);
                float dy = (ks[SDL_SCANCODE_DOWN]  ? 1.0f : 0.0f) - (ks[SDL_SCANCODE_UP]   ? 1.0f : 0.0f);
                float steer = 0.0f, throttle = 0.0f;
                if (dx != 0.0f || dy != 0.0f) {
                    float want = atan2f(dx, -dy);
                    float err = want - g_world.pyaw;
                    while (err >  PI_F) err -= TWO_PI_F;
                    while (err < -PI_F) err += TWO_PI_F;
                    steer = clampf(err * 3.8f, -1.0f, 1.0f);
                    throttle = 1.0f;
                }
                int hailed = world_update_sim(dt, 38.0f, steer, throttle, true, &g_player);
                if (throttle > 0.1f) world_ui_record_wake(dt);
                g_world_ui.nearest_port  = world_find_nearest_port(g_world.px, g_world.pz, 12000.0f, &g_world_ui.nearest_port_dist);
                g_world_ui.dockable_port = world_find_dockable_port(g_world.px, g_world.pz);
                if (hailed >= 0) world_ui_open_hail(hailed);
            }

            aux_audio_set_env(0.45f + g_world.storm_intensity * 1.4f, 7.0f + g_world.storm_intensity * 16.0f, g_world.storm_intensity);
            music_update_context(g_world.in_storm ? MUSIC_CTX_TEMPEST : MUSIC_CTX_OVERWORLD);

            display_present_ui(&g_disp, world_ui_draw_overworld, &g_player);
            SDL_Delay(14);
            continue;
        }

        /* ==================== STATE 3: ILLUMINATED PORT TOWN ==================== */
        if (g_state == STATE_PORT) {
            aux_audio_set_env(0.22f, 3.0f, 0.0f);
            music_update_context(MUSIC_CTX_PORT);
            display_present_ui(&g_disp, world_ui_draw_port, &g_player);
            SDL_Delay(14);
            continue;
        }

        /* ==================== STATE 1: SEAMLESS 3D DIRECT-SAIL & FLEET COMBAT ==================== */
        float steer = 0.0f;
        if (!pause_st.open) {
            if (g_cam.free_look) {
                float pan_s = g_spyglass_on ? 0.95f : 1.8f;
                if (ks[SDL_SCANCODE_LEFT])  g_cam.orbit_yaw -= pan_s * dt;
                if (ks[SDL_SCANCODE_RIGHT]) g_cam.orbit_yaw += pan_s * dt;
                if (ks[SDL_SCANCODE_UP])    g_cam.orbit_pitch = clampf(g_cam.orbit_pitch + pan_s * 0.6f * dt, DEG2RAD_F(-48.0f), DEG2RAD_F(24.0f));
                if (ks[SDL_SCANCODE_DOWN])  g_cam.orbit_pitch = clampf(g_cam.orbit_pitch - pan_s * 0.6f * dt, DEG2RAD_F(-48.0f), DEG2RAD_F(24.0f));
            } else {
                if (ks[SDL_SCANCODE_LEFT])  steer -= 1.0f;
                if (ks[SDL_SCANCODE_RIGHT]) steer += 1.0f;
                if (g_cam_mode == CAM_PORT_AIM || g_cam_mode == CAM_STBD_AIM) {
                    if (ks[SDL_SCANCODE_UP])   g_player.gun_elev = clampf(g_player.gun_elev + 0.60f * dt, 0.0f, 1.0f);
                    if (ks[SDL_SCANCODE_DOWN]) g_player.gun_elev = clampf(g_player.gun_elev - 0.60f * dt, 0.0f, 1.0f);
                } else {
                    if (ks[SDL_SCANCODE_UP])   g_player.sail_furl = clampf(g_player.sail_furl + 0.65f * dt, 0.0f, 1.0f);
                    if (ks[SDL_SCANCODE_DOWN]) g_player.sail_furl = clampf(g_player.sail_furl - 0.65f * dt, 0.0f, 1.0f);
                }
            }

            if (g_toast_timer > 0.0f) g_toast_timer -= dt;
            if (combat_music_timer > 0.0f) combat_music_timer -= dt;

            if (bench_frames == 0) {
                weather_update_dynamic(dt, g_world.time_of_day, g_world.storm_intensity, g_world.wind_yaw, weather_lock);
            } else {
                weather_update(dt);
            }
            ocean_update(dt);
            island_update(dt);
            ship_voxel_update(&g_player, dt, steer);

            /* Unified 24km Open-World Live Streaming in 3D Direct-Sail! */
            if (bench_frames == 0) {
                g_player.pos.x = clampf(g_player.pos.x, 260.0f, WORLD_SIZE_X - 260.0f);
                g_player.pos.z = clampf(g_player.pos.z, 260.0f, WORLD_SIZE_Z - 260.0f);
                g_world.px = g_player.pos.x;
                g_world.pz = g_player.pos.z;
                g_world.pyaw = g_player.yaw;

                island_sync_world(g_player.pos);
                world_update_sim(dt, 1.0f, 0.0f, 0.0f, false, &g_player);

                g_world_ui.nearest_port  = world_find_nearest_port(g_world.px, g_world.pz, 12000.0f, &g_world_ui.nearest_port_dist);
                g_world_ui.dockable_port = world_find_dockable_port(g_world.px, g_world.pz);
                g_world.active_port_idx  = (g_world_ui.dockable_port >= 0) ? g_world_ui.dockable_port : g_world_ui.nearest_port;

                if (g_world.active_fleet_idx < 0) {
                    for (int fi = 0; fi < WORLD_MAX_FLEETS; fi++) {
                        const OverworldFleet *f = &g_world.fleets[fi];
                        if (!f->active || f->cooldown > 0.0f) continue;
                        float dx = f->x - g_player.pos.x;
                        float dz = f->z - g_player.pos.z;
                        if (dx * dx + dz * dz < 310.0f * 310.0f) {
                            bool passive = !world_is_fleet_hostile(f);
                            float ir = g_island.visible ? g_island.radius : 0.0f;
                            g_world.active_fleet_idx = fi;
                            combat_spawn_overworld_encounter(g_ships, MAX_SCENE_SHIPS, f, g_island.pos, ir, true, passive);
                            char smsg[48];
                            snprintf(smsg, sizeof(smsg), "SAIL HO! %s (%s)", f->name, passive ? "NEUTRAL" : "HOSTILE!");
                            set_toast(smsg);
                            break;
                        }
                    }
                } else {
                    int fi = g_world.active_fleet_idx;
                    if (fi >= 0 && fi < WORLD_MAX_FLEETS && g_ships[1].active && !g_ships[1].sinking) {
                        g_world.fleets[fi].x = g_ships[1].pos.x;
                        g_world.fleets[fi].z = g_ships[1].pos.z;
                        g_world.fleets[fi].yaw = g_ships[1].yaw;
                        float dx = g_ships[1].pos.x - g_player.pos.x;
                        float dz = g_ships[1].pos.z - g_player.pos.z;
                        if (dx * dx + dz * dz > 480.0f * 480.0f) {
                            g_world.fleets[fi].cooldown = 12.0f;
                            g_world.active_fleet_idx = -1;
                            combat_clear_enemies(g_ships, MAX_SCENE_SHIPS);
                        }
                    }
                }
            }

            float isl_r = g_island.visible ? g_island.radius : 0.0f;
            for (int si = 1; si < MAX_SCENE_SHIPS; si++) {
                if (!g_ships[si].active) continue;
                float ai_steer = (bench_frames > 0) ? 0.14f
                    : combat_update_ai_ship(g_ships, MAX_SCENE_SHIPS, si, g_island.pos, isl_r, dt);
                ship_voxel_update(&g_ships[si], dt, ai_steer);
            }
            fx_update(dt, g_ships, MAX_SCENE_SHIPS);
            {
                char ctoast[48];
                const char *cm = combat_update_fleet(g_ships, MAX_SCENE_SHIPS, g_island.pos, isl_r, dt, ctoast, sizeof(ctoast));
                if (cm) set_toast(cm);
            }
            /* Living Caribbean Ocean: Dolphins, Whales, Sharks, Manta Rays, Reef Wrecks, Salvage & Fishing! */
            if (bench_frames == 0) {
                static float reef_warn_cd = 0.0f;
                if (reef_warn_cd > 0.0f) reef_warn_cd -= dt;
                /* Shallow-Draft Coral Reef Hazards (affects BOTH player and chasing deep-draft warships!) */
                for (int si = 0; si < MAX_SCENE_SHIPS; si++) {
                    VoxelShip *sh = &g_ships[si];
                    if (!sh->active || sh->sinking || sh->speed < 0.6f) continue;
                    float rf = world_sample_reef(sh->pos.x, sh->pos.z, NULL);
                    float lim = ship_class_reef_limit(sh->ship_class);
                    if (rf > lim) {
                        float scrape = (rf - lim) / (1.0f - lim + 0.05f);
                        sh->speed *= clampf(1.0f - dt * (0.95f + scrape * 1.4f), 0.25f, 1.0f);
                        sh->hull_hp -= (4.5f + scrape * 12.0f) * dt;
                        if (sh->hull_hp <= 0.0f) { sh->hull_hp = 0.0f; sh->sinking = true; sh->sink_timer = 0.0f; }
                        if (si == 0 && reef_warn_cd <= 0.0f) {
                            reef_warn_cd = 2.8f;
                            aux_audio_trigger(CORSAIR_SFX_SPLINTER, 0);
                            set_toast("KEEL SCRAPING CORAL REEF! STEER DEEP!");
                        }
                    }
                }
                char sl_toast[48];
                const char *sm = sealife_update(dt, &g_player, g_ships, MAX_SCENE_SHIPS,
                                                g_combat.alive_enemies > 0, sl_toast, sizeof(sl_toast));
                if (sm) set_toast(sm);
            }
        }
        update_camera(dt);

        /* 3D Brass Spyglass Horizon Target & Island Scanner! */
        spy_title[0] = '\0'; spy_sub[0] = '\0';
        if (g_spyglass_on) {
            float lfx = sinf(g_cam.yaw), lfz = cosf(g_cam.yaw);
            float best_dot = 0.94f;
            /* Check active 3D ships first */
            for (int si = 1; si < MAX_SCENE_SHIPS; si++) {
                if (!g_ships[si].active || g_ships[si].sinking) continue;
                float dx = g_ships[si].pos.x - g_cam.pos.x, dz = g_ships[si].pos.z - g_cam.pos.z;
                float d = sqrtf(dx * dx + dz * dz + 0.01f);
                float dot = (dx * lfx + dz * lfz) / d;
                if (dot > best_dot) {
                    best_dot = dot;
                    int hp_p = (int)(g_ships[si].hull_hp * 100.0f / (g_ships[si].max_hull_hp + 0.01f) + 0.5f);
                    snprintf(spy_title, sizeof(spy_title), "%s (%s)", g_ships[si].name, ship_class_name(g_ships[si].ship_class));
                    snprintf(spy_sub, sizeof(spy_sub), "%.0FM  HULL %d%%  %s", d, hp_p, g_combat.ai[si].passive ? "NEUTRAL" : "HOSTILE");
                }
            }
            /* Next check Living Ocean landmarks: Breaching Whales, Reef Shipwrecks, Flotsam & Fish Shoals! */
            if (!spy_title[0]) {
                sealife_scan_spyglass(&g_cam, spy_title, sizeof(spy_title), spy_sub, sizeof(spy_sub));
            }
            /* Else check visible Caribbean ports & islands out to 2.2 km! */
            if (!spy_title[0]) {
                for (int pi = 0; pi < g_world.island_count; pi++) {
                    const WorldPort *p = &g_world.ports[pi];
                    float dx = p->x - g_cam.pos.x, dz = p->z - g_cam.pos.z;
                    float d = sqrtf(dx * dx + dz * dz + 0.01f);
                    if (d > 2200.0f) continue;
                    float dot = (dx * lfx + dz * lfz) / d;
                    if (dot > best_dot) {
                        best_dot = dot;
                        if (p->is_port) {
                            int rp = g_world.rep[p->faction];
                            snprintf(spy_title, sizeof(spy_title), "%s (%s)", p->name, faction_name(p->faction));
                            snprintf(spy_sub, sizeof(spy_sub), "HARBOR PORT  %.1FKM  %s", d * 0.001f, rp >= 0 ? "FRIENDLY" : "HOSTILE");
                        } else {
                            snprintf(spy_title, sizeof(spy_title), "%s", p->name);
                            snprintf(spy_sub, sizeof(spy_sub), "UNCHARTED CAY  %.1FKM", d * 0.001f);
                        }
                    }
                }
            }
        }

        aux_audio_set_env(g_weather.wave_amp, g_weather.wind_speed, g_weather.rain_amount);
        if (bench_frames == 0) {
            bool in_combat = (combat_music_timer > 0.0f || g_combat.alive_enemies > 0);
            bool is_boss_battle = false;
            if (in_combat) {
                if (g_combat.alive_enemies >= 2) is_boss_battle = true;
                for (int si = 1; si < MAX_SCENE_SHIPS; si++) {
                    if (g_ships[si].active && !g_ships[si].sinking && !g_ships[si].is_ally &&
                        g_ships[si].ship_class >= SHIP_GALLEON) {
                        is_boss_battle = true;
                        break;
                    }
                }
            }
            MusicContext mctx = MUSIC_CTX_HIGH_SEAS;
            if (in_combat) {
                mctx = is_boss_battle ? MUSIC_CTX_SIEGE : MUSIC_CTX_BATTLE;
            } else if (g_world.storm_intensity > 0.52f || g_weather.preset == WEATHER_HURRICANE) {
                mctx = MUSIC_CTX_TEMPEST;
            } else if (g_island.visible && !g_island.is_port) {
                mctx = MUSIC_CTX_COVE;
            } else if (g_weather.star_intensity > 0.45f) {
                mctx = MUSIC_CTX_NIGHT;
            }
            music_update_context(mctx);
        }

        bool use_pipe = (use_aux && g_aux_bridge.hw_active && g_disp.use_gc200 && !pause_st.open);
        double t_start = mono_ms();
        R3DTarget rt;
        int sky_bot = 0;
        if (use_pipe) {
            aux_bridge_select_slot(pipe_fb_slot, pipe_dl_slot);
            display_select_slot(&g_disp, pipe_fb_slot);
            sky_bot = build_scene_dl(&rt, bench_frames > 0 ? &prof : NULL);
        } else {
            render_scene(&rt, bench_frames > 0 ? &prof : NULL, use_aux);
        }
        double t_cpu = mono_ms() - t_start;

        float inst_fps = (dt > 0.001f) ? (1.0f / dt) : 60.0f;
        fps_smooth = fps_smooth * 0.90f + inst_fps * 0.10f;

        HudState hs;
        memset(&hs, 0, sizeof(hs));
        const VoxelShip *tgt = (g_combat.target_idx >= 1 && g_combat.target_idx < MAX_SCENE_SHIPS && g_ships[g_combat.target_idx].active)
                             ? &g_ships[g_combat.target_idx] : &g_ships[1];
        hs.fps = fps_smooth;
        hs.frame_ms = use_pipe ? (float)t_cpu : ((float)t_cpu + g_disp.last_gpu_ms);
        hs.gpu_ms = g_disp.last_gpu_ms;
        hs.tris = rt.tris_drawn;
        hs.render_w = g_disp.render_w;
        hs.render_h = g_disp.render_h;
        hs.ship_yaw = g_player.yaw;
        hs.wind_yaw = atan2f(g_weather.wind_dir.x, g_weather.wind_dir.z);
        hs.wind_eff = g_player.wind_eff;
        hs.ship_speed = g_player.speed;
        hs.sail_furl = g_player.sail_furl;
        hs.time_of_day = g_world.time_of_day;
        hs.storm_intensity = g_world.storm_intensity;
        hs.player_hp_pct = (int)(g_player.hull_hp * 100.0f / (g_player.max_hull_hp + 0.01f) + 0.5f);
        hs.player_crew = g_player.crew;
        hs.target_hp_pct = (int)(tgt->hull_hp * 100.0f / (tgt->max_hull_hp + 0.01f) + 0.5f);
        hs.target_sail_pct = (int)(tgt->sail_pct + 0.5f);
        hs.target_crew = tgt->crew;
        hs.reload_port_frac = clampf(1.0f - g_player.reload_port / g_player.base_reload_s, 0.0f, 1.0f);
        hs.reload_stbd_frac = clampf(1.0f - g_player.reload_stbd / g_player.base_reload_s, 0.0f, 1.0f);
        hs.in_arc_port = g_combat.in_arc_port;
        hs.in_arc_stbd = g_combat.in_arc_stbd;
        hs.enemy_surrendered = tgt->surrendered;
        hs.can_board = (combat_find_boardable(g_ships, MAX_SCENE_SHIPS) >= 0);
        hs.player_sinking = g_player.sinking;
        hs.enemy_ai_type = g_combat.open_world_mode ? (int)g_combat.encounter_faction
                         : ((g_combat.target_idx >= 1) ? (int)g_combat.ai[g_combat.target_idx].personality : 0);
        hs.ammo_type = (int)g_player.ammo;
        hs.gold = g_combat.open_world_mode ? g_world.gold : g_combat.gold;
        hs.victories = g_world.ships_sunk + g_world.prizes_captured;
        hs.free_look = (g_cam_mode == CAM_FREELOOK);
        hs.ammo_label = ammo_type_name(g_player.ammo);
        hs.enemy_name = tgt->name;
        hs.cam_label = cam_mode_name(g_cam_mode);
        hs.bloom_on = g_disp.bloom_enabled;
        hs.aux_on = (use_aux && g_aux_bridge.hw_active);
        hs.show_perf = show_perf;
        hs.aim_cam_side = (g_cam_mode == CAM_PORT_AIM) ? -1 : ((g_cam_mode == CAM_STBD_AIM) ? 1 : 0);
        hs.aim_range_m = (int)(ship_voxel_get_gun_range(&g_player) + 0.5f);
        hs.alive_enemies = g_combat.alive_enemies;
        if (g_world_ui.dockable_port >= 0 && g_world_ui.dockable_port < g_world.port_count) {
            hs.port_name = g_world.ports[g_world_ui.dockable_port].name;
            hs.port_faction = (int)g_world.ports[g_world_ui.dockable_port].faction;
            hs.can_moor = (g_combat.alive_enemies == 0 && !g_player.sinking);
        } else if (g_world_ui.nearest_port >= 0 && g_world_ui.nearest_port < g_world.port_count) {
            hs.port_name = g_world.ports[g_world_ui.nearest_port].name;
            hs.port_faction = (int)g_world.ports[g_world_ui.nearest_port].faction;
            hs.can_moor = false;
        } else {
            hs.port_name = "CARIBBEAN SEA";
            hs.port_faction = FACTION_PIRATES;
            hs.can_moor = false;
        }
        hs.spyglass_on    = g_spyglass_on;
        hs.spyglass_title = spy_title;
        hs.spyglass_sub   = spy_sub;
        hs.pause          = pause_st.open ? &pause_st : NULL;
        hs.menu_open      = false;
        hs.weather_label  = weather_name(g_weather.target_preset);
        hs.toast_msg      = (g_toast_timer > 0.0f) ? g_toast : "";

        double tp0 = mono_ms();
        if (use_pipe) {
            int num_bands = (rt.h + (int)CORSAIR_BAND_H - 1) / (int)CORSAIR_BAND_H;
            if (num_bands > (int)CORSAIR_MAX_BANDS) num_bands = (int)CORSAIR_MAX_BANDS;
            if (pipe_last_bands != num_bands) {
                pipe_split = 0;
                pipe_imbalance = 0;
                pipe_last_bands = num_bands;
            }
            int max_psplit = (num_bands * 50) / 100;
            int cur_split = clampi(pipe_split, 0, max_psplit);
            g_aux_bridge.split_band = cur_split;

            rgb565_t deep565 = rgb565_pack((int)g_weather.water_deep.x,
                                           (int)g_weather.water_deep.y,
                                           (int)g_weather.water_deep.z);
            int sp_r = (int)g_weather.water_spec_col.x;
            int sp_g = (int)g_weather.water_spec_col.y;
            int sp_b = (int)g_weather.water_spec_col.z;
            int fm_r = (int)g_weather.water_foam.x;
            int fm_g = (int)g_weather.water_foam.y;
            int fm_b = (int)g_weather.water_foam.z;
            uint32_t spec_rgb = ((uint32_t)clampi(sp_r, 0, 255) << 16) |
                                ((uint32_t)clampi(sp_g, 0, 255) << 8)  |
                                ((uint32_t)clampi(sp_b, 0, 255));
            uint32_t foam_rgb = ((uint32_t)clampi(fm_r, 0, 255) << 16) |
                                ((uint32_t)clampi(fm_g, 0, 255) << 8)  |
                                ((uint32_t)clampi(fm_b, 0, 255));

            double tr0 = mono_ms();
            /* If AUX needed help on heavy frames, Core 0 rasterizes top cur_split bands of Frame N now! */
            if (cur_split > 0) {
                r3d_raster_bands_core0(&rt, 0, cur_split, sky_bot, deep565,
                                       sp_r, sp_g, sp_b, fm_r, fm_g, fm_b);
                int c0_rows = cur_split * (int)CORSAIR_BAND_H;
                if (c0_rows > rt.h) c0_rows = rt.h;
                aux_bridge_flush_core0_rows(pipe_fb_slot, rt.stride * 2, c0_rows);
            }

            /* Wait for AUX to finish Frame N-1 (overlapped behind Frame N sky+geom!) */
            if (pipe_has_aux) {
                aux_bridge_wait_gfx();
                float wms = g_aux_bridge.last_aux_wait_ms;
                if (bench_frames > 0) prof.aux_wait_ms += wms;
                if (wms > 3.0f && cur_split < max_psplit) {
                    if (++pipe_imbalance >= 3) { pipe_split = cur_split + 1; pipe_imbalance = 0; }
                } else if (wms < 0.35f && cur_split > 0) {
                    if (--pipe_imbalance <= -4) { pipe_split = cur_split - 1; pipe_imbalance = 0; }
                } else {
                    pipe_imbalance = 0;
                }
            }
            if (bench_frames > 0) prof.rast_ms += mono_ms() - tr0;

            /* Kick 197 MHz GC200 + HUD + Flip asynchronously on completed Frame N-1! */
            double tpres0 = mono_ms();
            if (pipe_has_aux) {
                display_present_async_3d(&g_disp, prev_fb_slot, prev_w, prev_h, prev_bloom, &prev_hs);
            }
            double tpres1 = mono_ms();

            /* Immediately kick 330 MHz AUX on Frame N bands [cur_split .. num_bands)! */
            aux_bridge_kick_gfx(rt.w, rt.h, rt.stride * 2,
                                cur_split, num_bands, sky_bot,
                                deep565, spec_rgb, foam_rgb,
                                rt.band_counts, rt.dl_count);

            /* Stash Frame N metadata for presentation on Frame N+1 */
            prev_fb_slot = pipe_fb_slot;
            prev_w       = rt.w;
            prev_h       = rt.h;
            prev_bloom   = g_weather.bloom_strength;
            prev_hs      = hs;
            snprintf(prev_enemy_name, sizeof(prev_enemy_name), "%s", hs.enemy_name ? hs.enemy_name : "");
            snprintf(prev_toast,      sizeof(prev_toast),      "%s", hs.toast_msg  ? hs.toast_msg  : "");
            snprintf(prev_spy_t,      sizeof(prev_spy_t),      "%s", hs.spyglass_title ? hs.spyglass_title : "");
            snprintf(prev_spy_s,      sizeof(prev_spy_s),      "%s", hs.spyglass_sub   ? hs.spyglass_sub   : "");
            prev_hs.enemy_name     = prev_enemy_name;
            prev_hs.toast_msg      = prev_toast;
            prev_hs.spyglass_title = prev_spy_t;
            prev_hs.spyglass_sub   = prev_spy_s;
            pipe_has_aux = true;

            pipe_fb_slot = (pipe_fb_slot + 1) % AUX_FB_SLOTS;
            pipe_dl_slot = (pipe_dl_slot + 1) % AUX_DL_SLOTS;
            tp0 = tpres0;
            double tp1 = tpres1;
            if (bench_frames > 0) {
                gpu_acc += g_disp.last_gpu_ms;
                present_acc += (tp1 - tp0);
                tris_acc += rt.tris_drawn;
                frame_idx++;
                if (frame_idx >= bench_frames) {
                    aux_bridge_wait_gfx();
                    display_present_wait_idle();
                    pipe_has_aux = false;
                    double tot = mono_ms() - bench_t0;
                    double nf = (double)frame_idx;
                    printf("BENCH %dx%d aux=%d gc200=%d pipe=1 split=%d frames=%d avg=%.2fms (%.2f FPS) tris=%d\n",
                           g_disp.render_w, g_disp.render_h, 1, 1, g_aux_bridge.split_band,
                           frame_idx, tot / nf, (nf * 1000.0) / tot, tris_acc / frame_idx);
                    printf("  BREAKDOWN (ms/f): sky=%.2f geom=%.2f rast=%.2f (aux_wait=%.2f) gpu=%.2f pres_wait=%.2f\n",
                           prof.sky_ms / nf, prof.geom_ms / nf, prof.rast_ms / nf,
                           prof.aux_wait_ms / nf, gpu_acc / nf, present_acc / nf);
                    running = false;
                }
            }
        } else {
            display_present(&g_disp, g_weather.bloom_strength, hud_draw_native, &hs);
            double tp1 = mono_ms();
            if (bench_frames > 0) {
                gpu_acc += g_disp.last_gpu_ms;
                present_acc += (tp1 - tp0);
                tris_acc += rt.tris_drawn;
                frame_idx++;
                if (frame_idx >= bench_frames) {
                    double tot = mono_ms() - bench_t0;
                    double nf = (double)frame_idx;
                    printf("BENCH %dx%d aux=%d gc200=%d pipe=0 split=%d frames=%d avg=%.2fms (%.2f FPS) tris=%d\n",
                           g_disp.render_w, g_disp.render_h, (use_aux && g_aux_bridge.hw_active) ? 1 : 0,
                           g_disp.use_gc200 ? 1 : 0, g_aux_bridge.split_band,
                           frame_idx, tot / nf, (nf * 1000.0) / tot, tris_acc / frame_idx);
                    printf("  BREAKDOWN (ms/f): sky=%.2f geom=%.2f rast=%.2f (aux_wait=%.2f) gpu=%.2f present=%.2f\n",
                           prof.sky_ms / nf, prof.geom_ms / nf, prof.rast_ms / nf,
                           prof.aux_wait_ms / nf, gpu_acc / nf, present_acc / nf);
                    running = false;
                }
            }
        }
    }

    if (pipe_has_aux) {
        aux_bridge_wait_gfx();
        display_present_wait_idle();
    }
    display_shutdown(&g_disp);
    aux_bridge_shutdown();
    return 0;
#endif
}
