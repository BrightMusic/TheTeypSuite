/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite's tape tests: the edits (tape.c) on plain data, then the sequencer playing and recording the tape (seq.c's tape
 * part), run as the engine runs it (seq_until_event / seq_advance) into a sink that logs every call with its sample
 * time. Prints "ok name" per test; exits 1 on the first failure. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "seq.h"

enum { E_ON, E_OFF, E_DRUM, E_DOFF, E_METRO, E_LOCK, E_OTHER };
typedef struct {
    int kind;
    uint32_t t;
    int trk, a, b;
    uint32_t tag;
} ev_t;
#define NEV 20000
static ev_t ev[NEV];
static int nev;
static uint32_t now;
static patterns_t P;
static uint8_t par[NALLTRK][NTP];
static seq_t S;
static tape_rt_t RT;
static tape_clip_t C;
static const char *cur = "";

static void log_ev(int kind, int trk, int a, int b, uint32_t tag)
{
    if (nev < NEV) {
        ev_t *e = &ev[nev++];
        e->kind = kind;
        e->t = now;
        e->trk = trk;
        e->a = a;
        e->b = b;
        e->tag = tag;
    }
}
static void s_on(void *x, int trk, int note, int vel, int glide, uint32_t tag) { (void)x; (void)glide; log_ev(E_ON, trk, note, vel, tag); }
static void s_off(void *x, int trk, uint32_t tag) { (void)x; log_ev(E_OFF, trk, 0, 0, tag); }
static void s_drum(void *x, int trk, int sound, int vel, int pitch, int sh, int lg)
{
    (void)x; (void)pitch; (void)sh; (void)lg;
    log_ev(E_DRUM, trk, sound, vel, 0);
}
static void s_lock(void *x, int trk, int param, int val) { (void)x; log_ev(E_LOCK, trk, param, val, 0); }
static void s_bend(void *x, int trk, int cents) { (void)x; (void)trk; (void)cents; }
static void s_punch(void *x, uint32_t d, uint32_t m) { (void)x; (void)d; (void)m; }
static void s_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2) { (void)x; (void)st; (void)d1; (void)d2; }
static void s_step(void *x, int trk, int step) { (void)x; (void)trk; (void)step; }
static void s_scene(void *x, int sc) { (void)x; (void)sc; }
static void s_metro(void *x, int acc) { (void)x; log_ev(E_METRO, -1, acc, 0, 0); }
static void s_pan(void *x, int trk, int pan) { (void)x; (void)trk; (void)pan; }
static void s_drum_off(void *x, int trk, int sound) { (void)x; log_ev(E_DOFF, trk, sound, 0, 0); }
static void s_ghost(void *x, int trk, int sound, int vel) { (void)x; (void)trk; (void)sound; (void)vel; }
static const seq_sink_t sink = {s_on, s_off, s_drum, s_lock, s_bend, s_punch, s_midi, s_step,
                                s_scene, s_metro, s_pan, s_drum_off, s_ghost, 0};

static void fail(const char *what, int line)
{
    printf("FAIL %s (line %d): %s\n", cur, line, what);
    for (int i = 0; i < nev && i < 200; i++)
        if (ev[i].kind != E_METRO)
            printf("  %7u kind %d trk %d a %d b %d tag %x\n", ev[i].t, ev[i].kind, ev[i].trk, ev[i].a, ev[i].b, ev[i].tag);
    printf("  tape: %u events\n", P.tape.n);
    for (int i = 0; i < P.tape.n && i < 40; i++)
        printf("    %6u trk %d key %d vel %d len %d%s\n", tev_time(&P.tape.ev[i]), tev_trk(&P.tape.ev[i]), P.tape.ev[i].key,
               P.tape.ev[i].vel, P.tape.ev[i].len, P.tape.ev[i].w & TEV_TAKE ? " take" : "");
    exit(1);
}
#define CHECK(c) do { if (!(c)) fail(#c, __LINE__); } while (0)

#define L16 5512u                     /* a sixteenth at 120 BPM: 5512.5 samples */
#define TICK (L16 / 24u)              /* a tick: ~229.7 samples */
#define BAR (16u * L16 + 8u)

static void reset(void)
{
    memset(&P, 0, sizeof P);
    patterns_init(&P);
    tape_init(&P.tape);
    memset(par, 0, sizeof par);
    for (int t = 0; t < NTRK; t++)
        par[t][TP_ENGINE] = EG_KNIT;
    seq_init(&S, &P, par);
    seq_tape_attach(&S, &RT);
    S.clock = SEQ_CLK_INTERNAL;
    nev = 0;
    now = 0;
}
static void run(uint32_t n)
{
    while (n) {
        uint32_t k = seq_until_event(&S, n);
        if (k > 256u)
            k = 256u;
        now += k;
        seq_advance(&S, k, &sink);
        n -= k;
    }
}
static void start(void)
{
    seq_start(&S, 1);
    seq_advance(&S, 0, &sink);
}
static void stop(void)
{
    seq_stop(&S);
    seq_advance(&S, 0, &sink);
}
static int near(uint32_t t, uint32_t want, uint32_t tol) { return t + tol >= want && t <= want + tol; }
static int count(int kind, int trk)
{
    int n = 0;
    for (int i = 0; i < nev; i++)
        n += ev[i].kind == kind && (trk < 0 || ev[i].trk == trk);
    return n;
}
static ev_t *nth(int kind, int trk, int k)
{
    for (int i = 0; i < nev; i++)
        if (ev[i].kind == kind && (trk < 0 || ev[i].trk == trk) && k-- == 0)
            return &ev[i];
    return 0;
}
static ev_t *off_of(const ev_t *on)
{
    for (int i = (int)(on - ev) + 1; i < nev; i++)
        if (ev[i].kind == E_OFF && ev[i].trk == on->trk && ev[i].tag == on->tag)
            return &ev[i];
    return 0;
}
static int put(uint32_t time, int trk, int key, int len) { return tape_insert(&P.tape, time, trk, key, 100, (uint32_t)len, 0); }
static int sorted(void)
{
    for (int i = 1; i < P.tape.n; i++)
        if (tev_time(&P.tape.ev[i - 1]) > tev_time(&P.tape.ev[i]))
            return 0;
    return 1;
}

/* ----------------------------------------------------------- the data --- */
static void t_insert(void)
{
    cur = "insert";
    reset();
    CHECK(put(500, 0, 60, 10) == 0);
    CHECK(put(100, 1, 61, 10) == 0);
    CHECK(put(500, 2, 62, 10) == 2);              /* after the one at the same time */
    CHECK(put(300, 0, 63, 10) == 1);
    CHECK(P.tape.n == 4 && sorted());
    CHECK(P.tape.ev[3].key == 62 && tev_trk(&P.tape.ev[3]) == 2);
    CHECK(tape_lower(&P.tape, 300) == 1 && tape_lower(&P.tape, 301) == 2 && tape_lower(&P.tape, 9999) == 4);
    CHECK(put(TAPE_END, 0, 60, 1) < 0);           /* past the end */
    CHECK(put(TAPE_END - 5, 0, 60, 100) >= 0 && P.tape.ev[P.tape.n - 1].len == 5);   /* cut at the end */
    for (int i = P.tape.n; i < TAPE_NEV; i++)
        put((uint32_t)i, 3, 40, 1);
    CHECK(P.tape.n == TAPE_NEV && put(7, 0, 60, 1) < 0);   /* full */
    CHECK(sorted());
    printf("ok %s\n", cur);
}

static void t_erase(void)
{
    cur = "erase";
    reset();
    put(TAPE_TPB - 10, 0, 60, 30);                   /* runs into bar 1 */
    put(TAPE_TPB, 0, 61, 10);                        /* bar 1 */
    put(TAPE_TPB + 5, 1, 62, 10);                    /* bar 1, another track */
    put(2 * TAPE_TPB - 1, 0, 63, 500);               /* bar 1's end, long */
    put(2 * TAPE_TPB, 0, 64, 10);                    /* bar 2 */
    CHECK(tape_erase(&P.tape, 0, 1, 2) == 2);
    CHECK(P.tape.n == 3);
    CHECK(P.tape.ev[0].key == 60 && P.tape.ev[0].len == 10);   /* cut at bar 1 */
    CHECK(P.tape.ev[1].key == 62 && P.tape.ev[2].key == 64);
    CHECK(tape_bar_has(&P.tape, 1, 1) && !tape_bar_has(&P.tape, 0, 1) && tape_bar_has(&P.tape, 0, 0));
    CHECK(tape_last_bar(&P.tape) == 3);
    printf("ok %s\n", cur);
}

static void t_lift_drop(void)
{
    cur = "lift-drop";
    reset();
    put(0, 0, 50, 10);
    put(TAPE_TPB + 24, 0, 60, 48);
    put(TAPE_TPB + 100, 0, 62, 1000);                /* runs past bar 3 */
    put(TAPE_TPB + 30, 1, 70, 10);                   /* another track: stays */
    put(3 * TAPE_TPB, 0, 64, 10);
    CHECK(tape_lift(&P.tape, 0, 1, 3, &C) == 2);
    CHECK(C.n == 2 && C.bars == 2);
    CHECK(tev_time(&C.ev[0]) == 24 && C.ev[0].key == 60 && C.ev[0].len == 48);
    CHECK(tev_time(&C.ev[1]) == 100 && C.ev[1].len == 2 * TAPE_TPB - 100);   /* cut at the piece's end */
    CHECK(P.tape.n == 3 && tape_track_events(&P.tape, 0) == 2 && tape_track_events(&P.tape, 1) == 1);
    /* dropped onto track 2 at bar 4, twice (the clipboard stays) */
    CHECK(tape_drop(&P.tape, 2, 4, &C, -1) == 2);
    CHECK(tape_drop(&P.tape, 2, 6, &C, -1) == 2);
    CHECK(P.tape.n == 7 && sorted());
    CHECK(tape_bar_has(&P.tape, 2, 4) && tape_bar_has(&P.tape, 2, 6) && !tape_bar_has(&P.tape, 2, 5));
    {
        uint32_t k = tape_lower(&P.tape, 4 * TAPE_TPB);
        CHECK(tev_time(&P.tape.ev[k]) == 4 * TAPE_TPB + 24 && tev_trk(&P.tape.ev[k]) == 2);
    }
    /* a drop overwrites: track 0 at bar 3 loses its bar-3 note, gets the clipboard's */
    CHECK(tape_drop(&P.tape, 0, 3, &C, -1) == 2);
    CHECK(!tape_bar_has(&P.tape, 0, 1));
    {
        uint32_t k = tape_lower(&P.tape, 3 * TAPE_TPB);
        CHECK(tev_time(&P.tape.ev[k]) == 3 * TAPE_TPB + 24 && P.tape.ev[k].key == 60);
    }
    CHECK(tape_track_events(&P.tape, 0) == 3 && sorted());
    /* the end of the tape: a drop near it keeps what lands */
    CHECK(tape_drop(&P.tape, 3, TAPE_BARS - 1, &C, -1) == 2);
    CHECK(tape_drop(&P.tape, 3, TAPE_BARS, &C, -1) == 0);
    /* too much to lift: nothing done */
    reset();
    for (int i = 0; i < TAPE_CLIP + 1; i++)
        put((uint32_t)i / 4u, 0, 60, 1);
    CHECK(tape_lift(&P.tape, 0, 0, 1, &C) == -1 && P.tape.n == TAPE_CLIP + 1);
    printf("ok %s\n", cur);
}

static void t_drop_full(void)
{
    cur = "drop-full";
    reset();
    put(0, 0, 60, 1);
    put(5, 0, 61, 1);
    tape_lift(&P.tape, 0, 0, 1, &C);
    for (int i = 0; i < TAPE_NEV - 1; i++)
        put(TAPE_TPB + (uint32_t)i, 1, 40, 1);
    CHECK(tape_drop(&P.tape, 0, 0, &C, -1) == -1 && P.tape.n == TAPE_NEV - 1);   /* no room: nothing done */
    CHECK(tape_drop(&P.tape, 1, 1, &C, -1) == 2);        /* over track 1's bar 1: room made */
    CHECK(sorted());
    printf("ok %s\n", cur);
}

static void t_pieces(void)
{
    int a, b;
    cur = "pieces";
    reset();
    put(0, 0, 60, 10);
    put(9 * TAPE_TPB, 0, 60, TAPE_TPB);             /* the track's last note ends with bar 9 */
    tape_piece(&P.tape, 0, 3, &a, &b);
    CHECK(a == 0 && b == 10);                        /* no cuts: the whole track */
    tape_cut_set(&P.tape, 0, 2, 1);
    tape_cut_set(&P.tape, 0, 6, 1);
    tape_piece(&P.tape, 0, 3, &a, &b);
    CHECK(a == 2 && b == 6);
    tape_piece(&P.tape, 0, 1, &a, &b);
    CHECK(a == 0 && b == 2);
    tape_piece(&P.tape, 0, 6, &a, &b);
    CHECK(a == 6 && b == 10);
    tape_piece(&P.tape, 0, 20, &a, &b);              /* past the last note: a bar */
    CHECK(a == 6 && b == 21);
    tape_piece(&P.tape, 1, 4, &a, &b);              /* an empty track's piece: the bar */
    CHECK(a == 0 && b == 5);
    CHECK(tape_cut_near(&P.tape, 0, 5, 1) == 6 && tape_cut_near(&P.tape, 0, 4, 1) == -1);
    tape_cut_set(&P.tape, 0, 6, 0);                  /* joined */
    tape_piece(&P.tape, 0, 3, &a, &b);
    CHECK(a == 2 && b == 10);
    tape_cut_set(&P.tape, 0, 0, 1);                  /* (no cut at the start) */
    CHECK(!tape_cut_has(&P.tape, 0, 0));
    printf("ok %s\n", cur);
}

static void t_take(void)
{
    cur = "take";
    reset();
    put(0, 0, 60, 10);
    tape_insert(&P.tape, 10, 0, 61, 90, 10, TEV_TAKE);
    tape_insert(&P.tape, 20, 1, 62, 90, 10, TEV_TAKE);
    CHECK(tape_take_count(&P.tape) == 2);
    CHECK(tape_take_undo(&P.tape) == 2 && P.tape.n == 1 && P.tape.ev[0].key == 60);
    tape_insert(&P.tape, 10, 0, 61, 90, 10, TEV_TAKE);
    tape_take_forget(&P.tape);
    CHECK(tape_take_count(&P.tape) == 0 && tape_take_undo(&P.tape) == 0 && P.tape.n == 2);
    printf("ok %s\n", cur);
}

static void t_check(void)
{
    cur = "check";
    reset();
    P.tape.n = 3;
    P.tape.ev[0].w = tev_w(300, 0); P.tape.ev[0].len = 5; P.tape.ev[0].key = 60; P.tape.ev[0].vel = 100;
    P.tape.ev[1].w = tev_w(100, 1); P.tape.ev[1].len = 5; P.tape.ev[1].key = 61; P.tape.ev[1].vel = 200;
    P.tape.ev[2].w = tev_w(50, 1); P.tape.ev[2].len = 0; P.tape.ev[2].key = 61; P.tape.ev[2].vel = 1;   /* no length */
    P.tape.loop_in = 9; P.tape.loop_out = 3; P.tape.head = 9999;
    tape_check(&P.tape);
    CHECK(P.tape.n == 2 && sorted() && P.tape.ev[0].vel == 127);
    CHECK(P.tape.loop_out > P.tape.loop_in && P.tape.head == 0);
    printf("ok %s\n", cur);
}

/* ------------------------------------------------------- the sequencer --- */
static void t_play(void)
{
    ev_t *a, *b;
    cur = "play";
    reset();
    put(0, 0, 60, 48);                               /* bar 1's downbeat, two sixteenths */
    put(30, 0, 62, 24);                              /* a sixteenth and six ticks in */
    put(TAPE_TPB, 1, 64, 24);                        /* bar 2, track 2 */
    start();
    run(2 * BAR);
    a = nth(E_ON, 0, 0);
    CHECK(a && a->t == 0 && a->a == 60 && a->b == 100);
    CHECK(off_of(a) && near(off_of(a)->t, 2 * L16, TICK));
    b = nth(E_ON, 0, 1);
    CHECK(b && b->a == 62 && near(b->t, L16 + 6 * 5512u / 24u, 3));
    CHECK(nth(E_ON, 1, 0) && near(nth(E_ON, 1, 0)->t, BAR, 2) && nth(E_ON, 1, 0)->a == 64);
    CHECK(count(E_ON, -1) == 3 && count(E_OFF, -1) == 3);
    /* a mute keeps a track quiet */
    reset();
    put(0, 0, 60, 24);
    put(0, 1, 62, 24);
    S.mute = 1;
    start();
    run(BAR);
    CHECK(count(E_ON, 0) == 0 && count(E_ON, 1) == 1);
    printf("ok %s\n", cur);
}

static void t_head_stop(void)
{
    cur = "head-stop";
    reset();
    put(0, 0, 60, 24);
    put(2 * TAPE_TPB, 0, 62, 2000);                  /* long: the stop lets it go */
    P.tape.head = 2;
    start();
    run(L16 - 100);
    CHECK(count(E_ON, 0) == 1 && nth(E_ON, 0, 0)->a == 62 && nth(E_ON, 0, 0)->t == 0);
    if (seq_tape_now(&S) != 2 * TAPE_TPB + 23)
        printf("  now %u six %u sub %u age %u\n", seq_tape_now(&S), RT.six, RT.sub, RT.to_next);
    CHECK(seq_tape_now(&S) == 2 * TAPE_TPB + 23);
    stop();
    CHECK(count(E_OFF, 0) == 1);
    CHECK(seq_tape_now(&S) == 2 * TAPE_TPB);         /* stopped: the head */
    /* the tape's end stops the transport */
    reset();
    P.tape.head = TAPE_BARS - 1;
    start();
    run(BAR + 2 * L16);
    CHECK(!S.playing);
    printf("ok %s\n", cur);
}

static void t_loop(void)
{
    cur = "loop";
    reset();
    put(0, 0, 60, 24);
    put(TAPE_TPB, 0, 62, 24);
    put(2 * TAPE_TPB, 0, 64, 24);                    /* outside the loop */
    put(TAPE_TPB + 15 * TAPE_TPS, 0, 66, 200);       /* across the loop's end: cut there */
    P.tape.loop_on = 1;
    P.tape.loop_in = 0;
    P.tape.loop_out = 2;
    start();
    run(4 * BAR + L16);
    CHECK(count(E_ON, 0) == 7);                      /* 60 62 66 twice, then 60 */
    for (int i = 0; i < nev; i++)
        CHECK(!(ev[i].kind == E_ON && ev[i].a == 64));
    CHECK(near(nth(E_ON, 0, 3)->t, 2 * BAR, 3) && nth(E_ON, 0, 3)->a == 60);
    CHECK(off_of(nth(E_ON, 0, 2)) && near(off_of(nth(E_ON, 0, 2))->t, 2 * BAR, 3));   /* 66 cut at the loop's end */
    CHECK(RT.wrapped >= 2);
    /* the head after the loop's end: no loop */
    reset();
    put(0, 0, 60, 24);
    put(3 * TAPE_TPB, 0, 64, 24);
    P.tape.loop_on = 1;
    P.tape.loop_out = 2;
    P.tape.head = 3;
    start();
    run(2 * BAR);
    CHECK(count(E_ON, 0) == 1 && nth(E_ON, 0, 0)->a == 64);
    printf("ok %s\n", cur);
}

static void t_jump(void)
{
    cur = "jump";
    reset();
    put(5 * TAPE_TPB, 0, 70, 24);
    put(TAPE_TPB, 0, 61, 24);
    start();
    run(4 * L16);
    seq_tape_jump(&S, 5);                            /* while playing: at the next bar line, not now */
    run(L16);
    CHECK(count(E_ON, 0) == 0);
    run(BAR);
    CHECK(count(E_ON, 0) == 1 && nth(E_ON, 0, 0)->a == 70 && near(nth(E_ON, 0, 0)->t, BAR, 3));
    printf("ok %s\n", cur);
}

static void key(int trk, int note, int on, int vel)
{
    seq_key(&S, trk, note, on, vel);
}

static void t_record(void)
{
    ev_t *a;
    cur = "record";
    reset();
    S.rec_target = 0;
    seq_rec(&S, 1);
    start();
    run(L16 + 5 * TICK + TICK / 2);                  /* a sixteenth and five ticks in */
    key(0, 60, 1, 90);
    run(2 * L16);
    key(0, 60, 0, 0);
    run(L16);
    key(1, 64, 1, 90);                               /* another track: played, not recorded */
    run(L16);
    key(1, 64, 0, 0);
    run(L16);
    CHECK(seq_tape_drain(&S) == 1);
    CHECK(P.tape.n == 1 && tev_trk(&P.tape.ev[0]) == 0 && P.tape.ev[0].key == 60 && P.tape.ev[0].vel == 90);
    CHECK(near(tev_time(&P.tape.ev[0]), 24 + 5, 1) && near(P.tape.ev[0].len, 48, 1));
    CHECK(P.tape.ev[0].w & TEV_TAKE);
    CHECK(count(E_ON, 0) == 1 && count(E_ON, 1) == 1);   /* each key sounded once (as played) */
    stop();
    nev = 0;
    now = 0;
    seq_rec(&S, 0);
    start();                                         /* played back: as recorded */
    run(BAR);
    a = nth(E_ON, 0, 0);
    CHECK(a && a->a == 60 && a->b == 90 && near(a->t, (24 + 5) * 5512u / 24u, TICK + 2));
    CHECK(off_of(a) && near(off_of(a)->t - a->t, 2 * L16, TICK + 2));
    /* a key held when the recording stops ends there */
    reset();
    S.rec_target = 2;
    seq_rec(&S, 1);
    start();
    key(2, 50, 1, 100);
    run(4 * L16);
    seq_rec(&S, 0);
    run(L16);
    key(2, 50, 0, 0);
    run(L16);
    CHECK(seq_tape_drain(&S) == 1 && tev_trk(&P.tape.ev[0]) == 2 && near(P.tape.ev[0].len, 4 * 24, 2));
    /* a key held at the stop: closed there */
    reset();
    S.rec_target = 0;
    seq_rec(&S, 1);
    start();
    run(L16);
    key(0, 50, 1, 100);
    run(2 * L16);
    stop();
    CHECK(seq_tape_drain(&S) == 1 && near(P.tape.ev[0].len, 2 * 24, 2));
    printf("ok %s\n", cur);
}

static void t_overdub_loop(void)
{
    cur = "overdub-loop";
    reset();
    put(0, 0, 48, 24);
    P.tape.loop_on = 1;
    P.tape.loop_out = 1;
    S.rec_target = 0;
    seq_rec(&S, 1);
    start();
    run(8 * L16);
    key(0, 60, 1, 100);                              /* bar's middle */
    run(L16);
    key(0, 60, 0, 0);
    run(2 * L16);
    CHECK(seq_tape_drain(&S) == 1);                  /* on the tape, mid-pass */
    run(14 * L16);                                   /* the next pass plays both */
    CHECK(count(E_ON, 0) == 4);                      /* 48, 60 (the key), 48, 60 (the tape) */
    CHECK(nth(E_ON, 0, 3)->a == 60 && near(nth(E_ON, 0, 3)->t, BAR + 8 * L16, TICK + 3));
    /* a key held over the loop's end: its note closes at the end and opens again at the start */
    key(0, 67, 1, 100);
    run(BAR);
    key(0, 67, 0, 0);
    run(L16);
    CHECK(seq_tape_drain(&S) == 2);
    printf("ok %s\n", cur);
}

static void t_count_in(void)
{
    cur = "count-in";
    reset();
    put(0, 0, 60, 24);
    S.count_in = 1;
    S.metronome = 1;
    seq_rec(&S, 1);
    start();
    run(BAR - 2 * L16);
    CHECK(count(E_ON, 0) == 0);                      /* the count-in bar: the tape waits */
    run(3 * L16);
    CHECK(count(E_ON, 0) == 1 && near(nth(E_ON, 0, 0)->t, BAR, 3));
    printf("ok %s\n", cur);
}

static void t_kit(void)
{
    cur = "kit";
    reset();
    par[1][TP_ENGINE] = EG_DRUMLINE;
    put(0, 1, 1, 12);                                /* a kick */
    put(48, 1, 3, 12);                               /* a hat */
    start();
    run(4 * L16);
    CHECK(count(E_DRUM, 1) == 2 && nth(E_DRUM, 1, 0)->a == 0 && nth(E_DRUM, 1, 1)->a == 2);
    CHECK(count(E_DOFF, 1) == 2);
    printf("ok %s\n", cur);
}

static void t_edit_playing(void)
{
    cur = "edit-playing";
    reset();
    put(0, 0, 60, 24);
    put(TAPE_TPB, 0, 62, 24);
    put(2 * TAPE_TPB, 0, 64, 24);
    P.tape.loop_on = 1;
    P.tape.loop_out = 3;
    start();
    run(L16);
    tape_lift(&P.tape, 0, 1, 2, &C);                 /* bar 2 lifted while bar 1 plays */
    seq_tape_edited(&S);
    run(3 * BAR);
    CHECK(count(E_ON, 0) == 3);                      /* 60 64, 60 (62 gone) */
    for (int i = 0; i < nev; i++)
        CHECK(!(ev[i].kind == E_ON && ev[i].a == 62));
    printf("ok %s\n", cur);
}

/* an empty bar inserted on every track: what is at or after it a bar later, a note over the line keeps its length,
 * the cuts move (one at the bar itself stays too), the last bar's notes fall off the end, the memo follows */
static void t_insert_bar(void)
{
    const uint32_t B = TAPE_TPB;
    cur = "insert_bar";
    reset();
    put(0, 0, 60, 24);
    put(2 * B - 48, 1, 62, 96);                       /* runs over the line at bar 2 */
    put(2 * B, 2, 64, 24);
    put(5 * B + 10, 3, 65, 24);
    put(TAPE_END - B + 5, 0, 70, 24);                 /* the last bar */
    tape_cut_set(&P.tape, 0, 2, 1);
    tape_cut_set(&P.tape, 1, 4, 1);
    P.tape.memo = 4;                                  /* bar 3 */
    CHECK(tape_insert_bar(&P.tape, 2) == 1);
    CHECK(P.tape.n == 4 && sorted());
    CHECK(tev_time(&P.tape.ev[0]) == 0);
    CHECK(tev_time(&P.tape.ev[1]) == 2 * B - 48 && P.tape.ev[1].len == 96);
    CHECK(tev_time(&P.tape.ev[2]) == 3 * B && tev_trk(&P.tape.ev[2]) == 2);
    CHECK(tev_time(&P.tape.ev[3]) == 6 * B + 10 && tev_trk(&P.tape.ev[3]) == 3);
    CHECK(tape_cut_has(&P.tape, 0, 2) && tape_cut_has(&P.tape, 0, 3));
    CHECK(!tape_cut_has(&P.tape, 1, 4) && tape_cut_has(&P.tape, 1, 5));
    CHECK(P.tape.memo == 5);
    CHECK(tape_insert_bar(&P.tape, 0) == 0 && tev_time(&P.tape.ev[0]) == B);
    printf("ok %s\n", cur);
}

/* the four tracks at once: their common piece, lifted together and dropped back each onto its own track */
static void t_all_tracks(void)
{
    const uint32_t B = TAPE_TPB;
    int a, b;
    cur = "all_tracks";
    reset();
    for (int k = 0; k < TAPE_TRK; k++) {
        put(0 * B + 10, k, 60 + k, 24);
        put(2 * B + 10, k, 70 + k, 24);
    }
    tape_cut_set(&P.tape, 0, 2, 1);
    tape_cut_set(&P.tape, 2, 3, 1);
    tape_piece_all(&P.tape, 2, &a, &b);
    CHECK(a == 2 && b == 3);
    tape_piece_all(&P.tape, 0, &a, &b);
    CHECK(a == 0 && b == 2);
    CHECK(tape_lift_all(&P.tape, 2, 3, &C) == TAPE_TRK && C.all && C.bars == 1);
    CHECK(P.tape.n == TAPE_TRK);
    CHECK(tape_drop(&P.tape, 0, 5, &C, -1) == TAPE_TRK && P.tape.n == 2 * TAPE_TRK && sorted());
    for (int k = 0; k < TAPE_TRK; k++)
        CHECK(tape_bar_has(&P.tape, k, 5) && !tape_bar_has(&P.tape, k, 2));
    for (int i = 0; i < P.tape.n; i++)
        if (tev_time(&P.tape.ev[i]) >= 5 * B)
            CHECK(P.tape.ev[i].key == 70 + tev_trk(&P.tape.ev[i]));
    /* one track's clipboard drops onto the track asked */
    CHECK(tape_lift(&P.tape, 1, 5, 6, &C) == 1 && !C.all);
    CHECK(tape_drop(&P.tape, 3, 8, &C, -1) == 1 && tape_bar_has(&P.tape, 3, 8) && !tape_bar_has(&P.tape, 1, 8));
    /* the cuts around a bar line, however far */
    reset();
    tape_cut_set(&P.tape, 0, 3, 1);
    tape_cut_set(&P.tape, 0, 200, 1);
    CHECK(tape_cut_after(&P.tape, 0, 3) == 200 && tape_cut_before(&P.tape, 0, 200) == 3);
    CHECK(tape_cut_before(&P.tape, 0, 3) == -1 && tape_cut_after(&P.tape, 0, 200) == -1);
    printf("ok %s\n", cur);
}

/* knob moves (TEV_CC) on the tape: kept by the edits (a lift, a drop, an inserted bar) as they are, never a note; played
 * as the engine's lock (the parameter held there), let go at the stop; recorded while a take runs, over the old ones
 * on its path since its last move */
static void t_knobs(void)
{
    const uint32_t B = TAPE_TPB;
    cur = "knobs";
    reset();
    put(0, 0, 60, 24);
    CHECK(tape_insert(&P.tape, B / 2, 0, 0, 40, TP_CUT, TEV_CC) >= 0);
    CHECK(tape_insert(&P.tape, B, 0, 0, 90, 300, TEV_CC) >= 0);   /* (a kit key's parameter: past 255) */
    CHECK(tape_insert(&P.tape, B, 0, 0, 255, TP_CUT, TEV_CC) >= 0 && P.tape.ev[P.tape.n - 1].vel <= TEV_CC_MAX);
    P.tape.n--;
    CHECK(tape_track_ccs(&P.tape, 0) == 2 && tape_track_events(&P.tape, 0) == 3);
    CHECK(!tape_bar_has(&P.tape, 0, 1));                          /* (a move is no note) */
    tape_check(&P.tape);
    CHECK(P.tape.n == 3 && tape_track_ccs(&P.tape, 0) == 2);
    CHECK(tape_lift(&P.tape, 0, 0, 2, &C) == 3 && tape_drop(&P.tape, 1, 4, &C, -1) == 3);
    CHECK(tape_track_ccs(&P.tape, 1) == 2);
    for (int i = 0; i < P.tape.n; i++)
        if (tev_cc(&P.tape.ev[i]))
            CHECK(P.tape.ev[i].len == TP_CUT || P.tape.ev[i].len == 300);
    tape_insert_bar(&P.tape, 0);
    CHECK(tape_track_ccs(&P.tape, 1) == 2);
    for (int i = 0; i < P.tape.n; i++)
        if (tev_cc(&P.tape.ev[i]) && P.tape.ev[i].len == 300)
            CHECK(tev_time(&P.tape.ev[i]) == 6 * B);
    CHECK(tape_cc_clear(&P.tape, 1, TP_CUT, 0, TAPE_END) == 1 && tape_track_ccs(&P.tape, 1) == 1);
    /* played: the lock at its tick, let go at the stop */
    reset();
    put(0, 0, 60, 24);
    tape_insert(&P.tape, B / 2, 0, 0, 40, TP_CUT, TEV_CC);
    start();
    run(BAR);
    CHECK(count(E_ON, 0) == 1);
    {
        ev_t *l = nth(E_LOCK, 0, 0);
        CHECK(l && l->a == TP_CUT && l->b == 40 && near(l->t, BAR / 2, TICK * 2));
    }
    stop();
    {
        ev_t *l = nth(E_LOCK, 0, 1);
        CHECK(l && l->a == TP_CUT && l->b == LOCK_NONE);
    }
    /* recorded: a take's moves onto the tape (the old ones on its path go), its knob not held by the old ones */
    reset();
    tape_insert(&P.tape, B / 4, 0, 0, 10, TP_CUT, TEV_CC);
    tape_insert(&P.tape, B / 2, 0, 0, 20, TP_CUT, TEV_CC);
    tape_insert(&P.tape, 3 * B / 2, 0, 0, 30, TP_CUT, TEV_CC);
    S.rec_target = 0;
    seq_tape_take(&S);
    seq_rec(&S, 1);
    start();
    run(BAR / 8);
    seq_rec_knob(&S, 0, TP_CUT, 70);                 /* at ~1/8 */
    run(BAR / 2);
    seq_rec_knob(&S, 0, TP_CUT, 80);                 /* at ~5/8: the old ones at 1/4 and 1/2 on the take's path: gone */
    run(BAR);
    seq_rec(&S, 0);
    stop();
    CHECK(tape_track_ccs(&P.tape, 0) == 3);          /* 1/8 and 5/8 (new), 3/2 (old, past the take's last move) */
    for (int i = 0; i < P.tape.n; i++)
        CHECK(!(tev_cc(&P.tape.ev[i]) && (P.tape.ev[i].vel == 10 || P.tape.ev[i].vel == 20)));
    for (int i = 0; i < nev; i++)                    /* (the take's knob: the old moves did not hold it) */
        CHECK(!(ev[i].kind == E_LOCK && ev[i].b != LOCK_NONE && ev[i].t > BAR / 8 + TICK * 4));
    CHECK(tape_take_undo(&P.tape) == 2 && tape_track_ccs(&P.tape, 0) == 1);
    printf("ok %s\n", cur);
}

int main(void)
{
    t_insert();
    t_erase();
    t_lift_drop();
    t_drop_full();
    t_pieces();
    t_insert_bar();
    t_all_tracks();
    t_take();
    t_check();
    t_play();
    t_head_stop();
    t_loop();
    t_jump();
    t_record();
    t_overdub_loop();
    t_count_in();
    t_kit();
    t_edit_playing();
    t_knobs();
    printf("all tape tests passed\n");
    return 0;
}
