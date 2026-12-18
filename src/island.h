#ifndef CORSAIR_ISLAND_H
#define CORSAIR_ISLAND_H

#include "math3d.h"
#include "raster3d.h"

#define MAX_HORIZON_ISLANDS 4

typedef struct {
    Vec3     pos;
    float    radius;
    float    harbor_ang;  /* Compass angle where the harbor town, fortress & lighthouse sit */
    float    rot_ang;     /* Orientation of elongated ridge / saddle / citadel silhouette */
    int      shape_type;  /* IslandShapeType (0..4) */
    float    height_scale;/* Scales peak height proportionally with island radius (22m..56m!) */
    float    beam_angle;
    bool     visible;
    bool     is_port;     /* true = Harbor Town + Fortress + Lighthouse; false = Wild Uncharted Cay */
    int      world_idx;   /* Index in g_world.ports[], or -1 for standalone skirmish/showcase */
    uint32_t seed;
    int      archetype;   /* 0=Volcanic Bastion, 1=Coral Atoll, 2=Pirate Cove, 3=High Citadel */
    int      faction;     /* FactionId (0..4) for fortress flag colors */
} ScenicIsland;

typedef struct {
    bool     active;
    Vec3     pos;
    float    radius;
    float    peak_h;
    int      archetype;
    uint32_t seed;
} HorizonIsland;

extern ScenicIsland  g_island;
extern HorizonIsland g_horizon_islands[MAX_HORIZON_ISLANDS];

void island_init(Vec3 pos);
void island_init_seeded(Vec3 pos, float radius_m, float harbor_ang, uint32_t seed,
                        int archetype, int faction, bool is_port, bool visible, int world_idx);

/* Stream the closest detailed island + up to 4 distant horizon mountain silhouettes from g_world! */
void island_sync_world(Vec3 player_pos);

void island_update(float dt);
void island_render(R3DTarget *t, const Camera3D *cam);

#endif /* CORSAIR_ISLAND_H */
