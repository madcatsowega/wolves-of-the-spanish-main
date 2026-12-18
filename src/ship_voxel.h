#ifndef CORSAIR_SHIP_VOXEL_H
#define CORSAIR_SHIP_VOXEL_H

#include "math3d.h"
#include "raster3d.h"
#include "ocean.h"

#define SHIP_GX 18
#define SHIP_GY 34
#define SHIP_GZ 48
#define SHIP_CHUNK_SZ 8
#define SHIP_CX ((SHIP_GX + SHIP_CHUNK_SZ - 1) / SHIP_CHUNK_SZ)
#define SHIP_CY ((SHIP_GY + SHIP_CHUNK_SZ - 1) / SHIP_CHUNK_SZ)
#define SHIP_CZ ((SHIP_GZ + SHIP_CHUNK_SZ - 1) / SHIP_CHUNK_SZ)

#define MAX_CHUNK_QUADS 240
#define MAX_SHIP_SAILS 9
#define MAX_SHIP_LANTERNS 6

typedef enum {
    AMMO_ROUND = 0,
    AMMO_CHAIN,
    AMMO_GRAPE,
    AMMO_COUNT
} AmmoType;

typedef enum {
    SHIP_SLOOP = 0,
    SHIP_SCHOONER,
    SHIP_XEBEC,
    SHIP_BRIGANTINE,
    SHIP_FLUYT,
    SHIP_BOMB_KETCH,
    SHIP_CORVETTE,
    SHIP_FRIGATE,
    SHIP_INDIAMAN,
    SHIP_GALLEON,
    SHIP_MANOWAR,
    SHIP_CLASS_COUNT
} ShipClassId;

typedef enum {
    PAINT_CORSAIR = 0,
    PAINT_ROYAL_NAVY,
    PAINT_SPANISH,
    PAINT_FRENCH,
    PAINT_DUTCH,
    PAINT_COUNT
} HullPaint;

typedef enum {
    SAIL_IVORY = 0,
    SAIL_WEATHERED,
    SAIL_CRIMSON,
    SAIL_BLACK,
    SAIL_TINT_COUNT
} SailTint;

typedef struct {
    HullPaint paint;
    SailTint  sail_tint;
    bool      copper_bottom;
    bool      reinforced_hull;
} ShipStyle;

const char *ship_class_name(ShipClassId cls);
void        ship_class_stats(ShipClassId cls, int *out_guns, int *out_crew, float *out_speed);
const char *hull_paint_name(HullPaint p);
const char *sail_tint_name(SailTint t);

typedef enum {
    MAT_EMPTY = 0,
    MAT_COPPER_HULL,
    MAT_OAK_DARK,
    MAT_OAK_MID,
    MAT_DECK_PLANK,
    MAT_OAK_LIGHT,
    MAT_HULL_BLACK,
    MAT_HULL_OCHRE,
    MAT_HULL_BLUE,
    MAT_HULL_GREEN,
    MAT_HULL_CRIMSON,
    MAT_GUNPORT_RED,
    MAT_GOLD_TRIM,
    MAT_CANNON_IRON,
    MAT_CABIN_GLASS,
    MAT_LANTERN_GLOW,
    MAT_RIGGING,
    MAT_CHARRED_WOOD,
    MAT_BURNING_EMBER,
    MAT_COUNT
} VoxelMat;

typedef struct {
    float x[4], y[4], z[4];
    uint8_t ao[4];       /* 120..255 baked ambient occlusion per corner */
    uint8_t face;        /* 0:+X 1:-X 2:+Y 3:-Y 4:+Z 5:-Z */
    uint8_t mat;
    uint8_t shade_var;   /* subtle plank/plate brightness variation */
} VoxelQuad;

typedef struct {
    VoxelQuad quads[MAX_CHUNK_QUADS];
    int quad_count;
    bool dirty;
    Vec3 center;
    float radius;
} ShipChunk;

typedef struct {
    bool active;
    int  mast_idx;       /* 0=mizzen, 1=main, 2=fore, -1=jib */
    bool is_triangular;
    Vec3 top_l, top_r;   /* local-space meters */
    Vec3 bot_l, bot_r;
    float belly_scale;
    bool is_pirate;
} ShipSail;

typedef struct {
    bool detached;
    int  mast_z;         /* voxel Z of mast */
    int  base_y;         /* deck voxel Y */
    int  top_y;
    Vec3 world_pos;
    Vec3 vel;
    float fall_angle;
    float fall_dir;
    float sink_timer;
} MastState;

typedef enum {
    HIT_EV_NONE = 0,
    HIT_EV_RAKING,
    HIT_EV_MAST_SNAP,
    HIT_EV_DECK_FIRE
} HitEventKind;

typedef struct {
    HitEventKind kind;
    bool         victim_is_player;
    char         victim_name[28];
} CombatHitEvent;

typedef struct {
    bool active;
    bool is_ally;
    char name[28];
    uint8_t voxels[SHIP_GY][SHIP_GZ][SHIP_GX];
    ShipChunk chunks[SHIP_CY][SHIP_CZ][SHIP_CX];
    int total_voxels;
    int intact_voxels;

    /* Transform & Gerstner buoyancy physics */
    Vec3  pos;
    float yaw;
    float pitch;
    float roll;
    float pitch_vel;
    float roll_vel;
    float speed;
    float target_speed;
    float sail_furl;     /* 0.0 = furled, 1.0 = full canvas */
    float list_roll;     /* permanent tilt from waterline damage */
    bool  is_pirate;

    /* Pivot in voxel coords (maps to local (0,0,0) at waterline) */
    Vec3  pivot;
    float voxel_size;

    ShipSail sails[MAX_SHIP_SAILS];
    int sail_count;
    uint8_t sail_damage[MAX_SHIP_SAILS];

    Vec3 lantern_local[MAX_SHIP_LANTERNS];
    int  lantern_count;

    MastState masts[3];

    /* Hull footprint & curved sea wake breadcrumbs */
    float length_m;
    float beam_m;
    OceanWakePt wake[OCEAN_WAKE_PTS];
    int   wake_count;
    float wake_timer;
    float bow_spray_cd;

    /* Phase 1 & 2 Ship Class, Visual Style & Combat State */
    ShipClassId ship_class;
    ShipStyle   style;
    float hull_hp;
    float max_hull_hp;
    int   crew;
    int   max_crew;
    int   guns_per_side;
    float reload_port;
    float reload_stbd;
    float base_reload_s;
    AmmoType ammo;
    float gun_elev;      /* 0.0 (flat 18m punch) .. 1.0 (high 65m long-range lob!) */
    float fire_timer;    /* > 0 when deck is ablaze from a lucky critical shot! */
    float wind_eff;      /* 0.18..1.18 point-of-sail multiplier */
    float sail_pct;      /* 0..100% effective sail area */
    bool  surrendered;   /* Struck colors -> white flag, boardable! */
    bool  sinking;
    float sink_timer;
    bool  loot_dropped;
} VoxelShip;

/* Dynamic combat / ocean particles */
void fx_init(void);
void fx_update(float dt, VoxelShip *ships, int ship_count);
bool fx_pop_hit_event(CombatHitEvent *out);
bool fx_fire_broadside(VoxelShip *shooter, bool starboard, AmmoType ammo);
void fx_fire_mortar(Vec3 origin, Vec3 target_pos, bool from_player_team);
void fx_render(R3DTarget *t, const Camera3D *cam);

const char *ammo_type_name(AmmoType a);
void ship_voxel_build(VoxelShip *s, ShipClassId cls, const ShipStyle *style, bool is_player);
void ship_voxel_build_galleon(VoxelShip *s, bool pirate);
void ship_voxel_build_frigate(VoxelShip *s, bool pirate);
void ship_voxel_remesh_dirty(VoxelShip *s);
void ship_voxel_hit_world(VoxelShip *s, Vec3 world_hit, Vec3 shot_vel, AmmoType ammo);
void ship_voxel_blast_world(VoxelShip *s, Vec3 world_hit, float radius_m);

void ship_voxel_update(VoxelShip *s, float dt, float steer_input);
float ship_voxel_sail_integrity(const VoxelShip *s);
float ship_voxel_get_gun_range(const VoxelShip *s);
void ship_voxel_fill_ocean_hints(const VoxelShip *s, OceanShipHint *out);
void ship_voxel_render_reflection(R3DTarget *t, const Camera3D *cam, const VoxelShip *s);
void ship_voxel_render(R3DTarget *t, const Camera3D *cam, const VoxelShip *s);

#endif /* CORSAIR_SHIP_VOXEL_H */
