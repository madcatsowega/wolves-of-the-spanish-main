#ifndef CORSAIR_OCEAN_H
#define CORSAIR_OCEAN_H

#include "math3d.h"
#include "raster3d.h"

#define OCEAN_MAX_SHIPS 8
#define OCEAN_WAKE_PTS  14

typedef struct {
    float x, z;
    float age;     /* 0 = fresh at stern, 1 = faded */
    float speed;
} OceanWakePt;

typedef struct {
    Vec3  pos;
    float yaw;
    float speed;
    float length;
    float beam;
    int   lantern_count;
    Vec3  lantern_pos[8];
    int   wake_count;
    OceanWakePt wake[OCEAN_WAKE_PTS];
} OceanShipHint;

typedef struct {
    int           ship_count;
    OceanShipHint ships[OCEAN_MAX_SHIPS];
    Vec3          island_pos;
    float         island_radius;
} OceanSceneHints;

void ocean_init(void);
void ocean_update(float dt);
float ocean_get_time(void);

/* Exact 4-harmonic 3D Gerstner displacement, analytical normal, and crest foam factor [0..1] */
void ocean_sample_gerstner(float wx, float wz, Vec3 *out_pos, Vec3 *out_norm, float *out_foam);

/* 2-iteration exact inverse-Gerstner height query (matches visual displaced wave crests 1:1!) */
float ocean_get_height(float wx, float wz);

/* Render sky dome, clouds, sun/moon/stars, god-rays & lightning; returns sky_bottom_y */
int ocean_render_sky(R3DTarget *t, const Camera3D *cam);

/* Render 3D Gerstner ocean with hull cutouts, lacy seafoam, curved wakes, coral shoals & glints */
void ocean_render_water(R3DTarget *t, const Camera3D *cam, const OceanSceneHints *hints);

/* Emit crepuscular sunset god-rays into the 3D display list */
void ocean_render_godrays(R3DTarget *t, const Camera3D *cam);

/* Render driving rain & drifting airborne wind-ribbon streaks */
void ocean_render_weather_fx(R3DTarget *t, const Camera3D *cam);

#endif /* CORSAIR_OCEAN_H */
