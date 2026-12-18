/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite audio engine: the sequencer, the voices (synth + drumline per track), the sends, the two FX
 * tracks, the master; the two cores and the overload guard. engine_render() runs in the
 * audio interrupt; everything else is called from the main loop and reaches the interrupt through
 * the command queue (one 32-bit word a command, single producer / consumer), so the engines' state
 * is only ever touched by one context.
 *
 * Parameters: track t's par[NTP] (dsp/synth.h) lives in the project (proj.trk[t].par) and is
 * mirrored into the engine with engine_set(); the interrupt reads the engine's copy. */
#pragma once
#include <stdint.h>
#include "seq/seq.h"
#include "dsp/synth.h"
#include "dsp/drumline.h"
#include "dsp/d909.h"                 /* d909_res_get, d909_res_ok: the 909 cymbals' samples (the resource region) */
#include "dsp/fx.h"

extern seq_t seq;
/* HOME's punch-in FX (SEL, then a white key held): on every track at once while held. The bits (the tape keeps them:
 * their numbers stay; the white keys' order: pages.c PF_KEY): an octave down, low-pass, high-pass, gate (sixteenths),
 * an octave up, scratch (2026-11-20, swap's place: the record pushed and pulled under the needle, the fader open on
 * the push), wobble (slow, 0.1 Hz), echo throw (2026-11-20, auto-pan's place: the mix into FX I while held, its echoes ringing out), riser (2026-11-20,
 * sordino's place: a resonant high-pass sweeping up while held), morendo (dying away while held), tape stop (back as
 * slowly). The UI writes the mask, the engine reads it each block */
enum { PF_OCTDN, PF_LP, PF_HP, PF_GATE, PF_OCTUP, PF_SCRATCH, PF_WOBBLE, PF_CRUSH, PF_RISER, PF_MOREN, PF_STOP, NPF };
extern volatile uint16_t eng_pfx, eng_pfx_tape;
/* GLO's Global FX: two of them (each a GX_* and its amount 0..100), on the whole mix while the transport plays */
enum { GX_OFF, GX_VINYL, GX_WOBBLE, GX_RAIN, GX_WIND, NGX };   /* (water, fire: gone 2026-11-14) */
extern volatile uint8_t eng_gfx[4];
/* the sampler's PLAY (engine.c prev_master): a sample from lo to hi once, over the mix; eng_prev_pos -1: done */
extern volatile int32_t eng_prev_lo, eng_prev_hi, eng_prev_pos;
extern volatile uint8_t eng_prev_go;
#ifdef PLAT_HOST
void engine_lookahead(int on);                   /* the look-ahead on (the default) or off: LOOM_LOOKAHEAD=0 */
uint32_t engine_lookahead_most(void);            /* the most calls a block queued */
uint32_t engine_lookahead_lost(void);            /* calls that found the queue full */
#endif                      /* the sequencer (its pattern pointer is the project's) */
/* the profiler's stages (samples.c SB_PROF, tools/perf_read.py), in plat_cycles() units: the sequencer and the queue,
 * the synth's voices on the first core and the second core's job (timed where it ran), the drum tracks, FX I, FX II
 * (with the returns), the master, the first core waiting for the second, a stretch's set-up (the buffers, the
 * performance state, the synth's prepare, the split), the halves' sum and meters, the output's conversion, the whole
 * render; PR_SUBS counts the stretches; PR_NOTE: the notes, hits and locks the sequencer sends (inside PR_SEQ). eng_prof_worst: the stages of the slowest block since eng_prof_reset was set */
enum { PR_SEQ, PR_SYNTH0, PR_SYNTH1, PR_DRUM, PR_FX, PR_MST, PR_WAIT, PR_FX2, PR_PREP, PR_MIX, PR_OUT, PR_ALL, PR_SUBS,
       PR_NOTE, PR_SIX, PR_STEP, PR_SUB, PR_COMP, PR_LOCKS, PR_NOTES, PR_FIRE, PR_DRAIN, PR_FXJ, ENG_PROF_N };
extern volatile uint32_t eng_prof[ENG_PROF_N], eng_prof_frames, eng_prof_worst[ENG_PROF_N];
extern volatile uint8_t eng_prof_reset;
/* the slowest block's voices: [i] its time in permille of the block | (engine | 32 started | 64 core 1 | 128 sounded) << 16;
 * [NVOICE] the first stretch's split k | the first core's units << 8 | the second's << 16 | stretches << 24 */
extern volatile uint32_t eng_vworst[NVOICE + 2];
/* the blocks around the slowest one since eng_prof_reset (the oldest first; it is the 8th, 4 follow): each its whole render, the synth on each
 * core, the sequencer, the drums, the notes (permille of the block's budget), its stretches, its voices */
#define TRACE_N 12
#define TRACE_K 8
extern uint16_t trace_worst[TRACE_N][TRACE_K];
extern volatile uint32_t eng_prof_drum[NTRK];          /* each drum track's time (in PR_DRUM) */

void engine_init(patterns_t *P, uint8_t (*par)[NTP]);    /* par: NALLTRK arrays (the project's) */
void engine_render(int32_t *out_lr, uint32_t n, uint32_t gain_q12);   /* ISR: n stereo frames, 24-bit in int32 */
int engine_live(int trk, int param);                     /* a lock's value now on a parameter, -1 none */
void engine_load(uint32_t pct);                          /* ISR, after a block: the overload guard's input */
void engine_set_core2(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void));   /* 0, 0 = one core */

/* main loop -> interrupt (queued) */
void engine_set(int trk, int param, int val);            /* a knob: the engine's par copy + the voices */
void engine_set_all(int trk);                            /* every parameter of a track (load, preset) */
void engine_key(int trk, int note, int on, int vel);
void engine_key_after(int trk, int note, int key, int ms);   /* (Chords' STRUM: a note-on MS ms later, KEY's)
                                                           */
void engine_ratchet(int trk, int note, int r, int step_ms);   /* (the step preview's RATCHET hits, 2026-12-05) */
void engine_ratchet_cancel(void);
void engine_strum_cancel(int key);
void engine_choke(int trk);
int engine_smp_pos(int trk, int idx);             /* a sample's playing place on a track (samples), -1 none */                       /* a track's voices out at once (~5 ms; Sample Parameters) */                   /* (KEY's strummed notes not played yet: none) */     /* a key through the sequencer's player and brain */
void engine_keys_off(int trk);
void engine_master(int p, int val);
void engine_fx(int slot, int pick, const uint8_t knob[4], int hp, int lp, int width);   /* pick: fx.h (effect, reverb
                                                                                        * mode); width: PING WIDTH */
#define TP_FX_WIDTH TP_X1               /* an FX track's PING WIDTH (the delay's; 127 full, from format 20) */
int engine_fx_has(int slot, int pick);                   /* the slot can do this effect (fx.h fx_has) */
void engine_panic(void);
void engine_transport(int what);                         /* 0 stop, 1 start, 2 continue, 3 start from the top */
void engine_metronome(int mode);
void engine_metro_sound(int snd, int hear);              /* the metronome's sound (0..9); hear: one click now */
int engine_pitch_c(int trk);                             /* the track's performance pitch now (cents: the bends) */
void engine_key_bend(int trk, int cents, int ms);       /* the octave buttons held: the keys' track bent (0 back) */
void engine_tempo(int bpm_x10);                          /* the tempo in tenths of a BPM (400..3000) */
void engine_groove(int type);                            /* the project's groove type (pattern.h GR_*) */
enum { SCENE_NOW, SCENE_BAR, SCENE_END };
void engine_scene(int scene, int when);                  /* a scene: now (seq_set_scene), at the next bar line or at
                                                          * the end of track 1's pattern (seq_cue_scene) */

/* drum tracks (engine drumline): the Filter page's five values reach drumline_filter(). With TP_FTYPE
 * FT_DYNAMIC the knobs mean low cut = TP_CUT, compression = TP_RES, drive = TP_FENV, hi cut = TP_KTRK; any
 * other type turns the dynamic filter off. The warble throw (PX_WARBLE) on a drum track forces the dynamic
 * filter on with its low cut raised (PUNCH_HP), the other three as the knobs (or neutral when the track's
 * type is not dynamic), and sets perf_t.hp for the synth's sake. */
#define PUNCH_HP 90

/* MIDI's fixed channels (from 0): tracks 1-8 on 0-7, FX I and FX II on 8 and 9, the master and the scenes on 10;
 * 11-15 the track playing (eng_midi_trk, the main loop's inst_trk()) */
enum { CH_FX1 = NTRK, CH_FX2, CH_MASTER };
extern volatile uint8_t eng_midi_omni;                   /* the USB port a MIDI In: its keys play the track picked */
extern volatile uint8_t eng_midi_trk;                    /* channels 12-16's track: set once a frame (ui_frame,
                                                          * before cc_in_drain) from inst_trk() */

/* state for the screen (written by the interrupt) */
extern volatile uint8_t eng_step[NSEQT];                 /* playheads */
float engine_glfo_now(void);                             /* the shared LFO's value now, -1..1 (GLO's LFO page) */
int engine_cc_take(uint32_t *pkt);                       /* the main loop: the next CC / Program Change / master-channel
                                                          * note-on from MIDI in (a USB-MIDI packet), 0 none */
extern volatile uint16_t eng_peak[NALLTRK];              /* meters after the faders, Q14 (to +6 dB): the loudest
                                                          * since the UI took it (and set it to 0) */
extern volatile uint8_t eng_drum_hit[NDRUM];             /* the selected drum track's last hits (255 = full) */
extern volatile uint8_t eng_midi_hit[NTRK];              /* a note on gone out on track t's channel (255, eased out) */
extern volatile uint8_t eng_ghost[NTRK];                 /* a muted track's step that would have played: its velocity
                                                          * (the loudest since the UI took it, and set it to 0) */
extern volatile uint32_t eng_dbg_clip;                    /* (DEBUG: samples clipped at the output, 2026-12-18) */
extern volatile uint8_t eng_voices, eng_voices_max;      /* sounding, and the guard's cap */
extern volatile uint16_t eng_quiet;                      /* blocks in a row the output stayed under -60 dB (to 65535) */
extern volatile uint32_t eng_guard_count;
extern volatile uint16_t eng_heals;                      /* NaNs caught in the mix: the states cleared */
extern volatile float eng_pump_db;                       /* the master's pump: its duck now, dB (the Master out page) */
extern volatile uint8_t eng_scene_now, eng_scene_cue;
#define SCOPE_N 256u
extern int16_t eng_scope[SCOPE_N];                       /* the last output samples, for the screen */
extern volatile uint32_t eng_scope_w;
int engine_core2_state(void);                            /* 0 one core (never had), 1 two, 2 lost, 3 barred */
