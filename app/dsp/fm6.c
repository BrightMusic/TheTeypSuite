/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio)
 * Portions Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* The Teyp Suite's fm6 engine (fm6.h): Melodee's FM6 (github.com/keremimo/melodee, firmware/src/fm6_core.c and eng_fm6.c),
 * six-operator FM that renders DX7 voices with native fp32 signal arithmetic. Melodee's notes: the synthesis is
 * Dexed's (Pascal Gauthier; on MSFA by Raph Levien, Google), restated in C - envelopes in the log domain with the DX7
 * attack curve and static times, output, level and rate key scaling, velocity, the 32 algorithms, the LFO and the
 * pitch envelope follow Dexed's code and its DX7 measurements, at 44.1 kHz in Dexed's 64-sample blocks. MSFA's
 * envelopes, pitch envelope, LFO, operator kernels and Dx7Note: Apache License 2.0 (Copyright 2012 Google Inc.);
 * Dexed's voice handling: GPL-3.0-or-later (Copyright 2013-2025 Pascal Gauthier). Units: logs in Q24 (1 << 24 = one
 * octave or 6 dB); an operator's output is float with 1.0 = a unit sine, added to the next operator's phase as 1.0 =
 * one cycle. The patch is the 155-byte single-voice layout (FP_*), operator 0 = the sixth operator.
 *
 * What The Teyp Suite kept and changed (2026-11-10): Melodee's MODERN engine only (its MARK I and OPL resolutions and their
 * tables left out: RAM); the operator kernels, the envelopes, the pitch envelope, the LFO, the scaling rules, the
 * routing and its macros (ALG, FB, MRAT, MEG, VMOD, DTUN, MLVL as The Teyp Suite's knobs) as they are there. Left to The Teyp Suite:
 * the voice allocation (its pool, poly / mono / legato), the glide, the pitch bend and the controllers (The Teyp Suite's own:
 * its pitch reaches every non-fixed operator), the filter, the effects. Each voice runs its own 64-sample Dexed
 * blocks from its note on (fm6_voice), the LFO a track's one, stepped a chunk at a time by the track's prepare. No
 * ghost voices (a voice over is over), no portamento of Dexed's (The Teyp Suite's glide), no operator switches, no SysEx. */
#include "fm6.h"
#include "fastmath.h"
#include "fm6_data.h"
/* (freestanding on the FM-1: no <string.h>; the compiler's builtins, which call felucca-bsp's chip/libc.c) */
#define memcpy __builtin_memcpy
#define memset __builtin_memset
#define memcmp __builtin_memcmp

#ifndef NTRK
#define NTRK 8
#endif
#ifndef NVOICE
#define NVOICE 16
#endif
#define FM6_N 64
#define FM6_LG_N 6
static inline int32_t clamp(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : x > hi ? hi : x; }

const char *const FM6_PATCH_N[FM6_NPATCH] = {
    "tine ep", "glass bell", "round bass", "brass", "soft pad", "wood bars", "drawbars", "nylon",
    "dx tine", "brass sect", "solid bass", "bells", "marimba", "clavinet", "organ", "strings",
    "glass pad", "sync lead", "harp", "kalimba", "flute", "steel drum", "saw bass", "tubular"};

/* the 155-byte patch: 6 x 21 operator bytes (the sixth operator first), then the voice */
enum {
    FP_R1 = 0, FP_L1 = 4, FP_BP = 8, FP_LD, FP_RD, FP_LC, FP_RC, FP_RS, FP_AMS, FP_KVS, FP_OL, FP_MODE, FP_FC, FP_FF,
    FP_DET, FP_OP = 21,
    FP_PR1 = 126, FP_PL1 = 130, FP_ALG = 134, FP_FB, FP_OKS, FP_LFS, FP_LFD, FP_LPMD, FP_LAMD, FP_LKS, FP_LFW,
    FP_LPMS, FP_TRNSP, FP_NAME, FP_SIZE = 155
};
_Static_assert(FP_SIZE == FM6_PSIZE, "fm6: the patch layout");

/* ---------------------------------------------------------- DX7 data --- */
/* DX7 data, measured for MSFA (Copyright 2012 Google Inc.) and Dexed (Copyright 2013-2017 Pascal Gauthier),
 * Apache License 2.0: output levels below 20; the static times of the envelope (samples at 44.1 kHz, rates
 * 0..76); the velocity curve; the exponential key-scaling curve; pitch-modulation sensitivity; the pitch
 * envelope's rates and steps (1/32 octave). The frequency, detune and LFO tables: fm6_data.h */
static const uint8_t FM6_LEVELLUT[20] = {0, 5, 9, 13, 17, 20, 23, 25, 27, 29, 31, 33, 35, 37, 39, 41, 42, 43, 45, 46};
static const int32_t FM6_STATICS[77] = {
    1764000, 1764000, 1411200, 1411200, 1190700, 1014300, 992250, 882000, 705600, 705600,
    584325, 507150, 502740, 441000, 418950, 352800, 308700, 286650, 253575, 220500,
    220500, 176400, 145530, 145530, 125685, 110250, 110250, 88200, 88200, 74970,
    61740, 61740, 55125, 48510, 44100, 37485, 31311, 30870, 27562, 27562,
    22050, 18522, 17640, 15435, 14112, 13230, 11025, 9261, 9261, 7717,
    6615, 6615, 5512, 5512, 4410, 3969, 3969, 3439, 2866, 2690,
    2249, 1984, 1896, 1808, 1411, 1367, 1234, 1146, 926, 837,
    837, 705, 573, 573, 529, 441, 441};
static const uint8_t FM6_VELOCITY[64] = {
    0, 70, 86, 97, 106, 114, 121, 126, 132, 138, 142, 148, 152, 156, 160, 163,
    166, 170, 173, 174, 178, 181, 184, 186, 189, 190, 194, 196, 198, 200, 202, 205,
    206, 209, 211, 214, 216, 218, 220, 222, 224, 225, 227, 229, 230, 232, 233, 235,
    237, 238, 240, 241, 242, 243, 244, 246, 246, 248, 249, 250, 251, 252, 253, 254};
static const uint8_t FM6_EXPSCALE[33] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 14, 16, 19, 23, 27, 33,
                                         39, 47, 56, 66, 80, 94, 110, 126, 142, 158, 174, 190, 206, 222, 238, 250};
static const uint8_t FM6_PMS[8] = {0, 10, 20, 33, 55, 92, 153, 255};
static const uint32_t FM6_AMS[4] = {0, 4342338, 7171437, 16777216};   /* Q24 */
static const uint8_t FM6_PEG_RATE[100] = {
    1, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11,
    12, 12, 13, 13, 14, 14, 15, 16, 16, 17, 18, 18, 19, 20, 21, 22, 23, 24, 25, 26,
    27, 28, 30, 31, 33, 34, 36, 37, 38, 39, 41, 42, 44, 46, 47, 49, 51, 53, 54, 56,
    58, 60, 62, 64, 66, 68, 70, 72, 74, 76, 79, 82, 85, 88, 91, 94, 98, 102, 106, 110,
    115, 120, 125, 130, 135, 141, 147, 153, 159, 165, 171, 178, 185, 193, 202, 211, 232, 243, 254, 255};
static const int8_t FM6_PEG_STEP[100] = {
    -128, -116, -104, -95, -85, -76, -68, -61, -56, -52, -49, -46, -43, -41, -39, -37, -35, -33, -32, -31,
    -30, -29, -28, -27, -26, -25, -24, -23, -22, -21, -20, -19, -18, -17, -16, -15, -14, -13, -12, -11,
    -10, -9, -8, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
    10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 38, 40, 43, 46, 49, 53, 58, 65, 73, 82, 92, 103, 115, 127};

/* ------------------------------------------------------- the algorithms --- */
/* The 32 algorithms as Dexed (MSFA fm_core.cc) has them, operators in the order they run (the sixth first):
 * bits 0-1 where the output goes (0 = the voice, 1 / 2 = bus A / B), bit 2 adds to it, bits 4-5 the bus that
 * modulates the operator, bits 6 + 7 its own feedback */
static const uint8_t FM6_ALG[32][6] = {
    {0xc1, 0x11, 0x11, 0x14, 0x01, 0x14}, {0x01, 0x11, 0x11, 0x14, 0xc1, 0x14}, {0xc1, 0x11, 0x14, 0x01, 0x11, 0x14},
    {0xc1, 0x11, 0x94, 0x01, 0x11, 0x14}, {0xc1, 0x14, 0x01, 0x14, 0x01, 0x14}, {0xc1, 0x94, 0x01, 0x14, 0x01, 0x14},
    {0xc1, 0x11, 0x05, 0x14, 0x01, 0x14}, {0x01, 0x11, 0xc5, 0x14, 0x01, 0x14}, {0x01, 0x11, 0x05, 0x14, 0xc1, 0x14},
    {0x01, 0x05, 0x14, 0xc1, 0x11, 0x14}, {0xc1, 0x05, 0x14, 0x01, 0x11, 0x14}, {0x01, 0x05, 0x05, 0x14, 0xc1, 0x14},
    {0xc1, 0x05, 0x05, 0x14, 0x01, 0x14}, {0xc1, 0x05, 0x11, 0x14, 0x01, 0x14}, {0x01, 0x05, 0x11, 0x14, 0xc1, 0x14},
    {0xc1, 0x11, 0x02, 0x25, 0x05, 0x14}, {0x01, 0x11, 0x02, 0x25, 0xc5, 0x14}, {0x01, 0x11, 0x11, 0xc5, 0x05, 0x14},
    {0xc1, 0x14, 0x14, 0x01, 0x11, 0x14}, {0x01, 0x05, 0x14, 0xc1, 0x14, 0x14}, {0x01, 0x14, 0x14, 0xc1, 0x14, 0x14},
    {0xc1, 0x14, 0x14, 0x14, 0x01, 0x14}, {0xc1, 0x14, 0x14, 0x01, 0x14, 0x04}, {0xc1, 0x14, 0x14, 0x14, 0x04, 0x04},
    {0xc1, 0x14, 0x14, 0x04, 0x04, 0x04}, {0xc1, 0x05, 0x14, 0x01, 0x14, 0x04}, {0x01, 0x05, 0x14, 0xc1, 0x14, 0x04},
    {0x04, 0xc1, 0x11, 0x14, 0x01, 0x14}, {0xc1, 0x14, 0x01, 0x14, 0x04, 0x04}, {0x04, 0xc1, 0x11, 0x14, 0x04, 0x04},
    {0xc1, 0x14, 0x04, 0x04, 0x04, 0x04}, {0xc4, 0x04, 0x04, 0x04, 0x04, 0x04}};
static uint32_t fm6_carriers(uint32_t a)               /* bit k: operator k (the sixth first) writes the voice */
{
    uint32_t k, c = 0;
    for (k = 0; k < 6u; k++)
        c |= ((FM6_ALG[a & 31u][k] & 3u) ? 0u : 1u) << k;
    return c;
}

/* the sine (a cycle, 1024 points and the first again), made at boot as Melodee's gen_tables.py does */
#define FM6_SIN_C 1073721611
#define FM6_SIN_S 6588356
static float FM6_SIN[1025];
void fm6_init(void)
{
    int32_t u = 1 << 30, v = 0, x;
    uint32_t i;
    for (i = 0; i < 512u; i++) {
        x = (v + 32) >> 6;
        FM6_SIN[i] = (float)x * (1.0f / 16777216.0f);
        FM6_SIN[i + 512u] = (float)-x * (1.0f / 16777216.0f);
        x = (int32_t)(((int64_t)u * FM6_SIN_C - (int64_t)v * FM6_SIN_S + (1 << 29)) >> 30);
        v = (int32_t)(((int64_t)u * FM6_SIN_S + (int64_t)v * FM6_SIN_C + (1 << 29)) >> 30);
        u = x;
    }
    FM6_SIN[1024] = 0.0f;
}

static inline __attribute__((always_inline)) int32_t fm6_freq_point(uint32_t i)
{
    uint32_t k = i >> 4;
    int32_t a = FM6_FREQ_BASE[k];
    return a + ((uint32_t)(FM6_FREQ_BASE[k + 1u] - a) * (i & 15u) >> 4) - FM6_FREQ_RES[i];
}
/* a Q24 log pitch to the phase step, exactly (two 7-bit partial products, no wide multiply) */
static int32_t fm6_freq(int32_t lf)
{
    uint32_t i = ((uint32_t)lf & 0xFFFFFFu) >> 14, f = (uint32_t)lf & 0x3FFFu;
    uint32_t delta = (uint32_t)(fm6_freq_point(i + 1u) - fm6_freq_point(i));
    int32_t y = fm6_freq_point(i) + (int32_t)((delta * (f >> 7) + ((delta * (f & 127u)) >> 7)) >> 7);
    int32_t sh = 20 - (lf >> 24);
    return sh <= 0 ? y : sh > 31 ? 0 : y >> sh;
}
static uint32_t fm6_ams_pt(uint32_t sa) { return (uint32_t)fm_expf((float)sa * (0.07f / 262144.0f) + 12.2f); }
/* the wrapping phase counter, modulated in cycles (whole cycles cut first) */
static inline __attribute__((always_inline)) uint32_t fm6_phase(uint32_t ph, float mod)
{
    mod -= (float)(int32_t)mod;
    return (ph + (uint32_t)(int32_t)(mod * 16777216.0f)) & 0xFFFFFFu;
}
static inline __attribute__((always_inline)) float fm6_sin(uint32_t ph)
{
    uint32_t i = (ph >> 14) & 1023u;
    float f = (float)(ph & 0x3FFFu) * (1.0f / 16384.0f);
    return FM6_SIN[i] + (FM6_SIN[i + 1u] - FM6_SIN[i]) * f;
}

/* -------------------------------------------------- scaling (DX7 rules) --- */
static inline int32_t fm6_scaleout(int32_t l) { return l >= 20 ? 28 + l : FM6_LEVELLUT[l < 0 ? 0 : l]; }
static int32_t fm6_curve(int32_t group, int32_t depth, int32_t curve)   /* key level scaling, 0.75 dB steps */
{
    int32_t s = curve == 0 || curve == 3 ? (group * depth * 329) >> 12
                                         : (FM6_EXPSCALE[group > 32 ? 32 : group] * depth * 329) >> 15;
    return curve < 2 ? -s : s;
}
/* an operator's output level for a note and velocity, in 0.023 dB steps (99 * 32 = full) */
static int32_t fm6_outlevel(const uint8_t *op, uint32_t note, uint32_t vel)
{
    int32_t off = (int32_t)note - op[FP_BP] - 17, l, v;
    l = fm6_scaleout(op[FP_OL]) + (off >= 0 ? fm6_curve((off + 1) / 3, op[FP_RD], op[FP_RC])
                                            : fm6_curve(-(off - 1) / 3, op[FP_LD], op[FP_LC]));
    v = FM6_VELOCITY[(vel > 127u ? 127u : vel) >> 1] - 239;
    l = (l > 127 ? 127 : l) * 32 + ((op[FP_KVS] * v + 7) >> 3) * 16;
    return l < 0 ? 0 : l;
}
static int32_t fm6_rscale(const uint8_t *op, uint32_t note)   /* key rate scaling, in qrate units */
{
    int32_t x = (int32_t)note / 3 - 7;
    return (op[FP_RS] * clamp(x, 0, 31)) >> 3;
}
/* the detune's 64-bit multiply out of line: the FM-1's CPU may corrupt a register when one is inlined beside
 * 16-bit loads (felucca-bsp docs/CPU.md); the product used at once */
static __attribute__((noinline)) int32_t fm6_detune(uint32_t note, int det)
{
    return (int32_t)((FM6_DETUNE[note] * det) >> 24);
}
static int32_t fm6_logfreq(const uint8_t *op, uint32_t note)  /* an operator's pitch for a note (osc_freq) */
{
    int32_t lf;
    if (op[FP_MODE]) {                                  /* fixed: 10 ^ (COARSE % 4 + FINE / 100) Hz */
        lf = (4458616 * ((op[FP_FC] & 3) * 100 + op[FP_FF])) >> 3;
        return lf + (op[FP_DET] > 7 ? 13457 * (op[FP_DET] - 7) : 0);
    }
    lf = 50857777 + ((1 << 24) / 12) * (int32_t)note;
    lf += fm6_detune(note, op[FP_DET] - 7) + FM6_COARSE[op[FP_FC] & 31];
    return lf + FM6_FINE[op[FP_FF]];
}

/* ------------------------------------------------------------ envelopes --- */
typedef struct {
    int32_t level, target, inc, hold;                    /* Q24 log2; samples a static segment has left */
    uint8_t ix, rising;                                  /* segment 0..3 (L1..L4), 4 = done */
} fm6_eg_t;
typedef struct {                                         /* a pitch envelope (PitchEnv) */
    int32_t pl, pt, pi;                                  /* level, target, step (Q24 octaves) */
    uint8_t pix, prise;                                  /* segment, direction */
} fm6_peg_t;

/* segment ix begins (Env::advance); where it would not move (or an attack to L1 0) the DX7 waits */
static void fm6_eg_go(fm6_eg_t *e, const uint8_t *op, int32_t ol, int32_t rs, uint32_t ix)
{
    e->ix = (uint8_t)ix;
    if (ix < 4u) {
        int32_t lv = op[FP_L1 + ix], a = ((fm6_scaleout(lv) >> 1) << 6) + ol - 4256;
        int32_t q = clamp(((op[FP_R1 + ix] * 41) >> 6) + rs, 0, 63);
        e->target = (a < 16 ? 16 : a) << 16;
        e->rising = e->target > e->level;
        e->hold = 0;
        if (e->target == e->level || (!ix && !lv)) {
            int32_t r = clamp(op[FP_R1 + ix] + rs, 0, 99);
            e->hold = r < 77 ? FM6_STATICS[r] : 20 * (99 - r);
            if (r < 77 && !ix && !lv)
                e->hold /= 20;
        }
        e->inc = (4 + (q & 3)) << (2 + FM6_LG_N + (q >> 2));
    }
}
/* one block of an operator envelope (Env::getsample); its level. Segments 0..2 while the key is down, 3 after */
static int32_t fm6_eg_step(fm6_eg_t *e, const uint8_t *op, int32_t ol, int32_t rs, int down)
{
    if (e->ix >= 3u && !e->hold && (e->ix >= 4u || down))   /* (sustained or over: nothing moves) */
        return e->level;
    if (e->hold) {
        e->hold -= FM6_N;
        if (e->hold <= 0) {
            e->hold = 0;
            fm6_eg_go(e, op, ol, rs, e->ix + 1u);
        }
    }
    if ((e->ix < 3u || (e->ix < 4u && !down)) && !e->hold) {
        if (e->rising) {                                 /* the DX7 attack: from -48 dB, faster when low */
            if (e->level < (1716 << 16))
                e->level = 1716 << 16;
            e->level += (((17 << 24) - e->level) >> 24) * e->inc;
            if (e->level >= e->target) {
                e->level = e->target;
                fm6_eg_go(e, op, ol, rs, e->ix + 1u);
            }
        } else {
            e->level -= e->inc;
            if (e->level <= e->target) {
                e->level = e->target;
                fm6_eg_go(e, op, ol, rs, e->ix + 1u);
            }
        }
    }
    return e->level;
}
static void fm6_peg_go(fm6_peg_t *e, const uint8_t *p, uint32_t ix)   /* pitch EG segment ix (PitchEnv::advance) */
{
    e->pix = (uint8_t)ix;
    if (ix < 4u) {
        e->pt = FM6_PEG_STEP[p[FP_PL1 + ix]] * (1 << 19);
        e->prise = e->pt > e->pl;
        e->pi = FM6_PEG_RATE[p[FP_PR1 + ix]] * 1143;     /* (FM6_PEG_UNIT) */
    }
}
static void fm6_peg_set(fm6_peg_t *e, const uint8_t *p)  /* a key: the pitch EG starts from L4 */
{
    e->pl = FM6_PEG_STEP[p[FP_PL1 + 3]] * (1 << 19);
    fm6_peg_go(e, p, 0);
}
static int32_t fm6_peg_step(fm6_peg_t *e, const uint8_t *p, int down)   /* Q24 octaves */
{
    if (e->pix < 3u || (e->pix < 4u && !down)) {
        if (e->prise) {
            e->pl += e->pi;
            if (e->pl >= e->pt) {
                e->pl = e->pt;
                fm6_peg_go(e, p, e->pix + 1u);
            }
        } else {
            e->pl -= e->pi;
            if (e->pl <= e->pt) {
                e->pl = e->pt;
                fm6_peg_go(e, p, e->pix + 1u);
            }
        }
    }
    return e->pl;
}

/* ------------------------------------------------------- the track ---- */
typedef struct {
    uint32_t ph, dly;                                    /* LFO phase; delay ramp (DX7 two-slope) */
    int32_t val, depth;                                  /* Q24, 0..1 << 24 */
    uint8_t rnd;
} fm6_lfo_t;
typedef struct {
    uint8_t p[FP_SIZE];                                  /* the patch through the macros */
    uint8_t mac[6], ok;                                  /* what it was made from */
    fm6_lfo_t lfo;
    int32_t lval[FM6_NCK], ldep[FM6_NCK];                /* the LFO each chunk of the prepare */
} fm6_trk_t;
static fm6_trk_t fm6_t[NTRK];
volatile uint8_t fm6_keytrig[8];

static void fm6_lfo_step(fm6_lfo_t *l, const uint8_t *ed)   /* one block of the LFO: Lfo::getsample, getdelay */
{
    uint32_t inc = FM6_LFO_INC[ed[FP_LFS] < 100 ? ed[FP_LFS] : 99], ph = l->ph + inc, a = 99u - (uint32_t)ed[FP_LFD],
             d1, d2, d;
    int32_t x;
    l->ph = ph;
    switch (ed[FP_LFW]) {
    case 0: x = (int32_t)((ph >> 7) ^ (uint32_t)-(int32_t)(ph >> 31)) & ((1 << 24) - 1); break;   /* triangle */
    case 1: x = (int32_t)((~ph ^ (1u << 31)) >> 8); break;                                         /* saw down */
    case 2: x = (int32_t)((ph ^ (1u << 31)) >> 8); break;                                          /* saw up */
    case 3: x = (int32_t)(((~ph) >> 7) & (1u << 24)); break;                                       /* square */
    case 4: x = (int32_t)((0.5f + fm6_sin(ph >> 8) * 0.5f) * 16777216.0f); break;                  /* sine */
    default:                                                                                       /* S & H */
        if (ph < inc)
            l->rnd = (uint8_t)(l->rnd * 179u + 17u);
        x = ((l->rnd ^ 0x80) + 1) << 16;
        break;
    }
    l->val = x;
    if (a == 99u) {                                      /* DELAY 0 */
        d1 = d2 = 0xFFFFFFFFu;
    } else {
        a = (16u + (a & 15u)) << (1u + (a >> 4));
        d1 = 36558u * a;                                 /* (FM6_LFO_UNIT) */
        d2 = 36558u * (a & 0xFF80u ? a & 0xFF80u : 0x80u);
    }
    d = l->dly + (l->dly < (1u << 31) ? d1 : d2);
    if (d < l->dly) {                                    /* past the top */
        l->depth = 1 << 24;
        return;
    }
    l->dly = d;
    l->depth = d < (1u << 31) ? 0 : (int32_t)((d >> 7) & ((1u << 24) - 1u));
}

/* the patch through the macros (Melodee's fm6_eff_build: ALG, FB, MRAT, MEG, VMOD; DTUN and MLVL per voice, below) */
static void fm6_eff(fm6_trk_t *T, const uint8_t *mac)
{
    uint8_t *p = T->p;
    int32_t meg = clamp((int32_t)mac[1] - 64, -64, 63) * 40 / 64, fb = (int32_t)mac[3] - 7;
    int32_t rat = (int32_t)mac[4] - 16, vm = (int32_t)mac[5] - 7;
    uint32_t alg, car, k, j;
    memcpy(p, FM6_PATCH[mac[0] < FM6_NPATCH ? mac[0] : 0], FP_SIZE);
    alg = mac[2] >= 1 && mac[2] <= 32 ? (uint32_t)mac[2] - 1u : p[FP_ALG] & 31u;
    p[FP_ALG] = (uint8_t)alg;
    p[FP_FB] = (uint8_t)clamp(p[FP_FB] + fb, 0, 7);
    car = fm6_carriers(alg);
    for (k = 0; k < 6u; k++) {
        uint8_t *op = p + k * FP_OP;
        if ((car >> k) & 1u)
            continue;
        if (!op[FP_MODE])
            op[FP_FC] = (uint8_t)clamp(op[FP_FC] + rat, 0, 31);
        for (j = 0; j < 4u; j++)
            op[FP_R1 + j] = (uint8_t)clamp(op[FP_R1 + j] - meg, 0, 99);
        op[FP_KVS] = (uint8_t)clamp(op[FP_KVS] + vm, 0, 7);
    }
    memcpy(T->mac, mac, 6);
    T->ok = 1;
}

void fm6_track(int trk, const uint8_t mac[6], int nck)
{
    fm6_trk_t *T;
    int k;
    if (trk < 0 || trk >= NTRK)
        return;
    T = &fm6_t[trk];
    if (!T->ok || memcmp(T->mac, mac, 6) != 0)
        fm6_eff(T, mac);
    if (fm6_keytrig[trk]) {                              /* the first key down: the LFO restarts */
        fm6_keytrig[trk] = 0;
        if (T->p[FP_LKS])
            T->lfo.ph = (1u << 31) - 1u;
        T->lfo.dly = 0;
    }
    for (k = 0; k < nck && k < FM6_NCK; k++) {
        fm6_lfo_step(&T->lfo, T->p);
        T->lval[k] = T->lfo.val;
        T->ldep[k] = T->lfo.depth;
    }
}

/* ------------------------------------------------------------ the voice --- */
typedef struct {                                         /* a voice; operators in Dexed's order: 0 = OP6 */
    fm6_eg_t eg[6];
    uint32_t ph[6];                                      /* phase, Q24 = a cycle */
    int32_t fq[6], base[6];                              /* the phase step; the note's log frequency */
    float gout[6], g[6], dg[6];                          /* gain at the block's end, now, per sample */
    int16_t ol[6];                                       /* output level (note, velocity), microsteps */
    int8_t rs[6];                                        /* rate scaling */
    uint8_t plan[6];                                     /* this block's routing (FM6_P_*) */
    float fb[2];                                         /* the feedback operator's last two outputs */
    float dcx, dcy;                                      /* the DC filter (Dexed's PluginFx: about 20 Hz) */
    fm6_peg_t pe;
    uint8_t down, vel, fbs, quiet, left;                 /* left: samples of the Dexed block still to render */
} fm6_voice_t;
static fm6_voice_t fm6_v[NVOICE];
#define FM6_GONE (3 << 24)                               /* an envelope level 12 octaves under a carrier at full (2.0):
                                                          * -72 dB, The Teyp Suite's end of a released voice (Melodee's: the
                                                          * bottom, FM6_SILENT 1638400) */
enum { FM6_P_ADD = 4, FM6_P_FB = 0x40, FM6_P_RUN = 0x80 };   /* plan: bits 0-1 out bus, 4-5 in bus */
#define FM6_GAIN 0.25f                                   /* a carrier at full: 2.0; The Teyp Suite's engines about 0.5 */

static void fm6_note(fm6_voice_t *s, const uint8_t *ed, int note, int vel, int fresh)
{
    uint32_t k, nt = (uint32_t)clamp(note + ed[FP_TRNSP] - 24, 0, 127);
    if (fresh)
        memset(s, 0, sizeof *s);
    s->vel = (uint8_t)clamp(vel, 0, 127);
    for (k = 0; k < 6u; k++) {                           /* Dx7Note::init */
        const uint8_t *op = &ed[k * FP_OP];
        s->ol[k] = (int16_t)fm6_outlevel(op, nt, s->vel);
        s->rs[k] = (int8_t)fm6_rscale(op, nt);
        s->base[k] = fm6_logfreq(op, nt);
        s->eg[k].level = 0;
        fm6_eg_go(&s->eg[k], op, s->ol[k], s->rs[k], 0);
    }
    fm6_peg_set(&s->pe, ed);
    s->down = 1;
    if (ed[FP_OKS] && fresh)                             /* KEY SYNC (not on a voice sounding: no click) */
        for (k = 0; k < 6u; k++)
            s->ph[k] = 0, s->gout[k] = 0.0f;
    s->quiet = 0;
    s->left = 0;
}

/* a new Dexed block: key-up, the envelopes, pitch and gains (Dx7Note::compute), the routing (FmCore) */
static void fm6_control(fm6_voice_t *s, const fm6_trk_t *T, const fm6_in_t *in)
{
    const uint8_t *ed = T->p;
    uint32_t alg = (uint32_t)ed[FP_ALG] & 31u, car = fm6_carriers(alg), k, dead = 1, has = 1u, fbs;
    int slot = in->slot < 0 ? 0 : in->slot >= FM6_NCK ? FM6_NCK - 1 : in->slot;
    int32_t lfo = T->lval[slot], dly = T->ldep[slot], sens, pm, amd, lv[6], fbv;
    uint32_t pt[4] = {0, 0, 0, 0}, pmd = ((uint32_t)ed[FP_LPMD] * 165u) >> 6;
    /* MLVL: the modulators' level, 0.75 dB a step (microsteps), Q24 */
    int32_t mod = clamp((int32_t)(in->bright * 127.0f + 0.5f) - 64, -64, 63) * 24 * (1 << 16);
    int32_t step = (int32_t)(in->detune * 127.0f + 0.5f) * (12 * 13981) / 127;   /* DTUN: up to 12 cents a step */
    static const int8_t SPREAD[6] = {0, 1, -1, 2, -2, 3};
    if (!in->held && s->down) {                          /* key up: every envelope to its fourth segment */
        s->down = 0;
        for (k = 0; k < 6u; k++)
            fm6_eg_go(&s->eg[k], &ed[k * FP_OP], s->ol[k], s->rs[k], 3);
        fm6_peg_go(&s->pe, ed, 3);
    }
    /* pitch: the LFO (PMD x PMS, after the delay), the pitch envelope, The Teyp Suite's pitch */
    sens = FM6_PMS[ed[FP_LPMS] & 7] * (lfo - (1 << 23));
    pm = (int32_t)((float)pmd * (float)dly * (float)sens * (1.0f / 549755813888.0f));
    pm += fm6_peg_step(&s->pe, ed, s->down) + (int32_t)(in->semis * (16777216.0f / 12.0f));
    /* amplitude: the LFO (AMD, after the delay) */
    lfo = (1 << 24) - lfo;
    amd = (int32_t)((float)(((uint32_t)ed[FP_LAMD] * 165u) >> 6) * (float)dly * (float)lfo * (1.0f / 4294967296.0f));
    if (amd < 0)
        amd = 0;
    for (k = 0; k < 6u; k++) {
        const uint8_t *op = &ed[k * FP_OP];
        int32_t level, freq, dt = 0;
        uint32_t a = op[FP_AMS] & 3u;
        if ((car >> k) & 1u) {                            /* (the carriers counted from OP1: 0, +1, -1, +2 ...) */
            uint32_t j, n = 0;
            for (j = 5u; j > k; j--)
                n += (car >> j) & 1u;
            dt = SPREAD[n < 6u ? n : 5u] * step;
        }
        freq = op[FP_MODE] ? s->base[k] + dt : s->base[k] + pm + dt;
        s->fq[k] = fm6_freq(freq);
        level = fm6_eg_step(&s->eg[k], op, s->ol[k], s->rs[k], s->down);
        if (a) {                                         /* AMS: the modulation takes a part of the level */
            if (!pt[a]) {
                uint32_t sa = (uint32_t)((float)amd * ((float)FM6_AMS[a] * (1.0f / 16777216.0f)));
                pt[a] = sa ? fm6_ams_pt(sa) : 198789u;
            }
            level -= (int32_t)((float)level * ((float)pt[a] * (1.0f / 16777216.0f)));
        }
        if (!((car >> k) & 1u) && mod)
            level = clamp(level + mod, 0, 20 << 24);
        lv[k] = level;
    }
    for (k = 0; k < 6u; k++) {                           /* the output operators all gone for good? */
        const fm6_eg_t *e = &s->eg[k];
        if ((((car >> k) & 1u) || ((FM6_ALG[alg][k] & 0xc0u) == 0xc0u && ed[FP_FB])) &&
            (s->down || ed[k * FP_OP + FP_L1 + 3] > 0 || e->level >= FM6_GONE || e->ix < 3u ||
             (e->ix == 3u && e->rising)))
            dead = 0;
    }
    s->quiet = dead ? (uint8_t)(s->quiet + (s->quiet < 2u)) : 0;
    fbv = ed[FP_FB] & 7;
    fbs = fbv ? 8u - (uint32_t)fbv : 16u;
    for (k = 0; k < 6u; k++) {                           /* the routing (fm6_plan, MODERN) */
        uint32_t f = FM6_ALG[alg][k], out = f & 3u, inb = (f >> 4) & 3u, add = f & 4u, run;
        float g1 = s->gout[k], g2 = lv[k] == 0 ? 1.0f / 16384.0f : fm_exp2f((float)lv[k] * (1.0f / 16777216.0f) - 14.0f);
        run = g1 >= 1120.0f / 16777216.0f || g2 >= 1120.0f / 16777216.0f;
        s->gout[k] = g2;
        s->plan[k] = 0;
        if (!run) {
            if (!add)
                has &= ~(1u << out);
            s->ph[k] += (uint32_t)s->fq[k] << FM6_LG_N;
            continue;
        }
        if (!((has >> out) & 1u))
            add = 0;
        if (inb && !((has >> inb) & 1u))
            inb = 0;
        s->g[k] = g1;
        s->dg[k] = (g2 - g1) * (1.0f / FM6_N);
        s->plan[k] = (uint8_t)(FM6_P_RUN | out | add | inb << 4);
        if (!inb && (f & 0xc0u) == 0xc0u && fbs < 16u) {
            s->plan[k] |= FM6_P_FB;
            s->fbs = (uint8_t)fbs;
        }
        has |= 1u << out;
    }
}

/* an operator over n samples, modulated by in[] (0: none), added to or into out[] */
#define FM6_LOOP(Y)                                                                                \
    do {                                                                                           \
        if (add)                                                                                   \
            for (i = 0; i < n; i++) {                                                              \
                g += dg;                                                                           \
                out[i] += (Y);                                                                     \
                ph += fq;                                                                          \
            }                                                                                      \
        else                                                                                       \
            for (i = 0; i < n; i++) {                                                              \
                g += dg;                                                                           \
                out[i] = (Y);                                                                      \
                ph += fq;                                                                          \
            }                                                                                      \
    } while (0)
static void fm6_op(fm6_voice_t *s, uint32_t k, float *out, const float *in, int add, uint32_t n)
{
    uint32_t ph = s->ph[k], i, fq = (uint32_t)s->fq[k];
    float g = s->g[k], dg = s->dg[k];
    if (in)
        FM6_LOOP(fm6_sin(fm6_phase(ph, in[i])) * g);
    else
        FM6_LOOP(fm6_sin(ph & 0xFFFFFFu) * g);
    s->ph[k] = ph;
    s->g[k] = g;
}
/* the feedback operator: its last two outputs, averaged, modulate it */
static void fm6_op_fb(fm6_voice_t *s, uint32_t k, float *out, int add, uint32_t n)
{
    uint32_t ph = s->ph[k], i, fq = (uint32_t)s->fq[k];
    float g = s->g[k], dg = s->dg[k], y0 = s->fb[0], y = s->fb[1], m;
    const float fbk = 1.0f / (float)(1u << (s->fbs + 1u));
    for (i = 0; i < n; i++) {
        g += dg;
        m = (y0 + y) * fbk;
        y0 = y;
        y = fm6_sin(fm6_phase(ph, m)) * g;
        if (add)
            out[i] += y;
        else
            out[i] = y;
        ph += fq;
    }
    s->ph[k] = ph;
    s->g[k] = g;
    s->fb[0] = y0;
    s->fb[1] = y;
}

int fm6_voice(int vi, const fm6_in_t *in, float *out, float *busa, int n)
{
    fm6_voice_t *s;
    const fm6_trk_t *T;
    float busb[FM6_N];
    int done = 0, i;
    if (vi < 0 || vi >= NVOICE || in->trk < 0 || in->trk >= NTRK) {
        for (i = 0; i < n; i++)
            out[i] = 0.0f;
        return 0;
    }
    s = &fm6_v[vi];
    T = &fm6_t[in->trk];
    if (!T->ok) {                                        /* (no prepare yet: the patch as it is) */
        static const uint8_t M0[6] = {0, 64, 0, 7, 16, 7};
        fm6_eff(&fm6_t[in->trk], M0);
    }
    if (in->start)
        fm6_note(s, T->p, in->note, in->vel, in->start == 2);
    while (done < n) {
        uint32_t m, k;
        float *sum = out + done, *bus[2];
        if (!s->left) {
            fm6_control(s, T, in);
            s->left = FM6_N;
        }
        m = (uint32_t)(n - done);
        if (m > s->left)
            m = s->left;
        bus[0] = busa + done;
        bus[1] = busb;
        for (k = 0; k < m; k++)
            sum[k] = 0.0f;
        for (k = 0; k < 6u; k++) {
            uint32_t pl = s->plan[k], o = pl & 3u, ib = (pl >> 4) & 3u;
            float *dst = o ? bus[o - 1u] : sum;
            if (!(pl & FM6_P_RUN))
                continue;
            if (pl & FM6_P_FB)
                fm6_op_fb(s, k, dst, pl & FM6_P_ADD, m);
            else
                fm6_op(s, k, dst, ib ? bus[ib - 1u] : 0, pl & FM6_P_ADD, m);
        }
        {                                                /* the level, Dexed's DC filter (y = x - x' + (1 - 126/FS) y') */
            float x1 = s->dcx, y = s->dcy;
            for (k = 0; k < m; k++) {
                float x = fm_clampf(sum[k], -16.0f, 16.0f) * FM6_GAIN;
                y = x - x1 + 0.99714286f * y;
                x1 = x;
                sum[k] = y;
            }
            s->dcx = x1;
            s->dcy = fm_flush(y);
        }
        s->left = (uint8_t)(s->left - m);
        done += (int)m;
    }
    return s->quiet < 2u;
}

/* the picture's (pages.c): the patch through the alg and ratio knobs - its algorithm (1..32, the return's bits 8..),
 * its carriers (bits 0..5, OP1 first), each operator's output level (OP1 first) and frequency ratio (0: fixed) */
uint32_t fm6_shape(int patch, int alg, int ratio, uint8_t ol[6], float fr[6])
{
    const uint8_t *p = FM6_PATCH[patch >= 0 && patch < FM6_NPATCH ? patch : 0];
    uint32_t a = alg >= 1 && alg <= 32 ? (uint32_t)alg - 1u : p[FP_ALG] & 31u, car = fm6_carriers(a), k, m = 0;
    for (k = 0; k < 6u; k++) {                           /* OP1 = operator 5 */
        const uint8_t *op = p + (5u - k) * FP_OP;
        int c = (car >> (5u - k)) & 1u, fc = op[FP_FC] + (c ? 0 : ratio - 16);
        fc = fc < 0 ? 0 : fc > 31 ? 31 : fc;
        ol[k] = op[FP_OL];
        fr[k] = op[FP_MODE] ? 0.0f : (fc ? (float)fc : 0.5f) * (1.0f + (float)op[FP_FF] * 0.01f);
        m |= (uint32_t)c << k;
    }
    return m | (a + 1u) << 8;
}
