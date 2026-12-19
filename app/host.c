/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite in fm1-base's host simulator (base/host/plat_host.c, which has the common commands): The Teyp Suite's platform
 * extras as the simulator has them, its checks and its commands. Included by app.c, inside plat_host.c (its statics:
 * now_ms, enc_acc, store, run_ms ...). Tracks, patterns, steps and scenes count from 1 in a script, as the screen
 * shows them; "expect step" reports the playhead 0-based (eng_step).
 *   tapenote T BAR SIX KEY [VEL [LEN]]  a note on the tape: track T (1-4), bar BAR, its sixteenth SIX (1-16), KEY
 *                                (a MIDI note or a name; a kit: its sound 1-11), LEN sixteenths
 *   tapehits T SOUND STRING...   a kit's hits on the tape from bar 1, a letter a sixteenth (hits's letters)
 *   tapeloop IN OUT              the tape's loop on, bars IN to OUT
 *   param T P V                  parameter P (synth.h TP_*: a number or a knob's name, as the knob command's) of track
 *                                T set to V, as a knob would
 *   load N                       every block costs N % (the overload guard's input); -1 = measured
 *   meter MS                     run MS ms; print the modelled load's mean and peak (the model: load_model below)
 *   steps T PAT                  print track T's pattern PAT: each step's notes, component, condition
 *   step T PAT S NOTE VEL        write one note on step S (NOTE 0 clears the step)
 *   chord T PAT S LEN N1 N2 [N3 [N4]]  notes together on step S, LEN quarter steps long
 *   scene N                      switch to scene N now
 *   punch KEY on|off             a punch-in key (0..26 = F3..G5, or w0../b0..) held or released, on the group
 *   brainkey N on|off            a key on the BRAIN track (MIDI note N)
 *   bpm N                        the project's tempo (a decimal allowed: 0.1 BPM steps)
 *   projnew                      a new project (Setup's NEW PROJECT)
 *   projsave SLOT [NAME]         the project saved into slot SLOT (1..3), named NAME ('_' for a space) if given
 *   storesave FILE, storeload FILE   the simulated flash's store to a file, and back (an old build's projects)
 *   cores N                      the second core on (1) or off (0): its job then runs in place
 *   passkey N                    a Bluetooth pairing waits for code N (the header shows it; -1 none)
 *   samples FILE                 the user sample bank from FILE (an image from tools/thetapesuite_samples.py build), as an
 *                                upload would leave it (empty at boot)
 *   upload FILE                  an upload's SysEx frames (tools/thetapesuite_samples.py syx), each through samples.c as from
 *                                USB; a frame not answered, or answered with an error, fails the run
 *   expect WHAT VALUE            besides fm1-base's: tape_n, tape_tN (track N's events), tape_head, tape_loop
 *                                (on * 100000 + in * 1000 + out), tape_clip (bars * 10000 + events), tape_memo (the
 *                                bookmark's bar, 0 none), tape_tools (SEQ's tools on), tape_ccN (track N's knob
 *                                moves), tape_cutT.B,
 *                                tape_barT.B, tape_take; tune_on, tune_k, tuneN (note name N's cents, +1000 if the
 *                                synth plays others); playing, scene, mute (the tracks' bits), songpos, used (the scenes' bits), voices, drumhits (the kit's hits),
 *                                guard, cores, dirty, ask, mem (the last save's
 *                                share of a project slot, %), model_avg /
 *                                model_peak (the last meter's, %), tempo, trk, user / userbytes / rateN (the user bank's
 *                                samples, its data's bytes, user N's rate), punch_drum / punch_mel (the masks in effect,
 *                                PX_* bits), parT.P (P a number or a name: par2.x1, par1.d3.decay), mst.NAME (a
 *                                master value, the mst command's names), pump (the
 *                                pump's duck now, tenths of a dB); and with more words: step T VALUE, page NAME, comp T S VALUE (prints
 *                                both components; checks the first), note T PAT S VALUE
 * The demos' stems and taps (tools/demos/render.sh --stems), from the environment:
 *   LOOM_SOLO=1,3,fx1,fx2        only these tracks (dry and their sends) and FX returns sound
 *   LOOM_MST=raw|eq|comp         the master's output taken after that stage (raw: the groups summed, the level;
 *                                comp: the compressor and the level, no limiter); unset: all of it
 *   LOOM_LOAD=N                  the overload guard sees N % (the host's own timing, which varies with what else
 *                                runs, out of the result: render.sh sets 0)
 *   LOOM_MSTSET=comp=0,pump=0    master knobs held at these values whatever the script sets (at each "mst" and at
 *                                "stats reset", which every song has before its "wav")
 * LOOM_THEME=N: the screenshots in theme N (ui.c). The layout audit (gfx_thetapesuite.c): its findings fail the run. */
float host_smp_rate;
float host_smp_peak;                                  /* the sample voices' loudest raw sample since the last "expect smp_peak" */
unsigned host_smp_mask;                             /* the samples the voices played since the last "expect smp_mask" */
#include <time.h>

static float meter_avg, meter_peak, host_load;      /* the last "meter", the model's load now (below) */

/* ---- The Teyp Suite's platform extras (app.h), simulated */
static uint32_t cpu_peak;
uint32_t plat_cpu_peak_pct(void)
{
    uint32_t p = cpu_peak;
    cpu_peak = 0;
    return p;
}
/* the work of each block in executed instructions (LOOM_WORK=1: macOS's count, proc_pid_rusage, less the count's
 * own cost), in the FM-1's timer ticks at LOOM_WORK_K ticks an instruction (default 0.226: the house demos' mean
 * loads on the FM-1, 2026-10-22). The second core's job runs inline here and its queue hands it every
 * item, so the two cores are modelled as sharing the block evenly: the load is half the work. The profiler (eng_prof)
 * counts in the same ticks with LOOM_WORK=2 (each timer's read is a system call whose cost varies: the blocks' totals
 * then vary by ~10 %; with 1 the timers read nothing), and the overload guard and the note-start check see this load (LOOM_LOAD still wins). "work" prints and resets: the mean, the worst and how many blocks went over 92 and 100 %;
 * LOOM_WORK_LOG=FILE every block: s, load %, core 1's job %, voices, the sixteenth (step_tick), then the stages % (seq synth0 synth1 drum fx mst
 * mix prep note out step comp locks notes fire fxj), then each voice's % and synth_vinfo (VOICE%:INFO), then | and each kit key's rendering and
 * hits % (R/H) */
#if !defined(PLAT_WEB)
#include "../tests/host/instr_count.h"          /* instr_now: macOS's count of executed instructions */
static uint64_t host_instr_raw(void) { return instr_now(); }
#else
static uint64_t host_instr_raw(void) { return 0; }
#endif
static int work_on = -1, work_fine;
static double work_k = 0.226;
static uint64_t work_c2, work_ov, work_calls, work_t0, work_c20;
static uint32_t work_blocks, work_over, work_over92, work_prof0[ENG_PROF_N];
static double work_sum, work_worst, work_worst_s, work_s;
static FILE *work_log;
static uint64_t work_skip;                                /* the simulator's own work inside the render (its MIDI log) */
static uint64_t host_instr(void)                          /* instructions so far, the counting's own left out */
{
    return host_instr_raw() - work_ov * ++work_calls - work_skip;
}
static int work_enabled(void);
static void host_midi_out(uint32_t pkt)                   /* MIDI out from the render: the FM-1 queues it, the simulator
                                                           * also writes it to its log, which is not the FM-1's work */
{
    if (work_enabled()) {
        uint64_t a = host_instr_raw();
        plat_midi_out(pkt);
        work_skip += host_instr_raw() - a;
    } else {
        plat_midi_out(pkt);
    }
}
static int work_enabled(void)
{
    if (work_on < 0) {
        const char *e = getenv("LOOM_WORK"), *k = getenv("LOOM_WORK_K"), *lg = getenv("LOOM_WORK_LOG");
        work_on = e && *e && *e != '0';
        work_fine = work_on && atoi(e) >= 2;          /* 2: the stages and the voices timed too (noisier) */
        if (k && atof(k) > 0.0)
            work_k = atof(k);
        if (work_on) {
            uint64_t a = host_instr_raw(), m = ~0ull;
            for (int i = 0; i < 64; i++) {             /* the least a count costs */
                uint64_t b = host_instr_raw();
                if (b - a < m)
                    m = b - a;
                a = b;
            }
            work_ov = m;
            drumline_host_clock = work_fine ? plat_cycles : 0;
            if (lg && *lg)
                work_log = fopen(lg, "w");
        }
    }
    return work_on;
}
static void work_begin(void)
{
    if (!work_enabled())
        return;
    work_c20 = work_c2;
    work_t0 = host_instr();
}
static int work_end(uint32_t n)                   /* the block's modelled load, %, the guard's input (-1: not counting) */
{
    static const uint8_t ST[] = {PR_SEQ, PR_SYNTH0, PR_SYNTH1, PR_DRUM, PR_FX, PR_MST, PR_MIX, PR_PREP, PR_NOTE, PR_OUT,
                                 PR_STEP, PR_COMP, PR_LOCKS, PR_NOTES, PR_FIRE, PR_FXJ};
    double bud, w, c1;
    uint64_t tot;
    if (!work_enabled() || !n)
        return -1;
    tot = host_instr() - work_t0;
    bud = (double)n * 544.2 / work_k;                     /* the block's budget, instructions */
    w = 50.0 * (double)tot / bud;
    c1 = 100.0 * (double)(work_c2 - work_c20) / bud;
    work_blocks++;
    work_sum += w;
    work_over += w > 100.0;
    work_over92 += w > 92.0;
    if (w > work_worst) {
        work_worst = w;
        work_worst_s = work_s;
    }
    if (work_log) {
        fprintf(work_log, "%.4f %.1f %.1f %d %u", work_s, w, c1, synth_voices_used(SY), (unsigned)seq.step_tick);
        for (unsigned i = 0; i < sizeof ST; i++)
            fprintf(work_log, " %.1f", 100.0 * (double)(eng_prof[ST[i]] - work_prof0[ST[i]]) / ((double)n * 544.2));
        for (unsigned i = 0; i < NVOICE; i++)              /* each voice: its % and engine | flags (synth.c synth_vinfo) */
            fprintf(work_log, " %.1f:%u", 100.0 * (double)synth_vblk[i] / ((double)n * 544.2), synth_vinfo[i]);
        fputs(" |", work_log);                            /* each kit key (every kit): rendering %, its hits % */
        for (unsigned i = 0; i < DL_NSOUND; i++)
            fprintf(work_log, " %.1f/%.1f", 100.0 * (double)drumline_host_cost[i][0] / ((double)n * 544.2),
                    100.0 * (double)drumline_host_cost[i][1] / ((double)n * 544.2));
        fputc('\n', work_log);
    }
    for (unsigned i = 0; i < ENG_PROF_N; i++)
        work_prof0[i] = eng_prof[i];
    memset(drumline_host_cost, 0, sizeof drumline_host_cost);
    work_s += (double)n / 44100.0;
    return (int)(w + 0.5);
}
static void work_print(void)
{
    if (!work_enabled())
        return;
    printf("work: %u blocks, mean %.1f %%, worst %.1f %% at %.2f s, over 92 %%: %u, over 100 %%: %u (k %.3f ticks an "
           "instruction)\n", work_blocks, work_blocks ? work_sum / work_blocks : 0.0, work_worst, work_worst_s,
           work_over92, work_over, work_k);
    work_blocks = work_over = work_over92 = 0;
    work_sum = work_worst = work_s = 0.0;
}
/* seqbench: a copy of the sequencer as it plays now, run on through BARS bars with every note going nowhere (no
 * engine, no MIDI, no log), its instructions counted per call: each sixteenth's cost (the calls that fired it),
 * averaged over the bars, in the FM-1's ticks (LOOM_WORK_K) and as a share of a 256-sample block. FILE: each call
 * (its sixteenth, its instructions). The sequencer only reads the patterns while it plays (no recording here) */
static void sb_note_on(void *x, int t, int n, int v, int g, uint32_t tag) { (void)x; (void)t; (void)n; (void)v; (void)g; (void)tag; }
static void sb_note_off(void *x, int t, uint32_t tag) { (void)x; (void)t; (void)tag; }
static void sb_drum(void *x, int t, int s, int v, int p, int a, int b) { (void)x; (void)t; (void)s; (void)v; (void)p; (void)a; (void)b; }
static void sb_lock(void *x, int t, int p, int v) { (void)x; (void)t; (void)p; (void)v; }
static void sb_bend(void *x, int t, int c) { (void)x; (void)t; (void)c; }
static void sb_punch(void *x, uint32_t a, uint32_t b) { (void)x; (void)a; (void)b; }
static void sb_midi(void *x, uint8_t a, uint8_t b, uint8_t c) { (void)x; (void)a; (void)b; (void)c; }
static void sb_step(void *x, int t, int s) { (void)x; (void)t; (void)s; }
static void sb_scene(void *x, int s) { (void)x; (void)s; }
static void sb_metro(void *x, int a) { (void)x; (void)a; }
static void sb_pan(void *x, int t, int p) { (void)x; (void)t; (void)p; }
static void sb_drum_off(void *x, int t, int s) { (void)x; (void)t; (void)s; }
static void sb_ghost(void *x, int t, int s, int v) { (void)x; (void)t; (void)s; (void)v; }
static void seq_bench(int bars, const char *file)
{
    static const seq_sink_t NUL = {.note_on = sb_note_on, .note_off = sb_note_off, .drum = sb_drum, .lock = sb_lock,
                                   .bend = sb_bend, .punch = sb_punch, .midi = sb_midi, .step = sb_step,
                                   .scene = sb_scene, .metro = sb_metro, .pan = sb_pan, .drum_off = sb_drum_off,
                                   .ghost = sb_ghost, .ctx = 0};
    static seq_t c;
    double per[16] = {0}, tot = 0.0, worst = 0.0;
    uint32_t start, calls = 0, ws = 0, i;
    uint64_t ov;
    FILE *f = file ? fopen(file, "w") : 0;
    if (!work_enabled()) {
        printf("seqbench: LOOM_WORK=1 needed\n");
        return;
    }
    if (!seq.playing) {
        printf("seqbench: the sequencer is not playing\n");
        return;
    }
    {   /* the count's own cost */
        uint64_t a = host_instr_raw(), m = ~0ull;
        for (i = 0; i < 64; i++) {
            uint64_t b = host_instr_raw();
            if (b - a < m)
                m = b - a;
            a = b;
        }
        ov = m;
    }
    c = seq;
    start = c.step_tick;
    while (c.playing && c.step_tick - start < (uint32_t)bars * 16u) {
        uint32_t k = seq_until_event(&c, 256u), st;
        uint64_t a, b;
        double d;
        if (!k)
            k = 1;
        if (k > 256u)
            k = 256u;
        a = host_instr_raw();
        seq_advance(&c, k, &NUL);
        b = host_instr_raw();
        d = (double)(b - a > ov ? b - a - ov : 0);
        st = c.step_tick % 16u;
        per[st] += d;
        tot += d;
        calls++;
        if (d > worst) {
            worst = d;
            ws = st;
        }
        if (f)
            fprintf(f, "%u %.0f\n", c.step_tick, d);
    }
    if (f)
        fclose(f);
    printf("seqbench: %d bars, %u calls, %.0f instructions a bar (%.2f %% of a core); the dearest call %.0f "
           "(sixteenth %u: %.1f %% of a 256-sample block)\n", bars, calls, tot / bars,
           100.0 * tot / bars * work_k / (16.0 * seq_step_q8(&c, 0) / 256.0 * 544.2), worst, ws + 1,
           100.0 * worst * work_k / (256.0 * 544.2));
    printf("seqbench: each sixteenth, %% of a 256-sample block on the FM-1 (a bar's average):");
    for (i = 0; i < 16; i++)
        printf(" %u:%.1f", i + 1, 100.0 * per[i] / bars * work_k / (256.0 * 544.2));
    printf("\n");
}
/* seqfire: the call that fires sixteenth SIX (1..16) of the next bar, taken from a copy of the sequencer and replayed N
 * times from the state before it (for a profiler: nothing but that firing runs); its instructions printed */
static void seq_fire(int reps, int six)
{
    static const seq_sink_t NUL = {.note_on = sb_note_on, .note_off = sb_note_off, .drum = sb_drum, .lock = sb_lock,
                                   .bend = sb_bend, .punch = sb_punch, .midi = sb_midi, .step = sb_step,
                                   .scene = sb_scene, .metro = sb_metro, .pan = sb_pan, .drum_off = sb_drum_off,
                                   .ghost = sb_ghost, .ctx = 0};
    static seq_t c, c0;
    uint32_t k = 0, guard = 0;
    uint64_t a, b;
    int i;
    c = seq;
    while (guard++ < 200000u) {               /* to the call that crosses into the sixteenth */
        k = seq_until_event(&c, 256u);
        if (!k)
            k = 1;
        if (k > 256u)
            k = 256u;
        c0 = c;
        seq_advance(&c, k, &NUL);
        if (c.step_tick != c0.step_tick && (int)(c.step_tick % 16u) == six - 1)
            break;
    }
    a = host_instr_raw();
    for (i = 0; i < reps; i++) {
        c = c0;
        seq_advance(&c, k, &NUL);
    }
    b = host_instr_raw();
    printf("seqfire: sixteenth %d, %d replays, %.0f instructions a call (with the state copy, %u B)\n", six, reps,
           (double)(b - a) / reps, (unsigned)sizeof c);
}
static double host_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e9 + (double)t.tv_nsec;
}
static uint32_t render_t0(void) { return (uint32_t)(uint64_t)(host_ns() / 10.0); }
static uint32_t render_pct(uint32_t t0, uint32_t n)   /* the block's share of its time on this machine, % */
{
    uint32_t pct = (uint32_t)(100.0 * (double)(render_t0() - t0) * 10.0 / ((double)n * 1e9 / 44100.0));
    if (pct > cpu_peak)
        cpu_peak = pct;
    return pct;
}
uint32_t plat_cycles(void)   /* the profiler's clock: nanoseconds / 10 here (LOOM_WORK: the FM-1's ticks, modelled) */
{
    if (work_enabled())                              /* (LOOM_WORK=1: the blocks alone; their timers read nothing) */
        return work_fine ? (uint32_t)((double)host_instr() * work_k) : 0u;
    return render_t0();
}   /* the profiler's clock: nanoseconds / 10 here */

/* the store's copy before the current one (storage.c keeps two on the FM-1): kept here beside fm1-base's store */
static uint8_t store_prev[OBJ_NOBJ][PLAT_STORE_MAX];
static int store_prev_len[OBJ_NOBJ] = {[0 ... OBJ_NOBJ - 1] = -1};
int loom_store_save(uint32_t obj, const void *src, uint32_t len)
{
    int n = obj < OBJ_NOBJ ? plat_store_size(obj) : -1, rc;
    if (n > 0) {
        memcpy(store_prev[obj], store[obj], (size_t)n);
        store_prev_len[obj] = n;
    }
    rc = plat_store_save(obj, src, len);
    if (rc && n > 0)
        store_prev_len[obj] = -1;                   /* (a save refused: nothing moved) */
    return rc;
}
int plat_store_load_prev(uint32_t obj, void *dst, uint32_t max)
{
    int n;
    if (obj >= OBJ_NOBJ || (n = store_prev_len[obj]) < 0)
        return -1;
    if ((uint32_t)n > max)
        n = (int)max;
    memcpy(dst, store_prev[obj], (size_t)n);
    return n;
}

/* the second core, simulated: a job runs at once, in order (the split path, the same sums) */
static int cpu2_on = 1;
int plat_cpu2_set(int on) { cpu2_on = on; return 0; }
int plat_cpu2_on(void) { return cpu2_on; }
int plat_cpu2_run(void (*fn)(uint32_t), uint32_t arg)
{
    uint64_t a;
    if (!cpu2_on)
        return 0;
    a = work_enabled() ? host_instr() : 0;
    fn(arg);
    if (work_on > 0)
        work_c2 += host_instr() - a;
    return 1;
}
int plat_cpu2_wait(void) { return 0; }
void plat_cpu2_sync(void) {}
int plat_cpu2_busy(void) { return 0; }   /* (a job ran at once) */
int plat_cpu2_gave_up(void) { return 0; }
uint32_t plat_cpu2_bad(void) { return 0; }
int plat_cpu2_barred(void) { return 0; }
int plat_vdc14_mv(void) { return 1600; }
int plat_sysvdd_mv(void) { return 1380; }
int plat_last_crash(uint32_t v[5]) { (void)v; return 0; }

/* ---- the script */
static void run_ms(uint32_t ms);                        /* (plat_host.c's, after this) */
static int host_fails;
static int key_of(const char *s);

static int host_kit(int t) { return t >= 0 && t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE; }   /* 0-based */
static tpat_t *pat_of(int t, int p)             /* track T, pattern P (1-based; P 0 = the one playing) */
{
    if (t < 1 || t > NSEQT)
        return 0;
    if (p == 0)
        p = seq.ppat[t - 1] + 1;
    if (p < 1 || p > NPATT)
        return 0;
    return &pats.pat[t - 1][p - 1];
}

static void steps_print(int t, int p)
{
    tpat_t *tp = pat_of(t, p);
    int s, k;
    if (!tp) {
        printf("steps: no track %d pattern %d\n", t, p);
        return;
    }
    printf("  track %d pattern %d: %d steps, scale %d, nlen %d\n", t, p, tp->len, tp->scale, tp->nlen);
    for (s = 0; s < tp->len; s++) {
        const step_t *st = &tp->st[s];
        if (step_empty(st) && !st->comp && !st->comp2 && !st->cond)
            continue;
        printf("    %2d:", s + 1);
        for (k = 0; k < SN && !host_kit(t - 1); k++)
            if (st->note[k])
                printf(" %d", st->note[k]);
        for (k = 1; k <= NDRUM && host_kit(t - 1); k++)   /* a kit's step: its sounds */
            if (kit_has(st, k))
                printf(" %d", k);
        printf("  vel %d len %d nudge %d comp %d/%d comp2 %d/%d cond %d\n", st->vel, st->len, st->nudge, st->comp,
               st->cval, st->comp2, st->cval2, st->cond);
    }
    for (k = 0; k < NLANE; k++) {                   /* the pattern's lock lanes: each locked step and its value */
        const lane_t *l = &pats.lane[k];
        if (!l->used || l->trk != t - 1 || l->pat != p - 1)
            continue;
        printf("    lane %d param %d:", k, l->param);
        for (s = 0; s < NSTEP; s++)
            if (l->val[s] != LOCK_NONE)
                printf(" %d=%d", s + 1, l->val[s]);
        printf("\n");
    }
}

static int isnum(const char *s);
static int ieq(const char *a, const char *b);
static int param_of(const char *s);
static const char *const MN[NMS] = {"lo", "mid", "hi", "-", "-4", "-5", "-6", "-7", "perc", "mel",
                                    "comp", "pump", "pumpby", "release", "accent", "level"};
/* fm1-base's expect, for The Teyp Suite's own state with one value */
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "playing"))
        *got = seq.playing;
    else if (!strcmp(what, "uroot"))                /* the selected track's user sample: its own root (0 none, R22) */
        *got = uslot_of(sel_trk()) >= 0 ? smp_uset[uslot_of(sel_trk())][US_ROOT] : -1;
    else if (!strcmp(what, "ulen"))                 /* ... its own length (R22) */
        *got = uslot_of(sel_trk()) >= 0 ? smp_uset[uslot_of(sel_trk())][US_LEN] : -1;
    else if (!strncmp(what, "us", 2) && what[2] >= '0' && what[2] <= '9' && strchr(what, '.'))   /* usI.F: sample I's
                                                    * (from 0) setting F (sample.h US_*) */
        *got = smp_uset[atoi(what + 2) % SMP_NSET][atoi(strchr(what, '.') + 1) % SMP_USET];
    else if (!strcmp(what, "upt"))                  /* the sample's PITCH TO (0: as recorded) */
        *got = uslot_of(sel_trk()) >= 0 ? smp_uset[uslot_of(sel_trk())][US_PT] : -1;
    else if (!strcmp(what, "ukey"))                 /* user kit 1: the picked key's sample (slot + 1, R25) */
        *got = smp_ukit[0][ui.ukey % SMP_KITW];
    else if (!strncmp(what, "kk", 2) && what[2] >= '0' && what[2] <= '2')   /* kkF: user kit 1's picked key's own START,
                                                    * LENGTH, MODE + 1 (0: the sample's) */
        *got = smp_kkey[0][ui.ukey % SMP_KITW][what[2] - '0'];
    else if (!strcmp(what, "ukeysel"))              /* the picked key */
        *got = ui.ukey;
    else if (!strcmp(what, "sampler"))              /* the sampler (sampler.c): its state (0 closed .. 4 a take kept) */
        *got = sr.on ? sr.state : -1;
    else if (!strcmp(what, "sampler_room")) {      /* the time left to record, tenths of a second (2026-11-20) */
        *got = (int)sr_room_secs10();
    } else if (!strcmp(what, "sampler_flash")) {   /* the room in the flash alone, KB; sampler_ramkb: RAM's */
        uint32_t a, b;
        *got = (int)(sr_room(&a, &b) / 1024u);
    } else if (!strcmp(what, "sampler_ramkb"))
        *got = (int)(sr_ram_bytes() / 1024u);
    else if (!strcmp(what, "sampler_state"))        /* 0 idle, 1 armed, 2 ready, 3 recording, 4 done, 5 saving */
        *got = (int)sr.state;
    else if (!strcmp(what, "sampler_hint"))         /* the "Connect phone/PC" hint shown (as draw_sampler asks) */
        *got = !(sr.state == SR_DONE && sr.n) && sr.state != SR_REC && sr.state != SR_FLUSH && !sr_live();
    else if (!strcmp(what, "sampler_ds"))           /* its take's length, tenths of a second */
        *got = (int)((sr.n * 10u + SR_RATE / 2u) / SR_RATE);
    else if (!strcmp(what, "sampler_ds"))           /* its take's length, tenths of a second */
        *got = (int)((sr.n * 10u + SR_RATE / 2u) / SR_RATE);
    else if (!strcmp(what, "sampler_n"))            /* its take's samples so far */
        *got = (int)sr.n;
    else if (!strcmp(what, "sampler_play"))         /* PLAY playing the take's kept part */
        *got = sr_prev_on();
    else if (!strcmp(what, "smp_bytes"))            /* the user bank's data, bytes */
        *got = (int)smp_user_bytes();
    else if (!strcmp(what, "smp_fac"))              /* the first user sample's number (smp_factory) */
        *got = smp_factory();
    else if (!strcmp(what, "smp_count"))            /* the user bank's entries */
        *got = smp_user_count();
    else if (!strcmp(what, "pfx"))                  /* HOME's punch-in FX held: the engine's mask */
        *got = eng_pfx | eng_pfx_tape;   /* (the keys' and the tape's) */
    else if (!strcmp(what, "seq_lat"))              /* the tape's tools on (SEQ tapped) */
        *got = ui.seq_lat;
    else if (!strcmp(what, "pfx_on"))               /* HOME's punch-in FX mode (SEL) */
        *got = ui.pfx;
    else if (!strcmp(what, "tape_crc")) {           /* (2026-11-26) the tape's events, cuts, patches, sequences (the
                                                     * loop not): a hash (UNDO's checks) */
        uint32_t x = crc32_of((const uint8_t *)pats.tape.ev, pats.tape.n * (uint32_t)sizeof(tev_t));
        x ^= crc32_of((const uint8_t *)pats.tape.cut, (uint32_t)sizeof pats.tape.cut) * 3u;
        x ^= crc32_of((const uint8_t *)&pats.tape + TU_TAIL, (uint32_t)sizeof(tape_t) - TU_TAIL) * 7u;
        *got = (int)(x & 0x7FFFFFFFu) + pats.tape.n;
    } else if (!strcmp(what, "undo_kind"))          /* UNDO's step: 0 none, 1 the region's, 2 the whole tape's; REDO's
                                                     * * 10 more */
        *got = (tu_undo_n ? (tu_undo[0] == 'R' ? 1 : 2) : 0) + 10 * (tu_redo_n ? (tu_redo[0] == 'R' ? 1 : 2) : 0);
    else if (!strcmp(what, "undo_len"))             /* UNDO's step: its bytes */
        *got = (int)tu_undo_n;
    else if (!strncmp(what, "tev", 3) && what[3] >= '0' && what[3] <= '9')   /* tevN: the tape's event N, time * 1000 +
                                                     * key (2026-11-28) */
        *got = atoi(what + 3) < pats.tape.n ? (int)tev_time(&pats.tape.ev[atoi(what + 3)]) * 1000 + pats.tape.ev[atoi(what + 3)].key : -1;
    else if (!strncmp(what, "tlen", 4) && what[4] >= '0' && what[4] <= '9')   /* tlenN: the tape's event N's length (ticks),
                                                     * -1 none (2026-12-04) */
        *got = atoi(what + 4) < pats.tape.n ? (int)pats.tape.ev[atoi(what + 4)].len : -1;
    else if (!strncmp(what, "tnotes", 6))           /* tnotesT: track T's notes on the tape (from 1; 2026-12-04) */
    {
        int c = 0;
        for (uint32_t i = 0; i < pats.tape.n; i++)
            c += tev_trk(&pats.tape.ev[i]) == atoi(what + 6) - 1 && !tev_cc(&pats.tape.ev[i]);
        *got = c;
    }
    else if (!strcmp(what, "tape_n"))               /* the tape: its events, all tracks */
        *got = pats.tape.n;
    else if (!strcmp(what, "tape_head"))            /* the playhead's bar, from 1 */
        *got = pats.tape.head + 1;
    else if (!strcmp(what, "tape_loop"))            /* the loop: on * 100000 + in (from 1) * 1000 + out */
        *got = pats.tape.loop_on * 100000 + (pats.tape.loop_in + 1) * 1000 + pats.tape.loop_out;
    else if (!strcmp(what, "tape_clip"))            /* the clipboard: bars * 10000 + events */
        *got = tape_clip.bars * 10000 + tape_clip.n;
    else if (!strncmp(what, "tape_cut", 8) && strchr(what, '.'))   /* tape_cutT.B: a cut on track T at bar line B */
        *got = tape_cut_has(&pats.tape, atoi(what + 8) - 1, atoi(strchr(what, '.') + 1) - 1);
    else if (!strncmp(what, "tape_p", 6) && strchr(what, '.')) {   /* tape_pT.B: the patch of track T's first note in
                                                     * bar B (0 none, -1 no note there) */
        int t = atoi(what + 6) - 1, b = atoi(strchr(what, '.') + 1) - 1;
        uint32_t i = tape_lower(&pats.tape, (uint32_t)b * TAPE_TPB);
        *got = -1;
        for (; i < pats.tape.n && tev_time(&pats.tape.ev[i]) < (uint32_t)(b + 1) * TAPE_TPB; i++)
            if (tev_trk(&pats.tape.ev[i]) == t && !tev_cc(&pats.tape.ev[i])) {
                *got = tev_patch(&pats.tape.ev[i]);
                break;
            }
    } else if (!strncmp(what, "tape_kb", 7)) {       /* tape_kbT: the octave-button bends track T's tape holds */
        int t = atoi(what + 7) - 1, c = 0;
        for (uint32_t i = 0; i < pats.tape.n; i++)
            c += tev_trk(&pats.tape.ev[i]) == t && tev_cc(&pats.tape.ev[i]) && is_kbend(pats.tape.ev[i].len);
        *got = c;
    } else if (!strncmp(what, "tape_np", 7)) {       /* tape_npT: the patches track T holds */
        int t = atoi(what + 7) - 1, c = 0;
        for (int p = 0; t >= 0 && t < TAPE_N && p < TAPE_NPATCH; p++)
            c += pats.tape.patch[t][p][0] == 1u;
        *got = c;
    } else if (!strncmp(what, "tape_pcur", 9)) {     /* tape_pcurT: the patch track T's sound is now (0: none); 100 more
                                                     * when the track's knobs show it as it is */
        int t = atoi(what + 9) - 1, p, same = 1;
        if (t < 0 || t >= TAPE_N || !seq.tp)
            return 0;
        p = seq.tp->pcur[t];
        if (p) {
            uint8_t h[TAPE_PATCH_LEN];
            patch_of(t, h);
            for (int i = 0; i < TAPE_PATCH_LEN; i++)
                same &= h[i] == pats.tape.patch[t][p - 1][i];
        }
        *got = p + (p && same ? 100 : 0);
    } else if (!strncmp(what, "tape_bar", 8) && strchr(what, '.'))   /* tape_barT.B: track T has a note in bar B */
        *got = tape_bar_has(&pats.tape, atoi(what + 8) - 1, atoi(strchr(what, '.') + 1) - 1);
    else if (!strcmp(what, "scenes")) {          /* scenes: how many (2026-12-14) */
        scene_scan();
        *got = sc_n;
    } else if (!strncmp(what, "scene_at", 8)) {   /* scene_atB: bar B's scene letter, 1 = A (0 none) */
        int i;
        scene_scan();
        i = scene_at(atoi(what + 8) - 1);
        *got = i < 0 || sc_l[i] >= SC_MAXN ? 0 : sc_l[i] + 1;
    } else if (!strncmp(what, "chain", 5) && what[5] >= '0' && what[5] <= '9')   /* chainN: place N's letter, 1 = A */
        *got = sc_room()[SC_CHAIN + atoi(what + 5) - 1];
    else if (!strcmp(what, "chain_run"))         /* the chain playing: its scene now + 1 (0 not) */
        *got = seq.tp && seq.tp->ch_n ? seq.tp->ch_i + 1 : 0;
    else if (!strncmp(what, "paper", 5) && strchr(what, '.')) {   /* paperT.B: bar B of track T has paper (both from 1) */
        uint32_t ps[TP_NSEG], pe[TP_NSEG], at = (uint32_t)(atoi(strchr(what, '.') + 1) - 1) * TAPE_TPB;
        int n = tape_paper_list(&pats.tape, atoi(what + 5) - 1, ps, pe, TP_NSEG);
        *got = 0;
        for (int j = 0; j < n; j++)
            if (at >= ps[j] && at < pe[j])
                *got = 1;
    } else if (!strncmp(what, "live", 4) && strchr(what, '.')) {   /* liveT.P: the value a lock or the tape's knob move
                                                     * holds parameter P at now, -1 none (the knob's dot) */
        int t = atoi(what + 4) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = engine_live(t, p);
    } else if (!strncmp(what, "tape_cc", 7))          /* tape_ccN: track N's knob moves (from 1) */
        *got = tape_track_ccs(&pats.tape, atoi(what + 7) - 1);
    else if (!strcmp(what, "knob_row"))             /* a two rows page's row the knobs turn now (0 the upper) */
        *got = two_rows_page(ui.page) ? ACT_ROW : -1;
    else if (!strcmp(what, "tape_tick"))            /* the playing tape's tick now (24 a sixteenth) */
        *got = (int)seq_tape_now(&seq);
    else if (!strcmp(what, "tape_memo"))            /* the bookmark's bar, from 1 (0: none) */
        *got = pats.tape.memo;
    else if (!strcmp(what, "tape_tools"))           /* SEQ's tools on (tapped) */
        *got = ui.seq_lat;
    else if (!strcmp(what, "tape_take"))            /* the last take's events */
        *got = tape_take_count(&pats.tape);
    else if (!strncmp(what, "tape_t", 6))          /* tape_tN: track N's events (from 1) */
        *got = tape_track_events(&pats.tape, atoi(what + 6) - 1);
    else if (!strcmp(what, "scene"))
        *got = seq.scene + 1;
    else if (!strcmp(what, "mute"))
        *got = seq.mute;
    else if (!strncmp(what, "epar", 4) && strchr(what, '.')) {   /* eparT.P: the engine's own value of a parameter
                                                     * (with the locks and the shared LFO on a kit) */
        int t = atoi(what + 4) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = epar[t][p];
    } else if (!strcmp(what, "sendnotes"))            /* Setup's NOTES: MIDI notes out */
        *got = seq.send_notes;
    else if (!strcmp(what, "clock"))                /* Setup's CLOCK: SEQ_CLK_* (0 internal, 1 send, 2 receive) */
        *got = seq.clock;
    else if (!strcmp(what, "pat2"))                 /* track 2's pattern in the scene playing, from 1 */
        *got = pats.scene[seq.scene % NSCENE].pat[1] + 1;
    else if (!strncmp(what, "spat", 4) && strchr(what, '.')) {   /* spatS.T: scene S's pattern for track T, both
                                                     * from 1 */
        int sc = atoi(what + 4) - 1, t = atoi(strchr(what, '.') + 1) - 1;
        if (sc < 0 || sc >= NSCENE || t < 0 || t >= NSEQT)
            return 0;
        *got = pats.scene[sc].pat[t] + 1;
    } else if (!strcmp(what, "songlen"))            /* the song's slots */
        *got = pats.song.len;
    else if (!strncmp(what, "slotsc", 6))          /* slotscN: song slot N's scene, both from 1 */
        *got = pats.song.slot[(atoi(what + 6) - 1) & (NSONG - 1)].scene + 1;
    else if (!strcmp(what, "theme"))              /* the theme (THEME_*) */
        *got = theme_ix();
    else if (!strcmp(what, "listopen"))             /* a SEL list up */
        *got = lst.open;
    else if (!strncmp(what, "kvel", 4)) {          /* kvelT.PAT.S.K: kit sound K's own velocity on that step (0 none) */
        int t, pt, st, k;
        if (sscanf(what + 4, "%d.%d.%d.%d", &t, &pt, &st, &k) != 4)
            return 0;
        *got = step_vel(pats.lane, t - 1, pt - 1, st - 1, k - 1);
    } else if (!strncmp(what, "kcond", 5) || !strncmp(what, "ktrick", 6)) {   /* kcondT.PAT.S.K / ktrickT.PAT.S.K: kit
                                                     * sound K's condition / first trick (its own, or the step's) */
        int t, pt, st, k, tr = what[1] == 't';
        hit_t h;
        if (sscanf(what + (tr ? 6 : 5), "%d.%d.%d.%d", &t, &pt, &st, &k) != 4 || t < 1 || t > NTRK || pt < 1 ||
            pt > NPATT || st < 1 || st > NSTEP || k < 1 || k > NDRUM)
            return 0;
        hit_get(t - 1, pt - 1, st - 1, k - 1, &h);
        *got = tr ? h.comp : h.cond;
    } else if (!strcmp(what, "lanes"))              /* the lanes in use */
        *got = lane_count(pats.lane);
    else if (!strncmp(what, "kmute", 5))           /* kmute (the first kit's) or kmuteK (kit K's, from 1): the scene's
                                                     * kit sounds muted (bit k: sound k + 1) */
        *got = seq.kmute[(what[5] ? atoi(what + 5) - 1 : 0) & (NKITM - 1)];
    else if (!strcmp(what, "songpos"))              /* the song slot playing, from 1 */
        *got = seq.song_pos + 1;
    else if (!strcmp(what, "used"))                 /* the scenes that exist: bit s-1 for scene s */
        for (int i = *got = 0; i < NSCENE; i++)
            *got |= pats.scene[i].used << i;
    else if (!strcmp(what, "keynote"))              /* the note the last key played (ARP's Scale: on it) */
        *got = kb_last;
    else if (!strncmp(what, "sq", 2) && strchr(what, '.'))   /* sqT.I: tape T's step I (from 1): its note, 0 none */
        *got = pats.tape.sq[(atoi(what + 2) - 1) % TAPE_N][(atoi(strchr(what, '.') + 1) - 1) % SQ_MAX][0] |
               pats.tape.sq[(atoi(what + 2) - 1) % TAPE_N][(atoi(strchr(what, '.') + 1) - 1) % SQ_MAX][1] << 8;   /* (its
                                                    * second note * 256) */
    else if (!strncmp(what, "tev", 3) && what[3] >= '0' && what[3] <= '9')   /* tevN: the tape's event N's time (ticks),
                                                    * -1 none */
        *got = atoi(what + 3) < (int)pats.tape.n ? (int)tev_time(&pats.tape.ev[atoi(what + 3)]) : -1;
    else if (!strncmp(what, "laston", 6))           /* lastonT: track T's last note-on (from 1) */
        { extern int host_last_on[]; *got = host_last_on[(atoi(what + 6) - 1) % NTRK]; }
    else if (!strcmp(what, "noteons"))              /* the synth's note-ons so far */
        *got = (int)host_note_ons;
    else if (!strcmp(what, "sq_on"))                /* the step sequencer: on, tapes' bits */
        *got = pats.tape.sq_on;
    else if (!strcmp(what, "sq_run"))               /* the step sequencer: running, tapes' bits */
        *got = (seq.player[0].stp_run) | (seq.player[1].stp_run) << 1 | (seq.player[2].stp_run) << 2 |
               (seq.player[3].stp_run) << 3;
    else if (!strcmp(what, "smp_peak"))            /* the sample voices' loudest raw sample, x1000 */
        *got = (int)(host_smp_peak * 1000.0f), host_smp_peak = 0.0f;
    else if (!strcmp(what, "smp_mask")) {           /* the samples voices played since the last look (bit: number) */
        *got = (int)host_smp_mask;
        host_smp_mask = 0;
    } else if (!strcmp(what, "smp_rate"))             /* the last sample voice's rate, thousandths */
        *got = (int)(host_smp_rate * 1000.0f);
    else if (!strcmp(what, "voices"))
        *got = eng_voices;
    else if (!strncmp(what, "pcur", 4)) {
        extern float synth_host_pitch(void *sy, int trk);           /* pcurT: tape T's mono voice's pitch now, hundredths of a
                                                      * semitone (the portamento, 2026-12-18) */
        const int t = atoi(what + 4);
        *got = t >= 0 && t < NTRK_RUN ? (int)(synth_host_pitch((void *)SY, t) * 100.0f) : -1;
    }
    else if (!strcmp(what, "drumhits"))             /* the kit's hits so far (sequenced and played) */
        *got = (int)host_drum_hits;
    else if (!strcmp(what, "guard"))
        *got = eng_voices_max;
    else if (!strcmp(what, "model_avg"))            /* the last "meter": the model's mean and peak load, % */
        *got = (int)(meter_avg + 0.5f);
    else if (!strcmp(what, "model_peak"))
        *got = (int)(meter_peak + 0.5f);
    else if (!strcmp(what, "cores"))
        *got = engine_core2_state();
    else if (!strcmp(what, "dirty"))
        *got = ui_dirty();
    else if (!strcmp(what, "ask"))
        *got = ui_asking();
    else if (!strcmp(what, "mem"))                  /* the last save's share of a project slot, % */
        *got = project_mem_pct();
    else if (!strcmp(what, "tempo"))
        *got = (int)(seq_tempo(&seq) + 0.5f);
    else if (!strcmp(what, "trk"))
        *got = proj.trk_sel + 1;
    else if (!strcmp(what, "octave"))               /* the keys' octave -4..4; pitchT track T's bend now (cents);
                                                     * bend_depth, bend_speed (GLO: the octave buttons held) */
        *got = key_oct();
    else if (!strncmp(what, "pitch", 5) && what[5])
        *got = engine_pitch_c(atoi(what + 5) - 1);
    else if (!strcmp(what, "bend_depth"))
        *got = bend_depth();
    else if (!strcmp(what, "synth_bytes")) {         /* the synth's struct (dsp/synth.h SYNTH_BYTES: its room) */
        extern int synth_sizeof(void);
        *got = synth_sizeof();
    } else if (!strncmp(what, "quant", 5) && what[5] >= '1' && what[5] <= '6')   /* quantT: tape track T's quantise */
        *got = tape_quant(what[5] - '1');
    else if (!strcmp(what, "zoom"))                 /* the Tape page's bars shown (PRESETS) */
        *got = TAPE_ZOOM[tape_zoom % NTZOOM];
    else if (!strcmp(what, "bright"))               /* GLO's BRIGHTNESS (1..10) and the backlight it set */
        *got = bright_level();
    else if (!strcmp(what, "backlight")) {
        extern int plat_backlight_level;
        *got = plat_backlight_level;
    } else if (!strcmp(what, "screen_on")) {        /* the display on (0: asleep, ui.c scr_idle) */
        extern int host_screen_on;
        *got = host_screen_on;
    } else if (!strcmp(what, "screen_pct"))         /* the colours' % (BRIGHTNESS, 2026-11-26) */
        *got = bright_real();
    else if (!strcmp(what, "metro_free"))         /* the Tempo page's metronome running on its own (stopped) */
        *got = seq.free_was;
    else if (!strcmp(what, "tape_six"))             /* the playhead's sixteenth now (playing: where it plays) */
        *got = (int)(tape_now() / TAPE_TPS);
    else if (!strcmp(what, "meter_i"))              /* the song's meter (project.c METER_*) */
        *got = meter_i();
    else if (!strcmp(what, "meter_pos"))            /* the metronome's next sixteenth in the bar */
        *got = seq.meter_pos;
    else if (!strcmp(what, "metro_snd"))          /* the metronome's sound (0..9) */
        *got = metro_sound();
    else if (!strcmp(what, "song_act"))             /* SAVE's Songs: KNOB 1's action, KNOB 2's song (0-based) */
        *got = ui.song_act;
    else if (!strcmp(what, "song_slot"))
        *got = ui.song_slot;
    else if (!strcmp(what, "dsound"))               /* a kit's key picked (0-based) */
        *got = ui.dsound;
    else if (!strncmp(what, "lit_", 4)) {           /* lit_BUTTON: that button's light on (1) or off (0) */
        extern uint32_t plat_host_lit_btn(void);
        int b = -1;
        for (int i = 0; i < NB; i++)
            if (BTN_LABEL[i] && !strcmp(BTN_LABEL[i], what + 4))
                b = i;
        *got = b < 0 ? -1 : (int)(plat_host_lit_btn() >> b & 1u);
    }
    else if (!strcmp(what, "bend_speed"))
        *got = BEND_MS[bend_speed()];
    else if (!strcmp(what, "tune_on"))              /* the tuning: on; tune_k the note name picked; tuneN its cents */
        *got = proj.tune_on;
    else if (!strcmp(what, "tune_k"))
        *got = ui.tune_k;
    else if (!strncmp(what, "tune", 4) && what[4] >= '0' && what[4] <= '9')
        *got = proj.tune[atoi(what + 4) % 12] + (int)(synth_tune[atoi(what + 4) % 12] != proj.tune[atoi(what + 4) % 12]) * 1000;
    else if (!strncmp(what, "name", 4) && what[4])  /* nameT: track T's name, its first letter's code */
        *got = (uint8_t)proj.trk[(atoi(what + 4) - 1 + NALLTRK) % NALLTRK].name[0];
    else if (!strcmp(what, "user"))                 /* the user bank: its samples, its data's bytes, user N's rate */
        *got = smp_user_slots();
    else if (!strcmp(what, "userbytes"))
        *got = (int)smp_user_bytes();
    else if (!strncmp(what, "rate", 4) && isnum(what + 4)) {
        const smp_t *sm = smp_get(smp_factory() + atoi(what + 4) - 1);
        *got = sm ? sm->rate : 0;
    }
    else if (!strcmp(what, "pump"))                 /* the pump's duck now, tenths of a dB */
        *got = (int)(eng_pump_db * 10.0f + 0.5f);
    else if (!strncmp(what, "mst.", 4)) {           /* mst.NAME: a master value */
        int k;
        for (k = 0; k < NMS && !ieq(what + 4, MN[k]); k++)
            ;
        if (k == NMS)
            return 0;
        *got = proj.master[k];
    }
    else if (!strcmp(what, "ccouts"))               /* CCs / Program Changes sent (midicc.c) since "ccreset" */
        *got = (int)cc_out_n;
    else if (!strcmp(what, "ccst"))                 /* the last one's status, first and second data byte */
        *got = (int)(cc_out_last >> 16);
    else if (!strcmp(what, "ccd1"))
        *got = (int)(cc_out_last >> 8 & 0xFFu);
    else if (!strcmp(what, "ccd2"))
        *got = (int)(cc_out_last & 0xFFu);
    else if (!strncmp(what, "rsv", 3) && strchr(what, '.')) {   /* rsvT.N: track T's reserved byte N (Scale, Chords) */
        int t = atoi(what + 3) - 1, n = atoi(strchr(what, '.') + 1);
        if (t < 0 || t >= NTRK || n < 0 || n >= (int)sizeof proj.trk[0].rsv)
            return 0;
        *got = proj.trk[t].rsv[n];
    } else if (!strncmp(what, "par", 3) && strchr(what, '.')) {   /* parT.P: parameter P of track T */
        int t = atoi(what + 3) - 1, p = param_of(strchr(what, '.') + 1);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP)
            return 0;
        *got = proj.trk[t].par[p];
    } else
        return 0;
    return 1;
}

static int expect_val(const char *what, int got, const char *val)   /* (fm1-base's expect's way with a value) */
{
    if (val[0] == '<' || val[0] == '>') {
        int lim = (int)strtol(val + 1, 0, 0);
        if (val[0] == '<' ? got >= lim : got <= lim) {
            printf("FAIL expect %s %s, got %d\n", what, val, got);
            return 1;
        }
        printf("  ok %s == %d (%s)\n", what, got, val);
        return 0;
    }
    if (got != (int)strtol(val, 0, 0)) {
        printf("FAIL expect %s == %s, got %d\n", what, val, got);
        return 1;
    }
    printf("  ok %s == %d\n", what, got);
    return 0;
}

/* the expects with more words than fm1-base's: 1 = handled (a failure counted in host_fails) */
static int expect_more(const char *what, const char *a, const char *b, const char *c)
{
    if (!strcmp(what, "step")) {                    /* expect step T VALUE: the playhead of track T (0-based) */
        host_fails += expect_val(what, eng_step[(atoi(a) - 1) % NSEQT], b);
    } else if (!strcmp(what, "page")) {             /* expect page NAME ('_' for a space: Play_2) */
        const char *p = ui_page_name();
        int bad = 0, i;
        for (i = 0; !bad && (p[i] || a[i]); i++)    /* (stops at the first difference: neither read past its end) */
            bad = p[i] != (a[i] == '_' ? ' ' : a[i]);
        printf("%s page \"%s\"%s%s\n", bad ? "FAIL" : "  ok", p, bad ? ", expected " : "", bad ? a : "");
        host_fails += bad;
    } else if (!strcmp(what, "comp")) {             /* expect comp T S VALUE: step S's component on the playing pattern */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect comp: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        printf("  comp %s step %s: %d/%d and %d/%d\n", a, b, tp->st[s].comp, tp->st[s].cval, tp->st[s].comp2,
               tp->st[s].cval2);
        host_fails += expect_val(what, tp->st[s].comp, c);
    } else if (!strcmp(what, "slen")) {             /* expect slen T S VALUE: step S's length code on the playing pattern (0 = the pattern's) */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect slen: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        host_fails += expect_val(what, tp->st[s].len, c);
    } else if (!strcmp(what, "loop")) {             /* expect loop T FROM TO: the loop of track T's playing pattern (1-based steps) */
        tpat_t *tp = pat_of(atoi(a), 0);
        int f, e;
        if (!tp) {
            printf("FAIL expect loop: no track %s\n", a);
            host_fails++;
            return 1;
        }
        pat_loop(tp, &f, &e);
        printf("  loop %s: steps %d to %d\n", a, f + 1, e);
        host_fails += expect_val("loop from", f + 1, b);
        host_fails += expect_val("loop to", e, c);
    } else if (!strcmp(what, "cval")) {             /* expect cval T S VALUE: step S's first component's value */
        tpat_t *tp = pat_of(atoi(a), 0);
        int s = atoi(b) - 1;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("FAIL expect cval: no track %s step %s\n", a, b);
            host_fails++;
            return 1;
        }
        host_fails += expect_val(what, tp->st[s].cval, c);
    } else if (!strcmp(what, "note")) {             /* expect note T PAT S VALUE: five words */
        char t[16], pt[16], st[16], v[16];
        tpat_t *tp;
        int s, got;
        if (sscanf(plat_host_line, "%*s %*s %15s %15s %15s %15s", t, pt, st, v) != 4) {
            printf("FAIL expect note: T PAT S VALUE\n");
            host_fails++;
            return 1;
        }
        tp = pat_of(atoi(t), atoi(pt));
        s = atoi(st) - 1;
        got = !tp || s < 0 || s >= NSTEP ? -1 : host_kit(atoi(t) - 1) ? kit_first(&tp->st[s]) : tp->st[s].note[0];
        if (got != atoi(v)) {
            printf("FAIL expect note %s %s %s == %s, got %d\n", t, pt, st, v, got);
            host_fails++;
        } else
            printf("  ok note %s %s %s == %d\n", t, pt, st, got);
    } else if (!strcmp(what, "pool")) {            /* expect pool T PAT MASK: a random pattern's pitch-class pool */
        char t[16], pt[16], v[16];
        int got;
        if (sscanf(plat_host_line, "%*s %*s %15s %15s %15s", t, pt, v) != 3) {
            printf("FAIL expect pool: T PAT MASK\n");
            host_fails++;
            return 1;
        }
        got = lane_pool_get(pats.lane, atoi(t) - 1, atoi(pt) - 1);
        if (got != (int)strtol(v, 0, 0)) {
            printf("FAIL expect pool %s %s == %s, got 0x%03x\n", t, pt, v, got);
            host_fails++;
        } else
            printf("  ok pool %s %s == 0x%03x\n", t, pt, got);
    } else if (!strcmp(what, "lane")) {            /* expect lane T PAT PARAM N: the steps a lock / motion lane holds */
        char t[16] = {0}, pt[16] = {0}, pn[24] = {0}, nv[16] = {0};
        int ln, got = 0;
        sscanf(plat_host_line, "%*s %*s %15s %15s %23s %15s", t, pt, pn, nv);
        ln = lane_find(pats.lane, atoi(t) - 1, atoi(pt) - 1, param_of(pn));
        for (int i = 0; ln >= 0 && i < NSTEP; i++)
            got += pats.lane[ln].val[i] != LOCK_NONE;
        if ((atoi(nv) == 0) != (got == 0) || (atoi(nv) > 0 && got < atoi(nv))) {
            printf("FAIL expect lane %s %s %s >= %s, got %d\n", t, pt, pn, nv, got);
            host_fails++;
        } else
            printf("  ok lane %s %s %s: %d steps\n", t, pt, pn, got);
    } else if (!strncmp(what, "par", 3) && !strchr(what, '.')) {
        printf("FAIL unknown expect %s\n", what);
        host_fails++;
    } else
        return 0;
    return 1;
}

/* ---- the song commands (tools/demos): what a player writes on the device, in fewer words. Names where the
 * screen has them, so a script reads as the pages do and survives a parameter's index moving:
 *   knob T PARAM VALUE           a knob turned to VALUE as the UI turns it (set_tp: an engine, LFO type or drum
 *                                model starts from its own defaults; FX tracks re-applied). PARAM: a TP_* name
 *                                (below) or its number; VALUE: a number, a name of the value's list (spaces as _),
 *                                a sample's name, or uN = user sample N; a kit's send1 / send2: every key's (the
 *                                kit has no track sends: each key its own, dK.send1)
 *   preset T NAME [ENGINE]       a factory preset by name (exact, else the first holding the word; else, with
 *                                ENGINE, that engine's first, with a warning)
 *   pat T PAT LEN [SCALE [NLEN [GROOVE [SHAPE]]]]   a pattern's length, scale (sixteenths a step: h 1 2 3 4 5 6
 *                                8 16), note length %, groove amount, lock shape
 *   hits T PAT SOUND STRING      a drum sound on the steps: one character a step from step 1 (| and spaces skip):
 *                                . or - none, x 100, X 127, o 80, g 45, 1..9 = 14..126; a step's other sounds stay
 *                                (a drum step has one velocity: the loudest written)
 *   notes T PAT S LEN VEL N1 [N2 [N3 [N4]]]   notes on step S, LEN steps long (decimals: 0.25 steps; 0 = the
 *                                pattern's note length); N a number or a name (C4 = 60, F#3, Bb2)
 *   trick T PAT S NAME VAL[:MODE] [SOUND]  a trick (pulse hold multiply velocity rampup rampdown random porta bend
 *                                tonality jump skiplock skiptrick skip flam) at its value 1..9 (10 random), the black
 *                                keys'; skips' MODE 0 last pass, 1 not the last, 2 only the first. A third replaces the
 *                                second. SOUND (a kit, 1..11): that sound's own, on the step (as a held step's ARP)
 *                                COPIED, A the pattern, B the copy)
 *   chance T PAT S PCT|A:B [SOUND]   the step's condition; SOUND (a kit, 1..11): that sound's own
 *   nudge T PAT S TICKS          -12..12 (24 a step)
 *   lock T PAT S PARAM VALUE     a parameter lock on the step (PARAM / VALUE as knob)
 *   scenedef N P1 .. P10         scene N's pattern for tracks 1-8, COND, THROW (1-based; 0 = pattern 1); used
 *   scenemute N MASK             scene N's mutes: a character a track 1-8, COND, THROW: x muted, . not
 *   song S:R [S:R ...]           the song: scene S (1-based) for R bars (16 sixteenths each)
 *   songloop 0|1
 *   mst NAME VALUE               a master knob (lo mid hi color camount ctone cmix perc mel comp pump) or the
 *                                out page's list (pumpby kick|t1..t8|metro, release, accent on|off, level)
 *   groove NAME                  the project's groove type (swing lilt weave ...)
 *   play T NOTE on|off [VEL]     a key on track T (through its player and the conductor), at any octave
 *   throw NAME on|off perc|mel [T]   a throw (mute stutter repeat echo build floor jumble warble pan octave chop
 *                                ring) held or let go, on the percussive or melodic group, or on track T only
 *   bars N                       run N bars at the tempo (in sixteenths: 0.25 a beat), counted from the start on the
 *                                sequencer's own sixteenths while it plays (the waits never drift)
 *   stats [reset]                the peaks since the last reset: synth and drum voices, guard trips, and the load
 *                                the FM-1 would show (a model: below) */
static const char *const TPN[TP_DRUM0] = {
    "engine", "e1", "e2", "e3", "e4", "vmode", "porta", "bend", "volume", "a", "d", "s", "r", "fa", "fd", "fs", "fr",
    "cut", "res", "fenv", "ktrk", "ftype", "send1", "send2", "ltype", "lspeed", "lamt", "ldest", "lx", "lx2",
    "ctype", "camt", "ctone", "cmix", "x1", "x2", "x3", "x4", "oct", "player", "p1", "p2", "p3", "p4", "ap1", "ap2",
    "ap3", "ap4", "level", "pan", "brain", "chan"};
_Static_assert(TP_X1 == 34 && TP_OCT == 38 && TP_PLAYER == 39 && TP_CHAN == TP_DRUM0 - 1,
               "TPN: a name for every TP_* in its place");
static const char *const DPN[DP_N] = {"model", "k1", "k2", "k3", "k4", "random", "pan", "volume", "mode", "attack",
                                      "hold", "decay", "lag", "cut", "res", "fenv", "drive", "ftype", "send1",
                                      "send2"};
static int ieq(const char *a, const char *b)       /* names alike: case and '_' for ' ' */
{
    for (; *a && *b; a++, b++) {
        char x = *a == '_' ? ' ' : *a, y = *b == '_' ? ' ' : *b;
        if (x >= 'A' && x <= 'Z')
            x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z')
            y = (char)(y + 32);
        if (x != y)
            return 0;
    }
    return !*a && !*b;
}
static int isnum(const char *s) { return *s && strspn(s + (*s == '-'), "0123456789") == strlen(s + (*s == '-')); }
static void host_die(const char *what, const char *s)
{
    printf("demo: %s \"%s\" (line: %s)\n", what, s, plat_host_line);
    exit(2);
}
static int param_of(const char *s)                 /* a TP_* name, dK.NAME (drum key K 1..11), or a number */
{
    int k;
    if (isnum(s))
        return atoi(s);
    if (s[0] == 'd' && s[1] >= '1' && s[1] <= '9') {
        int key = atoi(s + 1);
        const char *dot = strchr(s, '.');
        if (dot && key >= 1 && key <= NDRUM)
            for (k = 0; k < DP_N + DPX_N; k++)       /* (k5..k8: the key's knobs 5..8, TP_DRUMX) */
                if (k < DP_N ? ieq(dot + 1, DPN[k]) : (dot[1] == 'k' && dot[2] == (char)('5' + k - DP_N) && !dot[3]))
                    return k < DP_N ? TP_DRUM(key - 1, k) : TP_DRUMX(key - 1, k - DP_N);
    }
    for (k = 0; k < TP_DRUM0; k++)
        if (ieq(s, TPN[k]))
            return k;
    if (ieq(s, "fine"))                             /* knit's osc 2 fine (TP_O2FINE, after the kit's) */
        return TP_O2FINE;
    if (ieq(s, "locut"))                            /* the low cut (TP_LOCUT: ENV's Filter, KNOB 1) */
        return TP_LOCUT;
    if (ieq(s, "rup"))                              /* the random player's octaves up (TP_RUP; p4 its octaves down) */
        return TP_RUP;
    host_die("no parameter", s);
    return 0;
}
static int value_of(int t, int p, const char *s)   /* a number, a name of the value's list, uN */
{
    const tp_info_t *in = t < NTRK ? tp_info_par(p, proj.trk[t].par) : 0;
    if (in && in->kind == PK_NAMES && in->names)
        for (int k = in->lo; k <= in->hi; k++)
            if (in->names[k] && ieq(s, in->names[k]))
                return k;
    if (s[0] == 'u' && isnum(s + 1))
        return smp_factory() + atoi(s + 1) - 1;
    if (in && in->kind == PK_SAMPLE)                /* a sample by its name: "ah", "break" */
        for (int k = 0; k < smp_slots(); k++)
            if (ieq(s, smp_name(k)))
                return k;
    if (t == AUX_FX1 || t == AUX_FX2)
        for (int k = 0; k < NFXPICK; k++)
            if (p == TP_ENGINE && ieq(s, fx_pick_name(k)))
                return k;
    if (!isnum(s))
        host_die("no value", s);
    return atoi(s);
}
static int note_of(const char *s)                  /* 60, C4, F#3, Bb2 */
{
    static const int8_t L[7] = {9, 11, 0, 2, 4, 5, 7};   /* a .. g */
    int n, i = 1;
    char c = s[0];
    if (isnum(s))
        return atoi(s);
    if (c >= 'a' && c <= 'g')
        c = (char)(c - 32);
    if (c < 'A' || c > 'G')
        host_die("no note", s);
    n = L[c - 'A'];
    if (s[1] == '#')
        n++, i++;
    else if (s[1] == 'b')
        n--, i++;
    return n + 12 * (atoi(s + i) + 1);
}
static int words(char *buf, char **w, int max)     /* the script's line in words (w[0] the command) */
{
    int n = 0;
    char *p;
    snprintf(buf, 512, "%s", plat_host_line);
    for (p = strtok(buf, " \t\r\n"); p && n < max; p = strtok(0, " \t\r\n")) {
        if (p[0] == '#')
            break;
        w[n++] = p;
    }
    return n;
}
static tpat_t *pat_or_die(const char *t, const char *p)
{
    tpat_t *tp = pat_of(atoi(t), atoi(p));
    if (!tp || atoi(p) < 1)
        host_die("no track / pattern", plat_host_line);
    return tp;
}
static step_t *step_or_die(tpat_t *tp, const char *s)
{
    int k = atoi(s) - 1;
    if (k < 0 || k >= NSTEP)
        host_die("no step", s);
    return &tp->st[k];
}

/* the peaks, every simulated millisecond: the voices, and the load the FM-1's Status page would show, by a model
 * of its stages (tools/perf_read.py: what each took on the FM-1, 2026-10-18; tests/scenarios/loadmodel.xy checks the
 * fit to tools/measure_load.sh, tools/demos/device_load.py the songs'). A block is a serial part on the first core
 * (the sequencer, a stretch's set-up, the mix, the master: idle LOAD_IDLE, a little more playing; the lofi and
 * the phaser, which run in time there) and a parallel part: the second core renders the effects a block behind
 * (the delay, the reverbs, the chorus: each its cost awake, a little asleep: fx_awake) and voices [0, k) (engine.c
 * split_at), the first the rest and the drum tracks, and waits for the second. The voices cost by split_at's units
 * (synth_voice_cost: an ordinary voice 4, LOAD_UNIT % of a block a unit; a drum voice 2, a drum track sounding 1).
 * A block where notes start or drums hit costs more on the first core (their set-up, in the sequencer's stage:
 * LOAD_HIT a hit, LOAD_NOTE a note). With one core both halves are on the first. */
static uint32_t st_ms, st_syn, st_drum, st_guard0, st_hi_ms;
static float st_load, st_load_sum;
#define LOAD_IDLE 9.5f
#define LOAD_PLAY 1.5f
#define LOAD_UNIT 1.5f                                      /* a cost unit, % of a block: an ordinary voice is 4 (the
                                                             * FM-1, tools/preset_prof.py 2026-10-19: 1.36 x the 1.1 of
                                                             * 2026-10-18's engines) */
#define LOAD_SYNCFX 3.0f                                   /* the lofi or the phaser, in time on the first core */
#define LOAD_DRUM_VOICE 2
#define LOAD_DRUM_TRACK 1
#define LOAD_HIT 4.5f
#define LOAD_NOTE 1.5f
#define LOAD_HIT_MS 6                                      /* a block, 5.8 ms */
static float fx_cost(int k)                                /* an effect a block behind, on the second core (%) */
{
    int pick = fx_type[k], type = fx_pick_type(pick);
    if (!fx_lags(FXS(k)))
        return 0.0f;
    if (!fx_awake(FXS(k)))
        return 0.7f;
    return type == FXT_DELAY ? 3.9f : type == FXT_CHORUS ? 3.0f : pick == FXT_REVERB ? 10.4f : 7.5f;
}
static float load_model(int *nsyn, int *ndrum)
{
    static uint32_t hits0, notes0;
    static float hit_ring[LOAD_HIT_MS], hit_pct;   /* each millisecond's hits and notes, the last LOAD_HIT_MS: a hit
                                                     * costs its share for LOAD_HIT_MS ms, then leaves the sum */
    static int hit_at;
    int k, v0 = 0, v1 = 0, n = 0, t;
    float serial = LOAD_IDLE + (seq.playing ? LOAD_PLAY : 0.0f), c0, c1, fx_left;
    *ndrum = 0;
    for (int i = 0; i < NVOICE; i++)
        n += synth_sounding(SY, i, i + 1);
    for (t = 0; t < NTRK; t++) {
        int nv = eng_drum[t] && dl_slot[t] != 0xFFu ? drumline_voices(DL(t)) : 0;
        if (nv) {
            v0 += LOAD_DRUM_TRACK + LOAD_DRUM_VOICE * nv;
            *ndrum += nv;
        }
    }
    {   /* hits and notes since the last millisecond */
        float now = LOAD_HIT * (float)(host_drum_hits - hits0) + LOAD_NOTE * (float)(host_note_ons - notes0);
        hit_pct += now - hit_ring[hit_at];
        hit_ring[hit_at] = now;
        hit_at = (hit_at + 1) % LOAD_HIT_MS;
        if (hit_pct < 0.0f)
            hit_pct = 0.0f;
        hits0 = host_drum_hits;
        notes0 = host_note_ons;
    }
    {   /* the effects' job runs on the second core from the block's start, beside the sequencer: what is left of it
         * when the voices start shares the second core with them (engine.c render_sub) */
        float seq_part = (seq.playing ? LOAD_PLAY : 0.0f) + hit_pct;
        fx_left = fx_cost(0) + fx_cost(1) - seq_part;
        if (fx_left < 0.0f)
            fx_left = 0.0f;
    }
    k = (int)split_at((int)(fx_left / LOAD_UNIT + 0.5f), NVOICE);
    for (int i = 0; i < NVOICE; i++)
        if (synth_sounding(SY, i, i + 1))
            *(i < k ? &v1 : &v0) += synth_voice_cost(SY, i);
    serial += hit_pct;
    *nsyn = n;
    for (t = 0; t < 2; t++)
        if (!fx_lags(FXS(t)) && fx_awake(FXS(t)))
            serial += LOAD_SYNCFX;
    c0 = LOAD_UNIT * (float)v0;
    c1 = LOAD_UNIT * (float)v1 + fx_left;
    return serial + (engine_core2_state() == 1 ? (c0 > c1 ? c0 : c1) : c0 + c1);
}
/* the model's load over MS milliseconds of the device, its mean and peak (the "meter" command; expect model_avg,
 * model_peak) */
static void meter_run(uint32_t ms)
{
    double sum = 0.0;
    meter_peak = 0.0f;
    for (uint32_t i = 0; i < ms; i++) {
        float l;
        run_ms(1);
        l = host_load;
        sum += l;
        if (l > meter_peak)
            meter_peak = l;
    }
    meter_avg = ms ? (float)(sum / ms) : 0.0f;
    printf("meter: %u ms, model load mean %.1f %%, peak %.1f %%, voices %d\n", ms, meter_avg, meter_peak, eng_voices);
}
void app_host_ms(void)
{
    int ns, nd;
    float l = host_load = load_model(&ns, &nd);      /* (every millisecond: the model keeps its hits' time) */
    if (!seq.playing)
        return;
    st_ms++;
    st_load_sum += l;
    if (l > st_load)
        st_load = l;
    if (l > 85.0f)
        st_hi_ms++;
    if ((uint32_t)ns > st_syn)
        st_syn = (uint32_t)ns;
    if ((uint32_t)nd > st_drum)
        st_drum = (uint32_t)nd;
}
static void stats_print(void)
{
    printf("stats: %.1f s playing, peak synth voices %u (of %d), peak drum voices %u, guard trips %u; "
           "model load peak %.0f %%, mean %.0f %%, over 85 %% for %u ms\n", st_ms / 1000.0, st_syn, NVOICE, st_drum,
           (unsigned)(eng_guard_count - st_guard0), st_load, st_ms ? st_load_sum / (float)st_ms : 0.0f, st_hi_ms);
    printf("look-ahead: at most %u calls a block, %u found the queue full\n", (unsigned)engine_lookahead_most(),
           (unsigned)engine_lookahead_lost());
}

/* a master value as a script writes it: a number, or for pumpby kick / t1..t8 / metro, for accent on / off */
static int mst_value(int k, const char *v)
{
    if (k == MS_PUMP_BY) {
        if (ieq(v, "kick"))
            return PB_KICK;
        if ((v[0] == 't' || v[0] == 'T') && v[1] >= '1' && v[1] <= '6' && !v[2])
            return PB_T1 + v[1] - '1';
    }
    if (k == MS_PUMP_ACC && (ieq(v, "on") || ieq(v, "off")))
        return ieq(v, "on");
    if (!(v[0] >= '0' && v[0] <= '9'))
        host_die("not a master value", v);
    return clampi(atoi(v), 0, master_max(k));
}
static void host_env(void)                          /* LOOM_SOLO, LOOM_MST (once) */
{
    static int done;
    const char *e;
    if (done)
        return;
    done = 1;
    if ((e = getenv("LOOM_SOLO")) && *e) {
        char b[128], *p;
        uint16_t m = 0;
        snprintf(b, sizeof b, "%s", e);
        for (p = strtok(b, ", "); p; p = strtok(0, ", "))
            m |= (uint16_t)(!strcmp(p, "fx1") ? 1u << 8 : !strcmp(p, "fx2") ? 1u << 9
                            : atoi(p) >= 1 && atoi(p) <= 8 ? 1u << (atoi(p) - 1) : 0u);
        synth_host_solo = m;
    }
    if ((e = getenv("LOOM_LOOKAHEAD")) && *e)       /* the sequencer a block ahead (engine.c), or live as before */
        engine_lookahead(atoi(e) != 0);
    if ((e = getenv("LOOM_LOAD")) && *e)            /* the guard's input fixed (a script's "load N" still wins) */
        load_force = atoi(e);
#ifdef GFX_AUDIT
    if ((e = getenv("LOOM_MARGIN")) && *e)          /* the layout audit's margin check: labels N px apart (gfx_thetapesuite.c) */
        ga_margin = atoi(e);
#endif
    if ((e = getenv("LOOM_MST")) && *e)
        fx_host_stage = !strcmp(e, "raw") ? 0 : !strcmp(e, "eq") ? 1 : !strcmp(e, "comp") ? 3 : 9;
}
static void mst_override(void)                      /* LOOM_MSTSET: knobs held where it says */
{
    const char *e = getenv("LOOM_MSTSET");
    char b[256], *p;
    if (!e || !*e)
        return;
    snprintf(b, sizeof b, "%s", e);
    for (p = strtok(b, ","); p; p = strtok(0, ",")) {
        char *eq = strchr(p, '=');
        int k;
        if (!eq)
            continue;
        *eq = 0;
        for (k = 0; k < NMS && !ieq(p, MN[k]); k++)
            ;
        if (k < NMS) {
            proj.master[k] = (uint8_t)mst_value(k, eq + 1);
            engine_master(k, proj.master[k]);
        }
    }
}

static int song_cmd(const char *cmd)
{
    char buf[512], *w[80];
    int n = words(buf, w, 80), t, k;
    host_env();
    if (!strcmp(cmd, "knob")) {                     /* knob T PARAM VALUE */
        if (n < 4)
            host_die("knob T PARAM VALUE", "");
        t = atoi(w[1]) - 1;
        if (t < 0 || t >= NALLTRK)
            host_die("no track", w[1]);
        k = param_of(w[2]);
        if (t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE && (k == TP_SEND1 || k == TP_SEND2)) {
            int v = value_of(t, k, w[3]);         /* a kit's send1 / send2: every key's (it has no track sends) */
            for (int d = 0; d < DL_NSOUND; d++)
                set_tp(t, TP_DRUM(d, k == TP_SEND1 ? DP_SEND1 : DP_SEND2), v);
        } else
            set_tp(t, k, value_of(t, k, w[3]));
        run_ms(1);
    } else if (!strcmp(cmd, "listdump")) {          /* listdump: the page's SEL list, a row a line (the menu inventory) */
        static const char *const KIND[] = {"knob", "more", "action", "pick", "note", "head"};
        list_build();
        for (uint32_t i = 0; i < lst.n; i++) {
            int k = lst.row[i].kind, set = k == LK_PICK && pick_sets(lst.row[i].id);
            printf("LIST\t%s\t%s\t%s\t%s\n", page_name_of(ui.page, sel_trk()), KIND[k % 6],
                   k == LK_PICK ? (set ? "setting" : "choice") : "", lst.row[i].name);
        }
    } else if (!strcmp(cmd, "large")) {             /* large 0|1: large type (Setup > SEL > LARGE TYPE) off or on */
        large_type_set(n > 1 && atoi(w[1]) != 0);
        run_ms(40);
    } else if (!strcmp(cmd, "usersave")) {          /* usersave T SLOT: track T's sound as user preset SLOT (1..16) */
        t = atoi(w[1]) - 1;
        k = n > 2 ? atoi(w[2]) - 1 : -1;
        if (t < 0 || t >= NTRK || k < 0 || k >= NUSER_PRESETS)
            host_die("usersave T SLOT", "");
        proj.trk_sel = (uint8_t)t;
        save_user_preset(k);
        run_ms(1);
    } else if (!strcmp(cmd, "preset") && n > 2 && (w[2][0] == 'U' || w[2][0] == 'u') && isnum(w[2] + 1)) {
        t = atoi(w[1]) - 1;                         /* preset T Uk: user preset k (1..16) */
        k = atoi(w[2] + 1) - 1;
        if (t < 0 || t >= NTRK || k < 0 || k >= NUSER_PRESETS || !preset_apply(t, NPRESETS + k))
            host_die("no user preset", w[2]);
        run_ms(1);
    } else if (!strcmp(cmd, "apmeasure")) {         /* Adjust's pictures: ink top/bottom from their middle (h 60, 76) */
        for (int pic = 1; pic <= AP_SUN; pic++)
            for (int hh = 60; hh <= 76; hh += 16) {
                int top = 999, bot = -999;
                static uint16_t ref[240 * 136];
                cv_begin(240, 136, K_BG);
                memcpy(ref, cv_px, sizeof ref);
                for (int vi = 0; vi <= 10; vi++) {
                    cv_begin(240, 136, K_BG);
                    ap_draw(pic, 120.0f, 68.0f, hh == 60 ? 54.0f : 50.0f, (float)hh, (float)vi / 10.0f, vi * 127 / 10, KNOB_C[0]);
                    for (int y = 0; y < 136; y++)
                        for (int x = 0; x < 240; x++)
                            if (cv_px[y * 240 + x] != ref[y * 240 + x]) {
                                if (y - 68 < top) top = y - 68;
                                if (y - 68 > bot) bot = y - 68;
                            }
                }
                printf("AP %d h %d top %d bot %d\n", pic, hh, top, bot);
            }
    } else if (!strcmp(cmd, "preset")) {            /* preset T NAME [ENGINE] (NAME: _ for spaces) */
        int pick = -1;
        t = atoi(w[1]) - 1;
        if (n < 3 || t < 0 || t >= NTRK)
            host_die("preset T NAME", "");
        for (k = 0; k < NPRESETS && pick < 0; k++)
            if (ieq(w[2], PRESETS[k].name))
                pick = k;
        for (k = 0; k < NPRESETS && pick < 0; k++) {
            char nm[32];
            snprintf(nm, sizeof nm, "%s", w[2]);
            for (char *q = nm; *q; q++)
                if (*q == '_')
                    *q = ' ';
            if (strstr(PRESETS[k].name, nm))
                pick = k;
        }
        if (pick < 0 && n > 3) {
            for (k = 0; k < NENGINE; k++)
                if (ieq(w[3], EG_NAME[k]))
                    pick = preset_first(k);
            if (pick >= 0)
                printf("demo: no preset \"%s\": %s's first, \"%s\"\n", w[2], w[3], PRESETS[pick].name);
        }
        if (pick < 0)
            host_die("no preset", w[2]);
        load_preset(t, &PRESETS[pick]);
        if (!strcmp(w[n - 1], "+sends")) {          /* (+sends: the preset's own FX sends, as the FM-1 was measured
                                                     * with them: loadmodel; loading leaves them 0 since 2026-12-04) */
            proj.trk[t].par[TP_SEND1] = PRESETS[pick].par[TP_SEND1];
            proj.trk[t].par[TP_SEND2] = PRESETS[pick].par[TP_SEND2];
            engine_set_all(t);
        }
        run_ms(1);
    } else if (!strcmp(cmd, "pat")) {               /* pat T PAT LEN [SCALE [NLEN [GROOVE [SHAPE]]]] */
        static const char *const SC[NTS] = {"h", "1", "2", "3", "4", "5", "6", "8", "16"};
        tpat_t *tp = pat_or_die(w[1], w[2]);
        if (n < 4)
            host_die("pat T PAT LEN ...", "");
        tp->len = (uint8_t)(atoi(w[3]) < 1 ? 1 : atoi(w[3]) > NSTEP ? NSTEP : atoi(w[3]));
        if (n > 4) {
            for (k = 0; k < NTS && strcmp(w[4], SC[k]); k++)
                ;
            if (k == NTS)
                host_die("no scale", w[4]);
            tp->scale = (uint8_t)k;
        }
        if (n > 5)
            tp->nlen = (uint8_t)atoi(w[5]);
        if (n > 6)
            tp->groove = (int8_t)atoi(w[6]);
        if (n > 7)
            tp->shape = (uint8_t)atoi(w[7]);
    } else if (!strcmp(cmd, "tapenote")) {          /* tapenote T BAR SIX KEY [VEL [LEN [TICKS]]]: a note on the tape
                                                     * (TICKS: that many of a sixteenth's 24 late, off the grid) */
        int t = atoi(w[1]) - 1, bar = atoi(w[2]) - 1, six = atoi(w[3]) - 1, key = n > 4 ? note_of(w[4]) : 0;
        int vel = n > 5 ? atoi(w[5]) : 100, len = n > 6 ? atoi(w[6]) : 1, late = n > 7 ? atoi(w[7]) : 0;
        uint32_t f;
        if (n < 5 || t < 0 || t >= TAPE_N || bar < 0 || bar >= TAPE_BARS || six < 0 || six > 15 || key < 1)
            host_die("tapenote T BAR SIX KEY [VEL [LEN]]", "");
        f = plat_lock();
        tape_insert(&pats.tape, (uint32_t)bar * TAPE_TPB + (uint32_t)six * TAPE_TPS + (uint32_t)(late & 23), t, key, vel,
                    (uint32_t)(len > 0 ? len : 1) * TAPE_TPS, 0);
        plat_unlock(f);
        seq_tape_edited(&seq);
    } else if (!strcmp(cmd, "tapefill")) {          /* tapefill N [FROM]: N notes over tracks 1-6 from bar FROM (1),
                                                     * keys, lengths and times scattered (2026-11-26: UNDO's test) */
        int cnt = n > 1 ? atoi(w[1]) : 0, from = n > 2 ? atoi(w[2]) - 1 : 0;
        uint32_t rnd = 12345u, t = (uint32_t)(from > 0 ? from : 0) * TAPE_TPB, f;
        f = plat_lock();
        for (int i = 0; i < cnt && t < TAPE_END - TAPE_TPB; i++) {
            rnd = rnd * 1103515245u + 12345u;
            t += 1u + (rnd >> 16) % 17u;
            if (tape_insert(&pats.tape, t, (int)(rnd >> 8) % TAPE_N, 36 + (int)((rnd >> 20) % 48u), 20 + (int)((rnd >> 4) % 100u),
                            1u + (rnd >> 12) % 60u, 0) < 0)
                break;
        }
        plat_unlock(f);
        seq_tape_edited(&seq);
    } else if (!strcmp(cmd, "tapehits")) {          /* tapehits T SOUND STRING...: a kit's hits from bar 1 (hits's
                                                     * letters, a sixteenth each) */
        int t = atoi(w[1]) - 1, snd = atoi(w[2]), s = 0;
        uint32_t f;
        if (n < 4 || t < 0 || t >= TAPE_N || snd < 1 || snd > NDRUM)
            host_die("tapehits T SOUND STRING", "");
        f = plat_lock();
        for (int i = 3; i < n; i++)
            for (const char *q = w[i]; *q; q++) {
                int vel = *q == 'x' ? 100 : *q == 'X' ? 127 : *q == 'o' ? 80 : *q == 'g' ? 45
                        : (*q >= '1' && *q <= '9') ? (*q - '0') * 14 : 0;
                if (*q == '|')
                    continue;
                if (vel)
                    tape_insert(&pats.tape, (uint32_t)s * TAPE_TPS, t, snd, vel, TAPE_TPS, 0);
                s++;
            }
        plat_unlock(f);
        seq_tape_edited(&seq);
    } else if (!strcmp(cmd, "tapekeep")) {          /* tapekeep T A B: empty paper kept on track T, bars A .. B (from 1;
                                                     * as a recording without notes leaves it, 2026-12-13) */
        int t = atoi(w[1]) - 1, a = n > 2 ? atoi(w[2]) : 0, b = n > 3 ? atoi(w[3]) : a;
        if (n < 3 || t < 0 || t >= TAPE_N || a < 1 || b < a || b > TAPE_BARS)
            host_die("tapekeep T A B", "");
        for (int q = a - 1; q < b; q++)
            tape_keep_set(&pats.tape, t, q, 1);
    } else if (!strcmp(cmd, "tapecut")) {           /* tapecut T B: a cut on track T at bar B's start (from 1; T 0: every
                                                     * tape, 2026-12-14) */
        int t = atoi(w[1]), b = n > 2 ? atoi(w[2]) : 0;
        if (n < 3 || t < 0 || t > TAPE_N || b < 2 || b > TAPE_BARS)
            host_die("tapecut T B", "");
        for (int k = t ? t - 1 : 0; k < (t ? t : TAPE_N); k++)
            tape_cut_set(&pats.tape, k, b - 1, 1);
    } else if (!strcmp(cmd, "tapeloop")) {          /* tapeloop IN OUT: the loop on, bars IN .. OUT (from 1) */
        int a = atoi(w[1]), b = n > 2 ? atoi(w[2]) : a;
        if (n < 2 || a < 1 || b < a || b > TAPE_BARS)
            host_die("tapeloop IN OUT", "");
        pats.tape.loop_in = (uint16_t)(a - 1);
        pats.tape.loop_out = (uint16_t)b;
        pats.tape.loop_on = 1;
    } else if (!strcmp(cmd, "hits")) {              /* hits T PAT SOUND STRING... */
        tpat_t *tp = pat_or_die(w[1], w[2]);
        int snd = atoi(w[3]), s = 0;
        if (n < 5 || snd < 1 || snd > NDRUM)
            host_die("hits T PAT SOUND STRING", "");
        for (int i = 4; i < n; i++)
            for (const char *q = w[i]; *q; q++) {
                int vel = *q == 'x' ? 100 : *q == 'X' ? 127 : *q == 'o' ? 80 : *q == 'g' ? 45
                        : (*q >= '1' && *q <= '9') ? (*q - '0') * 14 : 0;
                step_t *st;
                if (*q == '|')
                    continue;
                if (s >= NSTEP)
                    host_die("more than 64 steps", w[i]);
                st = &tp->st[s++];
                if (!vel)
                    continue;
                kit_add(st, snd);
                if (vel > st->vel)
                    st->vel = (uint8_t)vel;
            }
    } else if (!strcmp(cmd, "notes")) {             /* notes T PAT S LEN VEL N1 [N2 [N3 [N4]]] */
        tpat_t *tp = pat_or_die(w[1], w[2]);
        step_t *st = step_or_die(tp, w[3]);
        uint8_t nn[SN];
        int m = 0;
        if (n < 7)
            host_die("notes T PAT S LEN VEL N1 ..", "");
        for (int i = 6; i < n && m < SN; i++)
            nn[m++] = (uint8_t)note_of(w[i]);
        step_set_notes(st, nn, m, atoi(w[5]));
        k = (int)(atof(w[4]) * 4.0 + 0.5);
        st->len = (uint8_t)(k > 0 ? step_len_code(k) : 0);
    } else if (!strcmp(cmd, "trick")) {             /* trick T PAT S NAME VAL[:MODE] */
        static const char *const TN[NSC] = {"none", "pulse", "hold", "multiply", "velocity", "rampup", "rampdown",
                                            "random", "porta", "bend", "tonality", "jump", "skiplock", "skiptrick",
                                            "skip", "flam"};
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        int v;
        if (n < 6)
            host_die("trick T PAT S NAME VAL", "");
        for (k = 1; k < NSC && !ieq(w[4], TN[k]); k++)
            ;
        if (k == NSC)
            host_die("no trick", w[4]);
        v = atoi(w[5]) - 1;
        if (v < 0 || v > (k == SC_JUMP ? JUMP_LAST : SC_RANDOM_VAL))
            host_die("a trick's value is 1..10 (a jump's 1..22)", w[5]);
        if (sc_is_skip(k))
            v = SK_VAL(v, strchr(w[5], ':') ? atoi(strchr(w[5], ':') + 1) : 0);
        if (n > 6) {                                /* a kit sound's own */
            int t = atoi(w[1]) - 1, pt = atoi(w[2]) - 1, sn = atoi(w[3]) - 1, snd = atoi(w[6]) - 1;
            hit_t h;
            if (!host_kit(t) || snd < 0 || snd >= NDRUM || !kit_has(st, snd + 1))
                host_die("trick .. SOUND: a sound on a kit's step", w[6]);
            hit_get(t, pt, sn, snd, &h);
            if (!h.comp || h.comp == k)
                h.comp = (uint8_t)k, h.cval = (uint8_t)v;
            else
                h.comp2 = (uint8_t)k, h.cval2 = (uint8_t)v;
            if (hit_put(t, pt, sn, snd, &h) != HIT_OK)
                host_die("trick: no lane or room", w[6]);
        } else if (!st->comp || st->comp == k) {
            st->comp = (uint8_t)k;
            st->cval = (uint8_t)v;
        } else {
            st->comp2 = (uint8_t)k;
            st->cval2 = (uint8_t)v;
        }
    } else if (!strcmp(cmd, "chance")) {            /* chance T PAT S PCT|A:B */
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        if (n < 5)
            host_die("chance T PAT S PCT|A:B", "");
        if (strchr(w[4], ':')) {
            int A = atoi(w[4]), B = atoi(strchr(w[4], ':') + 1), a2, b2;
            for (k = 0; k < COND_NAB; k++) {
                cond_ab(k, &a2, &b2);
                if (a2 == A && b2 == B)
                    break;
            }
            if (k == COND_NAB)
                host_die("no cycle", w[4]);
            k += COND_AB;
        } else
            k = atoi(w[4]);
        if (n > 5) {                                /* a kit sound's own */
            int t = atoi(w[1]) - 1, pt = atoi(w[2]) - 1, sn = atoi(w[3]) - 1, snd = atoi(w[5]) - 1;
            hit_t h;
            if (!host_kit(t) || snd < 0 || snd >= NDRUM || !kit_has(st, snd + 1))
                host_die("chance .. SOUND: a sound on a kit's step", w[5]);
            hit_get(t, pt, sn, snd, &h);
            h.cond = (uint8_t)k;
            if (hit_put(t, pt, sn, snd, &h) != HIT_OK)
                host_die("chance: no lane or room", w[5]);
        } else
            st->cond = (uint8_t)k;
    } else if (!strcmp(cmd, "nudge")) {
        step_t *st = step_or_die(pat_or_die(w[1], w[2]), w[3]);
        st->nudge = (int8_t)atoi(w[4]);
    } else if (!strcmp(cmd, "lock")) {              /* lock T PAT S PARAM VALUE */
        int p, l, s = atoi(w[3]) - 1;
        if (n < 6 || s < 0 || s >= NSTEP)
            host_die("lock T PAT S PARAM VALUE", "");
        pat_or_die(w[1], w[2]);
        t = atoi(w[1]) - 1;
        p = param_of(w[4]);
        if (p < 0 || p >= NTP)
            host_die("no parameter", w[4]);
        l = lane_find(pats.lane, t, atoi(w[2]) - 1, p);
        if (l < 0)
            l = lane_alloc(pats.lane, t, atoi(w[2]) - 1, p);
        if (l < 0)
            host_die("the lanes are full", "");
        pats.lane[l].val[s] = (uint8_t)value_of(t, p, w[5]);
    } else if (!strcmp(cmd, "scenedef")) {          /* scenedef N P1 .. P10 */
        int sc = atoi(w[1]) - 1;
        if (sc < 0 || sc >= NSCENE)
            host_die("no scene", w[1]);
        for (t = 0; t < NSEQT; t++)
            pats.scene[sc].pat[t] = (uint8_t)(n > 2 + t && atoi(w[2 + t]) > 0 ? (atoi(w[2 + t]) - 1) % NPATT : 0);
        pats.scene[sc].used = 1;
        pats.scene[sc].brain_key = seq.brain_key;
        pats.scene[sc].brain_scale = seq.brain_scale;
    } else if (!strcmp(cmd, "scenemute")) {         /* scenemute N MASK */
        int sc = atoi(w[1]) - 1;
        uint16_t m = 0;
        if (sc < 0 || sc >= NSCENE || n < 3)
            host_die("scenemute N MASK", "");
        for (t = 0; t < NSEQT && w[2][t]; t++)
            if (w[2][t] == 'x')
                m |= (uint16_t)(1u << t);
        pats.scene[sc].mute = m;
    } else if (!strcmp(cmd, "song")) {              /* song S:R ... */
        pats.song.len = 0;
        for (int i = 1; i < n && pats.song.len < NSONG; i++) {
            int sc = atoi(w[i]) - 1, r = strchr(w[i], ':') ? atoi(strchr(w[i], ':') + 1) : 1;
            if (sc < 0 || sc >= NSCENE || r < 1 || r > SONG_BARS)
                host_die("a song slot is S:R (scene 1..32, 1..64 bars)", w[i]);
            pats.song.slot[pats.song.len].scene = (uint8_t)sc;
            pats.song.slot[pats.song.len++].rep = (uint8_t)r;
        }
    } else if (!strcmp(cmd, "songloop"))
        pats.song.loop = (uint8_t)(atoi(w[1]) != 0);
    else if (!strcmp(cmd, "mst")) {                 /* mst NAME VALUE (MN: the knobs, then pumpby, release, accent,
                                                     * level: the out page's list) */
        for (k = 0; k < NMS && !ieq(w[1], MN[k]); k++)
            ;
        if (k == NMS || n < 3)
            host_die("no master knob", w[1]);
        proj.master[k] = (uint8_t)mst_value(k, w[2]);
        engine_master(k, proj.master[k]);
        mst_override();
        run_ms(1);
    } else if (!strcmp(cmd, "groove")) {
        for (k = 0; k < NGROOVE && !ieq(w[1], GR_NAME[k]); k++)
            ;
        if (k == NGROOVE)
            host_die("no groove", w[1]);
        set_groove_type(k);
    } else if (!strcmp(cmd, "play")) {              /* play T NOTE on|off [VEL] */
        if (n < 4)
            host_die("play T NOTE on|off [VEL]", "");
        engine_key(atoi(w[1]) - 1, note_of(w[2]), !strcmp(w[3], "on"), n > 4 ? atoi(w[4]) : 100);
        run_ms(1);
    } else if (!strcmp(cmd, "bars")) {              /* on the sequencer's sixteenths while it plays: no drift */
        static uint32_t mark;
        uint32_t six = (uint32_t)(atof(w[1]) * 16.0 + 0.5), guard = 0;
        if (!seq.playing) {
            run_ms((uint32_t)(atof(w[1]) * 240000.0 / seq_tempo(&seq) + 0.5));
            mark = 0;
        } else {
            if (seq.step_tick + 1u < mark)          /* (started again) */
                mark = 0;
            mark += six;
            while (seq.playing && seq.step_tick < mark && guard++ < 600000u)
                run_ms(1);
        }
    }
    else if (!strcmp(cmd, "work"))                     /* work: the blocks' work since the last (LOOM_WORK=1) */
        work_print();
    else if (!strcmp(cmd, "seqbench"))                 /* seqbench BARS [FILE]: the sequencer alone (LOOM_WORK=1) */
        seq_bench(n > 1 ? atoi(w[1]) : 64, n > 2 ? w[2] : 0);
    else if (!strcmp(cmd, "seqfire"))                  /* seqfire N [SIXTEENTH]: one firing call, replayed N times */
        seq_fire(n > 1 ? atoi(w[1]) : 1000, n > 2 ? atoi(w[2]) : 1);
    else if (!strcmp(cmd, "stats")) {
        if (n > 1 && !strcmp(w[1], "reset")) {     /* (quietly) */
            st_ms = st_syn = st_drum = st_hi_ms = 0;
            st_load = st_load_sum = 0.0f;
            st_guard0 = eng_guard_count;
            mst_override();
        } else
            stats_print();
    } else
        return 0;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    if (song_cmd(cmd))
        return 1;
    if (!strcmp(cmd, "expect"))
        return expect_more(a, b, c, d);
    if (!strcmp(cmd, "row")) {                      /* row NAME: the open list's row of that name picked (as SELECT
                                                     * would: remembered), whatever the order; none: a failure */
        const char *nm = plat_host_line + 3;
        size_t l;
        while (*nm == ' ')
            nm++;
        l = strcspn(nm, "\r\n");
        while (l && nm[l - 1] == ' ')
            l--;
        list_build();
        for (int r = 0; r < lst.n; r++)
            if (list_pickable(r) && strlen(lst.row[r].name) == l && !strncmp(lst.row[r].name, nm, l)) {
                list_move(r - lst.sel);
                run_ms(80);
                return 1;
            }
        printf("  FAIL row %.*s: not in the list%s\n", (int)l, nm, lst.open ? "" : " (no list open)");
        host_fails++;
        return 1;
    }
    if (!strcmp(cmd, "param")) {             /* param T P V */
        int t = atoi(a) - 1, p = param_of(b), v = atoi(c);
        if (t < 0 || t >= NALLTRK || p < 0 || p >= NTP) {
            printf("no param %s %s\n", a, b);
            exit(2);
        }
        proj.trk[t].par[p] = (uint8_t)v;
        engine_set(t, p, v);
        run_ms(1);
    } else if (!strcmp(cmd, "fontsheet")) {         /* fontsheet: every face the app draws with, a line each, on
                                                     * the screen (a "shot" after it; 2026-11-26) */
        static const char *const NM[8] = {"12", "15", "15B", "18", "20", "21", "23", "31"};
        const loom_font_t *F[8] = {&FONT_12, &FONT_15, &FONT_15B, &FONT_18, &FONT_20, &FONT_21, &FONT_23, &FONT_31};
        int32_t y = 0;
        for (int half = 0; half < 2; half++) {
            cv_begin(240, 120, K_BG);
            for (int i = half ? 5 : 0, yy = 2; i < (half ? 8 : 5); i++) {
                char t[40];
                s_cat(s_cat(s_cat(t, NM[i]), "  "), i < 5 ? "tape wobble 55% Size" : "wobble 55%");
                t[0] = t[0];
                cv_text(4, yy, F[i], t, K_TEXT);
                yy += (int32_t)F[i]->h + (i < 5 ? 6 : 10);
            }
            cv_blit(0, y);
            y += 120;
        }
        run_ms(1);
    } else if (!strcmp(cmd, "clearon")) {           /* clearon: the tracks' last note-ons forgotten (laston: 0) */
        extern int host_last_on[];
        memset(host_last_on, 0, sizeof(int) * NTRK);
    } else if (!strcmp(cmd, "presetsload")) {       /* presetsload: the presets and the samples' settings read again
                                                     * from the store, RAM's forgotten first (as at a start) */
        memset(smp_uset, 0, sizeof smp_uset);
        presets_load();
    } else if (!strcmp(cmd, "ukitset")) {           /* ukitset T W S: tape T on user kit 1, its white key W the
                                                     * factory sample S (1..), the rest empty */
        int t = atoi(a) - 1;
        if (atoi(c) < 0)                            /* (S -1: the kit emptied first) */
            memset(smp_ukit[0], 0, sizeof smp_ukit[0]), memset(smp_kkey[0], 0, sizeof smp_kkey[0]);
        else
            smp_ukit[0][atoi(b) % SMP_KITW] = (uint8_t)atoi(c), memset(smp_kkey[0][atoi(b) % SMP_KITW], 0, 3);
        proj.trk[t].par[TP_ENGINE] = EG_SAMPLE;
        proj.trk[t].par[TP_E1] = (uint8_t)smp_slots();
        engine_set_all(t);
        printf("  slots %d factory %d\n", smp_slots(), smp_factory());
        run_ms(1);
    } else if (!strcmp(cmd, "samples")) {           /* samples FILE: the user bank as uploaded */
        static uint8_t img[SMP_BANK_SIZE + 1];
        FILE *bf = fopen(a, "rb");
        size_t nb;
        uint32_t v;
        if (!bf) {
            printf("no bank %s\n", a);
            exit(2);
        }
        memset(img, 0xFF, sizeof img);
        nb = fread(img, 1, sizeof img, bf);
        fclose(bf);
        if (nb > SMP_BANK_SIZE) {
            printf("bank %s: larger than the bank's windows (%u B)\n", a, (unsigned)SMP_BANK_SIZE);
            exit(2);
        }
        smp_user_drop();
        for (v = 0; v < SMP_BANK_SIZE; v += 0x1000u) {   /* as written: each sector erased, then the image's */
            uint32_t off;
            smp_reg_of(v, &off);
            plat_data_erase(off);
            plat_data_write(off, img + v, 0x1000u);
        }
        smp_user_scan();
        printf("samples: %s, %d B, %d user samples\n", a, (int)nb, smp_user_slots());
        run_ms(1);
    } else if (!strcmp(cmd, "readback")) {          /* readback IMG: the bank read back through SMP_READ (as the samples
                                                     * page reads it), the header's used part and the data, against IMG */
        static uint8_t img[SMP_BANK_SIZE], got[SMP_BANK_SIZE];
        FILE *rf = fopen(a, "rb");
        uint32_t nb, off, bad = 0, i;
        if (!rf) {
            printf("no image %s\n", a);
            exit(2);
        }
        nb = (uint32_t)fread(img, 1, sizeof img, rf);
        fclose(rf);
        for (off = 0; off < nb; off += SB_READ_MAX) {
            uint32_t want = nb - off < SB_READ_MAX ? nb - off : SB_READ_MAX;
            uint8_t fr[10] = {SB_HDR0, SB_HDR1, SB_HDR2, SB_READ, 0, (uint8_t)(off & 127u), (uint8_t)(off >> 7 & 127u),
                              (uint8_t)(off >> 14 & 127u), (uint8_t)(want & 127u), (uint8_t)(want >> 7)};
            if (!smp_frame(fr, sizeof fr) || rp.b[4] != SB_READ || rp.b[9]) {
                printf("readback: read at %u not answered or failed\n", (unsigned)off);
                exit(2);
            }
            if (rp_unpack(rp.b + 10, rp.n - 11u, got + off, want) != want) {
                printf("readback: read at %u short\n", (unsigned)off);
                exit(2);
            }
        }
        for (i = 0; i < nb; i++)                     /* (the header past its entries: zeros in the image, 0xFF or old
                                                      * bytes in flash, never read by the page) */
            if (got[i] != img[i] && !(i >= SMP_ENT0 + (uint32_t)img[6] * SMP_ENT && i < SMP_BANK_HDR))
                bad++;
        if (bad) {
            printf("FAIL readback %s: %u of %u bytes differ\n", a, (unsigned)bad, (unsigned)nb);
            host_fails++;
        } else
            printf("  ok readback %s: %u bytes\n", a, (unsigned)nb);
    } else if (!strcmp(cmd, "upload")) {            /* upload FILE: the SysEx frames of an upload (tools/thetapesuite_samples.py
                                                     * syx), each through samples.c as from USB, its answer checked */
        static uint8_t fr[2048];
        FILE *uf = fopen(a, "rb");
        int c, nf = 0;
        uint32_t n = 0;
        if (!uf) {
            printf("no frames %s\n", a);
            exit(2);
        }
        while ((c = fgetc(uf)) != EOF) {
            if (c == 0xF0) {
                n = 0;
                continue;
            }
            if (c != 0xF7) {
                if (n < sizeof fr)
                    fr[n++] = (uint8_t)c;
                continue;
            }
            if (!smp_frame(fr, n) || rp.n < 7u || rp.b[4] != fr[3]) {
                printf("upload: frame %d (command %d) not answered\n", nf, n > 3 ? fr[3] : -1);
                exit(2);
            }
            if (fr[3] >= SB_BEGIN && fr[3] <= SB_HDR && fr[3] != SB_SINFO && rp.b[rp.n - 2u]) {
                printf("upload: frame %d (command %d) failed, rc %d\n", nf, fr[3], rp.b[rp.n - 2u]);
                exit(2);
            }
            if (fr[3] == SB_SINFO) {                /* the info's answer: size, used, count, names, rates, lengths */
                uint32_t i = 13, k;
                printf("info: version %d, %d KB, %d KB used, %d samples from %d:", rp.b[5], rp.b[6] | rp.b[7] << 7,
                       rp.b[8] | rp.b[9] << 7, rp.b[10], rp.b[11]);
                for (k = 0; k < rp.b[12] && i < rp.n; k++) {
                    printf(" %s", (const char *)rp.b + i);
                    i += (uint32_t)strlen((const char *)rp.b + i) + 1u;
                    printf(" %u Hz %u", (unsigned)(rp.b[i] | rp.b[i + 1] << 7 | rp.b[i + 2] << 14),
                           (unsigned)(rp.b[i + 3] | rp.b[i + 4] << 7 | rp.b[i + 5] << 14));
                    i += 6;
                }
                printf("\n");
            }
            nf++;
        }
        fclose(uf);
        printf("upload: %s, %d frames, %d user samples, %u B\n", a, nf, smp_user_slots(), (unsigned)smp_user_bytes());
        run_ms(1);
    } else if (!strcmp(cmd, "meter"))               /* meter MS: the model's load over MS ms */
        meter_run((uint32_t)atoi(a));
    else if (!strcmp(cmd, "load"))
        load_force = atoi(a);
    else if (!strcmp(cmd, "steps"))
        steps_print(atoi(a), atoi(b));
    else if (!strcmp(cmd, "step")) {                /* step T PAT S NOTE [VEL] */
        char e[16] = {0};
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        int s = atoi(c) - 1, note = atoi(d), vel;
        sscanf(plat_host_line, "%*s %*s %*s %*s %*s %15s", e);
        vel = e[0] ? atoi(e) : 100;
        if (!tp || s < 0 || s >= NSTEP) {
            printf("no step %s %s %s\n", a, b, c);
            exit(2);
        }
        if (note <= 0) {
            memset(&tp->st[s], 0, sizeof tp->st[s]);
        } else {
            uint8_t n1 = (uint8_t)note;
            if (host_kit(atoi(a) - 1)) {             /* a kit track: the sound note on the step, alone */
                kit_set(&tp->st[s], 0);
                kit_add(&tp->st[s], note);
                tp->st[s].vel = (uint8_t)vel;
            } else
                step_set_notes(&tp->st[s], &n1, 1, vel);
        }
    } else if (!strcmp(cmd, "chord")) {             /* chord T PAT S LEN N1 N2 [N3 [N4]]: notes on one step */
        char w[4][16] = {{0}};
        tpat_t *tp = pat_of(atoi(a), atoi(b));
        int s = atoi(c) - 1, n = 0;
        uint8_t notes[SN];
        sscanf(plat_host_line, "%*s %*s %*s %*s %*s %15s %15s %15s %15s", w[0], w[1], w[2], w[3]);
        for (int i = 0; i < SN; i++)
            if (w[i][0] && atoi(w[i]) > 0)
                notes[n++] = (uint8_t)atoi(w[i]);
        if (!tp || s < 0 || s >= NSTEP || !n) {
            printf("no step %s %s %s\n", a, b, c);
            exit(2);
        }
        step_set_notes(&tp->st[s], notes, n, 90);
        tp->st[s].len = (uint8_t)atoi(d);
    } else if (!strcmp(cmd, "scene"))
        engine_scene((atoi(a) - 1) & (NSCENE - 1), 0);
    else if (!strcmp(cmd, "usbin"))                 /* usbin 1|0: the computer plays a test tone into the FM-1 (sampler) */
        plat_usb_in_test(atoi(a));
    else if (!strcmp(cmd, "splash")) {              /* the boot screen (app_splash), for a shot; splash N: look N (1..5) */
        if (a[0])
            splash_look = (uint8_t)((atoi(a) - 1 + NSPLASH) % NSPLASH);
        app_splash();
    }
    else if (!strcmp(cmd, "splashrun"))             /* the splash as at boot (hold, fade), once per run (2026-12-14) */
        splash_done = 0;
    else if (!strcmp(cmd, "bpm"))
        set_tempo_x10((int)(atof(a) * 10.0 + 0.5));     /* the project's tempo (saved with it), as SELECT turns it */
    else if (!strcmp(cmd, "projnew"))              /* as Setup's NEW PROJECT */
        do_new_proj();
    else if (!strcmp(cmd, "ccreset"))              /* the CCs-out count from 0 (expect ccouts) */
        cc_out_n = 0;
    else if (!strcmp(cmd, "upgrade9")) {           /* upgrade9 SLOT: a format-9 project (before the kit's keys had their
                                                    * own sends) in slot 1..3 made format 10 and saved there: each key's
                                                    * values in their new places, the kit's track sends on every key,
                                                    * the lanes' drum parameters and tune renumbered (a one-off rescue,
                                                    * build/rescue: restore a backup, upgrade9, backup) */
        enum { O_TRK = offsetof(settings_t, trk), ODP = 18, ONTP = TP_DRUM0 + 11 * ODP, OTRK = ONTP + NAME_LEN + 4 };
        static uint8_t old[4096];
        int slot = a ? atoi(a) - 1 : -1, len, k, p, t, nl = 0;
        if (slot < 0 || slot >= NPROJ)
            host_die("upgrade9 SLOT", "");
        len = plat_store_load(OBJ_PROJ(slot, 0), old, sizeof old);
        if (len != O_TRK + NALLTRK * OTRK || get32(old) != PROJ_MAGIC || get32(old + 4) != 9u)
            host_die("upgrade9: no format-9 project in slot", a);
        proj_slot = (uint8_t)slot;
        slot_objects(slot);
        project_defaults();
        len = plat_store_load(stream_obj[0], io_buf, sizeof io_buf);
        if (len < 4 || get32(io_buf) != PROJ_STREAM || load_stream(len, 0))
            host_die("upgrade9: its patterns do not load", a);
        for (k = 0; k < NLANE; k++) {               /* (before the clamp: an old index's range is another's now) */
            lane_t *l = &pats.lane[k];
            if (!l->used)
                continue;
            if (l->param == 0xFEu)                  /* format 9's LANE_TUNE */
                l->param = LANE_TUNE;
            else if (l->param >= TP_DRUM0)
                l->param = (uint16_t)TP_DRUM((l->param - TP_DRUM0) / ODP, (l->param - TP_DRUM0) % ODP);
            nl++;
        }
        patterns_clamp();
        memcpy(&proj, old, O_TRK);
        proj.format = PROJ_FORMAT;
        for (t = 0; t < NALLTRK; t++) {
            const uint8_t *o = old + O_TRK + t * OTRK;
            trk_t *nt = &proj.trk[t];
            int drum = t < NTRK && o[TP_ENGINE] == EG_DRUMLINE;
            memcpy(nt->par, o, TP_DRUM0);
            for (k = 0; k < DL_NSOUND; k++) {
                for (p = 0; p < ODP; p++)
                    nt->par[TP_DRUM(k, p)] = o[TP_DRUM0 + k * ODP + p];
                nt->par[TP_DRUM(k, DP_SEND1)] = drum ? o[TP_SEND1] : DL_DEFAULT_KIT[k][DP_SEND1];
                nt->par[TP_DRUM(k, DP_SEND2)] = drum ? o[TP_SEND2] : DL_DEFAULT_KIT[k][DP_SEND2];
            }
            memcpy(nt->name, o + ONTP, NAME_LEN);
            memcpy(nt->rsv, o + ONTP + NAME_LEN, 4);
        }
        if (!settings_valid(&proj))
            host_die("upgrade9: the settings do not check out", a);
        project_apply();
        if (project_save(slot))
            host_die("upgrade9: not saved", a);
        printf("upgrade9: slot %d made format %u (%d lanes)\n", slot + 1, PROJ_FORMAT, nl);
    }
    else if (!strcmp(cmd, "storesave") || !strcmp(cmd, "storeload")) {   /* storesave FILE / storeload FILE: the
                                                     * simulated flash's store objects to a file and back (an old
                                                     * build's projects, for the migrations' tests) */
        int save = cmd[5] == 's';
        FILE *f = fopen(a, save ? "wb" : "rb");
        if (!f)
            host_die(save ? "storesave: cannot write" : "storeload: cannot read", a);
        store_ready();
        for (uint32_t o = 0; o < OBJ_NOBJ; o++) {
            int32_t n = store_len[o];
            if (o == OBJ_SSET) {                    /* (the samples' settings: not in these files, 2026-11-26) */
                if (!save)
                    store_len[o] = store_prev_len[o] = -1;
                continue;
            }
            if (save) {
                fwrite(&n, 4, 1, f);
                if (n > 0)
                    fwrite(store[o], 1, (size_t)n, f);
            } else {
                if (o == OBJ_BLE && fread(&n, 4, 1, f) != 1) {   /* a file from before OBJ_BLE (0.8): none */
                    store_len[o] = -1;
                    store_prev_len[o] = -1;
                    continue;
                }
                if ((o != OBJ_BLE && fread(&n, 4, 1, f) != 1) || n > (int32_t)PLAT_STORE_MAX ||
                    (n > 0 && fread(store[o], 1, (size_t)n, f) != (size_t)n))
                    host_die("storeload: a short or broken file", a);
                store_len[o] = n;
                store_prev_len[o] = -1;
            }
        }
        fclose(f);
    }
    else if (!strcmp(cmd, "samp")) {               /* samp N M: the sampler's switch, its rate's picture (being tried) */
        sr_sw_style = atoi(a), sr_rate_style = atoi(b);
        ui.sig[0] = ui.sig[1] = ui.sig[2] = 0;
    }
    else if (!strcmp(cmd, "projsave")) {           /* projsave SLOT [NAME]: saved into slot 1..3 (as SAVE there) */
        int slot = atoi(a) - 1;
        if (slot < 0 || slot >= NPROJ) {
            printf("projsave: no slot %s\n", a);
            exit(2);
        }
        if (*b) {
            memset(proj.name, 0, sizeof proj.name);
            for (int i = 0; b[i] && i < NAME_LEN; i++)
                proj.name[i] = b[i] == '_' ? ' ' : b[i];
        }
        if (save_project(slot) != 0) {
            printf("projsave: slot %s not saved\n", a);
            exit(2);
        }
        printf("projsave: slot %d \"%.*s\", %d %% of the slot\n", slot + 1, NAME_LEN, proj.name, project_mem_pct());
    }
    else if (!strcmp(cmd, "cores"))
        plat_cpu2_set(atoi(a));
    else
        return 0;
    return 1;
}

void app_speak_dump(void) {}                   /* (no screen reader: nothing to dump) */
void app_host_reboot(void) { memset(&proj, 0, sizeof proj); }   /* what RAM forgets (the flash keeps the rest) */
int app_host_fails(void)
{
    if (msg_too_wide)                               /* a hint row or a message that did not fit at its size (pages.c) */
        printf("HINTS: %d too wide\n", msg_too_wide);
    host_fails += msg_too_wide != 0;
#ifdef GFX_AUDIT
    if (ga_findings)                                /* the layout audit (gfx_thetapesuite.c): labels must not clip, touch or overlap */
        printf("LAYOUT: %u findings\n", (unsigned)ga_findings);
    return host_fails + (ga_findings != 0);
#else
    return host_fails;
#endif
}
#ifdef GFX_AUDIT
static const char *gfx_audit_where(void)          /* the layout audit's "where": the page and the track */
{
    static char w[64];
    snprintf(w, sizeof w, "%s, track %d", ui_page_name(), (int)proj.trk_sel + 1);
    return w;
}
#endif
