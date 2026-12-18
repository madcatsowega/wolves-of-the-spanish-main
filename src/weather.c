#include "weather.h"
#include "aux_bridge.h"
#include <stdlib.h>

WeatherState g_weather;

typedef struct {
    Vec3 sky_zenith;
    Vec3 sky_mid;
    Vec3 sky_horizon;
    Vec3 sun_glow_col;
    Vec3 cloud_lit_col;
    Vec3 cloud_shadow_col;
    Vec3 fog_col;

    Vec3 water_deep;
    Vec3 water_mid;
    Vec3 water_subsurface;
    Vec3 water_foam;
    Vec3 water_spec_col;

    Vec3 sun_dir;
    Vec3 key_light_col;
    Vec3 ambient_col;
    float sun_disc_size;
    float cloud_cover;
    float star_intensity;
    float bloom_strength;
    float fog_start;
    float fog_end;

    float wave_amp;
    float wave_speed;
    float wind_speed;
    float rain_amount;
    bool  lanterns_on;
} WeatherProfile;

static const WeatherProfile k_profiles[WEATHER_COUNT] = {
    /* 0: TROPICAL NOON — vibrant Caribbean turquoise, glowing emerald crests, crisp sun */
    [WEATHER_TROPICAL_NOON] = {
        .sky_zenith       = {  14,  74, 178 },
        .sky_mid          = {  52, 152, 232 },
        .sky_horizon      = { 172, 234, 248 },
        .sun_glow_col     = { 255, 250, 215 },
        .cloud_lit_col    = { 255, 254, 248 },
        .cloud_shadow_col = { 135, 175, 212 },
        .fog_col          = { 154, 220, 238 },

        .water_deep       = {   6,  42,  96 },
        .water_mid        = {  10, 108, 154 },
        .water_subsurface = {  26, 224, 198 },
        .water_foam       = { 236, 252, 255 },
        .water_spec_col   = { 255, 254, 232 },

        .sun_dir          = {  0.34f,  0.64f,  0.69f },
        .key_light_col    = {  1.15f,  1.12f,  1.02f },
        .ambient_col      = {  0.42f,  0.52f,  0.62f },
        .sun_disc_size    = 1.0f,
        .cloud_cover      = 0.38f,
        .star_intensity   = 0.0f,
        .bloom_strength   = 0.55f,
        .fog_start        = 88.0f,
        .fog_end          = 235.0f,

        .wave_amp         = 0.92f,
        .wave_speed       = 1.0f,
        .wind_speed       = 13.0f,
        .rain_amount      = 0.0f,
        .lanterns_on      = false
    },

    /* 1: MOLTEN GOLDEN SUNSET — iconic Storm Engine blazing amber/violet/crimson horizon */
    [WEATHER_GOLDEN_SUNSET] = {
        .sky_zenith       = {  24,  18,  72 },
        .sky_mid          = { 142,  46,  92 },
        .sky_horizon      = { 255, 134,  48 },
        .sun_glow_col     = { 255, 198,  78 },
        .cloud_lit_col    = { 255, 174,  88 },
        .cloud_shadow_col = {  64,  34,  76 },
        .fog_col          = { 212, 106,  64 },

        .water_deep       = {  14,  22,  58 },
        .water_mid        = {  28,  52,  86 },
        .water_subsurface = {  56, 178, 152 },
        .water_foam       = { 255, 214, 170 },
        .water_spec_col   = { 255, 194,  72 },

        .sun_dir          = {  0.18f,  0.165f,  0.969f },
        .key_light_col    = {  1.38f,  0.84f,  0.48f },
        .ambient_col      = {  0.34f,  0.24f,  0.36f },
        .sun_disc_size    = 1.55f,
        .cloud_cover      = 0.52f,
        .star_intensity   = 0.12f,
        .bloom_strength   = 0.92f,
        .fog_start        = 70.0f,
        .fog_end          = 210.0f,

        .wave_amp         = 1.15f,
        .wave_speed       = 1.08f,
        .wind_speed       = 16.0f,
        .rain_amount      = 0.0f,
        .lanterns_on      = true
    },

    /* 2: STARLIT SILVER NIGHT — cobalt moonlight, twinkling stars, glowing amber ship lanterns */
    [WEATHER_MOONLIT_NIGHT] = {
        .sky_zenith       = {   4,   8,  24 },
        .sky_mid          = {  12,  24,  54 },
        .sky_horizon      = {  34,  56,  96 },
        .sun_glow_col     = { 192, 220, 255 },
        .cloud_lit_col    = {  74,  96, 134 },
        .cloud_shadow_col = {  14,  20,  38 },
        .fog_col          = {  24,  40,  72 },

        .water_deep       = {   3,  10,  26 },
        .water_mid        = {  10,  28,  58 },
        .water_subsurface = {  26,  86, 118 },
        .water_foam       = { 164, 198, 228 },
        .water_spec_col   = { 214, 234, 255 },

        .sun_dir          = { -0.22f,  0.34f,  0.914f },
        .key_light_col    = {  0.48f,  0.60f,  0.86f },
        .ambient_col      = {  0.14f,  0.20f,  0.32f },
        .sun_disc_size    = 0.92f,
        .cloud_cover      = 0.34f,
        .star_intensity   = 1.0f,
        .bloom_strength   = 0.85f,
        .fog_start        = 55.0f,
        .fog_end          = 185.0f,

        .wave_amp         = 1.05f,
        .wave_speed       = 0.92f,
        .wind_speed       = 11.0f,
        .rain_amount      = 0.0f,
        .lanterns_on      = true
    },

    /* 3: TEMPEST HURRICANE — towering foaming swells, driving rain, forked lightning, warm lanterns */
    [WEATHER_HURRICANE] = {
        .sky_zenith       = {  10,  14,  22 },
        .sky_mid          = {  24,  34,  46 },
        .sky_horizon      = {  54,  68,  80 },
        .sun_glow_col     = { 150, 178, 200 },
        .cloud_lit_col    = {  72,  84,  96 },
        .cloud_shadow_col = {  18,  22,  30 },
        .fog_col          = {  44,  58,  70 },

        .water_deep       = {   4,  16,  24 },
        .water_mid        = {  12,  44,  56 },
        .water_subsurface = {  34, 126, 114 },
        .water_foam       = { 216, 232, 238 },
        .water_spec_col   = { 176, 204, 224 },

        .sun_dir          = {  0.26f,  0.30f,  0.918f },
        .key_light_col    = {  0.46f,  0.54f,  0.62f },
        .ambient_col      = {  0.22f,  0.28f,  0.34f },
        .sun_disc_size    = 0.0f,
        .cloud_cover      = 0.94f,
        .star_intensity   = 0.0f,
        .bloom_strength   = 0.95f,
        .fog_start        = 34.0f,
        .fog_end          = 128.0f,

        .wave_amp         = 2.25f,
        .wave_speed       = 1.55f,
        .wind_speed       = 34.0f,
        .rain_amount      = 1.0f,
        .lanterns_on      = true
    }
};

static void apply_lerp_profiles(const WeatherProfile *a, const WeatherProfile *b, float t) {
    g_weather.sky_zenith       = v3_lerp(a->sky_zenith,       b->sky_zenith, t);
    g_weather.sky_mid          = v3_lerp(a->sky_mid,          b->sky_mid, t);
    g_weather.sky_horizon      = v3_lerp(a->sky_horizon,      b->sky_horizon, t);
    g_weather.sun_glow_col     = v3_lerp(a->sun_glow_col,     b->sun_glow_col, t);
    g_weather.cloud_lit_col    = v3_lerp(a->cloud_lit_col,    b->cloud_lit_col, t);
    g_weather.cloud_shadow_col = v3_lerp(a->cloud_shadow_col, b->cloud_shadow_col, t);
    g_weather.fog_col          = v3_lerp(a->fog_col,          b->fog_col, t);

    g_weather.water_deep       = v3_lerp(a->water_deep,       b->water_deep, t);
    g_weather.water_mid        = v3_lerp(a->water_mid,        b->water_mid, t);
    g_weather.water_subsurface = v3_lerp(a->water_subsurface, b->water_subsurface, t);
    g_weather.water_foam       = v3_lerp(a->water_foam,       b->water_foam, t);
    g_weather.water_spec_col   = v3_lerp(a->water_spec_col,   b->water_spec_col, t);

    g_weather.sun_dir          = v3_norm(v3_lerp(a->sun_dir, b->sun_dir, t));
    g_weather.sun_elevation    = g_weather.sun_dir.y;
    g_weather.key_light_col    = v3_lerp(a->key_light_col, b->key_light_col, t);
    g_weather.ambient_col      = v3_lerp(a->ambient_col,   b->ambient_col, t);
    g_weather.sun_disc_size    = lerpf(a->sun_disc_size,   b->sun_disc_size, t);
    g_weather.cloud_cover      = lerpf(a->cloud_cover,     b->cloud_cover, t);
    g_weather.star_intensity   = lerpf(a->star_intensity,  b->star_intensity, t);
    g_weather.bloom_strength   = lerpf(a->bloom_strength,  b->bloom_strength, t);
    g_weather.fog_start        = lerpf(a->fog_start,       b->fog_start, t);
    g_weather.fog_end          = lerpf(a->fog_end,         b->fog_end, t);

    g_weather.wave_amp         = lerpf(a->wave_amp,   b->wave_amp, t);
    g_weather.wave_speed       = lerpf(a->wave_speed, b->wave_speed, t);
    g_weather.wind_speed       = lerpf(a->wind_speed, b->wind_speed, t);
    g_weather.rain_amount      = lerpf(a->rain_amount, b->rain_amount, t);
    g_weather.lanterns_on      = (t < 0.5f) ? a->lanterns_on : b->lanterns_on;
}

void weather_init(WeatherPreset initial) {
    g_weather.preset = initial;
    g_weather.target_preset = initial;
    g_weather.blend = 1.0f;
    g_weather.wind_dir = v3_norm(v3(0.55f, 0.0f, 0.83f));
    g_weather.lightning_flash = 0.0f;
    g_weather.lightning_timer = 2.6f;
    g_weather.lightning_x = 0.62f;
    g_weather.muzzle_flash = 0.0f;
    g_weather.muzzle_pos = v3(0, 0, 0);
    apply_lerp_profiles(&k_profiles[initial], &k_profiles[initial], 1.0f);
}

void weather_set_preset(WeatherPreset p, bool instant) {
    if (p >= WEATHER_COUNT) p = WEATHER_TROPICAL_NOON;
    if (instant) {
        g_weather.preset = p;
        g_weather.target_preset = p;
        g_weather.blend = 1.0f;
        apply_lerp_profiles(&k_profiles[p], &k_profiles[p], 1.0f);
    } else {
        g_weather.preset = g_weather.target_preset;
        g_weather.target_preset = p;
        g_weather.blend = 0.0f;
    }
}

void weather_cycle(void) {
    WeatherPreset next = (WeatherPreset)((g_weather.target_preset + 1) % WEATHER_COUNT);
    weather_set_preset(next, false);
}

void weather_update(float dt) {
    if (g_weather.blend < 1.0f) {
        g_weather.blend += dt * 0.65f;
        if (g_weather.blend >= 1.0f) {
            g_weather.blend = 1.0f;
            g_weather.preset = g_weather.target_preset;
        }
        float s = g_weather.blend;
        float smooth = s * s * (3.0f - 2.0f * s);
        apply_lerp_profiles(&k_profiles[g_weather.preset],
                            &k_profiles[g_weather.target_preset], smooth);
    }

    /* Lightning logic during hurricane */
    if (g_weather.rain_amount > 0.5f) {
        g_weather.lightning_timer -= dt;
        if (g_weather.lightning_timer <= 0.0f) {
            g_weather.lightning_flash = 1.0f;
            g_weather.lightning_timer = 2.5f + (float)(rand() % 45) * 0.1f;
            g_weather.lightning_x = 0.22f + (float)(rand() % 56) * 0.01f;
            aux_audio_trigger(CORSAIR_SFX_THUNDER, (int)((g_weather.lightning_x - 0.5f) * 180.0f));
        }
    }
    if (g_weather.lightning_flash > 0.0f) {
        g_weather.lightning_flash -= dt * 3.8f;
        if (g_weather.lightning_flash < 0.0f) g_weather.lightning_flash = 0.0f;
    }

    if (g_weather.muzzle_flash > 0.0f) {
        g_weather.muzzle_flash -= dt * 4.5f;
        if (g_weather.muzzle_flash < 0.0f) g_weather.muzzle_flash = 0.0f;
    }
}

static WeatherProfile lerp_profile_struct(const WeatherProfile *a, const WeatherProfile *b, float t) {
    WeatherProfile out;
    out.sky_zenith       = v3_lerp(a->sky_zenith,       b->sky_zenith, t);
    out.sky_mid          = v3_lerp(a->sky_mid,          b->sky_mid, t);
    out.sky_horizon      = v3_lerp(a->sky_horizon,      b->sky_horizon, t);
    out.sun_glow_col     = v3_lerp(a->sun_glow_col,     b->sun_glow_col, t);
    out.cloud_lit_col    = v3_lerp(a->cloud_lit_col,    b->cloud_lit_col, t);
    out.cloud_shadow_col = v3_lerp(a->cloud_shadow_col, b->cloud_shadow_col, t);
    out.fog_col          = v3_lerp(a->fog_col,          b->fog_col, t);
    out.water_deep       = v3_lerp(a->water_deep,       b->water_deep, t);
    out.water_mid        = v3_lerp(a->water_mid,        b->water_mid, t);
    out.water_subsurface = v3_lerp(a->water_subsurface, b->water_subsurface, t);
    out.water_foam       = v3_lerp(a->water_foam,       b->water_foam, t);
    out.water_spec_col   = v3_lerp(a->water_spec_col,   b->water_spec_col, t);
    out.sun_dir          = v3_norm(v3_lerp(a->sun_dir,  b->sun_dir, t));
    out.key_light_col    = v3_lerp(a->key_light_col,    b->key_light_col, t);
    out.ambient_col      = v3_lerp(a->ambient_col,      b->ambient_col, t);
    out.sun_disc_size    = lerpf(a->sun_disc_size,      b->sun_disc_size, t);
    out.cloud_cover      = lerpf(a->cloud_cover,        b->cloud_cover, t);
    out.star_intensity   = lerpf(a->star_intensity,     b->star_intensity, t);
    out.bloom_strength   = lerpf(a->bloom_strength,     b->bloom_strength, t);
    out.fog_start        = lerpf(a->fog_start,          b->fog_start, t);
    out.fog_end          = lerpf(a->fog_end,            b->fog_end, t);
    out.wave_amp         = lerpf(a->wave_amp,           b->wave_amp, t);
    out.wave_speed       = lerpf(a->wave_speed,         b->wave_speed, t);
    out.wind_speed       = lerpf(a->wind_speed,         b->wind_speed, t);
    out.rain_amount      = lerpf(a->rain_amount,        b->rain_amount, t);
    out.lanterns_on      = (t < 0.5f) ? a->lanterns_on : b->lanterns_on;
    return out;
}

void weather_update_dynamic(float dt, float time_of_day, float storm_intensity, float wind_yaw, int lock_mode) {
    /* Sync physical Caribbean Trade Wind vector identically with Overworld */
    g_weather.wind_dir = v3_norm(v3(sinf(wind_yaw), 0.0f, cosf(wind_yaw)));

    if (lock_mode >= 1 && lock_mode <= 4) {
        WeatherPreset lp = (WeatherPreset)(lock_mode - 1);
        if (g_weather.target_preset != lp) weather_set_preset(lp, false);
        weather_update(dt);
        return;
    }

    /* 1. Continuous 24-Hour Day/Night Atmospheric Palette Blending */
    float hr = fmodf(time_of_day, 24.0f);
    if (hr < 0.0f) hr += 24.0f;

    WeatherProfile tod;
    if (hr < 5.0f) {
        tod = k_profiles[WEATHER_MOONLIT_NIGHT];
    } else if (hr < 6.4f) {
        float t = (hr - 5.0f) / 1.4f;
        tod = lerp_profile_struct(&k_profiles[WEATHER_MOONLIT_NIGHT], &k_profiles[WEATHER_GOLDEN_SUNSET], t);
    } else if (hr < 8.2f) {
        float t = (hr - 6.4f) / 1.8f;
        tod = lerp_profile_struct(&k_profiles[WEATHER_GOLDEN_SUNSET], &k_profiles[WEATHER_TROPICAL_NOON], t);
    } else if (hr < 16.0f) {
        tod = k_profiles[WEATHER_TROPICAL_NOON];
    } else if (hr < 18.2f) {
        float t = (hr - 16.0f) / 2.2f;
        tod = lerp_profile_struct(&k_profiles[WEATHER_TROPICAL_NOON], &k_profiles[WEATHER_GOLDEN_SUNSET], t);
    } else if (hr < 20.0f) {
        float t = (hr - 18.2f) / 1.8f;
        tod = lerp_profile_struct(&k_profiles[WEATHER_GOLDEN_SUNSET], &k_profiles[WEATHER_MOONLIT_NIGHT], t);
    } else {
        tod = k_profiles[WEATHER_MOONLIT_NIGHT];
    }

    /* 2. True Moving Sun (05:30..19:00, East -> West) & Silver Moon (19:00..05:30, East -> West)! */
    if (hr >= 5.5f && hr <= 19.0f) {
        float frac = (hr - 5.5f) / 13.5f;         /* 0 = sunrise East (+X), 0.5 = noon zenith, 1 = sunset West (-X) */
        float arc  = frac * PI_F;
        float sx   = cosf(arc);                   /* +1 East -> -1 West */
        float sy   = 0.10f + 0.78f * sinf(arc);   /* Low golden horizon -> high midday sun */
        float sz   = 0.32f;                       /* Subtle tropical sky inclination */
        tod.sun_dir = v3_norm(v3(sx, sy, sz));
    } else {
        float nhr = (hr > 19.0f) ? (hr - 19.0f) : (hr + 5.0f); /* 0 .. 10.5 hrs of night */
        float frac = clampf(nhr / 10.5f, 0.0f, 1.0f);
        float arc  = frac * PI_F;
        float mx   = cosf(arc);
        float my   = 0.16f + 0.58f * sinf(arc);
        float mz   = -0.28f;
        tod.sun_dir = v3_norm(v3(mx, my, mz));
    }

    /* 3. Gradual Storm Front Blending (0.0 Fair -> 0.4 Squall -> 0.7 Gale -> 1.0 Full Hurricane!) */
    float st = clampf(storm_intensity, 0.0f, 1.0f);
    WeatherProfile fin = lerp_profile_struct(&tod, &k_profiles[WEATHER_HURRICANE], st * st * (3.0f - 2.0f * st));
    /* Keep gradual rain curve: 0 rain below 0.35, ramping smoothly to 1.0 at hurricane eye */
    fin.rain_amount = clampf((st - 0.32f) / 0.58f, 0.0f, 1.0f);
    /* Auto-ignite ship lanterns, harbor windows & lighthouse beam at dusk/night OR dark storms! */
    fin.lanterns_on = (hr < 6.4f || hr > 18.0f || st > 0.52f);
    /* Preserve celestial sun/moon arc cleanly through light squalls */
    fin.sun_dir = tod.sun_dir;

    apply_lerp_profiles(&fin, &fin, 1.0f);
    g_weather.preset = (st > 0.65f) ? WEATHER_HURRICANE :
                       ((hr < 6.0f || hr > 19.2f) ? WEATHER_MOONLIT_NIGHT :
                       ((hr > 16.8f || hr < 7.5f) ? WEATHER_GOLDEN_SUNSET : WEATHER_TROPICAL_NOON));
    g_weather.target_preset = g_weather.preset;
    g_weather.blend = 1.0f;

    /* Lightning impulses scale organically with storm intensity (active above 0.62!) */
    if (st > 0.62f) {
        g_weather.lightning_timer -= dt * (0.6f + st * 0.8f);
        if (g_weather.lightning_timer <= 0.0f) {
            g_weather.lightning_flash = 0.65f + st * 0.35f;
            g_weather.lightning_timer = 2.4f + (float)(rand() % 45) * 0.1f;
            g_weather.lightning_x = 0.20f + (float)(rand() % 60) * 0.01f;
            aux_audio_trigger(CORSAIR_SFX_THUNDER, (int)((g_weather.lightning_x - 0.5f) * 180.0f));
        }
    }
    if (g_weather.lightning_flash > 0.0f) {
        g_weather.lightning_flash -= dt * 3.8f;
        if (g_weather.lightning_flash < 0.0f) g_weather.lightning_flash = 0.0f;
    }
    if (g_weather.muzzle_flash > 0.0f) {
        g_weather.muzzle_flash -= dt * 4.5f;
        if (g_weather.muzzle_flash < 0.0f) g_weather.muzzle_flash = 0.0f;
    }
}

const char *weather_mode_name(int lock_mode) {
    switch (lock_mode) {
        case 0: return "DYNAMIC 24H";
        case 1: return "LOCK NOON";
        case 2: return "LOCK SUNSET";
        case 3: return "LOCK NIGHT";
        case 4: return "LOCK STORM";
        default: return "DYNAMIC 24H";
    }
}

const char *weather_name(WeatherPreset p) {
    switch (p) {
        case WEATHER_TROPICAL_NOON: return "TROPICAL NOON";
        case WEATHER_GOLDEN_SUNSET: return "GOLDEN SUNSET";
        case WEATHER_MOONLIT_NIGHT: return "MOONLIT NIGHT";
        case WEATHER_HURRICANE:     return "TEMPEST STORM";
        default:                    return "CARIBBEAN";
    }
}
