#include "music.h"
#include "ost_stream.h"
#include "aux_bridge.h"
#include "../aux/corsair_aux_proto.h"
#include <string.h>

/* ============================================================================
 * COR7 24-Voice, 16-Instrument Studio Symphonic Synth Arrangements
 * Faithful hardware-synth transcriptions of all 10 Wolves of the Spanish Main
 * Lyria OST compositions (real BPMs, keys, basslines, chords & lead motifs!)
 * ============================================================================ */

typedef struct {
    uint16_t tick;
    uint8_t  inst;  /* 0..15 */
    uint8_t  note;  /* MIDI 24..95 */
    uint8_t  vel;   /* 1..15 */
    uint8_t  pan;   /* 0..7 (0=L, 4=C, 7=R) */
    uint8_t  dur;   /* 0..64 ticks (packed to 5-bit dur_code) */
} RawNote;

typedef struct {
    RawNote evs[CORSAIR_SONG_MAX_EVENTS];
    int     count;
} SongBuild;

static uint8_t encode_dur5(uint16_t dur) {
    if (dur == 0)  return 0;
    if (dur <= 24) return (uint8_t)dur;
    if (dur <= 28) return 25;
    if (dur <= 32) return 26;
    if (dur <= 36) return 27;
    if (dur <= 40) return 28;
    if (dur <= 48) return 29;
    if (dur <= 56) return 30;
    return 31; /* 64 ticks */
}

static void sb_note(SongBuild *sb, uint16_t tick, uint16_t dur, uint8_t inst,
                    uint8_t note, uint8_t vel, uint8_t pan8) {
    if (sb->count >= (int)CORSAIR_SONG_MAX_EVENTS) return;
    RawNote *e = &sb->evs[sb->count++];
    e->tick = tick;
    e->inst = inst & 15U;
    e->note = note;
    e->vel  = (vel > 15U) ? 15U : (vel < 1U ? 1U : vel);
    e->pan  = (pan8 > 7U) ? 7U : pan8;
    e->dur  = encode_dur5(dur);
}

static void sb_perc(SongBuild *sb, uint16_t tick, uint8_t drum, uint8_t vel, uint8_t pan8) {
    sb_note(sb, tick, 0, CORSAIR_INST_PERC, drum, vel, pan8);
}

static void sb_chord3(SongBuild *sb, uint16_t tick, uint16_t dur, uint8_t inst,
                      uint8_t n0, uint8_t n1, uint8_t n2, uint8_t vel) {
    sb_note(sb, tick, dur, inst, n0, vel, 2);
    sb_note(sb, tick, dur, inst, n1, vel, 4);
    sb_note(sb, tick, dur, inst, n2, vel, 6);
}

static uint32_t sb_finalize(SongBuild *sb, uint8_t *out_buf, uint16_t samples_per_tick,
                            uint16_t loop_tick, uint8_t reverb_mix, uint8_t master_gain) {
    /* Stable insertion sort by tick */
    for (int i = 1; i < sb->count; i++) {
        RawNote key = sb->evs[i];
        int j = i - 1;
        while (j >= 0 && sb->evs[j].tick > key.tick) {
            sb->evs[j + 1] = sb->evs[j];
            j--;
        }
        sb->evs[j + 1] = key;
    }

    int n = 0;
    for (int i = 0; i < sb->count; i++) {
        if (sb->evs[i].tick < loop_tick) sb->evs[n++] = sb->evs[i];
    }

    memset(out_buf, 0, CORSAIR_SONG_MAX_BYTES);
    CorsairSongHeader *hdr = (CorsairSongHeader *)out_buf;
    hdr->magic            = CORSAIR_SONG_MAGIC;
    hdr->num_events       = (uint16_t)n;
    hdr->samples_per_tick = samples_per_tick;
    hdr->loop_tick        = loop_tick;
    hdr->reverb_mix       = reverb_mix;
    hdr->master_gain      = master_gain;

    CorsairSongEvent *dst = (CorsairSongEvent *)(out_buf + sizeof(CorsairSongHeader));
    uint16_t prev_tick = 0;
    for (int i = 0; i < n; i++) {
        uint16_t dt = (uint16_t)(sb->evs[i].tick - prev_tick);
        if (dt > 255U) dt = 255U;
        dst[i].delta_tick = (uint8_t)dt;
        dst[i].inst_vel   = (uint8_t)((sb->evs[i].inst << 4) | (sb->evs[i].vel & 15U));
        dst[i].note       = sb->evs[i].note;
        dst[i].pan_dur    = (uint8_t)((sb->evs[i].pan << 5) | (sb->evs[i].dur & 31U));
        prev_tick = sb->evs[i].tick;
    }
    return (uint32_t)(sizeof(CorsairSongHeader) + (uint32_t)n * sizeof(CorsairSongEvent));
}

enum {
    C1=24, D1=26, E1=28, F1=29, G1=31, Ab1=32, A1=33, Bb1=34, B1=35,
    C2=36, Cs2=37, D2=38, Eb2=39, E2=40, F2=41, Fs2=42, G2=43, Ab2=44, A2=45, Bb2=46, B2=47,
    C3=48, Cs3=49, D3=50, Eb3=51, E3=52, F3=53, Fs3=54, G3=55, Ab3=56, A3=57, Bb3=58, B3=59,
    C4=60, Cs4=61, D4=62, Eb4=63, E4=64, F4=65, Fs4=66, G4=67, Ab4=68, A4=69, Bb4=70, B4=71,
    C5=72, Cs5=73, D5=74, Eb5=75, E5=76, F5=77, Fs5=78, G5=79, Ab5=80, A5=81, Bb5=82, B5=83,
    C6=84, Cs6=85, D6=86, Eb6=87, E6=88, F6=89, G6=91
};

static uint8_t      g_song_data[TRACK_COUNT][CORSAIR_SONG_MAX_BYTES];
static uint32_t     g_song_len[TRACK_COUNT];
static MusicMode    g_mode = MUSIC_MODE_AUTO;
static MusicSource  g_source = MUSIC_SRC_OST;
static MusicTrackId g_active_track = TRACK_TITLE;
static int          g_active_synth = -1;
static bool         g_inited = false;

/* ==================== 01: "THE SOVEREIGN TIDE" (Trade Winds — 108.5 BPM, 6/8 D minor/Dorian) ==================== */
static void build_track_01_trade_winds(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        D2, D2, D2, A2,   D2, C2, Bb1, A1,
        D2, C2, Bb1, C2,  F2, C2, G2,  A2
    };
    static const uint8_t chd[16][3] = {
        {D3,F3,A3}, {D3,F3,A3}, {D3,G3,Bb3}, {A2,Cs3,E3},
        {D3,F3,A3}, {C3,E3,G3}, {Bb2,D3,F3}, {A2,Cs3,E3},
        {D3,F3,A3}, {C3,E3,G3}, {Bb2,D3,F3}, {C3,E3,G3},
        {F3,A3,C4}, {C3,E3,G3}, {G3,Bb3,D4}, {A3,Cs4,E4}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 12);
        sb_note(&sb, t, 11, CORSAIR_INST_CELLO_BASS, bass[bar], 12, 4);
        sb_chord3(&sb, t, 11, CORSAIR_INST_STRINGS, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, (bar >= 8) ? 9 : 7);

        /* Rolling 6/8 Celtic Harp & Acoustic Lute sea-swell arpeggio */
        uint8_t arp = (bar >= 8) ? CORSAIR_INST_HARP : CORSAIR_INST_LUTE;
        sb_note(&sb, t+0,  0, arp, chd[bar][0], 9, 6);
        sb_note(&sb, t+2,  0, arp, chd[bar][1], 8, 5);
        sb_note(&sb, t+4,  0, arp, chd[bar][2], 9, 7);
        sb_note(&sb, t+6,  0, arp, chd[bar][0]+12, 8, 6);
        sb_note(&sb, t+8,  0, arp, chd[bar][2], 8, 7);
        sb_note(&sb, t+10, 0, arp, chd[bar][1], 7, 5);

        /* Noble French Horn counter-swell in Heroic B Section */
        if (bar >= 8 && (bar & 1) == 0) {
            sb_note(&sb, t, 10, CORSAIR_INST_BRASS, chd[bar][2], 10, 1);
        }
        /* Rolling 6/8 Bodhran + shaker + cymbal crest */
        sb_perc(&sb, t+0,  40, (bar >= 8) ? 11 : 8, 4);
        sb_perc(&sb, t+6,  40, (bar >= 8) ?  9 : 6, 4);
        sb_perc(&sb, t+4,  42, 4, 5);
        sb_perc(&sb, t+10, 42, 4, 3);
        if (bar == 8) sb_perc(&sb, t, 49, 8, 6);
    }
    /* Transcribed Lead Motif: Tin Whistle (Sec A) -> Soaring Solo Violin + Whistle Harmony (Sec B) */
    static const uint8_t mn[] = {
        /* A */ F5, D5, D5, Bb5, G5, G5,  F5, A5, F5, D5, D6, A5,
                G5, D5, C5, Bb4, D5, E5,  A5, A5, A5, F5, E5, D5,
                F5, G5, A5, G5, F5, E5,   G5, E5, C5, D5, F5, A5,
                Bb5, A5, G5, F5, G5, A5,  A5, E5, Cs5, E5,
        /* B */ E5, F5, Cs5, A4, D5, F5,  G5, A5, G5, F5, D5, B5,
                F5, D5, G5, D5, C5, Bb4,  F5, D5, C5, C5, G5, A5,
                A5, C6, A5, G5, F5, E5,   G5, A5, Bb5, A5, G5, F5,
                G5, A5, Bb5, G5, F5, E5,  E5, A5, Cs5, E5
    };
    static const uint8_t mt[] = {
          0, 2, 4, 6, 8,10,   12,14,16,18,20,22,
         24,26,28,30,32,34,   36,38,40,42,44,46,
         48,50,52,54,56,58,   60,62,64,66,68,70,
         72,74,76,78,80,82,   84,88,90,92,
         96,98,100,102,104,106, 108,110,112,114,116,118,
        120,122,124,126,128,130, 132,134,136,138,140,142,
        144,146,148,150,152,154, 156,158,160,162,164,166,
        168,170,172,174,176,178, 180,184,186,188
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 4;
        if (d > 6) d = 6;
        if (t < 96) {
            sb_note(&sb, t, d, CORSAIR_INST_WHISTLE, mn[i], 12, 2);
        } else {
            sb_note(&sb, t, d, CORSAIR_INST_FIDDLE, mn[i], 13, 3);
            if ((i & 1) == 0) sb_note(&sb, t, d, CORSAIR_INST_WHISTLE, (uint8_t)(mn[i] - 12), 8, 5);
        }
    }
    g_song_len[TRACK_HIGH_SEAS] = sb_finalize(&sb, g_song_data[TRACK_HIGH_SEAS], 3048U, 192U, 118U, 195U);
}

/* ==================== 02: "SAILS UNDER FIRE" (Broadside! — 141.5 BPM, 4/4 D minor) ==================== */
static void build_track_02_broadside(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        D2, D2, D2, A2,   D2, Bb1, G2, A2,
        D2, Bb1, Bb1, F2, Bb1, G2, A2, D2
    };
    static const uint8_t chd[16][3] = {
        {D3,F3,A3}, {D3,F3,A3}, {D3,F3,A3}, {A2,Cs3,E3},
        {D3,F3,A3}, {Bb2,D3,F3}, {G3,Bb3,D4}, {A2,Cs3,E3},
        {D3,F3,A3}, {Bb2,D3,F3}, {Bb2,D3,F3}, {F3,A3,C4},
        {Bb2,D3,F3}, {G3,Bb3,D4}, {A2,Cs3,E3}, {D3,F3,A3}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 16);
        /* Driving staccato cello & tuba battle ostinato */
        for (int k = 0; k < 4; k++) {
            sb_note(&sb, t + k*4, 3, CORSAIR_INST_CELLO_BASS, bass[bar], (k == 0) ? 14 : 11, 4);
        }
        /* Slashing rapid-bow Tremolo Strings + Brass Fanfare stabs */
        sb_chord3(&sb, t, 14, CORSAIR_INST_TREMOLO, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, (bar >= 8) ? 10 : 8);
        if (bar >= 8) {
            sb_note(&sb, t,    6, CORSAIR_INST_BRASS, chd[bar][2], 12, 2);
            sb_note(&sb, t+8,  6, CORSAIR_INST_TUBA,  bass[bar]+12, 12, 6);
        }
        /* Thunderous War Timpani & Military Snare rolls */
        sb_perc(&sb, t+0,  36, 14, 4);
        sb_perc(&sb, t+4,  38, 10, 3);
        sb_perc(&sb, t+6,  36, 11, 5);
        sb_perc(&sb, t+8,  36, 13, 4);
        sb_perc(&sb, t+12, 38, 12, 3);
        sb_perc(&sb, t+14, 38,  9, 5);
        if (bar == 0 || bar == 8) sb_perc(&sb, t, 49, 12, 6);
    }
    /* Transcribed ferocious D-minor Violin + Brass combat lead */
    static const uint8_t mn[] = {
        /* A */ F5, F5, D5, A5, Cs6, D5,  G5, A5, E5, D5, Fs5, A5,
                E5, G5, A5, Cs5, E5, F5, A5, D5,  D5, A5, D5, F5,
                A5, G5, F5, E5, F5, G5,  Bb5, A5, G5, F5,  G5, Bb5, A5, E5,
        /* B */ A5, Cs6, D6, A5, F5, Bb5, F5,  D6, A5, Bb5, F5, A5, F5,
                F5, A5, Bb5, E5, F5, D5, G5, F5,  A5, Cs5, G5, E5, A5, G5, D5
    };
    static const uint16_t mt[] = {
          0, 2, 4, 8,12,14,  16,18,22,24,26,28,
         32,34,36,38,40,42,44,46, 48,52,56,60,
         64,68,72,76,80,84,  88,92,96,100, 104,112,116,120,
        128,130,134,136,138,140,142, 144,146,150,152,156,158,
        160,162,166,168,170,172,174,176, 192,196,204,212,224,236,244
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 8;
        if (d > 8) d = 8;
        sb_note(&sb, t, d, CORSAIR_INST_FIDDLE, mn[i], 13, 3);
        if (t >= 128 && (i & 1) == 0) {
            sb_note(&sb, t, d, CORSAIR_INST_BRASS, (uint8_t)(mn[i] - 12), 11, 5);
        }
    }
    g_song_len[TRACK_BATTLE] = sb_finalize(&sb, g_song_data[TRACK_BATTLE], 2337U, 256U, 108U, 200U);
}

/* ==================== 03: "NOON AT THE DOCKSIDE" (Gilded Anchor — 119.5 BPM, 6/8 Dm/F Tavern Jig) ==================== */
static void build_track_03_tavern(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        D2, A2, F2, E2,   D2, C2, F2, C2,
        F2, E2, D2, C2,   G2, C2, Bb1, F2
    };
    static const uint8_t chd[16][3] = {
        {D3,F3,A3}, {A2,Cs3,E3}, {F3,A3,C4}, {E3,G3,C4},
        {D3,F3,A3}, {C3,E3,G3},  {F3,A3,C4}, {C3,E3,G3},
        {F3,A3,C4}, {C3,E3,G3},  {D3,F3,A3}, {C3,E3,G3},
        {G3,Bb3,D4},{C3,E3,G3},  {Bb2,D3,F3},{F3,A3,C4}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 12);
        sb_note(&sb, t+0, 5, CORSAIR_INST_CELLO_BASS, bass[bar], 12, 4);
        sb_note(&sb, t+6, 5, CORSAIR_INST_CELLO_BASS, (uint8_t)(bass[bar] + 7), 10, 4);

        /* Bouncy acoustic guitar + harpsichord offbeat pub jig strums */
        sb_chord3(&sb, t+2, 0, CORSAIR_INST_LUTE, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 8);
        sb_chord3(&sb, t+8, 0, CORSAIR_INST_HARPSICHORD, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 7);

        /* Foot-stomping Bodhran & lively Brass Tambourine! */
        sb_perc(&sb, t+0,  40, 11, 4);
        sb_perc(&sb, t+4,  42,  6, 6);
        sb_perc(&sb, t+6,  40,  9, 4);
        sb_perc(&sb, t+10, 42,  7, 2);
    }
    /* Transcribed playful Squeezebox Concertina (Sec A) trading with Rustic Irish Fiddle (Sec B)! */
    static const uint8_t mn[] = {
        /* A */ G5, F5, F5, D5, A4, E5,  A5, A5, F5, A5, G5, C5,
                E5, F5, F5, C5, F5, A5,  C6, F5, F5, A5, F5, C6,
                D5, F5, A5, G5, F5, E5,  F5, A5, C6, Bb5, A5, G5,
                A5, F5, D5, F5, G5, A5,  F5, C5, A4, C5,
        /* B */ G5, A5, F5, A5, D5, C5,  G5, D5, A5, F5, G5, E5,
                E5, F5, D5, F5, C5, E5,  Bb4, A4, C6, C5, G5, F5,
                A5, Bb5, C6, A5, G5, F5, E5, G5, C6, Bb5, A5, G5,
                G5, Bb5, A5, G5, F5, E5, F5, A5, C6, F5
    };
    static const uint8_t mt[] = {
          0, 2, 4, 6, 8,10,  12,14,16,18,20,22,
         24,26,28,30,32,34,  36,38,40,42,44,46,
         48,50,52,54,56,58,  60,62,64,66,68,70,
         72,74,76,78,80,82,  84,86,88,92,
         96,98,100,102,104,106, 108,110,112,114,116,118,
        120,122,124,126,128,130, 132,134,136,138,140,142,
        144,146,148,150,152,154, 156,158,160,162,164,166,
        168,170,172,174,176,178, 180,182,186,188
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 4;
        if (d > 4) d = 4;
        uint8_t inst = ((t / 24) & 1) ? CORSAIR_INST_FIDDLE : CORSAIR_INST_CONCERTINA;
        sb_note(&sb, t, d, inst, mn[i], 12, (inst == CORSAIR_INST_FIDDLE) ? 5 : 2);
    }
    g_song_len[TRACK_TAVERN] = sb_finalize(&sb, g_song_data[TRACK_TAVERN], 2768U, 192U, 88U, 195U);
}

/* ==================== 04: "MIDNIGHT AT THE HELM" (Tempest — 96.7 BPM, 3/4 Dark D minor Hurricane) ==================== */
static void build_track_04_tempest(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        Bb1, D2, F2, G2,   D2, F2, G2, A2,
        D2, Eb2, D2, A2,   Bb1, G2, A2, D2
    };
    static const uint8_t chd[16][3] = {
        {Bb2,D3,F3}, {D3,F3,A3}, {F3,A3,C4}, {G3,Bb3,D4},
        {D3,F3,A3},  {F3,A3,C4}, {G3,Bb3,D4},{A2,Cs3,E3},
        {D3,F3,A3},  {Eb3,G3,Bb3},{D3,F3,A3},{A2,Cs3,E3},
        {Bb2,D3,F3}, {G3,Bb3,D4},{A2,Cs3,E3},{D3,F3,A3}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 12);
        sb_note(&sb, t, 11, CORSAIR_INST_TUBA, bass[bar], 12, 4);
        sb_chord3(&sb, t, 11, CORSAIR_INST_TREMOLO, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 9);
        /* Ominous French Horn swell + haunting minor Celtic Harp drops */
        if ((bar & 1) == 0) {
            sb_note(&sb, t, 10, CORSAIR_INST_BRASS, chd[bar][2], 10, 2);
        }
        sb_note(&sb, t+0, 0, CORSAIR_INST_HARP, (uint8_t)(chd[bar][2] + 12), 8, 6);
        sb_note(&sb, t+6, 0, CORSAIR_INST_HARP, (uint8_t)(chd[bar][1] + 12), 7, 1);

        /* Distant booming Timpani thunder + deep Bronze Ship's Bell tolls! */
        sb_perc(&sb, t, 36, 12, 4);
        if (bar == 0 || bar == 8) sb_note(&sb, t, 0, CORSAIR_INST_BELL, D4, 11, 6);
        if (bar == 8) sb_perc(&sb, t, 49, 9, 2);
    }
    /* Transcribed haunting Tempest lament (Tin Whistle -> Fiddle over Neapolitan Eb2 storm swell!) */
    static const uint8_t mn[] = {
        A4, F4, G4, F4, D4, A4, G4, E4,  D4, E4, F4, A4, F4,
        E4, Fs5, F5, D5, F5, Ab5, A5, G5,
        E5, D5, F5, F5, D5, Bb4,  E4, Bb4, F4, E4, F5, D5,
        G4, D4, F4, E4, D4, A4, D5
    };
    static const uint8_t mt[] = {
          2, 6,10,14,18,22,26,30,  36,40,44,48,54,
         60,64,70,74,80,84,88,92,
         96,100,104,108,112,116,  120,124,128,132,136,142,
        148,154,160,168,174,180,186
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 6;
        if (d > 8) d = 8;
        sb_note(&sb, t, d, (t < 96) ? CORSAIR_INST_WHISTLE : CORSAIR_INST_FIDDLE, mn[i], 12, 3);
    }
    g_song_len[TRACK_TEMPEST] = sb_finalize(&sb, g_song_data[TRACK_TEMPEST], 3420U, 192U, 148U, 190U);
}

/* ==================== 05: "BOUND FOR THE HORIZON" (Main Title Overture — 106.5 BPM, 6/8 Modal Anthem) ==================== */
static void build_track_05_title(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        F2, F2, G2, A2,   F2, G2, E2, A2,
        E2, A2, C2, G2,   F2, G2, A2, E2
    };
    static const uint8_t chd[16][3] = {
        {F3,A3,C4}, {F3,A3,C4}, {G3,B3,D4}, {A3,C4,E4},
        {F3,A3,C4}, {G3,B3,D4}, {E3,G3,B3}, {A3,C4,E4},
        {E3,G3,B3}, {A3,C4,E4}, {C3,E3,G3}, {G3,B3,D4},
        {F3,A3,C4}, {G3,B3,D4}, {A3,C4,E4}, {E3,Ab3,B3}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 12);
        /* Soft golden sunset intro (bars 0..7) swelling into full heroic anthem (bars 8..15)! */
        sb_note(&sb, t, 11, CORSAIR_INST_CELLO_BASS, bass[bar], (bar >= 8) ? 13 : 9, 4);
        sb_chord3(&sb, t, 11, CORSAIR_INST_STRINGS, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, (bar >= 8) ? 10 : 6);
        /* Rolling Celtic Harp arpeggio */
        sb_note(&sb, t+0,  0, CORSAIR_INST_HARP, chd[bar][0], 8, 6);
        sb_note(&sb, t+3,  0, CORSAIR_INST_HARP, chd[bar][1], 8, 5);
        sb_note(&sb, t+6,  0, CORSAIR_INST_HARP, chd[bar][2], 9, 7);
        sb_note(&sb, t+9,  0, CORSAIR_INST_HARP, chd[bar][1], 7, 5);

        if (bar >= 8) {
            /* Triumphant French Horn & Orchestra Percussion swell! */
            sb_note(&sb, t, 10, CORSAIR_INST_BRASS, chd[bar][2], 12, 2);
            sb_perc(&sb, t+0, 36, 13, 4);
            sb_perc(&sb, t+6, 40, 10, 4);
            if (bar == 8 || bar == 12) sb_perc(&sb, t, 49, 11, 6);
        }
    }
    /* Transcribed Main Title Hook: Lone Whistle at Sunset -> Full Heroic Violin & Horn Anthem! */
    static const uint8_t mn[] = {
        /* A (Sunset Whistle) */ F5, D5, A4, F5,  F5, D5, C6, D6,  D6, G5, D5, D6,  D6, G5, C6, C5,
                                 A5, G5, F5, E5,  D5, G5, B5, A5,  G5, E5, B4, E5,  A5, B5, C6,
        /* B (Heroic Anthem!) */ E5, B5, E6, C6,  C6, A5, C6, D6,  D6, C6, E6, A5,  G5, E5, G5, A5, G5,
                                 A5, C6, B5, A5,  B5, D6, C6, B5,  C6, E6, D6, C6,  B5, G5, E5
    };
    static const uint8_t mt[] = {
          0, 3, 6, 9,  12,15,18,21,  24,27,30,33,  36,39,42,45,
         48,51,54,57,  60,63,66,69,  72,75,78,81,  84,88,92,
         96,99,102,105, 108,111,114,117, 120,123,126,129, 132,135,138,140,142,
        144,147,150,153, 156,159,162,165, 168,171,174,177, 180,184,188
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 4;
        if (d > 6) d = 6;
        if (t < 96) {
            sb_note(&sb, t, d, CORSAIR_INST_WHISTLE, mn[i], 11, 3);
        } else {
            sb_note(&sb, t, d, CORSAIR_INST_FIDDLE, mn[i], 13, 3);
            if ((i & 1) == 0) sb_note(&sb, t, d, CORSAIR_INST_WHISTLE, (uint8_t)(mn[i] - 12), 9, 5);
        }
    }
    g_song_len[TRACK_TITLE] = sb_finalize(&sb, g_song_data[TRACK_TITLE], 3105U, 192U, 136U, 195U);
}

/* ==================== 06: "MIDNIGHT PASSAGE" (Silver Horizon — 74.3 BPM, 3/4 Serene D minor Lullaby) ==================== */
static void build_track_06_night(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        D2, A2, D2, F2,   D2, A2, G2, A2,
        F2, C2, Bb1, C2,  E2, Bb1, D2, A2
    };
    static const uint8_t chd[16][3] = {
        {D3,F3,A3}, {A2,E3,A3},  {D3,F3,A3}, {F3,A3,C4},
        {D3,F3,A3}, {A2,E3,A3},  {G3,Bb3,D4},{A2,Cs3,E3},
        {F3,A3,C4}, {C3,E3,G3},  {Bb2,D3,F3},{C3,E3,G3},
        {E3,G3,Bb3},{Bb2,D3,F3}, {D3,F3,A3}, {A2,E3,A3}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 12);
        sb_note(&sb, t, 11, CORSAIR_INST_CELLO_BASS, bass[bar], 8, 4);
        sb_chord3(&sb, t, 11, CORSAIR_INST_STRINGS, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, (bar >= 8) ? 7 : 5);
        /* Delicate Nylon Spanish Guitar & Celtic Harp 3/4 moonlit ocean-swell arpeggios */
        sb_note(&sb, t+0, 0, CORSAIR_INST_LUTE, chd[bar][0], 8, 2);
        sb_note(&sb, t+4, 0, CORSAIR_INST_LUTE, chd[bar][1], 7, 3);
        sb_note(&sb, t+8, 0, CORSAIR_INST_LUTE, chd[bar][2], 8, 2);
        sb_note(&sb, t+2, 0, CORSAIR_INST_HARP, (uint8_t)(chd[bar][2] + 12), 7, 6);
        sb_note(&sb, t+6, 0, CORSAIR_INST_HARP, (uint8_t)(chd[bar][1] + 12), 6, 5);
        if (bar >= 8 && (bar & 1) == 0) {
            sb_note(&sb, t, 10, CORSAIR_INST_BRASS, chd[bar][0]+12, 7, 1);
        }
    }
    /* Transcribed serene wooden flute lullaby under the Caribbean stars */
    static const uint8_t mn[] = {
        D5, F5, A5, D5,  D5, F5, A5, D6,  D5, F5, A5, F5,  D5, F5, E5,
        F5, Bb5, C6, C5,  E5, C5, C6, C5,  E5, C6, D6, A5,  F5, D5, E5, D5
    };
    static const uint8_t mt[] = {
          0, 6,12,18,  24,30,36,42,  48,56,64,72,  80,86,90,
         96,102,108,114, 120,126,132,138, 144,150,156,162, 168,174,180,186
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 6;
        if (d > 8) d = 8;
        sb_note(&sb, t, d, CORSAIR_INST_WHISTLE, mn[i], 10, 5);
    }
    g_song_len[TRACK_NIGHT] = sb_finalize(&sb, g_song_data[TRACK_NIGHT], 4450U, 192U, 152U, 185U);
}

/* ==================== 07: "HARBOR TO HORIZON" (Chart & Compass — 121.5 BPM, 4/4 Brisk Exploration) ==================== */
static void build_track_07_overworld(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        F2, D2, G2, A2,   D2, C2, D2, F2,
        A2, E2, C2, D2,   A2, G2, Bb1, C2
    };
    static const uint8_t chd[16][3] = {
        {F3,A3,C4}, {D3,F3,A3}, {G3,Bb3,D4}, {A2,Cs3,E3},
        {D3,F3,A3}, {C3,E3,G3}, {D3,F3,A3},  {F3,A3,C4},
        {A2,C3,E3}, {E3,G3,B3}, {C3,E3,G3},  {D3,F3,A3},
        {A2,C3,E3}, {G3,Bb3,D4},{Bb2,D3,F3}, {C3,E3,G3}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 16);
        /* Nimble walking acoustic cello bassline */
        sb_note(&sb, t+0, 6, CORSAIR_INST_CELLO_BASS, bass[bar], 11, 4);
        sb_note(&sb, t+8, 6, CORSAIR_INST_CELLO_BASS, (uint8_t)(bass[bar] + 7), 10, 4);
        /* Crisp Renaissance Mandolin & Baroque Harpsichord propulsion! */
        sb_note(&sb, t+0,  0, CORSAIR_INST_MANDOLIN, chd[bar][0]+12, 9, 2);
        sb_note(&sb, t+4,  0, CORSAIR_INST_MANDOLIN, chd[bar][1]+12, 8, 2);
        sb_note(&sb, t+8,  0, CORSAIR_INST_MANDOLIN, chd[bar][2]+12, 9, 3);
        sb_note(&sb, t+12, 0, CORSAIR_INST_MANDOLIN, chd[bar][1]+12, 8, 2);

        sb_chord3(&sb, t+4,  0, CORSAIR_INST_HARPSICHORD, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 7);
        sb_chord3(&sb, t+12, 0, CORSAIR_INST_HARPSICHORD, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 7);

        /* Light marching snare brushes & tambourine */
        sb_perc(&sb, t+0,  40, 8, 4);
        sb_perc(&sb, t+4,  38, 6, 5);
        sb_perc(&sb, t+8,  42, 6, 3);
        sb_perc(&sb, t+12, 38, 7, 5);
    }
    /* Transcribed jaunty Chart & Compass Flute + Mandolin lead */
    static const uint8_t mn[] = {
        /* A */ Bb4, F4, A4, G4, Bb4, D5,  Bb4, F4, A4, E4, A4, E4,
                A4, D5, A4, D5, D5,      D5, D6, F5, A5, A4, F4,
                G4, A4, Bb4, A4, G4, F4, E4, G4, A4, C5, D5, F5,
        /* B */ F5, E5, A4, C6, G5,      E5, G5, F5, E5, D5,
                A4, D5, A4, F4, D5, A4, Bb4,  F5, Bb5, D6, C6, Bb5, A5
    };
    static const uint16_t mt[] = {
          0, 2, 4, 8,10,14,  16,18,20,22,24,28,
         32,36,40,44,46,     48,52,56,60,62,64,
         72,76,80,84,88,92,  96,100,104,108,112,120,
        128,132,136,140,142, 144,148,152,154,156,
        160,164,168,172,176,184,188, 192,198,204,212,224,236
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 8;
        if (d > 8) d = 8;
        sb_note(&sb, t, d, CORSAIR_INST_WHISTLE, mn[i], 11, 5);
        if (t >= 128) sb_note(&sb, t, 0, CORSAIR_INST_MANDOLIN, mn[i], 9, 2);
    }
    g_song_len[TRACK_OVERWORLD] = sb_finalize(&sb, g_song_data[TRACK_OVERWORLD], 2722U, 256U, 95U, 195U);
}

/* ==================== 08: "CANNON FIRE AND SALT" (Iron & Powder Siege — 145 BPM, 4/4 Imperial Boss!) ==================== */
static void build_track_08_siege(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        D2, Cs2, D2, G2,   D2, D2, Cs2, A2,
        D2, F2,  G2, A2,   D2, Bb1, C2, F2
    };
    static const uint8_t chd[16][3] = {
        {D3,F3,A3}, {Cs3,E3,G3}, {D3,F3,A3}, {G3,Bb3,D4},
        {D3,F3,A3}, {D3,F3,A3},  {Cs3,E3,A3},{A2,Cs3,E3},
        {D3,F3,A3}, {F3,A3,C4},  {G3,Bb3,D4},{A2,Cs3,E3},
        {D3,F3,A3}, {Bb2,D3,F3}, {C3,E3,G3}, {F3,A3,C4}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 16);
        /* Towering Low Tuba + Tremolo Strings + Blaring War Brass */
        sb_note(&sb, t, 14, CORSAIR_INST_TUBA, bass[bar], 14, 4);
        sb_chord3(&sb, t, 14, CORSAIR_INST_TREMOLO, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 10);
        if (bar >= 8) {
            sb_note(&sb, t+0, 6, CORSAIR_INST_BRASS, chd[bar][2], 13, 2);
            sb_note(&sb, t+8, 6, CORSAIR_INST_BRASS, chd[bar][0]+12, 12, 6);
        }
        /* Rapid Baroque Harpsichord dramatic arpeggio runs! */
        sb_note(&sb, t+0,  0, CORSAIR_INST_HARPSICHORD, chd[bar][0]+12, 9, 6);
        sb_note(&sb, t+4,  0, CORSAIR_INST_HARPSICHORD, chd[bar][1]+12, 9, 5);
        sb_note(&sb, t+8,  0, CORSAIR_INST_HARPSICHORD, chd[bar][2]+12, 9, 6);
        sb_note(&sb, t+12, 0, CORSAIR_INST_HARPSICHORD, chd[bar][0]+24, 9, 5);

        /* Relentless War Timpani + Blacksmith Anvil Strikes (52)! */
        sb_perc(&sb, t+0,  36, 15, 4);
        sb_perc(&sb, t+4,  52, 10, 6); /* Anvil clang! */
        sb_perc(&sb, t+8,  36, 14, 4);
        sb_perc(&sb, t+12, 38, 13, 2);
        if (bar == 8 || bar == 12) sb_perc(&sb, t, 49, 13, 6);
    }
    /* Transcribed Imperial Siege Fanfare (Brass + Violin unison!) */
    static const uint8_t mn[] = {
        D5, C5, D5, F5, G5, D5, G5,  F5, D5, A5, D5, D6, F5,
        G5, A5, D5, F5, D5, E5,      Cs6, F5, D5, F5, E5, D5,
        F5, D5, D6, G5, Bb5,         A5, Bb5, A5, F5, Bb5, A5, Cs5,
        A5, D6, A5, F6, F5, A5,      C5, G5, C6, F5, G5, F5
    };
    static const uint16_t mt[] = {
          0, 4, 8,12,16,20,24,   32,36,40,44,48,56,
         64,68,72,76,84,92,      96,100,104,108,116,120,
        128,132,136,140,144,    148,152,160,164,168,172,176,
        192,196,200,204,212,220, 224,228,232,240,248,252
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 4;
        if (d > 8) d = 8;
        sb_note(&sb, t, d, CORSAIR_INST_BRASS, mn[i], 13, 3);
        if (t >= 128) sb_note(&sb, t, d, CORSAIR_INST_FIDDLE, mn[i], 12, 5);
    }
    g_song_len[TRACK_SIEGE] = sb_finalize(&sb, g_song_data[TRACK_SIEGE], 2281U, 256U, 118U, 200U);
}

/* ==================== 09: "STEEL AGAINST THE PLANK" (Boarding Duel — 152 BPM, 3/4 Spanish Flamenco Am/E Phrygian!) ==================== */
static void build_track_09_boarding(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        A2, E2, D2, A2,   G2, C2, E2, A2,
        B1, F2, E2, A2,   D2, E2, A2, E2
    };
    /* Authentic Andalusian Flamenco chords with E7 (Ab/G# leading tone!) */
    static const uint8_t chd[16][3] = {
        {A2,C3,E3}, {E3,Ab3,B3}, {D3,F3,A3}, {A2,C3,E3},
        {G3,B3,D4}, {C3,E3,G3},  {E3,Ab3,B3},{A2,C3,E3},
        {B2,D3,F3}, {F3,A3,C4},  {E3,Ab3,B3},{A2,C3,E3},
        {D3,F3,A3}, {E3,Ab3,B3}, {A2,C3,E3}, {E3,Ab3,B3}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 12);
        sb_note(&sb, t+0, 5, CORSAIR_INST_CELLO_BASS, bass[bar], 12, 4);
        /* Virtuosic Flamenco Acoustic Guitar rasgueado strums! */
        sb_chord3(&sb, t+0, 0, CORSAIR_INST_LUTE, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 11);
        sb_chord3(&sb, t+4, 0, CORSAIR_INST_LUTE, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12,  9);
        sb_chord3(&sb, t+8, 0, CORSAIR_INST_LUTE, chd[bar][0]+12, chd[bar][1]+12, chd[bar][2]+12, 10);
        /* Sharp orchestral string stabs on beat 1 */
        sb_note(&sb, t+0, 3, CORSAIR_INST_PIZZICATO, chd[bar][2]+12, 10, 6);

        /* Driving Wooden Cajon (46) + Crisp Spanish Castanets (44)! */
        sb_perc(&sb, t+0,  46, 13, 4);
        sb_perc(&sb, t+2,  44,  9, 6);
        sb_perc(&sb, t+4,  44,  8, 2);
        sb_perc(&sb, t+6,  46, 11, 4);
        sb_perc(&sb, t+8,  44, 10, 6);
        sb_perc(&sb, t+10, 44,  8, 2);
    }
    /* Transcribed fiery Solo Violin sword-duel flourishes (E Phrygian Dominant!) */
    static const uint8_t mn[] = {
        /* A */ A5, A5, B5, C6, Ab5, F5,  A5, F5, E5, G5, E5, C5,
                F5, A5, E5, A5, C6, Ab5, F5, D5,  G5, D5, F5, D6, B5, A5,
        /* B */ F5, E5, C6, A5, F5, C6,  A5, D5, E5, B5, F5, G5, A5,
                F5, A5, C6, F5, Ab5, A5, Ab5,  A5, B5, Ab5, C6, E6, C6, A5
    };
    static const uint8_t mt[] = {
          0, 3, 6, 8,10,12,  16,18,22,26,28,32,
         36,40,44,48,52,56,60,64, 72,76,80,84,88,92,
         96,100,104,108,112,116,  120,124,128,132,136,140,144,
        148,152,156,160,164,168,172, 176,180,182,184,186,188,190
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 2;
        if (d > 6) d = 6;
        sb_note(&sb, t, d, CORSAIR_INST_FIDDLE, mn[i], 13, 3);
    }
    g_song_len[TRACK_BOARDING] = sb_finalize(&sb, g_song_data[TRACK_BOARDING], 2176U, 192U, 96U, 200U);
}

/* ==================== 10: "SUNKEN MAPS AND SALTED AIR" (Skeleton Cay — 92 BPM, 4/4 Eerie D minor Treasure Hunt) ==================== */
static void build_track_10_cove(void) {
    SongBuild sb; memset(&sb, 0, sizeof(sb));
    static const uint8_t bass[16] = {
        D2, D2, A2, D2,   D2, C2, Bb1, A1,
        F2, Bb1, A2, G2,  G2, A2, D2,  A2
    };
    static const uint8_t chd[16][3] = {
        {D3,F3,A3}, {D3,F3,A3}, {A2,E3,A3}, {D3,F3,A3},
        {D3,F3,A3}, {C3,E3,G3}, {Bb2,D3,F3},{A2,Cs3,E3},
        {F3,A3,C4}, {Bb2,D3,F3},{A2,C3,E3}, {G3,Bb3,D4},
        {G3,Bb3,D4},{A2,Cs3,E3},{D3,F3,A3}, {A2,Cs3,E3}
    };
    for (int bar = 0; bar < 16; bar++) {
        uint16_t t = (uint16_t)(bar * 16);
        /* Secretive creeping Pizzicato bass + resonant Wooden Tropical Marimba! */
        sb_note(&sb, t+0,  0, CORSAIR_INST_PIZZICATO, bass[bar]+12, 11, 4);
        sb_note(&sb, t+8,  0, CORSAIR_INST_PIZZICATO, chd[bar][1],   9, 3);
        sb_note(&sb, t+12, 0, CORSAIR_INST_PIZZICATO, chd[bar][2],   8, 5);

        /* Resonant Wooden Marimba mysterious pulse */
        sb_note(&sb, t+0,  0, CORSAIR_INST_MARIMBA, chd[bar][0]+12, 10, 6);
        sb_note(&sb, t+6,  0, CORSAIR_INST_MARIMBA, chd[bar][2]+12,  8, 2);
        sb_note(&sb, t+10, 0, CORSAIR_INST_MARIMBA, chd[bar][1]+12,  9, 6);

        /* Shimmering soft Celtic Harp harmonic on bar downbeats + subtle Lute */
        if ((bar & 1) == 0) {
            sb_note(&sb, t+4, 0, CORSAIR_INST_HARP, (uint8_t)(chd[bar][2] + 24), 7, 1);
            sb_note(&sb, t+0, 0, CORSAIR_INST_LUTE, chd[bar][0], 7, 5);
        }
        /* Soft wooden shaker / subtle ghost perc */
        sb_perc(&sb, t+4,  42, 4, 6);
        sb_perc(&sb, t+12, 42, 4, 2);
    }
    /* Transcribed hushed Alto Flute (WHISTLE) + Wooden Marimba treasure-cove mystery melody! */
    static const uint8_t mn[] = {
        /* A */ E5, G5, A5, D6, E5, D6,  D6, C6, D6, F5, C6, F5,
                A5, A5, F5, A5, F5,      G5, F5, E5, D5, Cs5, E5,
        /* B */ F5, Bb5, D5, F5, Bb5,    F5, A5, E5, A5, D5, Bb5,
                Bb5, E5, Cs5, E5, G5, Bb5, D6,  D5, F5, D5
    };
    static const uint16_t mt[] = {
          0, 4, 8,12,20,24,   32,40,48,54,58,62,
         64,72,80,88,92,      96,102,108,112,118,124,
        128,134,140,144,154, 160,166,172,176,182,188,
        192,198,204,210,216,222,228, 236,244,250
    };
    int nm = (int)(sizeof(mn) / sizeof(mn[0]));
    for (int i = 0; i < nm; i++) {
        uint16_t t = mt[i];
        uint16_t d = (i + 1 < nm) ? (uint16_t)(mt[i+1] - t) : 6;
        if (d > 8) d = 8;
        sb_note(&sb, t, d, CORSAIR_INST_WHISTLE, mn[i], 10, 3);
        if ((i & 1) == 0) sb_note(&sb, t, 0, CORSAIR_INST_MARIMBA, (uint8_t)(mn[i] - 12), 8, 5);
    }
    g_song_len[TRACK_COVE] = sb_finalize(&sb, g_song_data[TRACK_COVE], 3595U, 256U, 132U, 195U);
}

static void apply_audio_routing(void) {
    if (g_mode == MUSIC_MODE_OFF) {
        aux_music_set_volume(0);
        ost_stream_set_volume(0);
        ost_stream_select(-1);
        return;
    }
    bool use_ost = (g_source == MUSIC_SRC_OST && ost_stream_available());
    if (use_ost) {
        aux_music_set_volume(0);
        ost_stream_set_volume(195);
        ost_stream_select((int)g_active_track);
    } else {
        ost_stream_set_volume(0);
        ost_stream_select(-1);
        int sid = (int)g_active_track;
        if (sid < 0 || sid >= TRACK_COUNT) sid = 0;
        if (sid != g_active_synth) {
            g_active_synth = sid;
            aux_music_load_song(g_song_data[sid], g_song_len[sid]);
        }
        aux_music_set_volume(195);
    }
}

void music_init(void) {
    if (g_inited) return;
    build_track_01_trade_winds();
    build_track_02_broadside();
    build_track_03_tavern();
    build_track_04_tempest();
    build_track_05_title();
    build_track_06_night();
    build_track_07_overworld();
    build_track_08_siege();
    build_track_09_boarding();
    build_track_10_cove();

    bool has_ost = ost_stream_init();
    g_inited = true;
    g_mode = MUSIC_MODE_AUTO;
    g_source = has_ost ? MUSIC_SRC_OST : MUSIC_SRC_SYNTH;
    g_active_track = TRACK_TITLE;
    g_active_synth = -1;
    apply_audio_routing();
}

const uint8_t *music_get_song_bytes(MusicTrackId id, uint32_t *out_bytes) {
    if (!g_inited) music_init();
    if (id < 0 || id >= TRACK_COUNT) id = TRACK_HIGH_SEAS;
    if (out_bytes) *out_bytes = g_song_len[id];
    return g_song_data[id];
}

static void switch_track(MusicTrackId id) {
    if (!g_inited) music_init();
    if (id < 0 || id >= TRACK_COUNT) id = TRACK_HIGH_SEAS;
    if (id == g_active_track) return;
    g_active_track = id;
    apply_audio_routing();
}

void music_set_source(MusicSource src) {
    if (!g_inited) music_init();
    if (src == MUSIC_SRC_OST && !ost_stream_available()) src = MUSIC_SRC_SYNTH;
    g_source = src;
    apply_audio_routing();
}

MusicSource music_get_source(void) {
    return g_source;
}

const char *music_source_name(MusicSource src) {
    if (src == MUSIC_SRC_OST) return ost_stream_available() ? "STUDIO OST" : "NO OST FILES";
    return "AUX SYNTH";
}

void music_set_mode(MusicMode m) {
    if (!g_inited) music_init();
    g_mode = m;
    if (m >= MUSIC_MODE_HIGH_SEAS && m <= MUSIC_MODE_COVE) {
        g_active_track = (MusicTrackId)(m - MUSIC_MODE_HIGH_SEAS);
    }
    apply_audio_routing();
}

MusicMode music_get_mode(void) {
    return g_mode;
}

const char *music_mode_name(MusicMode m) {
    switch (m) {
        case MUSIC_MODE_AUTO:      return "AUTO SCORE";
        case MUSIC_MODE_HIGH_SEAS: return "SOVEREIGN TIDE";
        case MUSIC_MODE_BATTLE:    return "SAILS ON FIRE";
        case MUSIC_MODE_TAVERN:    return "DOCKSIDE NOON";
        case MUSIC_MODE_TEMPEST:   return "MIDNIGHT HELM";
        case MUSIC_MODE_TITLE:     return "HORIZON THEME";
        case MUSIC_MODE_NIGHT:     return "NIGHT PASSAGE";
        case MUSIC_MODE_OVERWORLD: return "HARBOR HORIZON";
        case MUSIC_MODE_SIEGE:     return "CANNON & SALT";
        case MUSIC_MODE_BOARDING:  return "STEEL ON PLANK";
        case MUSIC_MODE_COVE:      return "SUNKEN MAPS";
        case MUSIC_MODE_OFF:       return "MUSIC OFF";
        default:                   return "AUTO";
    }
}

void music_update_context(MusicContext ctx) {
    if (!g_inited || g_mode != MUSIC_MODE_AUTO) return;
    MusicTrackId want = TRACK_HIGH_SEAS;
    switch (ctx) {
        case MUSIC_CTX_TITLE:     want = TRACK_TITLE;     break;
        case MUSIC_CTX_OVERWORLD: want = TRACK_OVERWORLD; break;
        case MUSIC_CTX_PORT:      want = TRACK_TAVERN;    break;
        case MUSIC_CTX_SIEGE:     want = TRACK_SIEGE;     break;
        case MUSIC_CTX_BATTLE:    want = TRACK_BATTLE;    break;
        case MUSIC_CTX_BOARDING:  want = TRACK_BOARDING;  break;
        case MUSIC_CTX_TEMPEST:   want = TRACK_TEMPEST;   break;
        case MUSIC_CTX_NIGHT:     want = TRACK_NIGHT;     break;
        case MUSIC_CTX_COVE:      want = TRACK_COVE;      break;
        default:                  want = TRACK_HIGH_SEAS; break;
    }
    switch_track(want);
}

void music_update(bool in_combat, bool is_storm_or_night, bool in_port) {
    MusicContext ctx = in_port ? MUSIC_CTX_PORT
                     : (in_combat ? MUSIC_CTX_BATTLE
                     : (is_storm_or_night ? MUSIC_CTX_TEMPEST : MUSIC_CTX_HIGH_SEAS));
    music_update_context(ctx);
}
