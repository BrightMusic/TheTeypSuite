/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite sequencer; see seq.h for the model.
 *
 * Time. Every timer is a count of samples left in Q8 (a 24.8 fixed point: the fraction keeps the
 * tempo exact across steps, X0X's trick), counted down by seq_advance and due when under SEQ_DUE. NEVER
 * means no event. The sixteenth timer is the master: it drives the metronome, the count-in, the bar
 * (scene cues, the song) and the punch fills; the tracks run their own step timers from the same
 * tempo, so they stay in phase with it. A track's step fires on its grid plus an offset (the groove
 * and the step's nudge); the offset is folded into the time to the next step, as X0X folds swing,
 * so no event needs a look-ahead.
 *
 * Keys. The main loop's keys (seq_key and friends, the punch keys too) go into a small ring and are
 * played inside the interrupt at the next seq_advance, so the players, the brain, the punch state
 * and the recording all run in one context and the sink is only ever called from the interrupt.
 *
 * Components. A step's two components both run; the three skips gate the trigger, the step's locks or
 * the step's other component by the pass count. The step's condition (a chance, A:B) and its skip trigger
 * decide whether the step happens at all, its jump included; a jump back or stay starts a new pass. The components in force on a step are resolved once
 * when the step is reached (tr->act) and reused by its pulse repeats and ratchets.
 *
 * Locks. A lane's value at a step is sent before the step's notes; it lasts until the next step that plays
 * without a lock of its own on the lane, which gets the knob back (LOCK_NONE): a lock is its step's (and the
 * empty steps' after it). With shape > 0 the lane is a line instead: the value holds until the lane's next
 * locked step and moves toward it across the gap, flat for (100 - shape) % of the gap, then a straight line
 * (a pattern start does not restore the knob then). The knob gets its lane back too when the track leaves the
 * pattern, and when the transport stops.
 *
 * Grooves. The project's type (seq.groove_type) picks a timing table (ticks a sixteenth) and a
 * velocity table over the bar's sixteenths; a pattern's signed amount scales them (a negative amount
 * mirrors the timing: early instead of late, narrow instead of wide). The random types roll each hit
 * within their table's range.
 *
 * Throws (punch-in FX) that change the sequence run here (mute, stutter, repeat, echo, the fills, octave,
 * chop and ring); the engine gets the union of held and sequenced FX through the sink (and seq_punch_mask per
 * track) and does the rest (wobble, pan). */
#include "seq.h"

#define NEVER 0xFFFFFFFFu
/* due: an event fires when its timer is under SEQ_DUE, so the events of the next few samples fire together at the
 * first one's sample, up to SEQ_NEAR samples early (a timer's successor still counts from its exact time: the carry is
 * the whole remainder). One stretch for them all, not one each (the steps, the sixteenth and a note's off often fall a
 * sample or two apart: each stretch costs the render ~6 % of a block on the FM-1) */
#ifndef SEQ_NEAR
#define SEQ_NEAR 8u
#endif
#define SEQ_DUE (SEQ_NEAR << 8)
#define TAG_KEY 0x100u                /* live keys: TAG_KEY | note */
#define TAG_ARP 0x200u
#define TAG_PLAYER 0x300u             /* maestro / hold: TAG_PLAYER | note */
#define SEQ_TAPE 1                    /* the tape plays the tracks, always (the the original firmware patterns: gone) */
#define TAG_FILL 0x400u               /* punch fills: TAG_FILL | note */
#define TAG_STEP (1u << 16)            /* steps: TAG_STEP | step * 16 + note index + ratchet * 1024 */
#define FILL_VEL 100
#define RAMP_MAX 8                    /* lock lanes ramping at once, per track */
#define ECHO_DECAY 179                /* the echo loop's velocity each pass, Q8 (x 0.7) */

/* a track scale in half sixteenths: TS_HALF .. TS_16 */
static const uint8_t TS_HALVES[NTS] = {1, 2, 4, 6, 8, 10, 12, 16, 32};
static const uint8_t GM_DRUM[NDRUM] = {36, 38, 42, 46, 39, 45, 50, 63, 70, 67, 75};
#define GROOVE_RND_T ((1u << GR_DRUNK) | (1u << GR_JITTER) | (1u << GR_SWAY))
#define GROOVE_RND_V ((1u << GR_LILT) | (1u << GR_DRUNK) | (1u << GR_JITTER) | (1u << GR_PUSHPULL) | (1u << GR_SWAY))
static const int8_t SIN32[32] = {0, 25, 49, 71, 90, 106, 117, 125, 127, 125, 117, 106, 90, 71, 49, 25,
                                 0, -25, -49, -71, -90, -106, -117, -125, -127, -125, -117, -106, -90, -71, -49, -25};
/* the arp's speeds: the period in sixteenths as NUM / DEN */
static const uint8_t ARP_NUM[9] = {4, 8, 2, 4, 1, 2, 1, 1, 1}, ARP_DEN[9] = {1, 3, 1, 3, 1, 3, 2, 3, 4};

const char *const PUNCH_NAME[NPUNCH] = {"mute", "stutter", "repeat", "echo", "build", "floor", "jumble",
                                        "warble", "pan", "octave", "chop", "ring"};
/* an octave's keys in chromatic order (F F# G G# A A# B C C# D D# E) to their effect */
static const uint8_t KEY2PX[12] = {PX_MUTE, PX_WARBLE, PX_STUTTER, PX_PAN, PX_REPEAT, PX_OCTAVE, PX_ECHO,
                                   PX_BUILD, PX_CHOP, PX_FLOOR, PX_RING, PX_JUMBLE};
const char *const BS_NAME[NBS] = {"major", "minor", "dorian", "mixolyd", "lydian", "phrygian", "harm min",
                                  "penta", "penta min", "chrom"};
const uint16_t BRAIN_SCALE[NBS] = {
    0x0AB5, /* major      C D E F G A B  */
    0x05AD, /* minor      C D Eb F G Ab Bb */
    0x06AD, /* dorian     C D Eb F G A Bb */
    0x06B5, /* mixolydian C D E F G A Bb */
    0x0AD5, /* lydian     C D E F# G A B */
    0x05AB, /* phrygian   C Db Eb F G Ab Bb */
    0x09AD, /* harm minor C D Eb F G Ab B */
    0x0295, /* penta      C D E G A */
    0x04A9, /* penta min  C Eb F G Bb */
    0x0FFF, /* chromatic */
};

int punch_of_key(int key)
{
    if (key < 0 || key >= 24)
        return -1;
    return KEY2PX[key % 12] + (key >= 12 ? PX_MEL : 0);
}

int punch_key_of(int fx)
{
    int k;
    if (!PX_VALID(fx))
        return -1;
    for (k = 0; k < 12; k++)
        if (KEY2PX[k] == (fx & 15))
            return k + (fx >= PX_MEL ? 12 : 0);
    return -1;
}

/* ------------------------------------------------------------- scales --- */
static int mask_len(uint16_t m)
{
    int n = 0;
    while (m) {
        n += m & 1u;
        m >>= 1;
    }
    return n;
}

static int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/* the note's degree (octave * scale length + index) from the key's tonic, snapping a note outside the
 * scale to the nearest scale note (ties go down) */
static int note_to_deg(int note, int key, uint16_t mask)
{
    int pc = ((note - key) % 12 + 12) % 12, d, idx = 0, i, oct;
    if (!(mask >> pc & 1u)) {
        for (d = 1; d < 12; d++) {
            if (mask >> ((pc - d + 12) % 12) & 1u) {
                note -= d;
                break;
            }
            if (mask >> ((pc + d) % 12) & 1u) {
                note += d;
                break;
            }
        }
        pc = ((note - key) % 12 + 12) % 12;
    }
    for (i = 0; i < pc; i++)
        idx += mask >> i & 1u;
    oct = floor_div(note - key, 12);
    return oct * mask_len(mask) + idx;
}

static int deg_to_note(int deg, int key, uint16_t mask)
{
    int len = mask_len(mask), oct = floor_div(deg, len), idx = deg - oct * len, pc = 0, i;
    for (i = 0; i < 12; i++)
        if (mask >> i & 1u) {
            if (idx == 0) {
                pc = i;
                break;
            }
            idx--;
        }
    return key + oct * 12 + pc;
}

static int clamp_note(int n) { return n < 0 ? 0 : n > 127 ? 127 : n; }
static uint16_t scale_mask(int scale) { return BRAIN_SCALE[scale >= 0 && scale < NBS ? scale : BS_CHROMATIC]; }

int scale_step(int note, int key, int scale, int steps)
{
    uint16_t mask = scale_mask(scale);
    key = ((key % 12) + 12) % 12;
    return clamp_note(deg_to_note(note_to_deg(note, key, mask) + steps, key, mask));
}

int scale_snap(int note, int key, int scale) { return scale_step(note, key, scale, 0); }

int brain_shift(int note, int key, int scale, int degree, int mode)
{
    uint16_t mask;
    int d0;
    if (mode == 0 || degree == 0)
        return note;
    if (mode == 1)
        return scale_step(note, key, scale, degree);
    mask = scale_mask(scale);
    key = ((key % 12) + 12) % 12;
    d0 = note_to_deg(60 + key, key, mask);    /* transpose only: the degree's distance from the tonic, in semitones */
    return clamp_note(note + deg_to_note(d0 + degree, key, mask) - deg_to_note(d0, key, mask));
}

/* ------------------------------------------------------------ helpers --- */
static uint32_t rng_next(uint32_t *r)
{
    uint32_t x = *r ? *r : 1;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *r = x;
}

static void midi(const seq_sink_t *o, uint8_t st, uint8_t d1, uint8_t d2)
{
    if (o->midi)
        o->midi(o->ctx, st, d1, d2);
}

static tpat_t *tpat(const seq_t *s, int t) { return &s->P->pat[t][s->ppat[t] < NPATT ? s->ppat[t] : 0]; }
static int pat_len(const tpat_t *p) { return p->len < 1 ? 1 : p->len > NSTEP ? NSTEP : p->len; }
/* the pattern's loop (a crop of it: pat_loop): its steps, and the one after p (wrapping at the loop's end) */
static int loop_len(const tpat_t *p)
{
    int f, e;
    pat_loop(p, &f, &e);
    return e - f;
}
static int loop_from(const tpat_t *p)
{
    int f, e;
    pat_loop(p, &f, &e);
    return f;
}
static int is_drum(const seq_t *s, int t) { return t < NTRK_RUN && s->par[t][TP_ENGINE] == EG_DRUMLINE; }

/* a percussive track for the throws: the kit */
static int is_perc(const seq_t *s, int t) { return is_drum(s, t); }   /* (the slice engine gone, 2026-11-20) */
static int ts_halves(const tpat_t *p) { return TS_HALVES[p->scale < NTS ? p->scale : TS_1]; }

float seq_tempo(const seq_t *s) { return s->ext ? s->ext_bpm : s->bpm; }

/* samples per sixteenth, Q8 */
static uint32_t six_q8(const seq_t *s)
{
    float bpm = seq_tempo(s), q;
    if (bpm < 20.0f)
        bpm = 20.0f;
    if (bpm > 300.0f)
        bpm = 300.0f;
    q = (float)SEQ_FS * 60.0f / bpm / 4.0f;
    return (uint32_t)(q * 256.0f);
}

uint32_t seq_step_q8(const seq_t *s, int trk)
{
    int sc = trk >= 0 && trk < NSEQT_RUN ? tpat(s, trk)->scale : TS_1;
    if (sc >= NTS)
        sc = TS_1;
    return six_q8(s) / 2u * TS_HALVES[sc];
}


/* ----------------------------------------------------------- punch-in --- */
int punch_group_of(const seq_t *s, int trk) { return is_perc(s, trk) ? 0 : 1; }

/* a punch-in effect in force on track t: sequenced ones reach the whole group, held ones the group or
 * the track they are aimed at */
static int fx_on(const seq_t *s, int t, int px)   /* (the throws: gone; HOME's punch-in FX are the engine's) */
{
    (void)s, (void)t, (void)px;
    return 0;
}








/* ------------------------------------------------------------ MIDI notes --- */
/* a note on out on the track's channel, with MIDI OUT on (NOTES and the track's; a MIDI track's always: its notes
 * sound nowhere else), unless a key from MIDI in (or its player) is playing it: s->quiet */
static void midi_on(seq_t *s, int t, int note, int vel, const seq_sink_t *o)
{
    uint32_t *w, b = 1u << (note & 31);
    if (t >= NTRK_RUN || s->quiet ||
        !s->send_notes)                          /* (MIDI OUT: every tape, 2026-12-18; a track's own switch gone) */
        return;
    for (int i = 0; i < SEQ_PENDING; i++) {      /* the same note's off pending: it no longer ends the new one */
        seq_off_t *e = &s->t[t].off[i];
        if (e->used && e->kind == OFF_NOTE && e->note == note)
            e->note = 0;                         /* (its off still ends the voice; no MIDI off from it) */
    }
    w = &s->player[t].sent[note >> 5 & 3];
    if (*w & b)                                  /* still on out there (a key, a step, a ratchet): off first, so a
                                                  * receiver hears two notes and each on has its off */
        midi(o, (uint8_t)(0x80 | (t & 15)), (uint8_t)note, 0);
    *w |= b;
    midi(o, (uint8_t)(0x90 | (t & 15)), (uint8_t)note, (uint8_t)vel);
}

/* its off: if its on went out (whatever MIDI OUT says now: a receiver never keeps a note hanging) */
static void midi_off(seq_t *s, int t, int note, const seq_sink_t *o)
{
    uint32_t *w, b = 1u << (note & 31);
    if (t >= NTRK_RUN)
        return;
    w = &s->player[t].sent[note >> 5 & 3];
    if (*w & b) {
        *w &= ~b;
        midi(o, (uint8_t)(0x80 | (t & 15)), (uint8_t)note, 0);
    }
}

/* --------------------------------------------------------- note offs --- */
static void fire_off(seq_t *s, int t, seq_off_t *e, const seq_sink_t *o)
{
    e->used = 0;
    s->t[t].off_mask &= (uint16_t)~(1u << (e - s->t[t].off));
    switch (e->kind) {
    case OFF_PUNCH:
        s->punch_seq &= ~(1u << e->tag);
        break;
    case OFF_DRUM:
        if (o->drum_off)
            o->drum_off(o->ctx, t, (int)e->note - 1);
        if (e->note >= 1 && e->note <= NDRUM)   /* its MIDI note ends with it (midi_off: if it went out) */
            midi_off(s, t, GM_DRUM[e->note - 1], o);
        break;
    default:
        if (o->note_off)
            o->note_off(o->ctx, t, e->tag);
        if (e->note)
            midi_off(s, t, e->note, o);
        break;
    }
}

static void add_off(seq_t *s, int t, uint32_t tag, int kind, int note, uint32_t at_q8, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    seq_off_t *e = 0, *soon = 0;
    uint32_t m;
    for (m = tr->off_mask; m; m &= m - 1u) {   /* the pending ones (off_mask: their used flags) */
        seq_off_t *c = &tr->off[__builtin_ctz(m)];
        if (c->tag == tag && c->kind == kind) {   /* the same note again: its off moves */
            e = c;
            break;
        }
        if (!soon || c->off_at < soon->off_at)
            soon = c;
    }
    if (!e && (~(uint32_t)tr->off_mask & ((1u << SEQ_PENDING) - 1u)))   /* else the first free one */
        e = &tr->off[__builtin_ctz(~(uint32_t)tr->off_mask)];
    if (!e) {                         /* full: the soonest goes now */
        fire_off(s, t, soon, o);
        e = soon;
    }
    e->off_at = at_q8 < SEQ_DUE ? SEQ_DUE : at_q8;
    e->tag = tag;
    e->kind = (uint8_t)kind;
    e->note = (uint8_t)note;
    e->used = 1;
    tr->off_mask |= (uint16_t)(1u << (e - tr->off));
}

static void cancel_offs(seq_t *s, int t, const seq_sink_t *o)   /* everything pending goes off now */
{
    uint32_t m;
    while ((m = s->t[t].off_mask) != 0u)      /* (lowest first, as they were scanned) */
        fire_off(s, t, &s->t[t].off[__builtin_ctz(m)], o);
}

/* ----------------------------------------------------------- the brain --- */
static int brain_deg(const seq_t *s) { return (int8_t)s->brain_deg; }

static int low_note(const uint8_t *nt, int n)   /* the lowest of n notes (0s skipped), 0 none */
{
    int lo = 0;
    for (int i = 0; i < n; i++)
        if (nt[i] && (!lo || nt[i] < lo))
            lo = nt[i];
    return lo;
}
/* the track the conductor takes its chords from (FOLLOW), -1 none */
static int brain_src(const seq_t *s) { return s->brain_src >= 1 && s->brain_src <= NTRK_RUN ? s->brain_src - 1 : -1; }
/* a track follows: routed, and not the track the chords come from (it would move itself) */
static int brain_follows(const seq_t *s, int t) { return TEYP_LEGACY && t < NTRK_RUN && s->par[t][TP_BRAIN] && t != brain_src(s); }
/* (TEYP_LEGACY 0, pattern.h: the conductor does not run - no track follows it) */

/* ------------------------------------------------------- the chord --- */
static uint32_t chord_word(const uint8_t *nt, int n)   /* ascending, no duplicates, packed (a write's whole value) */
{
    uint8_t t[SN];
    int m = 0, k = 0;
    uint32_t w = 0;
    for (int i = 0; i < n && m < SN; i++)
        if (nt[i])
            t[m++] = nt[i];
    for (int i = 1; i < m; i++) {
        uint8_t v = t[i];
        int j = i;
        while (j > 0 && t[j - 1] > v)
            t[j] = t[j - 1], j--;
        t[j] = v;
    }
    for (int i = 0; i < m; i++)
        if (!k || t[i] != t[k - 1])
            t[k++] = t[i];
    for (int i = 0; i < k; i++)
        w |= (uint32_t)t[i] << (8 * i);
    return w;
}
/* the chord a single root sets: the root and its third and fifth in the conductor's scale (a diatonic triad) */
static void brain_chord_of_root(seq_t *s, int root)
{
    uint8_t t[3];
    if (root < 1 || root > 127) {
        s->brain_chord = 0;
        return;
    }
    t[0] = (uint8_t)root;
    t[1] = (uint8_t)scale_step(root, s->brain_key, s->brain_scale, 2);
    t[2] = (uint8_t)scale_step(root, s->brain_key, s->brain_scale, 4);
    s->brain_chord = chord_word(t, 3);
}
/* the chord the conductor's own state implies (a scene stores no chord): the triad on its degree */
static void brain_chord_from_deg(seq_t *s)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int key = s->brain_key % 12, base = note_to_deg(60 + key, key, mask);
    brain_chord_of_root(s, deg_to_note(base + brain_deg(s), key, mask));
}
/* the chord an event sets: 2..SN notes are the chord as played; one note is its diatonic triad */
static void brain_set_chord(seq_t *s, const uint8_t *nt, int n)
{
    int m = 0, root = 0;
    for (int i = 0; i < n && i < SN; i++)
        if (nt[i]) {
            if (!m)
                root = nt[i];
            m++;
        }
    if (!m)
        return;                          /* (a rest keeps the chord it heard: as the degree does) */
    if (m == 1)
        brain_chord_of_root(s, root);
    else
        s->brain_chord = chord_word(nt, n);
}


/* a routed track's note through the brain (steps and live keys alike) */
static int brain_note(const seq_t *s, int t, int note)   /* (the conductor: gone, a note is itself) */
{
    (void)s, (void)t;
    return note;
}


/* the degree a FOLLOW track's note sets: its place in the scale whatever its octave, the nearer way (in C major a
 * G is 4 down, an F 3 up), so a bass line moves the others as little as a chord would */
static void brain_set_near(seq_t *s, int root)
{
    uint16_t mask = scale_mask(s->brain_scale < NBS ? s->brain_scale : BS_MAJOR);
    int n = mask_len(mask), d = note_to_deg(root, s->brain_key, mask) - note_to_deg(60 + s->brain_key, s->brain_key, mask);
    if (n < 1)
        n = 7;
    d = ((d % n) + n) % n;
    if (d > n / 2)
        d -= n;
    s->brain_deg = (uint8_t)(int8_t)d;
}

/* the lowest SN keys of a held set (bit note), ascending: what a held chord plays */
static int held_notes(const uint32_t *phys, uint8_t *out)
{
    int n = 0;
    for (int w = 0; w < 4 && n < SN; w++)
        for (int i = 0; i < 32 && n < SN; i++)
            if (phys[w] >> i & 1u)
                out[n++] = (uint8_t)(w * 32 + i);
    return n;
}

static void brain_set_near_notes(seq_t *s, const uint8_t *nt, int n)
{
    int lo = low_note(nt, n);
    if (!lo)
        return;
    brain_set_near(s, lo);
    brain_set_chord(s, nt, n);
}

/* the BRAIN track's knobs: key / scale taken when they change (a scene may have set the sequencer's own); E1 the
 * FOLLOW track (0 off, 1..8: its notes set the chords), E4 the link track (0 off, 1..8) */
static void brain_follow_par(seq_t *s)
{
    const uint8_t *e = &s->par[AUX_BRAIN][TP_E1];
    uint16_t route = 0;
    int t;
    if (!TEYP_LEGACY) {                      /* (pattern.h: the conductor does not run) */
        s->brain_src = s->brain_link = 0;
        s->brain_route = 0;
        return;
    }
    s->brain_src = e[0] <= NTRK_RUN ? e[0] : 0;
    s->brain_link = e[3] <= NTRK_RUN ? e[3] : 0;
    if (e[1] != s->brain_seen[1])
        s->brain_key = (uint8_t)(e[1] % 12);
    if (e[2] != s->brain_seen[2])
        s->brain_scale = e[2] < NBS ? e[2] : BS_MAJOR;
    if (e[1] != s->brain_seen[1] || e[2] != s->brain_seen[2] || !s->brain_chord)
        brain_chord_from_deg(s);              /* a key or scale change moves the harmony with it */
    for (t = 0; t < 4; t++)
        s->brain_seen[t] = e[t];
    for (t = 0; t < NTRK_RUN; t++)
        if (brain_follows(s, t) && !is_drum(s, t))
            route |= (uint16_t)(1u << t);
    s->brain_route = route;
}


/* ------------------------------------------------------------- emitting --- */
/* ALL NOTES OFF: every note still on out there ends (a key let go on a track that turned into a kit, an off the key
 * ring dropped: nothing else would end them) */
static void midi_flush(seq_t *s, const seq_sink_t *o)
{
    for (int t = 0; t < NTRK_RUN; t++)
        for (int w = 0; w < 4; w++)
            for (int i = 0; s->player[t].sent[w] && i < 32; i++)
                if (s->player[t].sent[w] >> i & 1u)
                    midi_off(s, t, w * 32 + i, o);
}

/* a note of a synth track with a scheduled off */
static void emit_note(seq_t *s, int t, int note, int vel, int glide_ms, uint32_t tag, uint32_t len_q8,
                      const seq_sink_t *o)
{
    if (o->note_on)
        o->note_on(o->ctx, t, note, vel, glide_ms, tag);
    midi_on(s, t, note, vel, o);
    add_off(s, t, tag, OFF_NOTE, note, len_q8, o);
}

/* ---------------------------------------------------------------- random --- */
/* streams of a step's draws: independent numbers from the same seed and step */
enum { ST_NOTE, ST_PITCH, ST_OCT, ST_TIME, ST_TIME2, ST_VEL, ST_VEL2, ST_GATE, ST_GATE2 };
static uint32_t st_hash(uint32_t x)              /* a 32-bit avalanche (splitmix's) */
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
/* a random step's note: one pitch class from the pool, an octave in the range, the knobs' velocity and gate */

/* a drum hit semi semitones from its key's pitch (a step's note), through the drum punch-in FX (pitch, short, long); len_q8 > 0 schedules its drum_off (the gated and
 * loop play modes end with it; a hit of the same sound under the same tag moves the off), 0 = the key holds it */
/* a kit track's place among the kits (its scene mutes: kmute[kit_slot]), -1 past NKITM */
static int kit_slot(const seq_t *s, int t)
{
    int k = 0;
    for (int i = 0; i < t; i++)
        k += is_drum(s, i);
    return k < NKITM ? k : -1;
}
static int kit_muted(const seq_t *s, int t, int sound)
{
    int k = kit_slot(s, t);
    return k >= 0 && (s->kmute[k] >> sound & 1u);
}
static void emit_drum(seq_t *s, int t, int sound, int vel, int semi, uint32_t tag, uint32_t len_q8, const seq_sink_t *o)
{
    if (sound < 0 || sound >= NDRUM)
        return;
    if (tag != TAG_KEY && kit_muted(s, t, sound)) {   /* a kit sound the scene mutes: the pump hears it, nothing sounds */
        if (o->ghost)
            o->ghost(o->ctx, t, sound, vel);
        return;
    }
    if (o->drum)
        o->drum(o->ctx, t, sound, vel, semi + (fx_on(s, t, PX_OCTAVE) ? 12 : 0), fx_on(s, t, PX_CHOP), fx_on(s, t, PX_RING));
    midi_on(s, t, GM_DRUM[sound], vel, o);   /* the MIDI note: off with the hit's (fire_off), or with its key */
    if (!len_q8 && tag != TAG_KEY)
        midi_off(s, t, GM_DRUM[sound], o);
    if (len_q8)
        add_off(s, t, tag | (uint32_t)sound, OFF_DRUM, sound + 1, len_q8, o);
}


/* live recording put a note on a step that has not played yet (a key just before it): the key sounded it, so that
 * step skips it once */
static void skip_clear(seq_trk_t *tr)
{
    for (int i = 0; i < SN; i++)
        tr->skip_note[i] = 0;
    tr->skip_kit = 0;
    tr->skip_pos = 0xFF;
}

/* the step's notes (synth) or hits (drums), with the components in tr->act; ratchet = the hit's index */
/* each track's lanes (bit k: lane k used, on that track), made once a seq_advance call (lane_masks_make) instead of
 * every firing track scanning all NLANE (8 tracks firing at once were ~800 lanes looked at, the sequencer's dearest
 * part at a busy step); the lanes change only between calls (the main loop's edits) */
#define LANE_W ((NLANE + 31) / 32)
static uint32_t lane_mask[NSEQT][LANE_W] __attribute__((unused));   /* (the step sequencer's, kept as a base: unused now) */
static uint8_t lane_masks_ok, lane_in_call;







/* ------------------------------------------------------------ the locks --- */
static void lock_put(seq_t *s, int t, const lane_t *l, lane_rt_t *r, int v, const seq_sink_t *o)
{
    (void)s;
    if (r->applied == v)
        return;
    r->applied = (uint8_t)v;
    if (o->lock)
        o->lock(o->ctx, t, l->param, v);
}

/* a lane that is gone (cleared, or its slot reused) still had a value on the engine: send it back to the knob */
static void lane_forget(seq_t *s, lane_rt_t *r, const seq_sink_t *o)
{
    (void)s;
    r->ramp = 0;
    if (r->applied != LOCK_NONE) {
        r->applied = LOCK_NONE;
        if (o->lock)
            o->lock(o->ctx, r->trk, r->param, LOCK_NONE);
    }
}


static int locks_tick(seq_t *s, uint32_t k, const seq_sink_t *o)   /* -> a lane ramps still (chunk_cap) */
{
    int i, cap = 0;
    for (i = 0; i < NLANE; i++, cap |= s->lrt[i - 1].ramp) {
        lane_rt_t *r = &s->lrt[i];
        const lane_t *l;
        if (!r->ramp && r->applied == LOCK_NONE)
            continue;                 /* (at rest: forgetting it, or a ramp, would do nothing) */
        l = &s->P->lane[i];
        if (!l->used || r->gen != l->gen) {
            lane_forget(s, r, o);
            continue;
        }
        if (!r->ramp)
            continue;
        r->age += k;
        if (r->age >= r->len) {
            lock_put(s, l->trk, l, r, r->to, o);
            r->ramp = 0;
        } else if (r->age > r->hold && r->len > r->hold) {
            int num = (int)((r->age - r->hold) >> 4), den = (int)((r->len - r->hold) >> 4);   /* samples >> 4: the product stays in an int */
            int v = (int)r->from + ((int)r->to - (int)r->from) * num / (den > 0 ? den : 1);
            lock_put(s, l->trk, l, r, v, o);
        }
    }
    return cap;
}

static void locks_release(seq_t *s, const seq_sink_t *o)
{
    int i;
    for (i = 0; i < NLANE; i++) {
        lane_rt_t *r = &s->lrt[i];
        const lane_t *l = &s->P->lane[i];
        if (l->used && r->gen == l->gen) {
            r->ramp = 0;
            lock_put(s, l->trk, l, r, LOCK_NONE, o);
        } else
            lane_forget(s, r, o);
    }
}


static int bend_cents(const seq_trk_t *tr)
{
    uint32_t x = tr->bend_len ? tr->bend_t * 256u / tr->bend_len : 255u;
    int tri, amp = tr->bend_amp, c = 0;
    if (x > 255u)
        x = 255u;
    tri = x < 128u ? (int)x * 2 : (int)(255u - x) * 2;
    switch (tr->bend_shape) {
    case 0: c = -amp * tri / 256; break;                      /* down-up */
    case 1: c = amp * tri / 256; break;                       /* up-down */
    case 2: c = -amp * (tri * tri / 256) / 256; break;        /* bump down */
    case 3: c = amp * (tri * tri / 256) / 256; break;         /* bump up */
    case 4: c = amp * SIN32[(x * 3u >> 3) & 31u] * (int)x / (127 * 256); break;            /* spring out */
    case 5: c = amp * SIN32[(x * 3u >> 3) & 31u] * (int)(255u - x) / (127 * 256); break;   /* spring in */
    case 6: c = -amp * (int)x / 256; break;                   /* fade down */
    default: c = amp * (int)x / 256; break;                   /* fade up */
    }
    return c;
}

static void bend_tick(seq_t *s, int t, uint32_t k, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];
    int c;
    if (!tr->bend_on)
        return;
    tr->bend_t += k;
    if (tr->bend_t >= tr->bend_len) {
        tr->bend_on = 0;
        c = 0;
    } else
        c = bend_cents(tr);
    if (c != tr->bend_last || !tr->bend_last_set) {
        tr->bend_last = (int16_t)c;
        tr->bend_last_set = 1;
        if (o->bend)
            o->bend(o->ctx, t, c);
    }
}

/* ------------------------------------------------------------ the bar --- */
static void scene_read(seq_t *s, int k, uint8_t *next)
{
    const scene_t *sc = &s->P->scene[k];
    int t;
    for (t = 0; t < NSEQT_RUN; t++)
        next[t] = sc->pat[t] < NPATT ? sc->pat[t] : 0;
    s->mute = sc->mute;
    for (t = 0; t < NKITM; t++)
        s->kmute[t] = sc->kmute[t];
    s->brain_key = (uint8_t)(sc->brain_key % 12);
    s->brain_scale = sc->brain_scale < NBS ? sc->brain_scale : BS_MAJOR;
    s->brain_deg = sc->brain_deg;
    brain_chord_from_deg(s);              /* a scene stores the degree, not the chord: the triad on it */
    s->wv_ppat = (uint8_t)(sc->weave % NPATT);
    s->scene = (uint8_t)k;
}

static int song_plays(const seq_t *s) { return s->song_on && s->P->song.len > 0; }

/* the start, or the bar's end: the song, a cued scene or cued patterns decide each track's next
 * pattern. Returns the tracks whose pattern changed (bit t). */
static uint32_t bar_end(seq_t *s, int start, const seq_sink_t *o)
{
    uint8_t next[NSEQT];
    uint32_t changed = 0;
    int t, scene_now = -1;
    for (t = 0; t < NSEQT_RUN; t++)
        next[t] = s->ppat[t];
    if (song_plays(s)) {
        const song_t *sg = &s->P->song;
        int k = s->song_pos < sg->len ? s->song_pos : 0;   /* (a start: the slot song_pos names, the UI's pick) */
        if (start) {
            s->song_rep = sg->slot[k].rep ? sg->slot[k].rep : 1;
        } else if (s->song_rep > 1) {
            s->song_rep--;
        } else {
            k = s->song_pos + 1;
            if (k >= sg->len) {
                if (!sg->loop) {
                    s->req_stop = 1;
                    k = s->song_pos;
                } else
                    k = 0;
            }
            s->song_rep = sg->slot[k].rep ? sg->slot[k].rep : 1;
        }
        s->song_pos = (uint8_t)k;
        scene_now = sg->slot[k].scene < NSCENE ? sg->slot[k].scene : 0;
        s->cue = 0xFF;
    } else if (s->cue < NSCENE) {
        scene_now = s->cue;
        s->cue = 0xFF;
    }
    if (scene_now >= 0 && (start || scene_now != s->scene || song_plays(s))) {
        scene_read(s, scene_now, next);
        if (o->scene)
            o->scene(o->ctx, scene_now);
    }
    for (t = 0; t < NSEQT_RUN; t++)
        if (s->pcue[t] < NPATT) {
            next[t] = s->pcue[t];
            s->pcue[t] = 0xFF;
        }
    for (t = 0; t < NSEQT_RUN; t++)
        if (next[t] != s->ppat[t]) {
            s->ppat[t] = next[t];
            changed |= 1u << t;
        }
    return changed;
}

static void bar_len_update(seq_t *s)
{
    const tpat_t *p = tpat(s, 0);
    uint32_t span = (uint32_t)loop_len(p) * (uint32_t)ts_halves(p) / 2u;
    s->bar_len = span < 16u ? 16u : span;
}

static int ext_tps(const seq_t *s, int t)   /* external clock ticks a step of track t */
{
    return 3 * ts_halves(tpat(s, t));
}

static void ext_arm(seq_t *s, int t) { s->t[t].ext_ticks = (uint8_t)(ext_tps(s, t) - 1); }   /* the next tick fires */

/* now, in half-sixteenths since the start, Q8: the clock every track's phase is counted on */
static uint32_t now_h8(const seq_t *s)
{
    uint32_t six = six_q8(s) >> 9, frac = 0;            /* (six: samples a 1/512 of a sixteenth, Q8) */
    if (s->six_to_next != NEVER && six)
        frac = s->six_to_next / six;
    if (frac > 512u)
        frac = 512u;
    return (s->step_tick << 9) - frac;
}
/* half-sixteenths (Q8) to samples (Q8), without overflowing */
static uint32_t h8_to_q8(const seq_t *s, uint32_t h8)
{
    uint32_t six = six_q8(s), hi = six >> 9, lo = six & 511u;
    return h8 * hi + (h8 * lo >> 9);
}
static void origins_zero(seq_t *s)                       /* the transport (re)starts: every track's step 1 is now */
{
    for (int t = 0; t < NSEQT_RUN; t++)
        s->t[t].origin_h8 = 0;
}

static void kit_rt_clear(seq_t *s, int t)    /* no pulse, hold or ratchet running (a stop, a reset) */
{
    if (t >= NTRK_RUN)
        return;
    for (int i = 0; i < NDRUM; i++) {
        s->krt[t][i].stall = 0;
        s->krt[t][i].n = 0;
        s->krt[t][i].flam = 0;
    }
    s->ksub[t] = 0;
}
/* the scale or the length changed under a running track: put it where it would be had it always run so since
 * its step 1. On that grid now: that step plays now; between two of its steps: the next one, on time. */
static void resync(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    const tpat_t *tp = tpat(s, t);
    uint32_t h = (uint32_t)ts_halves(tp), len = (uint32_t)loop_len(tp), d = h << 8, e, g, rem, k;
    if (!tr->started || !tr->grid_h || (tr->grid_h == h && tr->grid_len == len))
        return;
    tr->grid_h = (uint8_t)h;
    tr->grid_len = (uint8_t)len;
    if (s->ext || tr->to_next == NEVER)
        return;
    e = now_h8(s) - tr->origin_h8;
    g = e / d;
    rem = e - g * d;
    k = rem < 16u ? g : g + 1u;              /* (just past one of its steps, by a block or so: that step, now) */
    tr->stall = 0;
    kit_rt_clear(s, t);
    tr->loop_on = 0;
    tr->off_q8 = 0;
    tr->jump_to = (uint8_t)(loop_from(tp) + k % len);
    {   /* timed from the next sixteenth, whose time is exact (a track's step 1 is always on a sixteenth) */
        uint32_t target = tr->origin_h8 + k * d, b6 = s->step_tick << 9, half = six_q8(s) >> 1;
        if (target >= b6)
            tr->to_next = s->six_to_next + h8_to_q8(s, target - b6);
        else
            tr->to_next = s->six_to_next > half ? s->six_to_next - half : 0u;   /* the half before it */
        if (rem < 16u)
            tr->to_next = 0;
    }
}

static void track_reset(seq_t *s, int t)
{
    seq_trk_t *tr = &s->t[t];
    int k;
    tr->started = 0;
    tr->start_at = 0;
    tr->pos = 0;
    tr->grid_h = tr->grid_len = 0;
    tr->origin_h8 = now_h8(s);
    tr->pass = 0;
    tr->st_seed_pit = st_hash(0x1234567u ^ (uint32_t)(t + 1) * 0x9E3779B9u);
    tr->st_seed_rh = st_hash(0x89ABCDEFu ^ (uint32_t)(t + 1) * 0x85EBCA6Bu);
    tr->st_cycle = 0;
    tr->st_cyc = 0;
    tr->st_step = 0;
    tr->st_pool_epoch = 0;
    tr->st_pool_lane = 0xFF;
    tr->st_cover = 0;
    tr->st_last_note = 0;
    tr->stall = 0;
    tr->ratchet = tr->ratchets = 0;
    kit_rt_clear(s, t);
    tr->jump_to = 0xFF;
    tr->bq_go = 0xFF;
    tr->loop_on = 0;
    tr->ramp_deg = 0;
    skip_clear(tr);
    tr->sub_to_next = NEVER;
    ext_arm(s, t);                    /* the first clock is the downbeat */
    tr->off_q8 = 0;
    tr->age = 0;
    for (k = 0; k < NSC; k++)
        tr->act[k] = 0;
}

static void restart(seq_t *s, uint32_t tracks)   /* tracks whose pattern switched: from step 1 */
{
    int t;
    for (t = 0; t < NSEQT_RUN; t++) {
        if (!(tracks >> t & 1u))
            continue;
        track_reset(s, t);
        s->t[t].to_next = s->ext ? NEVER : 0;
    }
    if (tracks & 1u) {
        bar_len_update(s);
        s->bar_six = 0;
        s->bar_fresh = 1;
    }
}

/* ------------------------------------------------------------- a step --- */



/* ------------------------------------------------------------ a kit's hits --- */
/* Each sound of a kit plays by its own condition and tricks when it has hit settings of its own (a LANE_HIT0 lane);
 * the step's sounds without them play by the step's, rolled once for them all (as one hit: together). A sound's
 * ratchets, flam, pulse or hold and velocity trick run in s->krt; a jump moves the track, a bend bends the kit (the
 * first of the step's to play has them); ramps, random, glide and tonality do nothing on a kit */
typedef struct { uint8_t ok, pulse, hold, mul, vel, bend, jump, flam; } kit_g_t;   /* a hit's tricks: value + 1 */

uint32_t (*seq_clock)(void);
volatile uint32_t *seq_prof;                 /* the profiler (engine.c: eng_prof PR_SIX..): [0] six_tick, [1] fire_step, [2] fire_sub */
#define SQ_T(v) uint32_t v = seq_prof ? seq_clock() : 0
#define SQ_ADD(k, v) do { if (seq_prof) seq_prof[k] += seq_clock() - (v); } while (0)
static void fire_step(seq_t *s, int t, const seq_sink_t *o)
{
    seq_trk_t *tr = &s->t[t];       /* (the tape plays the tracks: the steps stay idle) */
    (void)o;
    tr->to_next = NEVER;
    tr->sub_to_next = NEVER;
}

/* a ratchet hit */
static void fire_sub(seq_t *s, int t, const seq_sink_t *o)
{
    (void)o;                          /* (the tape: no ratchets of steps) */
    s->t[t].sub_to_next = NEVER;
}

/* ----------------------------------------------------------- the fills --- */




/* ---------------------------------------------------------- the players --- */
static void player_note_on(seq_t *s, int t, int note, int vel, int glide_ms, uint32_t tag, const seq_sink_t *o)
{
    if (o->note_on)
        o->note_on(o->ctx, t, note, vel, glide_ms, tag);
    midi_on(s, t, note, vel, o);
}

static void player_note_off(seq_t *s, int t, int note, uint32_t tag, const seq_sink_t *o)
{
    if (o->note_off)
        o->note_off(o->ctx, t, tag);
    midi_off(s, t, note, o);
}

static void sounding_add(player_t *pl, int note)
{
    if (pl->nsounding < 16)
        pl->sounding[pl->nsounding++] = (uint8_t)note;
}

static void sounding_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i;
    for (i = 0; i < pl->nsounding; i++)
        player_note_off(s, t, pl->sounding[i], TAG_PLAYER | pl->sounding[i], o);
    pl->nsounding = 0;
    pl->roll_to_next = NEVER;
    pl->nroll = 0;
    pl->maestro_root = 0;
}

static void arp_pan(seq_t *s, int t, int pan, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    if (pan == pl->pan_sent)
        return;
    pl->pan_sent = (int8_t)pan;
    if (o->pan)
        o->pan(o->ctx, t, pan);
}

/* a countdown a live key sets (seq_keys_live), from the sound's now: the sequencer's is live_lead later (one due
 * sooner than that: at once, the next time it looks) */
static uint32_t live_less(const seq_t *s, uint32_t v)
{
    if (v == NEVER || !s->live_lead)
        return v;
    return v > s->live_lead ? v - s->live_lead : 0;
}

static void arp_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    if (pl->arp_note) {
        player_note_off(s, t, pl->arp_note, TAG_ARP | pl->arp_note, o);
        pl->arp_note = 0;
    }
    pl->arp_to_off = NEVER;
}

static void arp_stop(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    arp_off(s, t, o);
    pl->arp_to_next = NEVER;
    pl->arp_i = 0;
    pl->arp_oct = 0;
    pl->arp_dir = 0;
    pl->arp_side = 0;
    pl->nheld = 0;
    pl->latched = 0;
    pl->nsq = 0;
    pl->sq_to_off = NEVER;
    arp_pan(s, t, 0, o);
}

static void held_add(player_t *pl, int note)
{
    int i;
    for (i = 0; i < pl->nheld; i++)
        if (pl->held[i] == note)
            return;
    if (pl->nheld < 16)
        pl->held[pl->nheld++] = (uint8_t)note;
}

static void held_remove(player_t *pl, int note)
{
    int i, j;
    for (i = 0; i < pl->nheld; i++)
        if (pl->held[i] == note) {
            for (j = i; j < pl->nheld - 1; j++)
                pl->held[j] = pl->held[j + 1];
            pl->nheld--;
            return;
        }
}

/* the arp's period in samples Q8 from P1 */
static uint32_t arp_period(const seq_t *s, int t)
{
    int sp = s->par[t][TP_P1];
    if (sp > 8)
        sp = 8;
    return six_q8(s) / ARP_DEN[sp] * ARP_NUM[sp];
}

/* samples to the next grid line of the arp's period while playing (0 when stopped) */
static uint32_t arp_align(const seq_t *s, int t)
{
    uint32_t P = arp_period(s, t), six = six_q8(s), T, into, next;
    if (!s->playing || !P)
        return 0;
    into = six > s->six_to_next ? six - s->six_to_next : 0;
    T = (s->step_tick & 63u) * six + into;
    next = (T / P + 1u) * P;
    if (next - T < P / 8u)
        return 0;
    return next - T;
}

/* the arp's base cycle: position k of the pattern's order over `total` notes (up, down, the two up-downs, as
 * played) */
static int arp_base(int pat, int k, int total)
{
    switch (pat) {
    case 1: return total - 1 - k;                                  /* down */
    case 2: return k < total ? k : 2 * total - 2 - k;              /* up-down 1: the ends once */
    case 3: return k < total ? k : 2 * total - 1 - k;              /* up-down 2: the ends repeated */
    default: return k;                                             /* up, as played */
    }
}

static int arp_cycle(int pat, int total)
{
    if (pat == 2)
        return total <= 1 ? 1 : 2 * total - 2;
    if (pat == 3)
        return 2 * total;
    return total;
}


static void arp_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t P = arp_period(s, t), carry = pl->arp_to_next < SEQ_DUE ? pl->arp_to_next : 0, gate;
    uint8_t list[16 + SN];
    int n = 0, i, j, oct = s->par[t][TP_P3], range, pat = s->par[t][TP_P2], idx, note, total, cyc;
    arp_off(s, t, o);
    for (i = 0; i < pl->nheld; i++)   /* the keys through the brain, then the step's notes (through it already) */
        list[n++] = (uint8_t)clamp_note(brain_note(s, t, pl->held[i]));
    for (i = 0; i < pl->nsq; i++) {
        for (j = 0; j < n && list[j] != pl->sq[i]; j++)
            ;
        if (j == n)
            list[n++] = pl->sq[i];
    }
    if (!n) {
        pl->arp_to_next = NEVER;
        return;
    }
    range = oct < 1 ? 1 : oct > 4 ? 4 : oct;
    if (pat != 4)                     /* sorted, unless as played */
        for (i = 1; i < n; i++) {
            uint8_t v = list[i];
            for (j = i; j > 0 && list[j - 1] > v; j--)
                list[j] = list[j - 1];
            list[j] = v;
        }
    total = n * range;
    if (pat == 5)                     /* random */
        idx = (int)(rng_next(&s->rng) % (uint32_t)total);
    else {
        cyc = arp_cycle(pat, total);
        idx = arp_base(pat, (int)(pl->arp_i % (uint32_t)cyc), total);
        pl->arp_i++;
    }
    note = clamp_note(list[idx % n] + 12 * (idx / n));
    player_note_on(s, t, note, pl->arp_vel ? pl->arp_vel : 100, 0, TAG_ARP | (uint32_t)note, o);
    pl->arp_note = (uint8_t)note;
    gate = P / 2u;                    /* (half the step) */
    pl->arp_to_off = live_less(s, carry + gate);
    pl->arp_to_next = live_less(s, carry + P);
}

/* the maestro: the chord moved so its lowest note is the key, in musical order (or reversed, or alternating,
 * or a random direction per strum), rolled: roll 63 = a note per sequencer step of the track, 0 = at once */


static void roll_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t carry = pl->roll_to_next < SEQ_DUE ? pl->roll_to_next : 0;
    int roll = s->par[t][TP_P1], note;
    if (roll > 63)
        roll = 63;
    if (pl->roll_i >= pl->nroll) {
        pl->roll_to_next = NEVER;
        pl->nroll = 0;
        return;
    }
    note = pl->roll[pl->roll_i++];
    player_note_on(s, t, note, pl->roll_vel, 0, TAG_PLAYER | (uint32_t)note, o);
    sounding_add(pl, note);
    if (pl->roll_i >= pl->nroll) {
        pl->roll_to_next = NEVER;
        pl->nroll = 0;
    } else                            /* roll / 63 of the track's step between the notes */
        pl->roll_to_next = live_less(s, carry + seq_step_q8(s, t) / 63u * (uint32_t)roll);
}


static void step_arp_end(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    pl->nsq = 0;
    pl->sq_to_off = NEVER;
    if (!pl->nheld) {
        arp_off(s, t, o);
        pl->arp_to_next = NEVER;
        pl->arp_i = 0;
    }
}


static void step_roll_fire(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    uint32_t carry = pl->sroll_to_next < SEQ_DUE ? pl->sroll_to_next : 0, L = seq_step_q8(s, t), left;
    int roll = s->par[t][TP_P1] > 63 ? 63 : s->par[t][TP_P1];
    if (pl->sroll_i >= pl->nsroll) {
        pl->sroll_to_next = NEVER;
        pl->nsroll = 0;
        return;
    }
    left = pl->sroll_left > L / 4u ? pl->sroll_left : L / 4u;   /* (a note rolled past the chord's end: short) */
    emit_note(s, t, pl->sroll[pl->sroll_i], pl->sroll_vel, 0, pl->sroll_tag + pl->sroll_i, left, o);
    if (++pl->sroll_i >= pl->nsroll) {
        pl->sroll_to_next = NEVER;
        pl->nsroll = 0;
    } else
        pl->sroll_to_next = carry + L / 63u * (uint32_t)roll;
}

/* a track's player changed (or its latch turned off, no key down) while its notes sound: they go */
static void players_follow_par(seq_t *s, const seq_sink_t *o)
{
    int t, w, i;
    for (t = 0; t < NTRK_RUN; t++) {          /* (the tracks that run: pattern.h TEYP_LEGACY) */
        player_t *pl = &s->player[t];
        int ty = s->par[t][TP_PLAYER], la = s->par[t][TP_P4] != 0;
        if (ty != pl->type_seen) {
            if (pl->type_seen == PL_OFF)  /* direct keys: their notes */
                for (w = 0; w < 4; w++)
                    for (i = 0; i < 32; i++)
                        if (pl->phys[w] >> i & 1u)
                            player_note_off(s, t, w * 32 + i, TAG_KEY | (uint32_t)(w * 32 + i), o);
            sounding_off(s, t, o);
            arp_stop(s, t, o);
            pl->nsroll = 0;
            pl->sroll_to_next = NEVER;
            s->t[t].st_seed_pit = st_hash(0x1234567u ^ (uint32_t)(t + 1) * 0x9E3779B9u);
            s->t[t].st_seed_rh = st_hash(0x89ABCDEFu ^ (uint32_t)(t + 1) * 0x85EBCA6Bu);
            s->t[t].st_cycle = s->t[t].st_cyc = s->t[t].st_step = 0;
            s->t[t].st_pool_epoch = 0;
            s->t[t].st_pool_lane = 0xFF;
            pl->type_seen = (uint8_t)ty;
            pl->latch_seen = (uint8_t)la;
        } else if (la != pl->latch_seen) {
            pl->latch_seen = (uint8_t)la;
            if (la || pl->nphys)
                continue;
            if (ty == PL_ARP && pl->latched) {
                pl->latched = 0;
                pl->nheld = 0;
                if (!pl->nsq)
                    arp_stop(s, t, o);
            }
        }
    }
}

static void phys_set(uint32_t *phys, uint8_t *nphys, int note, int on)
{
    uint32_t b = 1u << (note & 31);
    int had = (phys[note >> 5] & b) != 0;
    if (on && !had) {
        phys[note >> 5] |= b;
        if (nphys)
            (*nphys)++;
    } else if (!on && had) {
        phys[note >> 5] &= ~b;
        if (nphys)
            (*nphys)--;
    }
}

/* ----------------------------------------------------------- recording --- */


static void tracks_go(seq_t *s)
{
    int t;
    for (t = 0; t < NSEQT_RUN; t++)
        s->t[t].to_next = s->ext ? NEVER : 0;
}




/* a key on an instrument track, inside the interrupt; raw = not through the brain (the link track) */
static void tp_rec_key(seq_t *s, int t, int key, int on, int vel);   /* (the tape: below) */
/* CAPTURE (2026-11-25): playing, not recording, the picked tape's keys kept (the last CAP_N notes, as they would have
 * been recorded); REC held a second without a key: seq_capture puts the last eight bars' onto the tape. Gone when the
 * playing starts again, or another tape is picked */
#define CAP_N 80
#define CAP_OPEN 12
static struct { uint32_t at, end; uint8_t key, vel; } cap_n[CAP_N];
static struct { uint32_t at; uint8_t key, vel, used; } cap_o[CAP_OPEN];
static uint8_t cap_w, cap_cnt, cap_trk = 0xFF, cap_out;   /* (cap_out: the notes still to put on, from the oldest) */
static uint32_t tp_rec_now(const seq_t *s);
static void cap_clear(void)
{
    cap_w = cap_cnt = cap_out = 0;
    for (int i = 0; i < CAP_OPEN; i++)
        cap_o[i].used = 0;
}
static void cap_key(seq_t *s, int t, int key, int on, int vel)
{
    uint32_t now;
    if (!s->playing || s->rec || !s->tp || !s->tp->moving || t != s->rec_target || t >= TAPE_N)
        return;
    if (cap_trk != t) {
        cap_clear();
        cap_trk = (uint8_t)t;
    }
    now = tp_rec_now(s);
    for (int i = 0; i < CAP_OPEN; i++)
        if (cap_o[i].used && cap_o[i].key == key) {
            cap_o[i].used = 0;
            cap_n[cap_w].at = cap_o[i].at, cap_n[cap_w].end = now > cap_o[i].at ? now : cap_o[i].at + 1u;
            cap_n[cap_w].key = (uint8_t)key, cap_n[cap_w].vel = cap_o[i].vel;
            cap_w = (uint8_t)((cap_w + 1u) % CAP_N);
            if (cap_cnt < CAP_N)
                cap_cnt++;
        }
    if (!on)
        return;
    for (int i = 0; i < CAP_OPEN; i++)
        if (!cap_o[i].used) {
            cap_o[i].used = 1, cap_o[i].key = (uint8_t)key, cap_o[i].vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
            cap_o[i].at = now;
            return;
        }
}
/* the last keys pressed by hand and when (samples): a take begun with keys held keeps their strum (tp_start,
 * 2026-11-28) */
static uint32_t hp_clock, hp_at[8];
static uint8_t hp_note[8], hp_trk[8], hp_w;
static void key_in(seq_t *s, int t, int note, int on, int vel, int raw, const seq_sink_t *o)
{
    if (on && !(s->tp && s->tp->firing)) {
        hp_note[hp_w] = (uint8_t)note, hp_trk[hp_w] = (uint8_t)t, hp_at[hp_w] = hp_clock;
        hp_w = (uint8_t)((hp_w + 1u) & 7u);
    }
    player_t *pl;
    int player, had_phys, shifted;
    if (t < 0 || t >= NTRK_RUN || note < 1 || note > 127)
        return;
    pl = &s->player[t];
    player = s->par[t][TP_PLAYER];
    had_phys = pl->nphys;
    {                                 /* the tape records the keys (not its own) */
        if (s->tp && !s->tp->firing) {
            tp_rec_key(s, t, note, on, vel);
            cap_key(s, t, note, on, vel);
        }
    }
    if (is_drum(s, t)) {              /* a sound is held while its key is down */
        if (note > NDRUM)
            return;
        if (on) {
            pl->drums_down |= (uint16_t)(1u << (note - 1));
            emit_drum(s, t, note - 1, vel, 0, TAG_KEY, 0, o);
        } else if (pl->drums_down >> (note - 1) & 1u) {
            pl->drums_down &= (uint16_t)~(1u << (note - 1));
            if (o->drum_off)
                o->drum_off(o->ctx, t, note - 1);
            midi_off(s, t, GM_DRUM[note - 1], o);
        }
        return;
    }
    phys_set(pl->phys, &pl->nphys, note, on);
    if (!(s->tp && s->tp->firing))
        phys_set(pl->live, 0, note, on);
    shifted = raw ? note : clamp_note(brain_note(s, t, note));
    switch (player) {
    case PL_ARP:
        if (on) {
            if (!had_phys && pl->latched) {   /* a new phrase replaces the latched one */
                pl->nheld = 0;
                pl->latched = 0;
            }
            held_add(pl, note);
            pl->arp_vel = (uint8_t)vel;
            if (pl->arp_to_next == NEVER) {
                pl->arp_i = 0;
                pl->arp_to_next = arp_align(s, t);
            }
        } else {
            if (s->par[t][TP_P4])
                pl->latched = 1;
            else {
                held_remove(pl, note);
                if (!pl->nheld && !pl->nsq)   /* (a step's notes keep it going) */
                    arp_stop(s, t, o);
            }
        }
        break;
    default:
        if (on)
            player_note_on(s, t, shifted, vel, 0, TAG_KEY | (uint32_t)note, o);
        else
            player_note_off(s, t, shifted, TAG_KEY | (uint32_t)note, o);
        break;
    }
    if (on && t == brain_src(s)) {                    /* the FOLLOW track: its held keys are the chord */
        uint8_t nt[SN];
        int n = held_notes(pl->phys, nt);
        if (n)
            brain_set_near_notes(s, nt, n);
    }
}

static void keys_all_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    int i, w;
    for (i = 0; i < NDRUM; i++)       /* a drum track's held sounds let go, their MIDI notes too */
        if (pl->drums_down >> i & 1u) {
            if (o->drum_off)
                o->drum_off(o->ctx, t, i);
            midi_off(s, t, GM_DRUM[i], o);
        }
    pl->drums_down = 0;
    if (s->par[t][TP_PLAYER] == PL_OFF)   /* direct keys: their notes; a player's notes are in sounding[] */
        for (w = 0; w < 4; w++)
            for (i = 0; i < 32; i++)
                if (pl->phys[w] >> i & 1u)
                    player_note_off(s, t, w * 32 + i, TAG_KEY | (uint32_t)(w * 32 + i), o);
    for (w = 0; w < 4; w++)
        pl->phys[w] = pl->live[w] = 0;
    pl->nphys = 0;
    sounding_off(s, t, o);
    arp_stop(s, t, o);
    pl->nsroll = 0;
    pl->sroll_to_next = NEVER;
}



/* the keys a hand holds let go (another tape picked, 2026-11-27): the tape's own notes play on (keys_all_off let
 * them go too: a tape left while it played fell silent till its next note) */
static void keys_live_off(seq_t *s, int t, const seq_sink_t *o)
{
    player_t *pl = &s->player[t];
    for (int i = 0; i < NDRUM; i++)   /* (a kit's held sounds: as keys_all_off) */
        if (pl->drums_down >> i & 1u) {
            if (o->drum_off)
                o->drum_off(o->ctx, t, i);
            midi_off(s, t, GM_DRUM[i], o);
        }
    pl->drums_down = 0;
    for (int w = 0; w < 4; w++)
        for (int i = 0; i < 32; i++)
            if (pl->live[w] >> i & 1u)
                key_in(s, t, w * 32 + i, 0, 1, 0, o);
}
/* the main loop's keys, played here */
enum { KQ_KEY, KQ_ALLOFF, KQ_BRAIN, KQ_PUNCH, KQ_MIDI, KQ_FLUSH, KQ_LIVEOFF };
static void key_queue(seq_t *s, int kind, int trk, int note, int on, int vel)
{
    uint8_t w = s->kq_w, n = (uint8_t)((w + 1) & 31);
    if (n == s->kq_r)
        return;                       /* full: the key is lost */
    s->kq[w] = (uint32_t)kind << 28 | (uint32_t)(trk & 15) << 20 | (uint32_t)(note & 127) << 8 |
               (uint32_t)(on ? 0x80 : 0) | (uint32_t)(vel & 127);
    s->kq_w = n;
}

static void keys_play(seq_t *s, const seq_sink_t *o)
{
    while (s->kq_r != s->kq_w) {
        uint32_t e = s->kq[s->kq_r];
        int kind = (int)(e >> 28), trk = (int)(e >> 20 & 15), note = (int)(e >> 8 & 127), on = (e & 0x80) != 0,
            vel = (int)(e & 127);
        s->kq_r = (uint8_t)((s->kq_r + 1) & 31);
        switch (kind) {
        case KQ_KEY: case KQ_MIDI:    /* (a key from MIDI in: quiet, and its player too till the FM-1's own key) */
            if (trk >= NTRK_RUN && !TEYP_LEGACY)   /* (a track that does not run, pattern.h: nothing) */
                break;
            if (on && trk < NTRK_RUN)
                s->player[trk].quiet = kind == KQ_MIDI;
            s->quiet = kind == KQ_MIDI;
            key_in(s, trk, note, on, vel ? vel : 1, 0, o);
            s->quiet = 0;
            break;
        case KQ_ALLOFF: if (trk < NTRK_RUN) keys_all_off(s, trk, o); break;
        case KQ_LIVEOFF: if (trk < NTRK_RUN) keys_live_off(s, trk, o); break;
        case KQ_FLUSH: midi_flush(s, o); break;
        default: break;
        }
    }
}

/* -------------------------------------------------------------- the tape --- */
/* (tape.h; the runtime: seq.h tape_rt_t) The sixteenth the sequencer counts (six_tick) moves the tape a sixteenth:
 * tp_six plays its first tick, at a bar line it takes a queued jump or the loop's way round, or stops at the tape's
 * end; the tempo spaces the other ticks (to_next), the last of them always before the next sixteenth. A tick plays the
 * ends due, then the notes starting: each a key on its track (through the player, as a key from the keyboard), its
 * end one of TP_OFFS. Recording: a key down opens a note at the tape's time (less the look-ahead: when it was heard),
 * its release closes it into the ring; the main loop puts the ring on the tape (seq_tape_drain). A loop coming round
 * closes the notes held at its end and opens them again at its start; a jump lets every tape note go. */
uint32_t (*seq_lock)(void);
void (*seq_unlock)(uint32_t);
static tape_t *tp_tape(const seq_t *s) { return &s->P->tape; }
static uint32_t tp_tick_q8(const seq_t *s) { uint32_t q = six_q8(s) / TAPE_TPS; return q ? q : 1u; }

static void tp_key(seq_t *s, int t, int key, int on, int vel, const seq_sink_t *o)
{
    if (!on && t < NTRK_RUN && key > 0 && key < 128 && (s->player[t].live[key >> 5] >> (key & 31) & 1u))
        return;                       /* (a hand holds the same note: it sounds on till the hand lets go) */
    s->tp->firing = 1;
    key_in(s, t, key, on, vel ? vel : 1, 0, o);
    s->tp->firing = 0;
}

static void tp_offs_all(seq_t *s, const seq_sink_t *o)
{
    tape_rt_t *r = s->tp;
    while (r->off_mask) {
        int i = __builtin_ctz(r->off_mask);
        r->off_mask &= ~(1u << i);
        tp_key(s, r->off[i].trk, r->off[i].key, 0, 0, o);
    }
}

static void tp_offs_due(seq_t *s, uint32_t T, const seq_sink_t *o)
{
    tape_rt_t *r = s->tp;
    for (uint32_t m = r->off_mask; m; m &= m - 1u) {
        int i = __builtin_ctz(m);
        if (r->off[i].at <= T) {
            r->off_mask &= ~(1u << i);
            tp_key(s, r->off[i].trk, r->off[i].key, 0, 0, o);
        }
    }
}

/* knob moves: a parameter set (the engine's lock overlay), remembered so the stop lets it go; one a take is moving
 * is the knob's own (its old moves are not played) */
static int cc_kind(int param) { return is_kbend(param) ? TP_KBEND : param; }   /* (a bend's speeds: one move) */
static int tp_cc_moving(const tape_rt_t *r, int t, int param)
{
    param = cc_kind(param);
    for (int i = 0; i < r->ncct; i++)
        if (r->cct[i].trk == t && r->cct[i].param == param)
            return 1;
    return 0;
}
static void tp_cc(seq_t *s, int t, int param, int val, const seq_sink_t *o)
{
    tape_rt_t *r = s->tp;
    int i;
    if (tp_cc_moving(r, t, param) || !o->lock)
        return;
    for (i = 0; i < r->nccs && !(r->ccs[i].trk == t && r->ccs[i].param == cc_kind(param)); i++)
        ;
    if (i == r->nccs) {
        if (r->nccs >= TP_CCS)
            return;                   /* (every slot held: not set, so nothing is left held at the stop) */
        r->ccs[i].trk = (uint8_t)t;
        r->ccs[i].param = (uint16_t)cc_kind(param);
        r->nccs++;
    }
    o->lock(o->ctx, t, param, val);
}
static void tp_cc_release(seq_t *s, const seq_sink_t *o)   /* the stop: every parameter the tape held, its knob's */
{
    tape_rt_t *r = s->tp;
    for (int i = 0; i < r->nccs; i++)
        if (o->lock)
            o->lock(o->ctx, r->ccs[i].trk, r->ccs[i].param, LOCK_NONE);
    r->nccs = 0;
}
static void tp_cc_touched(seq_t *s, const seq_sink_t *o)   /* a take's knob just moved: the tape's hold on it let go */
{
    tape_rt_t *r = s->tp;
    for (int i = 0; i < r->ncct; i++)
        if (r->cct[i].rel) {
            r->cct[i].rel = 0;
            for (int j = 0; j < r->nccs; j++)
                if (r->ccs[j].trk == r->cct[i].trk && r->ccs[j].param == r->cct[i].param) {
                    if (o->lock)
                        o->lock(o->ctx, r->ccs[j].trk, r->ccs[j].param, LOCK_NONE);
                    r->ccs[j] = r->ccs[--r->nccs];
                    break;
                }
        }
}

static int tp_can_rec(const seq_t *s, int t);
/* the playing starts (or jumps) at T inside notes begun before it (a drone): each is played now, with its velocity and
 * its sound, and ends where it ends on the tape */
static void tp_note_on(seq_t *s, const tev_t *e, uint32_t T, const seq_sink_t *o);
static void tp_chase(seq_t *s, uint32_t T, const seq_sink_t *o)
{
    const tape_t *P = tp_tape(s);
    uint32_t i = tape_lower(P, T > TAPE_LEN_MAX ? T - TAPE_LEN_MAX : 0u), end = tape_lower(P, T);
    for (; i < end && i < P->n; i++) {
        const tev_t *e = &P->ev[i];
        if (tev_cc(e) || tev_trk(e) >= NTRK_RUN || tev_time(e) >= T || tev_end(e) <= T)
            continue;
        tp_note_on(s, e, tev_end(e), o);
    }
}
/* a note's time as played: its track's quantise of the way to its nearest sixteenth (a knob move: its own time) */
static uint32_t tp_qtime(const tape_rt_t *r, const tev_t *e, const tev_t *ev0)
{
    uint32_t et = tev_time(e), q, g;
    int t = tev_trk(e);
    if (tev_cc(e) || t >= TAPE_N || !(q = r->quant[t] > 3u ? 1u : r->quant[t]))
        return et;
    g = TAPE_TPS * (q == 3u ? 4u : q);              /* (the grid: a sixteenth, an eighth, a quarter; 2026-11-25) */
    {                                                /* a strummed chord's later note (2026-11-28): one of the track's
                                                      * notes began up to two sixteenths before and ends with it (the
                                                      * chord let go at once): moved as that first one, the strum kept */
        const tev_t *a = 0;
        for (const tev_t *p = e; p > ev0; ) {
            const uint32_t pt = tev_time(--p);
            if (pt + 2u * TAPE_TPS < et)
                break;
            if (!tev_cc(p) && tev_trk(p) == t && p->key != e->key && pt < et) {
                const uint32_t pe = tev_end(p), ee = tev_end(e);
                if ((pe > ee ? pe - ee : ee - pe) <= TAPE_TPS / 4u)
                    a = p;                       /* (the earliest such: on back) */
            }
        }
        if (a) {
            const uint32_t at = tev_time(a), aq = (at + g / 2u) / g * g;
            return aq + (et - at);
        }
    }
    return (et + g / 2u) / g * g;
}
static int tp_quantised(const tape_rt_t *r)
{
    for (int t = 0; t < TAPE_N; t++)
        if (r->quant[t])
            return 1;
    return 0;
}
static void tp_play(seq_t *s, uint32_t T, const seq_sink_t *o)
{
    tape_rt_t *r = s->tp;
    const tape_t *P = tp_tape(s);
    if (r->chase) {
        r->chase = 0;
        tp_chase(s, T, o);
    }
    if (r->qcur != r->cur) {          /* (the cursor moved elsewhere: a jump, a seek) */
        r->qcur = r->cur;
        r->qfired = 0;
    }
    if (tp_quantised(r)) {            /* quantised: the events up to half a sixteenth ahead, each when its time is due */
        for (uint32_t j = 0; j < 64u && r->cur + j < P->n; j++) {
            const tev_t *e = &P->ev[r->cur + j];
            uint32_t et = tev_time(e), qt;
            int t = tev_trk(e);
            if (et > T + 2u * TAPE_TPS)   /* (half a quarter ahead: the coarsest grid's pull) */
                break;
            if (r->qfired >> j & 1u)
                continue;
            qt = tp_qtime(r, e, P->ev);
            if (qt > T)
                continue;
            r->qfired |= 1ull << j;
            if (t >= NTRK_RUN || qt + TAPE_TPS < T)   /* (long passed: an edit put it behind the cursor) */
                continue;
            if (tev_cc(e))
                tp_cc(s, t, e->len, e->vel, o);
            else
                tp_note_on(s, e, T + (e->len ? e->len : 1u), o);
        }
        while (r->cur < P->n && (r->qfired & 1u)) {   /* (the cursor past those played) */
            r->cur++;
            r->qfired >>= 1;
        }
        r->qcur = r->cur;
        return;
    }
    while (r->cur < P->n) {
        const tev_t *e = &P->ev[r->cur];
        uint32_t et = tev_time(e);
        int t;
        if (et > T)
            break;
        r->cur++;
        t = tev_trk(e);
        if (et < T || t >= NTRK_RUN)      /* (passed: an edit put it behind the cursor) */
            continue;
        if (tev_cc(e)) {              /* a knob's move: the parameter held there (not one this take is moving) */
            tp_cc(s, t, e->len, e->vel, o);
            continue;
        }
        tp_note_on(s, e, T + (e->len ? e->len : 1u), o);
    }
}
static void tp_note_on(seq_t *s, const tev_t *e, uint32_t end, const seq_sink_t *o)   /* a note played, to end at end */
{
    tape_rt_t *r = s->tp;
    int t = tev_trk(e), i;
    uint32_t free;
    if (s->rec && (e->w & TEV_TAKE) && t < NTRK_RUN && e->key < 128 &&
        (s->player[t].live[e->key >> 5] >> (e->key & 31) & 1u))
        return;                       /* recording: a note of this take only while the hand holds that same key not
                                       * played again (twice the voices crackled); the loop come round plays the rest
                                       * (2026-12-02: all of the take stayed silent till the stop) */
    if (tev_patch(e) && t < TAPE_N && tev_patch(e) != r->pcur[t] && !tp_can_rec(s, t) && o->patch) {
        r->pcur[t] = (uint8_t)tev_patch(e);   /* recorded with another sound: the track's becomes it */
        r->pnew |= (uint8_t)(1u << t);
        o->patch(o->ctx, t, tev_patch(e));
    }
    if (s->mute >> t & 1u) {          /* muted: it keys the master's pump (a silent kick), the Mix's grey meter; the
                                       * note plays on, the track's level at 0 (engine.c: a mute is the level, so the
                                       * sound is back at once when it is let go, mid-note, 2026-11-20) */
        if (o->ghost)
            o->ghost(o->ctx, t, is_drum(s, t) ? e->key - 1 : -1, e->vel);
    }
    for (uint32_t m = r->off_mask; m; m &= m - 1u) {   /* the same key still sounding from the tape: it ends first */
        int j = __builtin_ctz(m);
        if (r->off[j].trk == t && r->off[j].key == e->key) {
            r->off_mask &= ~(1u << j);
            tp_key(s, t, e->key, 0, 0, o);
        }
    }
    free = ~r->off_mask & (TP_OFFS >= 32 ? 0xFFFFFFFFu : (1u << TP_OFFS) - 1u);
    if (!free)
        return;                       /* (every end taken: the note is not played) */
    i = __builtin_ctz(free);
    tp_key(s, t, e->key, 1, e->vel, o);
    r->off[i].at = end;
    r->off[i].trk = (uint8_t)t;
    r->off[i].key = e->key;
    r->off_mask |= 1u << i;
}

static void tp_at(seq_t *s, uint32_t T, const seq_sink_t *o)   /* a tick */
{
    tp_cc_touched(s, o);
    tp_offs_due(s, T, o);
    tp_play(s, T, o);
    s->tp->last = T;
    s->tp->now = T;
}

/* recording */
static uint8_t tp_rec_cont;                     /* (tp_rec_push: the piece a held note goes on with past a loop's end,
                                                  * marked TEV_TAKE in the ring: the drain makes it one with the note
                                                  * it meets, 2026-12-04) */
static void tp_rec_push(seq_t *s, int trk, int key, int vel, uint32_t at, uint32_t end, int patch)
{
    tape_rt_t *r = s->tp;
    uint8_t n = (uint8_t)((r->qw + 1u) % TP_Q);
    uint32_t len = end > at ? end - at : 1u;
    if (n == r->qr) {
        r->lost = 1;
        return;
    }
    r->q[r->qw].w = tev_w(at, trk) | tev_patch_w(patch >= 0 && patch <= TAPE_NPATCH ? patch : 0) | (tp_rec_cont ? TEV_TAKE : 0u);
    r->q[r->qw].len = (uint16_t)(len > TAPE_LEN_MAX ? TAPE_LEN_MAX : len);
    r->q[r->qw].key = (uint8_t)key;
    r->q[r->qw].vel = (uint8_t)vel;
    r->qw = n;
}

/* the tape's time the player hears now: the time into the sixteenth (its samples, not the ticks played: those are
 * played only when something is due), less the look-ahead (the sequencer runs a block ahead of the sound); back in
 * the sixteenth before when that crosses its start. The same tick with the look-ahead on and off */
static uint32_t tp_rec_now(const seq_t *s)
{
    const tape_rt_t *r = s->tp;
    uint32_t tq = tp_tick_q8(s), six = r->six, age = r->to_next == NEVER ? 0 : r->to_next, k;
    if (r->last == TAPE_END)
        return r->next_six * TAPE_TPS;
    if (s->ahead > age) {
        if (!r->prev_ok)
            return six * TAPE_TPS;
        six = r->prev_six;
        age = r->prev_age + age > s->ahead ? r->prev_age + age - s->ahead : 0;
    } else
        age -= s->ahead;
    k = age / tq;
    return six * TAPE_TPS + (k < TAPE_TPS ? k : TAPE_TPS - 1u);
}

static int tp_can_rec(const seq_t *s, int t)
{
    return s->rec && s->playing && s->tp->moving && t >= 0 && t < TAPE_N && t == s->rec_target;
}

/* the count-in: a key down now is held into the take (its note starts at the downbeat; let go before: none) */
static int tp_counting(const seq_t *s, int t)
{
    return s->rec && s->playing && s->count_in && !s->rec_wait && !s->tp->moving && t >= 0 && t < TAPE_N &&
           t == s->rec_target;
}
static uint32_t tp_rec_force = 0xFFFFFFFFu;    /* (the step sequencer's notes: their own times, the step's, not the
                                                  * time a key is heard; NEVER: none) */
static void tp_rec_key(seq_t *s, int t, int key, int on, int vel)
{
    tape_rt_t *r = s->tp;
    int i, f = -1;
    const uint32_t now = tp_rec_force != 0xFFFFFFFFu ? tp_rec_force : tp_rec_now(s);
    for (i = 0; i < TP_OPEN; i++)
        if (r->open[i].used && r->open[i].trk == t && r->open[i].key == key) {   /* (its release, or a key again) */
            if (r->moving) {          /* (let go in the count-in: not recorded) */
                tp_rec_cont = r->open[i].used == 2;
                tp_rec_push(s, t, key, r->open[i].vel, r->open[i].at, now, r->open[i].patch);
                tp_rec_cont = 0;
            }
            r->open[i].used = 0;
        }
    if (!on || !(tp_can_rec(s, t) || tp_counting(s, t)))
        return;
    for (i = 0; i < TP_OPEN && f < 0; i++)
        if (!r->open[i].used)
            f = i;
    if (f < 0) {
        r->lost = 1;
        return;
    }
    r->open[f].used = 1;
    r->open[f].trk = (uint8_t)t;
    r->open[f].key = (uint8_t)key;
    r->open[f].vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
    r->open[f].at = now;
    r->open[f].patch = r->prec[t];    /* (the sound it is played with: a preset turned before it ends not that) */
}

/* the held notes closed at `at` (the recording stopped, a loop's end, a jump); reopen: they go on from `from` */
static void tp_rec_close(seq_t *s, uint32_t at, int reopen, uint32_t from)
{
    tape_rt_t *r = s->tp;
    for (int i = 0; i < TP_OPEN; i++) {
        if (!r->open[i].used)
            continue;
        if (r->open[i].at < at) {
            tp_rec_cont = r->open[i].used == 2;
            tp_rec_push(s, r->open[i].trk, r->open[i].key, r->open[i].vel, r->open[i].at, at, r->open[i].patch);
            tp_rec_cont = 0;
        }
        if (reopen && tp_can_rec(s, r->open[i].trk)) {
            r->open[i].at = from;
            r->open[i].used = 2;              /* (going on past the loop's end: tp_rec_cont) */
        }
        else
            r->open[i].used = 0;
    }
}

static int tp_rec_any(const seq_t *s)
{
    for (int i = 0; i < TP_OPEN; i++)
        if (s->tp->open[i].used)
            return 1;
    return 0;
}

/* the transport: the start (from the head), the stop */
static void tp_start(seq_t *s)
{
    tape_rt_t *r = s->tp;
    const tape_t *P = tp_tape(s);
    uint32_t head = P->head < TAPE_BARS ? P->head : 0;
    r->next_six = head * tape_bar16 + P->rsv0 % tape_bar16;   /* (rsv0: the sixteenth in the bar a pause left it at) */
    r->six = r->next_six;
    r->sub = 0;
    r->last = TAPE_END;
    r->now = r->six * TAPE_TPS;
    r->to_next = NEVER;
    r->jump = 0;
    r->cur = tape_lower(P, r->now);
    r->chase = 1;
    r->prev_ok = 0;
    r->moving = (uint8_t)!(s->count_in || s->rec_wait);
    cap_clear();                      /* (CAPTURE: the playing begun again, what it kept gone) */
    if (s->rec && !s->rec_wait && s->rec_target < TAPE_N) {   /* (keys already held as the
                                                  * recording starts, before the count-in too: into the take from its
                                                  * start, 2026-11-25) */
        const int t = s->rec_target;
        const player_t *pl = &s->player[t];
        uint32_t oldest = 0;              /* (the earliest press among the keys held, its age: their strum from it) */
        int have = 0;
        for (int n = 1; n < 128; n++)
            if (!is_drum(s, t) && (pl->phys[n >> 5] >> (n & 31) & 1u))
                for (int q = 0; q < 8; q++)
                    if (hp_note[q] == n && hp_trk[q] == t && (!have || hp_clock - hp_at[q] > oldest))
                        oldest = hp_clock - hp_at[q], have = 1;
        for (int n = 1; n < 128; n++) {
            int down = is_drum(s, t) ? n <= NDRUM && (pl->drums_down >> (n - 1) & 1u) : (pl->phys[n >> 5] >> (n & 31) & 1u) != 0;
            int f = -1;
            if (!down)
                continue;
            for (int i = 0; i < TP_OPEN; i++)
                if (r->open[i].used && r->open[i].trk == t && r->open[i].key == n)
                    f = -2;
            for (int i = 0; i < TP_OPEN && f == -1; i++)
                if (!r->open[i].used)
                    f = i;
            if (f < 0)
                continue;
            r->open[f].used = 1;
            r->open[f].trk = (uint8_t)t;
            r->open[f].key = (uint8_t)n;
            r->open[f].vel = 100;
            r->open[f].at = r->now;
            if (have && !is_drum(s, t)) {   /* (its last press after the first one's: that far into the take, in
                                                  * ticks: a strummed chord held as the take begins keeps its strum) */
                uint32_t age = 0xFFFFFFFFu;
                for (int q = 0; q < 8; q++)
                    if (hp_note[q] == n && hp_trk[q] == t && hp_clock - hp_at[q] < age)
                        age = hp_clock - hp_at[q];
                if (age != 0xFFFFFFFFu && oldest - age < 2u * (uint32_t)SEQ_FS)
                    r->open[f].at = r->now + ((oldest - age) << 8) / tp_tick_q8(s);   /* (under 2 s: 32 bits) */
            }
            r->open[f].patch = r->prec[t];
        }
    }
}

static void tp_stop(seq_t *s, const seq_sink_t *o)
{
    tape_rt_t *r = s->tp;
    if (r->last != TAPE_END)
        tp_rec_close(s, tp_rec_now(s), 0, 0);
    for (int i = 0; i < TP_OPEN; i++)
        r->open[i].used = 0;
    for (uint32_t m = r->off_mask; m; m &= m - 1u) {   /* (stopped: the tape's notes end, a hand on the same key or
                                                  * not: a key's mark left held, its release heard as another note
                                                  * (OCT, a scale between), kept a note sounding for ever after a
                                                  * pause, 2026-12-18) */
        const int i = __builtin_ctz(m), t = r->off[i].trk, k = r->off[i].key;
        if (t < NTRK_RUN && k > 0 && k < 128)
            s->player[t].live[k >> 5] &= ~(1u << (k & 31));
    }
    tp_offs_all(s, o);
    tp_cc_touched(s, o);
    tp_cc_release(s, o);
    r->moving = 0;
    r->to_next = NEVER;
    r->jump = 0;
    r->ch_n = 0;                      /* (the Scene Chain ends with the transport) */
}

static void tp_tick(seq_t *s, const seq_sink_t *o)   /* the next tick of the sixteenth */
{
    tape_rt_t *r = s->tp;
    if (r->sub >= TAPE_TPS - 1u)
        return;
    r->sub++;
    tp_at(s, r->six * TAPE_TPS + r->sub, o);
}

static int tp_tick_due(const seq_t *s)          /* the sixteenth's next tick is due (its time came) */
{
    const tape_rt_t *r = s->tp;
    return r->moving && r->last != TAPE_END && r->sub < TAPE_TPS - 1u &&
           (uint32_t)(r->sub + 1u) * tp_tick_q8(s) < r->to_next + SEQ_DUE;
}

/* ------------------------------------------------- the step sequencer --- */
/* (2026-11-20) a bar's sixteenths of a tape's notes (tape_t sq), played as its keys would be (key_in: the tape records
 * them while recording): while the UI wants it (a key held), on the tape's sixteenths while it plays (a count-in:
 * from the tape's first), else on its own clock from the first step; each note half a step */
static int stp_len(void) { int n = tape_bar16; return n < 1 ? 16 : n > SQ_MAX ? SQ_MAX : n; }
static uint32_t stp_at[TAPE_N];                /* (the tape's: the step's time, its notes' start) */
static int stp_in(const uint8_t *l, int n, int v)
{
    for (int j = 0; j < n; j++)
        if (l[j] == v)
            return 1;
    return 0;
}
/* the notes sounding off but those in keep (a melodic note held on into the next step: NOTE LENGTH, 2026-12-02) */
static void stp_release(seq_t *s, int t, const seq_sink_t *o, const uint8_t *keep, int nk, uint32_t at)
{
    player_t *pl = &s->player[t];
    int j = 0;
    if (s->playing && s->tp && s->tp->moving && t < TAPE_N)   /* (recorded: then) */
        tp_rec_force = at;
    for (int k = 0; k < pl->stp_nn; k++)
        if (stp_in(keep, nk, pl->stp_note[k]))
            pl->stp_note[j++] = pl->stp_note[k];
        else
            key_in(s, t, pl->stp_note[k], 0, 0, 1, o);
    tp_rec_force = 0xFFFFFFFFu;
    pl->stp_nn = (uint8_t)j;
    pl->stp_to_off = NEVER;
    pl->stp_rat &= 0x60;                         /* (the tape's bits kept: stp_follow) */
}
static void stp_off(seq_t *s, int t, const seq_sink_t *o)
{
    stp_release(s, t, o, 0, 0, stp_at[t] + TAPE_TPS / 2u);   /* (recorded: half a step on from its start) */
}
/* a note moved by deg degrees of the scale set (bit i: pitch class key + i), its step off the scale kept (2026-11-25) */
static int stp_degree(int note, int deg, int key, uint16_t set)
{
    int dg[12], n = 0, rel, oct, pc, at = 0, j;
    for (int i = 0; i < 12; i++)
        if (set >> i & 1u)
            dg[n++] = i;
    if (!deg || n < 1)
        return note;
    rel = note - key;
    oct = rel >= 0 ? rel / 12 : -((-rel + 11) / 12);
    pc = rel - 12 * oct;
    while (at + 1 < n && dg[at + 1] <= pc)
        at++;
    j = at + deg;
    oct += j >= 0 ? j / n : -((-j + n - 1) / n);
    j -= (j >= 0 ? j / n : -((-j + n - 1) / n)) * n;
    return key + 12 * oct + dg[j] + (pc - dg[at]);
}
/* a step's notes as they sound (by the key: melodic's; ARP's Chords: each its chord) into out (16), deduplicated;
 * want: the slots' notes; fresh: those struck (not held on); r: the ratchet (a pattern's) */
static int stp_notes(seq_t *s, int t, int pos, uint8_t *want, int *nf, uint8_t *fresh, int *r, int ties_only)
{
    const uint8_t fm = t < 6 ? s->stp_fmask[t] : 0;
    int nw = 0;
    *nf = 0, *r = 1;
    for (int pk = 0; pk < SQ_NN * (SQ_FING + 1); pk++) {   /* (the step's notes, together, of its sequence or of
                                                  * each Fingers pattern held; ARP's Chords on: each its chord) */
        int p = pk / SQ_NN, k = pk % SQ_NN, note, raw, tie = 0;
        if (fm ? p >= SQ_FING || !(fm >> p & 1u) : p > 0)
            continue;
        if (fm) {
            const uint8_t *q = s->P->tape.sq_fing[t][p][pos];
            int rp = 1 + (q[0] >> 7) + 2 * (q[1] >> 7);   /* (its ratchet, 2026-12-02) */
            raw = q[k] & 127;
            if (rp > *r)
                *r = rp;
        } else {
            raw = s->P->tape.sq[t][pos][k];
            tie = raw >> 7, raw &= 127;          /* (held on from the step before: NOTE LENGTH, 2026-12-02) */
        }
        note = raw;
        if (note < 1 || (ties_only && !tie))
            continue;
        if (!fm && t < 6 && !is_drum(s, t))      /* (melodic: by its key, 2026-11-21) */
            note = clamp_note(stp_degree(note, s->stp_tr[t], s->stp_key[t], s->stp_set[t]) + s->stp_osh[t]);
        for (int c = 0; c < 4; c++) {
            int iv = (s->stp_chord >> t & 1u) && !is_drum(s, t) && t < 6 ? s->stp_civ[t][note % 12][c] : c ? -128 : 0, nn;
            if (iv == -128)
                continue;
            nn = clamp_note(note + iv);
            if (!tie && !stp_in(fresh, *nf, nn) && *nf < 16)
                fresh[(*nf)++] = (uint8_t)nn;
            if (!stp_in(want, nw, nn) && nw < 16)
                want[nw++] = (uint8_t)nn;
        }
    }
    return nw;
}
static void stp_fire(seq_t *s, int t, uint32_t i, int tape, uint32_t six, const seq_sink_t *o)   /* (i: its own count;
                                                  * six: the tape's sixteenth, for the take's time, 2026-12-02) */
{
    player_t *pl = &s->player[t];
    uint8_t want[16], fresh[16], keep[16];
    int nw, nf, r, nk = 0;
    pl->stp_pos = (uint8_t)(i % (uint32_t)stp_len());
    if (tape && t < TAPE_N)                        /* (on the tape: its notes at the sixteenth's own time) */
        stp_at[t] = six * TAPE_TPS;
    nw = stp_notes(s, t, pl->stp_pos, want, &nf, fresh, &r, 0);
    for (int j = 0; j < nw; j++)                     /* (held on: those sounding and not struck again) */
        if (!stp_in(fresh, nf, want[j]))
            keep[nk++] = want[j];
    stp_release(s, t, o, keep, nk, stp_at[t]);
    if (tape && t < TAPE_N)
        tp_rec_force = stp_at[t];
    for (int j = 0; j < nw; j++) {
        if (stp_in(pl->stp_note, pl->stp_nn, want[j]) || pl->stp_nn >= 16)
            continue;
        key_in(s, t, want[j], 1, 100, 1, o);
        pl->stp_note[pl->stp_nn++] = want[j];
    }
    tp_rec_force = 0xFFFFFFFFu;
    if (pl->stp_nn) {
        pl->stp_to_off = six_q8(s) / (2u * (uint32_t)r);
        pl->stp_rat = (uint8_t)((pl->stp_rat & 0x60) | (r > 1 ? (r - 1) << 2 | (r - 1) : 0));
    }
}
static void stp_due_off(seq_t *s, int t, const seq_sink_t *o)   /* (its note's half step over: off, held ones on;
                                                  * a ratchet's next hit) */
{
    player_t *pl = &s->player[t];
    const int left = pl->stp_rat & 3, r = (pl->stp_rat >> 2 & 3) + 1;
    if (left || (pl->stp_rat & 0x80)) {
        const uint32_t carry = pl->stp_to_off, half = six_q8(s) / (2u * (uint32_t)r);
        const int hit = r - left;                   /* (the hit next on: its index) */
        if (s->playing && s->tp && s->tp->moving && t < TAPE_N)
            tp_rec_force = stp_at[t] + (pl->stp_rat & 0x80 ? (uint32_t)(TAPE_TPS * hit) / (uint32_t)r
                                                           : (uint32_t)(TAPE_TPS * (2 * (hit - 1) + 1)) / (2u * (uint32_t)r));
        for (int k = 0; k < pl->stp_nn; k++)
            key_in(s, t, pl->stp_note[k], pl->stp_rat & 0x80 ? 1 : 0, 100, 1, o);
        tp_rec_force = 0xFFFFFFFFu;
        if (pl->stp_rat & 0x80)
            pl->stp_rat = (uint8_t)((pl->stp_rat & 0x6C) | (left - 1));
        else
            pl->stp_rat |= 0x80;
        pl->stp_to_off = carry + half;
        return;
    }
    {
        uint8_t keep[16], fresh[16];
        int nf, r2, nk = 0;
        if (pl->stp_run)                         /* (held on into the next step: kept) */
            nk = stp_notes(s, t, (int)((pl->stp_pos + 1u) % (uint32_t)stp_len()), keep, &nf, fresh, &r2, 1);
        stp_release(s, t, o, keep, nk, stp_at[t] + (uint32_t)(TAPE_TPS * (2 * r - 1)) / (2u * (uint32_t)r));
    }
}
#define STP_TAPE 0x40000000u                  /* (a tape-driven step's timer: past it, never due) */
static void stp_follow(seq_t *s, const seq_sink_t *o)
{
    for (int t = 0; t < TAPE_N && t < NTRK_RUN; t++) {
        player_t *pl = &s->player[t];
        int want = (s->stp_want >> t & 1u) != 0, tape = s->playing && s->tp;
        if (want && !pl->stp_run) {
            pl->stp_run = 1;
            pl->stp_pos = 0;
            pl->stp_i = 0;
            pl->stp_rat = tape ? 0x20 : 0;
            pl->stp_to_next = tape ? NEVER : 0;
        } else if (!want && pl->stp_run) {
            pl->stp_run = 0;
            pl->stp_to_next = NEVER;
            stp_off(s, t, o);
        } else if (pl->stp_run) {
            /* (2026-12-02) the tape's sixteenths strike it while it plays (tp_six; stp_rat 0x20), its own count goes on:
             * PLAY moves it not. Free running into the tape: a step just struck, the tape's first sixteenth not another
             * (0x40); back: the next a sixteenth after the tape's last (its timer kept past STP_TAPE meanwhile) */
            if (tape && !(pl->stp_rat & 0x20)) {
                pl->stp_rat |= 0x20;
                if (pl->stp_to_next != NEVER && pl->stp_to_next > six_q8(s) / 2u)
                    pl->stp_rat |= 0x40;
                pl->stp_to_next = NEVER;
            } else if (!tape && (pl->stp_rat & 0x20)) {
                pl->stp_rat &= (uint8_t)~0x60u;
                pl->stp_to_next = pl->stp_to_next != NEVER && pl->stp_to_next > STP_TAPE ? pl->stp_to_next - STP_TAPE : 0;
            }
        }
    }
}
static void stp_due(seq_t *s, const seq_sink_t *o)   /* the free running steps due now */
{
    for (int t = 0; t < TAPE_N && t < NTRK_RUN; t++) {
        player_t *pl = &s->player[t];
        if (pl->stp_nn && pl->stp_to_off < SEQ_DUE)
            stp_due_off(s, t, o);
        if (pl->stp_run && pl->stp_to_next < SEQ_DUE) {
            uint32_t carry = pl->stp_to_next, mbeat = s->beat_six ? s->beat_six : 4u;
            if ((s->stp_click >> t & 1u) && s->metronome && o->metro && pl->stp_i % mbeat == 0)   /* (its page's
                                                  * PLAY: the click with it, 2026-11-20) */
                o->metro(o->ctx, pl->stp_i % (uint32_t)stp_len() == 0);
            stp_fire(s, t, pl->stp_i++, 0, 0u, o);
            pl->stp_to_next = carry + six_q8(s);
        }
    }
}
static void tp_six(seq_t *s, const seq_sink_t *o)   /* the sixteenth (six_tick) */
{
    tape_rt_t *r = s->tp;
    const tape_t *P = tp_tape(s);
    uint32_t six = r->next_six, at = r->six * TAPE_TPS + TAPE_TPS;
    int disc = 0, now = r->jump_now && r->jump;
    r->jump_now = 0;
    if (r->last != TAPE_END && !now)
        while (r->sub < TAPE_TPS - 1u)            /* the last sixteenth's ticks not played yet (a clock ahead of ours) */
            tp_tick(s, o);
    if (six % tape_bar16 == 0 || now) {              /* a bar line: a jump, the loop's way round (a jump at once: here) */
        if (r->jump) {
            six = (uint32_t)(r->jump - 1u) * tape_bar16;
            r->jump = 0;
            disc = 1;
        } else if (r->ch_n && r->ch_i < r->ch_n && six == (uint32_t)r->ch_b[r->ch_i] * tape_bar16) {   /* (Scene
                                                  * Chain: the next scene, or the end) */
            if (++r->ch_i >= r->ch_n) {
                r->ch_n = 0;
                s->req_stop = 1;
                r->to_next = NEVER;
                return;
            }
            six = (uint32_t)r->ch_a[r->ch_i] * tape_bar16;
            disc = 1;
        } else if (!r->ch_n && P->loop_on && P->loop_out > P->loop_in && six == (uint32_t)P->loop_out * tape_bar16) {   /* (the
                                                  * chain plays past the loop) */
            six = (uint32_t)P->loop_in * tape_bar16;
            disc = 1;
            r->wrapped++;
        }
    }
    if (six >= (uint32_t)TAPE_BARS * tape_bar16) {   /* the tape's end */
        s->req_stop = 1;
        r->to_next = NEVER;
        return;
    }
    if (disc) {
        tp_offs_all(s, o);
        if (r->last != TAPE_END)
            tp_rec_close(s, at, 1, six * TAPE_TPS);
        r->cur = tape_lower(P, six * TAPE_TPS);
        r->chase = 1;
    }
    if (r->last != TAPE_END && r->to_next != NEVER) {   /* (the sixteenth just ended: tp_rec_now looks back into it) */
        r->prev_six = r->six;
        r->prev_age = r->to_next;
        r->prev_ok = 1;
    }
    r->six = six;
    r->next_six = six + 1u;
    r->sub = 0;
    tp_at(s, six * TAPE_TPS, o);
    for (int t = 0; t < TAPE_N && t < NTRK_RUN; t++)   /* (the step sequencer, on the tape's sixteenths) */
        if (s->player[t].stp_run) {              /* (its own count on: the tape's PLAY moves it not, 2026-12-02) */
            if (s->player[t].stp_rat & 0x40)
                s->player[t].stp_rat &= (uint8_t)~0x40u;
            else
                stp_fire(s, t, s->player[t].stp_i++, 1, six, o);
            s->player[t].stp_to_next = STP_TAPE + six_q8(s);   /* (counting on, never due: stp_follow) */
        }
    r->to_next = 0;                                  /* (the samples since the sixteenth's first tick, Q8) */
}

static uint32_t tp_until(const seq_t *s)        /* samples to the tape's next due tick (NEVER: none in this sixteenth) */
{
    const tape_rt_t *r = s->tp;
    const tape_t *P = tp_tape(s);
    uint32_t due = TAPE_END, end = r->six * TAPE_TPS + TAPE_TPS - 1u, at;
    if (!r->moving || r->to_next == NEVER || r->last == TAPE_END)
        return NEVER;
    if (r->cur < P->n)
        due = tev_time(&P->ev[r->cur]);
    if (tp_quantised(r) && r->qcur == r->cur) {   /* (quantised: the soonest played time ahead) */
        due = TAPE_END;
        for (uint32_t j = 0; j < 64u && r->cur + j < P->n; j++) {
            const tev_t *e = &P->ev[r->cur + j];
            uint32_t qt;
            if (tev_time(e) > end + TAPE_TPS / 2u)
                break;
            if (r->qfired >> j & 1u)
                continue;
            qt = tp_qtime(r, e, P->ev);
            if (qt < due)
                due = qt;
        }
    } else if (tp_quantised(r) && r->cur < P->n)
        due = 0;                      /* (a moved cursor: at once, tp_play starts its look ahead afresh) */
    for (uint32_t m = r->off_mask; m; m &= m - 1u)
        if (r->off[__builtin_ctz(m)].at < due)
            due = r->off[__builtin_ctz(m)].at;
    if (due > end)
        return NEVER;
    if (due <= r->last)
        return 0;
    at = (due - r->six * TAPE_TPS) * tp_tick_q8(s);
    return at > r->to_next ? (at - r->to_next) >> 8 : 0;
}

void seq_tape_attach(seq_t *s, tape_rt_t *rt)
{
    uint8_t *z = (uint8_t *)rt;
    for (uint32_t i = 0; i < sizeof *rt; i++)
        z[i] = 0;
    rt->to_next = NEVER;
    rt->last = TAPE_END;
    s->tp = rt;
    s->tape_mode = 1;                 /* (the field stays: The Teyp Suite always plays the tape, SEQ_TAPE) */
}

int seq_tape_drain(seq_t *s) { return seq_tape_drain_n(s, 1 << 30); }
int seq_tape_drain_n(seq_t *s, int max)
{
    tape_rt_t *r = s->tp;
    int c = 0, lost = 0;
    if (!r)
        return 0;
    while (r->qr != r->qw && max-- > 0) {
        tev_t e = r->q[r->qr];
        int p = tev_patch(&e);        /* its sound's patch (none known as it went down: the track's now) */
        if (!p && tev_trk(&e) < TAPE_N && r->prec[tev_trk(&e)] <= TAPE_NPATCH)
            p = r->prec[tev_trk(&e)];
        int other = tape_other_any(tp_tape(s), tev_trk(&e), tev_time(&e), tev_time(&e) + (e.len ? e.len : 1u), p);   /* (looked
                                                      * at before the lock: the main loop alone writes the tape) */
        uint32_t f = seq_lock ? seq_lock() : 0;
        if (other)
            tape_clear_other(tp_tape(s), tev_trk(&e), tev_time(&e), tev_time(&e) + (e.len ? e.len : 1u), p);
        {                                         /* (the same key's notes there one with it, 2026-12-04) */
            uint32_t ln = e.len, t0 = tev_time(&e);
            tape_merge_key(tp_tape(s), tev_trk(&e), e.key, &t0, &ln, (e.w & TEV_TAKE) != 0);
            e.len = (uint16_t)ln;
            e.w = (e.w & ~TEV_TIME_MASK) | t0;
        }
        if (tape_insert(tp_tape(s), tev_time(&e), tev_trk(&e), e.key, e.vel, e.len, TEV_TAKE | tev_patch_w(p)) < 0)
            lost = 1;
        else {
            /* a note recorded over a cut's bar line (it sounds across it): the cut goes,
             * the two pieces are one again (2026-11-16) */
            uint32_t t0 = tev_time(&e), t1 = t0 + (e.len ? e.len : 1u);   /* (only a note sounding over the line:
                                                      * starting before it, ending after it; 2026-11-16) */
            int l0 = (int)(t0 / TAPE_TPB) + 1, l1 = (int)((t1 - 1u) / TAPE_TPB);
            for (int l = l0 > 0 ? l0 : 1; l <= l1 && l < TAPE_BARS; l++)
                if (tape_cut_has(tp_tape(s), tev_trk(&e), l))
                    tape_cut_set(tp_tape(s), tev_trk(&e), l, 0);
            c++;
        }
        r->reseek = 1;
        if (seq_unlock)
            seq_unlock(f);
        r->qr = (uint8_t)((r->qr + 1u) % TP_Q);
    }
    if (r->lost) {
        r->lost = 0;
        lost = 1;
    }
    return lost ? -1 : c;
}

void seq_tape_edited(seq_t *s)
{
    if (s->tp)
        s->tp->reseek = 1;
}

void seq_tape_jump(seq_t *s, int bar)
{
    if (!s->tp || bar < 0 || bar >= TAPE_BARS)
        return;
    if (s->playing)
        s->tp->jump = (uint16_t)(bar + 1);
}

void seq_tape_jump_now(seq_t *s, int bar)
{
    if (!s->tp || bar < 0 || bar >= TAPE_BARS || !s->playing)
        return;
    s->tp->jump = (uint16_t)(bar + 1);
    s->tp->jump_now = 1;
}

uint32_t seq_tape_now(const seq_t *s)
{
    if (s->tp && s->playing && s->tp->last != TAPE_END) {
        const tape_rt_t *r = s->tp;
        uint32_t k = r->to_next == NEVER ? r->sub : r->to_next / tp_tick_q8(s);
        return r->six * TAPE_TPS + (k < TAPE_TPS ? k : TAPE_TPS - 1u);
    }
    return ((uint32_t)(s->P->tape.head < TAPE_BARS ? s->P->tape.head : 0) * tape_bar16 + s->P->tape.rsv0 % tape_bar16) *
           TAPE_TPS;
}

/* ------------------------------------------------------------ transport --- */


static void do_start(seq_t *s, int from_top, const seq_sink_t *o)
{
    int t;
    if (from_top) {
        int at = s->req_at;
        bar_end(s, 1, o);
        for (t = 0; t < NSEQT_RUN; t++)
            track_reset(s, t);
        s->req_at = 0;
        if (at > 0) {                 /* from a page: each track from the step it would be on, that many steps of the
                                       * track asked for in (its scale: others at other speeds, at the same time) */
            int32_t h = (int32_t)at * ts_halves(tpat(s, s->req_at_trk % NSEQT_RUN));
            for (t = 0; t < NSEQT_RUN; t++) {
                const tpat_t *tp = tpat(s, t);
                int f, e, p = (int)(h / ts_halves(tp)) % pat_len(tp);
                pat_loop(tp, &f, &e);
                if (p < f || p >= e)
                    p = f + (p - f + (e - f) * NSTEP) % (e - f);
                s->t[t].start_at = (uint8_t)(p + 1);
            }
        }
        s->bar_six = 0;
        s->bar16 = 0;
        s->meter_pos = 0;
        s->step_tick = 0;
        origins_zero(s);
        if (s->tp)
            tp_start(s);
    }
    bar_len_update(s);
    for (t = 0; t < NSEQT_RUN; t++)
        ext_arm(s, t);
    s->six_to_next = s->ext ? NEVER : 0;
    s->ext_six = 5;
    s->bar_fresh = 1;
    s->clk_to_next = 0;
    s->playing = 1;
    s->countin_six = 0;
    if (!s->rec) {
        s->count_in = 0;
        s->rec_wait = 0;
    }
    if (s->count_in || s->rec_wait) {   /* nothing moves until the count-in is over / the first key comes */
        for (t = 0; t < NSEQT_RUN; t++)
            s->t[t].to_next = NEVER;
        if (s->rec_wait)
            s->six_to_next = NEVER;
    } else {
        tracks_go(s);
        if (!s->ext && s->clock == SEQ_CLK_SEND)
            midi(o, from_top ? 0xFA : 0xFB, 0, 0);
    }
}

static void do_stop(seq_t *s, const seq_sink_t *o)
{
    int t;
    if (s->tp)
        tp_stop(s, o);
    s->playing = 0;
    s->count_in = 0;
    s->rec_wait = 0;
    for (t = 0; t < NSEQT_RUN; t++) {
        seq_trk_t *tr = &s->t[t];
        cancel_offs(s, t, o);
        tr->to_next = NEVER;
        tr->sub_to_next = NEVER;
        tr->stall = 0;
        tr->loop_on = 0;
        tr->fill_on = 0;
        kit_rt_clear(s, t);
        if (tr->bend_on) {
            tr->bend_on = 0;
            if (o->bend)
                o->bend(o->ctx, t, 0);
            tr->bend_last = 0;
        }
    }
    for (t = 0; t < NTRK_RUN; t++)
        keys_all_off(s, t, o);
    for (t = 0; t < 8; t++)
        s->rec_note[t] = 0;
    s->punch_seq = 0;
    locks_release(s, o);
    s->six_to_next = NEVER;
    if (!s->ext && s->clock == SEQ_CLK_SEND)
        midi(o, 0xFC, 0, 0);
}

/* the sixteenth: the metronome, the count-in, the bar, the fills */

static void six_tick(seq_t *s, const seq_sink_t *o)
{
    int click = s->metronome == 2 || (s->metronome == 1 && (s->rec || s->count_in || s->metro_page));
    uint32_t carry = s->six_to_next < SEQ_DUE ? s->six_to_next : 0;
    const uint32_t mbar = s->meter_six ? s->meter_six : 16u, mbeat = s->beat_six ? s->beat_six : 4u;
    if (s->count_in) {
        if (s->countin_six >= mbar) {
            s->countin_six = 0;
            s->count_in--;
        }
        if (s->count_in) {
            if (click && s->countin_six % mbeat == 0 && o->metro)
                o->metro(o->ctx, s->countin_six == 0);
            s->countin_six++;
            s->bar16 = (uint8_t)(s->countin_six & 15);
            s->six_to_next = s->ext ? NEVER : carry + six_q8(s);
            return;
        }
        tracks_go(s);                 /* the count-in is over: this sixteenth is the downbeat, recording begins */
        if (s->tp)
            s->tp->moving = 1;
        s->bar_six = 0;
        s->meter_pos = 0;
        s->bar_fresh = 1;
        s->step_tick = 0;
        origins_zero(s);
        if (!s->ext && s->clock == SEQ_CLK_SEND)
            midi(o, 0xFA, 0, 0);
    }
    if (s->bar_six >= s->bar_len)
        s->bar_six = 0;
    {
        int top = s->bar_six == 0 && !s->bar_fresh;           /* track 1's span came round */
        int line = s->step_tick && !(s->step_tick & 15u);     /* a bar line (16 sixteenths) */
        uint32_t ch = 0;
        if (song_plays(s) ? line && !s->bar_fresh : top)      /* the bar: cues, the song (its slots count bars
                                                               * of 16 sixteenths, whatever track 1's length) */
            ch = bar_end(s, 0, o);
        else if (line && s->cue < NSCENE && !s->cue_end)   /* a bar line inside a longer pattern: a scene cued
                                                            * to the bar starts here */
            ch = bar_end(s, 0, o);
        else if (line)                /* the patterns cued per track switch here, not later */
            for (int t = 0; t < NSEQT_RUN; t++)
                if (s->pcue[t] < NPATT) {
                    if (s->pcue[t] != s->ppat[t]) {
                        s->ppat[t] = s->pcue[t];
                        ch |= 1u << t;
                    }
                    s->pcue[t] = 0xFF;
                }
        if (ch)
            restart(s, ch);
    }
    s->bar_fresh = 0;
    s->bar16 = (uint8_t)(s->bar_six & 15);
    {                                                 /* the metronome, the meter's: its beats, the bar's first louder
                                                       * (the tape moving: where it is in its bar) */
        uint32_t mp = s->tp && s->tp->moving ? (s->tp->jump_now && s->tp->jump ? 0u : s->tp->next_six % mbar)
                                             : s->meter_pos % mbar;
        if (click && mp % mbeat == 0 && o->metro)
            o->metro(o->ctx, mp == 0);
        s->meter_pos = (uint8_t)((mp + 1u) % mbar);
    }
    if (s->tp && s->tp->moving)
        tp_six(s, o);
    s->bar_six++;
    s->step_tick++;
    s->six_to_next = s->ext ? NEVER : carry + six_q8(s);
}

int seq_meter_now(const seq_t *s, float *ph)
{
    const uint32_t mbar = s->meter_six ? s->meter_six : 16u, mbeat = s->beat_six ? s->beat_six : 4u;
    uint32_t q = six_q8(s), to, nx, cur;
    float fr;
    if (s->ext)
        return -1;
    if (s->playing && s->count_in)
        nx = s->countin_six, to = s->six_to_next;
    else if (s->playing)
        nx = s->meter_pos, to = s->six_to_next;
    else if (s->free_was)
        nx = s->meter_pos, to = s->free_to_next;
    else
        return -1;
    fr = to >= q ? 0.0f : 1.0f - (float)to / (float)q;
    cur = (nx + mbar - 1u) % mbar;
    *ph = ((float)(cur % mbeat) + fr) / (float)mbeat;
    return (int)(cur / mbeat);
}

/* external clock ticks: arm the sixteenth and the steps they complete */
static void ext_ticks(seq_t *s)
{
    uint32_t n = s->ext_pending;
    int t;
    s->ext_pending = 0;
    for (; n; n--) {
        if (s->ext_since > 0 && s->ext_since < SEQ_FS) {
            uint32_t q = s->ext_since << 8;
            s->ext_period = s->ext_period ? s->ext_period - (s->ext_period >> 3) + (q >> 3) : q;
            s->ext_bpm = (float)SEQ_FS * 60.0f * 256.0f / (24.0f * (float)s->ext_period);
        }
        s->ext_since = 0;
        if (!s->playing || s->rec_wait)
            continue;
        if (++s->ext_six >= 6) {
            s->ext_six = 0;
            s->six_to_next = 0;
        }
        if (s->count_in)
            continue;
        for (t = 0; t < NSEQT_RUN; t++) {
            seq_trk_t *tr = &s->t[t];
            if (++tr->ext_ticks < ext_tps(s, t))
                continue;
            tr->ext_ticks = 0;
            if (tr->to_next == NEVER) {
                int32_t off = tr->off_q8;   /* this step's own offset, never early */
                tr->to_next = off > 0 ? (uint32_t)off : 0;
            }
        }
    }
}

/* ------------------------------------------------------------- the API --- */
void seq_init(seq_t *s, patterns_t *P, uint8_t (*par)[NTP_ALL])
{
    uint32_t i;
    uint8_t *z = (uint8_t *)s;
    int t;
    for (i = 0; i < sizeof *s; i++)
        z[i] = 0;
    s->P = P;
    s->par = par;
    s->bpm = 120.0f;
    s->ext_bpm = 120.0f;
    s->clock = SEQ_CLK_INTERNAL;               /* (no clock in or out: 2026-11-14) */
    s->cue = 0xFF;
    s->req_scene = 0xFF;
    s->rng = 0x2545F491u;
    for (i = 0; i < NPUNCH_FX; i++)
        s->punch_tgt[i] = 0xFF;
    for (t = 0; t < NSEQT_RUN; t++) {
        seq_trk_t *tr = &s->t[t];
        tr->rng = 0x9E3779B9u * (uint32_t)(t + 1);
        tr->to_next = NEVER;
        tr->sub_to_next = NEVER;
        tr->st_pool_lane = 0xFF;
        tr->jump_to = 0xFF;
        tr->bq_go = 0xFF;
        s->ppat[t] = P->scene[0].pat[t] < NPATT ? P->scene[0].pat[t] : 0;
        s->pcue[t] = 0xFF;
        s->wv_rec_at[t] = 0xFF;
    }
    for (t = 0; t < NTRK_RUN; t++) {
        s->player[t].arp_to_next = NEVER;
        s->player[t].arp_to_off = NEVER;
        s->player[t].roll_to_next = NEVER;
        s->player[t].sroll_to_next = NEVER;
        s->player[t].sq_to_off = NEVER;
        s->player[t].chord[0] = 60;   /* strum's chord until keys held together set one: a major triad */
        s->player[t].chord[1] = 64;
        s->player[t].chord[2] = 67;
        s->player[t].nchord = 3;
    }
    for (i = 0; i < NLANE; i++)
        s->lrt[i].applied = LOCK_NONE;
    s->mute = P->scene[0].mute;
    for (int k = 0; k < NKITM; k++)
        s->kmute[k] = P->scene[0].kmute[k];
    s->brain_scale = BS_MAJOR;
    s->wv_ppat = (uint8_t)(P->scene[0].weave % NPATT);
    s->six_to_next = NEVER;
    s->clk_to_next = 0;
    bar_len_update(s);
}

uint32_t seq_until_event(seq_t *s, uint32_t n)
{
    uint32_t m = n, mo = NEVER, e;    /* the next event; the next off (an off may wait for an event just after it) */
    int t;
    if (s->kq_r != s->kq_w || s->req_start || s->req_cont || s->req_stop || s->req_scene != 0xFF)
        return 1;                     /* keys or requests wait: play them now */
    for (t = 0; t < NTRK_RUN; t++) {  /* the players run with the transport stopped too */
        const player_t *pl = &s->player[t];
        if (pl->arp_to_next != NEVER && (e = pl->arp_to_next >> 8) < m)
            m = e;
        if (pl->arp_to_off != NEVER && (e = pl->arp_to_off >> 8) < mo)
            mo = e;
        if (pl->roll_to_next != NEVER && (e = pl->roll_to_next >> 8) < m)
            m = e;
        if (pl->sroll_to_next != NEVER && (e = pl->sroll_to_next >> 8) < m)
            m = e;
        if (pl->sq_to_off != NEVER && (e = pl->sq_to_off >> 8) < mo)
            mo = e;
        if (pl->stp_run && pl->stp_to_next != NEVER && (e = pl->stp_to_next >> 8) < m)
            m = e;
        if (pl->stp_nn && pl->stp_to_off != NEVER && (e = pl->stp_to_off >> 8) < mo)
            mo = e;
    }
    for (t = 0; t < NSEQT_RUN; t++) {   /* (the tracks that run: pattern.h) */
        const seq_trk_t *tr = &s->t[t];
        uint32_t pend;
        for (pend = tr->off_mask; pend; pend &= pend - 1u)   /* (the pending ones: off_mask) */
            if ((e = tr->off[__builtin_ctz(pend)].off_at >> 8) < mo)
                mo = e;
    }
    if (!s->playing && s->free_was && (e = s->free_to_next >> 8) < m)   /* (the Tempo page's metronome) */
        m = e;
    if (s->playing) {
        for (t = 0; t < NSEQT_RUN; t++) {   /* (the tracks that run: pattern.h) */
            const seq_trk_t *tr = &s->t[t];
            if (tr->to_next != NEVER && (e = tr->to_next >> 8) < m)
                m = e;
            if (tr->sub_to_next != NEVER && (e = tr->sub_to_next >> 8) < m)
                m = e;
        }
        if (s->six_to_next != NEVER && (e = s->six_to_next >> 8) < m)
            m = e;
        if (s->tp && (e = tp_until(s)) < m)
            m = e;
    }
    if (mo != NEVER && mo + SEQ_NEAR < m)   /* an off on its own: on time; else it joins the event after it */
        m = mo;
    if (s->chunk_cap && m > SY_CHUNK)
        m = SY_CHUNK;
    return m ? m : 1;
}

static void dec(uint32_t *v, uint32_t dq)
{
    if (*v != NEVER)
        *v = *v > dq ? *v - dq : 0;
}

void seq_advance(seq_t *s, uint32_t k, const seq_sink_t *o)
{
    uint32_t dq = k << 8;
    int t, i, i2, guard, cap = 0;
    uint32_t m;
    hp_clock += k;                    /* (the presses' clock) */
    lane_in_call = 1;                         /* (each track's lanes made at their first use in this call: lane_mask) */
    s->ext_since += k;
    if (s->ext_pending)
        s->ext = 1;
    else if (s->ext && (s->ext_since > SEQ_FS / 2u || s->clock != SEQ_CLK_RECEIVE)) {   /* the clock gone for 0.5 s
                                                                                          (or not followed): internal */
        s->ext = 0;
        if (s->playing && !s->rec_wait) {
            for (t = 0; t < NSEQT_RUN; t++)
                if (s->t[t].to_next == NEVER && !s->count_in)
                    s->t[t].to_next = 0;
            if (s->six_to_next == NEVER)
                s->six_to_next = 0;
        }
    }
    brain_follow_par(s);
    if (s->tp) {
        tape_rt_t *r = s->tp;
        if (r->reseek) {              /* the main loop changed the tape: the cursor past what has played */
            r->reseek = 0;
            r->cur = tape_lower(tp_tape(s), r->last == TAPE_END ? r->next_six * TAPE_TPS : r->last + 1u);
        }
        if (!s->rec && r->last != TAPE_END && tp_rec_any(s))   /* the recording let go: the held notes end here */
            tp_rec_close(s, tp_rec_now(s), 0, 0);
    }
    if (s->req_stop) {
        s->req_stop = 0;
        s->req_start = s->req_cont = 0;
        s->wv_rec = 0;                /* (the recorded weaves end with the transport) */
        for (t = 0; t < NSEQT_RUN; t++)
            s->wv_left[t] = 0, s->wv_rec_at[t] = 0xFF;
        if (s->playing)
            do_stop(s, o);
        else                          /* stopped already: the players let go (hold, latched arps) */
            for (t = 0; t < NTRK_RUN; t++)
                keys_all_off(s, t, o);
    }
    if (s->req_start) {
        s->req_start = 0;
        do_start(s, 1, o);
    }
    if (s->req_cont) {
        s->req_cont = 0;
        do_start(s, 0, o);
    }
    if (s->req_scene != 0xFF) {       /* a scene now */
        uint8_t next[NSEQT];
        uint32_t ch = 0;
        int k2 = s->req_scene;
        s->req_scene = 0xFF;
        if (k2 < NSCENE) {
            scene_read(s, k2, next);
            if (o->scene)
                o->scene(o->ctx, k2);
            for (t = 0; t < NSEQT_RUN; t++)
                if (next[t] != s->ppat[t]) {
                    s->ppat[t] = next[t];
                    ch |= 1u << t;
                }
            if (ch && s->playing)
                restart(s, ch);
            else if (ch)
                bar_len_update(s);
        }
    }
    if (s->ext_pending)
        ext_ticks(s);
    players_follow_par(s, o);         /* (always: a player switched off stops its arp; it hung on the throws' TEYP_LEGACY
                                       * guard, whose own call was gone: the arp ran on for ever, 2026-11-25) */
    stp_follow(s, o);
    keys_play(s, o);
    if (TEYP_LEGACY)
    if (s->playing)                   /* a scale or length changed: back in phase */
        for (t = 0; t < NSEQT_RUN; t++)
            resync(s, t);
    /* move time */
    for (t = 0; t < NSEQT_RUN; t++) {
        seq_trk_t *tr = &s->t[t];
        dec(&tr->to_next, dq);
        dec(&tr->sub_to_next, dq);
        if (t < NTRK_RUN)
            for (m = s->ksub[t]; m; m &= m - 1u)
                dec(&s->krt[t][__builtin_ctz(m)].sub, dq);
        tr->age += dq;
        for (m = tr->off_mask; m; m &= m - 1u)   /* (the pending ones: off_mask) */
            dec(&tr->off[__builtin_ctz(m)].off_at, dq);
    }
    for (t = 0; t < NTRK_RUN; t++) {
        dec(&s->player[t].arp_to_next, dq);
        dec(&s->player[t].arp_to_off, dq);
        dec(&s->player[t].roll_to_next, dq);
        dec(&s->player[t].sroll_to_next, dq);
        dec(&s->player[t].sq_to_off, dq);
        dec(&s->player[t].stp_to_next, dq);
        dec(&s->player[t].stp_to_off, dq);
        s->player[t].sroll_left = s->player[t].sroll_left > dq ? s->player[t].sroll_left - dq : 0;
    }
    for (i = 0; i < 8; i++)
        if (s->rec_note[i])
            s->rec_age[i] += dq;
    dec(&s->six_to_next, dq);
    {                                 /* the Tempo page's metronome, stopped (2026-11-18): the meter's clicks on its own */
        int fr = !s->playing && s->metro_page && s->metronome && !s->ext;
        if (fr != s->free_was) {
            s->free_was = (uint8_t)fr;
            s->meter_pos = 0;
            s->free_to_next = 0;
        }
        if (fr && s->free_sync) {     /* (a tap: the next beat's click at once, its count kept) */
            const uint32_t mbar = s->meter_six ? s->meter_six : 16u, mbeat = s->beat_six ? s->beat_six : 4u;
            uint32_t mp = s->meter_pos % mbar, since = (mp + mbeat - 1u) % mbeat;   /* (sixteenths since the last beat
                                                  * heard, that one's 0) */
            const int recent = since * 2u < mbeat;   /* (a beat just heard: the tap is that one, 2026-12-18; a click
                                                  * now too was a double, and the bar counted on a beat too far: the
                                                  * accent too often) */
            if (recent) {                 /* (heard: that beat begins again at the tap, its first sixteenth
                                                  * whole: the next click a beat after the tap, the hopping dot on
                                                  * from the ground; the count a beat ahead held it in the air
                                                  * three sixteenths long, 2026-12-18) */
                const uint32_t b = (mp + mbar - 1u) % mbar / mbeat * mbeat;
                s->meter_pos = (uint8_t)((b + 1u) % mbar);
                s->free_to_next = six_q8(s);
            } else {
                s->meter_pos = (uint8_t)((mp + mbeat - 1u) / mbeat * mbeat % mbar);
                s->free_to_next = 0;      /* (the next beat's click at once) */
            }
        }
        s->free_sync = 0;
        if (fr) {
            dec(&s->free_to_next, dq);
            if (s->free_to_next < SEQ_DUE) {
                const uint32_t mbar = s->meter_six ? s->meter_six : 16u, mbeat = s->beat_six ? s->beat_six : 4u;
                uint32_t mp = s->meter_pos % mbar;
                if (mp % mbeat == 0 && o->metro)
                    o->metro(o->ctx, mp == 0);
                s->meter_pos = (uint8_t)((mp + 1u) % mbar);
                s->free_to_next += six_q8(s);
            }
        }
    }
    if (s->tp && s->tp->to_next != NEVER)
        s->tp->to_next += dq;         /* (the tape's: the time into its sixteenth) */
    if (!s->ext && s->clock == SEQ_CLK_SEND)     /* the clock waits for a stretch's end (its byte leaves after the render anyway):
                                       * not clamped, so a late tick keeps its lateness and the next is on time */
        s->clk_to_next -= (int32_t)dq;
    if (s->playing && !s->count_in && !s->ext && s->tp && s->tp->moving && s->tp->jump_now && s->six_to_next != NEVER)
        s->six_to_next = 0;           /* (a jump at once: its sixteenth now) */
    /* fire what is due */
    SQ_T(qf);
    for (guard = 0; guard < 8; guard++) {
        int fired = 0;
        if (s->playing && s->six_to_next < SEQ_DUE) {   /* the sixteenth first: its bar may restart tracks */
            SQ_T(q0);
            six_tick(s, o);
            SQ_ADD(0, q0);
            fired = 1;
        }
        while (s->playing && s->tp && s->tp->to_next != NEVER && tp_tick_due(s)) {
            tp_tick(s, o);
            fired = 1;
        }
        for (i2 = 0; i2 < NSEQT_RUN; i2++) {   /* the aux tracks first, then the FOLLOW track: their steps set what
                                                * the others hear (TEYP_LEGACY 0: the tape's six, in order) */
            seq_trk_t *tr;
            int src = brain_src(s), k = i2 - (NSEQT - NTRK);
            if (TEYP_LEGACY)
                t = k < 0 ? NTRK + i2 : src < 0 ? k : k == 0 ? src : k <= src ? k - 1 : k;
            else
                t = i2;
            tr = &s->t[t];
            for (m = tr->off_mask; m; ) {      /* note-offs before a new step at the same time (the pending ones,
                                                * lowest first; the mask read again past each: as the scan was) */
                i = __builtin_ctz(m);
                if (tr->off[i].off_at < SEQ_DUE) {
                    fire_off(s, t, &tr->off[i], o);
                    fired = 1;
                }
                m = tr->off_mask & ~((2u << i) - 1u);
            }
            if (!s->playing)
                continue;
            if (tr->to_next < SEQ_DUE) {
                SQ_T(q1);
                fire_step(s, t, o);
                SQ_ADD(1, q1);
                fired = 1;
            }
            if (tr->sub_to_next < SEQ_DUE) {
                SQ_T(q2);
                fire_sub(s, t, o);
                SQ_ADD(2, q2);
                fired = 1;
            }
        }
        for (t = 0; t < NTRK_RUN; t++) {
            player_t *pl = &s->player[t];
            if (pl->arp_to_off < SEQ_DUE) {
                arp_off(s, t, o);
                fired = 1;
            }
            if (pl->sq_to_off < SEQ_DUE) {     /* a step's notes end (before the arp's next note) */
                step_arp_end(s, t, o);
                fired = 1;
            }
            if (pl->arp_to_next < SEQ_DUE) {
                s->quiet = pl->quiet && pl->nheld;   /* keys from MIDI in: the arp's notes stay in (a step's go out) */
                arp_fire(s, t, o);
                s->quiet = 0;
                fired = 1;
            }
            if (pl->roll_to_next < SEQ_DUE) {
                s->quiet = pl->quiet;        /* (the maestro's roll: always a key's) */
                roll_fire(s, t, o);
                s->quiet = 0;
                fired = 1;
            }
            if (pl->sroll_to_next < SEQ_DUE) {
                step_roll_fire(s, t, o);
                fired = 1;
            }
            if ((pl->stp_nn && pl->stp_to_off < SEQ_DUE) || (pl->stp_run && pl->stp_to_next < SEQ_DUE)) {
                fired = 1;                       /* (the step sequencer's, free running) */
            }
        }
        if (fired)
            stp_due(s, o);
        if (!fired)
            break;
    }
    SQ_ADD(6, qf);
    if (s->playing && !s->ext && s->clock == SEQ_CLK_SEND && s->clk_to_next < (int32_t)SEQ_DUE) {
        midi(o, 0xF8, 0, 0);
        s->clk_to_next += (int32_t)(six_q8(s) / 6u);   /* 24 ppqn */
    }
    /* the smooth things: bends (each stretch: the synth glides them across its chunks) and lock ramps (each chunk) */
    for (t = 0; t < NSEQT_RUN; t++)
        bend_tick(s, t, k, o);
    cap |= locks_tick(s, k, o);
    lane_masks_ok = lane_in_call = 0;
    if (TEYP_LEGACY)
    s->chunk_cap = (uint8_t)cap;
    if (!s->playing && !s->ext)
        s->clk_to_next = 0;
}

/* the players' notes due now (a key's first: an arp aligned to now, a roll's first note): seq_advance's own loop,
 * the players only */
static void players_due(seq_t *s, const seq_sink_t *o)
{
    for (int t = 0; t < NTRK_RUN; t++) {
        player_t *pl = &s->player[t];
        if (pl->arp_to_off < SEQ_DUE)
            arp_off(s, t, o);
        if (pl->sq_to_off < SEQ_DUE)
            step_arp_end(s, t, o);
        if (pl->arp_to_next < SEQ_DUE) {
            s->quiet = pl->quiet && pl->nheld;
            arp_fire(s, t, o);
            s->quiet = 0;
        }
        if (pl->roll_to_next < SEQ_DUE) {
            s->quiet = pl->quiet;
            roll_fire(s, t, o);
            s->quiet = 0;
        }
        if (pl->sroll_to_next < SEQ_DUE)
            step_roll_fire(s, t, o);
    }
    stp_due(s, o);
}

void seq_keys_live(seq_t *s, uint32_t lead, const seq_sink_t *o)
{
    if (s->kq_r == s->kq_w)
        return;
    s->live_lead = lead;
    keys_play(s, o);
    players_due(s, o);
    s->live_lead = 0;
}

void seq_start(seq_t *s, int from_start)
{
    s->req_at = 0;
    if (from_start)
        s->req_start = 1;
    else
        s->req_cont = 1;
}
void seq_stop(seq_t *s) { s->req_stop = 1; }
void seq_continue(seq_t *s) { s->req_cont = 1; }
void seq_ext_clock(seq_t *s)
{
    if (s->clock == SEQ_CLK_RECEIVE)
        s->ext_pending++;
}

void seq_cue_scene(seq_t *s, int scene, int at_end)
{
    if (scene < 0 || scene >= NSCENE)
        return;
    if (s->playing) {
        s->cue_end = (uint8_t)(at_end != 0);
        s->cue = scene == s->scene ? 0xFF : (uint8_t)scene;   /* the scene playing: no cue */
    } else
        s->req_scene = (uint8_t)scene;
}


void seq_set_scene(seq_t *s, int scene)
{
    if (scene >= 0 && scene < NSCENE)
        s->req_scene = (uint8_t)scene;
}


void seq_key(seq_t *s, int trk, int note, int on, int vel) { key_queue(s, KQ_KEY, trk, note, on, vel); }
void seq_key_midi(seq_t *s, int trk, int note, int on, int vel) { key_queue(s, KQ_MIDI, trk, note, on, vel); }
void seq_key_all_off(seq_t *s, int trk) { key_queue(s, KQ_ALLOFF, trk, 0, 0, 0); }
void seq_key_live_off(seq_t *s, int trk) { key_queue(s, KQ_LIVEOFF, trk, 0, 0, 0); }
void seq_midi_notes_off(seq_t *s) { key_queue(s, KQ_FLUSH, 0, 0, 0, 0); }



void seq_rec(seq_t *s, int on)
{
    if (!on && s->tp)
        s->tp->ncct = 0;              /* (the take's knob moves recorded: from here they play) */
    s->rec = (uint8_t)(on != 0);
    s->rec_wait = (uint8_t)(on == 2 && !s->playing);
}


/* the tape: the move at the time heard, over the take's own path since its last move (the old moves there go) */
static void tp_rec_cc(seq_t *s, int trk, int param, int val)
{
    tape_rt_t *r = s->tp;
    uint32_t f, T;
    int i;
    if (!r || param < 0 || (param >= NTP && !is_kbend(param) && !is_pfx(param)))
        return;
    f = seq_lock ? seq_lock() : 0;
    if (tp_can_rec(s, trk)) {
        T = tp_rec_now(s);
        for (i = 0; i < r->ncct && !(r->cct[i].trk == trk && r->cct[i].param == cc_kind(param)); i++)
            ;
        if (i == r->ncct && i < TP_CCT) {    /* (its first move in this take: the tape's hold on it let go) */
            r->cct[i].trk = (uint8_t)trk;
            r->cct[i].param = (uint16_t)cc_kind(param);
            r->cct[i].at = T;
            r->cct[i].rel = 1;
            r->cct[i].pass = r->wrapped;
            r->ncct = (uint8_t)(i + 1);
        }
        if (i < r->ncct) {
            if (is_kbend(param)) {       /* a bend: the old ones at every speed, a sixteenth either side (played
                                          * again over one, the new one replaces it) */
                uint32_t a = r->cct[i].at <= T ? r->cct[i].at : T, w = TAPE_TPS;
                for (int k = 0; k < 2 * NBEND_MS; k++)
                    tape_cc_clear(tp_tape(s), trk, TP_KBEND + k, a > w ? a - w : 0u, T + w);
            }
            else {
                tape_cc_clear(tp_tape(s), trk, param, r->cct[i].at <= T ? r->cct[i].at : T, T);
                if (r->cct[i].pass == r->wrapped && T > r->cct[i].at)   /* (this take's moves after its last one:
                                                  * a loop's pass before, played over now, 2026-11-20) */
                    tape_cc_clear_take(tp_tape(s), trk, param, r->cct[i].at + 1u, T);
            }
            r->cct[i].at = T;
            r->cct[i].pass = r->wrapped;
        }
        if (tape_insert(tp_tape(s), T, trk, 0, val > (int)TEV_CC_MAX ? (int)TEV_CC_MAX : val, (uint32_t)param,
                        TEV_TAKE | TEV_CC) < 0)
            r->lost = 1;
        r->reseek = 1;
    }
    if (seq_unlock)
        seq_unlock(f);
}

void seq_tape_take(seq_t *s)
{
    if (s->tp) {
        s->tp->ncct = 0;
        for (int t = 0; t < TAPE_N; t++)
            s->tp->prec[t] = 0;       /* (the sound as the take starts: its patch found again) */
    }
}

/* CAPTURE: the kept notes of the last eight bars onto the tape (through the recording's queue, as many as it takes
 * now; called again till it returns 0: none left). -1 nothing kept */
int seq_capture(seq_t *s, int start)
{
    tape_rt_t *r = s->tp;
    uint32_t now, from;
    if (!r || cap_trk >= TAPE_N)
        return -1;
    if (start) {
        if (!cap_cnt)
            return -1;
        cap_out = cap_cnt;
    }
    now = tp_rec_now(s);
    from = now > 8u * TAPE_TPB ? now - 8u * TAPE_TPB : 0u;
    while (cap_out) {
        int i = (int)((cap_w + CAP_N - cap_out) % CAP_N);
        uint8_t n = (uint8_t)((r->qw + 1u) % TP_Q);
        if (n == r->qr)
            return 1;                 /* (the queue full: the rest next time) */
        cap_out--;
        if (cap_n[i].at < from)
            continue;                 /* (older than eight bars) */
        tp_rec_push(s, cap_trk, cap_n[i].key, cap_n[i].vel, cap_n[i].at, cap_n[i].end, 0);
    }
    cap_cnt = 0;
    return 0;
}
void seq_rec_knob(seq_t *s, int trk, int param, int val)
{
    tp_rec_cc(s, trk, param, val);    /* the tape: the knob's move recorded on it */
}

/* recording, a knob on the screen with moves on the tape, not turned (2026-11-20): its value as it stands goes over the
 * old moves as the take passes them (a held knob is "this value from here"): the first call records it as a move,
 * the next ones clear the old moves up to now */
void seq_rec_hold(seq_t *s, int trk, int param, int val)
{
    tape_rt_t *r = s->tp;
    uint32_t f, T;
    int i;
    if (!r || param < 0 || param >= NTP)
        return;
    for (i = 0; i < r->ncct && !(r->cct[i].trk == trk && r->cct[i].param == cc_kind(param)); i++)
        ;
    if (i == r->ncct) {
        tp_rec_cc(s, trk, param, val);
        return;
    }
    f = seq_lock ? seq_lock() : 0;
    if (tp_can_rec(s, trk)) {
        T = tp_rec_now(s);
        int same = r->cct[i].pass == r->wrapped;
        if (T > r->cct[i].at && (same ? tape_cc_clear_take : tape_cc_clear)(tp_tape(s), trk, param, r->cct[i].at + 1u,
                                                                           T) > 0)
            r->reseek = 1;                       /* (in the same pass: the take's own moves after its last one too,
                                                  * a loop's pass before, 2026-11-20) */
        if (T < r->cct[i].at && !same) {      /* the loop came round (2026-11-20): from its start, the old moves there gone and
                                      * the value held set at it (a move left at the loop's start played it again
                                      * every pass) */
            tape_t *P = tp_tape(s);
            uint32_t ls = P->loop_on && P->loop_out > P->loop_in ? (uint32_t)P->loop_in * TAPE_TPB : 0u;
            if (T >= ls) {
                int have = 0;
                if (tape_cc_clear_take(P, trk, param, ls, T) > 0)   /* (the pass before's moves too) */
                    r->reseek = 1;
                for (uint32_t k = tape_lower(P, ls); k < P->n && tev_time(&P->ev[k]) == ls && !have; k++)
                    have = tev_cc(&P->ev[k]) && tev_trk(&P->ev[k]) == trk && P->ev[k].len == (uint16_t)param;
                if (!have) {
                    if (tape_insert(P, ls, trk, 0, val > (int)TEV_CC_MAX ? (int)TEV_CC_MAX : val, (uint32_t)param,
                                    TEV_TAKE | TEV_CC) < 0)
                        r->lost = 1;
                    r->reseek = 1;
                }
            }
        }
        if (same ? T > r->cct[i].at : T < r->cct[i].at) {   /* (just after the loop came round the time heard can still be
                                                  * the pass before's end: then the pass waits for its own time) */
            r->cct[i].at = T;
            r->cct[i].pass = r->wrapped;
        }
    }
    if (seq_unlock)
        seq_unlock(f);
}



