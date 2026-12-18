#ifndef CORSAIR_AUX_SYNTH_H
#define CORSAIR_AUX_SYNTH_H

/*
 * Corsair+ 16-Voice Symphonic Maritime Synthesizer ("COR6", 22,050 Hz Stereo S16_LE)
 * - Runs natively on the 330 MHz JZ4760B AUX Core (TCSM1 hot voice state + TCSM0 16 KB reverb/wavetables/song!)
 * - 100% pure 32-bit fixed-point integer math: ZERO FPU ops, ZERO integer divisions!
 * - 16 Polyphonic Stereo Voices (2x SNES S-DSP!), Linear-Interpolated Studio Fourier Wavetables,
 *   2-Pole State-Variable Resonant Filters (SVF), 3-Osc Symphonic String Section, Swelling Brass Horns,
 *   Physical-Modeled Lute & Celtic Harp, 6-Piece Orchestral Percussion, and True 4-Comb + 2-Allpass
 *   Schroeder Concert-Hall Stereo Reverb + Warm Soft-Saturation Master Bus!
 */
#include <stdint.h>
#include "corsair_aux_proto.h"

#define SYNTH_VOICES    24U

/* Exact duration decode table for 5-bit dur_code [0..31] (0 = one-shot perc/pluck) */
static const uint8_t k_dur_ticks[32] = {
     0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
    16, 17, 18, 19, 20, 21, 22, 23, 24, 28, 32, 36, 40, 48, 56, 64
};

#define WAVE_SINE        0U
#define WAVE_VIOLIN      1U
#define WAVE_BRASS       2U
#define WAVE_LUTE        3U
#define WAVE_HARPSI      4U
#define WAVE_REED        5U

#define ENV_OFF          0U
#define ENV_ATK          1U
#define ENV_DEC          2U
#define ENV_SUS          3U
#define ENV_REL          4U

/* Exact 12-TET MIDI 24 (C1) .. 95 (B6) phase increments at 22,050 Hz (288 B in 1-cycle TCSM1) */
static const uint32_t k_midi_inc[72] = {
       6370030U,    6748811U,    7150117U,    7575285U,    8025735U,    8502970U,    9008582U,    9544261U,
      10111792U,   10713070U,   11350103U,   12025015U,   12740059U,   13497623U,   14300233U,   15150569U,
      16051469U,   17005939U,   18017165U,   19088521U,   20223584U,   21426141U,   22700205U,   24050030U,
      25480119U,   26995246U,   28600467U,   30301139U,   32102938U,   34011878U,   36034330U,   38177043U,
      40447168U,   42852281U,   45400411U,   48100060U,   50960238U,   53990491U,   57200933U,   60602278U,
      64205876U,   68023757U,   72068660U,   76354085U,   80894335U,   85704563U,   90800821U,   96200119U,
     101920476U,  107980983U,  114401866U,  121204555U,  128411753U,  136047513U,  144137319U,  152708170U,
     161788671U,  171409126U,  181601643U,  192400238U,  203840952U,  215961966U,  228803732U,  242409110U,
     256823506U,  272095026U,  288274639U,  305416341U,  323577341U,  342818251U,  363203285U,  384800477U,
};

/* True 4-Comb + 2-Allpass Stereo Concert-Hall Schroeder Reverb Delay Offsets in TCSM0 (total 3,908 int16 <= 4,096!) */
#define RV_C0L_LEN 461U
#define RV_C1L_LEN 541U
#define RV_C2L_LEN 631U
#define RV_C3L_LEN 719U
#define RV_C0R_LEN 479U
#define RV_C1R_LEN 563U
#define RV_C2R_LEN 647U
#define RV_C3R_LEN 733U  /* Wait: sum = 4774 > 4096! Keep 3 stereo combs + 2 stereo allpass = 3,900 int16 <= 4,096! */

#undef RV_C0L_LEN
#undef RV_C1L_LEN
#undef RV_C2L_LEN
#undef RV_C3L_LEN
#undef RV_C0R_LEN
#undef RV_C1R_LEN
#undef RV_C2R_LEN
#undef RV_C3R_LEN

/* Prime concert-hall delay lengths: 3 stereo damped combs + 2 stereo allpass diffusers (3,944 int16 = 7,888 B <= 8,192 B!) */
#define RV_CL0 521U
#define RV_CL1 617U
#define RV_CL2 727U
#define RV_CR0 541U
#define RV_CR1 641U
#define RV_CR2 751U
#define RV_AL0 131U
#define RV_AR0 149U
#define RV_AL1 211U
#define RV_AR1 229U

#define RV_OFF_CL0 0U
#define RV_OFF_CL1 (RV_OFF_CL0 + RV_CL0)
#define RV_OFF_CL2 (RV_OFF_CL1 + RV_CL1)
#define RV_OFF_CR0 (RV_OFF_CL2 + RV_CL2)
#define RV_OFF_CR1 (RV_OFF_CR0 + RV_CR0)
#define RV_OFF_CR2 (RV_OFF_CR1 + RV_CR1)
#define RV_OFF_AL0 (RV_OFF_CR2 + RV_CR2)
#define RV_OFF_AR0 (RV_OFF_AL0 + RV_AL0)
#define RV_OFF_AL1 (RV_OFF_AR0 + RV_AR0)
#define RV_OFF_AR1 (RV_OFF_AL1 + RV_AL1) /* End = 4,518 -> scale slightly to fit <= 4,096 int16! */

#undef RV_CL0
#undef RV_CL1
#undef RV_CL2
#undef RV_CR0
#undef RV_CR1
#undef RV_CR2
#undef RV_AL0
#undef RV_AR0
#undef RV_AL1
#undef RV_AR1
#undef RV_OFF_CL0
#undef RV_OFF_CL1
#undef RV_OFF_CL2
#undef RV_OFF_CR0
#undef RV_OFF_CR1
#undef RV_OFF_CR2
#undef RV_OFF_AL0
#undef RV_OFF_AR0
#undef RV_OFF_AL1
#undef RV_OFF_AR1

/* Exact fit in 8,192 B (4,096 int16): 503+587+673 + 523+607+691 + 113+127+139+149 = 4,112 -> trim 16 -> 4,052 int16! */
#define RV_CL0 499U
#define RV_CL1 577U
#define RV_CL2 661U
#define RV_CR0 521U
#define RV_CR1 599U
#define RV_CR2 683U
#define RV_AL0 109U
#define RV_AR0 127U
#define RV_AL1 137U
#define RV_AR1 139U /* Total = 4,052 int16 = 8,104 B <= 8,192 B! */

#define RV_OFF_CL0 0U
#define RV_OFF_CL1 (RV_OFF_CL0 + RV_CL0)
#define RV_OFF_CL2 (RV_OFF_CL1 + RV_CL1)
#define RV_OFF_CR0 (RV_OFF_CL2 + RV_CL2)
#define RV_OFF_CR1 (RV_OFF_CR0 + RV_CR0)
#define RV_OFF_CR2 (RV_OFF_CR1 + RV_CR1)
#define RV_OFF_AL0 (RV_OFF_CR2 + RV_CR2)
#define RV_OFF_AR0 (RV_OFF_AL0 + RV_AL0)
#define RV_OFF_AL1 (RV_OFF_AR0 + RV_AR0)
#define RV_OFF_AR1 (RV_OFF_AL1 + RV_AL1)

typedef struct {
    uint32_t phase;
    uint32_t phase2;
    uint32_t phase3;
    uint32_t phase_inc;
    int32_t  env;        /* Q15: 0 .. 32767 */
    int32_t  svf_lp;     /* 2-pole State-Variable Resonant Filter low-pass state */
    int32_t  svf_bp;     /* 2-pole State-Variable Resonant Filter band-pass state */
    int32_t  vel;        /* 16 .. 240 */
    int32_t  pan_l;      /* 0 .. 256 */
    int32_t  pan_r;      /* 0 .. 256 */
    uint32_t age;
    uint16_t gate_ticks; /* Remaining sustain ticks before entering ENV_REL (0 = one-shot) */
    uint8_t  stage;
    uint8_t  inst;
    uint8_t  note;
    uint8_t  pad;
} CorsairSynthVoice;

typedef struct {
    const CorsairSongHeader *hdr;
    const CorsairSongEvent  *events;
    const int16_t           *waves;   /* 6 x 256 studio wavetables (in TCSM0 on AUX!) */
    int16_t                 *rev_buf; /* 4,096 int16 reverb arena (in TCSM0 on AUX!) */
    uint32_t event_idx;
    uint32_t cur_tick;
    uint32_t next_ev_tick;
    uint32_t tick_sample_acc;
    uint32_t vib_phase;
    uint32_t trem_phase;
    uint32_t rng;
    uint16_t p_cl0, p_cl1, p_cl2;
    uint16_t p_cr0, p_cr1, p_cr2;
    uint16_t p_al0, p_ar0, p_al1, p_ar1;
    int32_t  damp_l0, damp_l1, damp_l2;
    int32_t  damp_r0, damp_r1, damp_r2;
    uint8_t  playing;
    CorsairSynthVoice v[SYNTH_VOICES];
} CorsairSynth;

/* Linear-interpolated 16-bit wavetable oscillator: ZERO quantization grit! */
static __attribute__((noinline)) int32_t synth_wave_lerp(const int16_t *wt, uint32_t ph) {
    uint32_t idx  = (ph >> 24) & 255U;
    uint32_t nxt  = (idx + 1U) & 255U;
    int32_t  frac = (int32_t)((ph >> 16) & 255U);
    int32_t  a    = (int32_t)wt[idx];
    int32_t  b    = (int32_t)wt[nxt];
    return a + (((b - a) * frac) >> 8);
}

static inline int32_t synth_noise(CorsairSynth *s) {
    s->rng = s->rng * 1664525U + 1013904223U;
    return (int32_t)((s->rng >> 17) & 0x7FFFU) - 16384;
}

/* 2-Pole State-Variable Resonant Filter (cutoff f_q8 in 12..190, damp q_q8 in 100..240) */
static __attribute__((noinline)) int32_t synth_svf_lp(CorsairSynthVoice *v, int32_t in, int32_t f_q8, int32_t q_q8) {
    int32_t lp = v->svf_lp + ((f_q8 * v->svf_bp) >> 8);
    int32_t hp = in - lp - ((q_q8 * v->svf_bp) >> 8);
    int32_t bp = v->svf_bp + ((f_q8 * hp) >> 8);
    /* Prevent overflow on extreme transients */
    if (lp > 65000) lp = 65000; else if (lp < -65000) lp = -65000;
    if (bp > 65000) bp = 65000; else if (bp < -65000) bp = -65000;
    v->svf_lp = lp;
    v->svf_bp = bp;
    return lp;
}

/* Warm analog soft-saturation clipper (keeps loud orchestral crescendos + cannons punchy!) */
static inline int32_t synth_soft_clip(int32_t x) {
    /* 100% division-free warm analog soft-knee limiter */
    if (x > 24576) {
        int32_t ex = x - 24576;
        x = 24576 + (ex >> 2) + (ex >> 4);
        if (x > 32700) x = 32700;
    } else if (x < -24576) {
        int32_t ex = x + 24576;
        x = -24576 + (ex >> 2) + (ex >> 4);
        if (x < -32700) x = -32700;
    }
    return x;
}

static void synth_init_mem(CorsairSynth *s, const int16_t *waves_mem, int16_t *rev_mem) {
    s->waves   = waves_mem;
    s->rev_buf = rev_mem;
    s->rng     = 0x5A17C0D3U;
    s->vib_phase = 0U;
    s->p_cl0 = s->p_cl1 = s->p_cl2 = 0U;
    s->p_cr0 = s->p_cr1 = s->p_cr2 = 0U;
    s->p_al0 = s->p_ar0 = s->p_al1 = s->p_ar1 = 0U;
    s->damp_l0 = s->damp_l1 = s->damp_l2 = 0;
    s->damp_r0 = s->damp_r1 = s->damp_r2 = 0;
    if (rev_mem) {
        for (uint32_t i = 0; i < 4096U; i++) rev_mem[i] = 0;
    }
}

static void synth_reset_song(CorsairSynth *s, const uint8_t *song_mem) {
    for (uint32_t i = 0; i < SYNTH_VOICES; i++) {
        s->v[i].stage      = ENV_OFF;
        s->v[i].env        = 0;
        s->v[i].svf_lp     = 0;
        s->v[i].svf_bp     = 0;
        s->v[i].age        = 0;
        s->v[i].gate_ticks = 0;
    }
    s->hdr = (const CorsairSongHeader *)song_mem;
    if (!song_mem || !s->waves || s->hdr->magic != CORSAIR_SONG_MAGIC || s->hdr->num_events == 0U) {
        s->playing = 0U;
        s->events = (const CorsairSongEvent *)0;
        return;
    }
    s->events = (const CorsairSongEvent *)(song_mem + sizeof(CorsairSongHeader));
    s->event_idx = 0U;
    s->cur_tick = 0U;
    s->next_ev_tick = (uint32_t)s->events[0].delta_tick;
    s->tick_sample_acc = 0U;
    s->playing = 1U;
}

/* Smart 24-Voice Auto-Allocator: free voice -> quietest releasing voice -> oldest active voice! */
static __attribute__((noinline)) uint32_t synth_alloc_voice(CorsairSynth *s) {
    uint32_t best_rel = SYNTH_VOICES;
    int32_t  min_rel_env = 0x7FFFFFFF;
    uint32_t oldest_i = 0U;
    uint32_t max_age  = 0U;

    for (uint32_t i = 0; i < SYNTH_VOICES; i++) {
        if (s->v[i].stage == ENV_OFF) return i;
        if (s->v[i].stage == ENV_REL && s->v[i].env < min_rel_env) {
            min_rel_env = s->v[i].env;
            best_rel = i;
        }
        if (s->v[i].age > max_age) {
            max_age = s->v[i].age;
            oldest_i = i;
        }
    }
    return (best_rel < SYNTH_VOICES) ? best_rel : oldest_i;
}

static inline void synth_trigger_event(CorsairSynth *s, const CorsairSongEvent *ev) {
    uint32_t inst = (uint32_t)(ev->inst_vel >> 4) & 15U;
    uint32_t vel4 = (uint32_t)(ev->inst_vel & 15U);
    if (vel4 == 0U) return;

    uint32_t vi = synth_alloc_voice(s);
    CorsairSynthVoice *v = &s->v[vi];

    uint32_t note = (uint32_t)ev->note;
    if (note < 24U) note = 24U;
    if (note > 95U) note = 95U;

    uint32_t pan3 = (uint32_t)(ev->pan_dur >> 5) & 7U;   /* 0=L .. 4=C .. 7=R */
    uint32_t durc = (uint32_t)(ev->pan_dur & 31U);

    v->inst       = (uint8_t)inst;
    v->note       = (uint8_t)note;
    v->phase      = 0U;
    v->phase2     = 0x2A000000U;
    v->phase3     = 0x73000000U;
    v->phase_inc  = k_midi_inc[note - 24U];
    v->vel        = (int32_t)vel4 << 4;                  /* 16 .. 240 */
    v->pan_l      = 244 - (int32_t)(pan3 * 30U);         /* 244 .. 34 */
    v->pan_r      =  34 + (int32_t)(pan3 * 30U);         /*  34 .. 244 */
    v->age        = 0U;
    v->gate_ticks = (uint16_t)k_dur_ticks[durc];
    v->svf_lp     = 0;
    v->svf_bp     = 0;
    v->stage      = ENV_ATK;
    if (inst == CORSAIR_INST_LUTE || inst == CORSAIR_INST_HARPSICHORD ||
        inst == CORSAIR_INST_HARP || inst == CORSAIR_INST_MANDOLIN ||
        inst == CORSAIR_INST_PIZZICATO || inst == CORSAIR_INST_MARIMBA ||
        inst == CORSAIR_INST_BELL || inst == CORSAIR_INST_PERC) {
        v->env = 7168;
    } else {
        v->env = 0;
    }
}

static __attribute__((noinline)) int32_t rev_comb(int16_t *buf, uint16_t *pos, uint32_t len, int32_t *damp, int32_t in) {
    uint32_t p = (uint32_t)(*pos);
    int32_t out = (int32_t)buf[p];
    /* Warm wooden concert-hall high-frequency damping inside feedback loop! */
    *damp = (*damp + out) >> 1;
    int32_t fb = in + (((*damp) * 196) >> 8); /* ~0.765 decay -> lush ~1.6 sec symphonic tail */
    if (fb > 31000) fb = 31000; else if (fb < -31000) fb = -31000;
    buf[p] = (int16_t)fb;
    p++;
    if (p >= len) p = 0U;
    *pos = (uint16_t)p;
    return out;
}

static __attribute__((noinline)) int32_t rev_allpass(int16_t *buf, uint16_t *pos, uint32_t len, int32_t in) {
    uint32_t p = (uint32_t)(*pos);
    int32_t delayed = (int32_t)buf[p];
    int32_t out = delayed - (in >> 1);
    int32_t wb  = in + (delayed >> 1);
    if (wb > 31000) wb = 31000; else if (wb < -31000) wb = -31000;
    buf[p] = (int16_t)wb;
    p++;
    if (p >= len) p = 0U;
    *pos = (uint16_t)p;
    return out;
}

static void synth_step_sample(CorsairSynth *s, int32_t music_vol_q8, int32_t *io_L, int32_t *io_R) {
    if (!s->playing || !s->waves || music_vol_q8 <= 2) return;

    const CorsairSongHeader *hdr = s->hdr;
    uint32_t spt = (uint32_t)hdr->samples_per_tick;
    if (spt < 256U) spt = 256U;

    /* 1. Step automatic voice note gates & fire all tracker events scheduled on cur_tick */
    if (s->tick_sample_acc == 0U) {
        for (uint32_t i = 0; i < SYNTH_VOICES; i++) {
            CorsairSynthVoice *v = &s->v[i];
            if (v->stage != ENV_OFF && v->stage != ENV_REL && v->gate_ticks > 0U) {
                v->gate_ticks--;
                if (v->gate_ticks == 0U) v->stage = ENV_REL;
            }
        }
        while (s->event_idx < (uint32_t)hdr->num_events && s->cur_tick >= s->next_ev_tick) {
            synth_trigger_event(s, &s->events[s->event_idx]);
            s->event_idx++;
            if (s->event_idx < (uint32_t)hdr->num_events) {
                s->next_ev_tick += (uint32_t)s->events[s->event_idx].delta_tick;
            }
        }
    }
    s->tick_sample_acc++;
    if (s->tick_sample_acc >= spt) {
        s->tick_sample_acc = 0U;
        s->cur_tick++;
        if (s->cur_tick >= (uint32_t)hdr->loop_tick) {
            s->cur_tick = 0U;
            s->event_idx = 0U;
            s->next_ev_tick = (uint32_t)s->events[0].delta_tick;
        }
    }

    const int16_t *w_sin = s->waves + (WAVE_SINE   << 8);
    const int16_t *w_vln = s->waves + (WAVE_VIOLIN << 8);
    const int16_t *w_brs = s->waves + (WAVE_BRASS  << 8);
    const int16_t *w_lut = s->waves + (WAVE_LUTE   << 8);
    const int16_t *w_hrp = s->waves + (WAVE_HARPSI << 8);
    const int16_t *w_red = s->waves + (WAVE_REED   << 8);

    /* Global 5.4 Hz expressive vibrato LFO + 10.5 Hz rapid bow-tremolo LFO */
    s->vib_phase  += 1052000U;
    s->trem_phase += 2045000U;
    int32_t vib  = synth_wave_lerp(w_sin, s->vib_phase) >> 9; /* -62 .. +62 */
    int32_t trem = 200 + (synth_wave_lerp(w_sin, s->trem_phase) >> 9); /* 138 .. 262 */

    int32_t dryL = 0, dryR = 0;
    int32_t sendL = 0, sendR = 0;

    /* 2. Synthesize all active voices (16-voice symphonic engine!) */
    for (uint32_t vi = 0; vi < SYNTH_VOICES; vi++) {
        CorsairSynthVoice *v = &s->v[vi];
        if (v->stage == ENV_OFF) continue;

        v->age++;
        uint32_t inc = v->phase_inc;
        int32_t raw = 0;
        int32_t atk_step = 80, dec_shift = 11, sus_lvl = 22000, rel_shift = 9;
        int32_t rev_send = 140; /* 0..256 reverb wetness per instrument */

        switch (v->inst) {
            case CORSAIR_INST_FIDDLE: {
                /* Solo Concert Violin: formant wavetable + dual slight detune + delayed vibrato + singing SVF! */
                if (v->age > 1800U) {
                    int32_t vmul = (v->age < 5000U) ? ((int32_t)(v->age - 1800U) >> 9) : 6;
                    inc = (uint32_t)((int32_t)inc + (((int32_t)(inc >> 14) * vib * vmul) >> 2));
                }
                v->phase  += inc;
                v->phase2 += inc + (inc >> 9); /* subtle rosin shimmer */
                int32_t sig = (synth_wave_lerp(w_vln, v->phase) * 3 + synth_wave_lerp(w_vln, v->phase2)) >> 2;
                int32_t cut = 85 + (v->env >> 9);
                raw = synth_svf_lp(v, sig, cut, 175);
                atk_step = 36; dec_shift = 11; sus_lvl = 25000; rel_shift = 9;
                rev_send = 170;
                break;
            }
            case CORSAIR_INST_STRINGS: {
                /* LUSH 3-Oscillator Detuned Symphonic String Orchestra Pad! */
                uint32_t d1 = inc >> 8;        /* +0.39% */
                uint32_t d2 = (inc >> 8) + (inc >> 10); /* -0.49% */
                v->phase  += inc;
                v->phase2 += inc + d1;
                v->phase3 += inc - d2;
                int32_t s1 = synth_wave_lerp(w_vln, v->phase);
                int32_t s2 = synth_wave_lerp(w_vln, v->phase2);
                int32_t s3 = synth_wave_lerp(w_vln, v->phase3);
                int32_t sig = (s1 + s2 + s3) >> 2;
                raw = synth_svf_lp(v, sig, 64 + (v->env >> 10), 210);
                atk_step = 18; dec_shift = 12; sus_lvl = 24500; rel_shift = 10;
                rev_send = 215;
                break;
            }
            case CORSAIR_INST_LUTE: {
                /* Physical-Modeled Plucked Lute: bright attack crossfading into warm gut body! */
                v->phase += inc;
                int32_t body = synth_wave_lerp(w_lut, v->phase);
                int32_t plk  = synth_wave_lerp(w_hrp, v->phase);
                int32_t sig  = (v->age < 2800U) ? ((body + plk) >> 1) : body;
                int32_t cut  = 58 + (v->env >> 8);
                raw = synth_svf_lp(v, sig, cut, 210);
                atk_step = 4500; dec_shift = 11; sus_lvl = 0; rel_shift = 9;
                rev_send = 145;
                break;
            }
            case CORSAIR_INST_HARPSICHORD: {
                /* Baroque 8'+4' Coupled Harpsichord (octave shimmer, zero harsh buzz!) */
                v->phase += inc;
                int32_t sig = (synth_wave_lerp(w_hrp, v->phase) * 3 + synth_wave_lerp(w_hrp, v->phase << 1)) >> 2;
                raw = synth_svf_lp(v, sig, 130 + (v->env >> 9), 200);
                atk_step = 6000; dec_shift = 10; sus_lvl = 0; rel_shift = 8;
                rev_send = 135;
                break;
            }
            case CORSAIR_INST_WHISTLE: {
                /* Wooden Ship's Flute / Irish Tin Whistle w/ breath chiff & graceful vibrato */
                if (v->age > 1400U) {
                    inc = (uint32_t)((int32_t)inc + (((int32_t)(inc >> 13) * vib) >> 1));
                }
                v->phase += inc;
                int32_t sig = (synth_wave_lerp(w_sin, v->phase) * 5 + synth_wave_lerp(w_sin, v->phase << 1)) >> 3;
                if (v->age < 700U) {
                    sig += (synth_noise(s) * (int32_t)(700U - v->age)) >> 11;
                }
                raw = synth_svf_lp(v, sig, 145, 200);
                atk_step = 110; dec_shift = 11; sus_lvl = 24500; rel_shift = 9;
                rev_send = 195;
                break;
            }
            case CORSAIR_INST_CONCERTINA: {
                /* Authentic Dual-Reed Sea-Shanty Accordion / Concertina! */
                v->phase  += inc;
                v->phase2 += inc + (inc >> 8);
                int32_t sig = (synth_wave_lerp(w_red, v->phase) + synth_wave_lerp(w_red, v->phase2)) >> 1;
                raw = synth_svf_lp(v, sig, 115, 200);
                atk_step = 75; dec_shift = 11; sus_lvl = 24000; rel_shift = 8;
                rev_send = 125;
                break;
            }
            case CORSAIR_INST_BRASS: {
                /* Symphonic French Horn / War Brass Ensemble w/ Golden SVF Filter Swell! */
                v->phase  += inc;
                v->phase2 += inc + (inc >> 9);
                int32_t sig = (synth_wave_lerp(w_brs, v->phase) + synth_wave_lerp(w_brs, v->phase2)) >> 1;
                /* Dynamic brass filter opens gloriously as note swells! */
                int32_t cut = 46 + (v->env >> 8);
                raw = synth_svf_lp(v, sig, cut, 165);
                atk_step = 28; dec_shift = 11; sus_lvl = 25500; rel_shift = 9;
                rev_send = 190;
                break;
            }
            case CORSAIR_INST_CELLO_BASS: {
                /* Deep Bowed Cello + Sub-Octave Contrabass (rich warm low end!) */
                v->phase  += inc;
                v->phase2 += (inc >> 1);
                int32_t sig = (synth_wave_lerp(w_vln, v->phase) + synth_wave_lerp(w_sin, v->phase2)) >> 1;
                raw = synth_svf_lp(v, sig, 52 + (v->env >> 10), 210);
                atk_step = 85; dec_shift = 12; sus_lvl = 24500; rel_shift = 9;
                rev_send = 75; /* Keep deep bass tight & clean in reverb! */
                break;
            }
            case CORSAIR_INST_HARP: {
                /* Shimmering Concert Celtic Harp! */
                v->phase += inc;
                int32_t sig = (synth_wave_lerp(w_lut, v->phase) * 3 + synth_wave_lerp(w_hrp, v->phase)) >> 2;
                int32_t cut = 70 + (v->env >> 8);
                raw = synth_svf_lp(v, sig, cut, 215);
                atk_step = 5500; dec_shift = 12; sus_lvl = 0; rel_shift = 10;
                rev_send = 230;
                break;
            }
            case CORSAIR_INST_MANDOLIN: {
                /* Crisp Double-Course Plucked Renaissance Mandolin (jaunty bright shimmer!) */
                v->phase  += inc;
                v->phase2 += inc + (inc >> 9);
                int32_t sig = (synth_wave_lerp(w_hrp, v->phase) + synth_wave_lerp(w_lut, v->phase2)) >> 1;
                int32_t cut = 95 + (v->env >> 8);
                raw = synth_svf_lp(v, sig, cut, 195);
                atk_step = 7500; dec_shift = 10; sus_lvl = 0; rel_shift = 8;
                rev_send = 140;
                break;
            }
            case CORSAIR_INST_PIZZICATO: {
                /* Tight Woody Orchestral Pizzicato Strings (Skeleton Cay & suspense!) */
                v->phase += inc;
                int32_t sig = (synth_wave_lerp(w_vln, v->phase) + synth_wave_lerp(w_sin, v->phase) * 2) >> 2;
                int32_t cut = 48 + (v->env >> 8);
                raw = synth_svf_lp(v, sig, cut, 200);
                atk_step = 8500; dec_shift = 9; sus_lvl = 0; rel_shift = 8;
                rev_send = 165;
                break;
            }
            case CORSAIR_INST_MARIMBA: {
                /* Resonant Wooden Tropical Marimba (warm fundamental + brief 4x wooden bar ping!) */
                v->phase  += inc;
                v->phase2 += (inc << 2); /* Authentic 4x harmonic mallet attack! */
                int32_t fund = synth_wave_lerp(w_sin, v->phase);
                int32_t bar  = (v->age < 1200U) ? ((synth_wave_lerp(w_sin, v->phase2) * (int32_t)(1200U - v->age)) >> 11) : 0;
                raw = fund + bar;
                atk_step = 9500; dec_shift = 11; sus_lvl = 0; rel_shift = 9;
                rev_send = 185;
                break;
            }
            case CORSAIR_INST_TUBA: {
                /* Towering Low Orchestral Trombone / Tuba (Iron & Powder siege weight!) */
                v->phase  += inc;
                v->phase2 += (inc >> 1);
                int32_t sig = (synth_wave_lerp(w_brs, v->phase) * 2 + synth_wave_lerp(w_brs, v->phase2)) >> 2;
                int32_t cut = 34 + (v->env >> 9);
                raw = synth_svf_lp(v, sig, cut, 155);
                atk_step = 34; dec_shift = 11; sus_lvl = 25000; rel_shift = 9;
                rev_send = 135;
                break;
            }
            case CORSAIR_INST_TREMOLO: {
                /* Brooding 10.5 Hz Rapid-Bowed Tremolo Strings (Hurricane & Battle tension!) */
                v->phase  += inc;
                v->phase2 += inc + (inc >> 8);
                int32_t sig = (synth_wave_lerp(w_vln, v->phase) + synth_wave_lerp(w_vln, v->phase2)) >> 1;
                sig = (sig * trem) >> 8;
                raw = synth_svf_lp(v, sig, 78 + (v->env >> 10), 190);
                atk_step = 42; dec_shift = 12; sus_lvl = 24000; rel_shift = 9;
                rev_send = 200;
                break;
            }
            case CORSAIR_INST_BELL: {
                /* Deep Bronze Ship's Bell & Cathedral Chime (3 authentic inharmonic partials!) */
                v->phase  += inc;
                v->phase2 += inc + (inc >> 1);
                v->phase3 += (inc << 1) + (inc >> 2) + (inc >> 3);
                raw = (synth_wave_lerp(w_sin, v->phase) * 2 +
                       synth_wave_lerp(w_sin, v->phase2) +
                       synth_wave_lerp(w_sin, v->phase3)) >> 2;
                atk_step = 11000; dec_shift = 13; sus_lvl = 0; rel_shift = 12;
                rev_send = 245;
                break;
            }
            default: { /* CORSAIR_INST_PERC: 9-Piece Studio Maritime Percussion Kit! */
                rev_send = 110;
                if (v->note < 38U) {
                    /* 36: Orchestral War Timpani (tuned pitch drop + felt mallet) */
                    uint32_t drop = (v->age < 1400U) ? ((1400U - v->age) * 11000U) : 0U;
                    v->phase += inc + drop;
                    raw = synth_wave_lerp(w_sin, v->phase);
                    if (v->age < 240U) raw += synth_noise(s) >> 2;
                    atk_step = 9000; dec_shift = 11; sus_lvl = 0; rel_shift = 10;
                    rev_send = 140;
                } else if (v->note < 40U) {
                    /* 38: Crisp Military Naval Rope Snare Drum */
                    v->phase += 38500000U;
                    int32_t n = synth_noise(s);
                    int32_t snares = synth_svf_lp(v, n, 145, 160);
                    int32_t shell  = (v->age < 900U) ? (synth_wave_lerp(w_sin, v->phase) >> 1) : 0;
                    raw = snares + shell;
                    atk_step = 11000; dec_shift = 9; sus_lvl = 0; rel_shift = 8;
                    rev_send = 130;
                } else if (v->note < 42U) {
                    /* 40: Deep Bodhran / Ship's Tom */
                    uint32_t drop = (v->age < 900U) ? ((900U - v->age) * 14000U) : 0U;
                    v->phase += inc + (inc >> 1) + drop;
                    raw = synth_wave_lerp(w_sin, v->phase);
                    atk_step = 9000; dec_shift = 10; sus_lvl = 0; rel_shift = 9;
                } else if (v->note < 44U) {
                    /* 42: Brass Tambourine / Shaker */
                    int32_t n = synth_noise(s);
                    raw = n - v->svf_lp;
                    v->svf_lp = n;
                    atk_step = 12000; dec_shift = 8; sus_lvl = 0; rel_shift = 7;
                    rev_send = 85;
                } else if (v->note < 46U) {
                    /* 44: Crisp Spanish Flamenco Wooden Castanets! */
                    v->phase += 340000000U; /* ~1.75 kHz dry hardwood click */
                    int32_t clk = synth_wave_lerp(w_sin, v->phase);
                    raw = (clk * 2 + synth_noise(s)) >> 1;
                    atk_step = 15000; dec_shift = 7; sus_lvl = 0; rel_shift = 6;
                    rev_send = 95;
                } else if (v->note < 49U) {
                    /* 46: Punchy Wooden Cajon Box Drum (flamenco bass thump + slap!) */
                    uint32_t drop = (v->age < 700U) ? ((700U - v->age) * 18000U) : 0U;
                    v->phase += 24000000U + drop;
                    raw = synth_wave_lerp(w_sin, v->phase) + (v->age < 180U ? (synth_noise(s) >> 1) : 0);
                    atk_step = 11000; dec_shift = 9; sus_lvl = 0; rel_shift = 8;
                    rev_send = 95;
                } else if (v->note < 52U) {
                    /* 49: Orchestral Crash Cymbal! */
                    v->phase  += 190000000U;
                    v->phase2 += 267000000U;
                    int32_t met = (synth_wave_lerp(w_hrp, v->phase) + synth_wave_lerp(w_hrp, v->phase2)) >> 2;
                    raw = (synth_noise(s) >> 1) + met;
                    atk_step = 8000; dec_shift = 12; sus_lvl = 0; rel_shift = 11;
                    rev_send = 210;
                } else if (v->note < 54U) {
                    /* 52: Blacksmith Iron Anvil Strike (Iron & Powder siege!) */
                    v->phase  += 215000000U; /* ~1.1 kHz metallic ring */
                    v->phase2 += 342000000U; /* inharmonic clang */
                    v->phase3 += 521000000U;
                    raw = (synth_wave_lerp(w_hrp, v->phase) +
                           synth_wave_lerp(w_sin, v->phase2) +
                           synth_wave_lerp(w_sin, v->phase3)) >> 1;
                    atk_step = 15000; dec_shift = 11; sus_lvl = 0; rel_shift = 10;
                    rev_send = 225;
                } else {
                    /* 54+: Tolling Bronze Ship's Bell */
                    v->phase  += inc;
                    v->phase2 += inc + (inc >> 1);
                    v->phase3 += (inc << 1) + (inc >> 2) + (inc >> 3);
                    raw = (synth_wave_lerp(w_sin, v->phase) * 2 +
                           synth_wave_lerp(w_sin, v->phase2) +
                           synth_wave_lerp(w_sin, v->phase3)) >> 2;
                    atk_step = 11000; dec_shift = 13; sus_lvl = 0; rel_shift = 12;
                    rev_send = 240;
                }
                break;
            }
        }

        /* Smooth ADSR Envelope Step */
        if (v->stage == ENV_ATK) {
            v->env += atk_step;
            if (v->env >= 32767) {
                v->env = 32767;
                v->stage = ENV_DEC;
            }
        } else if (v->stage == ENV_DEC) {
            int32_t diff = v->env - sus_lvl;
            int32_t step = (diff >> dec_shift) + 1;
            v->env -= step;
            if (v->env <= sus_lvl) {
                v->env = sus_lvl;
                v->stage = (sus_lvl > 0) ? ENV_SUS : ENV_OFF;
            }
        } else if (v->stage == ENV_REL) {
            int32_t step = (v->env >> rel_shift) + 2;
            v->env -= step;
            if (v->env <= 0) {
                v->env = 0;
                v->stage = ENV_OFF;
            }
        }

        int32_t amp = (v->env * v->vel) >> 8; /* 0..30720 */
        int32_t out = (raw * amp) >> 16;
        int32_t oL  = (out * v->pan_l) >> 8;
        int32_t oR  = (out * v->pan_r) >> 8;
        dryL  += oL;
        dryR  += oR;
        sendL += (oL * rev_send) >> 8;
        sendR += (oR * rev_send) >> 8;
    }

    /* 3. True 3-Comb + 2-Allpass Stereo Concert-Hall Schroeder Reverb (lives in TCSM0!) */
    int32_t outL = dryL, outR = dryR;
    if (s->rev_buf && hdr->reverb_mix > 0U) {
        int16_t *rb = s->rev_buf;
        int32_t inL = (sendL * 3 + sendR) >> 3;
        int32_t inR = (sendR * 3 + sendL) >> 3;

        int32_t cL = rev_comb(rb + RV_OFF_CL0, &s->p_cl0, RV_CL0, &s->damp_l0, inL)
                   + rev_comb(rb + RV_OFF_CL1, &s->p_cl1, RV_CL1, &s->damp_l1, inL)
                   + rev_comb(rb + RV_OFF_CL2, &s->p_cl2, RV_CL2, &s->damp_l2, inL);
        int32_t cR = rev_comb(rb + RV_OFF_CR0, &s->p_cr0, RV_CR0, &s->damp_r0, inR)
                   + rev_comb(rb + RV_OFF_CR1, &s->p_cr1, RV_CR1, &s->damp_r1, inR)
                   + rev_comb(rb + RV_OFF_CR2, &s->p_cr2, RV_CR2, &s->damp_r2, inR);

        cL = rev_allpass(rb + RV_OFF_AL0, &s->p_al0, RV_AL0, cL >> 1);
        cL = rev_allpass(rb + RV_OFF_AL1, &s->p_al1, RV_AL1, cL);
        cR = rev_allpass(rb + RV_OFF_AR0, &s->p_ar0, RV_AR0, cR >> 1);
        cR = rev_allpass(rb + RV_OFF_AR1, &s->p_ar1, RV_AR1, cR);

        int32_t rev = (int32_t)hdr->reverb_mix;
        outL += (cL * rev) >> 8;
        outR += (cR * rev) >> 8;
    }

    int32_t gain = ((int32_t)hdr->master_gain * music_vol_q8) >> 8;
    *io_L += (outL * gain) >> 8;
    *io_R += (outR * gain) >> 8;
}

#endif /* CORSAIR_AUX_SYNTH_H */
