#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

/* Fast C Polyphonic Music Analyzer:
 * Extracts BPM, musical key, time-signature feel, and beat-by-beat:
 *   - Dominant Bass MIDI note (36..59)
 *   - Top 3 Chord Pitch Classes (Chroma)
 *   - Prominent Lead Melody MIDI note (60..91)
 *   - Percussion / Onset Energy (for drum groove!)
 */

static const char *k_note_names[12] = {
    "C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"
};

static double goertzel_mag(const float *x, int N, double freq, double sr) {
    double w = 2.0 * M_PI * freq / sr;
    double coeff = 2.0 * cos(w);
    double s0 = 0.0, s1 = 0.0, s2 = 0.0;
    for (int i = 0; i < N; i++) {
        /* Hann window */
        double win = 0.5 - 0.5 * cos(2.0 * M_PI * (double)i / (double)(N - 1));
        s0 = (double)x[i] * win + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    double p = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    return (p > 0.0) ? sqrt(p) / (double)N : 0.0;
}

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    const char *label = argv[1];
    double sr = 11025.0;

    /* Read up to 65 seconds of mono 11025 Hz S16LE from stdin */
    int max_s = (int)(sr * 65.0);
    int16_t *raw = (int16_t *)malloc((size_t)max_s * sizeof(int16_t));
    int n = 0;
    while (n < max_s) {
        size_t got = fread(raw + n, sizeof(int16_t), (size_t)(max_s - n), stdin);
        if (got == 0) break;
        n += (int)got;
    }
    float *sig = (float *)malloc((size_t)n * sizeof(float));
    for (int i = 0; i < n; i++) sig[i] = (float)raw[i] / 32768.0f;
    free(raw);

    /* 1. Onset envelope every 10 ms (110 samples) for exact BPM autocorrelation! */
    int hop = 110;
    int n_env = n / hop;
    float *env = (float *)calloc((size_t)n_env, sizeof(float));
    float prev_e = 0.0f;
    for (int i = 0; i < n_env; i++) {
        float e = 0.0f;
        for (int k = 0; k < hop; k++) {
            float v = sig[i * hop + k];
            e += v * v;
        }
        e = sqrtf(e / (float)hop);
        float diff = e - prev_e;
        env[i] = (diff > 0.0f) ? diff : 0.0f;
        prev_e = e;
    }

    /* Autocorrelate onset envelope across 70..168 BPM */
    double best_bpm = 112.0, best_ac = -1.0;
    for (int bpm_x2 = 140; bpm_x2 <= 336; bpm_x2++) {
        double bpm = (double)bpm_x2 * 0.5;
        double lag_f = (60.0 / bpm) * (sr / (double)hop);
        int lag = (int)llround(lag_f);
        int lag2 = lag * 2;
        if (lag2 >= n_env) continue;
        double ac = 0.0;
        int cnt = n_env - lag2;
        for (int i = 0; i < cnt; i++) {
            ac += (double)env[i] * ((double)env[i + lag] + 0.65 * (double)env[i + lag2]);
        }
        ac /= (double)cnt;
        /* Gentle musical preference for 84..152 BPM to avoid octave-double/half confusion */
        if (bpm < 82.0 || bpm > 156.0) ac *= 0.85;
        if (ac > best_ac) { best_ac = ac; best_bpm = bpm; }
    }

    /* Find strongest beat phase offset */
    double beat_sec = 60.0 / best_bpm;
    int beat_env = (int)llround(beat_sec * (sr / (double)hop));
    int best_off = 0;
    double best_ph = -1.0;
    for (int off = 0; off < beat_env; off++) {
        double s = 0.0;
        for (int t = off; t < n_env; t += beat_env) s += env[t];
        if (s > best_ph) { best_ph = s; best_off = off; }
    }
    double t0_sec = (double)best_off * (double)hop / sr;

    /* 2. Global Chroma Key Detection (C..B) across first 45s */
    double chroma[12] = {0};
    int win_n = 2048;
    for (int pos = 0; pos + win_n < n && pos < (int)(sr * 45.0); pos += 2048) {
        for (int midi = 36; midi <= 83; midi++) {
            double f = 440.0 * pow(2.0, (double)(midi - 69) / 12.0);
            chroma[midi % 12] += goertzel_mag(sig + pos, win_n, f, sr);
        }
    }
    /* Krumhansl-Kessler Major & Minor key profiles */
    static const double maj_p[12] = {6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88};
    static const double min_p[12] = {6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17};
    int best_key = 0, best_minor = 0;
    double best_kscore = -1e9;
    for (int k = 0; k < 12; k++) {
        double sm = 0, sn = 0;
        for (int i = 0; i < 12; i++) {
            sm += chroma[(k + i) % 12] * maj_p[i];
            sn += chroma[(k + i) % 12] * min_p[i];
        }
        if (sm > best_kscore) { best_kscore = sm; best_key = k; best_minor = 0; }
        if (sn > best_kscore) { best_kscore = sn; best_key = k; best_minor = 1; }
    }

    printf("============================================================\n");
    printf("TRACK: %s | BPM=%.1f | KEY=%s %s | T0=%.2fs\n",
           label, best_bpm, k_note_names[best_key], best_minor ? "minor" : "major", t0_sec);

    /* 3. Extract 32 eighth-note steps (16 beats = 4 full bars) from two main sections:
     *    Section A (starting around 10s in, after intro) and Section B (starting around 34s in, climax!) */
    double sec_starts[2] = { 10.0, 34.0 };
    for (int sc = 0; sc < 2; sc++) {
        /* Snap start to beat grid */
        double kbeats = floor((sec_starts[sc] - t0_sec) / beat_sec);
        double st = t0_sec + kbeats * beat_sec;
        printf("--- %s (t=%.1fs, 8th-note grid: Bass | Melody | TopChroma) ---\n",
               sc == 0 ? "SECTION A" : "SECTION B", st);

        double step_sec = beat_sec * 0.5; /* 8th note */
        int step_w = (int)(step_sec * sr);
        if (step_w < 1024) step_w = 1024;
        if (step_w > 4096) step_w = 4096;

        for (int b = 0; b < 32; b++) {
            int pos = (int)((st + (double)b * step_sec) * sr);
            if (pos + step_w >= n) break;

            /* Bass (MIDI 36..57) */
            int best_b = 36; double best_bv = 0.0;
            for (int m = 36; m <= 57; m++) {
                double f = 440.0 * pow(2.0, (double)(m - 69) / 12.0);
                double v = goertzel_mag(sig + pos, step_w, f, sr)
                         + 0.45 * goertzel_mag(sig + pos, step_w, f * 2.0, sr);
                if (v > best_bv) { best_bv = v; best_b = m; }
            }
            /* Lead Melody (MIDI 60..88) with harmonic-product boost so fundamentals beat overtones */
            int best_m = 60; double best_mv = 0.0;
            double m_avg = 0.0;
            for (int m = 60; m <= 88; m++) {
                double f = 440.0 * pow(2.0, (double)(m - 69) / 12.0);
                double v1 = goertzel_mag(sig + pos, step_w, f, sr);
                double v2 = (f * 2.0 < sr * 0.46) ? goertzel_mag(sig + pos, step_w, f * 2.0, sr) : 0.0;
                double v = v1 + 0.35 * v2;
                m_avg += v;
                if (v > best_mv) { best_mv = v; best_m = m; }
            }
            m_avg /= 29.0;

            /* Step energy */
            float rms = 0.0f;
            for (int k = 0; k < step_w; k++) rms += sig[pos + k] * sig[pos + k];
            rms = sqrtf(rms / (float)step_w);

            if ((b % 8) == 0) printf("  Bar %d: ", (b / 8) + 1);
            if (best_mv > m_avg * 2.1) {
                printf("[%s%d/%s%d] ", k_note_names[best_b % 12], (best_b / 12) - 1,
                       k_note_names[best_m % 12], (best_m / 12) - 1);
            } else {
                printf("[%s%d/--] ", k_note_names[best_b % 12], (best_b / 12) - 1);
            }
            if ((b % 8) == 7) printf("(rms=%.2f)\n", rms);
        }
    }

    free(env);
    free(sig);
    return 0;
}
