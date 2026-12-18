/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite's tape: the OP-1's way of working on the FM-1. Four tracks of one long tape (TAPE_BARS bars), recorded live
 * and cut like tape: LIFT a piece (or the loop) off a track into the clipboard, DROP it at the playhead (on any track,
 * as often as wanted), SPLIT a track at a bar line, JOIN two pieces again, ERASE a piece. The loop's in and out, the
 * playhead and the cuts are on bar lines only: whatever is cut out or dropped keeps the bar's rhythm.
 *
 * An audio tape does not fit the FM-1 (a second of four tracks is ~350 KB; the chip has 512 KB of SRAM, nearly all
 * spent): the tape holds what was played, a note or a hit an event (when, how long, which key, how hard), and the
 * track's sound plays it back live. A note keeps the key's raw number; it plays through the track's player (arp, strum,
 * hold) as a key would.
 *
 * Time is counted in ticks, PPS (24) a sixteenth, TAPE_TPB a bar, at the project's tempo. The events of all four
 * tracks are one array sorted by time (each says its track), so the sequencer plays them with one cursor. The
 * sequencer reads the array in the audio interrupt; everything here changes it and runs in the main loop with the
 * interrupt locked out (plat_lock), after which the sequencer looks its cursor up again (seq_tape_edited). */
#pragma once
#include <stdint.h>

#define TAPE_TRK 6                    /* tape tracks: instrument tracks 1-6 */
#define TAPE_N 5                      /* the tapes there are: 1-5 (tape 6 gone, 2026-12-13; TAPE_TRK the songs' format) */
#define TAPE_BARS 256                 /* the tape's length: 256 bars (8.5 minutes at 120) */
#define TAPE_TPS 24                   /* ticks a sixteenth (pattern.h PPS) */
extern uint8_t tape_bar16;            /* sixteenths a bar: the song's meter's (16: 4/4; 10: 5/8 ...; 2026-11-18) */
#define TAPE_TPB ((uint32_t)tape_bar16 * TAPE_TPS)   /* ticks a bar */
#define TAPE_END ((uint32_t)TAPE_BARS * TAPE_TPB)
#define TAPE_NEV 4096                 /* events the tape holds (all tracks) */
#define TAPE_CLIP 1024                /* events the clipboard holds */
#define TAPE_LEN_MAX 0xFFFFu          /* a note's longest: 170 bars */

/* an event: w = the time (bits 0..23) | the track (24..26) | TEV_TAKE | TEV_CC | a note's sound (bits 27, 30, 31:
 * tev_patch); a note: key 1..127 (a kit's sound 1..11), vel 1..127, len ticks (at least 1); a knob's move (TEV_CC): len
 * the parameter (synth.h TP_*), vel its value 0..254, key 0 */
typedef struct {
    uint32_t w;
    uint16_t len;
    uint8_t key, vel;
} tev_t;                              /* 8 bytes */
#define TEV_TIME_MASK 0xFFFFFFu
#define TEV_TAKE 0x10000000u          /* recorded in the last take (UNDO TAKE takes these away) */
#define TEV_CC 0x20000000u            /* a knob's move, not a note: the parameter set to the value from here on */
#define TEV_CC_MAX 254u               /* a move's highest value (255: seq.h LOCK_NONE, the knob's own) */
static inline uint32_t tev_time(const tev_t *e) { return e->w & TEV_TIME_MASK; }
static inline int tev_trk(const tev_t *e) { return (int)(e->w >> 24 & 7u); }
static inline int tev_cc(const tev_t *e) { return (e->w & TEV_CC) != 0; }
static inline uint32_t tev_end(const tev_t *e) { return tev_time(e) + (tev_cc(e) ? 1u : e->len); }
static inline uint32_t tev_w(uint32_t time, int trk) { return (time & TEV_TIME_MASK) | (uint32_t)(trk & 7) << 24; }
/* a note's sound: the track's patch it was recorded with, 1..TAPE_NPATCH (T->patch[trk][p - 1]); 0 none (recorded
 * before the patches, or a kit's): the track's sound as it is. Three bits, the ones w has free (27, 30, 31) */
#define TEV_PATCH 0xC8000000u
static inline int tev_patch(const tev_t *e) { return (int)((e->w >> 27 & 1u) | (e->w >> 29 & 6u)); }
static inline uint32_t tev_patch_w(int p) { return (uint32_t)(p & 1) << 27 | (uint32_t)(p & 6) << 29; }

#define TAPE_CUTW (TAPE_BARS / 32)
/* the patches: the sounds a track's notes were recorded with (a piano in bar 1, an organ in bar 2), each note says its
 * own (tev_patch), and the track's sound changes to it as the note plays. TAPE_NPATCH a track; a patch is the app's
 * bytes (its sound, its name), byte 0 1 when it holds one. A patch no note (on the tape or in the clipboard) has is
 * free again */
#define TAPE_NPATCH 7
#define TAPE_PATCH_LEN 56
#define TAPE_NFAV 12                  /* a song's favorites */
#define SQ_MAX 32                     /* the step sequencer's steps at most (a bar of 12/8: 24) */
#define SQ_NN 4                       /* notes a step at most */
#define SQ_FING 8                     /* Fingers' patterns a tape (white keys 1..8) */
typedef struct {
    uint16_t n;                       /* events */
    uint8_t loop_on, rsv0;
    uint16_t loop_in, loop_out;       /* the loop: bars loop_in .. loop_out - 1 */
    uint16_t head;                    /* the playhead (a bar): where PLAY starts */
    uint16_t memo;                    /* the bookmark: its bar + 1 (0: none set) */
    uint32_t cut[TAPE_TRK][TAPE_CUTW];   /* SPLIT's cuts: bit b = a cut at bar line b (between bar b - 1 and b) */
    tev_t ev[TAPE_NEV];
    uint8_t patch[TAPE_TRK][TAPE_NPATCH][TAPE_PATCH_LEN];   /* (a tape saved before them is this short of it) */
    uint8_t fav[TAPE_NFAV][TAPE_PATCH_LEN];  /* the song's favorites (Instrument's FAVORITE; the "favorites" engine):
                                              * a patch's bytes each, byte 0 1 (0 free); a tape saved before them
                                              * (2026-11-14) is this short of it */
    uint8_t sq_on;                    /* the step sequencer (SEQ, 2026-11-20) on: bit t, tape t */
    uint8_t sq_rsv[3];
    uint8_t sq[TAPE_TRK][SQ_MAX][SQ_NN];   /* its steps, a sixteenth each (a bar's: tape_bar16): up to SQ_NN notes (a
                                       * kit: its sounds 1..11), 0 none */
    uint8_t sq_mode[TAPE_TRK];        /* (2026-11-20) 0 the sequence as above; 1..SQ_FING Fingers (OP-1's): white keys 1..8
                                       * each play their own pattern (sq_fing), this one the one SEQ's page edits */
    uint8_t sq_mrsv[2];
    uint8_t sq_fing[TAPE_TRK][SQ_FING][SQ_MAX][SQ_NN];   /* Fingers' patterns; last: a tape saved before them is this
                                       * short of it */
} tape_t;
#define TAPE_LEN_NOFING ((uint32_t)sizeof(tape_t) - TAPE_TRK - 2u - TAPE_TRK * SQ_FING * SQ_MAX * SQ_NN)
#define TAPE_LEN_NOSQ (TAPE_LEN_NOFING - 4u - TAPE_TRK * SQ_MAX * SQ_NN)
#define TAPE_LEN_SQ1 (TAPE_LEN_NOSQ + 4u + TAPE_TRK * SQ_MAX)   /* (a note a step: the first days' tape, 2026-11-20) */
#define TAPE_LEN_NOFAV (TAPE_LEN_NOSQ - TAPE_NFAV * TAPE_PATCH_LEN)
#define TAPE_LEN_NOPATCH (TAPE_LEN_NOFAV - TAPE_TRK * TAPE_NPATCH * TAPE_PATCH_LEN)

/* the clipboard (LIFT, DROP): the events with times from its start, its length in bars */
typedef struct {
    uint16_t n, bars;
    uint8_t all, rsv[3];              /* all: lifted off the four tracks together (each event says its track) */
    tev_t ev[TAPE_CLIP];
} tape_clip_t;

void tape_init(tape_t *T);
void tape_check(tape_t *T);                       /* a loaded tape made safe: sorted, in range, counts in bounds */
uint32_t tape_lower(const tape_t *T, uint32_t time);   /* the first event at or after time (n: none) */
int tape_insert(tape_t *T, uint32_t time, int trk, int key, int vel, uint32_t len, uint32_t flags);   /* -1: full
                                                      * (flags TEV_CC: a knob's move, len its parameter, vel its value) */
/* a knob's moves on track trk from time a to b (both included) taken away, the last take's kept: what a take's new
 * moves record over; how many */
int tape_cc_clear(tape_t *T, int trk, int param, uint32_t a, uint32_t b);
int tape_cc_any(const tape_t *T, int trk, int param, uint32_t a, uint32_t b, int take);
int tape_other_any(const tape_t *T, int trk, uint32_t a, uint32_t b, int patch);
int tape_cc_clear_take(tape_t *T, int trk, int param, uint32_t a, uint32_t b);   /* (the take's own too: a loop's
                                                  * pass before, 2026-11-20) */
/* a note recorded with sound `patch` over a..b: track trk's notes of another sound there go (a tape plays one
 * instrument at a time; its notes together only in the same sound). The count gone */
int tape_clear_other(tape_t *T, int trk, uint32_t a, uint32_t b, int patch);
/* (2026-12-04) a note about to be recorded at *t0 for *len: track trk's notes of the same key it overlaps made one with
 * it, so none ends another's sound (a loop's next pass held the key again: the first pass's note ended where the
 * second let go). An earlier one ends where the later begins, the later lasts to the latest end; one beginning with it
 * goes (its end kept). *len as it must be then */
void tape_merge_key(tape_t *T, int trk, int key, uint32_t *t0, uint32_t *len, int cont);   /* (cont: the piece a held
                                                  * note goes on with past a loop's end: one with the notes it meets,
                                                  * from the earliest start to the latest end) */
int tape_track_events(const tape_t *T, int trk);      /* events on a track (notes and knob moves) */
int tape_track_ccs(const tape_t *T, int trk);         /* knob moves on a track */
uint32_t tape_last_bar(const tape_t *T);          /* the bar after the last note ends (0: an empty tape) */
int tape_bar_has(const tape_t *T, int trk, int bar);   /* a note starts in bar (the picture; knob moves not) */

/* the edits, on bar lines: from bar a up to (not including) bar b */
int tape_erase(tape_t *T, int trk, int a, int b);     /* notes starting there go, a note running into it ends at a;
                                                      * the events taken away */
int tape_lift(tape_t *T, int trk, int a, int b, tape_clip_t *C);   /* copied to the clipboard, then erased; the
                                                      * events lifted, -1 the clipboard too small (nothing done) */
int tape_drop(tape_t *T, int trk, int at, const tape_clip_t *C, int tpatch);   /* the clipboard over bars at .. at +
                                                      * its bars (merged with what is there); -1 the tape too full
                                                      * (nothing done). tpatch >= 0: a piece from another track takes
                                                      * that patch (the track's own sound: only its notes come over) */
/* the four tracks together (HOME with the tools): the span from the latest cut at or before bar on any track to the
 * earliest after it on any (no cut after it: the last note's end); lifted, and dropped back onto their own tracks */
void tape_piece_all(const tape_t *T, int bar, int *a, int *b);
int tape_lift_all(tape_t *T, int a, int b, tape_clip_t *C);
/* an empty bar inserted before bar on every track: what is at or after it moves a bar later (a note running over the
 * bar line keeps its length), and so do the cuts (a cut at bar stays as well: the empty bar a piece of its own); what
 * starts in the tape's last bar falls off its end. The events lost */
int tape_insert_bar(tape_t *T, int bar);
/* one track alone (2026-11-18): an empty bar at bar (its notes from there a bar to the right; its last bar's off the
 * end: their count); its bar at bar taken away (its notes there gone, the ones after a bar to the left: the count gone) */
int tape_insert_bar_trk(tape_t *T, int trk, int bar);
int tape_erase_bar_trk(tape_t *T, int trk, int bar);
/* the pieces: the cuts of a track split it; bar's piece is from the cut at or before it to the next cut */
void tape_piece(const tape_t *T, int trk, int bar, int *a, int *b);
int tape_cut_has(const tape_t *T, int trk, int bar);
/* paper kept where it has no notes (2026-12-13): a bar of tape trk cut off empty by SPLIT keeps its paper; the bits in
 * tape 6's patch room (free since tape 6 went), marked "KP" so an old song's patches read as none */
int tape_keep_has(const tape_t *T, int trk, int bar);
void tape_keep_set(tape_t *T, int trk, int bar, int on);
void tape_cut_set(tape_t *T, int trk, int bar, int on);
int tape_cut_near(const tape_t *T, int trk, int bar, int reach);   /* the cut nearest bar line bar within reach, -1 */
int tape_cut_after(const tape_t *T, int trk, int bar);    /* the first cut after bar line bar, -1 */
int tape_cut_before(const tape_t *T, int trk, int bar);   /* the last cut before bar line bar, -1 */
/* the patches: the one holding snd (TAPE_PATCH_LEN bytes, snd[0] 1) on track trk, or a free one given it; 1.., 0 all
 * taken (a patch is taken while a note on trk has it, on the tape or in C, which may be 0) */
int tape_patch_add(tape_t *T, int trk, const uint8_t *snd, const tape_clip_t *C);

/* the last take */
void tape_take_forget(tape_t *T);                 /* the events recorded so far are no longer the last take */
int tape_take_undo(tape_t *T);                    /* the last take's events taken away; how many */
int tape_take_count(const tape_t *T);
