#include "combat.h"
#include "island.h"
#include "ocean.h"
#include "weather.h"
#include "aux_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

CombatState g_combat;

static float wrap_angle(float a) {
    while (a >  PI_F) a -= TWO_PI_F;
    while (a < -PI_F) a += TWO_PI_F;
    return a;
}

void combat_init(void) {
    memset(&g_combat, 0, sizeof(g_combat));
    g_combat.wave = 0;
    g_combat.gold = 250;
    g_combat.target_idx = -1;
}

void combat_clear_enemies(VoxelShip *ships, int max_ships) {
    for (int i = 1; i < max_ships; i++) {
        ships[i].active = false;
    }
    for (int i = 0; i < MAX_LOOT_CRATES; i++) {
        g_combat.loot[i].active = false;
    }
    g_combat.target_idx = -1;
    g_combat.alive_enemies = 0;
    g_combat.in_arc_port = false;
    g_combat.in_arc_stbd = false;
    g_combat.encounter_cleared = false;
}

static void place_enemy_slot(VoxelShip *ships, int slot, ShipClassId cls, ShipStyle st,
                             const char *name, AiPersonality ai, int escort_idx,
                             const VoxelShip *player, float ang_deg, float dist_m,
                             Vec3 island_pos, float island_radius) {
    VoxelShip *e = &ships[slot];
    e->total_voxels = 0;
    ship_voxel_build(e, cls, &st, false);
    e->active = true;
    e->is_ally = false;
    snprintf(e->name, sizeof(e->name), "%s", name);

    float ang = player->yaw + DEG2RAD_F(ang_deg);
    Vec3 cand = v3(player->pos.x + sinf(ang) * dist_m, 0.0f, player->pos.z + cosf(ang) * dist_m);
    if (island_radius > 1.0f) {
        float idx = cand.x - island_pos.x, idz = cand.z - island_pos.z;
        if (idx * idx + idz * idz < (island_radius + 18.0f) * (island_radius + 18.0f)) {
            ang = player->yaw - DEG2RAD_F(ang_deg + 25.0f);
            cand = v3(player->pos.x + sinf(ang) * dist_m, 0.0f, player->pos.z + cosf(ang) * dist_m);
        }
    }
    e->pos = cand;
    e->yaw = player->yaw + DEG2RAD_F(-10.0f);

    g_combat.ai[slot].personality = ai;
    g_combat.ai[slot].fire_cd     = 2.2f + (float)slot * 0.7f;
    g_combat.ai[slot].tack_timer  = 0.0f;
    g_combat.ai[slot].tack_dir    = (slot & 1) ? 1.0f : -1.0f;
    g_combat.ai[slot].escort_idx  = escort_idx;
}

void combat_spawn_overworld_encounter(VoxelShip *ships, int max_ships, const OverworldFleet *fleet,
                                      Vec3 island_pos, float island_radius, bool at_world_pos, bool passive) {
    combat_clear_enemies(ships, max_ships);
    g_combat.open_world_mode = true;
    if (!fleet || !fleet->active) return;

    g_combat.encounter_faction = fleet->faction;
    g_combat.encounter_good    = fleet->main_good;
    g_combat.encounter_gold    = fleet->gold_cargo;
    g_combat.encounter_cleared = false;

    const VoxelShip *pl = &ships[0];
    HullPaint paint = faction_hull_paint(fleet->faction);
    SailTint  sail  = (fleet->faction == FACTION_PIRATES) ? SAIL_BLACK :
                      (fleet->faction == FACTION_SPAIN)   ? SAIL_WEATHERED : SAIL_IVORY;

    int count = clampi(fleet->ship_count, 1, max_ships - 1);
    for (int k = 0; k < count; k++) {
        int slot = k + 1;
        ShipClassId cls = fleet->lead_class;
        AiPersonality ai = AI_FRIGATE_HUNTER;
        ShipStyle st = { paint, sail, (k == 0), (fleet->kind == FLEET_SILVER_TRAIN && k == 0) };
        char nm[24];
        int escort = -1;

        if (fleet->kind == FLEET_SILVER_TRAIN) {
            if (k == 0) {
                cls = SHIP_INDIAMAN; ai = AI_TREASURE_MERCHANT;
                snprintf(nm, sizeof(nm), "EL DORADO");
            } else if (k == 1) {
                cls = SHIP_GALLEON; ai = AI_FRIGATE_HUNTER; escort = 1;
                snprintf(nm, sizeof(nm), "SAN FELIPE");
            } else {
                cls = SHIP_CORVETTE; ai = AI_PIRATE_BRAWLER; escort = 1;
                snprintf(nm, sizeof(nm), "EL RAPIDO");
            }
        } else if (fleet->kind == FLEET_MERCHANT) {
            if (k == 0) {
                cls = fleet->lead_class; ai = AI_TREASURE_MERCHANT;
                snprintf(nm, sizeof(nm), "%s", fleet->name);
            } else {
                cls = SHIP_CORVETTE; ai = AI_FRIGATE_HUNTER; escort = 1;
                snprintf(nm, sizeof(nm), "CONVOY ESCORT");
            }
        } else if (fleet->kind == FLEET_PIRATE_RAIDER) {
            cls = (k == 0) ? fleet->lead_class : SHIP_SCHOONER;
            ai  = AI_PIRATE_BRAWLER;
            if (k == 0) snprintf(nm, sizeof(nm), "%s", fleet->name);
            else        snprintf(nm, sizeof(nm), "CORSAIR CONSORT");
            st.sail_tint = (k == 0) ? SAIL_BLACK : SAIL_CRIMSON;
        } else {
            cls = (k == 0) ? fleet->lead_class : ((k == 1) ? SHIP_CORVETTE : SHIP_BOMB_KETCH);
            ai  = (cls == SHIP_BOMB_KETCH) ? AI_MORTAR_KETCH : AI_FRIGATE_HUNTER;
            escort = (k > 0) ? 1 : -1;
            if (k == 0) snprintf(nm, sizeof(nm), "%s", fleet->name);
            else        snprintf(nm, sizeof(nm), "%s ESCORT", faction_name(fleet->faction));
        }

        static const float angs[3]  = { 16.0f, -26.0f, 38.0f };
        static const float dists[3] = { 48.0f,  42.0f, 54.0f };
        place_enemy_slot(ships, slot, cls, st, nm, ai, escort, pl,
                         angs[k % 3], dists[k % 3], island_pos, island_radius);
        g_combat.ai[slot].passive = passive;
        if (at_world_pos) {
            /* Place naturally at the roaming fleet's real 3D world coordinates on the horizon! */
            float ox = (k == 0) ? 0.0f : ((k == 1) ? 24.0f : -24.0f);
            float oz = (k == 0) ? 0.0f : -18.0f;
            ships[slot].pos = v3(fleet->x + ox, 0.0f, fleet->z + oz);
            ships[slot].yaw = fleet->yaw;
        }
    }

    g_combat.target_idx = 1;
    g_combat.alive_enemies = passive ? 0 : count;
}

void combat_spawn_wave(VoxelShip *ships, int max_ships, Vec3 island_pos, float island_radius) {
    g_combat.wave++;
    g_combat.respawn_timer = 0.0f;
    for (int i = 1; i < max_ships; i++) {
        ships[i].active = false;
    }

    const VoxelShip *pl = &ships[0];
    int w = ((g_combat.wave - 1) % 6) + 1;

    if (w == 1) {
        /* Wave 1: Classic 1v1 Royal Navy Frigate Duel */
        place_enemy_slot(ships, 1, SHIP_FRIGATE,
                         (ShipStyle){ PAINT_ROYAL_NAVY, SAIL_IVORY, true, false },
                         "HMS RESOLUTE", AI_FRIGATE_HUNTER, -1, pl, 28.0f, 32.0f, island_pos, island_radius);
    } else if (w == 2) {
        /* Wave 2: 2-Ship Treasure Convoy (Dutch Fluyt + Corvette Escort!) */
        place_enemy_slot(ships, 1, SHIP_FLUYT,
                         (ShipStyle){ PAINT_DUTCH, SAIL_IVORY, false, false },
                         "SANTA MARIA", AI_TREASURE_MERCHANT, -1, pl, 18.0f, 44.0f, island_pos, island_radius);
        place_enemy_slot(ships, 2, SHIP_CORVETTE,
                         (ShipStyle){ PAINT_ROYAL_NAVY, SAIL_IVORY, true, false },
                         "HMS VANGUARD", AI_FRIGATE_HUNTER, 1, pl, -20.0f, 36.0f, island_pos, island_radius);
    } else if (w == 3) {
        /* Wave 3: 2-Ship Barbary Corsair Pack (Upwind Xebec + Fast Schooner!) */
        place_enemy_slot(ships, 1, SHIP_XEBEC,
                         (ShipStyle){ PAINT_CORSAIR, SAIL_CRIMSON, true, false },
                         "BLACK VIPER", AI_PIRATE_BRAWLER, -1, pl, 32.0f, 38.0f, island_pos, island_radius);
        place_enemy_slot(ships, 2, SHIP_SCHOONER,
                         (ShipStyle){ PAINT_CORSAIR, SAIL_BLACK, true, false },
                         "SEA WOLF", AI_PIRATE_BRAWLER, -1, pl, -28.0f, 42.0f, island_pos, island_radius);
    } else if (w == 4) {
        /* Wave 4: 2-Ship French Bombard Squadron (Bomb Ketch + Azure Frigate!) */
        place_enemy_slot(ships, 1, SHIP_BOMB_KETCH,
                         (ShipStyle){ PAINT_FRENCH, SAIL_IVORY, false, true },
                         "LE TONNERRE", AI_MORTAR_KETCH, -1, pl, 24.0f, 46.0f, island_pos, island_radius);
        place_enemy_slot(ships, 2, SHIP_FRIGATE,
                         (ShipStyle){ PAINT_FRENCH, SAIL_IVORY, true, false },
                         "L AIGLE", AI_FRIGATE_HUNTER, 1, pl, -22.0f, 38.0f, island_pos, island_radius);
    } else if (w == 5) {
        /* Wave 5: 3-Ship Spanish Silver Train! (East Indiaman + War Galleon + Corvette!) */
        place_enemy_slot(ships, 1, SHIP_INDIAMAN,
                         (ShipStyle){ PAINT_SPANISH, SAIL_WEATHERED, false, true },
                         "EL DORADO", AI_TREASURE_MERCHANT, -1, pl, 10.0f, 52.0f, island_pos, island_radius);
        place_enemy_slot(ships, 2, SHIP_GALLEON,
                         (ShipStyle){ PAINT_SPANISH, SAIL_WEATHERED, true, false },
                         "SAN FELIPE", AI_FRIGATE_HUNTER, 1, pl, 36.0f, 42.0f, island_pos, island_radius);
        place_enemy_slot(ships, 3, SHIP_CORVETTE,
                         (ShipStyle){ PAINT_SPANISH, SAIL_IVORY, true, false },
                         "EL RAPIDO", AI_PIRATE_BRAWLER, 1, pl, -32.0f, 40.0f, island_pos, island_radius);
    } else {
        /* Wave 6: 3-Ship Royal Navy Grand Squadron Boss! (1st-Rate Man-o-War + Frigate + Bomb Ketch!) */
        place_enemy_slot(ships, 1, SHIP_MANOWAR,
                         (ShipStyle){ PAINT_ROYAL_NAVY, SAIL_IVORY, true, true },
                         "HMS VICTORY", AI_FRIGATE_HUNTER, -1, pl, 15.0f, 48.0f, island_pos, island_radius);
        place_enemy_slot(ships, 2, SHIP_FRIGATE,
                         (ShipStyle){ PAINT_ROYAL_NAVY, SAIL_IVORY, true, false },
                         "HMS DAUNTLESS", AI_FRIGATE_HUNTER, 1, pl, -30.0f, 42.0f, island_pos, island_radius);
        place_enemy_slot(ships, 3, SHIP_BOMB_KETCH,
                         (ShipStyle){ PAINT_ROYAL_NAVY, SAIL_IVORY, false, false },
                         "HMS THUNDER", AI_MORTAR_KETCH, 1, pl, 42.0f, 52.0f, island_pos, island_radius);
    }

    g_combat.target_idx = 1;
}

void combat_spawn_loot_burst(Vec3 pos, int count, int gold_bonus) {
    for (int k = 0; k < count; k++) {
        for (int i = 0; i < MAX_LOOT_CRATES; i++) {
            if (!g_combat.loot[i].active) {
                float ang = (float)k * (TWO_PI_F / (float)count) + ((float)(rand() % 100) * 0.01f);
                float rad = 3.2f + (float)(rand() % 45) * 0.12f;
                g_combat.loot[i].active = true;
                g_combat.loot[i].pos = v3(pos.x + cosf(ang) * rad, 0.0f, pos.z + sinf(ang) * rad);
                g_combat.loot[i].yaw = (float)(rand() % 628) * 0.01f;
                g_combat.loot[i].life = 60.0f;
                if (k == 0 || k == 1) {
                    g_combat.loot[i].kind = LOOT_GOLD;
                    g_combat.loot[i].amount = 150 + gold_bonus + (rand() % 95);
                } else if (k == 2) {
                    g_combat.loot[i].kind = LOOT_TIMBER;
                    g_combat.loot[i].amount = 30;
                } else {
                    g_combat.loot[i].kind = LOOT_RUM;
                    g_combat.loot[i].amount = 14;
                }
                break;
            }
        }
    }
}

static bool target_in_broadside_arc(const VoxelShip *shooter, const VoxelShip *target, bool starboard,
                                    float min_range, float max_range) {
    if (!shooter || !target || !target->active || target->sinking) return false;
    float fx = sinf(shooter->yaw), fz = cosf(shooter->yaw);
    float rx = fz, rz = -fx;
    float side = starboard ? 1.0f : -1.0f;

    float dx = target->pos.x - shooter->pos.x;
    float dz = target->pos.z - shooter->pos.z;
    float d2 = dx * dx + dz * dz;
    if (d2 < min_range * min_range || d2 > max_range * max_range) return false;

    float lat = (dx * rx + dz * rz) * side;
    float fwd = fabsf(dx * fx + dz * fz);
    return (lat > 7.0f && fwd < lat * 0.48f + 5.5f);
}

/* Committed-Tack + Convoy-Escort + Predictive-Elevation Naval AI! */
float combat_update_ai_ship(VoxelShip *ships, int ship_count, int idx,
                            Vec3 island_pos, float island_radius, float dt) {
    VoxelShip *e = &ships[idx];
    if (!e->active || e->sinking || e->surrendered) return 0.0f;

    ShipAiSlot *ai = &g_combat.ai[idx];
    if (ai->fire_cd > 0.0f) ai->fire_cd -= dt;
    if (ai->tack_timer > 0.0f) ai->tack_timer -= dt;

    /* Neutral passing ships in 3D Direct-Sail cruise peacefully until provoked by cannonfire! */
    if (ai->passive) {
        if (e->hull_hp < e->max_hull_hp - 0.5f || e->sail_pct < 98.0f) {
            /* Provoked! Alert entire passing convoy to fight back! */
            for (int j = 1; j < ship_count; j++) g_combat.ai[j].passive = false;
            world_on_attack_faction(g_combat.encounter_faction, false);
        } else {
            e->sail_furl = 0.72f;
            /* Gently steer clear of islands */
            if (island_radius > 1.0f) {
                float ix = e->pos.x - island_pos.x, iz = e->pos.z - island_pos.z;
                if (ix * ix + iz * iz < (island_radius + 36.0f) * (island_radius + 36.0f)) {
                    float away = atan2f(ix, iz);
                    return clampf(wrap_angle(away - e->yaw) * 1.8f, -1.0f, 1.0f);
                }
            }
            return 0.0f;
        }
    }

    /* Pick nearest opposing ship (supports future Allied ships too!) */
    int foe_i = -1;
    float foe_d2 = 1e12f;
    for (int j = 0; j < ship_count; j++) {
        if (j == idx || !ships[j].active || ships[j].sinking) continue;
        if (ships[j].is_ally == e->is_ally) continue;
        float dx = ships[j].pos.x - e->pos.x;
        float dz = ships[j].pos.z - e->pos.z;
        float d2 = dx * dx + dz * dz;
        if (d2 < foe_d2) { foe_d2 = d2; foe_i = j; }
    }
    if (foe_i < 0) return 0.0f;

    const VoxelShip *foe = &ships[foe_i];
    float dx = foe->pos.x - e->pos.x;
    float dz = foe->pos.z - e->pos.z;
    float dist = sqrtf(dx * dx + dz * dz + 0.001f);
    float ang_to_foe = atan2f(dx, dz);

    float desired_yaw = e->yaw;

    /* 1. Island shoal avoidance (skipped on open ocean when island_radius <= 1.0) */
    float ix = e->pos.x - island_pos.x;
    float iz = e->pos.z - island_pos.z;
    float idist = sqrtf(ix * ix + iz * iz + 0.001f);
    if (island_radius > 1.0f && idist < island_radius + 22.0f) {
        desired_yaw = atan2f(ix, iz);
        e->sail_furl = 0.70f;
    } else {
        /* 2. Ship-to-ship collision avoidance against allies/other ships */
        bool dodging = false;
        for (int j = 0; j < ship_count; j++) {
            if (j == idx || !ships[j].active || ships[j].sinking) continue;
            float sdx = e->pos.x - ships[j].pos.x;
            float sdz = e->pos.z - ships[j].pos.z;
            if (sdx * sdx + sdz * sdz < 210.0f) { /* < 14.5m -> veer cleanly apart! */
                desired_yaw = atan2f(sdx, sdz);
                e->sail_furl = 0.60f;
                dodging = true;
                break;
            }
        }

        if (!dodging) {
            if (ai->personality == AI_TREASURE_MERCHANT) {
                /* Merchant flees downwind under full canvas! */
                float wind_yaw = atan2f(g_weather.wind_dir.x, g_weather.wind_dir.z);
                float away_yaw = atan2f(-dx, -dz);
                desired_yaw = wind_yaw + wrap_angle(away_yaw - wind_yaw) * 0.45f;
                e->sail_furl = 1.0f;
            } else if (ai->personality == AI_MORTAR_KETCH) {
                /* Bomb Ketch holds 40..54m standoff range and lobs mortars! */
                if (dist < 36.0f) {
                    desired_yaw = atan2f(-dx, -dz);
                    e->sail_furl = 0.90f;
                } else if (dist > 56.0f) {
                    desired_yaw = ang_to_foe;
                    e->sail_furl = 0.95f;
                } else {
                    float cw  = wrap_angle((ang_to_foe + PI_F * 0.5f) - e->yaw);
                    float ccw = wrap_angle((ang_to_foe - PI_F * 0.5f) - e->yaw);
                    desired_yaw = e->yaw + (fabsf(cw) < fabsf(ccw) ? cw : ccw);
                    e->sail_furl = 0.55f;
                }
            } else {
                /* Escort screens convoy merchant when merchant is alive & distant, else circles broadside! */
                float opt_dist = (ai->personality == AI_PIRATE_BRAWLER) ? 20.0f : 30.0f;
                if (ai->escort_idx > 0 && ai->escort_idx < ship_count &&
                    ships[ai->escort_idx].active && !ships[ai->escort_idx].sinking &&
                    !ships[ai->escort_idx].surrendered && dist > 48.0f) {
                    /* Intercept point between foe and escorted merchant */
                    Vec3 screen_pt = v3_lerp(ships[ai->escort_idx].pos, foe->pos, 0.55f);
                    desired_yaw = atan2f(screen_pt.x - e->pos.x, screen_pt.z - e->pos.z);
                    e->sail_furl = 1.0f;
                } else if (dist > opt_dist + 16.0f) {
                    desired_yaw = ang_to_foe;
                    e->sail_furl = 0.95f;
                } else if (dist < 15.0f) {
                    desired_yaw = ang_to_foe + PI_F * 0.72f;
                    e->sail_furl = 0.65f;
                } else {
                    float cw  = wrap_angle((ang_to_foe + PI_F * 0.5f) - e->yaw);
                    float ccw = wrap_angle((ang_to_foe - PI_F * 0.5f) - e->yaw);
                    desired_yaw = e->yaw + (fabsf(cw) < fabsf(ccw) ? cw : ccw);
                    e->sail_furl = 0.62f;
                }
            }
        }
    }

    /* Committed Upwind Zigzag Tacking (no jittering into the wind eye!) */
    float into_wind_yaw = atan2f(-g_weather.wind_dir.x, -g_weather.wind_dir.z);
    float into_err = wrap_angle(desired_yaw - into_wind_yaw);
    float min_close = (e->ship_class == SHIP_XEBEC || e->ship_class == SHIP_SCHOONER)
                    ? DEG2RAD_F(24.0f) : DEG2RAD_F(38.0f);
    if (fabsf(into_err) < min_close) {
        if (ai->tack_timer <= 0.0f) {
            ai->tack_dir = (into_err >= 0.0f) ? 1.0f : -1.0f;
            ai->tack_timer = 5.5f;
        }
        desired_yaw = into_wind_yaw + ai->tack_dir * (min_close + DEG2RAD_F(8.0f));
    }

    float err = wrap_angle(desired_yaw - e->yaw);
    float steer = clampf(err * 1.95f, -1.0f, 1.0f);

    /* Auto-set AI gun elevation to match exact distance to target! */
    e->gun_elev = clampf((dist - 16.0f) / 48.0f, 0.08f, 0.95f);

    /* Fire broadsides with smart ammo selection when target crosses firing cone! */
    if (ai->fire_cd <= 0.0f && dist < 62.0f) {
        AmmoType pick = AMMO_ROUND;
        if (ai->personality == AI_PIRATE_BRAWLER && dist < 24.0f) pick = AMMO_GRAPE;
        else if (foe->speed > 7.5f && (rand() % 3) == 0) pick = AMMO_CHAIN;

        if (target_in_broadside_arc(e, foe, true, 8.0f, 60.0f)) {
            if (fx_fire_broadside(e, true, pick)) ai->fire_cd = 2.0f;
        } else if (target_in_broadside_arc(e, foe, false, 8.0f, 60.0f)) {
            if (fx_fire_broadside(e, false, pick)) ai->fire_cd = 2.0f;
        }
    }

    return steer;
}

static void resolve_island_collision(VoxelShip *s, Vec3 island_pos, float island_radius) {
    if (!s->active || s->sinking || island_radius <= 1.0f) return;
    float dx = s->pos.x - island_pos.x;
    float dz = s->pos.z - island_pos.z;
    float d2 = dx * dx + dz * dz;
    float coast_r = island_radius;
    if (g_island.world_idx >= 0 && g_island.world_idx < g_world.island_count) {
        coast_r = world_island_coast_r(&g_world.ports[g_island.world_idx], atan2f(dx, dz));
    }
    float min_r = coast_r + 5.5f;
    if (d2 < min_r * min_r && d2 > 0.001f) {
        float d = sqrtf(d2);
        float nx = dx / d, nz = dz / d;
        s->pos.x = island_pos.x + nx * min_r;
        s->pos.z = island_pos.z + nz * min_r;
        s->speed *= 0.65f;
    }
}

/* Physical Ship-to-Ship Collision Deflection & Bow Ramming Damage! */
static bool resolve_ship_collisions(VoxelShip *ships, int ship_count, char *toast_buf, int toast_cap) {
    bool ram_event = false;
    for (int i = 0; i < ship_count; i++) {
        if (!ships[i].active || ships[i].sinking) continue;
        float ri = ships[i].beam_m * 0.72f + 1.6f;
        for (int j = i + 1; j < ship_count; j++) {
            if (!ships[j].active || ships[j].sinking) continue;
            float rj = ships[j].beam_m * 0.72f + 1.6f;
            float min_d = ri + rj;
            float dx = ships[j].pos.x - ships[i].pos.x;
            float dz = ships[j].pos.z - ships[i].pos.z;
            float d2 = dx * dx + dz * dz;
            if (d2 < min_d * min_d && d2 > 0.001f) {
                float d = sqrtf(d2);
                float nx = dx / d, nz = dz / d;
                float push = (min_d - d) * 0.52f;
                ships[i].pos.x -= nx * push;
                ships[i].pos.z -= nz * push;
                ships[j].pos.x += nx * push;
                ships[j].pos.z += nz * push;

                /* Check bow ramming speed along collision normal! */
                float fxi = sinf(ships[i].yaw), fzi = cosf(ships[i].yaw);
                float fxj = sinf(ships[j].yaw), fzj = cosf(ships[j].yaw);
                float closing = (fxi * ships[i].speed - fxj * ships[j].speed) * nx +
                                (fzi * ships[i].speed - fzj * ships[j].speed) * nz;
                if (closing > 3.2f) {
                    Vec3 mid = v3_lerp(ships[i].pos, ships[j].pos, 0.5f);
                    mid.y += 1.4f;
                    float ram_dmg = clampf((closing - 2.5f) * 3.8f, 4.0f, 18.0f);
                    /* Ship pointing its bow deals heavy ramming damage & takes lighter bow shock */
                    bool i_bow = (fxi * nx + fzi * nz) > 0.55f;
                    bool j_bow = (-fxj * nx - fzj * nz) > 0.55f;
                    if (i_bow && !j_bow) {
                        ships[j].hull_hp = clampf(ships[j].hull_hp - ram_dmg, 0.0f, ships[j].max_hull_hp);
                        ships[i].hull_hp = clampf(ships[i].hull_hp - ram_dmg * 0.35f, 0.0f, ships[i].max_hull_hp);
                    } else if (j_bow && !i_bow) {
                        ships[i].hull_hp = clampf(ships[i].hull_hp - ram_dmg, 0.0f, ships[i].max_hull_hp);
                        ships[j].hull_hp = clampf(ships[j].hull_hp - ram_dmg * 0.35f, 0.0f, ships[j].max_hull_hp);
                    } else {
                        ships[i].hull_hp = clampf(ships[i].hull_hp - ram_dmg * 0.45f, 0.0f, ships[i].max_hull_hp);
                        ships[j].hull_hp = clampf(ships[j].hull_hp - ram_dmg * 0.45f, 0.0f, ships[j].max_hull_hp);
                    }
                    ships[i].roll_vel += 0.25f;
                    ships[j].roll_vel -= 0.25f;
                    ships[i].speed *= 0.45f;
                    ships[j].speed *= 0.45f;
                    aux_audio_trigger(CORSAIR_SFX_SPLINTER, 0);
                    if (i == 0 && toast_buf && toast_cap > 0) {
                        snprintf(toast_buf, (size_t)toast_cap, "RAMMED %s!", ships[j].name);
                        ram_event = true;
                    }
                    if (ships[i].hull_hp <= 0.0f) { ships[i].sinking = true; ships[i].sink_timer = 0.0f; }
                    if (ships[j].hull_hp <= 0.0f) { ships[j].sinking = true; ships[j].sink_timer = 0.0f; }
                } else {
                    ships[i].speed *= 0.85f;
                    ships[j].speed *= 0.85f;
                }
            }
        }
    }
    return ram_event;
}

int combat_find_boardable(const VoxelShip *ships, int ship_count) {
    const VoxelShip *pl = &ships[0];
    if (!pl->active || pl->sinking) return -1;
    int best = -1;
    float best_d2 = 19.5f * 19.5f;
    for (int i = 1; i < ship_count; i++) {
        if (!ships[i].active || ships[i].is_ally || ships[i].sinking || !ships[i].surrendered) continue;
        float dx = ships[i].pos.x - pl->pos.x;
        float dz = ships[i].pos.z - pl->pos.z;
        float d2 = dx * dx + dz * dz;
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    return best;
}

bool combat_try_board(VoxelShip *ships, int ship_count, char *toast_buf, int toast_cap) {
    int bi = combat_find_boardable(ships, ship_count);
    if (bi < 0) return false;

    VoxelShip *pl = &ships[0];
    VoxelShip *en = &ships[bi];
    int prize_gold = (g_combat.ai[bi].personality == AI_TREASURE_MERCHANT) ? 850 : 520;
    prize_gold += (int)en->ship_class * 65 + (g_combat.open_world_mode ? (g_combat.encounter_gold / 2) : (g_combat.wave * 50));
    g_combat.gold += prize_gold;
    g_combat.prizes_captured++;
    if (g_combat.open_world_mode) {
        g_world.gold += prize_gold;
        g_combat.gold = g_world.gold;
        g_world.prizes_captured++;
        world_on_attack_faction(g_combat.encounter_faction, true);
        /* Plunder trade goods directly into player's cargo hold! */
        int free_cap = world_cargo_cap(pl) - world_cargo_used();
        int plunder = clampi(8 + (int)en->ship_class, 0, free_cap);
        if (plunder > 0 && g_combat.encounter_good >= 0 && g_combat.encounter_good < GOOD_COUNT) {
            g_world.cargo[g_combat.encounter_good] += plunder;
        }
    }

    pl->hull_hp = clampf(pl->hull_hp + pl->max_hull_hp * 0.28f, 0.0f, pl->max_hull_hp);
    pl->crew = clampi(pl->crew + 14, 0, pl->max_crew);
    for (int si = 0; si < pl->sail_count; si++) {
        if (pl->sail_damage[si] > 0) pl->sail_damage[si]--;
    }

    en->surrendered = false;
    en->sinking = true;
    en->sink_timer = 2.0f;
    en->loot_dropped = true;

    aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
    if (toast_buf && toast_cap > 0) {
        snprintf(toast_buf, (size_t)toast_cap, "CAPTURED %s! +%dG", en->name, prize_gold);
    }
    return true;
}

void combat_cycle_target(const VoxelShip *ships, int ship_count) {
    int start = (g_combat.target_idx >= 1 && g_combat.target_idx < ship_count) ? g_combat.target_idx : 0;
    for (int step = 1; step < ship_count; step++) {
        int idx = 1 + ((start - 1 + step) % (ship_count - 1));
        if (ships[idx].active && !ships[idx].is_ally && !ships[idx].sinking) {
            g_combat.target_idx = idx;
            return;
        }
    }
}

const char *combat_update_fleet(VoxelShip *ships, int ship_count, Vec3 island_pos, float island_radius,
                                float dt, char *toast_buf, int toast_cap) {
    const char *toast = NULL;
    VoxelShip *pl = &ships[0];

    for (int i = 0; i < ship_count; i++) {
        resolve_island_collision(&ships[i], island_pos, island_radius);
    }
    if (resolve_ship_collisions(ships, ship_count, toast_buf, toast_cap)) {
        toast = toast_buf;
    }

    /* Pop exciting Age-of-Sail hit callouts (RAKING FIRE / MAST SNAPPED / DECK FIRE!) */
    CombatHitEvent hev;
    if (fx_pop_hit_event(&hev) && toast_buf && toast_cap > 0) {
        if (hev.kind == HIT_EV_RAKING) {
            snprintf(toast_buf, (size_t)toast_cap, hev.victim_is_player ? "WE ARE RAKED!" : "RAKING FIRE! 2X CRIT!");
            toast = toast_buf;
        } else if (hev.kind == HIT_EV_MAST_SNAP) {
            snprintf(toast_buf, (size_t)toast_cap, "%s MAST SNAPPED!", hev.victim_name);
            toast = toast_buf;
        } else if (hev.kind == HIT_EV_DECK_FIRE) {
            snprintf(toast_buf, (size_t)toast_cap, "%s DECK ABLAZE!", hev.victim_name);
            toast = toast_buf;
        }
    }

    /* Count alive enemies, drop floating loot on newly sunk enemies, & keep target_idx valid! */
    int alive = 0;
    int nearest_i = -1;
    float nearest_d2 = 1e12f;
    float p_range = ship_voxel_get_gun_range(pl);
    g_combat.in_arc_port = false;
    g_combat.in_arc_stbd = false;

    for (int i = 1; i < ship_count; i++) {
        VoxelShip *e = &ships[i];
        if (!e->active || e->is_ally) continue;

        if (e->sinking && !e->loot_dropped) {
            e->loot_dropped = true;
            g_combat.ships_sunk++;
            if (g_combat.open_world_mode) {
                g_world.ships_sunk++;
                world_on_attack_faction(g_combat.encounter_faction, true);
            }
            int bonus = (g_combat.ai[i].personality == AI_TREASURE_MERCHANT) ? 260 : 75;
            if (g_combat.open_world_mode && g_combat.encounter_gold > 600) bonus += g_combat.encounter_gold / 4;
            combat_spawn_loot_burst(e->pos, 4, bonus);
            if (toast_buf && toast_cap > 0) {
                snprintf(toast_buf, (size_t)toast_cap, "%s SUNK! LOOT FLOATING!", e->name);
                toast = toast_buf;
            }
        }

        if (!e->sinking) {
            if (!g_combat.ai[i].passive) alive++;
            float dx = e->pos.x - pl->pos.x;
            float dz = e->pos.z - pl->pos.z;
            float d2 = dx * dx + dz * dz;
            if (d2 < nearest_d2) { nearest_d2 = d2; nearest_i = i; }

            /* Check if ANY alive enemy sits inside player's current ballistic elevation band! */
            float r_lo = clampf(p_range - 15.0f, 8.0f, 55.0f);
            float r_hi = p_range + 12.0f;
            if (target_in_broadside_arc(pl, e, false, r_lo, r_hi)) g_combat.in_arc_port = true;
            if (target_in_broadside_arc(pl, e, true,  r_lo, r_hi)) g_combat.in_arc_stbd = true;
        }
    }
    g_combat.alive_enemies = alive;

    /* Auto-retarget nearest alive enemy if locked target sank or was cleared */
    if (g_combat.target_idx < 1 || g_combat.target_idx >= ship_count ||
        !ships[g_combat.target_idx].active || ships[g_combat.target_idx].sinking) {
        g_combat.target_idx = nearest_i;
    }

    /* Open-World Encounter Completion (ignore passive passing convoys!) */
    if (g_combat.open_world_mode) {
        bool any_active_ship = false;
        for (int i = 1; i < ship_count; i++) {
            if (ships[i].active && !ships[i].is_ally && !ships[i].sinking) any_active_ship = true;
        }
        if (!any_active_ship && !pl->sinking && g_world.active_fleet_idx >= 0 && !g_combat.encounter_cleared) {
            g_combat.encounter_cleared = true;
            int fi = g_world.active_fleet_idx;
            if (fi >= 0 && fi < WORLD_MAX_FLEETS) {
                g_world.fleets[fi].active = false;
            }
            g_world.active_fleet_idx = -1;
            if (toast_buf && toast_cap > 0) {
                snprintf(toast_buf, (size_t)toast_cap, "VICTORY! LOOT & SAIL ON!");
                toast = toast_buf;
            }
        }
    } else if (alive == 0 && !pl->sinking) {
        if (g_combat.respawn_timer <= 0.0f) {
            g_combat.respawn_timer = 6.5f;
        } else {
            g_combat.respawn_timer -= dt;
            if (g_combat.respawn_timer <= 0.0f) {
                combat_spawn_wave(ships, ship_count, island_pos, island_radius);
                if (toast_buf && toast_cap > 0) {
                    snprintf(toast_buf, (size_t)toast_cap, "WAVE %d: %s SPOTTED!",
                             g_combat.wave, ships[1].name);
                    toast = toast_buf;
                }
            }
        }
    }

    /* Update floating crates & pickups */
    for (int i = 0; i < MAX_LOOT_CRATES; i++) {
        LootCrate *lc = &g_combat.loot[i];
        if (!lc->active) continue;
        lc->life -= dt;
        if (lc->life <= 0.0f) { lc->active = false; continue; }

        lc->yaw += dt * 0.7f;
        lc->pos.y = ocean_get_height(lc->pos.x, lc->pos.z) + 0.18f;

        if (!pl->sinking) {
            float dx = lc->pos.x - pl->pos.x;
            float dz = lc->pos.z - pl->pos.z;
            if (dx * dx + dz * dz < (9.2f * 9.2f)) {
                if (lc->kind == LOOT_GOLD) {
                    g_combat.gold += lc->amount;
                    if (g_combat.open_world_mode) {
                        g_world.gold += lc->amount;
                        g_combat.gold = g_world.gold;
                    }
                    if (toast_buf && toast_cap > 0) {
                        snprintf(toast_buf, (size_t)toast_cap, "LOOTED +%d GOLD!", lc->amount);
                        toast = toast_buf;
                    }
                } else if (lc->kind == LOOT_TIMBER) {
                    pl->hull_hp = clampf(pl->hull_hp + (float)lc->amount, 0.0f, pl->max_hull_hp);
                    if (g_combat.open_world_mode) {
                        int free_c = world_cargo_cap(pl) - world_cargo_used();
                        int add_g = clampi(3, 0, free_c);
                        if (add_g > 0 && g_combat.encounter_good >= 0 && g_combat.encounter_good < GOOD_COUNT) {
                            g_world.cargo[g_combat.encounter_good] += add_g;
                        }
                    }
                    if (toast_buf && toast_cap > 0) {
                        snprintf(toast_buf, (size_t)toast_cap, "SALVAGED TIMBER +%d HP!", lc->amount);
                        toast = toast_buf;
                    }
                } else {
                    pl->crew = clampi(pl->crew + lc->amount, 0, pl->max_crew);
                    if (toast_buf && toast_cap > 0) {
                        snprintf(toast_buf, (size_t)toast_cap, "RUM & SURVIVORS +%d CREW!", lc->amount);
                        toast = toast_buf;
                    }
                }
                aux_audio_trigger(CORSAIR_SFX_SPLASH, 0);
                lc->active = false;
            }
        }
    }

    return toast;
}

static void draw_loot_crate(R3DTarget *t, const Camera3D *cam, const LootCrate *lc) {
    Vec3 mv = camera3d_world_to_view(cam, lc->pos);
    if (mv.z < 1.2f || mv.z > 95.0f) return;

    float cy = cosf(lc->yaw), sy = sinf(lc->yaw);
    float s = 0.65f;
    RGB8 c = (lc->kind == LOOT_GOLD)   ? (RGB8){ 244, 194,  52 } :
             (lc->kind == LOOT_TIMBER) ? (RGB8){ 162, 112,  62 } :
                                         (RGB8){ 178,  52,  42 };

    Vec3 top[4] = {
        { lc->pos.x + (-s * cy - s * sy), lc->pos.y + s, lc->pos.z + ( s * sy - s * cy) },
        { lc->pos.x + ( s * cy - s * sy), lc->pos.y + s, lc->pos.z + (-s * sy - s * cy) },
        { lc->pos.x + ( s * cy + s * sy), lc->pos.y + s, lc->pos.z + (-s * sy + s * cy) },
        { lc->pos.x + (-s * cy + s * sy), lc->pos.y + s, lc->pos.z + ( s * sy + s * cy) }
    };
    R3DVert q[4];
    for (int k = 0; k < 4; k++) {
        q[k].view = camera3d_world_to_view(cam, top[k]);
        q[k].r = clampf((float)c.r * (0.55f + 0.45f * g_weather.key_light_col.x), 0.0f, 255.0f);
        q[k].g = clampf((float)c.g * (0.55f + 0.45f * g_weather.key_light_col.y), 0.0f, 255.0f);
        q[k].b = clampf((float)c.b * (0.55f + 0.45f * g_weather.key_light_col.z), 0.0f, 255.0f);
    }
    r3d_draw_quad_gouraud(t, cam, q[0], q[1], q[2], q[3], false);

    if (lc->kind == LOOT_GOLD) {
        r3d_draw_billboard_disc(t, cam, v3(lc->pos.x, lc->pos.y + 0.9f, lc->pos.z),
                                0.72f, 255, 214, 72, 145, true, true);
    } else {
        r3d_draw_billboard_disc(t, cam, v3(lc->pos.x, lc->pos.y + 0.75f, lc->pos.z),
                                0.55f, 130, 232, 180, 110, true, false);
    }
}

/* Live ballistic-range broadside aiming pips: far bar sits at EXACT cannonball splash distance! */
static void draw_broadside_arc(R3DTarget *t, const Camera3D *cam, const VoxelShip *player,
                               bool starboard, bool locked, float splash_range_m) {
    float fx = sinf(player->yaw), fz = cosf(player->yaw);
    float rx = fz, rz = -fx;
    float side = starboard ? 1.0f : -1.0f;

    for (int k = 1; k <= 4; k++) {
        float frac = (float)k * 0.25f;
        float dist = 7.5f + frac * (splash_range_m - 7.5f);
        float wx = player->pos.x + rx * side * dist;
        float wz = player->pos.z + rz * side * dist;
        float wy = ocean_get_height(wx, wz) + 0.35f;
        float half_w = 1.6f + dist * 0.10f;
        bool  is_impact = (k == 4);
        float thick  = is_impact ? (locked ? 0.85f : 0.62f) : (locked ? 0.38f : 0.26f);

        int cr = locked ? (is_impact ? 255 : 96)  : (is_impact ? 245 : 110);
        int cg = locked ? (is_impact ? 226 : 255) : (is_impact ? 198 : 210);
        int cb = locked ? (is_impact ?  72 : 128) : (is_impact ?  88 : 235);
        int alpha = is_impact ? (locked ? 195 : 135) : (locked ? 130 : 65);

        Vec3 p0 = v3(wx - fx * half_w - rx * side * thick, wy, wz - fz * half_w - rz * side * thick);
        Vec3 p1 = v3(wx + fx * half_w - rx * side * thick, wy, wz + fz * half_w - rz * side * thick);
        Vec3 p2 = v3(wx + fx * half_w + rx * side * thick, wy, wz + fz * half_w + rz * side * thick);
        Vec3 p3 = v3(wx - fx * half_w + rx * side * thick, wy, wz - fz * half_w + rz * side * thick);

        R3DVert v[4];
        v[0].view = camera3d_world_to_view(cam, p0);
        v[1].view = camera3d_world_to_view(cam, p1);
        v[2].view = camera3d_world_to_view(cam, p2);
        v[3].view = camera3d_world_to_view(cam, p3);
        for (int j = 0; j < 4; j++) { v[j].r = (float)cr; v[j].g = (float)cg; v[j].b = (float)cb; }
        r3d_draw_tri_alpha(t, cam, v[0], v[1], v[2], alpha, true);
        r3d_draw_tri_alpha(t, cam, v[0], v[2], v[3], alpha, true);
    }
}

void combat_render(R3DTarget *t, const Camera3D *cam, const VoxelShip *ships, int ship_count) {
    /* 1. Floating bobbing cargo & treasure crates */
    for (int i = 0; i < MAX_LOOT_CRATES; i++) {
        if (g_combat.loot[i].active) {
            draw_loot_crate(t, cam, &g_combat.loot[i]);
        }
    }

    /* 2. Tactical broadside aiming guides synced to live player gun elevation! */
    const VoxelShip *pl = &ships[0];
    if (!pl->active || pl->sinking || g_combat.alive_enemies == 0) return;

    float splash_r = ship_voxel_get_gun_range(pl);
    if (pl->reload_port <= 0.01f) {
        draw_broadside_arc(t, cam, pl, false, g_combat.in_arc_port, splash_r);
    }
    if (pl->reload_stbd <= 0.01f) {
        draw_broadside_arc(t, cam, pl, true, g_combat.in_arc_stbd, splash_r);
    }
}
