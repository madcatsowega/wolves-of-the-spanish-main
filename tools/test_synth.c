#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "../src/music.h"
#include "../src/music_waves.h"
#include "../aux/corsair_aux_synth.h"

int main(void) {
    music_init();
    static int16_t rev[4096];
    CorsairSynth sy;
    synth_init_mem(&sy, k_studio_wavetables, rev);

    for (int t = 0; t < TRACK_COUNT; t++) {
        uint32_t nb = 0;
        const uint8_t *song = music_get_song_bytes((MusicTrackId)t, &nb);
        const CorsairSongHeader *h = (const CorsairSongHeader *)song;
        synth_init_mem(&sy, k_studio_wavetables, rev);
        synth_reset_song(&sy, song);

        int32_t peak = 0;
        double sum_sq = 0.0;
        int nframes = 22050 * 8; /* 8 seconds audition */
        for (int i = 0; i < nframes; i++) {
            int32_t l = 0, r = 0;
            synth_step_sample(&sy, 195, &l, &r);
            l = synth_soft_clip(l);
            r = synth_soft_clip(r);
            if (abs(l) > peak) peak = abs(l);
            if (abs(r) > peak) peak = abs(r);
            sum_sq += (double)l * (double)l + (double)r * (double)r;
        }
        double rms = sqrt(sum_sq / (2.0 * (double)nframes)) / 32768.0;
        printf("Track %02d %-16s | events=%3u/1020 | bytes=%4u | peak=%5d | rms=%.3f | %s\n",
               t + 1, music_mode_name((MusicMode)(MUSIC_MODE_HIGH_SEAS + t)),
               h->num_events, nb, peak, rms,
               (h->num_events > 100 && h->num_events < 1020 && rms > 0.04) ? "OK" : "CHECK!");
    }
    return 0;
}
