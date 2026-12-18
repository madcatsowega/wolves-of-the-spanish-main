#ifndef CORSAIR_WEATHER_H
#define CORSAIR_WEATHER_H

#include "math3d.h"

typedef enum {
    WEATHER_TROPICAL_NOON = 0,
    WEATHER_GOLDEN_SUNSET,
    WEATHER_MOONLIT_NIGHT,
    WEATHER_HURRICANE,
    WEATHER_COUNT
} WeatherPreset;

typedef struct {
    WeatherPreset preset;
    WeatherPreset target_preset;
    float blend;

    /* Smoothly interpolated lighting & atmosphere colors (0..255 float RGB) */
    Vec3 sky_zenith;
    Vec3 sky_mid;
    Vec3 sky_horizon;
    Vec3 sun_glow_col;
    Vec3 cloud_lit_col;
    Vec3 cloud_shadow_col;
    Vec3 fog_col;

    /* Ocean optical palette */
    Vec3 water_deep;
    Vec3 water_mid;
    Vec3 water_subsurface;   /* Translucent crest glow (emerald/amber/silver) */
    Vec3 water_foam;
    Vec3 water_spec_col;

    /* Key & ambient lighting */
    Vec3 sun_dir;            /* Normalized toward primary celestial body */
    Vec3 key_light_col;      /* 0..1.5 multiplier */
    Vec3 ambient_col;        /* 0..1.0 sky fill */
    float sun_elevation;     /* -1..+1 */
    float sun_disc_size;     /* Visual radius scale */
    float cloud_cover;       /* 0..1 */
    float star_intensity;    /* 0..1 */
    float bloom_strength;    /* 0..1 for GC200 additive bloom */
    float fog_start;
    float fog_end;

    /* Sea & Storm dynamics */
    float wave_amp;          /* 0.7 = calm tropical, 2.3 = towering hurricane */
    float wave_speed;
    float wind_speed;        /* knots 6..38 */
    Vec3  wind_dir;
    float rain_amount;       /* 0..1 */
    bool  lanterns_on;

    /* Impulses */
    float lightning_flash;   /* 0..1 */
    float lightning_timer;
    float lightning_x;       /* normalized screen-ish angle for forked bolt */
    float muzzle_flash;      /* 0..1 */
    Vec3  muzzle_pos;
} WeatherState;

extern WeatherState g_weather;

void weather_init(WeatherPreset initial);
void weather_set_preset(WeatherPreset p, bool instant);
void weather_cycle(void);
void weather_update(float dt);

/* Continuous 24-hour Solar/Lunar Day-Night Cycle + Gradual Distance-Driven Storm Fronts!
 * lock_mode: 0=DYNAMIC, 1=LOCK NOON, 2=LOCK SUNSET, 3=LOCK NIGHT, 4=LOCK STORM */
void weather_update_dynamic(float dt, float time_of_day, float storm_intensity, float wind_yaw, int lock_mode);
const char *weather_mode_name(int lock_mode);
const char *weather_name(WeatherPreset p);

#endif /* CORSAIR_WEATHER_H */
