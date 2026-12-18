#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

WorldState g_world;

static uint32_t wrng_next(uint32_t *st) {
    *st = (*st) * 1664525U + 1013904223U;
    return *st;
}

const char *faction_name(FactionId f) {
    switch (f) {
        case FACTION_ENGLAND: return "ENGLAND";
        case FACTION_SPAIN:   return "SPAIN";
        case FACTION_FRANCE:  return "FRANCE";
        case FACTION_HOLLAND: return "HOLLAND";
        case FACTION_PIRATES: return "PIRATES";
        default:              return "INDEP";
    }
}

HullPaint faction_hull_paint(FactionId f) {
    switch (f) {
        case FACTION_ENGLAND: return PAINT_ROYAL_NAVY;
        case FACTION_SPAIN:   return PAINT_SPANISH;
        case FACTION_FRANCE:  return PAINT_FRENCH;
        case FACTION_HOLLAND: return PAINT_DUTCH;
        default:              return PAINT_CORSAIR;
    }
}

const char *good_name(GoodId g) {
    switch (g) {
        case GOOD_SUGAR:   return "SUGAR";
        case GOOD_RUM:     return "RUM";
        case GOOD_TOBACCO: return "TOBACCO";
        case GOOD_TIMBER:  return "TIMBER";
        case GOOD_SPICES:  return "SPICES";
        case GOOD_SILK:    return "SILK";
        default:           return "CARGO";
    }
}

const char *rank_name(int rank, bool has_marque) {
    static const char *k_pir[7] = {
        "DECKHAND", "ROVER", "BUCCANEER", "CORSAIR", "CAPTAIN", "DREAD LORD", "PIRATE KING"
    };
    static const char *k_nav[7] = {
        "MIDSHIPMAN", "ENSIGN", "LIEUTENANT", "COMMANDER", "CAPTAIN", "COMMODORE", "ADMIRAL"
    };
    int r = clampi(rank, 0, 6);
    return has_marque ? k_nav[r] : k_pir[r];
}

int ship_class_price(ShipClassId cls) {
    static const int k_prices[SHIP_CLASS_COUNT] = {
        [SHIP_SLOOP]      =  1200,
        [SHIP_SCHOONER]   =  1800,
        [SHIP_XEBEC]      =  2600,
        [SHIP_BRIGANTINE] =  3400,
        [SHIP_FLUYT]      =  2900,
        [SHIP_BOMB_KETCH] =  3900,
        [SHIP_CORVETTE]   =  4800,
        [SHIP_FRIGATE]    =  6400,
        [SHIP_INDIAMAN]   =  7200,
        [SHIP_GALLEON]    =  8000,
        [SHIP_MANOWAR]    = 14500
    };
    if (cls < 0 || cls >= SHIP_CLASS_COUNT) return 4000;
    return k_prices[cls];
}

int ship_class_cargo_cap(ShipClassId cls) {
    static const int k_cap[SHIP_CLASS_COUNT] = {
        [SHIP_SLOOP]      =  18,
        [SHIP_SCHOONER]   =  22,
        [SHIP_XEBEC]      =  28,
        [SHIP_BRIGANTINE] =  36,
        [SHIP_FLUYT]      =  85,
        [SHIP_BOMB_KETCH] =  26,
        [SHIP_CORVETTE]   =  40,
        [SHIP_FRIGATE]    =  52,
        [SHIP_INDIAMAN]   = 115,
        [SHIP_GALLEON]    =  78,
        [SHIP_MANOWAR]    =  96
    };
    if (cls < 0 || cls >= SHIP_CLASS_COUNT) return 36;
    return k_cap[cls];
}

int world_cargo_used(void) {
    int sum = 0;
    for (int i = 0; i < GOOD_COUNT; i++) sum += g_world.cargo[i];
    return sum;
}

int world_cargo_cap(const VoxelShip *player) {
    if (!player) return 36;
    return ship_class_cargo_cap(player->ship_class);
}

/* Shared 5-Morphology Non-Circular Coastline Function!
 * world_ang is standard compass angle atan2(dx, dz) around island center.
 * Used identically by 3D terrain mesh, 3D shoreline collision, AND Top-Down Overworld! */
float world_island_coast_r(const WorldPort *p, float world_ang) {
    if (!p) return 50.0f;
    float a = world_ang - p->rot_ang;
    float ph1 = (float)(p->seed & 255U) * 0.0245f;
    float ph2 = (float)((p->seed >> 8) & 255U) * 0.0245f;
    float organic = 0.08f * sinf(a * 3.0f + ph1) + 0.055f * cosf(a * 5.0f - ph2);

    float mult = 1.0f;
    switch (p->shape_type) {
        case ISL_SHAPE_RIDGE: {
            /* Elongated ~1.65:1 island spine with organic headlands */
            float c = cosf(a), s = sinf(a);
            float ell = 1.0f / sqrtf((c * c) / (1.38f * 1.38f) + (s * s) / (0.74f * 0.74f));
            mult = ell + organic * 0.85f;
            break;
        }
        case ISL_SHAPE_HORSESHOE: {
            /* Dramatic C-shaped crescent bay indented deeply on the harbor_ang side! */
            float hb = world_ang - p->harbor_ang;
            while (hb >  PI_F) hb -= TWO_PI_F;
            while (hb < -PI_F) hb += TWO_PI_F;
            float bay = expf(-(hb * hb) * 2.4f);           /* Deep sheltered harbor cove */
            float horns = expf(-((fabsf(hb) - 1.12f) * (fabsf(hb) - 1.12f)) * 4.5f);
            mult = 0.96f - 0.44f * bay + 0.30f * horns + organic * 0.75f;
            break;
        }
        case ISL_SHAPE_TWIN_SADDLE: {
            /* Two bold mountain lobes joined by a narrow waist isthmus! */
            float c2 = cosf(2.0f * a);
            mult = 1.02f + 0.32f * c2 + 0.09f * sinf(3.0f * a + ph1) + organic * 0.6f;
            break;
        }
        case ISL_SHAPE_CITADEL: {
            /* Angular fortified bastion with bold rocky headlands & coves */
            mult = 0.98f + 0.22f * cosf(3.0f * a + 0.4f) + 0.14f * cosf(4.0f * a - ph2) + organic * 0.65f;
            break;
        }
        case ISL_SHAPE_ATOLL:
        default: {
            /* Sweeping asymmetrical coral crescent & sandy reef spit */
            float c = cosf(a), s = sinf(a);
            float ell = 1.0f / sqrtf((c * c) / (1.24f * 1.24f) + (s * s) / (0.82f * 0.82f));
            float hb = world_ang - p->harbor_ang;
            while (hb >  PI_F) hb -= TWO_PI_F;
            while (hb < -PI_F) hb += TWO_PI_F;
            float lagoon_cut = 0.24f * expf(-(hb * hb) * 3.0f);
            mult = ell - lagoon_cut + organic * 0.9f;
            break;
        }
    }
    return p->radius_m * clampf(mult, 0.44f, 1.52f);
}

/* Deterministic submerged coral reef shelves radiating from island headlands & coral atolls!
 * Always carves a clear deep-water navigation channel along harbor_ang so ships can moor safely. */
float world_island_reef_strength(const WorldPort *p, float world_ang, float shore_dist) {
    if (!p || shore_dist < -2.0f) return 0.0f;
    float max_reach = (p->shape_type == ISL_SHAPE_ATOLL || !p->is_port) ? 68.0f : 48.0f;
    if (shore_dist >= max_reach) return 0.0f;

    /* Carve deep safe harbor approach channel centered on p->harbor_ang */
    float dh = world_ang - p->harbor_ang;
    while (dh >  PI_F) dh -= TWO_PI_F;
    while (dh < -PI_F) dh += TWO_PI_F;
    float harbor_clear = clampf((fabsf(dh) - 0.34f) * 3.8f, 0.0f, 1.0f);
    if (harbor_clear <= 0.01f) return 0.0f;

    float ph1 = (float)(p->seed & 255U) * (TWO_PI_F / 256.0f);
    float ph2 = (float)((p->seed >> 8) & 255U) * (TWO_PI_F / 256.0f);
    /* Organic coral reef tongues extending unevenly off headlands */
    float lobe = 0.52f + 0.34f * sinf(world_ang * 2.0f + ph1) + 0.24f * cosf(world_ang * 3.0f - ph2);
    if (p->shape_type == ISL_SHAPE_ATOLL || !p->is_port) lobe += 0.16f;
    float reach = max_reach * clampf(lobe, 0.22f, 1.0f);
    if (shore_dist >= reach) return 0.0f;

    float t = 1.0f - clampf(shore_dist / (reach + 0.01f), 0.0f, 1.0f);
    return clampf(t * t * harbor_clear * 1.15f, 0.0f, 1.0f);
}

float world_sample_reef(float wx, float wz, int *out_isl_idx) {
    if (out_isl_idx) *out_isl_idx = -1;
    float best = 0.0f;
    for (int i = 0; i < g_world.island_count; i++) {
        const WorldPort *p = &g_world.ports[i];
        float dx = wx - p->x;
        float dz = wz - p->z;
        float bound = p->radius_m * 1.55f + 72.0f;
        if (dx * dx + dz * dz > bound * bound) continue;
        float ang = atan2f(dx, dz);
        float dist = sqrtf(dx * dx + dz * dz);
        float coast = world_island_coast_r(p, ang);
        float rf = world_island_reef_strength(p, ang, dist - coast);
        if (rf > best) {
            best = rf;
            if (out_isl_idx) *out_isl_idx = i;
        }
    }
    return best;
}

float ship_class_reef_limit(ShipClassId cls) {
    switch (cls) {
        case SHIP_SLOOP:
        case SHIP_SCHOONER:
        case SHIP_XEBEC:       return 0.86f; /* Nimble shallow draft: skims over coral shelves! */
        case SHIP_BRIGANTINE:
        case SHIP_BOMB_KETCH:  return 0.76f;
        case SHIP_FLUYT:
        case SHIP_CORVETTE:
        case SHIP_FRIGATE:     return 0.62f; /* Medium draft */
        case SHIP_INDIAMAN:
        case SHIP_GALLEON:     return 0.48f; /* Deep draft: vulnerable on coral headlands! */
        case SHIP_MANOWAR:     return 0.42f; /* Massive keel: must stay in deep channels! */
        default:               return 0.65f;
    }
}

bool world_is_fleet_hostile(const OverworldFleet *f) {
    if (!f || !f->active) return false;
    if (f->kind == FLEET_PIRATE_RAIDER) return (g_world.rep[FACTION_PIRATES] < 20);
    return (g_world.rep[f->faction] < -15);
}

Vec3 world_port_anchorage(const WorldPort *p, float extra_clearance_m) {
    if (!p) return v3(WORLD_SIZE_X * 0.5f, 0.0f, WORLD_SIZE_Z * 0.5f);
    float coast = world_island_coast_r(p, p->harbor_ang);
    float dist = coast + extra_clearance_m;
    return v3(p->x + sinf(p->harbor_ang) * dist, 0.0f, p->z + cosf(p->harbor_ang) * dist);
}

static void populate_port_economy(WorldPort *p, uint32_t *rng) {
    static const int base_price[GOOD_COUNT] = { 22, 34, 42, 28, 78, 115 };
    for (int g = 0; g < GOOD_COUNT; g++) {
        int jitter = (int)(wrng_next(rng) % 21U) - 10;
        int mult = 100 + jitter;
        if (p->faction == FACTION_ENGLAND && (g == GOOD_RUM || g == GOOD_TIMBER)) mult -= 24;
        if (p->faction == FACTION_SPAIN   && (g == GOOD_TOBACCO || g == GOOD_SUGAR)) mult -= 22;
        if (p->faction == FACTION_SPAIN   && (g == GOOD_TIMBER || g == GOOD_SILK)) mult += 26;
        if (p->faction == FACTION_FRANCE  && (g == GOOD_SILK || g == GOOD_SPICES)) mult -= 18;
        if (p->faction == FACTION_HOLLAND && (g == GOOD_SPICES || g == GOOD_TIMBER)) mult -= 20;
        if (p->faction == FACTION_PIRATES && g == GOOD_RUM) mult -= 28;
        if (p->faction == FACTION_PIRATES && g == GOOD_SILK) mult += 18;
        if (p->wealth >= 3 && (g == GOOD_SPICES || g == GOOD_SILK)) mult += 16;

        int pr = (base_price[g] * mult) / 100;
        if (pr < 10) pr = 10;
        p->prices[g] = pr;
        p->stock[g]  = 10 + (int)(wrng_next(rng) % 26U) + (mult < 90 ? 18 : 0);
    }
    p->recruits = 12 + (int)(wrng_next(rng) % 24U) + (p->faction == FACTION_PIRATES ? 18 : 0);
}

static bool point_clear_of_islands(float x, float z, float extra_m) {
    for (int i = 0; i < g_world.island_count; i++) {
        float dx = x - g_world.ports[i].x;
        float dz = z - g_world.ports[i].z;
        float min_r = g_world.ports[i].radius_m * 1.45f + extra_m;
        if (dx * dx + dz * dz < min_r * min_r) return false;
    }
    return true;
}

static void spawn_overworld_fleet(int idx, uint32_t *rng) {
    OverworldFleet *f = &g_world.fleets[idx];
    memset(f, 0, sizeof(*f));
    f->active = true;

    int src = (int)(wrng_next(rng) % (uint32_t)g_world.port_count);
    int dst = (src + 1 + (int)(wrng_next(rng) % (uint32_t)(g_world.port_count - 1))) % g_world.port_count;
    f->src_port = src;
    f->dst_port = dst;

    float t = 0.25f + (float)(wrng_next(rng) % 50U) * 0.01f;
    float sx = lerpf(g_world.ports[src].x, g_world.ports[dst].x, t) + ((float)(wrng_next(rng) % 900U) - 450.0f);
    float sz = lerpf(g_world.ports[src].z, g_world.ports[dst].z, t) + ((float)(wrng_next(rng) % 900U) - 450.0f);
    sx = clampf(sx, 400.0f, WORLD_SIZE_X - 400.0f);
    sz = clampf(sz, 400.0f, WORLD_SIZE_Z - 400.0f);
    for (int tries = 0; tries < 10 && !point_clear_of_islands(sx, sz, 340.0f); tries++) {
        sx = 600.0f + (float)(wrng_next(rng) % (uint32_t)(WORLD_SIZE_X - 1200.0f));
        sz = 600.0f + (float)(wrng_next(rng) % (uint32_t)(WORLD_SIZE_Z - 1200.0f));
    }
    f->x = sx;
    f->z = sz;
    f->yaw = atan2f(g_world.ports[dst].x - f->x, g_world.ports[dst].z - f->z);

    if (idx == 0) {
        f->kind       = FLEET_SILVER_TRAIN;
        f->faction    = FACTION_SPAIN;
        f->ship_count = 3;
        f->lead_class = SHIP_INDIAMAN;
        f->speed_mps  = 6.4f;
        f->gold_cargo = 2600;
        f->main_good  = GOOD_SILK;
        f->good_qty   = 28;
        snprintf(f->name, sizeof(f->name), "SILVER TRAIN");
    } else if (idx <= 14) {
        f->kind       = FLEET_MERCHANT;
        f->faction    = g_world.ports[src].faction;
        if (f->faction == FACTION_PIRATES) f->faction = (FactionId)(wrng_next(rng) % 4U);
        f->ship_count = ((wrng_next(rng) % 3U) == 0) ? 2 : 1;
        f->lead_class = (f->ship_count == 2) ? SHIP_INDIAMAN : SHIP_FLUYT;
        f->speed_mps  = 6.8f;
        f->gold_cargo = 420 + (int)(wrng_next(rng) % 420U);
        f->main_good  = (GoodId)(wrng_next(rng) % GOOD_COUNT);
        f->good_qty   = 12 + (int)(wrng_next(rng) % 16U);
        static const char *k_mnames[6] = {
            "SANTA MARIA", "GOLDEN HIND", "LA BELLE", "DE ZEVEN", "EL COMERCIO", "FORTUNA"
        };
        snprintf(f->name, sizeof(f->name), "%s", k_mnames[idx % 6]);
    } else if (idx <= 24) {
        f->kind       = FLEET_NAVAL_PATROL;
        f->faction    = (FactionId)((idx - 15) % 4);
        f->ship_count = ((wrng_next(rng) % 2U) == 0) ? 2 : 1;
        f->lead_class = ((wrng_next(rng) % 4U) == 0) ? SHIP_GALLEON : SHIP_FRIGATE;
        f->speed_mps  = 8.4f;
        f->gold_cargo = 320 + (int)(wrng_next(rng) % 300U);
        f->main_good  = GOOD_RUM;
        f->good_qty   = 8;
        static const char *k_pnames[4] = { "HMS RESOLUTE", "SAN FELIPE", "L AIGLE", "PRINS WILLEM" };
        snprintf(f->name, sizeof(f->name), "%s", k_pnames[f->faction]);
    } else {
        f->kind       = FLEET_PIRATE_RAIDER;
        f->faction    = FACTION_PIRATES;
        f->ship_count = ((wrng_next(rng) % 2U) == 0) ? 2 : 1;
        f->lead_class = ((wrng_next(rng) % 2U) == 0) ? SHIP_XEBEC : SHIP_BRIGANTINE;
        f->speed_mps  = 9.2f;
        f->gold_cargo = 520 + (int)(wrng_next(rng) % 520U);
        f->main_good  = GOOD_SPICES;
        f->good_qty   = 10;
        static const char *k_rnames[6] = {
            "BLACK VIPER", "RED CORSAIR", "SEA REAPER", "CRIMSON HAWK", "DARK SQUALL", "IRON CUTLASS"
        };
        snprintf(f->name, sizeof(f->name), "%s", k_rnames[(idx - 25) % 6]);
    }
}

void world_init(uint32_t seed, VoxelShip *player) {
    memset(&g_world, 0, sizeof(g_world));
    g_world.world_seed   = seed;
    g_world.day          = 12;
    g_world.month        = 5;
    g_world.year         = 1670;
    g_world.time_of_day  = 15.6f; /* Warm sunlit Caribbean afternoon sliding toward golden sunset! */
    g_world.gold         = 650;
    g_world.marque_faction = -1;
    g_world.active_port_idx = 0;
    g_world.active_fleet_idx = -1;
    g_world.wind_yaw     = DEG2RAD_F(245.0f);
    g_world.saved_res_mode = 1;
    g_world.saved_bloom  = 1;

    g_world.rep[FACTION_ENGLAND] =  15;
    g_world.rep[FACTION_SPAIN]   = -20;
    g_world.rep[FACTION_FRANCE]  =   0;
    g_world.rep[FACTION_HOLLAND] =  10;
    g_world.rep[FACTION_PIRATES] =  55;

    uint32_t rng = (seed == 0U) ? 0x1670CAFEU : seed;

    if (seed == 0U) {
        /* 24 km x 16 km Authentic Caribbean Geography:
         * - Wide 2.5..4.5 km open-ocean expanses across Central Caribbean, Gulf & Spanish Main!
         * - Authentic ~1.0..1.3 km island chains in Lesser Antilles & Windward Strait! */
        static const struct {
            const char *name;
            float x, z, rad_m, harb_deg, rot_deg;
            IslandShapeType shape;
            FactionId fac;
            int arch, wealth;
        } k_carib[WORLD_MAX_PORTS] = {
            /* Jamaica & Windward Strait (Port Royal sits in open water; Tortuga & Port-au-Prince form a strait!) */
            { "PORT ROYAL",    10600.0f,  7900.0f, 205.0f, 195.0f,  15.0f, ISL_SHAPE_TWIN_SADDLE, FACTION_ENGLAND, 0, 3 },
            { "TORTUGA",       13850.0f, 10200.0f, 130.0f, 200.0f,  25.0f, ISL_SHAPE_HORSESHOE,   FACTION_PIRATES, 2, 2 },
            { "PORT-AU-PRINCE",14600.0f,  9150.0f, 145.0f, 245.0f, -20.0f, ISL_SHAPE_HORSESHOE,   FACTION_FRANCE,  0, 2 },
            { "ST DOMINGUE",   16450.0f,  8650.0f, 195.0f, 180.0f,  10.0f, ISL_SHAPE_RIDGE,       FACTION_FRANCE,  3, 3 },
            /* Cuba & Bahamas (wide open straits!) */
            { "SANTIAGO",      11400.0f, 10850.0f, 155.0f, 175.0f,  12.0f, ISL_SHAPE_RIDGE,       FACTION_SPAIN,   0, 2 },
            { "HAVANA",         7600.0f, 12650.0f, 230.0f, 345.0f,  22.0f, ISL_SHAPE_RIDGE,       FACTION_SPAIN,   3, 3 },
            { "NASSAU",        12400.0f, 14050.0f, 125.0f, 205.0f, -35.0f, ISL_SHAPE_ATOLL,       FACTION_PIRATES, 1, 2 },
            /* Western Gulf & Yucatan (vast open sea!) */
            { "VERA CRUZ",      2100.0f, 11400.0f, 200.0f,  75.0f, -65.0f, ISL_SHAPE_CITADEL,     FACTION_SPAIN,   3, 3 },
            { "CAMPECHE",       4550.0f,  9250.0f, 140.0f, 320.0f,  40.0f, ISL_SHAPE_ATOLL,       FACTION_SPAIN,   1, 2 },
            { "BELIZE",         5650.0f,  6050.0f, 120.0f,  85.0f, -15.0f, ISL_SHAPE_HORSESHOE,   FACTION_ENGLAND, 2, 1 },
            /* Spanish Main (Southern Rim — wide 3 km crossings from Central Sea!) */
            { "CARTAGENA",     10200.0f,  2550.0f, 220.0f, 350.0f,  30.0f, ISL_SHAPE_CITADEL,     FACTION_SPAIN,   3, 3 },
            { "MARACAIBO",     13450.0f,  2800.0f, 145.0f,  15.0f, -10.0f, ISL_SHAPE_HORSESHOE,   FACTION_SPAIN,   2, 2 },
            { "CURACAO",       15950.0f,  4150.0f, 128.0f, 210.0f,  55.0f, ISL_SHAPE_ATOLL,       FACTION_HOLLAND, 1, 3 },
            { "CARACAS",       18100.0f,  2450.0f, 155.0f,  10.0f,   5.0f, ISL_SHAPE_RIDGE,       FACTION_SPAIN,   0, 2 },
            { "TRINIDAD",      21200.0f,  2850.0f, 160.0f, 290.0f,  48.0f, ISL_SHAPE_TWIN_SADDLE, FACTION_SPAIN,   0, 2 },
            /* Lesser Antilles Chain (Authentic Eastern Island Arc — ~1.1 km between neighbors!) */
            { "SAN JUAN",      18850.0f,  9750.0f, 180.0f,  15.0f,   8.0f, ISL_SHAPE_CITADEL,     FACTION_SPAIN,   3, 2 },
            { "ST KITTS",      20650.0f,  8600.0f, 115.0f, 230.0f, -40.0f, ISL_SHAPE_TWIN_SADDLE, FACTION_ENGLAND, 1, 2 },
            { "GUADELOUPE",    21450.0f,  7550.0f, 125.0f, 240.0f,  30.0f, ISL_SHAPE_TWIN_SADDLE, FACTION_FRANCE,  0, 2 },
            { "MARTINIQUE",    21750.0f,  6350.0f, 138.0f, 250.0f, -15.0f, ISL_SHAPE_RIDGE,       FACTION_FRANCE,  0, 2 },
            { "BARBADOS",      22550.0f,  5150.0f, 132.0f, 260.0f,  20.0f, ISL_SHAPE_ATOLL,       FACTION_ENGLAND, 1, 2 }
        };
        g_world.port_count = WORLD_MAX_PORTS;
        for (int i = 0; i < WORLD_MAX_PORTS; i++) {
            WorldPort *p = &g_world.ports[i];
            snprintf(p->name, sizeof(p->name), "%s", k_carib[i].name);
            p->is_port    = true;
            p->x          = k_carib[i].x;
            p->z          = k_carib[i].z;
            p->radius_m   = k_carib[i].rad_m;
            p->harbor_ang = DEG2RAD_F(k_carib[i].harb_deg);
            p->rot_ang    = DEG2RAD_F(k_carib[i].rot_deg);
            p->shape_type = k_carib[i].shape;
            p->faction    = k_carib[i].fac;
            p->seed       = 0x9700U + (uint32_t)i * 7919U;
            p->archetype  = k_carib[i].arch;
            p->wealth     = k_carib[i].wealth;
            populate_port_economy(p, &rng);
        }
    } else {
        static const char *k_pre[12] = {
            "PORT ", "SAN ", "SANTA ", "FORT ", "ST ", "CAPE ", "ISLA ", "NUEVA ", "NEW ", "OLD ", "GRAND ", "CORAL "
        };
        static const char *k_suf[12] = {
            "VERDE", "CORONA", "PALMA", "CRUZ", "SOL", "MORRO", "CAYO", "BRISA", "ORO", "PERLA", "BAHIA", "ROCA"
        };
        g_world.port_count = WORLD_MAX_PORTS;
        for (int i = 0; i < WORLD_MAX_PORTS; i++) {
            WorldPort *p = &g_world.ports[i];
            p->is_port = true;
            float cx = 0, cz = 0;
            for (int tries = 0; tries < 60; tries++) {
                cx = 1600.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_X - 3200.0f));
                cz = 1600.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_Z - 3200.0f));
                bool ok = true;
                for (int j = 0; j < i; j++) {
                    float dx = cx - g_world.ports[j].x;
                    float dz = cz - g_world.ports[j].z;
                    if (dx * dx + dz * dz < 2200.0f * 2200.0f) { ok = false; break; }
                }
                if (ok) break;
            }
            snprintf(p->name, sizeof(p->name), "%s%s", k_pre[i % 12], k_suf[(i * 5 + (int)(seed & 7U)) % 12]);
            p->x          = cx;
            p->z          = cz;
            p->wealth     = 1 + (int)(wrng_next(&rng) % 3U);
            p->radius_m   = (p->wealth == 3) ? (180.0f + (float)(wrng_next(&rng) % 50U))
                          : (115.0f + (float)(wrng_next(&rng) % 45U));
            p->harbor_ang = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
            p->rot_ang    = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
            p->shape_type = (IslandShapeType)(wrng_next(&rng) % ISL_SHAPE_COUNT);
            p->faction    = (i == 0) ? FACTION_ENGLAND : (FactionId)(wrng_next(&rng) % FACTION_COUNT);
            p->seed       = wrng_next(&rng);
            p->archetype  = (int)(wrng_next(&rng) % 4U);
            populate_port_economy(p, &rng);
        }
    }

    /* Scatter 12 Uncharted Cays & Smuggler Coves with generous spacing (> 1.8 km from ports!) */
    static const char *k_cays[WORLD_MAX_CAYS] = {
        "DEADMAN CAY", "CORAL SHOAL", "SKULL ATOLL", "EMERALD CAY",
        "STORM ROCK",  "PELICAN CAY", "GHOST REEF",  "PALM ISLET",
        "CUTLASS COVE","TURTLE CAY",  "IRON CRAG",   "SUNKEN BAY"
    };
    g_world.island_count = WORLD_MAX_ISLANDS;
    for (int ci = 0; ci < WORLD_MAX_CAYS; ci++) {
        WorldPort *c = &g_world.ports[WORLD_MAX_PORTS + ci];
        memset(c, 0, sizeof(*c));
        snprintf(c->name, sizeof(c->name), "%s", k_cays[ci]);
        c->is_port = false;
        float cx = 0, cz = 0;
        for (int tries = 0; tries < 60; tries++) {
            cx = 1400.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_X - 2800.0f));
            cz = 1400.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_Z - 2800.0f));
            bool ok = true;
            for (int j = 0; j < WORLD_MAX_PORTS + ci; j++) {
                float dx = cx - g_world.ports[j].x;
                float dz = cz - g_world.ports[j].z;
                float min_d = g_world.ports[j].radius_m + 1750.0f;
                if (dx * dx + dz * dz < min_d * min_d) { ok = false; break; }
            }
            if (ok) break;
        }
        c->x          = cx;
        c->z          = cz;
        c->radius_m   = 52.0f + (float)(wrng_next(&rng) % 30U);
        c->harbor_ang = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
        c->rot_ang    = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
        c->shape_type = (ci & 1) ? ISL_SHAPE_ATOLL : ISL_SHAPE_HORSESHOE;
        c->faction    = FACTION_PIRATES;
        c->seed       = wrng_next(&rng);
        c->archetype  = (ci & 1) ? 1 : 2;
    }

    Vec3 anc = world_port_anchorage(&g_world.ports[0], 78.0f);
    g_world.px   = anc.x;
    g_world.pz   = anc.z;
    g_world.pyaw = g_world.ports[0].harbor_ang;

    if (player) {
        ShipStyle st = { PAINT_CORSAIR, SAIL_WEATHERED, true, false };
        ship_voxel_build(player, SHIP_BRIGANTINE, &st, true);
        player->pos = v3(g_world.px, 0.0f, g_world.pz);
        player->yaw = g_world.pyaw;
    }

    for (int i = 0; i < WORLD_MAX_FLEETS; i++) {
        spawn_overworld_fleet(i, &rng);
    }

    for (int s = 0; s < WORLD_MAX_STORMS; s++) {
        g_world.storms[s].x  = 2200.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_X - 4400.0f));
        g_world.storms[s].z  = 2000.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_Z - 4000.0f));
        g_world.storms[s].vx = -22.0f - (float)(wrng_next(&rng) % 14U);
        g_world.storms[s].vz = ((float)(wrng_next(&rng) % 20U) - 10.0f);
        g_world.storms[s].radius_m = 950.0f + (float)(wrng_next(&rng) % 450U);
    }

    /* ==================== POPULATE PERSISTENT CARIBBEAN ECOLOGY ==================== */
    /* 1. 6 Rare Deep-Ocean Humpback Whale Migration Pods (> 650m from all islands!) */
    for (int i = 0; i < WORLD_MAX_WHALES; i++) {
        WorldWhalePod *wp = &g_world.whales[i];
        float wx = 4000.0f, wz = 4000.0f;
        for (int tries = 0; tries < 40; tries++) {
            wx = 1800.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_X - 3600.0f));
            wz = 1800.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_Z - 3600.0f));
            if (point_clear_of_islands(wx, wz, 650.0f)) break;
        }
        wp->active      = true;
        wp->rewarded    = false;
        wp->x           = wx;
        wp->z           = wz;
        wp->yaw         = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
        wp->speed       = 2.2f + (float)(wrng_next(&rng) % 10U) * 0.12f;
        wp->cycle_phase = (float)(wrng_next(&rng) % 240U) * 0.1f;
    }

    /* 2. 10 Persistent Coastal-Channel Dolphin Pods (warm straits near islands!) */
    for (int i = 0; i < WORLD_MAX_DOLPHINS; i++) {
        WorldDolphinPod *dp = &g_world.dolphins[i];
        int isl = (i * 3 + (int)(wrng_next(&rng) % 3U)) % g_world.island_count;
        const WorldPort *p = &g_world.ports[isl];
        float ang = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
        float dist = p->radius_m * 1.45f + 220.0f + (float)(wrng_next(&rng) % 260U);
        dp->active   = true;
        dp->home_x   = clampf(p->x + sinf(ang) * dist, 700.0f, WORLD_SIZE_X - 700.0f);
        dp->home_z   = clampf(p->z + cosf(ang) * dist, 700.0f, WORLD_SIZE_Z - 700.0f);
        dp->x        = dp->home_x;
        dp->z        = dp->home_z;
        dp->angle    = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
        dp->radius   = 90.0f + (float)(wrng_next(&rng) % 80U);
        dp->cooldown = 0.0f;
    }

    /* 3. 12 Persistent Coastal Fishing Banks & Silver Shoals */
    for (int i = 0; i < WORLD_MAX_SHOALS; i++) {
        WorldFishBank *fb = &g_world.shoals[i];
        int isl = (i * 2 + 1) % g_world.island_count;
        const WorldPort *p = &g_world.ports[isl];
        float ang = p->harbor_ang + 0.85f + (float)(wrng_next(&rng) % 200U) * 0.02f;
        float dist = world_island_coast_r(p, ang) + 145.0f + (float)(wrng_next(&rng) % 210U);
        fb->active = true;
        fb->x = clampf(p->x + sinf(ang) * dist, 600.0f, WORLD_SIZE_X - 600.0f);
        fb->z = clampf(p->z + cosf(ang) * dist, 600.0f, WORLD_SIZE_Z - 600.0f);
        fb->depleted_until_day = 0;
    }

    /* 4. 14 Persistent Reef Shipwrecks (Uncharted Cays/Atolls + notorious headlands) & Open-Sea Flotsam! */
    int wi = 0;
    for (int ci = 0; ci < WORLD_MAX_CAYS && wi < 8; ci++) {
        /* 6 Uncharted Cays get guaranteed dramatic coral reef shipwrecks! */
        if ((ci & 1) != 0 && wi >= 6) continue;
        int isl = WORLD_MAX_PORTS + ci;
        const WorldPort *p = &g_world.ports[isl];
        float w_ang = p->harbor_ang + 0.78f;
        float wr = world_island_coast_r(p, w_ang) + 20.0f;
        WorldWreckSite *w = &g_world.wrecks[wi++];
        w->active        = true;
        w->is_reef_wreck = true;
        w->looted        = false;
        w->island_idx    = isl;
        w->x             = p->x + sinf(w_ang) * wr;
        w->z             = p->z + cosf(w_ang) * wr;
        w->yaw           = w_ang + 1.1f;
        w->gold_val      = 115 + (int)(wrng_next(&rng) % 65U);
        w->good_id       = (int)(wrng_next(&rng) % GOOD_COUNT);
        w->good_qty      = 4 + (int)(wrng_next(&rng) % 4U);
    }
    /* Remaining 6 slots: open-sea sunken/drifting flotsam scattered along trade routes */
    while (wi < WORLD_MAX_WRECKS) {
        WorldWreckSite *w = &g_world.wrecks[wi++];
        float fx = 5000.0f, fz = 5000.0f;
        for (int tries = 0; tries < 30; tries++) {
            fx = 1600.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_X - 3200.0f));
            fz = 1600.0f + (float)(wrng_next(&rng) % (uint32_t)(WORLD_SIZE_Z - 3200.0f));
            if (point_clear_of_islands(fx, fz, 260.0f)) break;
        }
        w->active        = true;
        w->is_reef_wreck = false;
        w->looted        = false;
        w->island_idx    = -1;
        w->x             = fx;
        w->z             = fz;
        w->yaw           = (float)(wrng_next(&rng) % 360U) * (PI_F / 180.0f);
        w->gold_val      = 65 + (int)(wrng_next(&rng) % 85U);
        w->good_id       = (int)(wrng_next(&rng) % GOOD_COUNT);
        w->good_qty      = 3 + (int)(wrng_next(&rng) % 4U);
    }
}

int world_find_nearest_port(float x, float z, float max_dist_m, float *out_dist_m) {
    int best = -1;
    float best_d2 = max_dist_m * max_dist_m;
    for (int i = 0; i < g_world.port_count; i++) {
        float dx = x - g_world.ports[i].x;
        float dz = z - g_world.ports[i].z;
        float d2 = dx * dx + dz * dz;
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    if (best >= 0 && out_dist_m) *out_dist_m = sqrtf(best_d2);
    return best;
}

int world_find_dockable_port(float x, float z) {
    for (int i = 0; i < g_world.port_count; i++) {
        const WorldPort *p = &g_world.ports[i];
        float dx = x - p->x;
        float dz = z - p->z;
        float ang = atan2f(dx, dz);
        float dock_r = world_island_coast_r(p, ang) + 155.0f;
        if (dx * dx + dz * dz <= dock_r * dock_r) return i;
    }
    return -1;
}

int world_update_sim(float dt, float speed_mult, float steer, float throttle,
                     bool move_player, const VoxelShip *player) {
    /* 1. Continuous 24-Hour Solar/Lunar Clock!
     * 3D Direct-Sail (speed_mult=1): 24h in ~7.5 real minutes (~0.053 hrs/sec)
     * Scrolling Overworld (speed_mult=38): 24h in ~16 seconds (~1.5 hrs/sec) */
    float hrs_per_sec = move_player ? 1.45f : 0.053f;
    g_world.time_of_day += dt * hrs_per_sec;
    while (g_world.time_of_day >= 24.0f) {
        g_world.time_of_day -= 24.0f;
        g_world.day++;
        if (g_world.day > 30) {
            g_world.day = 1;
            g_world.month++;
            if (g_world.month > 12) { g_world.month = 1; g_world.year++; }
            uint32_t rng = (uint32_t)(g_world.year * 997 + g_world.month * 37 + g_world.gold);
            for (int i = 0; i < g_world.port_count; i++) populate_port_economy(&g_world.ports[i], &rng);
        }
    }

    /* 2. Shifting Caribbean Trade Winds */
    g_world.wind_timer += dt * (move_player ? 1.0f : 0.25f);
    if (g_world.wind_timer > 18.0f) {
        g_world.wind_timer = 0.0f;
        g_world.wind_yaw += ((float)(rand() % 100) - 50.0f) * 0.008f;
    }

    /* 3. Player Overworld Sailing (with exact non-circular coastline deflection!) */
    if (move_player) {
        g_world.pyaw += steer * 3.1f * dt;
        while (g_world.pyaw >  PI_F) g_world.pyaw -= TWO_PI_F;
        while (g_world.pyaw < -PI_F) g_world.pyaw += TWO_PI_F;

        float base_mps = 8.8f;
        if (player) {
            int gt = 0, ct = 0;
            ship_class_stats(player->ship_class, &gt, &ct, &base_mps);
            if (player->style.copper_bottom) base_mps *= 1.14f;
        }
        float rel_w = fabsf(g_world.pyaw - g_world.wind_yaw);
        while (rel_w > PI_F) rel_w = fabsf(rel_w - TWO_PI_F);
        float wind_mult = (rel_w < 0.7f) ? 0.78f : ((rel_w > 2.2f) ? 1.18f : 1.05f);

        float spd = base_mps * speed_mult * wind_mult * clampf(throttle, 0.0f, 1.0f);
        float nx = clampf(g_world.px + sinf(g_world.pyaw) * spd * dt, 260.0f, WORLD_SIZE_X - 260.0f);
        float nz = clampf(g_world.pz + cosf(g_world.pyaw) * spd * dt, 260.0f, WORLD_SIZE_Z - 260.0f);

        for (int i = 0; i < g_world.island_count; i++) {
            float dx = nx - g_world.ports[i].x;
            float dz = nz - g_world.ports[i].z;
            float max_b = g_world.ports[i].radius_m * 1.6f + 30.0f;
            if (dx * dx + dz * dz < max_b * max_b) {
                float ang = atan2f(dx, dz);
                float min_r = world_island_coast_r(&g_world.ports[i], ang) + 26.0f;
                float d2 = dx * dx + dz * dz;
                if (d2 < min_r * min_r && d2 > 0.01f) {
                    float d = sqrtf(d2);
                    nx = g_world.ports[i].x + (dx / d) * min_r;
                    nz = g_world.ports[i].z + (dz / d) * min_r;
                }
            }
        }
        g_world.px = nx;
        g_world.pz = nz;
    }

    /* 4. Roaming Tropical Storms + Smooth Distance-Driven Storm Intensity (0.0 -> 1.0)! */
    g_world.squall_phase += dt * (move_player ? 0.06f : 0.008f);
    float ambient_squall = clampf((sinf(g_world.squall_phase) * 0.5f + 0.5f - 0.72f) * 1.35f, 0.0f, 0.38f);
    float target_storm = ambient_squall;

    for (int s = 0; s < WORLD_MAX_STORMS; s++) {
        WorldStorm *st = &g_world.storms[s];
        st->x += st->vx * (speed_mult * 0.10f) * dt;
        st->z += st->vz * (speed_mult * 0.10f) * dt;
        if (st->x < -600.0f) st->x = WORLD_SIZE_X + 500.0f;
        if (st->x > WORLD_SIZE_X + 600.0f) st->x = -500.0f;
        if (st->z < 500.0f || st->z > WORLD_SIZE_Z - 500.0f) st->vz = -st->vz;

        float dx = g_world.px - st->x;
        float dz = g_world.pz - st->z;
        float dist = sqrtf(dx * dx + dz * dz);
        /* Outer cloud band begins at 2.1*radius and ramps smoothly to 1.0 inside the hurricane eye! */
        float outer = st->radius_m * 2.15f;
        float inner = st->radius_m * 0.65f;
        if (dist < outer) {
            float si = clampf((outer - dist) / (outer - inner + 1.0f), 0.0f, 1.0f);
            si = si * si * (3.0f - 2.0f * si); /* Smoothstep transition */
            if (si > target_storm) target_storm = si;
        }
    }
    /* Smooth exponential inertia so weather never snaps abruptly */
    float blend = clampf(dt * (move_player ? 1.8f : 0.35f), 0.0f, 1.0f);
    g_world.storm_intensity += (target_storm - g_world.storm_intensity) * blend;
    g_world.in_storm = (g_world.storm_intensity > 0.55f);

    /* Safe Harbor Zone check */
    bool in_safe_harbor = false;
    for (int p = 0; p < g_world.port_count; p++) {
        float dx = g_world.px - g_world.ports[p].x;
        float dz = g_world.pz - g_world.ports[p].z;
        float safe_r = g_world.ports[p].radius_m * 1.45f + 240.0f;
        if (dx * dx + dz * dz < safe_r * safe_r) { in_safe_harbor = true; break; }
    }

    /* 4.5 Persistent Marine Wildlife Migration (Whale Pods & Coastal Dolphin Pods!) */
    for (int i = 0; i < WORLD_MAX_WHALES; i++) {
        WorldWhalePod *wp = &g_world.whales[i];
        if (!wp->active) continue;
        wp->cycle_phase += dt * (move_player ? 2.5f : 1.0f);
        if (wp->cycle_phase >= 24.0f) wp->cycle_phase -= 24.0f;

        float nx = wp->x + sinf(wp->yaw) * wp->speed * (move_player ? speed_mult * 0.14f : 1.0f) * dt;
        float nz = wp->z + cosf(wp->yaw) * wp->speed * (move_player ? speed_mult * 0.14f : 1.0f) * dt;
        if (nx < 1200.0f || nx > WORLD_SIZE_X - 1200.0f ||
            nz < 1200.0f || nz > WORLD_SIZE_Z - 1200.0f ||
            !point_clear_of_islands(nx, nz, 480.0f)) {
            wp->yaw += 0.85f * dt + 0.55f;
        } else {
            wp->x = nx;
            wp->z = nz;
        }
        /* Reset ambergris discovery once whale pod migrates > 1.8 km away */
        if (wp->rewarded) {
            float dx = wp->x - g_world.px, dz = wp->z - g_world.pz;
            if (dx * dx + dz * dz > 1800.0f * 1800.0f) wp->rewarded = false;
        }
    }
    for (int i = 0; i < WORLD_MAX_DOLPHINS; i++) {
        WorldDolphinPod *dp = &g_world.dolphins[i];
        if (!dp->active) continue;
        if (dp->cooldown > 0.0f) dp->cooldown -= dt;
        dp->angle += 0.045f * (move_player ? 4.0f : 1.0f) * dt;
        dp->x = dp->home_x + cosf(dp->angle) * dp->radius;
        dp->z = dp->home_z + sinf(dp->angle) * dp->radius;
    }

    /* 5. Autonomous Caribbean Fleets */
    int hailed_fleet = -1;
    uint32_t rng = (uint32_t)(g_world.day * 7919 + g_world.month * 313 + (int)g_world.px);

    for (int i = 0; i < WORLD_MAX_FLEETS; i++) {
        OverworldFleet *f = &g_world.fleets[i];
        if (!f->active) {
            if ((wrng_next(&rng) % 600U) == 0) spawn_overworld_fleet(i, &rng);
            continue;
        }
        if (f->cooldown > 0.0f) f->cooldown -= dt;
        if (i == g_world.active_fleet_idx) continue;

        bool hostile = world_is_fleet_hostile(f);
        float pdx = g_world.px - f->x;
        float pdz = g_world.pz - f->z;
        float pd2 = pdx * pdx + pdz * pdz;

        float tx = g_world.ports[f->dst_port].x;
        float tz = g_world.ports[f->dst_port].z;

        bool chasing = false;
        if (hostile && !in_safe_harbor && f->cooldown <= 0.0f && pd2 < 780.0f * 780.0f &&
            (f->kind == FLEET_PIRATE_RAIDER || f->kind == FLEET_NAVAL_PATROL)) {
            tx = g_world.px;
            tz = g_world.pz;
            chasing = true;
        }

        float ddx = tx - f->x;
        float ddz = tz - f->z;
        float dist = sqrtf(ddx * ddx + ddz * ddz + 0.01f);

        if (!chasing && dist < g_world.ports[f->dst_port].radius_m * 1.5f + 220.0f) {
            f->src_port = f->dst_port;
            f->dst_port = (f->dst_port + 1 + (int)(wrng_next(&rng) % (uint32_t)(g_world.port_count - 1))) % g_world.port_count;
        } else {
            float want_yaw = atan2f(ddx, ddz);
            float err = want_yaw - f->yaw;
            while (err >  PI_F) err -= TWO_PI_F;
            while (err < -PI_F) err += TWO_PI_F;
            f->yaw += clampf(err * 2.4f * dt, -0.35f, 0.35f);

            float fspd = f->speed_mps * speed_mult * (chasing ? 0.90f : 0.68f);
            float fnx = clampf(f->x + sinf(f->yaw) * fspd * dt, 300.0f, WORLD_SIZE_X - 300.0f);
            float fnz = clampf(f->z + cosf(f->yaw) * fspd * dt, 300.0f, WORLD_SIZE_Z - 300.0f);

            for (int p = 0; p < g_world.island_count; p++) {
                float ix = fnx - g_world.ports[p].x;
                float iz = fnz - g_world.ports[p].z;
                float mr = g_world.ports[p].radius_m * 1.5f + 90.0f;
                float id2 = ix * ix + iz * iz;
                if (id2 < mr * mr && id2 > 0.01f) {
                    float id = sqrtf(id2);
                    fnx = g_world.ports[p].x + (ix / id) * mr;
                    fnz = g_world.ports[p].z + (iz / id) * mr;
                }
            }
            f->x = fnx;
            f->z = fnz;
        }

        if (move_player && !in_safe_harbor && f->cooldown <= 0.0f && hailed_fleet < 0) {
            float hit_r = hostile ? 130.0f : 105.0f;
            float rx = g_world.px - f->x;
            float rz = g_world.pz - f->z;
            if (rx * rx + rz * rz < hit_r * hit_r) {
                if (hostile || throttle > 0.2f) hailed_fleet = i;
            }
        }
    }

    return hailed_fleet;
}

void world_on_attack_faction(FactionId victim, bool sunk_or_captured) {
    int pen = sunk_or_captured ? 14 : 6;
    if (victim >= 0 && victim < FACTION_COUNT) {
        g_world.rep[victim] = clampi(g_world.rep[victim] - pen, -100, 100);
        if (g_world.marque_faction == (int)victim && g_world.rep[victim] < -15) {
            g_world.marque_faction = -1;
        }
    }
    if (victim == FACTION_SPAIN) {
        g_world.rep[FACTION_ENGLAND] = clampi(g_world.rep[FACTION_ENGLAND] + 5, -100, 100);
        g_world.rep[FACTION_PIRATES] = clampi(g_world.rep[FACTION_PIRATES] + 6, -100, 100);
    } else if (victim == FACTION_PIRATES) {
        for (int f = 0; f < 4; f++) g_world.rep[f] = clampi(g_world.rep[f] + 4, -100, 100);
    }
    int tot = g_world.ships_sunk + g_world.prizes_captured * 2;
    g_world.rank = clampi(tot / 3, 0, 6);
}

void world_get_rumor(int port_idx, char *out_buf, int cap) {
    if (!out_buf || cap < 16) return;
    if (g_world.fleets[0].active && (rand() % 2) == 0) {
        int dst = clampi(g_world.fleets[0].dst_port, 0, g_world.port_count - 1);
        snprintf(out_buf, (size_t)cap, "SPANISH SILVER TRAIN BOUND FOR %s!", g_world.ports[dst].name);
        return;
    }
    int best_g = 0, best_p = 0, best_diff = -999;
    int pi = clampi(port_idx, 0, g_world.port_count - 1);
    for (int g = 0; g < GOOD_COUNT; g++) {
        int buy = g_world.ports[pi].prices[g];
        for (int j = 0; j < g_world.port_count; j++) {
            if (j == pi) continue;
            int diff = g_world.ports[j].prices[g] - buy;
            if (diff > best_diff) { best_diff = diff; best_g = g; best_p = j; }
        }
    }
    snprintf(out_buf, (size_t)cap, "HAUL %s TO %s FOR +%dG EACH!",
             good_name((GoodId)best_g), g_world.ports[best_p].name, best_diff);
}

/* ==================== ATOMIC FAT32 CAREER SAVE & LOAD (v3: 24km + 24h Clock) ==================== */
#define SAVE_MAGIC 0x43505333U  /* "CPS3" */

typedef struct {
    uint32_t    magic;
    uint32_t    world_seed;
    int32_t     day, month, year;
    float       time_of_day;
    float       px, pz, pyaw, wind_yaw;
    int32_t     gold;
    int32_t     cargo[GOOD_COUNT];
    int32_t     rep[FACTION_COUNT];
    int32_t     marque_faction;
    int32_t     rank;
    int32_t     ships_sunk;
    int32_t     prizes_captured;
    int32_t     ship_class;
    int32_t     paint;
    int32_t     sail_tint;
    int32_t     copper_bottom;
    int32_t     reinforced_hull;
    float       hull_hp;
    int32_t     crew;
    int32_t     saved_music_mode;
    int32_t     saved_res_mode;
    int32_t     saved_weather_mode;
    int32_t     saved_bloom;
    uint32_t    checksum;
} CareerSaveV3;

static uint32_t calc_save_crc(const CareerSaveV3 *s) {
    const uint8_t *p = (const uint8_t *)s;
    size_t n = sizeof(*s) - sizeof(s->checksum);
    uint32_t h = 2166136261U;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619U; }
    return h;
}

static const char *career_dir(void) {
#ifdef RETROFW
    return "/media/RETROFW/.spanish-main";
#else
    return "build";
#endif
}

static FILE *open_career_read(void) {
    char p[128];
    snprintf(p, sizeof(p), "%s/career.sav", career_dir());
    FILE *fp = fopen(p, "rb");
#ifdef RETROFW
    if (!fp) fp = fopen("/media/RETROFW/.corsair-plus/career.sav", "rb");
#endif
    return fp;
}

bool world_has_saved_career(char *summary_buf, int summary_cap) {
    FILE *fp = open_career_read();
    if (!fp) return false;
    CareerSaveV3 s;
    bool ok = (fread(&s, sizeof(s), 1, fp) == 1);
    fclose(fp);
    if (!ok || s.magic != SAVE_MAGIC || s.checksum != calc_save_crc(&s)) return false;
    if (summary_buf && summary_cap > 0) {
        snprintf(summary_buf, (size_t)summary_cap, "%s  %dG  %d/%d",
                 ship_class_name((ShipClassId)clampi(s.ship_class, 0, SHIP_CLASS_COUNT - 1)),
                 s.gold, s.month, s.year);
    }
    return true;
}

bool world_save_career(const VoxelShip *player) {
    const char *dir = career_dir();
    mkdir(dir, 0755);
    char tmp_path[128], final_path[128];
    snprintf(tmp_path, sizeof(tmp_path), "%s/career.sav.tmp", dir);
    snprintf(final_path, sizeof(final_path), "%s/career.sav", dir);

    CareerSaveV3 s;
    memset(&s, 0, sizeof(s));
    s.magic           = SAVE_MAGIC;
    s.world_seed      = g_world.world_seed;
    s.day             = g_world.day;
    s.month           = g_world.month;
    s.year            = g_world.year;
    s.time_of_day     = g_world.time_of_day;
    s.px              = g_world.px;
    s.pz              = g_world.pz;
    s.pyaw            = g_world.pyaw;
    s.wind_yaw        = g_world.wind_yaw;
    s.gold            = g_world.gold;
    for (int i = 0; i < GOOD_COUNT; i++)    s.cargo[i] = g_world.cargo[i];
    for (int i = 0; i < FACTION_COUNT; i++) s.rep[i]   = g_world.rep[i];
    s.marque_faction  = g_world.marque_faction;
    s.rank            = g_world.rank;
    s.ships_sunk      = g_world.ships_sunk;
    s.prizes_captured = g_world.prizes_captured;
    if (player) {
        s.ship_class      = (int32_t)player->ship_class;
        s.paint           = (int32_t)player->style.paint;
        s.sail_tint       = (int32_t)player->style.sail_tint;
        s.copper_bottom   = player->style.copper_bottom ? 1 : 0;
        s.reinforced_hull = player->style.reinforced_hull ? 1 : 0;
        s.hull_hp         = player->hull_hp;
        s.crew            = player->crew;
    }
    s.saved_music_mode   = g_world.saved_music_mode;
    s.saved_res_mode     = g_world.saved_res_mode;
    s.saved_weather_mode = g_world.saved_weather_mode;
    s.saved_bloom        = g_world.saved_bloom;
    s.checksum = calc_save_crc(&s);

    FILE *fp = fopen(tmp_path, "wb");
    if (!fp) return false;
    bool ok = (fwrite(&s, sizeof(s), 1, fp) == 1);
    fflush(fp);
    fsync(fileno(fp));
    fclose(fp);
    if (!ok) { unlink(tmp_path); return false; }
    return (rename(tmp_path, final_path) == 0);
}

bool world_load_career(VoxelShip *player) {
    FILE *fp = open_career_read();
    if (!fp) return false;
    CareerSaveV3 s;
    bool ok = (fread(&s, sizeof(s), 1, fp) == 1);
    fclose(fp);
    if (!ok || s.magic != SAVE_MAGIC || s.checksum != calc_save_crc(&s)) return false;

    world_init(s.world_seed, player);
    g_world.day               = clampi(s.day, 1, 30);
    g_world.month             = clampi(s.month, 1, 12);
    g_world.year              = (s.year >= 1660) ? s.year : 1670;
    g_world.time_of_day       = clampf(s.time_of_day, 0.0f, 23.99f);
    g_world.px                = clampf(s.px, 260.0f, WORLD_SIZE_X - 260.0f);
    g_world.pz                = clampf(s.pz, 260.0f, WORLD_SIZE_Z - 260.0f);
    g_world.pyaw              = s.pyaw;
    g_world.wind_yaw          = s.wind_yaw;
    g_world.gold              = (s.gold >= 0) ? s.gold : 650;
    for (int i = 0; i < GOOD_COUNT; i++)    g_world.cargo[i] = clampi(s.cargo[i], 0, 500);
    for (int i = 0; i < FACTION_COUNT; i++) g_world.rep[i]   = clampi(s.rep[i], -100, 100);
    g_world.marque_faction    = clampi(s.marque_faction, -1, FACTION_COUNT - 1);
    g_world.rank              = clampi(s.rank, 0, 6);
    g_world.ships_sunk        = s.ships_sunk;
    g_world.prizes_captured   = s.prizes_captured;
    g_world.saved_music_mode  = s.saved_music_mode;
    g_world.saved_res_mode    = s.saved_res_mode;
    g_world.saved_weather_mode= s.saved_weather_mode;
    g_world.saved_bloom       = s.saved_bloom;

    if (player) {
        ShipStyle st = {
            (HullPaint)clampi(s.paint, 0, PAINT_COUNT - 1),
            (SailTint)clampi(s.sail_tint, 0, SAIL_TINT_COUNT - 1),
            s.copper_bottom != 0,
            s.reinforced_hull != 0
        };
        ShipClassId cls = (ShipClassId)clampi(s.ship_class, 0, SHIP_CLASS_COUNT - 1);
        ship_voxel_build(player, cls, &st, true);
        if (s.hull_hp > 1.0f && s.hull_hp <= player->max_hull_hp) player->hull_hp = s.hull_hp;
        if (s.crew > 0 && s.crew <= player->max_crew) player->crew = s.crew;
        player->pos = v3(g_world.px, 0.0f, g_world.pz);
        player->yaw = g_world.pyaw;
    }
    return true;
}
