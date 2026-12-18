#ifndef CORSAIR_WORLD_H
#define CORSAIR_WORLD_H

#include <stdint.h>
#include <stdbool.h>
#include "ship_voxel.h"

/* Unified 24 km x 16 km Realistic Open-World Caribbean (exact 3D meters shared by Direct-Sail & Overworld!) */
#define WORLD_SIZE_X       24000.0f
#define WORLD_SIZE_Z       16000.0f
#define WORLD_MAX_PORTS       20
#define WORLD_MAX_CAYS        12
#define WORLD_MAX_ISLANDS     (WORLD_MAX_PORTS + WORLD_MAX_CAYS)
#define WORLD_MAX_FLEETS      32
#define WORLD_MAX_STORMS       6

typedef enum {
    FACTION_ENGLAND = 0,
    FACTION_SPAIN,
    FACTION_FRANCE,
    FACTION_HOLLAND,
    FACTION_PIRATES,
    FACTION_COUNT
} FactionId;

typedef enum {
    GOOD_SUGAR = 0,
    GOOD_RUM,
    GOOD_TOBACCO,
    GOOD_TIMBER,
    GOOD_SPICES,
    GOOD_SILK,
    GOOD_COUNT
} GoodId;

typedef enum {
    FLEET_MERCHANT = 0,
    FLEET_SILVER_TRAIN,
    FLEET_NAVAL_PATROL,
    FLEET_PIRATE_RAIDER
} FleetKind;

/* 5 Distinct Non-Circular Island Morphologies (shared identically by 3D terrain, collision & Overworld!) */
typedef enum {
    ISL_SHAPE_RIDGE = 0,      /* Elongated 1.7:1 mountain spine (Havana, St. Domingue, Vera Cruz) */
    ISL_SHAPE_HORSESHOE,      /* Dramatic C-shaped bay wrapping a turquoise lagoon (Tortuga, Belize) */
    ISL_SHAPE_TWIN_SADDLE,    /* Two mountain lobes joined by a sandy palm isthmus (Port Royal, Martinique) */
    ISL_SHAPE_CITADEL,        /* Angular cliff promontory & rocky bastion (Cartagena, San Juan) */
    ISL_SHAPE_ATOLL,          /* Low sandy coral crescent reef & shallow lagoon (Nassau, Curacao, Cays) */
    ISL_SHAPE_COUNT
} IslandShapeType;

typedef struct {
    char            name[20];
    bool            is_port;         /* true = Named Harbor Port (0..19); false = Uncharted Cay (20..31) */
    float           x, z;            /* Unified 3D world meters [0..WORLD_SIZE_X] x [0..WORLD_SIZE_Z] */
    float           radius_m;        /* Base island scale: 52m cay .. 230m imperial capital! */
    float           harbor_ang;      /* Compass angle facing sheltered harbor bay, fortress & lighthouse */
    float           rot_ang;         /* Orientation of ridge/horseshoe/saddle silhouette */
    IslandShapeType shape_type;      /* 0..4 distinct non-circular morphology */
    FactionId       faction;
    uint32_t        seed;            /* Deterministic 3D terrain seed */
    int             archetype;       /* Biome palette: 0=Volcanic, 1=Coral Atoll, 2=Pirate Cove, 3=Citadel */
    int             wealth;          /* 1..3 */
    int             prices[GOOD_COUNT];
    int             stock[GOOD_COUNT];
    int             recruits;
} WorldPort;

typedef struct {
    bool      active;
    FleetKind kind;
    FactionId faction;
    float     x, z;            /* Unified 3D world meters */
    float     yaw;             /* Standard 3D compass yaw: 0=+Z(N), +PI/2=+X(E) */
    float     speed_mps;       /* Base 3D sailing speed in m/s (6.2..10.5 m/s) */
    int       src_port;
    int       dst_port;
    int       ship_count;      /* 1..3 ships in this fleet */
    ShipClassId lead_class;
    char      name[24];
    int       gold_cargo;
    GoodId    main_good;
    int       good_qty;
    float     cooldown;        /* Grace period after passing/fleeing (seconds) */
} OverworldFleet;

typedef struct {
    float x, z;
    float vx, vz;
    float radius_m;
} WorldStorm;

#define WORLD_MAX_WHALES   6
#define WORLD_MAX_DOLPHINS 10
#define WORLD_MAX_SHOALS   12
#define WORLD_MAX_WRECKS   14

typedef struct {
    bool  active;
    bool  rewarded;
    float x, z;
    float yaw;
    float speed;
    float cycle_phase;   /* Continuous 0..24s natural swim -> spout -> breach -> fluke dive cycle */
} WorldWhalePod;

typedef struct {
    bool  active;
    float home_x, home_z;
    float x, z;
    float angle;
    float radius;
    float cooldown;      /* Rest after riding player's bow wave */
} WorldDolphinPod;

typedef struct {
    bool  active;
    float x, z;
    int   depleted_until_day; /* Restocks naturally 2 in-game days after fished */
} WorldFishBank;

typedef struct {
    bool  active;
    bool  is_reef_wreck;
    bool  looted;
    int   island_idx;
    float x, z;
    float yaw;
    int   gold_val;
    int   good_id;
    int   good_qty;
} WorldWreckSite;

typedef struct {
    uint32_t  world_seed;      /* 0 = Historical Caribbean 1670; >0 = Uncharted Seas seed */
    int       day;             /* 1..30 */
    int       month;           /* 1..12 */
    int       year;            /* 1670+ */
    float     time_of_day;     /* Continuous 24-hour Caribbean clock [0.0 .. 24.0) */

    /* Unified Player World Position & Compass Heading (identical in 3D Direct-Sail & Overworld!) */
    float     px, pz;
    float     pyaw;
    float     wind_yaw;
    float     wind_timer;

    /* Gradual Dynamic Weather State (0.0 = fair trade breeze .. 1.0 = full hurricane eye!) */
    float     storm_intensity;
    float     squall_phase;
    bool      in_storm;

    /* Career stats, economy & diplomacy */
    int       gold;
    int       cargo[GOOD_COUNT];
    int       rep[FACTION_COUNT];     /* -100..+100 */
    int       marque_faction;         /* -1 = Freelance Pirate, else FACTION_* */
    int       rank;                   /* 0=Deckhand .. 6=Admiral / Pirate King */
    int       ships_sunk;
    int       prizes_captured;

    /* Active encounter / proximity context */
    int       active_port_idx;
    int       active_fleet_idx;

    /* Live world entities */
    WorldPort       ports[WORLD_MAX_ISLANDS];
    int             port_count;
    int             island_count;
    OverworldFleet  fleets[WORLD_MAX_FLEETS];
    WorldStorm      storms[WORLD_MAX_STORMS];

    /* Persistent World-Populated Marine Ecology & Salvage Sites */
    WorldWhalePod   whales[WORLD_MAX_WHALES];
    WorldDolphinPod dolphins[WORLD_MAX_DOLPHINS];
    WorldFishBank   shoals[WORLD_MAX_SHOALS];
    WorldWreckSite  wrecks[WORLD_MAX_WRECKS];

    /* Persistent user settings */
    int       saved_music_mode;
    int       saved_res_mode;
    int       saved_weather_mode;     /* 0=Dynamic, 1=Noon, 2=Sunset, 3=Night, 4=Hurricane */
    int       saved_bloom;            /* 0/1 */
} WorldState;

extern WorldState g_world;

const char *faction_name(FactionId f);
HullPaint   faction_hull_paint(FactionId f);
const char *good_name(GoodId g);
const char *rank_name(int rank, bool has_marque);

int  ship_class_price(ShipClassId cls);
int  ship_class_cargo_cap(ShipClassId cls);
int  world_cargo_used(void);
int  world_cargo_cap(const VoxelShip *player);

/* Shared deterministic coastline radius at compass angle world_ang (matches 3D terrain, collision & Overworld!) */
float world_island_coast_r(const WorldPort *p, float world_ang);

/* Submerged coral reef strength [0.0=deep water .. 1.0=razor coral shelf] (leaves harbor approach clear!) */
float world_island_reef_strength(const WorldPort *p, float world_ang, float shore_dist);
float world_sample_reef(float wx, float wz, int *out_isl_idx);

/* Maximum reef strength [0..1] a ship class can safely skim before its keel scrapes coral */
float ship_class_reef_limit(ShipClassId cls);

/* Returns true if this fleet's faction is currently hostile to the player */
bool world_is_fleet_hostile(const OverworldFleet *f);

/* Exact 3D anchorage coordinates outside a port's harbor bay (respects shaped coastline!) */
Vec3 world_port_anchorage(const WorldPort *p, float extra_clearance_m);

/* Initialize Historical 1670 20-Port Caribbean (seed==0) or Procedural Uncharted Seas (seed>0) */
void world_init(uint32_t seed, VoxelShip *player);

/* Unified simulation step (advances 24h clock, gradual storm_intensity, trade winds, fleets & optional player) */
int  world_update_sim(float dt, float speed_mult, float steer, float throttle,
                      bool move_player, const VoxelShip *player);

int  world_find_nearest_port(float x, float z, float max_dist_m, float *out_dist_m);
int  world_find_dockable_port(float x, float z);
void world_on_attack_faction(FactionId victim, bool sunk_or_captured);
void world_get_rumor(int port_idx, char *out_buf, int cap);

/* Atomic FAT32 Career Save & Load (/media/RETROFW/.corsair-plus/career.sav) */
bool world_has_saved_career(char *summary_buf, int summary_cap);
bool world_save_career(const VoxelShip *player);
bool world_load_career(VoxelShip *player);

#endif /* CORSAIR_WORLD_H */
