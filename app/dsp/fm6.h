/* SPDX-License-Identifier: GPL-3.0-only */
/* The Teyp Suite's fm6 engine (synth.h EG_FM6): Melodee's FM6, a six-operator DX7-style FM voice (github.com/keremimo/melodee
 * firmware/src/fm6_core.c and eng_fm6.c, Copyright (C) 2026 Kerem Kilic (Ellic Studio); portions Copyright (C) 2026
 * Leo Kuroshita (@kurogedelic), Hügelton Instruments), itself a restatement in C of MSFA (Copyright 2012 Google Inc.,
 * Apache-2.0) and Dexed (Copyright 2013-2025 Pascal Gauthier, GPL-3.0-or-later). dsp/fm6.c says what The Teyp Suite kept.
 *
 * The engine page: patch (one of the 24 factory voices, FM6_PATCH_N), bright (the modulators' level, about 64),
 * env (the modulators' envelope rates, about 64: lower faster, higher slower), detune (the carriers spread). The
 * second page: alg (0 the patch's, 1..32), feedback (about 7), ratio (the modulators' coarse ratio, about 16), velo
 * (the modulators' velocity sensitivity, about 7). The voice's amplitude is the patch's own envelopes (the Envelope
 * page does nothing); the filter, its envelope, the LFO, the character stage and the sends are as on any track. */
#pragma once
#include <stdint.h>

#define FM6_NPATCH 24
#define FM6_NCK 8                       /* (synth.c NCK: the chunk slots of one prepare) */
extern const char *const FM6_PATCH_N[FM6_NPATCH];

void fm6_init(void);                    /* the sine table (synth_init) */
/* a track playing fm6, before its voices render (synth_prepare): the patch through the macros (patch 0..23, env,
 * alg, feedback, ratio, velo: the knobs' values), the DX7 LFO stepped once per chunk for nck chunks */
void fm6_track(int trk, const uint8_t mac[6], int nck);
extern volatile uint8_t fm6_keytrig[8]; /* a first key down on the track: its LFO restarts (set by the note) */

typedef struct {
    int trk, slot;                      /* the track; the chunk slot of its prepare this is in */
    int held;                           /* the key is down */
    int start;                          /* 0, or a note to start: 1 on the voice as it is, 2 on a fresh one */
    int note, vel;                      /* 0..127 */
    float semis;                        /* the pitch against the note: glide, bend, octave, LFO (semitones) */
    float bright, detune;               /* the knobs 0..1 */
} fm6_in_t;
/* n samples (<= 64) of voice vi into out (bus: n floats of scratch); 0 when it has ended */
int fm6_voice(int vi, const fm6_in_t *in, float *out, float *bus, int n);
/* the picture's: alg in the return's bits 8.., the carriers bits 0..5 (OP1 first), levels and ratios OP1 first */
uint32_t fm6_shape(int patch, int alg, int ratio, uint8_t ol[6], float fr[6]);
