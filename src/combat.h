#ifndef CORSAIR_COMBAT_H
#define CORSAIR_COMBAT_H

#include "math3d.h"
#include "raster3d.h"
#include "ship_voxel.h"
#include "world.h"

#define MAX_SCENE_SHIPS 8  /* ships[0] = player; ships[1..7] = AI enemies, convoys & allies! */
#define MAX_LOOT_CRATES 16

typedef enum {
    AI_FRIGATE_HUNTER = 0,
    AI_TREASURE_MERCHANT,
    AI_PIRATE_BRAWLER,
    AI_MORTAR_KETCH,
    AI_TYPE_COUNT
} AiPersonality;

typedef enum {
    LOOT_GOLD = 0,
    LOOT_TIMBER,
    LOOT_RUM
} LootKind;

typedef struct {
    bool     active;
    Vec3     pos;
    float    yaw;
    float    life;
    LootKind kind;
    int      amount;
} LootCrate;

typedef struct {
    AiPersonality personality;
    float         fire_cd;
    float         tack_timer;
    float         tack_dir;     /* -1 or +1 committed upwind zigzag tack */
    int           escort_idx;   /* ship index being escorted, or -1 */
    bool          passive;      /* Neutral passing ship in 3D Direct-Sail (turns hostile if fired upon!) */
} ShipAiSlot;

typedef struct {
    int        wave;
    int        gold;
    int        ships_sunk;
    int        prizes_captured;
    int        target_idx;      /* Currently locked enemy ship index in ships[1..7] (or -1) */
    int        alive_enemies;
    float      respawn_timer;
    bool       in_arc_port;
    bool       in_arc_stbd;
    bool       open_world_mode; /* True in Phase 3 Caribbean campaign (disables endless waves) */
    bool       encounter_cleared;
    FactionId  encounter_faction;
    GoodId     encounter_good;
    int        encounter_gold;
    ShipAiSlot ai[MAX_SCENE_SHIPS];
    LootCrate  loot[MAX_LOOT_CRATES];
} CombatState;

extern CombatState g_combat;

void combat_init(void);

/* Clear all AI ships & floating loot crates (for peaceful harbors / state transitions) */
void combat_clear_enemies(VoxelShip *ships, int max_ships);

/* Spawn next encounter wave (used in host showcase / skirmish) */
void combat_spawn_wave(VoxelShip *ships, int max_ships, Vec3 island_pos, float island_radius);

/* Spawn an open-world fleet into 3D (at_world_pos=true for seamless 3D horizon streaming, false for Spyglass ATTACK!) */
void combat_spawn_overworld_encounter(VoxelShip *ships, int max_ships, const OverworldFleet *fleet,
                                      Vec3 island_pos, float island_radius, bool at_world_pos, bool passive);

void combat_spawn_loot_burst(Vec3 pos, int count, int gold_bonus);

/* Steer & fire for AI ship idx inside the multi-ship fleet */
float combat_update_ai_ship(VoxelShip *ships, int ship_count, int idx,
                            Vec3 island_pos, float island_radius, float dt);

/* Update collisions/ramming, hit events, floating loot, target lock & wave respawn */
const char *combat_update_fleet(VoxelShip *ships, int ship_count, Vec3 island_pos, float island_radius,
                                float dt, char *toast_buf, int toast_cap);

/* Returns index of boardable surrendered enemy within 19m, or -1 */
int combat_find_boardable(const VoxelShip *ships, int ship_count);

/* Board & capture the nearest surrendered enemy ship */
bool combat_try_board(VoxelShip *ships, int ship_count, char *toast_buf, int toast_cap);

/* Cycle manual target lock across active enemies */
void combat_cycle_target(const VoxelShip *ships, int ship_count);

/* Render floating crates & live ballistic-range broadside aiming arcs */
void combat_render(R3DTarget *t, const Camera3D *cam, const VoxelShip *ships, int ship_count);

#endif /* CORSAIR_COMBAT_H */
