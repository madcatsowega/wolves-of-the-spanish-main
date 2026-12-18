#ifndef CORSAIR_MUSIC_H
#define CORSAIR_MUSIC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MUSIC_SRC_OST = 0,     /* 10-track Studio Lyria OST (22.05 kHz stereo 4:1 IMA-ADPCM) */
    MUSIC_SRC_SYNTH,       /* 16-voice JZ4760B AUX TCSM0 Symphonic Synth */
    MUSIC_SRC_COUNT
} MusicSource;

typedef enum {
    MUSIC_MODE_AUTO = 0,
    MUSIC_MODE_HIGH_SEAS,
    MUSIC_MODE_BATTLE,
    MUSIC_MODE_TAVERN,
    MUSIC_MODE_TEMPEST,
    MUSIC_MODE_TITLE,
    MUSIC_MODE_NIGHT,
    MUSIC_MODE_OVERWORLD,
    MUSIC_MODE_SIEGE,
    MUSIC_MODE_BOARDING,
    MUSIC_MODE_COVE,
    MUSIC_MODE_OFF,
    MUSIC_MODE_COUNT
} MusicMode;

typedef enum {
    TRACK_HIGH_SEAS = 0,   /* 01: The Sovereign Tide ("Trade Winds") */
    TRACK_BATTLE,          /* 02: Sails Under Fire ("Broadside!") */
    TRACK_TAVERN,          /* 03: Noon at the Dockside ("The Gilded Anchor") */
    TRACK_TEMPEST,         /* 04: Midnight at the Helm ("Eye of the Tempest") */
    TRACK_TITLE,           /* 05: Bound for the Horizon ("Corsair+ Main Theme") */
    TRACK_NIGHT,           /* 06: Midnight Passage ("Silver Horizon") */
    TRACK_OVERWORLD,       /* 07: Harbor to Horizon ("Chart & Compass") */
    TRACK_SIEGE,           /* 08: Cannon Fire and Salt ("Iron & Powder") */
    TRACK_BOARDING,        /* 09: Steel Against the Plank ("Steel on the Quarterdeck") */
    TRACK_COVE,            /* 10: Sunken Maps and Salted Air ("Skeleton Cay") */
    TRACK_COUNT
} MusicTrackId;

#define SYNTH_TRACK_COUNT TRACK_COUNT

typedef enum {
    MUSIC_CTX_HIGH_SEAS = 0,
    MUSIC_CTX_BATTLE,
    MUSIC_CTX_PORT,
    MUSIC_CTX_TEMPEST,
    MUSIC_CTX_TITLE,
    MUSIC_CTX_NIGHT,
    MUSIC_CTX_OVERWORLD,
    MUSIC_CTX_SIEGE,
    MUSIC_CTX_BOARDING,
    MUSIC_CTX_COVE
} MusicContext;

void music_init(void);
void music_set_mode(MusicMode m);
MusicMode music_get_mode(void);
const char *music_mode_name(MusicMode m);

void music_set_source(MusicSource src);
MusicSource music_get_source(void);
const char *music_source_name(MusicSource src);

/* Full 10-theme dynamic maritime director */
void music_update_context(MusicContext ctx);

/* Legacy 3-flag wrapper */
void music_update(bool in_combat, bool is_storm_or_night, bool in_port);

/* Access compiled packed AUX synth song bytes (0..3) */
const uint8_t *music_get_song_bytes(MusicTrackId id, uint32_t *out_bytes);

#endif /* CORSAIR_MUSIC_H */
