/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite's tape: the plain-data side of tape.h (main loop; the caller locks the interrupt out around a change). */
#include "tape.h"
uint8_t tape_bar16 = 16;

static void zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

#define TK_OFF 8                                     /* (the bits' start in tape 6's patch room: "KP", then 32 bytes a
                                                      * tape) */
static void keep_init(tape_t *T)
{
    uint8_t *k = &T->patch[TAPE_N][0][0];
    if (k[0] == 'K' && k[1] == 'P')
        return;
    zero(k, sizeof T->patch[TAPE_N]);
    k[0] = 'K', k[1] = 'P';
}
int tape_keep_has(const tape_t *T, int trk, int bar)
{
    const uint8_t *k = &T->patch[TAPE_N][0][0];
    return k[0] == 'K' && k[1] == 'P' && trk >= 0 && trk < TAPE_N && bar >= 0 && bar < TAPE_BARS &&
           (k[TK_OFF + trk * (TAPE_BARS / 8) + (bar >> 3)] >> (bar & 7) & 1u);
}
void tape_keep_set(tape_t *T, int trk, int bar, int on)
{
    uint8_t *k = &T->patch[TAPE_N][0][0];
    if (trk < 0 || trk >= TAPE_N || bar < 0 || bar >= TAPE_BARS)
        return;
    keep_init(T);
    k += TK_OFF + trk * (TAPE_BARS / 8) + (bar >> 3);
    *k = (uint8_t)(on ? *k | 1u << (bar & 7) : *k & ~(1u << (bar & 7)));
}
void tape_init(tape_t *T)
{
    zero(T, sizeof *T);
    keep_init(T);
    T->loop_in = 0;
    T->loop_out = 4;
}

uint32_t tape_lower(const tape_t *T, uint32_t time)
{
    uint32_t lo = 0, hi = T->n;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2u;
        if (tev_time(&T->ev[mid]) < time)
            lo = mid + 1u;
        else
            hi = mid;
    }
    return lo;
}

static uint32_t tape_upper(const tape_t *T, uint32_t time)   /* the first event after time */
{
    uint32_t lo = 0, hi = T->n;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2u;
        if (tev_time(&T->ev[mid]) <= time)
            lo = mid + 1u;
        else
            hi = mid;
    }
    return lo;
}

void tape_check(tape_t *T)
{
    uint32_t i, j, n;
    T->sq_on &= (uint8_t)((1u << TAPE_N) - 1u);   /* (the step sequencer's: tapes, notes) */
    for (i = 0; i < TAPE_TRK * SQ_MAX * SQ_NN; i++)   /* (0x80 | note: a note held on, NOTE LENGTH, 2026-12-02) */
        if (!(((uint8_t *)T->sq)[i] & 127u))
            ((uint8_t *)T->sq)[i] = 0;
    for (i = 0; i < TAPE_TRK; i++)                   /* (Fingers: its mode, its patterns' notes) */
        if (T->sq_mode[i] > SQ_FING)
            T->sq_mode[i] = 0;
    for (i = 0; i < TAPE_TRK * SQ_FING * SQ_MAX * SQ_NN; i++)   /* (bit 7 of a step's slots 0, 1: its ratchet,
                                                      * 2026-12-02) */
        if (i % SQ_NN >= 2 && ((uint8_t *)T->sq_fing)[i] > 127u)
            ((uint8_t *)T->sq_fing)[i] = 0;
    if (T->n > TAPE_NEV)
        T->n = TAPE_NEV;
    for (i = j = 0; i < T->n; i++) {                 /* the impossible ones out */
        tev_t e = T->ev[i];
        if (tev_time(&e) >= TAPE_END || tev_trk(&e) >= TAPE_N)
            continue;
        if (tev_cc(&e)) {                            /* a knob's move: a parameter, a value */
            if (e.len >= 512u || e.vel > TEV_CC_MAX)
                continue;
            e.key = 0;
        } else {
            if (!e.key || e.key > 127 || !e.vel || !e.len)
                continue;
            e.vel = e.vel > 127 ? 127 : e.vel;
        }
        e.w &= TEV_TIME_MASK | 7u << 24 | TEV_TAKE | TEV_CC | (tev_cc(&e) ? 0u : TEV_PATCH);
        if (tev_patch(&e) && T->patch[tev_trk(&e)][tev_patch(&e) - 1][0] != 1u)
            e.w &= ~TEV_PATCH;                       /* (a patch not there: the track's sound) */
        T->ev[j++] = e;
    }
    T->n = (uint16_t)j;
    n = j;
    for (i = 1; i < n; i++) {                        /* sorted (a saved tape is: this costs a pass) */
        tev_t e = T->ev[i];
        for (j = i; j > 0 && tev_time(&T->ev[j - 1]) > tev_time(&e); j--)
            T->ev[j] = T->ev[j - 1];
        T->ev[j] = e;
    }
    if (T->loop_out > TAPE_BARS)
        T->loop_out = TAPE_BARS;
    if (T->loop_in >= TAPE_BARS)
        T->loop_in = TAPE_BARS - 1u;
    if (T->loop_in >= T->loop_out)
        T->loop_out = (uint16_t)(T->loop_in + 1u);
    if (T->head >= TAPE_BARS)
        T->head = 0;
    if (T->memo > TAPE_BARS)
        T->memo = 0;
    T->loop_on = T->loop_on ? 1 : 0;
    for (i = 0; i < TAPE_TRK; i++)
        T->cut[i][0] &= ~1u;                         /* (no cut at the tape's start) */
    keep_init(T);                                    /* (an old song: tape 6's patches cleared, no paper kept) */
}

int tape_insert(tape_t *T, uint32_t time, int trk, int key, int vel, uint32_t len, uint32_t flags)
{
    uint32_t i, k;
    int cc = (flags & TEV_CC) != 0;
    if (T->n >= TAPE_NEV || time >= TAPE_END || (!cc && (key < 1 || key > 127)) || (cc && len >= 512u))
        return -1;
    k = tape_upper(T, time);                        /* after the events at the same time: in the order played */
    i = T->n;                                        /* (the later ones up one, a block at once: the lock held briefly,
                                                      * 2026-11-20) */
    if (i > k) {                                     /* (whole events, backwards: overlapping; a byte at a time
                                                      * took the lock long enough on a full tape that a recorded chord's
                                                      * notes crackled, 2026-11-28) */
        uint32_t *d = (uint32_t *)(void *)&T->ev[k];
        for (uint32_t w = (i - k) * 2u; w > 0; w--)
            d[w + 1u] = d[w - 1u];
    }
    if (cc) {
        T->ev[k].w = tev_w(time, trk) | (flags & (TEV_TAKE | TEV_CC));
        T->ev[k].len = (uint16_t)len;
        T->ev[k].key = 0;
        T->ev[k].vel = (uint8_t)(vel < 0 ? 0 : vel > (int)TEV_CC_MAX ? (int)TEV_CC_MAX : vel);
        T->n++;
        return (int)k;
    }
    if (time + len > TAPE_END)
        len = TAPE_END - time;
    T->ev[k].w = tev_w(time, trk) | (flags & (TEV_TAKE | TEV_PATCH));
    T->ev[k].len = (uint16_t)(len < 1 ? 1 : len > TAPE_LEN_MAX ? TAPE_LEN_MAX : len);
    T->ev[k].key = (uint8_t)key;
    T->ev[k].vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
    T->n++;
    return (int)k;
}

int tape_other_any(const tape_t *T, int trk, uint32_t a, uint32_t b, int patch)   /* (read only: whether
                                                      * tape_clear_other has something to clear) */
{
    for (uint32_t i = 0; i < T->n && tev_time(&T->ev[i]) < b; i++) {
        const tev_t *e = &T->ev[i];
        if (!tev_cc(e) && tev_trk(e) == trk && tev_patch(e) != patch && tev_end(e) > a)
            return 1;
    }
    return 0;
}
void tape_merge_key(tape_t *T, int trk, int key, uint32_t *t0p, uint32_t *len, int cont)
{
    uint32_t t0 = *t0p, b1 = t0 + (*len ? *len : 1u), i, j;
    for (i = j = 0; i < T->n; i++) {
        tev_t *e = &T->ev[i];
        if (!tev_cc(e) && tev_trk(e) == trk && e->key == key && tev_time(e) < b1 && tev_end(e) > t0) {
            const uint32_t a0 = tev_time(e), a1 = tev_end(e);
            if (cont) {                              /* (a held note's piece past the loop's end: one with it) */
                if (a0 < t0)
                    t0 = a0;
                if (a1 > b1)
                    b1 = a1;
                continue;
            }
            if (a0 < t0) {                           /* earlier: it ends where this begins, this to the later end */
                e->len = (uint16_t)(t0 - a0);
                if (a1 > b1)
                    b1 = a1;
            } else if (a0 == t0) {                   /* with it: gone, its end kept */
                if (a1 > b1)
                    b1 = a1;
                continue;
            } else {                                 /* later: this ends where it begins, it to the later end */
                const uint32_t m = a1 > b1 ? a1 : b1;
                e->len = (uint16_t)(m - a0 > TAPE_LEN_MAX ? TAPE_LEN_MAX : m - a0);
                b1 = a0;
            }
        }
        if (j != i)
            T->ev[j] = T->ev[i];
        j++;
    }
    T->n = (uint16_t)j;
    *t0p = t0;
    b1 -= t0;
    *len = b1 > TAPE_LEN_MAX ? TAPE_LEN_MAX : b1 < 1u ? 1u : b1;
}
int tape_cc_any(const tape_t *T, int trk, int param, uint32_t a, uint32_t b, int take)   /* (read only: whether
                                                      * tape_cc_clear / _take has something to clear) */
{
    for (uint32_t i = tape_lower(T, a); i < T->n && tev_time(&T->ev[i]) <= b; i++) {
        const tev_t *e = &T->ev[i];
        if (tev_cc(e) && (take || !(e->w & TEV_TAKE)) && tev_trk(e) == trk && e->len == (uint16_t)param)
            return 1;
    }
    return 0;
}
int tape_clear_other(tape_t *T, int trk, uint32_t a, uint32_t b, int patch)
{
    uint32_t i, j;
    int c = 0;
    if (!tape_other_any(T, trk, a, b, patch))
        return 0;
    for (i = j = 0; i < T->n; i++) {
        const tev_t *e = &T->ev[i];
        if (!tev_cc(e) && tev_trk(e) == trk && tev_patch(e) != patch && tev_time(e) < b && tev_end(e) > a) {
            c++;
            continue;
        }
        if (j != i)
            T->ev[j] = T->ev[i];
        j++;
    }
    T->n = (uint16_t)j;
    return c;
}

int tape_track_events(const tape_t *T, int trk)
{
    int c = 0;
    for (uint32_t i = 0; i < T->n; i++)
        c += tev_trk(&T->ev[i]) == trk;
    return c;
}

int tape_track_ccs(const tape_t *T, int trk)
{
    int c = 0;
    for (uint32_t i = 0; i < T->n; i++)
        c += tev_trk(&T->ev[i]) == trk && tev_cc(&T->ev[i]);
    return c;
}

static int cc_clear(tape_t *T, int trk, int param, uint32_t a, uint32_t b, uint32_t keep)
{
    uint32_t i, j;
    int c = 0;
    if (!tape_cc_any(T, trk, param, a, b, keep == 0u))   /* (nothing there: no pass over the whole tape) */
        return 0;
    for (i = j = 0; i < T->n; i++) {
        const tev_t *e = &T->ev[i];
        if (tev_cc(e) && !(e->w & keep) && tev_trk(e) == trk && e->len == (uint16_t)param && tev_time(e) >= a &&
            tev_time(e) <= b) {
            c++;
            continue;
        }
        if (j != i)
            T->ev[j] = T->ev[i];
        j++;
    }
    T->n = (uint16_t)j;
    return c;
}
int tape_cc_clear(tape_t *T, int trk, int param, uint32_t a, uint32_t b) { return cc_clear(T, trk, param, a, b, TEV_TAKE); }
int tape_cc_clear_take(tape_t *T, int trk, int param, uint32_t a, uint32_t b) { return cc_clear(T, trk, param, a, b, 0u); }

uint32_t tape_last_bar(const tape_t *T)
{
    uint32_t end = 0;
    for (uint32_t i = 0; i < T->n; i++)
        if (tev_end(&T->ev[i]) > end)
            end = tev_end(&T->ev[i]);
    return (end + TAPE_TPB - 1u) / TAPE_TPB;
}

static uint32_t trk_last_bar(const tape_t *T, int trk)
{
    uint32_t end = 0;
    for (uint32_t i = 0; i < T->n; i++)
        if (tev_trk(&T->ev[i]) == trk && tev_end(&T->ev[i]) > end)
            end = tev_end(&T->ev[i]);
    return (end + TAPE_TPB - 1u) / TAPE_TPB;
}

int tape_bar_has(const tape_t *T, int trk, int bar)
{
    uint32_t a = (uint32_t)bar * TAPE_TPB, i;
    for (i = tape_lower(T, a); i < T->n && tev_time(&T->ev[i]) < a + TAPE_TPB; i++)
        if (tev_trk(&T->ev[i]) == trk && !tev_cc(&T->ev[i]))
            return 1;
    return 0;
}

static void bars_clamp(int *a, int *b)
{
    if (*a < 0)
        *a = 0;
    if (*b > TAPE_BARS)
        *b = TAPE_BARS;
}

/* the events erase would take away (notes starting in a .. b) */
static uint32_t erase_count(const tape_t *T, int trk, uint32_t A, uint32_t B)
{
    uint32_t i, c = 0;
    for (i = tape_lower(T, A); i < T->n && tev_time(&T->ev[i]) < B; i++)
        c += tev_trk(&T->ev[i]) == trk;
    return c;
}

int tape_erase(tape_t *T, int trk, int a, int b)
{
    uint32_t A, B, i, j, c = 0;
    bars_clamp(&a, &b);
    if (a >= b)
        return 0;
    A = (uint32_t)a * TAPE_TPB;
    B = (uint32_t)b * TAPE_TPB;
    for (i = j = 0; i < T->n; i++) {
        tev_t *e = &T->ev[i];
        uint32_t s = tev_time(e);
        if (tev_trk(e) == trk) {
            if (s >= A && s < B) {
                c++;
                continue;                            /* starts inside: gone */
            }
            if (s < A && tev_end(e) > A && !tev_cc(e))   /* runs into it: cut at the piece's start */
                e->len = (uint16_t)(A - s);
        }
        if (j != i)
            T->ev[j] = *e;
        j++;
    }
    T->n = (uint16_t)j;
    return (int)c;
}

int tape_lift(tape_t *T, int trk, int a, int b, tape_clip_t *C)
{
    uint32_t A, B, i, n = 0;
    bars_clamp(&a, &b);
    if (a >= b)
        return 0;
    A = (uint32_t)a * TAPE_TPB;
    B = (uint32_t)b * TAPE_TPB;
    if (erase_count(T, trk, A, B) > TAPE_CLIP)
        return -1;
    for (i = tape_lower(T, A); i < T->n && tev_time(&T->ev[i]) < B; i++) {
        const tev_t *e = &T->ev[i];
        uint32_t s = tev_time(e), len = e->len;
        if (tev_trk(e) != trk)
            continue;
        if (s + len > B && !tev_cc(e))               /* (cut at the piece's end) */
            len = B - s;
        C->ev[n].w = tev_w(s - A, trk) | (e->w & (TEV_CC | TEV_PATCH));
        C->ev[n].len = (uint16_t)len;
        C->ev[n].key = e->key;
        C->ev[n].vel = e->vel;
        n++;
    }
    C->n = (uint16_t)n;
    C->bars = (uint16_t)(b - a);
    C->all = 0;
    tape_erase(T, trk, a, b);
    return (int)n;
}

int tape_lift_all(tape_t *T, int a, int b, tape_clip_t *C)
{
    uint32_t A, B, i, n = 0, c = 0;
    bars_clamp(&a, &b);
    if (a >= b)
        return 0;
    A = (uint32_t)a * TAPE_TPB;
    B = (uint32_t)b * TAPE_TPB;
    for (int k = 0; k < TAPE_TRK; k++)
        c += erase_count(T, k, A, B);
    if (c > TAPE_CLIP)
        return -1;
    for (i = tape_lower(T, A); i < T->n && tev_time(&T->ev[i]) < B; i++) {
        const tev_t *e = &T->ev[i];
        uint32_t s = tev_time(e), len = e->len;
        if (s + len > B && !tev_cc(e))
            len = B - s;
        C->ev[n].w = tev_w(s - A, tev_trk(e)) | (e->w & (TEV_CC | TEV_PATCH));
        C->ev[n].len = (uint16_t)len;
        C->ev[n].key = e->key;
        C->ev[n].vel = e->vel;
        n++;
    }
    C->n = (uint16_t)n;
    C->bars = (uint16_t)(b - a);
    C->all = 1;
    for (int k = 0; k < TAPE_TRK; k++)
        tape_erase(T, k, a, b);
    return (int)n;
}

/* the clipboard over bars at .. at + its bars: onto track trk, or (an all-tracks clipboard) each event onto its own;
 * merged with what is there (nothing erased) */
int tape_drop(tape_t *T, int trk, int at, const tape_clip_t *C, int tpatch)
{
    uint32_t AT, B, m = 0, i, w, r, k, gone = 0;
    int b = at + C->bars;
    uint8_t to[TAPE_TRK][TAPE_NPATCH + 1];          /* a piece onto another track: its patches, that track's */
    if (!C->bars || at < 0 || at >= TAPE_BARS)
        return 0;
    if (b > TAPE_BARS)
        b = TAPE_BARS;
    AT = (uint32_t)at * TAPE_TPB;
    B = (uint32_t)b * TAPE_TPB;
    for (i = 0; i < C->n; i++)                       /* the clipboard's events that land on the tape */
        m += AT + tev_time(&C->ev[i]) < B;
    (void)gone;                                      /* (merged: what is there stays, the clipboard's notes join it) */
    if (T->n + m > TAPE_NEV)
        return -1;
    /* a piece lifted off one track, dropped onto another: its notes' patches given to that one (the same sound, its
     * own patch there); none free there: the note keeps the track's sound */
    for (int t = 0; t < TAPE_TRK; t++)
        for (int p = 0; p <= TAPE_NPATCH; p++)
            to[t][p] = (uint8_t)(C->all || t == trk ? p : 0xFFu);
    for (i = 0; i < m; i++) {
        const tev_t *c = &C->ev[i];
        int s = tev_trk(c), p = tev_patch(c);
        if (s < TAPE_TRK && !tev_cc(c) && to[s][p] == 0xFFu)   /* (onto another track: only the notes, its sound
                                                  * that track's own, tpatch; 2026-11-19) */
            to[s][p] = (uint8_t)(tpatch >= 0 ? tpatch : !p ? 0 : T->patch[s][p - 1][0] == 1u ? tape_patch_add(T, trk, T->patch[s][p - 1], C) : 0);
    }
    /* merged from the back: the tape's events and the clipboard's (both sorted), into n + m */
    w = T->n + m;
    r = T->n;
    k = m;                                           /* (the clipboard's first m land: they are its earliest) */
    while (k) {
        const tev_t *c = &C->ev[k - 1];
        uint32_t ct = AT + tev_time(c);
        if (r && tev_time(&T->ev[r - 1]) > ct) {
            T->ev[--w] = T->ev[--r];
            continue;
        }
        w--;
        T->ev[w].w = tev_w(ct, C->all ? tev_trk(c) : trk) | (c->w & TEV_CC);
        if (!tev_cc(c) && tev_trk(c) < TAPE_TRK && to[tev_trk(c)][tev_patch(c)] != 0xFFu)
            T->ev[w].w |= tev_patch_w(to[tev_trk(c)][tev_patch(c)]);
        T->ev[w].len = (uint16_t)(tev_cc(c) || ct + c->len <= B ? c->len : B - ct);
        T->ev[w].key = c->key;
        T->ev[w].vel = c->vel;
        k--;
    }
    T->n = (uint16_t)(T->n + m);
    return (int)m;
}

int tape_insert_bar(tape_t *T, int bar)
{
    uint32_t A, LAST = TAPE_END - TAPE_TPB, i, j;
    int lost = 0;
    if (bar < 0 || bar >= TAPE_BARS)
        return 0;
    A = (uint32_t)bar * TAPE_TPB;
    for (i = j = 0; i < T->n; i++) {
        tev_t e = T->ev[i];
        uint32_t s = tev_time(&e);
        if (s >= A) {
            if (s >= LAST) {                         /* (the tape's last bar: off its end) */
                lost++;
                continue;
            }
            s += TAPE_TPB;
            e.w = (e.w & ~TEV_TIME_MASK) | s;
        }
        if (!tev_cc(&e) && s + e.len > TAPE_END)
            e.len = (uint16_t)(TAPE_END - s);
        T->ev[j++] = e;
    }
    T->n = (uint16_t)j;
    for (int k = 0; k < TAPE_TRK; k++) {
        for (int l = TAPE_BARS - 1; l > bar; l--) {
            tape_cut_set(T, k, l, tape_cut_has(T, k, l - 1));
            tape_keep_set(T, k, l, tape_keep_has(T, k, l - 1));   /* (kept paper moves with it, 2026-12-13) */
        }
        /* (the cut at bar itself stays: tape_cut_has(bar) unchanged) */
    }
    if (T->memo && T->memo - 1 >= bar && T->memo < TAPE_BARS)
        T->memo++;
    return lost;
}

static void tape_sort(tape_t *T)                     /* (by time, stable: after one track moved) */
{
    for (uint32_t i = 1; i < T->n; i++) {
        tev_t e = T->ev[i];
        uint32_t j = i;
        while (j > 0 && tev_time(&T->ev[j - 1]) > tev_time(&e)) {
            T->ev[j] = T->ev[j - 1];
            j--;
        }
        T->ev[j] = e;
    }
}
int tape_insert_bar_trk(tape_t *T, int trk, int bar)
{
    uint32_t A, LAST = TAPE_END - TAPE_TPB, i, j;
    int lost = 0;
    if (bar < 0 || bar >= TAPE_BARS || trk < 0 || trk >= TAPE_TRK)
        return 0;
    A = (uint32_t)bar * TAPE_TPB;
    for (i = j = 0; i < T->n; i++) {
        tev_t e = T->ev[i];
        uint32_t s = tev_time(&e);
        if (tev_trk(&e) == trk && s >= A) {
            if (s >= LAST) {
                lost++;
                continue;
            }
            s += TAPE_TPB;
            e.w = (e.w & ~TEV_TIME_MASK) | s;
            if (!tev_cc(&e) && s + e.len > TAPE_END)
                e.len = (uint16_t)(TAPE_END - s);
        }
        T->ev[j++] = e;
    }
    T->n = (uint16_t)j;
    tape_sort(T);
    for (int l = TAPE_BARS - 1; l > bar; l--) {      /* (its cuts past the bar line move with its notes, its kept
                                                      * paper too) */
        tape_cut_set(T, trk, l, tape_cut_has(T, trk, l - 1));
        tape_keep_set(T, trk, l, tape_keep_has(T, trk, l - 1));
    }
    return lost;
}
int tape_erase_bar_trk(tape_t *T, int trk, int bar)
{
    uint32_t A, B, i, j;
    int gone = 0;
    if (bar < 0 || bar >= TAPE_BARS || trk < 0 || trk >= TAPE_TRK)
        return 0;
    A = (uint32_t)bar * TAPE_TPB;
    B = A + TAPE_TPB;
    for (i = j = 0; i < T->n; i++) {
        tev_t e = T->ev[i];
        uint32_t s = tev_time(&e);
        if (tev_trk(&e) == trk) {
            if (s >= A && s < B) {                   /* (the bar's own: gone) */
                gone++;
                continue;
            }
            if (s < A && !tev_cc(&e) && s + e.len > A)   /* (one held into it: ends where the bar began) */
                e.len = (uint16_t)(A - s);
            if (s >= B) {                            /* (the rest a bar to the left) */
                s -= TAPE_TPB;
                e.w = (e.w & ~TEV_TIME_MASK) | s;
            }
        }
        T->ev[j++] = e;
    }
    T->n = (uint16_t)j;
    tape_sort(T);
    for (int l = bar + 1; l < TAPE_BARS; l++)        /* (its cuts past the bar a bar to the left too) */
        tape_cut_set(T, trk, l, l + 1 < TAPE_BARS && tape_cut_has(T, trk, l + 1));
    for (int l = bar; l < TAPE_BARS; l++)            /* (its kept paper too, 2026-12-13) */
        tape_keep_set(T, trk, l, l + 1 < TAPE_BARS && tape_keep_has(T, trk, l + 1));
    return gone;
}

int tape_cut_has(const tape_t *T, int trk, int bar)
{
    return bar > 0 && bar < TAPE_BARS && trk >= 0 && trk < TAPE_TRK && (T->cut[trk][bar >> 5] >> (bar & 31) & 1u);
}

void tape_cut_set(tape_t *T, int trk, int bar, int on)
{
    if (bar <= 0 || bar >= TAPE_BARS || trk < 0 || trk >= TAPE_TRK)
        return;
    if (on)
        T->cut[trk][bar >> 5] |= 1u << (bar & 31);
    else
        T->cut[trk][bar >> 5] &= ~(1u << (bar & 31));
}

int tape_cut_near(const tape_t *T, int trk, int bar, int reach)
{
    for (int d = 0; d <= reach; d++) {
        if (tape_cut_has(T, trk, bar - d))
            return bar - d;
        if (tape_cut_has(T, trk, bar + d))
            return bar + d;
    }
    return -1;
}

int tape_cut_after(const tape_t *T, int trk, int bar)
{
    for (int l = bar + 1; l < TAPE_BARS; l++)
        if (tape_cut_has(T, trk, l))
            return l;
    return -1;
}

int tape_cut_before(const tape_t *T, int trk, int bar)
{
    for (int l = bar - 1; l > 0; l--)
        if (tape_cut_has(T, trk, l))
            return l;
    return -1;
}

void tape_piece_all(const tape_t *T, int bar, int *a, int *b)
{
    int lo = 0, hi = TAPE_BARS, last;
    if (bar < 0)
        bar = 0;
    if (bar >= TAPE_BARS)
        bar = TAPE_BARS - 1;
    for (int k = 0; k < TAPE_TRK; k++) {
        int c;
        if (tape_cut_has(T, k, bar))
            c = bar;
        else
            c = tape_cut_before(T, k, bar);
        if (c > lo)
            lo = c;
        c = tape_cut_after(T, k, bar);
        if (c > 0 && c < hi)
            hi = c;
    }
    if (hi == TAPE_BARS) {                           /* no cut after it: the last note's end */
        last = (int)tape_last_bar(T);
        for (int k = 0; k < TAPE_N; k++)             /* (or the last kept empty paper's, 2026-12-13) */
            for (int q = TAPE_BARS - 1; q >= last && q > bar; q--)
                if (tape_keep_has(T, k, q)) {
                    last = q + 1;
                    break;
                }
        hi = last > bar ? last : bar + 1;
    }
    *a = lo;
    *b = hi;
}

void tape_piece(const tape_t *T, int trk, int bar, int *a, int *b)
{
    int i, last;
    if (bar < 0)
        bar = 0;
    if (bar >= TAPE_BARS)
        bar = TAPE_BARS - 1;
    for (i = bar; i > 0 && !tape_cut_has(T, trk, i); i--)
        ;
    *a = i;
    for (i = bar + 1; i < TAPE_BARS && !tape_cut_has(T, trk, i); i++)
        ;
    if (i == TAPE_BARS) {                            /* no cut after it: the piece ends with the track's last note */
        last = (int)trk_last_bar(T, trk);
        for (int q = TAPE_BARS - 1; q >= last && q > bar; q--)   /* (or its last kept empty paper's, 2026-12-13) */
            if (tape_keep_has(T, trk, q)) {
                last = q + 1;
                break;
            }
        i = last > bar ? last : bar + 1;
    }
    *b = i;
}

void tape_take_forget(tape_t *T)
{
    for (uint32_t i = 0; i < T->n; i++)
        T->ev[i].w &= ~TEV_TAKE;
}

int tape_take_count(const tape_t *T)
{
    int c = 0;
    for (uint32_t i = 0; i < T->n; i++)
        c += (T->ev[i].w & TEV_TAKE) != 0;
    return c;
}

int tape_take_undo(tape_t *T)
{
    uint32_t i, j;
    int c = 0;
    for (i = j = 0; i < T->n; i++) {
        if (T->ev[i].w & TEV_TAKE) {
            c++;
            continue;
        }
        if (j != i)
            T->ev[j] = T->ev[i];
        j++;
    }
    T->n = (uint16_t)j;
    return c;
}

/* a patch is taken while a note on trk has it (on the tape, or in the clipboard: lifted, to be dropped again) */
static int patch_taken(const tape_t *T, int trk, int p, const tape_clip_t *C)
{
    uint32_t i;
    for (i = 0; i < T->n; i++)
        if (tev_trk(&T->ev[i]) == trk && !tev_cc(&T->ev[i]) && tev_patch(&T->ev[i]) == p)
            return 1;
    if (C)
        for (i = 0; i < C->n; i++)
            if (tev_trk(&C->ev[i]) == trk && !tev_cc(&C->ev[i]) && tev_patch(&C->ev[i]) == p)
                return 1;
    return 0;
}

int tape_patch_add(tape_t *T, int trk, const uint8_t *snd, const tape_clip_t *C)
{
    int p, i;
    if (trk < 0 || trk >= TAPE_TRK || snd[0] != 1u)
        return 0;
    for (p = 0; p < TAPE_NPATCH; p++) {              /* the same sound: its patch */
        const uint8_t *h = T->patch[trk][p];
        for (i = 0; i < TAPE_PATCH_LEN && h[i] == snd[i]; i++)
            ;
        if (i == TAPE_PATCH_LEN)
            return p + 1;
    }
    for (p = 0; p < TAPE_NPATCH; p++)                /* a free one (never used first) */
        if (T->patch[trk][p][0] != 1u)
            break;
    if (p == TAPE_NPATCH)
        for (p = 0; p < TAPE_NPATCH && patch_taken(T, trk, p + 1, C); p++)
            ;
    if (p == TAPE_NPATCH)
        return 0;
    for (i = 0; i < TAPE_PATCH_LEN; i++)
        T->patch[trk][p][i] = snd[i];
    return p + 1;
}
