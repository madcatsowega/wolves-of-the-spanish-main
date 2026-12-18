#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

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

typedef struct {
    int32_t pred;
    int32_t idx;
} ImaState;

static inline uint8_t ima_encode_sample(ImaState *st, int16_t sample) {
    int32_t step = k_ima_step[st->idx];
    int32_t diff = (int32_t)sample - st->pred;
    uint8_t nib = 0;
    if (diff < 0) {
        nib = 8;
        diff = -diff;
    }
    int32_t vpdiff = step >> 3;
    if (diff >= step)       { nib |= 4; diff -= step;       vpdiff += step; }
    if (diff >= (step >> 1)){ nib |= 2; diff -= (step >> 1); vpdiff += (step >> 1); }
    if (diff >= (step >> 2)){ nib |= 1;                      vpdiff += (step >> 2); }

    if (nib & 8) st->pred -= vpdiff;
    else         st->pred += vpdiff;
    if (st->pred >  32767) st->pred =  32767;
    if (st->pred < -32768) st->pred = -32768;

    st->idx += k_ima_idx[nib];
    if (st->idx < 0)  st->idx = 0;
    if (st->idx > 88) st->idx = 88;
    return nib;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <out.adp> < raw_22050_s16le_stereo.pcm\n", argv[0]);
        return 1;
    }

    size_t cap = 22050 * 240; /* ~4 minutes initial cap */
    int16_t *pcm = (int16_t *)malloc(cap * 2 * sizeof(int16_t));
    if (!pcm) return 1;

    size_t frames = 0;
    for (;;) {
        if (frames + 4096 > cap) {
            cap *= 2;
            pcm = (int16_t *)realloc(pcm, cap * 2 * sizeof(int16_t));
            if (!pcm) return 1;
        }
        size_t got = fread(pcm + frames * 2, 4, 4096, stdin);
        if (got == 0) break;
        frames += got;
    }

    /* Trim trailing near-silence (< 140 amplitude) so loops wrap tightly */
    while (frames > 22050) {
        int32_t l = abs(pcm[(frames - 1) * 2 + 0]);
        int32_t r = abs(pcm[(frames - 1) * 2 + 1]);
        if (l > 160 || r > 160) break;
        frames--;
    }

    /* Gentle 25 ms (551 frame) loop-edge fade-in/fade-out to guarantee zero clicks on loop wrap! */
    size_t fade = 551;
    if (fade * 2 > frames) fade = frames / 2;
    for (size_t i = 0; i < fade; i++) {
        float g = (float)i / (float)fade;
        pcm[i * 2 + 0] = (int16_t)(pcm[i * 2 + 0] * g);
        pcm[i * 2 + 1] = (int16_t)(pcm[i * 2 + 1] * g);
        size_t j = frames - 1 - i;
        pcm[j * 2 + 0] = (int16_t)(pcm[j * 2 + 0] * g);
        pcm[j * 2 + 1] = (int16_t)(pcm[j * 2 + 1] * g);
    }

    FILE *fp = fopen(argv[1], "wb");
    if (!fp) { free(pcm); return 1; }

    uint32_t hdr[4];
    memcpy(&hdr[0], "ADP1", 4);
    hdr[1] = 22050U;
    hdr[2] = 2U;
    hdr[3] = (uint32_t)frames;
    fwrite(hdr, 4, 4, fp);

    uint8_t *out = (uint8_t *)malloc(frames);
    if (!out) { fclose(fp); free(pcm); return 1; }

    ImaState stL = { 0, 0 }, stR = { 0, 0 };
    for (size_t i = 0; i < frames; i++) {
        uint8_t nl = ima_encode_sample(&stL, pcm[i * 2 + 0]);
        uint8_t nr = ima_encode_sample(&stR, pcm[i * 2 + 1]);
        out[i] = (uint8_t)((nr << 4) | (nl & 0x0FU));
    }
    fwrite(out, 1, frames, fp);
    fclose(fp);
    free(out);
    free(pcm);
    printf("Encoded %s: %zu frames (%.1fs, %.2f MB)\n",
           argv[1], frames, (double)frames / 22050.0, (double)(frames + 16) / (1024.0 * 1024.0));
    return 0;
}
