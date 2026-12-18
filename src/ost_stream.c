#include "ost_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef RETROFW
#include <pthread.h>
#endif

static const char *k_ost_files[OST_TRACK_COUNT] = {
    "01_trade_winds.adp",
    "02_broadside.adp",
    "03_gilded_anchor.adp",
    "04_tempest.adp",
    "05_title_theme.adp",
    "06_silver_horizon.adp",
    "07_chart_compass.adp",
    "08_iron_powder.adp",
    "09_quarterdeck.adp",
    "10_skeleton_cay.adp"
};

static const int16_t k_ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static const int8_t k_ima_idx[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

#define OST_READ_BUF_BYTES 16384

typedef struct {
    bool     inited;
    bool     available;
    char     base_dir[128];

    FILE    *fp;
    int      cur_track;
    int      want_track;
    uint32_t total_frames;
    uint32_t frame_pos;

    int32_t  pred_l, idx_l;
    int32_t  pred_r, idx_r;

    uint8_t  buf[OST_READ_BUF_BYTES];
    size_t   buf_pos;
    size_t   buf_len;

    int32_t  master_vol_q8;  /* 0..255 */
    int32_t  fade_q12;       /* 0..4096 smooth crossfade envelope */
} OstStream;

static OstStream g_ost;
#ifdef RETROFW
static pthread_mutex_t g_ost_mtx = PTHREAD_MUTEX_INITIALIZER;
#define OST_LOCK()   pthread_mutex_lock(&g_ost_mtx)
#define OST_UNLOCK() pthread_mutex_unlock(&g_ost_mtx)
#else
#define OST_LOCK()   ((void)0)
#define OST_UNLOCK() ((void)0)
#endif

static inline int16_t ima_decode_nib(int32_t *pred, int32_t *idx, uint8_t nib) {
    int32_t step = k_ima_step[*idx];
    int32_t diff = step >> 3;
    if (nib & 4) diff += step;
    if (nib & 2) diff += (step >> 1);
    if (nib & 1) diff += (step >> 2);
    if (nib & 8) *pred -= diff;
    else         *pred += diff;
    if (*pred >  32767) *pred =  32767;
    if (*pred < -32768) *pred = -32768;
    *idx += k_ima_idx[nib & 15U];
    if (*idx < 0)  *idx = 0;
    if (*idx > 88) *idx = 88;
    return (int16_t)(*pred);
}

static void ost_close_locked(void) {
    if (g_ost.fp) {
        fclose(g_ost.fp);
        g_ost.fp = NULL;
    }
    g_ost.cur_track = -1;
    g_ost.total_frames = 0;
    g_ost.frame_pos = 0;
    g_ost.buf_pos = 0;
    g_ost.buf_len = 0;
}

static bool ost_open_locked(int track_idx) {
    ost_close_locked();
    if (track_idx < 0 || track_idx >= OST_TRACK_COUNT || !g_ost.available) return false;

    char path[256];
    snprintf(path, sizeof(path), "%s/%s", g_ost.base_dir, k_ost_files[track_idx]);
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;

    uint32_t hdr[4];
    if (fread(hdr, 4, 4, fp) != 4 || memcmp(&hdr[0], "ADP1", 4) != 0 || hdr[3] == 0U) {
        fclose(fp);
        return false;
    }

    g_ost.fp = fp;
    g_ost.cur_track = track_idx;
    g_ost.total_frames = hdr[3];
    g_ost.frame_pos = 0;
    g_ost.pred_l = 0; g_ost.idx_l = 0;
    g_ost.pred_r = 0; g_ost.idx_r = 0;
    g_ost.buf_pos = 0;
    g_ost.buf_len = 0;
    return true;
}

bool ost_stream_init(void) {
    OST_LOCK();
    if (g_ost.inited) {
        bool avail = g_ost.available;
        OST_UNLOCK();
        return avail;
    }
    memset(&g_ost, 0, sizeof(g_ost));
    g_ost.inited = true;
    g_ost.cur_track = -1;
    g_ost.want_track = -1;
    g_ost.master_vol_q8 = 195;
    g_ost.fade_q12 = 0;

    static const char *k_dirs[] = {
        "./music",
        "opk/music",
        "/mnt/music",
        "/home/retrofw/apps/spanish-main/music",
        "/home/retrofw/apps/corsair-plus/music"
    };
    for (int i = 0; i < (int)(sizeof(k_dirs) / sizeof(k_dirs[0])); i++) {
        char probe[256];
        snprintf(probe, sizeof(probe), "%s/%s", k_dirs[i], k_ost_files[0]);
        FILE *fp = fopen(probe, "rb");
        if (fp) {
            fclose(fp);
            snprintf(g_ost.base_dir, sizeof(g_ost.base_dir), "%s", k_dirs[i]);
            g_ost.available = true;
            fprintf(stderr, "SpanishMain: Studio OST (.adp) found in %s\n", g_ost.base_dir);
            break;
        }
    }
    bool avail = g_ost.available;
    OST_UNLOCK();
    return avail;
}

void ost_stream_shutdown(void) {
    OST_LOCK();
    ost_close_locked();
    g_ost.inited = false;
    g_ost.available = false;
    OST_UNLOCK();
}

bool ost_stream_available(void) {
    return g_ost.available;
}

void ost_stream_select(int track_idx) {
    if (track_idx < -1 || track_idx >= OST_TRACK_COUNT) track_idx = 0;
    OST_LOCK();
    g_ost.want_track = track_idx;
    OST_UNLOCK();
}

void ost_stream_set_volume(int vol_0_255) {
    if (vol_0_255 < 0) vol_0_255 = 0;
    if (vol_0_255 > 255) vol_0_255 = 255;
    g_ost.master_vol_q8 = vol_0_255;
}

void ost_stream_mix_s16(int16_t *stereo_buf, int frames) {
    if (!stereo_buf || frames <= 0 || !g_ost.available || g_ost.master_vol_q8 <= 0) return;

    OST_LOCK();
    if (g_ost.want_track < 0 && g_ost.cur_track < 0) {
        OST_UNLOCK();
        return;
    }
    if (g_ost.cur_track < 0 && g_ost.want_track >= 0) {
        if (!ost_open_locked(g_ost.want_track)) {
            OST_UNLOCK();
            return;
        }
        g_ost.fade_q12 = 0;
    }

    int32_t vol_q8 = g_ost.master_vol_q8;
    int32_t fade = g_ost.fade_q12;
    /* ~370 ms smooth fade step per sample at 22050 Hz: 4096 / 8192 = 0.5 -> +1 every 2 samples */
    int i = 0;
    while (i < frames) {
        bool switching = (g_ost.want_track != g_ost.cur_track);
        if (switching) {
            fade -= 1;
            if (fade <= 0) {
                fade = 0;
                if (g_ost.want_track < 0) {
                    ost_close_locked();
                    break;
                }
                if (!ost_open_locked(g_ost.want_track)) {
                    break;
                }
            }
        } else if (fade < 4096) {
            fade += 1;
            if (fade > 4096) fade = 4096;
        }

        if (!g_ost.fp) break;
        if (g_ost.buf_pos >= g_ost.buf_len) {
            uint32_t rem = g_ost.total_frames - g_ost.frame_pos;
            if (rem == 0U) {
                /* Seamless loop back to frame 0! */
                fseek(g_ost.fp, 16L, SEEK_SET);
                g_ost.frame_pos = 0;
                g_ost.pred_l = 0; g_ost.idx_l = 0;
                g_ost.pred_r = 0; g_ost.idx_r = 0;
                rem = g_ost.total_frames;
            }
            size_t want_b = (rem < (uint32_t)OST_READ_BUF_BYTES) ? (size_t)rem : (size_t)OST_READ_BUF_BYTES;
            g_ost.buf_len = fread(g_ost.buf, 1, want_b, g_ost.fp);
            g_ost.buf_pos = 0;
            if (g_ost.buf_len == 0) break;
        }

        uint8_t byte = g_ost.buf[g_ost.buf_pos++];
        g_ost.frame_pos++;
        int32_t sl = (int32_t)ima_decode_nib(&g_ost.pred_l, &g_ost.idx_l, byte & 0x0FU);
        int32_t sr = (int32_t)ima_decode_nib(&g_ost.pred_r, &g_ost.idx_r, (byte >> 4) & 0x0FU);

        /* Scale by master volume & smooth crossfade envelope (~72% headroom so cannon thunder never clips!) */
        int32_t gain_q12 = (fade * vol_q8) >> 8;
        int32_t ml = (int32_t)stereo_buf[i * 2 + 0] + ((sl * gain_q12) >> 12);
        int32_t mr = (int32_t)stereo_buf[i * 2 + 1] + ((sr * gain_q12) >> 12);
        if (ml >  32767) ml =  32767; else if (ml < -32768) ml = -32768;
        if (mr >  32767) mr =  32767; else if (mr < -32768) mr = -32768;
        stereo_buf[i * 2 + 0] = (int16_t)ml;
        stereo_buf[i * 2 + 1] = (int16_t)mr;
        i++;
    }
    g_ost.fade_q12 = fade;
    OST_UNLOCK();
}
