#ifndef CORSAIR_OST_STREAM_H
#define CORSAIR_OST_STREAM_H

#include <stdint.h>
#include <stdbool.h>

/* 10 Studio Lyria OST tracks encoded as 22.05 kHz Stereo 4:1 IMA-ADPCM (.adp) */
#define OST_TRACK_COUNT 10

bool ost_stream_init(void);
void ost_stream_shutdown(void);
bool ost_stream_available(void);

/* Select target track [0..9] (smooth fade transition); pass -1 to silence/stop */
void ost_stream_select(int track_idx);
void ost_stream_set_volume(int vol_0_255);

/* Mix 'frames' stereo S16LE samples into 'stereo_buf' (called from 22.05 kHz SDL audio callback) */
void ost_stream_mix_s16(int16_t *stereo_buf, int frames);

#endif /* CORSAIR_OST_STREAM_H */
