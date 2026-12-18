/* SPDX-License-Identifier: MPL-2.0 */
/* the example songs (2026-11-20): a project slot (Song 1-3) that loads with nothing on its tape gets one, written onto
 * the tape as if played: Song 1 a house track, Song 2 Bach's Prelude in C, Song 3 oriental in maqam Bayati, each 1.5 to 2 minutes.
 * Its sounds are factory presets, its tempo its own; a slot with any note keeps what it has. Included by app.c after
 * project.c (apply_preset, set_name, meter_apply). The host simulator writes none unless LOOM_DEMO is set (its
 * scenarios start from an empty tape) */

#define DM_BAR (16u * TAPE_TPS)                  /* (4/4: the meter is set to it) */
enum { DK_KICK = 1, DK_SNARE, DK_HAT, DK_OPEN, DK_CLAP, DK_LTOM, DK_HTOM, DK_CONGA, DK_SHAKER };

static uint32_t dm_rng;
static int dm_rand(int n)                         /* (a little life in the velocities) */
{
    dm_rng ^= dm_rng << 13, dm_rng ^= dm_rng >> 17, dm_rng ^= dm_rng << 5;
    return n > 0 ? (int)(dm_rng % (uint32_t)n) : 0;
}
/* a note: track t, bar, sixteenth (may run past 16: the bars after), key, velocity, length in sixteenths, ticks late */
static void dm_note(int t, int bar, int six, int key, int vel, int len16, int late)
{
    uint32_t at = (uint32_t)bar * DM_BAR + (uint32_t)six * TAPE_TPS + (uint32_t)late;
    uint32_t len = (uint32_t)len16 * TAPE_TPS;
    vel += dm_rand(9) - 4;
    vel = vel < 1 ? 1 : vel > 127 ? 127 : vel;
    if (len > 6u && t > 0)
        len -= 4u;                                /* (a breath between the notes) */
    tape_insert(&pats.tape, at, t, key, vel, len ? len : 1u, 0);
}
static void dm_hits(int bar, int snd, const char *p, int swing)   /* a bar of a kit sound: x 100, X 120, o 75, g 45 */
{
    for (int s = 0; s < 16 && p[s]; s++) {
        int v = p[s] == 'X' ? 120 : p[s] == 'x' ? 100 : p[s] == 'o' ? 75 : p[s] == 'g' ? 45 : 0;
        if (v)
            dm_note(0, bar, s, snd, v, 1, (s & 1) ? swing : 0);
    }
}
static void dm_chord(int t, int bar, int six, const uint8_t *c, int n, int vel, int len16, int strum)
{
    for (int i = 0; i < n; i++)
        if (c[i])
            dm_note(t, bar, six, c[i], vel, len16, i * strum);
}
typedef struct {
    uint8_t pos, key, len;                        /* a phrase's note: its sixteenth from the phrase's start */
} dm_n_t;
static void dm_phrase(int t, int bar, const dm_n_t *p, int n, int vel, int shift)
{
    for (int i = 0; i < n; i++)
        dm_note(t, bar + p[i].pos / 16, p[i].pos % 16, p[i].key + shift, vel, p[i].len, 0);
}
static int dm_preset(const char *name)            /* a factory preset by its name (-1 none) */
{
    for (int k = 0; k < NPRESETS; k++) {
        int j = 0;
        while (name[j] && PRESETS[k].name[j] == name[j])
            j++;
        if (!name[j] && !PRESETS[k].name[j])
            return k;
    }
    return -1;
}
static void dm_sounds(const char *const nm[TAPE_TRK - 1], const uint8_t vol[TAPE_TRK - 1])
{
    for (int t = 1; t < TAPE_TRK; t++) {
        int k = dm_preset(nm[t - 1]);
        if (k < 0)
            continue;
        apply_preset(&proj.trk[t], k);
        proj.trk[t].par[TP_LEVEL] = vol[t - 1];
    }
}
#define DM_N(a) (int)(sizeof(a) / sizeof((a)[0]))

/* ---- Song 1: house, A minor, 122 BPM, 52 bars: plain triads moving by the nearest note, the melody on the chords'
 * own notes on the beats --------------------------------------------------------------------------------------------- */
static void demo_house(void)
{
    static const char *const SND[5] = {"acoustic bass", "palm mute", "dusty pad", "soft lead", "baby piano"};
    static const uint8_t VOL[5] = {98, 70, 72, 86, 80};
    static const uint8_t CH[4][3] = {{57, 60, 64}, {57, 60, 65}, {55, 60, 64}, {55, 59, 62}};   /* Am F C G */
    static const uint8_t ROOT[4] = {57, 53, 60, 55};
    static const dm_n_t LEAD[] = {
        {0, 76, 4},   {4, 72, 2},   {6, 76, 2},   {8, 81, 6},   {14, 79, 2},                  /* Am */
        {16, 77, 4},  {20, 72, 2},  {22, 77, 2},  {24, 81, 4},  {28, 79, 4},                  /* F */
        {32, 79, 4},  {36, 76, 2},  {38, 72, 2},  {40, 76, 6},  {46, 74, 2},                  /* C */
        {48, 74, 4},  {52, 71, 2},  {54, 74, 2},  {56, 79, 8},                                /* G */
        {64, 81, 4},  {68, 79, 2},  {70, 76, 2},  {72, 72, 6},  {78, 76, 2},                  /* Am */
        {80, 77, 4},  {84, 76, 2},  {86, 72, 2},  {88, 69, 8},                                /* F */
        {96, 72, 4},  {100, 76, 4}, {104, 79, 4}, {108, 76, 4},                               /* C */
        {112, 74, 6}, {118, 71, 2}, {120, 69, 8}};                                            /* G */
    proj.tempo_x10 = 1220;
    dm_sounds(SND, VOL);
    /* intro 8, groove 16, break 8, drop 16, outro 4 */
    for (int b = 0; b < 52; b++) {
        int c = b % 4, intro = b < 8, groove = b >= 8 && b < 24, brk = b >= 24 && b < 32, drop = b >= 32 && b < 48;
        int out = b >= 48;
        const uint8_t *ch = CH[c];
        if (!brk) {                              /* the kit */
            dm_hits(b, DK_KICK, out && b == 51 ? "x..............." : "x...x...x...x...", 0);
            if (b >= 4 && b < 51)
                dm_hits(b, DK_HAT, "..x...x...x...x.", 0);
        }
        if (groove || drop) {
            dm_hits(b, DK_CLAP, "....x.......x...", 0);
            dm_hits(b, DK_SHAKER, "g.o.g.o.g.o.g.o.", 0);
            if (drop)
                dm_hits(b, DK_OPEN, "..o.......o.....", 0);
        }
        if (b == 31)                             /* (the break's roll into the drop) */
            dm_hits(b, DK_SNARE, "o...o...o.o.oooo", 0);
        if (groove || drop)                      /* the bass: the root on the offbeats */
            for (int s = 2; s < 16; s += 4)
                dm_note(1, b, s, ROOT[c], s == 2 ? 104 : 92, 2, 0);
        if (groove || drop) {                    /* the stab: the chord twice, soft */
            dm_chord(2, b, 6, ch, 3, 80, 1, 0);
            dm_chord(2, b, 14, ch, 3, 72, 1, 0);
        }
        if (brk)                                 /* the stab in the break: the chord broken in eighths, up (the piano's, on
                                                  * tape 6 till 2026-12-13) */
            for (int s = 0; s < 8; s++)
                dm_note(2, b, s * 2, ch[s % 3] + (s >= 3 && s < 6 ? 12 : s >= 6 ? 24 : 0), s % 4 ? 70 : 92, 2, 0);
        if (intro || brk || drop || out)         /* the pad: the chord held */
            dm_chord(3, b, 0, ch, 3, out || intro ? 64 : 74, 16, 0);
    }
    dm_phrase(4, 32, LEAD, DM_N(LEAD), 98, 0);    /* the lead over the drop, twice */
    dm_phrase(4, 40, LEAD, DM_N(LEAD), 104, 0);
}

/* ---- Song 2: classical, J. S. Bach's Prelude in C major (BWV 846, public domain), 70 BPM, 36 bars: the harp breaks
 * each bar's chord as Bach wrote it, the cello holds its bass, the strings its chord, the flute its top ----------------- */
static void demo_bach(void)
{
    static const char *const SND[5] = {"bowed", "nylon pick", "fm strings", "breath lead", "glass bell"}   /* (harp, dx flute
                                                  * gone with the EDIT rework, 2026-11-27) */;
    static const uint8_t VOL[5] = {78, 100, 66, 74, 60};
    static const uint8_t PR[32][5] = {           /* bars 1-32: the five notes of each */
        {60, 64, 67, 72, 76}, {60, 62, 69, 74, 77}, {59, 62, 67, 74, 77}, {60, 64, 67, 72, 76},
        {60, 64, 69, 76, 81}, {60, 62, 66, 69, 74}, {59, 62, 67, 74, 79}, {59, 60, 64, 67, 72},
        {57, 60, 64, 67, 72}, {50, 57, 62, 66, 72}, {55, 59, 62, 67, 71}, {55, 58, 64, 67, 73},
        {53, 57, 62, 69, 74}, {53, 56, 62, 65, 71}, {52, 55, 60, 67, 72}, {52, 53, 57, 60, 65},
        {50, 53, 57, 60, 65}, {43, 50, 55, 59, 65}, {48, 52, 55, 60, 64}, {48, 55, 58, 60, 64},
        {41, 53, 57, 60, 64}, {42, 48, 57, 60, 63}, {44, 53, 59, 60, 62}, {43, 53, 55, 59, 62},
        {43, 52, 55, 60, 64}, {43, 50, 55, 60, 65}, {43, 50, 55, 59, 65}, {43, 51, 57, 60, 66},
        {43, 52, 55, 60, 67}, {43, 50, 55, 60, 65}, {43, 50, 55, 59, 65}, {36, 48, 55, 58, 64}};
    static const uint8_t CODA[2][16] = {          /* bars 33, 34: their own figures over the low C */
        {36, 48, 53, 57, 60, 65, 60, 57, 60, 57, 53, 57, 53, 50, 53, 50},
        {36, 47, 67, 71, 74, 77, 74, 71, 74, 71, 67, 71, 62, 65, 64, 62}};
    static const uint8_t END[5] = {36, 48, 52, 55, 60};
    proj.tempo_x10 = 700;
    dm_sounds(SND, VOL);
    for (int b = 0; b < 32; b++) {
        const uint8_t *n = PR[b];
        for (int h = 0; h < 2; h++) {            /* each half: the bass, the tenor held; the three above twice */
            int s = h * 8, v = h ? 80 : 90;
            dm_note(2, b, s, n[0], v + 6, 8, 0);
            dm_note(2, b, s + 1, n[1], v, 7, 0);
            for (int k = 0; k < 6; k++)
                dm_note(2, b, s + 2 + k, n[2 + k % 3], v - 6 + (k == 0 || k == 3 ? 6 : 0), 2, 0);
        }
        if (b >= 4)                              /* the cello: the bass a bar long (an octave down while it can) */
            dm_note(1, b, 0, n[0] - 12 >= 36 ? n[0] - 12 : n[0], 76, 16, 0);
        if (b >= 8 && b < 31)                    /* the strings: the chord's upper three, held */
            for (int k = 2; k < 5; k++)
                dm_note(3, b, 0, n[k] - 12, 60, 16, 0);
        if (b >= 16 && b < 31)                   /* the flute: the top in half notes */
            dm_note(4, b, 0, n[4], 70, 8, 0), dm_note(4, b, 8, n[4], 62, 8, 0);
    }
    for (int b = 0; b < 2; b++) {                /* the coda */
        for (int s = 0; s < 16; s++)
            dm_note(2, 32 + b, s, CODA[b][s], s ? 80 : 92, s ? 2 : 16, 0);
        dm_note(1, 32 + b, 0, 36, 76, 16, 0);
        dm_note(3, 32 + b, 0, b ? 59 : 57, 56, 16, 0), dm_note(3, 32 + b, 0, b ? 65 : 60, 56, 16, 0);
    }
    for (int k = 0; k < 5; k++)                  /* the last chord, spread, held two bars */
        dm_note(2, 34, k, END[k], 96 - k * 4, 30 - k, 0);
    dm_note(1, 34, 0, 36, 80, 32, 0);
    dm_note(3, 34, 0, 52, 58, 32, 0), dm_note(3, 34, 0, 55, 58, 32, 0), dm_note(3, 34, 0, 60, 58, 32, 0);
    dm_note(4, 34, 4, 72, 66, 28, 0);
}

/* ---- Song 3: oriental, maqam Bayati on D, 100 BPM, 40 bars: E a quarter tone flat (the song's tuning), the
 * darbuka's maqsum (dum, tek), the ud's riff, the ney's tune, the kanun's runs, a drone of D and A ------------------- */
static void demo_bayati(void)
{
    static const char *const SND[5] = {"ud bass", "electro lute", "ney", "ney", "kanun"}   /* (ud, sufi ney gone, 2026-11-27) */;
    static const uint8_t VOL[5] = {92, 86, 58, 92, 84};
    static const dm_n_t RIFF[] = {               /* the ud's two bars */
        {0, 62, 2},  {2, 64, 1},  {3, 65, 1},  {4, 67, 2},  {6, 65, 2},  {8, 64, 2},  {10, 62, 2}, {12, 60, 2},
        {14, 62, 2}, {16, 62, 2}, {18, 65, 2}, {20, 64, 1}, {21, 65, 1}, {22, 67, 2}, {24, 69, 4}, {28, 67, 1},
        {29, 65, 1}, {30, 64, 2}};
    static const dm_n_t TUNE[] = {               /* the ney's eight bars: up to the fifth, down to D by the E */
        {0, 69, 6},   {6, 70, 2},   {8, 69, 4},   {12, 67, 4},  {16, 65, 4},  {20, 67, 2},  {22, 65, 2},  {24, 64, 4},
        {28, 62, 4},  {32, 65, 6},  {38, 67, 2},  {40, 69, 4},  {44, 70, 2},  {46, 72, 2},  {48, 70, 4},  {52, 69, 4},
        {56, 67, 8},  {64, 74, 6},  {70, 72, 2},  {72, 70, 4},  {76, 69, 4},  {80, 67, 4},  {84, 69, 2},  {86, 67, 2},
        {88, 65, 4},  {92, 64, 4},  {96, 65, 4},  {100, 64, 2}, {102, 62, 2}, {104, 64, 4}, {108, 65, 2}, {110, 64, 2},
        {112, 62, 16}};
    static const dm_n_t OPEN[] = {               /* the ney alone at the start */
        {0, 62, 8}, {8, 64, 4}, {12, 65, 4}, {16, 67, 12}, {28, 65, 4}, {32, 64, 8}, {40, 65, 4}, {44, 64, 4},
        {48, 62, 16}};
    static const uint8_t SC[10] = {62, 64, 65, 67, 69, 70, 72, 74, 76, 77};   /* Bayati: D E- F G A Bb C D E- F */
    proj.tempo_x10 = 1000;
    proj.tune[4] = -50;                          /* (E a quarter tone flat, every octave's) */
    proj.tune_on = 1;
    dm_sounds(SND, VOL);
    proj.trk[5].par[TP_OCT] = (uint8_t)(proj.trk[5].par[TP_OCT] + 1);   /* (the kanun: its preset an octave down since
                                                  * 2026-11-27; the song's as it was) */
    /* the ney alone 4, the riff 8, the tune 8, the kanun's break 4, the tune again 12, the end 4 */
    for (int b = 0; b < 40; b++) {
        int open = b < 4, riff = b >= 4 && b < 12, tune = b >= 12 && b < 20, brk = b >= 20 && b < 24;
        int full = b >= 24 && b < 36, end = b >= 36;
        if (riff || tune || full || (end && b < 39)) {   /* the darbuka: maqsum, saidi in the last part */
            dm_hits(b, DK_KICK, full ? "x.....x.x......." : "x.......x.......", 0);
            dm_hits(b, DK_CONGA, full ? "..x.........x..." : "..x...x.....x...", 0);
            dm_hits(b, DK_SHAKER, b % 4 == 3 ? "g.g.g.g.g.g.gogo" : "g.g.g.g.g.g.g.g.", 0);
            if (b % 8 == 7)
                dm_hits(b, DK_HTOM, "............x.xx", 0);
        }
        if (brk)
            dm_hits(b, DK_SHAKER, "o.g.o.g.o.g.o.g.", 0);
        if (b == 39)
            dm_hits(b, DK_KICK, "x...............", 0);
        if (riff || tune || full || end) {      /* the bass under the dums */
            dm_note(1, b, 0, 62, 100, 3, 0);
            dm_note(1, b, 6, 57, 80, 2, 0);
            dm_note(1, b, 8, 62, 92, 3, 0);
            dm_note(1, b, 12, 60, 80, 2, 0);
        }
        if (!(b & 1) && (riff || tune || full || (end && b < 38)))
            dm_phrase(2, b, RIFF, DM_N(RIFF), riff ? 92 : 76, 0);
        if (open || brk || end || (b % 4 == 0))  /* the drone: D and A */
            dm_note(3, b, 0, 50, 70, open || brk || end ? 16 : 64, 0), dm_note(3, b, 0, 57, 62, open || brk || end ? 16 : 64, 0);
        if (brk)                                 /* the kanun's runs: up the maqam and down again, a bar each */
            for (int s = 0; s < 16; s++) {
                int i = (b & 1) ? 9 - (s * 9 / 15) : s * 9 / 15;
                dm_note(2, b, s, SC[i], s % 4 ? 74 : 96, 1, 0);   /* (the lute: tape 6 gone, 2026-12-13) */
            }
    }
    dm_phrase(4, 0, OPEN, DM_N(OPEN), 88, 0);
    dm_phrase(4, 12, TUNE, DM_N(TUNE), 96, 0);
    dm_phrase(4, 24, TUNE, DM_N(TUNE), 100, 0);
    dm_phrase(4, 32, TUNE, 17, 96, 0);            /* (its first half once more, then down to D) */
    dm_note(4, 36, 0, 64, 90, 4, 0), dm_note(4, 36, 4, 62, 92, 28, 0);
}

/* an example song as it was written stays one until it is changed: its name (HOUSE, BACH, BAYATI; projects have no name
 * otherwise), then at name[7] its version and at name[8..11] a hash of its tape and tempo. A newer version replaces one
 * nobody changed (2026-11-20); a song changed in any note is the user's own and stays. Before the hash: the first two
 * versions by their names and their exact counts of events */
#define DM_VER 5                                  /* (bump it when the songs change) */
static const char *const DEMO_NAME[NPROJ] = {"HOUSE", "BACH", "BAYATI"};
static uint32_t dm_hash(void)
{
    uint32_t h = 2166136261u ^ proj.tempo_x10;
    for (uint32_t i = 0; i < pats.tape.n; i++) {
        const tev_t *e = &pats.tape.ev[i];
        h = (h ^ (e->w & ~TEV_TAKE)) * 16777619u;
        h = (h ^ ((uint32_t)e->len | (uint32_t)e->key << 16 | (uint32_t)e->vel << 24)) * 16777619u;
    }
    return h;
}
static int dm_named(const char *nm)
{
    int i = 0;
    while (nm[i] && proj.name[i] == nm[i])
        i++;
    return !nm[i] && !proj.name[i];
}
static int dm_stale(void)                         /* an older example song, unchanged */
{
    static const char *const OLD[6] = {"HOUSE", "LOFI", "NEON", "HOUSE", "BACH", "BAYATI"};
    static const uint16_t OLDN[6] = {1886, 846, 1703, 1286, 688, 1086};
    const uint8_t *q = (const uint8_t *)proj.name;
    for (int k = 0; k < NPROJ; k++)
        if (dm_named(DEMO_NAME[k]) && q[7] >= 3u && q[7] < 64u)   /* (one with the hash) */
            return q[7] != DM_VER && ((uint32_t)q[8] | (uint32_t)q[9] << 8 | (uint32_t)q[10] << 16 |
                                      (uint32_t)q[11] << 24) == dm_hash();
    for (int k = 0; k < 6; k++)
        if (dm_named(OLD[k]) && pats.tape.n == OLDN[k])
            return 1;
    return 0;
}
static void project_demo(int slot)
{
    const char *const *NAME = DEMO_NAME;
#ifdef PLAT_HOST
    const char *e = getenv("LOOM_DEMO");         /* (the host's scenarios start from an empty tape; LOOM_DEMO=N:
                                                  * Song N's) */
    if (!e)
        return;
    if (*e >= '1' && *e <= '3')
        slot = *e - '1';
#endif
    if (slot < 0 || slot >= NPROJ)
        return;
    if (pats.tape.n) {                            /* (an older example song: away first) */
        if (!dm_stale())
            return;
        pats.tape.n = 0;
        memset(pats.tape.cut, 0, sizeof pats.tape.cut);
        memset(pats.tape.patch, 0, sizeof pats.tape.patch);
    }
    dm_rng = 0x2545F491u + (uint32_t)slot * 7919u;
    proj.rsv[8] = 0;                              /* (4/4) */
    meter_apply();
    for (int i = 0; i < 12; i++)
        proj.tune[i] = 0;
    proj.tune_on = 0;
    memset(proj.name, 0, sizeof proj.name);
    for (int i = 0; i < 7 && NAME[slot][i]; i++)
        proj.name[i] = NAME[slot][i];
    proj.trk[0].par[TP_LEVEL] = 100;
    if (slot == 0)
        demo_house();
    else if (slot == 1)
        demo_bach();
    else
        demo_bayati();
    tape_take_forget(&pats.tape);
    pats.tape.head = 0;
    pats.tape.loop_on = 0;
    {
        uint32_t h = dm_hash();
        uint8_t *q = (uint8_t *)proj.name;
        q[7] = DM_VER;
        q[8] = (uint8_t)h, q[9] = (uint8_t)(h >> 8), q[10] = (uint8_t)(h >> 16), q[11] = (uint8_t)(h >> 24);
    }
}
