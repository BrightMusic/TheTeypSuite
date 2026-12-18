/* SPDX-License-Identifier: MPL-2.0 */
/* Allegro Suite's pages: the state the input layer (ui.c) and the screen share, and the drawing. Part of the unity
 * build, after project.c and before ui.c; the host simulator includes it too. Polly's framework: a header
 * (the page, the tempo, REC, unsaved; messages and questions in an alert box), the main band (the page's
 * picture), the tag (where you are: track > pattern > scene, the page dots), the four knobs' strip (with
 * the track's ink under the values), the encoders' line and the footer (what the keys do here).
 * Each band is drawn only when what it shows changed (a hash of it). Over the main band: a help card (a
 * button held alone), a list (SEL). The look: below. */

/* The look: a theme (THEMES[]), and in every theme each instrument track its own ink, so the steps, the arrange
 * rows and the mix say whose they are at a glance. On a track's pages its ink is K_NOW (solid: sounding now, the
 * playhead, the picture's line, the background's colour as text on it) and K_TINT (its ink thinned over the
 * background: the steps with notes). Red (K_REC) only for recording, locks and questions. */
typedef struct {
    const char *name;
    uint16_t bg, panel, panel2, line, faint, dim, text, now_m, rec, aux;
    uint16_t ink[NTRK];
    uint8_t tint, mid;                                /* the ink's share over the background, of 16 */
} theme_t;
/* the themes (Setup: THEME; the project keeps it in rsv[1]: theme_ix); b/w is the default */
static const theme_t THEMES[] = {
    {"tape deck", RGB(24, 18, 14), RGB(44, 34, 26), RGB(70, 56, 42), RGB(74, 60, 46), RGB(120, 100, 80),
     RGB(190, 170, 140), RGB(244, 230, 200), RGB(150, 130, 104), RGB(230, 70, 40), RGB(240, 220, 180),
     {RGB(230, 180, 50), RGB(214, 96, 48), RGB(160, 170, 70), RGB(70, 170, 160), RGB(110, 150, 200), RGB(180, 110, 150),
      RGB(210, 170, 120), RGB(150, 190, 150)}, 6, 9},
    {"blueprint", RGB(16, 48, 104), RGB(24, 62, 128), RGB(40, 84, 156), RGB(60, 100, 170), RGB(110, 140, 200),
     RGB(170, 195, 235), RGB(240, 246, 255), RGB(130, 160, 215), RGB(255, 110, 90), RGB(255, 255, 255),
     {RGB(255, 150, 190), RGB(120, 240, 230), RGB(255, 200, 80), RGB(180, 240, 120), RGB(255, 170, 110),
      RGB(210, 180, 255), RGB(240, 120, 120), RGB(200, 230, 200)}, 7, 11},
    {"b/w", RGB(0, 0, 0), RGB(30, 30, 34), RGB(58, 58, 64), RGB(60, 60, 66), RGB(96, 96, 102),
     RGB(150, 150, 156), RGB(235, 235, 238), RGB(130, 130, 138), RGB(232, 44, 38), RGB(215, 215, 220),
     {RGB(255, 92, 170), RGB(40, 204, 192), RGB(244, 200, 60), RGB(104, 152, 255), RGB(255, 136, 64),
      RGB(110, 216, 110), RGB(178, 136, 255), RGB(214, 176, 136)}, 6, 9},
};
#define NTHEMES (sizeof THEMES / sizeof THEMES[0])
#define THEME_BW 2
#define THEME_SET 0x80u                               /* rsv[1]: a theme picked since 0.11 (before: 0 the default, then the
                                                       * tape deck, now b/w; 1 and 2 as they were) */
#define LARGE_TYPE 0x40u                              /* rsv[1] with THEME_SET: large type (Setup > SEL > LARGE TYPE) */
static int theme_ix(void)
{
    uint32_t v = proj.rsv[1];
    return (int)(v & THEME_SET ? (v & 0x3Fu) % NTHEMES : v % NTHEMES ? v % NTHEMES : THEME_BW);
}
static void theme_step(int d)
{
    proj.rsv[1] = (uint8_t)(THEME_SET | (proj.rsv[1] & THEME_SET ? proj.rsv[1] & LARGE_TYPE : 0u) |
                            (uint32_t)(theme_ix() + d < 0 ? 0 : theme_ix() + d > (int)NTHEMES - 1 ? (int)NTHEMES - 1 : theme_ix() + d));   /* (no way round) */
}
static int large_type(void) { return (proj.rsv[1] & (THEME_SET | LARGE_TYPE)) == (THEME_SET | LARGE_TYPE); }
static void large_type_set(int on)
{
    proj.rsv[1] = (uint8_t)(THEME_SET | (on ? LARGE_TYPE : 0u) | (uint32_t)theme_ix());
}
static const theme_t *theme = &THEMES[THEME_BW];
#define THEME_OF_PROJ() (&THEMES[theme_ix()])
#define AUTOSAVE_OFF 4u                              /* proj.rsv[2]: Allegro Suite saves only when SAVE is pressed */
#define LOOP_FREE 8u                                  /* proj.rsv[2]: a loop throw let go drifts (seq.loop_free) */
#define SCENES_AT_END 2u                              /* proj.rsv[2]: a scene's key waits for T1's pattern's end (bit 0: REC's mode) */
#define CC_OUT_OFF 16u                                /* proj.rsv[2]: no MIDI CCs out (midicc.c; on by default) */
#define SCENES_OUT 32u                                 /* proj.rsv[2]: a scene change's Program Change out (midicc.c;
                                                        * off by default, old and new projects alike) */
#define CC_IN_ENDLESS 1u                               /* proj.rsv[3]: CCs in from endless encoders, each a turn
                                                        * (midicc.c cc_delta; absolute by default) */
#define K_BG theme->bg
#define K_PANEL theme->panel
#define K_PANEL2 theme->panel2
#define K_LINE theme->line
#define K_DIM theme->dim
#define K_FAINT theme->faint
#define K_TEXT theme->text
#define K_NOW_M theme->now_m
#define K_REC theme->rec
#define K_SEL K_TEXT                                  /* the cursor, a held step, the knob last turned */
#define K_NOW k_now
#define K_TINT k_tint
#define K_NOW_T k_mid                                 /* the playhead on an empty step: the ink half thinned */
static uint16_t k_now, k_tint, k_mid;
static const theme_t *k_th;                           /* the theme k_now .. were made in */
static uint16_t trk_ink(int t) { return t >= 0 && t < NTRK ? theme->ink[t] : theme->aux; }
static uint16_t ink_mix(uint16_t ink, uint32_t a)    /* the ink at a/16 over the background */
{
    uint32_t pr = K_BG >> 11, pg = K_BG >> 5 & 63u, pb = K_BG & 31u;
    uint32_t r = ink >> 11, g = ink >> 5 & 63u, b = ink & 31u;
    return (uint16_t)(((r * a + pr * (16u - a)) / 16u) << 11 | ((g * a + pg * (16u - a)) / 16u) << 5 |
                      (b * a + pb * (16u - a)) / 16u);
}
static uint16_t trk_tint(int t) { return ink_mix(trk_ink(t), theme->tint); }
/* a tape note's ink by its patch (seq/tape.h: the sound it was recorded with): the track's ink, its hue turned a little
 * either way and lighter or darker, so a lane's sounds tell apart and still read as the track's colour. The first
 * patch (and none) the track's own ink */
static uint16_t patch_ink(int t, int p)
{
    static const int8_t DH[TAPE_NPATCH] = {0, 28, -28, 0, 28, -28, 0};    /* the hue, degrees */
    static const int8_t DV[TAPE_NPATCH] = {0, 0, 0, 6, -5, 5, -6};        /* to white (+) or black (-), sixteenths */
    uint16_t ink = trk_ink(t);
    int c[3], mx, mn, d, h, x, s, i;
    if (p < 2 || p > TAPE_NPATCH)
        return ink;
    c[0] = (ink >> 11) * 255 / 31;
    c[1] = (ink >> 5 & 63) * 255 / 63;
    c[2] = (ink & 31) * 255 / 31;
    mx = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
    mn = c[0] < c[1] ? (c[0] < c[2] ? c[0] : c[2]) : (c[1] < c[2] ? c[1] : c[2]);
    d = mx - mn;
    if (d) {
        h = mx == c[0] ? 60 * (c[1] - c[2]) / d : mx == c[1] ? 120 + 60 * (c[2] - c[0]) / d : 240 + 60 * (c[0] - c[1]) / d;
        h = ((h + DH[p - 1]) % 360 + 360) % 360;
        x = d * (60 - (h % 120 > 60 ? h % 120 - 60 : 60 - h % 120)) / 60;
        s = h / 60;
        c[0] = mn + (s == 0 || s == 5 ? d : s == 1 || s == 4 ? x : 0);
        c[1] = mn + (s == 1 || s == 2 ? d : s == 0 || s == 3 ? x : 0);
        c[2] = mn + (s == 3 || s == 4 ? d : s == 2 || s == 5 ? x : 0);
    }
    for (i = 0; i < 3; i++)
        c[i] = DV[p - 1] > 0 ? c[i] + (255 - c[i]) * DV[p - 1] / 16 : c[i] * (16 + DV[p - 1]) / 16;
    return (uint16_t)((c[0] * 31 / 255) << 11 | (c[1] * 63 / 255) << 5 | c[2] * 31 / 255);
}

/* the pages (the spec's Buttons table): a button opens its first page; SELECT turns them. EDIT: the engine
 * (a drum track: the shown key's knobs) and Play (a drum track: the key's model, random, pan, volume); ENV: the
 * envelope, the filter, the filter envelope (a drum track: the shown key's envelope and filter, then the kit's
 * envelope and the kit's bus filter: four pages); FX: the instrument's character stage (a kit's on the whole
 * kit, after its bus filter), its sends and the two effects; ARP three with the arp (its page 2, then hold). EDIT on a synth
 * track: Engine, Play, Play 2 (the octave), then Sub where the engine has a second page of knobs (TP_X1..X4: knit's
 * oscillator 2, level, sub, noise; rayon's fall); a kit or an FX track Engine and Play; the conductor Engine, Play (routing), Sub (Follow) */
enum { P_ARRANGE, P_ENGINE, P_PLAY, P_PLAY2, P_SUB, P_ENV, P_FILTER, P_ENV2, P_KITF, P_CHARACTER, P_SENDS,
       P_FX1, P_FX2, P_LFO, P_LFO2, P_PLAYERS, P_PLAYERS2, P_PLAYERS3, P_MIX, P_MASTER, P_MASTER2, P_MASTER3, P_GLFO, P_TUNE,
       P_METRO, P_TEMPO, P_SETUP, P_FLOW, P_STATUS, P_SAVE, P_SOUND, P_CHORDS, NPAGES };   /* P_SAVE: SAVE's songs; P_SOUND: EDIT's first page (the
                                                                 * engine, the preset, scramble), before Engine */
static const char *const PAGE_NAME[NPAGES] = {"Tape", "Adjust", "Play", "Play 2", "Sub", "Envelope",
                                              "Filter", "Filter env", "Kit filter", "Character", "FX Sends", "FX I",
                                              "FX II", "LFO", "LFO 2", "Players", "Players 2", "Hold", "Mix",
                                              "Master EQ", "Master color", "Master out", "Master LFO", "Tuning", "Tempo",
                                              "Pitch Bend", "Setup", "Signal Flow", "Debug", "Songs", "Instrument", "Chords"};
static char *s_cat(char *b, const char *s);
static char *num_s(uint32_t v, char *b);
static const char *const GLFO_SHAPE[NGS + 1] = {"off", "sine", "triangle", "saw up", "saw down", "square", "random"};
static const char *const GLFO_DEST[NGD] = {"cutoff", "reso", "pitch", "pan", "volume", "FX I", "FX II", "character"};
static void glfo_rate_text(int v, char *t)       /* synth.c glfo_hz: 16 bars .. 1/16 synced, then 0.02 .. 10 Hz */
{
    static const char *const SYNC[GL_SYNC_N] = {"16 bars", "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8",
                                               "1/16"};
    if (v < GL_SYNC_N) {
        s_cat(t, SYNC[v]);
        return;
    }
    {
        uint32_t c = (uint32_t)(0.02f * fm_exp2f((float)(v - GL_SYNC_N) * (8.96578428f / 118.0f)) * 100.0f + 0.5f);
        char *e = num_s(c / 100u, t);
        *e++ = '.';
        *e++ = (char)('0' + c / 10u % 10u);
        *e++ = (char)('0' + c % 10u);
        s_cat(e, " Hz");
    }
}
static uint32_t glfo_route(void)                 /* the tracks it moves: bit t */
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    return (uint32_t)(g[TP_LX] & 15u) | (uint32_t)(g[TP_LX2] & 15u) << 4;
}
static int mst_base(int p) { return p == P_MASTER ? MS_EQ_LO : p == P_MASTER2 ? MS_CTYPE : MS_PERC; }   /* its first knob */
static const struct { uint8_t btn, first, n; } PAGE_BTN[] = {
    {B_HOME, P_ARRANGE, 1}, {B_EDIT, P_ENGINE, 4}, {B_ENV, P_ENV, 4}, {B_FX, P_CHARACTER, 4},
    {B_LFO, P_LFO, 2}, {B_ARP, P_PLAYERS, 3}, {B_GLO, P_MIX, 11}, {B_SAVE, P_SAVE, 1}};
#define NPAGE_BTN (sizeof PAGE_BTN / sizeof PAGE_BTN[0])
static int page_group(int p)
{
    if (p == P_SOUND)
        return 1;                                    /* (EDIT's: PAGE_BTN[1]) */
    if (p == P_CHORDS)
        return 5;                                    /* (ARP's: PAGE_BTN[5]) */
    for (uint32_t i = 0; i < NPAGE_BTN; i++)
        if (p >= PAGE_BTN[i].first && p < PAGE_BTN[i].first + PAGE_BTN[i].n)
            return (int)i;
    return 0;
}
static int group_n(int g);                           /* the pages a button has now (the track decides) */
static const char *const BTN_LABEL[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                          "PLAY", "REC", "OCT-", "OCT+"};

/* the tracks: 1-8, then the aux tracks (the tag's short names, the pages' long ones) */
static const char *const TRACK_NAME[NALLTRK] = {"T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8", "COND", "THROW",
                                                "FX I", "FX II", "WEAVE"};
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
/* the step components (SC_*: the OP-XY's 14, on the white keys with HOME and a step held), their letter on
 * the grid and their name */
static const char *const COMP_NAME[NSC] = {"none", "pulse", "hold", "multiply", "velocity", "ramp up", "ramp down",
                                           "random", "glide", "bend", "tonality", "jump", "skip lock",
                                           "skip trick", "skip trig", "flam"};
static const char *const COMP_GLYPH[NSC] = {"", "P", "H", "M", "V", "^", "v", "?", "~", "B", "T", "J", "L", "C", "S",
                                           "F"};
static const char *const VEL_VAL[10] = {"4", "8", "16", "32", "64", "100", "112", "127", "0", "random"};
static const char *const RAMP_VAL[10] = {"2 in 1", "3 in 1", "4 in 1", "5 in 1", "6 in 1", "2 in 3", "3 in 3", "4 in 3",
                                         "5 in 3", "random"};   /* steps over one / three octaves */
static const char *const PORTA_VAL[10] = {"10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "off", "random"};
static const char *const BEND_VAL[10] = {"down-up", "up-down", "bump dn", "bump up", "spring out", "spring in",
                                         "fade dn", "fade up", "random 1", "random 2"};
static const char *const TON_VAL[10] = {"ignore", "transpose", "oct up", "5th up", "3rd up", "chrom up", "chrom dn",
                                        "q 33%", "q 66%", "q 100%"};
static const char *const JUMP_MOVE[6] = {"forward", "back", "fwd/back", "stay", "align", "random"};   /* 4..9 */
static const char *const TS_NAME[NTS] = {"1/2", "1", "2", "3", "4", "5", "6", "8", "16"};
static const uint8_t BAR_SCALE_KEY[9] = {TS_1, TS_2, TS_3, TS_4, TS_5, TS_6, TS_8, TS_16, TS_HALF};   /* Bar's black keys */
static const char *const LIGHTS_NAME[3] = {"off", "on", "keys"};
/* Setup's CLOCK: the knob's order (internal, receive, send) and the stored SEQ_CLK_* (0, 1 were off, on) */
static const char *const CLOCK_NAME[SEQ_NCLK] = {"internal", "receive", "send"};
static const uint8_t CLOCK_POS[SEQ_NCLK] = {0, 2, 1};                  /* SEQ_CLK_* -> the knob's position */
static const uint8_t CLOCK_AT[SEQ_NCLK] = {SEQ_CLK_INTERNAL, SEQ_CLK_RECEIVE, SEQ_CLK_SEND};
static const char *const CLOCK_ROW[SEQ_NCLK] = {"internal", "sends", "receives"};
static const char *const METRO_NAME[3] = {"off", "rec", "on"};
static const char *const ONOFF[2] = {"off", "on"};
/* ARP's Chords: a key, a mode, a chord; on, a key played plays the chord on it (a chord not in the key there: the
 * mode's own chord of that many notes on the nearest degree). A track's settings: rsv[1] the key (bit 7 on), rsv[2]
 * the mode, rsv[3] the chord. Changing the key moves nothing already played */
static int clampi(int v, int lo, int hi);
#define NCMODE 9
#define NCTYPE 17
static const char *const CMODE_NAME[NCMODE] = {"major", "dorian", "phrygian", "lydian", "mixolydian", "minor",
                                               "locrian", "harm. minor", "mel. minor"};
static const uint16_t CMODE_SET[NCMODE] = {0xAB5, 0x6AD, 0x5AB, 0xAD5, 0x6B5, 0x5AD, 0x56B, 0x9AD, 0xAAD};
static const char *const CTYPE_NAME[NCTYPE] = {"maj", "min", "dim", "aug", "sus2", "sus4", "6", "m6", "7", "maj7",
                                               "m7", "m7b5", "dim7", "mMaj7", "7sus4", "add9", "madd9"};
static const uint8_t CTYPE_IV[NCTYPE][4] = {
    {0, 4, 7, 0}, {0, 3, 7, 0}, {0, 3, 6, 0}, {0, 4, 8, 0}, {0, 2, 7, 0}, {0, 5, 7, 0}, {0, 4, 7, 9}, {0, 3, 7, 9},
    {0, 4, 7, 10}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 3, 6, 10}, {0, 3, 6, 9}, {0, 3, 7, 11}, {0, 5, 7, 10},
    {0, 4, 7, 14}, {0, 3, 7, 14}};
static int ch_key(int t) { return proj.trk[t].rsv[1] % 128u % 12u; }
static int ch_on(int t) { return proj.trk[t].rsv[1] >> 7; }
static int ch_mode(int t) { return proj.trk[t].rsv[2] % NCMODE; }
static int ch_type(int t) { return proj.trk[t].rsv[3] % NCTYPE; }
static int ch_n(int ty) { return CTYPE_IV[ty][3] ? 4 : 3; }
static int ch_fits(int key, int mode, int ty, int root)   /* the chord on root (a pitch class) all in the key */
{
    for (int i = 0; i < ch_n(ty); i++)
        if (!(CMODE_SET[mode] >> ((root + CTYPE_IV[ty][i] - key + 24) % 12) & 1u))
            return 0;
    return 1;
}
static int ch_degrees(int key, int mode, int ty)        /* the degrees (bits 0..6) where the chord is in the key */
{
    int m = 0, d = 0;
    for (int r = 0; r < 12; r++)
        if (CMODE_SET[mode] >> r & 1u)
            m |= ch_fits(key, mode, ty, (key + r) % 12) << d++;
    return m;
}
/* the chord a key plays (its notes into out, how many): the chord on it, or the mode's own on the nearest degree */
static int ch_notes(int t, int note, uint8_t out[4])
{
    int key = ch_key(t), mode = ch_mode(t), ty = ch_type(t), n = ch_n(ty);
    if (ch_fits(key, mode, ty, note % 12)) {
        for (int i = 0; i < n; i++)
            out[i] = (uint8_t)clampi(note + CTYPE_IV[ty][i], 0, 127);
        return n;
    }
    {
        int deg[7], d = 0, r = note, at = 0;
        for (int i = 0; i < 12; i++)
            if (CMODE_SET[mode] >> i & 1u)
                deg[d++] = i;
        while (!(CMODE_SET[mode] >> ((r - key + 120) % 12) & 1u))   /* (down to the scale) */
            r--;
        for (int i = 0; i < 7; i++)
            if (deg[i] == (r - key + 120) % 12)
                at = i;
        for (int i = 0; i < n; i++) {                /* (thirds of the mode, stacked) */
            int j = at + 2 * i;
            out[i] = (uint8_t)clampi(r + deg[j % 7] - deg[at] + 12 * (j / 7), 0, 127);
        }
        return n;
    }
}
static const char *const LINK_NAME[9] = {"off", "T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8"};
static const char *const FOLLOW_NAME[NBM] = {"no", "diatonic", "transpose", "harmony", "ch. deg"};
static const char *const CORE2_NAME[4] = {"one core", "two cores", "lost", "barred"};
static const char *const USBA_NAME[2] = {"follows knob", "full"};
static const char *const BRAIN_KNOB[3] = {"key", "scale", "link"};

/* the keys: 0 = F3; the white and the black ones in order */
static const uint8_t WHITE_K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK_K[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
#define KEY_BASE 53                                  /* F3 at octave 0 */
enum { KM_NONE, KM_PLAY, KM_PUNCH, KM_BRAIN, KM_SAVE, KM_SOLO, KM_ROUTE, KM_IDLE, KM_PFX, KM_CHORD };   /* what a held key does
                                                                                                * (KM_IDLE: nothing) */

/* the input's and the screen's state */
static struct {
    uint32_t btn, keys, btn_used, btn_t[NB];
    uint32_t enc_t[NE];
    uint32_t act_t;
    char msg[2][32];                             /* (the second part up to 31: "no weave set: its ARP, Weave") */
    uint32_t msg_until;
    uint8_t msg_kind, msg_no;
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint8_t page;
    uint8_t any_btn;
    uint8_t card;                                    /* a help card on screen: its button + 1 */
    uint8_t ask;                                     /* a question on screen (SEL yes, HOME no) */
    char ask_q[48];
    void (*ask_yes)(void);
    void (*ask_no)(void);
    uint8_t ask_arg;
    uint8_t dirty;                                   /* the project changed since it was saved */
    uint8_t bar;                                     /* Steps: the bar shown 0..3 */
    uint8_t dsound;                                  /* a drum track: the key shown 0..10 */
    uint8_t cpu_shown;                               /* the header's CPU load (Tape), % */
    uint8_t song_act, song_slot;                     /* SAVE's page: what SEL does (SONG_ACT), the song */
    uint8_t oct_bend, oct_btrk, oct_dbl;             /* OCT held: the bend's button + 1 (B_OCTUP's 2), its track;
                                                      * the buttons pressed as a second tap (bits: up 2, down 1) */
    uint32_t oct_tap_t[2];                           /* each OCT button's tap let go last (ms; 0 none): down, up */
    uint8_t rem[SN], nrem;                           /* the remembered notes (the last keys held together) */
    uint8_t rem_fx;                                  /* PUNCH: the remembered effect + 1 */
    uint8_t chord[8], nchord;                        /* the keys held together now (notes) */
    uint8_t cursor;                                  /* step record: the step the keys write */
    uint8_t rec_armed;                               /* REC tapped while stopped: step record */
    uint8_t srec_down;                               /* step record: the keys of the chord being written still down */
    uint8_t rec_held, rec_latched;                   /* REC down while playing (momentary); REC + PLAY latched it */
    uint8_t kmode[NKEYS], knote[NKEYS];              /* each held key: KM_*, its note / scene / fx */
    uint32_t key_t[NKEYS];
    uint32_t play_t;
    uint32_t punch_latched;
    uint8_t last_inst;                               /* the instrument track selected last (the FX pages audition it) */
    uint16_t solo;                                   /* the black keys held on Mix: the tracks soloed (bit t) */
    uint16_t solo_mute;                              /* the mutes before the solo */
    uint16_t solo_lat;                               /* the tracks a double tap soloed: they stay soloed, let go */
    uint8_t solo_tap_trk, solo_tap_mut;              /* Mix: the last tap's track, whether it muted, and when it was
                                                      * let go (a double tap) */
    uint32_t solo_tap_t;
    uint16_t preset_i, pick_preset;               /* (more than 255 presets and user slots) */
    uint8_t pfx;                                     /* HOME's punch-in FX on (SEL): the white keys are the effects */
    uint16_t pfx_keys;                               /* the effects held (engine.h PF_*: eng_pfx) */
    uint8_t pick_engine, pick_slot, pick_fx, pick_weave, pick_save;   /* (pick_save: SAVE TO's slot) */
    uint8_t pick_kit, pick_kslot;                    /* a kit track's KIT (0..3 factory, 4.. user) and SAVE KIT */
    uint8_t pick_bt;                                 /* Bluetooth audio's FORGET: the remembered device */
    uint8_t pick_clear, pick_paste;
    int8_t pick_shift, pick_rot;                     /* SHIFT NOTES' semitones (-24..24) and ROTATE's steps (-16 left ..
                                                      * 16 right), never 0 (0: the first's, 1) */        /* Steps' CLEAR (notes, locks, both), ROTATE (forward, back),
                                                      * PASTE (the copy, its locks only): kept from list to list */
    uint8_t name_slot;
    uint8_t playing;
    uint8_t scene_seen;
    uint8_t scene_pg;                                /* Arrange, Song: the white keys are scenes 1-16 (0) or 17-32 (1) */
    uint8_t scene_from, scene_made;                  /* a scene key's press: the scene playing before it (0xFF none),
                                                      * and whether the press made the scene (a copy) */
    uint8_t seq_lat;                                 /* SEQ tapped: the tape's tools on the keys until SEQ again */
    uint8_t play_fresh;                              /* the transport was started by a PLAY press (not stopped since) */
    uint8_t play_rec;                                /* ... and that press recorded (a double tap records again) */
    uint8_t restart;                                 /* PLAY twice quickly while playing: start again from the start
                                                      * once stopped (1; 2: recording, armed again) */
    uint8_t join_left, join_trk;                     /* JOIN took the cut right of the head: the next takes the left */
    uint8_t tune_k;                                  /* Tuning: the note name chosen (0 C .. 11 B) */
    int16_t join_bar;
    uint32_t sig[6];
} ui;

/* the tape (seq/tape.h): the Tape page (HOME) shows it, SEQ held + white keys 1-7 cut it (ui.c tape_tool) */
static tape_clip_t tape_clip PLAT_POOL;              /* LIFT's: what DROP puts down */
static int16_t tape_goto = -1;                       /* playing: the bar KNOB 1 queued for the next bar line, -1 none */
static uint8_t tape_take;                            /* a take recorded since the last: HOME + REC takes it away */
static uint8_t tape_zoom = 1;                        /* the bars the page shows: TAPE_ZOOM[tape_zoom] */
static uint32_t tape_pos;                            /* the position while playing (the bar it stops in: the head) */
static const uint8_t TAPE_ZOOM[5] = {4, 8, 16, 32, 64};
#define NTZOOM 5
static int tape_trk(void);                           /* the track the keys record onto, 0..3 */
/* a tape track's playing quantise, 0..100 % (its trk_t rsv[0]; seq.c tp_qtime) */
static int tape_quant(int t) { return t >= 0 && t < TAPE_TRK ? (proj.trk[t].rsv[0] > 100 ? 100 : proj.trk[t].rsv[0]) : 0; }
static int playing(void);
static uint32_t tape_now(void) { return playing() ? seq_tape_now(&seq) : (uint32_t)pats.tape.head * TAPE_TPB; }

/* SEL: the screen as a list: the page's knobs, then its actions */
enum { LK_KNOB, LK_MORE, LK_ACTION, LK_PICK, LK_NOTE, LK_HEAD };   /* LK_NOTE: a line that says what to do; LK_HEAD:
                                                                    * a section's name (neither ever picked) */
enum { A_ENGINE, A_PRESET, A_SCRAMBLE, A_SAVE_PRESET, A_INIT, A_FOLLOW, A_LOAD_PROJ, A_NEW_PROJ, A_USB_AUDIO,
       A_PANIC, A_EFFECT, A_PLAYMODE, A_FTYPE, A_FX_HP, A_FX_LP, A_FX_SEND, A_PUMP_BY, A_PUMP_REL, A_PUMP_ACC, A_LEVEL,
       A_SAVE_TO, A_RANDOM_SOUNDS, A_MIDI_OUT, A_LOOP_FREE, A_CC_OUT, A_SCENES_OUT, A_KIT, A_SAVE_KIT, A_MIDI_CC,
       A_USB_HOST, A_BT_MIDI, A_BT_AUDIO, A_BT_ADEV, A_BT_DEVICE, A_BT_DEV, A_BT_LOOK, A_BT_FORGET, A_BT_DISCONNECT,
       A_COPY_SOUND, A_PASTE_SOUND, A_COPY_KEY, A_PASTE_KEY, A_KIT_FILTER, A_LARGE_TYPE, A_CC_IN, A_FX_WIDTH, A_LIFT,
       A_DROP, A_SPLIT, A_JOIN, A_ERASE, A_LOOP, A_TO_START, A_UNDO_TAKE, A_CLEAR_TRACK, A_INSERT_BAR, A_MEMO,
       A_TUNE_RESET, A_BEND_DEPTH, A_BEND_SPEED, A_BRIGHT, NACTIONS };
static const char *const ACTION_NAME[NACTIONS] = {
    "ENGINE", "PRESET", "SCRAMBLE", "SAVE AS PRESET", "RESET SOUND", "FOLLOWS CONDUCTOR", "LOAD SONG", "NEW SONG",
    "USB AUDIO", "ALL NOTES OFF", "EFFECT", "PLAY MODE", "FILTER TYPE", "HIGH-PASS", "LOW-PASS", "TO FX II",
    "PUMP BY", "RELEASE", "ACCENT", "MASTER LEVEL", "SAVE TO", "RANDOMIZE PRESETS", "MIDI OUT", "LOOP THROWS",
    "CC OUT", "SCENES OUT", "KIT", "SAVE KIT", "KNOB CC", "USB PORT", "BT MIDI", "BT AUDIO", "AUDIO DEVICE",
    "MIDI DEVICE", "DEVICE", "LOOK AGAIN", "FORGET", "DISCONNECT", "COPY SOUND", "PASTE SOUND", "COPY DRUM",
    "PASTE DRUM", "KIT FILTER", "LARGE TYPE", "CC IN", "PING WIDTH", "LIFT", "DROP", "SPLIT", "JOIN", "ERASE",
    "LOOP", "TO START", "UNDO TAKE", "CLEAR TRACK", "INSERT BAR", "MEMO", "RESET TUNING", "BEND DEPTH",
    "BEND SPEED", "BRIGHTNESS"};
/* the screen's brightness (settings_t tune_rsv[2]: 1..10, 0 full) and the metronome's sound (rsv[3] bits 1..4: its
 * index, project.c METRO_SND) */
static int bright_level(void) { return proj.tune_rsv[2] >= 1 && proj.tune_rsv[2] <= 10 ? proj.tune_rsv[2] : 10; }
#define NMETRO_SOUND 10
static const char *const METRO_SOUND[NMETRO_SOUND] = {"beep", "soft kick", "wood", "click", "rim", "cowbell", "hat",
                                                      "clave", "tick", "blip"};
static const char *const METRO_ABOUT[NMETRO_SOUND] = {"a short sine, higher on the bar", "a low, quiet thump",
                                                      "a hollow wooden knock", "a dry noise click", "a rim's crack",
                                                      "two tones, a little bell", "a closed hat's hiss",
                                                      "a bright, short clave", "a tiny high tick",
                                                      "a soft electronic blip"};
static int metro_sound(void) { return (proj.rsv[3] >> 1 & 15u) % NMETRO_SOUND; }
/* SAVE's songs: what SEL does (the song it does it to: K2, for load and save) */
#define NSONG_ACT 5
static const char *const SONG_ACT[NSONG_ACT] = {"load", "save to", "new song", "random presets", "all notes off"};
static const char *const SONG_ABOUT[NSONG_ACT] = {"open another song (this one is saved by itself)",
                                                  "this song into another slot", "an empty song in a free slot",
                                                  "new sounds on T2 to T6", "stop every sound now"};
static int song_act_slot(void) { return ui.song_act % NSONG_ACT < 2u; }
static void proj_slot_text(int slot, char *t);
/* OCT+ / OCT- held: the keys' track bent up / down (settings_t tune_rsv[0]: the cents + 1, 0 the default; [1] the
 * speed's index + 1, 0 the default); tapped twice: the octave */
#define BEND_DEF 100
#define BEND_MS_DEF 2
static int bend_depth(void) { return proj.tune_rsv[0] && proj.tune_rsv[0] <= BEND_MAX + 1 ? proj.tune_rsv[0] - 1 : BEND_DEF; }
static int bend_speed(void) { return proj.tune_rsv[1] && proj.tune_rsv[1] <= NBEND_MS ? proj.tune_rsv[1] - 1 : BEND_MS_DEF; }
static const char *const CLEAR_WHAT[3] = {"notes", "locks", "notes and locks"};
/* a pick ALGORITHM sets at once (a setting: SEL only leaves the list), as against a choice SEL then carries out */
static int pick_sets(int a)
{
    switch (a) {
    case A_FOLLOW: case A_USB_AUDIO: case A_LARGE_TYPE: case A_PLAYMODE: case A_FTYPE:
    case A_FX_HP: case A_FX_LP: case A_FX_SEND: case A_PUMP_BY: case A_PUMP_REL: case A_PUMP_ACC: case A_LEVEL:
    case A_MIDI_OUT: case A_LOOP_FREE: case A_CC_OUT: case A_SCENES_OUT: case A_MIDI_CC:
    case A_USB_HOST: case A_KIT_FILTER: case A_CC_IN: case A_FX_WIDTH: case A_BEND_DEPTH: case A_BEND_SPEED:
    case A_BRIGHT:
        return 1;
    default:
        return 0;
    }
}
/* a MIDI track's eight rows of A_MIDI_CC: each knob's CC (ui.c list_midi_knob reads the digit back) */
static const char *const MIDI_CC_ROW[8] = {"KNOB 1 CC", "KNOB 2 CC", "KNOB 3 CC", "KNOB 4 CC", "KNOB 5 CC",
                                           "KNOB 6 CC", "KNOB 7 CC", "KNOB 8 CC"};
#define LIST_ROWS 40                  /* (HOME's, EDIT's: their pages' knobs, their actions, the sections' names) */
#define LIST_SHOWN 10                 /* rows of LIST_RH on the screen (a section's name is LIST_HH) */
#define LIST_RH (LARGE ? 26 : 20)     /* (large type: taller rows, about seven on the screen) */
#define LIST_HH (LARGE ? 20 : 14)
static struct {
    uint8_t open, n, sel, top;
    uint8_t bt;                                      /* a Bluetooth list instead of the page's: 1 audio, 2 MIDI devices */
    struct { const char *name; char val[24]; uint8_t kind, id; } row[LIST_ROWS];
} lst;

/* the undo: one stage, whatever was changed last (HOME + REC swaps it back, HOME + PLAY swaps again: redo): a
 * pattern with its locks, a track's sound (or T2-T8 at once), the master, or the arrangement (song, scenes, weave) */
enum { U_PAT, U_SOUND, U_MASTER, U_ARR };
#define UNDO_LANES 13                     /* (a pattern's 12 locks and its random pool) */
static struct {
    uint8_t valid, redo, kind, trk, n, pt, nl, rsv;
    uint32_t t;
    union {
        struct { tpat_t pat; lane_t lane[UNDO_LANES]; } p;
        trk_t s[NTRK_RUN - 1];          /* (T2-T6 at once: the tracks that run, pattern.h TAPEY_LEGACY) */
        uint8_t master[NMS];
        struct { song_t song; scene_t scene[NSCENE]; } a;
    } u;
} undo PLAT_POOL;
static uint8_t snd_clip, key_clip, key_clip_k;   /* COPY SOUND (the track + 1), COPY DRUM (the kit track + 1, its key):
                                                  * read at PASTE (no copy kept: the pool is short) */

/* ---------------------------------------------------------- helpers --- */
static char *num_s(uint32_t v, char *b)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static char *num_i(int32_t v, char *b)
{
    if (v < 0) {
        *b++ = '-';
        v = -v;
    }
    return num_s((uint32_t)v, b);
}
static char *s_cat(char *b, const char *s)
{
    while (*s)
        *b++ = *s++;
    *b = 0;
    return b;
}
static uint32_t hash_u(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t hash_s(uint32_t h, const char *s)
{
    while (s && *s)
        h = hash_u(h, (uint8_t)*s++);
    return h;
}
static uint32_t s_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
static int s_eq(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static char *upcase(char *s)
{
    for (char *c = s; *c; c++)
        if (*c >= 'a' && *c <= 'z')
            *c = (char)(*c - 32);
    return s;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
#include "dsp/fm6.h"                                  /* (fm6_shape: the fm6 picture) */
#include "bt.c"                                      /* Bluetooth audio and MIDI devices: their state, their words */
static char *note_name(int n, char *b)               /* "C4" (60), "Eb3" */
{
    char *e = s_cat(b, NOTE_NAME[(n % 12 + 12) % 12]);
    return num_i(n / 12 - 1, e);
}
static const int8_t SIN32[32] = {0, 20, 38, 56, 71, 83, 92, 98, 100, 98, 92, 83, 71, 56, 38, 20,
                                 0, -20, -38, -56, -71, -83, -92, -98, -100, -98, -92, -83, -71, -56, -38, -20};
static int32_t sin100(uint32_t k) { return SIN32[k & 31u]; }

/* a rounded box; the corners anti-aliased (each corner pixel by its distance from the corner's centre) */
static void cv_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
#ifdef GFX_AUDIT
    gfx_audit_box(x, y, w, h);
#endif
    if (r > h / 2)
        r = h / 2;
    if (r > w / 2)
        r = w / 2;
    if (r < 1) {
        cv_rect(x, y, w, h, c);
        return;
    }
    cv_rect(x, y + r, w, h - 2 * r, c);
    cv_rect(x + r, y, w - 2 * r, r, c);
    cv_rect(x + r, y + h - r, w - 2 * r, r, c);
    for (int32_t j = 0; j < r; j++)
        for (int32_t i = 0; i < r; i++) {
            float dx = (float)r - ((float)i + 0.5f), dy = (float)r - ((float)j + 0.5f), d2 = dx * dx + dy * dy;
            float cov = (float)r + 0.5f - (d2 > 1.0f ? f_sqrt1(d2) : 1.0f);
            uint32_t a = cov >= 1.0f ? 256u : cov <= 0.0f ? 0u : (uint32_t)(cov * 256.0f);
            cv_blend(x + i, y + j, c, a);                     /* the four corners, mirrored */
            cv_blend(x + w - 1 - i, y + j, c, a);
            cv_blend(x + i, y + h - 1 - j, c, a);
            cv_blend(x + w - 1 - i, y + h - 1 - j, c, a);
        }
}
static void cv_frame(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c, uint16_t in)
{
    cv_round(x, y, w, h, r, c);
    cv_round(x + 1, y + 1, w - 2, h - 2, r > 0 ? r - 1 : 0, in);
}
static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(cx - text_w(f, s) / 2, y, f, s, c);
}
/* text turned a quarter left, read bottom to top: its foot at y (it runs up from there), centred on cx across; cut to
 * len pixels long (the letters that fit) */
static void text_up(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, int32_t len, uint16_t c)
{
    char t[16];
    uint32_t n = 0;
    for (; s[n] && n < sizeof t - 1u; n++)
        t[n] = s[n];
    t[n] = 0;
    while (n > 1 && text_w(f, t) > len)
        t[--n] = 0;
    loom_up = 1, loom_ox = cx, loom_oy = y;
    cv_text(cx, y - (int32_t)f->h / 2, f, t, c);
    loom_up = 0;
}
static void text_r(int32_t xr, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(xr - text_w(f, s), y, f, s, c);
}
static int32_t cap_y(int32_t top, int32_t h, const felucca_font_t *f)
{
    int32_t c2 = f == &FONT_L ? 28 : f == &FONT_M ? 21 : 14;
    return (2 * top + h - 1 - c2) >> 1;
}
static int32_t text_fit(int32_t x, int32_t y, const felucca_font_t *f, const char *s, int32_t w, uint16_t c)
{
    char b[48];
    uint32_t n;
    for (n = 0; n < sizeof b - 1u && s[n]; n++)
        b[n] = s[n];
    b[n] = 0;
    while (n && text_w(f, b) > w)
        b[--n] = 0;
#ifdef GFX_AUDIT
    if (s[n])                                        /* (the layout audit: a text cut to fit is cut off on the screen) */
        ga_report("CUT TO FIT", s, b, x, y + cv_oy);
#endif
    return cv_text(x, y, f, b, c);
}
static uint32_t s_find_sp(const char *s)            /* the first space's place (the end: none) */
{
    uint32_t i = 0;
    while (s[i] && s[i] != ' ')
        i++;
    return i;
}
static int upper_only(const char *s)
{
    while (*s)
        if ((uint8_t)*s++ > 95u)
            return 0;
    return 1;
}
static int32_t pill_o(int32_t x, int32_t y, int32_t w, const char *s, uint16_t c, uint16_t fg)
{
    if (!w)
        w = text_w(&FONT_S, s) + 16;
    cv_round(x, y, w, 20, 6, c);
    cv_round(x + 1, y + 1, w - 2, 18, 5, K_BG);
    text_c(x + w / 2, y + 2, &FONT_S, s, fg);
    return x + w;
}
static int32_t wrap_do(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, const char *s, uint16_t c, int draw)
{
    char line[48];
    while (*s) {
        uint32_t n = 0, cut = 0;
        while (s[n] && n < sizeof line - 1u) {
            line[n] = s[n];
            line[n + 1] = 0;
            if (text_w(f, line) > w)
                break;
            n++;
            if (!s[n] || s[n] == ' ')
                cut = n;
        }
        if (!cut)
            cut = n ? n : 1;
        line[cut] = 0;
        if (draw)
            cv_text(x, y, f, line, c);
        y += f->h > 17 ? f->h + 1 : 17;           /* (a line's pitch: 17, a larger face its height) */
        s += cut;
        while (*s == ' ')
            s++;
    }
    return y;
}
static int32_t wrap(int32_t x, int32_t y, int32_t w, const felucca_font_t *f, const char *s, uint16_t c)
{
    return wrap_do(x, y, w, f, s, c, 1);
}
#define SEP_W 13
static int32_t segs_w(const felucca_font_t *f, const char *s)
{
    char b[48];
    int32_t w = 0;
    uint32_t n = 0;
    for (;; s++) {
        if (*s == '|' || *s == '>' || !*s) {
            b[n] = 0;
            w += text_w(f, b);
            n = 0;
            if (!*s)
                return w;
            w += SEP_W;
        } else if (n < sizeof b - 1u)
            b[n++] = *s;
    }
}
static int32_t segs(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    char b[48];
    uint32_t n = 0;
    for (;; s++) {
        if (*s == '|' || *s == '>' || !*s) {
            b[n] = 0;
            x = cv_text(x, y, f, b, c);
            n = 0;
            if (!*s)
                return x;
            if (*s == '>')
                for (int j = 0; j < 7; j++)
                    cv_rect(x + 4 + (j < 4 ? j : 6 - j), y + 6 + j, 2, 1, K_FAINT);
            else
                cv_round(x + 5, y + 8, 3, 3, 1, c);
            x += SEP_W;
        } else if (n < sizeof b - 1u)
            b[n++] = *s;
    }
}

/* --------------------------------------------------------- the model --- */
/* the bands, top to bottom: the header, the main band (a page's picture), the tag, the knobs, the hints (the
 * encoders' line, the footer). Large type (Setup > SEL > LARGE TYPE, gfx_thetapesuite.c loom_type) gives the header, the
 * tag and the knobs more room and the picture less; the hints stay where and as they are */
typedef struct { int16_t hdr_h, main_y, main_h, tag_y, tag_h, knb_y, knb_h, enc_y, foot_y; } bands_t;
static const bands_t BANDS[5] = {{24, 24, 120, 144, 14, 158, 50, 208, 224},
                                 {30, 30, 82, 112, 24, 136, 72, 208, 224},
                                 {30, 30, 98, 128, 24, 152, 72, 224, 224},    /* (large, Steps: one hint row) */
                                 {24, 24, 64, 88, 14, 158, 50, 208, 224},     /* (two rows of knobs, ENV's Filter: the
                                                      * main band shorter, the second row at KNB_Y - KNB_ROW2) */
                                 {24, 24, 120, 144, 0, 144, 50, 194, 226}};   /* (the tape's tools on: no tag, the
                                                      * knobs up, the tools' keys in the 46 px below them) */
#define KNB_ROW2 54
/* the pages with two rows of knobs (PRESETS picks the row the knobs turn): ENV's Filter (the type; cutoff .. keytrk),
 * LFO's first (the type; rate, amount, dest), GLO's Master out (drums .. pump; pump by .. level) */
static uint8_t two_row[5];                           /* (0: the upper row; each page opens on it) */
static int two_rows_page(int p) { return p == P_FILTER || p == P_LFO || p == P_MASTER3 || p == P_FX1 || p == P_FX2; }
#define ACT_ROW two_row[ui.page == P_FILTER ? 0 : ui.page == P_LFO ? 1 : ui.page == P_MASTER3 ? 2 : ui.page == P_FX1 ? 3 : 4]
                                                     /* (FX I, FX II: the effect, HP, LP, a delay's WIDTH above; the
                                                      * effect's own four below) */
static const bands_t *band = &BANDS[0];
#define HDR_H (band->hdr_h)
#define MAIN_Y (band->main_y)
#define MAIN_H (band->main_h)
#define TAG_Y (band->tag_y)
#define TAG_H (band->tag_h)                          /* the small font's descenders fit */
#define KNB_Y (band->knb_y)
#define KNB_H (band->knb_h)
#define ENC_Y (band->enc_y)
#define FOOT_Y (band->foot_y)
#define LARGE (band == &BANDS[1] || band == &BANDS[2])   /* large type on (its faces there: gfx_thetapesuite.c lt_on) */
#define TWO_ROWS (band == &BANDS[3])                 /* two rows of knobs (ENV's Filter) */
#define TOOL_BAND (band == &BANDS[4])                /* the tape's tools' keys under the knobs */
#define PIC_H (MAIN_H - 32)                          /* an engine's picture under its name (88 today) */
#define LY(a, b) (LARGE ? (b) : (a))                 /* a coordinate today, in large type */
#define MY(y) (LARGE ? (y) * MAIN_H / 120 : (y))     /* a y in the main band, scaled to large type's shorter band */
#define F_CAP (&LFONT_XS)                            /* a page's explanation ("tracks that follow"): small in large type
                                                      * too, as the hints */
enum { AL_INFO, AL_DONE, AL_UNDO, AL_REDO, AL_ASK, AL_NO };

static int sel_trk(void) { return proj.trk_sel < NALLTRK ? proj.trk_sel : 0; }
static int is_aux(int t) { return t >= NTRK; }
static int is_seqt(int t) { return t < NSEQT; }
static int is_drum(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE; }
static int is_midi(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_MIDI; }   /* (no sound: notes and CCs
                                                                                         * out, synth.h EG_MIDI) */
static int is_acid(int t) { return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_ACID; }   /* (its 303's own envelope:
                                                                                         * no Filter env page) */
/* a page's name: a drum track's Play page is its Key page, its Filter env page the kit's envelope */
static const char *page_name_of(int p, int trk)
{
    if (is_drum(trk) && p == P_PLAY)
        return "Key";
    if (is_drum(trk) && p == P_ENV2)
        return "Kit env";
    if (is_drum(trk) && p == P_PLAY2)
        return "Sends";
    if (trk < NTRK && !is_drum(trk) && !is_aux(trk) && p == P_PLAYERS3 && proj.trk[trk].par[TP_PLAYER] % NPL == PL_RAND)
        return "Players 3";                          /* (the arp's page 3 is Hold) */
    if (trk < NTRK && p == P_SUB && proj.trk[trk].par[TP_ENGINE] == EG_SAMPLE)
        return "Loop";
    if ((is_drum(trk) || is_midi(trk)) && p == P_SUB)
        return "Adjust 2";
    return PAGE_NAME[p % NPAGES];
}
/* the filter type the Filter pages' PRESET and their list turn: a drum track's key's own (its Envelope and
 * Filter pages), the kit bus's (Kit env, Kit filter), else the voice filter's */
static int ftype_param(int trk, int page)
{
    if (is_drum(trk) && (page == P_ENV || page == P_FILTER))
        return TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE);
    return TP_FTYPE;
}
static int is_fx(int t) { return t == AUX_FX1 || t == AUX_FX2; }
static int cur_scene(void) { return seq.scene < NSCENE ? seq.scene : 0; }
static int cur_pat(int t) { return is_seqt(t) ? seq.ppat[t] % NPATT : 0; }
static tpat_t *tpat(int t) { return &pats.pat[is_seqt(t) ? t : 0][cur_pat(t)]; }
static int playing(void) { return seq.playing; }
#define NCIN 4                                       /* the count-in's choices (proj.rsv[0]): off, 1 bar, 2 bars, on note */
#define CIN_NOTE 3
static int recording(void) { return seq.rec || seq.rec_wait || ui.rec_armed; }
static int page_btn_held(int b);
static int home_held(void) { return ui.btn >> B_HOME & 1u; }
static int snd_page(int p) { return (p >= P_ENGINE && p <= P_PLAYERS3) || p == P_SOUND || p == P_CHORDS; }   /* a track's pages */
static int seq_tools(void) { return ui.seq_lat || (ui.btn >> B_SEQ & 1u); }   /* the white keys the tape's tools */
static int pfx_mode(void) { return ui.pfx && ui.page == P_ARRANGE && !seq_tools() && !lst.open; }   /* the punch-in FX */
/* the menus whose foot is the four knobs (the page dots by SELECT, the track by ALGORITHM; no hint lines): EDIT, FX,
 * ENV, LFO, ARP */
static int knob_foot(void)
{
    int b = PAGE_BTN[page_group(ui.page)].btn;
    return b == B_EDIT || b == B_FX || b == B_ENV || b == B_LFO || b == B_ARP || ui.page == P_MASTER3 ||
           ui.page == P_ARRANGE;
}
static int kit_slot(int t)                           /* a kit track's place among the kits (scene_t kmute), -1 none */
{
    int k = 0;
    if (!is_drum(t))
        return -1;
    for (int i = 0; i < t; i++)
        k += is_drum(i);
    return k < NKITM ? k : -1;
}
static int pl_type(int t) { return is_aux(t) || is_drum(t) ? PL_OFF : proj.trk[t].par[TP_PLAYER] % NPL; }   /* (a kit has no player) */
#define CTYPE_NAME(par) (tp_info_par(TP_CTYPE, par)->names[(par)[TP_CTYPE] % NCT])   /* the character's type */
static int inst_trk(void) { return is_aux(sel_trk()) ? ui.last_inst % NTRK : sel_trk(); }   /* the keys' instrument */
static int fx_page(int p) { return p == P_FX1 || p == P_FX2; }
/* the track a page's knobs edit: the FX pages their effect track, Character and Sends the instrument */
static int page_trk(int p)
{
    return p == P_FX1 ? AUX_FX1 : p == P_FX2 ? AUX_FX2 : p == P_SENDS || p == P_CHARACTER ? inst_trk() : sel_trk();
}
static int kit_x_page(int t)                         /* a kit whose key shown has eight knobs: its
                                                      * knobs 5..8 on Engine 2 (TP_DRUMX) */
{
    return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_DRUMLINE &&
           dm_knobs(proj.trk[t].par[TP_DRUM(ui.dsound % DL_NSOUND, DP_MODEL)] % NDM) > 4;
}
static int x_page(int t)                             /* the engine has a second page of knobs (TP_X1..X4) */
{
    int e = t < NTRK ? proj.trk[t].par[TP_ENGINE] : -1, m = t < NTRK ? proj.trk[t].par[TP_E4] % NSM : 0;
    return e == EG_RAYON || e == EG_KNIT || e == EG_MIDI || e == EG_ACID || e == EG_FM6 || (e == EG_SAMPLE && (m == SM_LOOP || m == SM_PINGPONG)) ||   /* (the
                                                                                     * sample's loop page: looping) */
           kit_x_page(t);
}
static int group_n(int g)
{
    int trk = sel_trk(), b = PAGE_BTN[g].btn;
    if (b == B_EDIT)                                 /* (grp_page: the conductor's Sub third; a kit, an FX track: two) */
        return is_aux(trk) ? 2
             : x_page(trk) ? 5 : 4;   /* (an instrument: Sound first) */      /* (a kit: Engine, Key, Sends: the key's own; Engine 2 after Engine when the
                                          * key's model has eight knobs) */
    if (b == B_ARP)                                  /* (grp_page: Players, Players 2, Hold the arp's; the Weave
                                                      * page went with the patterns) */
        return is_aux(trk) || is_drum(trk) ? 1 : pl_type(trk) == PL_OFF ? 2   /* (Chords second, every instrument) */
             : pl_type(trk) == PL_ARP || pl_type(trk) == PL_RAND ? 4 : 3;
    if (b == B_ENV)
        return is_drum(trk) ? 4 : is_midi(trk) ? 1 : is_acid(trk) ? 2 : 3;   /* a kit: the key's envelope, filter; the
                                                           * kit's envelope, filter (a MIDI track: none, page_button
                                                           * stays; acid: its 303's envelope and filter) */
    if (b == B_LFO && is_midi(trk))
        return 1;
    if (b == B_FX && is_midi(trk))
        return 2;                                    /* (grp_page: FX I, FX II: no Character, no Sends; the Throws went
                                                      * with the patterns) */
    if (b == B_FX)
        return 4;
    if (b == B_GLO)
        return DEBUG_BUILD ? 11 : 10;                /* Signal Flow last (Debug after it, in a debug build only) */
    return PAGE_BTN[g].n;
}
/* a button's i-th page now (ARP's depend on the player: the arp has Hold before Weave; the conductor and the
 * throws only Weave), and a page's place among them (-1: not one of them now) */
/* the keys' octave, each track its own (OCT+ / OCT- tapped twice): its rsv[3] bits 4..7, the octave + 8 (0: none) */
static int key_oct(void)
{
    int t = inst_trk(), v = proj.trk[t].rsv[3] >> 4;
    return v >= 4 && v <= 12 ? v - 8 : 0;
}
static void key_oct_set(int o)
{
    int t = inst_trk();
    proj.trk[t].rsv[3] = (uint8_t)((proj.trk[t].rsv[3] & 15u) | (uint32_t)(o + 8) << 4);
}
static int grp_page(int g, int i)
{
    if ((PAGE_BTN[g].btn == B_ENV || PAGE_BTN[g].btn == B_LFO) && is_midi(sel_trk()))
        return P_ENGINE;                             /* (a MIDI track has no sound to shape: its knobs instead) */
    if (PAGE_BTN[g].btn == B_EDIT && sel_trk() < NTRK) {   /* an instrument: Sound, then its pages */
        if (i <= 0)
            return P_SOUND;
        i--;
    }
    if (PAGE_BTN[g].btn == B_EDIT && sel_trk() < NTRK && (proj.trk[sel_trk()].par[TP_ENGINE] == EG_SAMPLE ||
        is_drum(sel_trk()) || is_midi(sel_trk())) && x_page(sel_trk())) {  /* a looping sample: its Loop page second, after Engine (a
                                                      * kit's key of eight knobs: Engine 2) */
        static const uint8_t SMPP[4] = {P_ENGINE, P_SUB, P_PLAY, P_PLAY2};
        return SMPP[i & 3];
    }
    if (PAGE_BTN[g].btn == B_FX && is_midi(sel_trk()))
        return P_FX1 + i % 3;                        /* (a MIDI track: no sound for Character or Sends) */
    if (PAGE_BTN[g].btn == B_ARP) {
        static const uint8_t ARPP[3] = {P_PLAYERS, P_PLAYERS2, P_PLAYERS3};
        static const uint8_t OTHER[2] = {P_PLAYERS, P_PLAYERS2};
        int trk = sel_trk();
        int n = group_n(g);
        if (is_aux(trk) || is_drum(trk))
            return P_PLAYERS;                        /* (a kit: its page shows it off) */
        i = (i % n + n) % n;
        if (i <= 1)                                  /* Players, then Chords, then the player's own */
            return i ? P_CHORDS : P_PLAYERS;
        return pl_type(trk) == PL_ARP || pl_type(trk) == PL_RAND ? ARPP[i - 1] : OTHER[i - 1];
    }
    return PAGE_BTN[g].first + i;
}
static int grp_index(int p)
{
    int g = page_group(p), n = group_n(g);
    for (int i = 0; i < n; i++)
        if (grp_page(g, i) == p)
            return i;
    return -1;
}
/* the TP_* a page's knob k edits, -1 none */
static int fx_pick_of(int trk);
static int tp_page_param(int p, int k, int trk)
{
    static const int8_t M[][4] = {
        {TP_E1, TP_E2, TP_E3, TP_E4}, {TP_VMODE, TP_PORTA, TP_BEND, TP_VOLUME}, {TP_OCT, -1, -1, -1},
        {TP_X1, TP_X2, TP_X3, TP_X4},
        {TP_A, TP_D, TP_S, TP_R},
        {TP_CUT, TP_RES, TP_FENV, TP_KTRK}, {TP_FA, TP_FD, TP_FS, TP_FR}, {TP_CUT, TP_RES, TP_FENV, TP_KTRK},
        {TP_CTYPE, TP_CAMT, TP_CTONE, TP_CMIX},
        {TP_SEND1, TP_SEND2, TP_PAN, TP_LEVEL},
        {TP_E1, TP_E2, TP_E3, TP_E4}, {TP_E1, TP_E2, TP_E3, TP_E4},
        {TP_LTYPE, TP_LSPEED, TP_LAMT, TP_LDEST},
        {TP_LX, TP_LX2, -1, -1}, {TP_PLAYER, TP_P1, TP_P2, TP_P3}, {TP_AP1, TP_AP2, TP_AP3, TP_AP4},
        {TP_P4, -1, -1, -1}, {TP_SEND1, TP_SEND2, TP_PAN, TP_LEVEL}};
    (void)sizeof(char[sizeof M / sizeof M[0] == P_MIX - P_ENGINE + 1 ? 1 : -1]);   /* (a row a page) */
    if (p < P_ENGINE || p > P_MIX || k < 0 || k > 3)
        return -1;
    if (fx_page(p))                                  /* (the effect tracks' own knobs, whatever trk is) */
        return M[p - P_ENGINE][k];
    if (p == P_SENDS)                                /* (a kit's: the key's own, below) */
        return is_aux(trk) ? -1 : is_drum(trk) && k < 2 ? TP_DRUM(ui.dsound % DL_NSOUND, DP_SEND1 + k)
                                                        : M[p - P_ENGINE][k];
    if (p == P_CHORDS)                               /* (ARP's Chords: the track's rsv, no parameter) */
        return -1;
    if (p == P_CHARACTER)                            /* (a kit's: the whole kit's, after its bus filter) */
        return is_aux(trk) ? -1 : M[p - P_ENGINE][k];
    if (is_aux(trk)) {
        if (p == P_MIX)                              /* (the conductor and the throws: no sound, no fader) */
            return k == 3 && is_fx(trk) ? TP_LEVEL : -1;
        if (p == P_ENGINE)
            return TP_E1 + k;
        if (p == P_PLAY && is_fx(trk)) {             /* an FX track's page 2: high-pass, low-pass, a delay's PING WIDTH */
            static const int8_t F2[4] = {TP_FENV, TP_CUT, -1, TP_FX_WIDTH};
            return k == 3 && fx_pick_type(fx_pick_of(trk)) != FXT_DELAY ? -1 : F2[k];
        }
        return -1;
    }
    if (is_drum(trk)) {
        int key = ui.dsound % DL_NSOUND;
        if (p == P_ENGINE)
            return TP_DRUM(key, DP_K1 + k);
        if (p == P_SUB)                              /* the key's knobs 5..8 (a model's with eight) */
            return kit_x_page(trk) ? TP_DRUMX(key, k) : -1;
        if (p == P_PLAY) {
            static const uint8_t K2[4] = {DP_MODEL, DP_RANDOM, DP_PAN, DP_VOLUME};
            return TP_DRUM(key, K2[k]);
        }
        if (p == P_ENV) {                            /* the key's own envelope */
            static const uint8_t KE[4] = {DP_ATTACK, DP_HOLD, DP_DECAY, DP_LAG};
            return TP_DRUM(key, KE[k]);
        }
        if (p == P_FILTER) {                         /* and its filter (the type: PRESET) */
            static const uint8_t KF[4] = {DP_CUT, DP_RES, DP_FENV, DP_DRIVE};
            return TP_DRUM(key, KF[k]);
        }
        if (p == P_MIX)                              /* (a kit has no track sends: FX, Sends has its keys') */
            return k < 2 ? -1 : M[p - P_ENGINE][k];
        if (p == P_ENV2)                             /* the kit's envelope: lag, attack, random, length */
            return M[P_ENV - P_ENGINE][k];
        if (p == P_PLAY2)                            /* (a kit has no octave page: the key's sends, as FX's Sends) */
            return k < 2 ? TP_DRUM(key, DP_SEND1 + k) : -1;
    }
    if (p == P_SUB && !x_page(trk))
        return -1;
    if (p == P_SUB && k == 0 && home_held() && proj.trk[trk].par[TP_ENGINE] == EG_KNIT)
        return TP_O2FINE;                            /* knit's osc 2 with HOME held: its fine tune, in cents */
    if (is_drum(trk) && (p == P_PLAYERS || p == P_PLAYERS2 || p == P_PLAYERS3))
        return -1;                                   /* a kit: no player (its page shows it off) */
    if (pl_type(trk) == PL_RAND) {                  /* random: P1..P3, AP1..AP4, octave */
        if (p == P_PLAYERS)
            return TP_PLAYER + k;
        if (p == P_PLAYERS2)
            return TP_AP1 + k;
        if (p == P_PLAYERS3)
            return k == 0 ? TP_P4 : k == 1 ? TP_RUP : -1;   /* the octaves down and up */
    }
    if (p == P_PLAYERS2 && pl_type(trk) != PL_ARP)
        return k == 0 ? TP_P4 : -1;
    if (p == P_PLAYERS3 && pl_type(trk) != PL_ARP)
        return -1;
    return M[p - P_ENGINE][k];
}

/* a pen for smooth curves: pen_to draws an anti-aliased line from the last point (pen_up lifts it) */
typedef struct { float x, y, px, py; int down, steep; } pen_t;   /* (px, py: the last segment's start; steep: its axis,
                                                                 * -1 none yet) */
static void pen_up(pen_t *p) { p->down = 0; }
static void pen_to(pen_t *p, float x, float y, uint16_t c)
{
    if (p->down) {
        int st = f_abs(y - p->y) > f_abs(x - p->x);
        if (p->steep >= 0 && st != p->steep)     /* the curve turns to the other axis: the last segment's end column too */
            cv_line_ex(p->px, p->py, p->x, p->y, c, 1.7f, 1);
        p->steep = cv_line_ex(p->x, p->y, x, y, c, 1.7f, 0);
        p->px = p->x, p->py = p->y;
    } else
        p->steep = -1;
    p->x = x, p->y = y, p->down = 1;
}
static float ease_exp(float t)                       /* 1 -> 0 along an exponential, reaching 0 at t = 1 */
{
    static const float E4 = 0.0183156f;              /* exp(-4) */
    return (fm_expf(-4.0f * t) - E4) / (1.0f - E4);
}

/* ---------------------------------------------------------- alerts --- */
#define AL_X 28
static void alert_box(int kind)
{
    uint16_t fill = kind == AL_ASK ? K_REC : kind == AL_NO ? K_PANEL2 : K_PANEL;
    uint16_t edge = kind == AL_ASK ? K_TEXT : kind == AL_NO ? K_TEXT : K_DIM;
    uint16_t badge = kind == AL_ASK ? K_TEXT : kind == AL_NO ? K_TEXT : K_DIM;
    uint16_t mark = kind == AL_ASK ? K_REC : K_BG;
    int32_t bx = 6, by = (HDR_H - 16) / 2;
    cv_round(1, 1, 238, HDR_H - 2, 7, edge);
    cv_round(2, 2, 236, HDR_H - 4, 6, fill);
    cv_round(bx, by, 16, 16, 8, badge);
    if (kind == AL_DONE) {
        for (int j = 0; j < 3; j++)
            cv_rect(bx + 4 + j, by + 7 + j, 2, 2, mark);
        for (int j = 0; j < 5; j++)
            cv_rect(bx + 7 + j, by + 9 - j, 2, 2, mark);
    } else if (kind == AL_UNDO || kind == AL_REDO) {
        int f = kind == AL_REDO, o = f ? -1 : 1;
        cv_rect(bx + 5 + o, by + 5, 6, 2, mark);
        cv_rect(bx + (f ? 4 : 10) + o, by + 5, 2, 6, mark);
        cv_rect(bx + 5 + o, by + 9, 6, 2, mark);
        for (int j = 0; j < 3; j++)
            cv_rect(bx + (f ? 13 - j : 2 + j) + o, by + 6 - j, 1, 2 * j + 1, mark);
    } else
        text_c(bx + 8, cap_y(by, 16, &LFONT_B), &LFONT_B, kind == AL_ASK ? "?" : kind == AL_NO ? "!" : "i", mark);
}
static void tempo_text(char *t)                      /* "120" (whole BPM; a tenth an older song kept: "120.5") */
{
    char *e = num_s(proj.tempo_x10 / 10u, t);
    if (proj.tempo_x10 % 10u) {
        *e++ = '.';
        num_s(proj.tempo_x10 % 10u, e);
    }
}
/* the engine's meters (eng_peak, the loudest since the last look), taken once a frame for everything that reads them:
 * the header's meter, the Mix page, the engine pictures */
static uint16_t ui_peak[NALLTRK];
static uint8_t ui_ghost[NTRK];                   /* (eng_ghost, taken with the meters) */
static void meters_take(void)
{
    for (int t = 0; t < NALLTRK; t++) {
        ui_peak[t] = eng_peak[t];
        eng_peak[t] = 0;
    }
    for (int t = 0; t < NTRK; t++) {
        ui_ghost[t] = eng_ghost[t];
        eng_ghost[t] = 0;
    }
}
static float lin_db(float g);
/* the header's meter, before the track's pill: what the track plays now (its level after the fader, falling 24 dB
 * a second, -45 to -9 dB: activity more than level; the aux tracks make no sound: what they do now lights it). 0 .. HM_H pixels */
#define HM_H 17
static int hdr_meter(int trk)
{
    static float db = -60.0f;
    static uint32_t last;
    uint32_t now = plat_ms(), dt = now - last;
    float v;
    last = now;
    if (trk >= NTRK && !is_fx(trk)) {            /* COND, THROW: a step with something on it, playing; WEAVE: a
                                                  * track weaving */
        const step_t *st;
        if (!playing() || trk >= NSEQT)
            return 0;
        st = &tpat(trk)->st[eng_step[trk] % NSTEP];
        return step_empty(st) ? 0 : HM_H;
    }
    v = lin_db((float)ui_peak[trk] * (1.0f / 16383.5f));
    db = fm_maxf(v, db - (float)(dt > 1000u ? 1000u : dt) * 0.024f);
    if (db <= -45.0f)
        return 0;
    return 1 + (int)((fm_minf(db, -9.0f) + 45.0f) * (float)(HM_H - 1) / 36.0f);
}
/* the battery, small and upright at the header's right (plat_battery): three bars from the foot, red at one or none;
 * a USB host powering the FM-1, a bolt instead. 7 wide; -1 (not read yet): nothing */
#define BATT_W (LARGE ? 10 : 7)                 /* (large type: half as big again, rows 3..25) */
static void draw_batt(int32_t x, int b)
{
    uint16_t c = b >= 0 && b <= 1 ? K_REC : K_DIM;
    if (LARGE) {                                     /* the nub, the body 20 px, three bars 4 px; charging: the bolt */
        cv_round(x + 3, 3, 4, 3, 0, c);
        cv_round(x, 6, BATT_W, 20, 2, c);
        cv_round(x + 1, 7, BATT_W - 2, 18, 1, K_BG);
        if (b == 4) {
            cv_linef((float)x + 6.4f, 9.0f, (float)x + 2.6f, 16.5f, K_TEXT, 1.6f);
            cv_linef((float)x + 2.6f, 16.5f, (float)x + 6.4f, 13.5f, K_TEXT, 1.6f);
            cv_linef((float)x + 6.4f, 13.5f, (float)x + 2.3f, 23.0f, K_TEXT, 1.6f);
            return;
        }
        for (int i = 0; i < b && i < 3; i++)
            cv_rect(x + 2, 20 - i * 6, BATT_W - 4, 4, b <= 1 ? K_REC : K_TEXT);
        return;
    }
    cv_round(x + 2, 3, 3, 2, 0, c);              /* the nub; all of it rows 3..17, by the tempo's digits (6..16) */
    cv_round(x, 5, BATT_W, 13, 1, c);
    cv_round(x + 1, 6, BATT_W - 2, 11, 0, K_BG);
    if (b == 4) {
        cv_linef((float)x + 4.3f, 7.0f, (float)x + 1.7f, 12.0f, K_TEXT, 1.2f);   /* (about column x + 3, the middle) */
        cv_linef((float)x + 1.7f, 12.0f, (float)x + 4.3f, 10.0f, K_TEXT, 1.2f);
        cv_linef((float)x + 4.3f, 10.0f, (float)x + 1.5f, 16.0f, K_TEXT, 1.2f);
        return;
    }
    for (int i = 0; i < b && i < 3; i++)
        cv_rect(x + 2, 14 - i * 3, BATT_W - 4, 2, b <= 1 ? K_REC : K_TEXT);
}
#ifdef PLAT_HOST
static int msg_too_wide;                         /* hints and messages that did not fit (the host fails on them) */
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void hdr_cut_(const felucca_font_t *f, const char *s, int32_t room)   /* a message's part cut in the header */
{
    static char last[64];
    if (text_w(f, s) <= room || !strncmp(last, s, sizeof last - 1u))
        return;
    strncpy(last, s, sizeof last - 1u);
    printf("  FAIL message cut in the header: %s\n", s);
    msg_too_wide++;
}
#endif
static uint32_t home_secs(void)                      /* the playhead's place in seconds, at the tempo */
{
    uint32_t ticks = tape_now(), bpm10 = proj.tempo_x10 ? proj.tempo_x10 : 1200u;
    return ticks * 600u / (TAPE_TPS * 4u * bpm10);   /* (ticks / a beat's * 60 / bpm; 32 bits do: the tape's ticks
                                                      * times 600 stay well under 2^32) */
}
static void draw_header(void)
{
    char t[40];
    int mh = 0;
    int msg = plat_ms() < ui.msg_until, rec = recording(), ext = seq.ext, ask = ui.ask, cnt = seq.count_in;
    int pk = BT_PASSKEY();                     /* a pairing's code, waiting to be typed on the phone */
    uint32_t h = hash_u(2166136261u + (uint32_t)(pk + 1) + ((uint32_t)lst.bt << 24), ui.page | (uint32_t)msg << 8 | (uint32_t)ui.dirty << 9 | (uint32_t)rec << 11 |
                                         (uint32_t)ext << 12 | (uint32_t)ask << 14 | (uint32_t)proj.tempo_x10 << 16);
    h = hash_u(h, (uint32_t)(plat_battery() + 1));
    h = hash_u(h, (uint32_t)cnt | (uint32_t)playing() << 8 | (uint32_t)is_drum(sel_trk()) << 9 |
                      (uint32_t)page_trk(ui.page) << 10 | (uint32_t)trk_ink(page_trk(ui.page)) << 16);
    h = hash_u(h, (uint32_t)seq.rec_wait << 24);
    if (ui.page == P_ARRANGE)                        /* (HOME: the playhead's time) */
        h = hash_u(h, home_secs() | 0x71000000u);
    {                                                /* the CPU's load (every page), twice a second */
        static uint32_t cpu_t;
        if (plat_ms() - cpu_t >= 500u) {
            cpu_t = plat_ms();
            ui.cpu_shown = (uint8_t)(plat_cpu_pct() > 100u ? 100u : plat_cpu_pct());
        }
        h = hash_u(h, ui.cpu_shown + 1000u);
    }
    if (msg)
        h = hash_u(h, ui.msg_until ^ (uint32_t)ui.msg_no << 31);
    if (ask)
        h = hash_s(h, ui.ask_q);
    meters_take();
    if (snd_page(ui.page))
        mh = hdr_meter(page_trk(ui.page));
    h = hash_u(h, (uint32_t)mh);
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, K_BG);
    if (pk >= 0) {                                   /* (first: a pairing waits only so long) */
        int32_t x;
        alert_box(AL_INFO);
        x = cv_text(AL_X, 4, &FONT_B, "PIN", K_TEXT);
        for (int i = 5, v = pk; i >= 0; i--, v /= 10)
            t[i] = (char)('0' + v % 10);
        t[6] = 0;
        cv_text(x + 8, 4, &FONT_B, t, K_TEXT);
    } else if (ask) {
        alert_box(AL_ASK);
        if (text_w(&FONT_B, ui.ask_q) <= 206)
            cv_text(AL_X, 4, &FONT_B, ui.ask_q, K_TEXT);
        else if (text_w(&FONT_S, ui.ask_q) <= 208)
            cv_text(AL_X, 5, &FONT_S, ui.ask_q, K_TEXT);
        else
            text_fit(AL_X, 5, &FONT_XS, ui.ask_q, 232 - AL_X, K_TEXT);
    } else if (cnt && playing()) {
        int32_t x = cv_text(8, 4, &FONT_B, "Count-in", K_TEXT);
        num_s((uint32_t)cnt, t);
        cv_text(x + 8, 4, &FONT_B, t, K_REC);
        cv_round(222, 8, 9, 9, 4, K_REC);
    } else if (msg) {
        int no = ui.msg_no;
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
#define hdr_cut(f, s, room) hdr_cut_(f, s, room)
#else
#define hdr_cut(f, s, room) ((void)0)
#endif
        int32_t x;
        alert_box(no ? AL_NO : ui.msg_kind);
        {   /* (large type: a long first part a size down, the second after it as room allows) */
            const felucca_font_t *mf = LARGE && text_w(&FONT_B, ui.msg[0]) > 140 ? &LFONT_B : &FONT_B;
            x = cv_text(AL_X, LARGE ? cap_y(0, HDR_H, mf) : 4, mf, ui.msg[0], K_TEXT);
        }
        {   /* the second part smaller when it does not fit (cut only past the smallest) */
            int32_t room = 232 - (x + 8);
            const felucca_font_t *f = text_w(&FONT_B, ui.msg[1]) <= room ? &FONT_B
                                    : text_w(&FONT_S, ui.msg[1]) <= room ? &FONT_S
                                    : !LARGE || text_w(&FONT_XS, ui.msg[1]) <= room ? &FONT_XS
                                    : text_w(&LFONT_S, ui.msg[1]) <= room ? &LFONT_S : &LFONT_XS;   /* (large: 15, 12) */
            if (LARGE && f == &LFONT_XS && text_w(f, ui.msg[1]) > room) {   /* (two lines of 12 px in the 30) */
                char l1[48];
                uint32_t n = 0, cut = 0;
                for (; ui.msg[1][n] && n < sizeof l1 - 1u; n++) {
                    l1[n] = ui.msg[1][n];
                    l1[n + 1] = 0;
                    if (l1[n] == ' ' && text_w(f, l1) <= room)
                        cut = n;
                }
                if (cut) {
                    l1[cut] = 0;
                    cv_text(x + 8, 2, f, l1, K_DIM);
                    hdr_cut(f, ui.msg[1] + cut + 1, room);
                    text_fit(x + 8, 14, f, ui.msg[1] + cut + 1, room, K_DIM);
                } else {
                    hdr_cut(f, ui.msg[1], room);
                    text_fit(x + 8, cap_y(0, HDR_H, f), f, ui.msg[1], room, K_DIM);
                }
            } else {
                if (LARGE)                           /* (the normal header's check: ui.c say_as) */
                    hdr_cut(f, ui.msg[1], room);
                text_fit(x + 8, LARGE ? cap_y(0, HDR_H, f) : f == &FONT_XS ? 6 : 4, f, ui.msg[1], room, K_DIM);
            }
        }
    } else if (seq.rec_wait && playing()) {      /* recording on the first note: waiting for it */
        cv_text(8, 4, &FONT_B, "Play a note", K_TEXT);
        cv_round(222, 8, 9, 9, 4, K_REC);
    } else {                                     /* the menu's button and the page's name first, then the track
                                                  * (its meter, its pill); at the right the battery, the tempo, REC
                                                  * and the CPU's load. Tape (HOME): no button, no name */
        int32_t r = 232, x = 8, py = LARGE ? 3 : 4, ph = LARGE ? 24 : 17;   /* (large type: taller pills, 30 px) */
        int home = ui.page == P_ARRANGE && !(lst.open && lst.bt);
        const char *bn = BTN_LABEL[PAGE_BTN[page_group(ui.page)].btn];
        const char *pn = lst.open && lst.bt ? (lst.bt == 1 ? "Audio devices" : "MIDI devices") : page_name_of(ui.page, sel_trk());
        int32_t w = text_w(&FONT_XS, bn) + 6 + (LARGE ? 4 : 0);
        int st = snd_page(ui.page) && !knob_foot(), pt = page_trk(ui.page);
                                                     /* (EDIT's pages: the track by ALGORITHM, in the footer) */
        const char *tn = TRACK_NAME[pt];
        int32_t tw = st ? 9 + text_w(&FONT_XS, tn) + 10 + 6 : 0;   /* (the meter, the track's pill, the gap) */
        if (st && !home) {                       /* the track at the far right: its meter's well and level, its pill */
            int32_t pw = tw - 9 - 6;
            r -= pw;
            cv_round(r, py, pw, ph, ph / 2, trk_ink(pt));
            cv_text(r + 5, cap_y(py, ph, &FONT_XS) - 1, &FONT_XS, tn, K_BG);
            r -= 9;
            cv_round(r, py, 5, ph, 2, K_PANEL);
            if (mh)
                cv_round(r, py + ph - mh * ph / HM_H, 5, mh * ph / HM_H, 2, trk_ink(pt));
            r -= 6;
            tw = 0;                              /* (its room taken at the right) */
        }
        if (plat_battery() >= 0) {               /* the battery at the right, by the tempo */
            r -= BATT_W;
            draw_batt(r, plat_battery());
            r -= 5;
        }
        if (home) {                              /* the tempo: HOME's alone (GLO > Tempo sets it) */
            if (ext)
                s_cat(t, "ext");
            else
                tempo_text(t);
            r -= text_w(&FONT_S, t);
            cv_text(r, LARGE ? cap_y(0, HDR_H, &FONT_S) : 4, &FONT_S, t, K_TEXT);
            r -= 6;
        }
        if (rec) {
            r -= 10;
            cv_round(r, HDR_H / 2 - 4, 9, 9, 4, K_REC);
            r -= 6;
        }
        if (!home) {
            const felucca_font_t *nf = &FONT_B;
            if (!LARGE || w + 6 + text_w(&LFONT_B, pn) <= r - 8 - x - tw) {   /* (large type: the pill gives way) */
                cv_round(x, py, w, ph, 3, K_DIM);
                cv_round(x + 1, py + 1, w - 2, ph - 2, 2, K_BG);
                cv_text(x + (LARGE ? 5 : 3), cap_y(py, ph, &FONT_XS) - 1, &FONT_XS, bn, K_DIM);
                x += w + 6;
            }
            {                                    /* the menu's pages: a dot each, this one lit, by its button */
                int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page);
                if (n > 1 && !(lst.open && lst.bt) && !knob_foot()) {   /* (EDIT, FX, ENV, LFO, ARP: by SELECT, below) */
                    for (int i = 0; i < n; i++)
                        cv_round(x + i * 9, py + ph / 2 - 3, 6, 6, 3, i == d ? K_TEXT : K_LINE);
                    x += n * 9 - 3 + 8;
                }
            }
            {
                int32_t room = r - 8 - x - tw;
                if (LARGE && text_w(nf, pn) > room)
                    nf = &LFONT_B;
                if (text_w(nf, pn) > room) {         /* (still too long: as far as it goes) */
                    x = text_fit(x, LARGE ? cap_y(0, HDR_H, nf) : 4, nf, pn, room, K_TEXT);
                } else {
                    x = cv_text(x, LARGE ? cap_y(0, HDR_H, nf) : 4, nf, pn, K_TEXT);   /* (pn: page_name_of) */
                }
            }
        }
        s_cat(num_s(ui.cpu_shown, s_cat(t, "CPU ")), "%");   /* the CPU's load (HOME's alone) */
        if (home && r - text_w(&FONT_S, t) >= x + 6) {
            r -= text_w(&FONT_S, t);
            cv_text(r, LARGE ? cap_y(0, HDR_H, &FONT_S) : 4, &FONT_S, t, K_DIM);
        }
        if (home) {                                  /* HOME: the playhead's time, m:ss, at the tempo (a beat is four
                                                      * sixteenths), at the far left */
            uint32_t sec = home_secs(), m = sec / 60u, sc = sec % 60u;
            char *e = num_s(m, t);
            *e++ = ':';
            *e++ = (char)('0' + sc / 10u);
            *e++ = (char)('0' + sc % 10u);
            *e = 0;
            cv_text(8, LARGE ? cap_y(0, HDR_H, &FONT_S) : 4, &FONT_S, t, K_TEXT);
        }
    }
    cv_blit(0, 0);
}

/* ----------------------------------------------------------- knobs --- */
typedef struct {
    const char *name;
    char val[24];
    int32_t num, max;
    int32_t live;                                    /* (max > 0) a lock or a motion's value now, as num; -1 none: a dot */
    uint8_t pic;                                     /* KP_*: a picture instead of the value and its bar (knob_pic) */
} knob_t;
enum { KP_NONE, KP_ZOOM, KP_PAN, KP_VOL, KP_SWITCH, KP_DICE, KP_VBAR, KP_VBAR_PUMP };   /* (KP_VBAR: a level as an
                                                      * upright bar, Master out's; _PUMP: its duck now too) */   /* (KP_DICE: RANDOM, a die) */   /* the tape's zoom: a magnifier; pan: waves left and right; a
                                                      * level: a speaker; on / off: a switch */
static void kv(knob_t *k, const char *name, const char *val, int32_t num, int32_t max)
{
    uint32_t i;
    k->name = name;
    for (i = 0; i < sizeof k->val - 1u && val[i]; i++)
        k->val[i] = val[i];
    k->val[i] = 0;
    k->num = num;
    k->max = max;
}
static void kn(knob_t *k, const char *name, int32_t v, int32_t max)
{
    k->name = name;
    num_i(v, k->val);
    k->num = v;
    k->max = max;
}
/* the master color's knob m (amount, tone, mix): printed as a voice's character stage of the same type prints it
 * (tp_text_par: the tape's tone and the sampler's rate and filter in Hz, the rest in %) */
static void kmc(knob_t *k, int m)
{
    static const uint8_t CT_OF[NMC] = {CT_OFF, CT_TAPE, CT_SAMPLER};
    uint8_t par[NTP] = {0};             /* (tp_text_par reads TP_ENGINE, past the sound's part) */
    char num[12], unit[6], val[24], *e;
    int p = TP_CAMT + (m - MS_CAMT), v = proj.master[m];
    par[TP_CTYPE] = CT_OF[proj.master[MS_CTYPE] % NMC];
    tp_text_par(p, v, par, num, unit);
    if (p == TP_CTONE && par[TP_CTYPE] == CT_OFF)      /* (off: the tone a plain number) */
        num_i(v, num), unit[0] = 0;
    e = s_cat(val, num);
    if (unit[0])
        s_cat(unit[0] != '%' ? s_cat(e, " ") : e, unit);
    kv(k, MS_NAME[m], val, v, 127);
}
/* the master's pump: its depth (0 .. 24 dB), its source, its release */
static void pump_text(int v, char *t)
{
    int d = (v * 240 + 63) / 127;
    char *e = num_i(d / 10, t);
    *e++ = '.';
    e = num_i(d % 10, e);
    s_cat(e, " dB");
}
static const char *pump_by_text(int v, char *t)
{
    if (v == PB_KICK)
        return "kick";
    if (v == PB_METRO)
        return "metronome";
    num_i(v - PB_T1 + 1, s_cat(t, "T"));
    return t;
}
static int name_eq_n(const char *a, const char *b)   /* two preset names (NAME_LEN at most, maybe unterminated) */
{
    for (int i = 0; i < NAME_LEN; i++) {
        if (a[i] != b[i])
            return 0;
        if (!a[i])
            return 1;
    }
    return 1;
}
static void kname(knob_t *k, const char *name, const char *const *names, int v, int n)
{
    kv(k, name, names[clampi(v, 0, n - 1)], v, names == ONOFF ? 0 : n - 1);   /* (a list: a bar of how far along) */
    if (names == ONOFF)                              /* on / off: a switch (knob_pic) */
        k->pic = KP_SWITCH;
}
static const char *short_name(const char *n)        /* a knob name short enough for the strip */
{
    return s_eq(n, "frequency") ? "freq" : s_eq(n, "modulation") ? "mod" : s_eq(n, "feedback") ? "fdbk"
           : s_eq(n, "envelope") ? "env" : s_eq(n, "keytrack") ? "keytrk" : n;
}
/* a track parameter's knob: its name and value as synth.c prints them (the value v, or the track's) */
static void ktp_val(knob_t *k, int trk, int p, int v)
{
    const uint8_t *par = proj.trk[trk].par;
    const tp_info_t *in = tp_info_par(p, par);
    char num[12], unit[6], val[24], *e;
    if (!in->name || !in->name[0] || s_eq(in->name, "-"))
        return;
    tp_text_par(p, v, par, num, unit);
    e = s_cat(val, num);
    if (unit[0]) {
        if (unit[0] != '%')
            e = s_cat(e, " ");
        s_cat(e, unit);
    }
    kv(k, short_name(in->name), val, v - in->lo,
       in->kind == PK_SWITCH || in->kind == PK_SAMPLE ? 0 : in->hi - in->lo);   /* (a list too: a bar of how far
                                                      * along, the character's type, a filter's) */
    if (in->kind == PK_SWITCH)                       /* (the pictures: knob_pic) */
        k->pic = KP_SWITCH;
    else if (in->kind == PK_BIP && s_eq(in->name, "pan"))
        k->pic = KP_PAN;
    else if (in->kind == PK_FADER || (s_eq(in->name, "volume") && (in->kind == PK_DB || in->kind == PK_PCT)))
        k->pic = KP_VOL;
}
static void ktp(knob_t *k, int trk, int p)
{
    if (p >= 0 && p < NTP) {
        int lv = engine_live(trk, p);
        ktp_val(k, trk, p, proj.trk[trk].par[p]);
        if (lv >= 0 && k->max > 0) {             /* the base shown, the locked value now a dot on its bar */
            const tp_info_t *in = tp_info_par(p, proj.trk[trk].par);
            lv -= in->lo;
            k->live = lv < 0 ? 0 : lv > k->max ? k->max : lv;
        }
    }
}
/* ---- a kit's hits: each sound on a step its own chance and tricks (pattern.h LANE_HIT0 lanes into pats.hit) ---- */
static void hit_of_step(const step_t *st, hit_t *h)
{
    h->cond = st->cond;
    h->comp = st->comp;
    h->cval = st->cval;
    h->comp2 = st->comp2;
    h->cval2 = st->cval2;
}
/* sound snd (0..)'s settings on step s of pattern pt, as it plays: its own, or the step's */
static void hit_get(int trk, int pt, int s, int snd, hit_t *h)
{
    const hit_t *o = step_hit(&pats, trk, pt, s, snd);
    if (o)
        *h = *o;
    else
        hit_of_step(&pats.pat[trk][pt].st[s], h);
}
static int hit_same(const hit_t *a, const hit_t *b)
{
    return a->cond == b->cond && a->comp == b->comp && a->cval == b->cval && a->comp2 == b->comp2 && a->cval2 == b->cval2;
}
/* the entries no lane points at (the undo's pattern's lanes count: undoing brings them back) are free again */
static void hits_gc(void)
{
    uint64_t used = 0;
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && lane_is_hit(pats.lane[k].param))
            for (int i = 0; i < NSTEP; i++)
                if (pats.lane[k].val[i] < NHIT)
                    used |= 1ull << pats.lane[k].val[i];
    if (undo.valid && undo.kind == U_PAT && undo.nl != 0xFFu)
        for (int k = 0; k < undo.nl && k < UNDO_LANES; k++)
            if (lane_is_hit(undo.u.p.lane[k].param))
                for (int i = 0; i < NSTEP; i++)
                    if (undo.u.p.lane[k].val[i] < NHIT)
                        used |= 1ull << undo.u.p.lane[k].val[i];
    for (int k = 0; k < NHIT; k++)
        if (!(used >> k & 1u))
            memset(&pats.hit[k], 0, sizeof pats.hit[k]);
}
/* the entry of these settings (an entry once pointed at never changes: the interrupt may be reading it), -1 none left */
static int hit_intern(const hit_t *h)
{
    int k, f = -1;
    for (k = 0; k < NHIT; k++) {
        if (hit_same(&pats.hit[k], h))
            return k;
        if (f < 0 && hit_plain(&pats.hit[k]))
            f = k;
    }
    if (f < 0) {
        hits_gc();
        for (k = 0; k < NHIT && f < 0; k++)
            if (hit_plain(&pats.hit[k]))
                f = k;
    }
    if (f >= 0)
        pats.hit[f] = *h;
    return f;
}
static void lane_drop_empty(int ln)              /* a lane with no step left on it goes (the lanes are few) */
{
    for (int i = 0; i < NSTEP; i++)
        if (pats.lane[ln].val[i] != LOCK_NONE)
            return;
    lane_clear(pats.lane, ln);
}
enum { HIT_OK, HIT_NO_LANE, HIT_NO_ROOM };
/* sound snd (0..) on step s of pattern pt gets these settings (plain: none of its own). The step's own settings,
 * while it still has any, go to each of its sounds first (as their own), so the others keep playing as they did */
static int hit_put(int trk, int pt, int s, int snd, const hit_t *h)
{
    step_t *st = &pats.pat[trk][pt].st[s];
    hit_t sh;
    int ln, k;
    hit_of_step(st, &sh);
    if (!hit_plain(&sh)) {
        uint32_t m = kit_mask(st);
        if ((k = hit_intern(&sh)) < 0)
            return HIT_NO_ROOM;
        for (; m; m &= m - 1u)
            if (!step_hit(&pats, trk, pt, s, __builtin_ctz(m))) {
                if ((ln = lane_alloc(pats.lane, trk, pt, (int)(LANE_HIT0 + (unsigned)__builtin_ctz(m)))) < 0)
                    return HIT_NO_LANE;
                pats.lane[ln].val[s] = (uint8_t)k;
            }
        st->comp = st->comp2 = SC_NONE;           /* (every sound has it now: the step's own goes) */
        st->cval = st->cval2 = 0;
        st->cond = 0;
    }
    ln = lane_find(pats.lane, trk, pt, (int)(LANE_HIT0 + (unsigned)snd));
    if (hit_plain(h)) {
        if (ln >= 0) {
            pats.lane[ln].val[s] = LOCK_NONE;
            lane_drop_empty(ln);
        }
        return HIT_OK;
    }
    if ((k = hit_intern(h)) < 0)
        return HIT_NO_ROOM;
    if (ln < 0 && (ln = lane_alloc(pats.lane, trk, pt, (int)(LANE_HIT0 + (unsigned)snd))) < 0)
        return HIT_NO_LANE;
    pats.lane[ln].val[s] = (uint8_t)k;
    return HIT_OK;
}

/* an FX track's TP_ENGINE byte: the pick (fx.h), and how the screen names it: "chorus", or "reverb hall" */
static int fx_pick_of(int trk) { return proj.trk[trk].par[TP_ENGINE] % NFXPICK; }
static const char *fx_label(int pick)
{
    static char t[24];
    if (fx_pick_type(pick) != FXT_REVERB)
        return fx_pick_name(pick);
    s_cat(s_cat(s_cat(t, FXT_NAME[FXT_REVERB]), " "), fx_pick_name(pick));
    return t;
}
/* the effects a slot offers: FX II the reverbs alone (FX I every effect it can do) */
static int fx_pick_ok(int trk, int t)
{
    return engine_fx_has(trk - AUX_FX1, t) && (trk != AUX_FX2 || fx_pick_type(t) == FXT_REVERB);
}
static void fx_pick_pos(int trk, int *at, int *n)   /* the slot's effect: its place among those offered, how many */
{
    int cur = proj.trk[trk].par[TP_ENGINE] % NFXPICK;
    *at = 0, *n = 0;
    for (int t = 0; t < NFXPICK; t++)
        if (fx_pick_ok(trk, t)) {
            if (t == cur)
                *at = *n;
            (*n)++;
        }
}
static void aux_engine_knobs(knob_t *k, int trk)
{
    const uint8_t *par = proj.trk[trk].par;
    int pick = par[TP_ENGINE] % NFXPICK;             /* (the FX tracks: the effect's four) */
    for (int i = 0; i < 4; i++)
        kn(&k[i], short_name(fx_knob_name(pick, i)), par[TP_E1 + i] * 100 / 128, 99);
}
static void page_knobs(knob_t *k)
{
    int trk = sel_trk(), p = ui.page;
    memset(k, 0, 4 * sizeof k[0]);
    for (int i = 0; i < 4; i++)
        k[i].live = -1;
    switch (p) {
    case P_ARRANGE: {                                /* the tape: its track's quantise (the bar in the track's ink), the
                                                      * loop (the head: SELECT, the zoom: PRESETS, in the foot) */
        static char qt[8];
        const tape_t *T = &pats.tape;
        int q = tape_quant(tape_trk());
        s_cat(num_i(q, qt), "%");
        kv(&k[0], "QUANT", qt, q, 100);
        kn(&k[1], "IN", T->loop_in + 1, TAPE_BARS);
        kn(&k[2], "OUT", T->loop_out, TAPE_BARS);
        break;
    }
    case P_ENGINE:
        if (is_aux(trk))
            aux_engine_knobs(k, trk);
        else
            for (int i = 0; i < 4; i++)
                ktp(&k[i], trk, tp_page_param(p, i, trk));
        break;
    case P_FX1: case P_FX2: {                        /* an effect: its four knobs (the type: PRESETS, SEL) */
        int ft = P_FX1 == p ? AUX_FX1 : AUX_FX2, pick = fx_pick_of(ft);
        for (int i = 0; i < 4; i++)
            kn(&k[i], short_name(fx_knob_name(pick, i)), proj.trk[ft].par[TP_E1 + i] * 100 / 128, 99);
        break;
    }
    case P_CHARACTER: {                              /* the instrument's character stage */
        int it = inst_trk();
        for (int i = 0; i < 4; i++)
            ktp(&k[i], it, tp_page_param(p, i, it));
        break;
    }
    case P_SENDS: {                                  /* the instrument's sends (a kit's: the key's), pan and level */
        int it = inst_trk();
        ktp(&k[0], it, is_drum(it) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_SEND1) : TP_SEND1);
        ktp(&k[1], it, is_drum(it) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_SEND2) : TP_SEND2);
        ktp(&k[2], it, TP_PAN);
        ktp(&k[3], it, TP_LEVEL);
        k[0].name = "fx I";
        k[1].name = "fx II";
        break;
    }
    case P_PLAY:
        if (is_fx(trk)) {
            const uint8_t *par = proj.trk[trk].par;
            kn(&k[0], "HP", par[TP_FENV], 127);
            kn(&k[1], "LP", par[TP_CUT], 127);
            if (fx_pick_type(fx_pick_of(trk)) == FXT_DELAY)
                kn(&k[3], "WIDTH", par[TP_FX_WIDTH], 127);
        } else if (!is_aux(trk))
            for (int i = 0; i < 4; i++)
                ktp(&k[i], trk, tp_page_param(p, i, trk));
        break;
    case P_MIX:
        if (is_fx(trk)) {
            ktp(&k[3], trk, TP_LEVEL);
        }
        else if (!is_aux(trk)) {                     /* (the conductor and the throws: no sound, no knobs; a kit's
                                                      * sends are its keys': FX, Sends) */
            if (!is_drum(trk)) {
                ktp(&k[0], trk, TP_SEND1);
                ktp(&k[1], trk, TP_SEND2);
            }
            ktp(&k[2], trk, TP_PAN);
            ktp(&k[3], trk, TP_LEVEL);
            k[0].name = "FX I";
            k[1].name = "FX II";
        }
        break;
    case P_MASTER: case P_MASTER2: case P_MASTER3:
        for (int i = 0; i < 4; i++) {
            int m = mst_base(p) + i + (p == P_MASTER3 && two_row[2] ? 4 : 0);   /* (Master out: its two rows) */
            if (m == MS_RSV3)
                continue;                            /* (EQ: three knobs) */
            if (m == MS_PUMP_BY) {
                static char by[8];
                kv(&k[i], MS_NAME[m], proj.master[m] == PB_METRO ? "metro" : pump_by_text(proj.master[m], by),
                   proj.master[m], 0);                  /* ("metronome": too wide for a knob) */
            } else if (m == MS_PUMP_REL) {
                char t[12];
                s_cat(num_i((int32_t)(master_pump_ms(proj.master[m]) + 0.5f), t), " ms");
                kv(&k[i], MS_NAME[m], t, proj.master[m], 127);
            } else if (m == MS_PUMP_ACC)
                kname(&k[i], MS_NAME[m], ONOFF, proj.master[m] != 0, 2);
            else if (m == MS_LEVEL) {
                kn(&k[i], "master  level", proj.master[m], 127);   /* (two spaces: the small face's one is narrow) */
                k[i].pic = KP_VOL;
            } else if (m == MS_CTYPE)
                kname(&k[i], MS_NAME[m], MC_NAME, proj.master[m] % NMC, NMC);
            else if (m >= MS_CAMT && m <= MS_CMIX)
                kmc(&k[i], m);
            else if (m == MS_PUMP) {
                char t[12];
                pump_text(proj.master[m], t);
                kv(&k[i], MS_NAME[m], t, proj.master[m], 127);
                if (p == P_MASTER3)
                    k[i].pic = KP_VBAR_PUMP;            /* (Master out: upright bars, the pump's duck in its own) */
            } else {
                kn(&k[i], MS_NAME[m], proj.master[m], 127);
                if (p == P_MASTER3)
                    k[i].pic = KP_VBAR;
            }
        }
        break;
    case P_GLFO: {                                   /* the shared LFO (synth.h GS_*, GD_*): the conductor's slots */
        const uint8_t *g = proj.trk[AUX_BRAIN].par;
        static char rt[12];
        glfo_rate_text(g[TP_LSPEED], rt);
        kname(&k[0], "SHAPE", GLFO_SHAPE, g[TP_LTYPE] % (NGS + 1), NGS + 1);
        kv(&k[1], "RATE", rt, g[TP_LSPEED], 127);
        kn(&k[2], "AMOUNT", (int)g[TP_LAMT] - 64, 0);
        kname(&k[3], "DEST", GLFO_DEST, g[TP_LDEST] % NGD, NGD);
        break;
    }
    case P_TUNE: {                                   /* the tuning: a note name, its cents (every octave's), on or off */
        static char ct[8];
        int c = proj.tune[ui.tune_k % 12];
        num_i(c, c > 0 ? s_cat(ct, "+") : (ct[0] = 0, ct));
        s_cat(ct + s_len(ct), " ct");
        kname(&k[0], "NOTE", NOTE_NAME, ui.tune_k % 12, 12);
        kv(&k[1], "CENTS", ct, c + TUNE_CENTS, 2 * TUNE_CENTS);
        kname(&k[3], "TUNING", ONOFF, proj.tune_on != 0, 2);
        break;
    }
    case P_SETUP:
        kname(&k[0], "LIGHTS", LIGHTS_NAME, proj.lights, 3);
        kname(&k[1], "CLOCK", CLOCK_NAME, CLOCK_POS[proj.clock % SEQ_NCLK], SEQ_NCLK);
        kname(&k[2], "NOTES", ONOFF, proj.send_notes != 0, 2);
        kv(&k[3], "THEME", THEME_OF_PROJ()->name, 0, 0);
        break;
    case P_STATUS:
        kv(&k[0], "CORES", proj.one_core ? "one" : "two", 0, 0);
        break;
    case P_CHORDS: {                                 /* ARP's Chords: KEY, MODE, CHORD (those in the key), on/off */
        static char ct[12];
        s_cat(s_cat(ct, CTYPE_NAME[ch_type(trk)]), ch_degrees(ch_key(trk), ch_mode(trk), ch_type(trk)) ? "" : " -");
        kname(&k[0], "KEY", NOTE_NAME, ch_key(trk), 12);
        kname(&k[1], "MODE", CMODE_NAME, ch_mode(trk), NCMODE);
        kv(&k[2], "CHORD", ct, ch_type(trk), NCTYPE - 1);
        kname(&k[3], "CHORDS", ONOFF, ch_on(trk), 2);
        break;
    }
    case P_METRO: {                                  /* Tempo (P_METRO): the BPM (whole; MIDI clock in: it follows that),
                                                      * the metronome's sound, when it clicks, the count-in */
        static const char *const CIN[2] = {"1 bar", "2 bars"};
        static const char *const WHEN[3] = {"off", "recording", "always"};
        static char bt[12];
        if (seq.ext)
            s_cat(bt, "ext");
        else
            tempo_text(bt);
        kv(&k[0], "BPM", bt, (int32_t)proj.tempo_x10 / 10 - 40, 180);
        kname(&k[1], "SOUND", METRO_SOUND, metro_sound(), NMETRO_SOUND);
        kname(&k[2], "CLICK", WHEN, proj.metronome % 3u, 3);
        kname(&k[3], "COUNT", CIN, proj.rsv[0] == 2, 2);
        break;
    }
    case P_TEMPO: {                                  /* Pitch Bend (P_TEMPO): OCT+ / OCT- held bend the keys' track this
                                                      * far, this fast */
        static char dep[12], spd[12];
        s_cat(num_i(bend_depth(), dep), " ct");
        if (BEND_MS[bend_speed()])
            s_cat(num_i(BEND_MS[bend_speed()], spd), " ms");
        else
            s_cat(spd, "at once");
        kv(&k[0], "DEPTH", dep, bend_depth(), BEND_MAX);
        kv(&k[1], "SPEED", spd, bend_speed(), NBEND_MS - 1);
        break;
    }
    case P_SAVE: {                                   /* the songs: what SEL does, the song it does it to */
        static char st[24];
        kname(&k[0], "DO", SONG_ACT, ui.song_act % NSONG_ACT, NSONG_ACT);
        if (song_act_slot()) {
            num_s((uint32_t)(ui.song_slot % NPROJ) + 1u, s_cat(st, "Song "));
            kv(&k[1], "SONG", st, ui.song_slot % NPROJ, NPROJ - 1);
        }
        break;
    }
    case P_SOUND: {                                  /* the engine, the preset, scramble */
        static char pn[NAME_LEN + 1];
        int i;
        if (is_aux(trk))
            break;
        kv(&k[0], "ENGINE", EG_NAME[proj.trk[trk].par[TP_ENGINE] % NENGINE], proj.trk[trk].par[TP_ENGINE] % NENGINE,
           NENGINE - 1);
        for (i = 0; i < NAME_LEN && proj.trk[trk].name[i]; i++)
            pn[i] = proj.trk[trk].name[i];
        pn[i] = 0;
        if (!is_drum(trk) && proj.trk[trk].par[TP_ENGINE] % NENGINE != EG_MIDI) {   /* (a kit, MIDI: no presets) */
            int at = 0, n = 0, eg = proj.trk[trk].par[TP_ENGINE] % NENGINE;
            for (int j = 0; j < NPRESETS; j++)       /* (a bar: how far along the engine's presets) */
                if (PRESETS[j].par[TP_ENGINE] == eg) {
                    if (name_eq_n(PRESETS[j].name, proj.trk[trk].name))
                        at = n;
                    n++;
                }
            kv(&k[1], "PRESET", i ? pn : "-", at, n > 1 ? n - 1 : 0);
        }
        kv(&k[3], "RANDOM", "turn", 0, 0);
        k[3].pic = KP_DICE;                          /* (a die, not "turn": knob_pic) */
        break;
    }
    default:                                         /* the sound pages: every knob through tp_info_par */
        if (!is_aux(trk))
            for (int i = 0; i < 4; i++)
                ktp(&k[i], trk, tp_page_param(p, i, trk));
        break;
    }
}
/* a knob in large type (72 px): its name in lower case at 18 px (two words too wide: a line each at 15; one word too
 * wide: 15), its value at 31 (a number with a unit: the unit at 15 after it; a word too wide: 23, then two lines, then
 * 18), the bar at the foot */
#define KL_LW 55                                     /* large type: a knob's label (with 2 px to spare), its value */
#define KL_VW 50                                     /* (no separators: the knobs 58 px apart, the gaps between them) */
/* ---- the knobs' pictures (knob_t pic): drawn in the value's and the bar's room, centred on (cx, cy), s the scale
 * (1: the knob row's 60 px boxes, large type larger). The ink is the bar's: the track's colour, white while turned */
static uint16_t c565_mix(uint16_t a, uint16_t b, uint32_t t)   /* b over a at t/256 */
{
    uint32_t r = ((a >> 11) * (256u - t) + (b >> 11) * t) >> 8;
    uint32_t g = ((a >> 5 & 63u) * (256u - t) + (b >> 5 & 63u) * t) >> 8;
    uint32_t bl = ((a & 31u) * (256u - t) + (b & 31u) * t) >> 8;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
static float kp_sin(float x)                         /* sin, x in [-2 pi, 2 pi] (a parabola, refined: within 0.001) */
{
    const float PI = 3.14159265f;
    float y;
    while (x > PI)
        x -= 2.0f * PI;
    while (x < -PI)
        x += 2.0f * PI;
    y = 1.27323954f * x - 0.40528473f * x * f_abs(x);
    return 0.225f * (y * f_abs(y) - y) + y;
}
static float kp_cos(float x) { return kp_sin(x + 1.57079633f); }
static void kp_arc(float cx, float cy, float r, float a0, float a1, uint16_t c, float w)   /* round ends */
{
    int n = 3 + (int)((a1 - a0) * r * 0.35f);
    float px = cx + r * kp_cos(a0), py = cy + r * kp_sin(a0);
    cv_dotf(px, py, w * 0.5f - 0.3f, c);
    for (int i = 1; i <= n; i++) {
        float a = a0 + (a1 - a0) * (float)i / (float)n, x = cx + r * kp_cos(a), y = cy + r * kp_sin(a);
        cv_linef(px, py, x, y, c, w);
        px = x, py = y;
    }
    cv_dotf(px, py, w * 0.5f - 0.3f, c);
}
static void kp_ring(float cx, float cy, float r, uint16_t c, float w) { kp_arc(cx, cy, r, 0.0f, 6.2832f, c, w); }
/* the magnifier: lv 0 (64 bars) small .. 4 (4 bars) large, the whole of it (glass and handle) centred; in the glass the
 * bars it looks at, many and thin far, few and wide close */
static void kp_zoom(float mx, float my, float s, int lv, uint16_t ink)
{
    float t = (float)lv / 4.0f, r = (5.0f + t * 8.0f) * s, hl = (4.0f + t * 6.0f) * s, th = (2.0f + t * 1.6f) * s;
    float k = 0.7071f, ext = k * r + hl + th * 0.5f, lt = r + th * 0.5f, dn = ext > lt ? ext : lt;
    float cx = mx - (ext - lt) * 0.5f, cy = my - (dn - lt) * 0.5f;
    int n = 2 + (int)((float)(4 - lv) * 1.2f + 0.5f);
    float bw = 2.0f * r / (float)n;
    cv_linef(cx + k * r, cy + k * r, cx + k * r + hl, cy + k * r + hl, ink, th + 1.4f * s);
    cv_dotf(cx + k * r + hl, cy + k * r + hl, (th + 1.4f * s) * 0.5f, ink);
    cv_dotf(cx, cy, r, c565_mix(K_PANEL, ink, 56));
    for (int i = 0; i < n; i++) {                    /* (each bar inside the glass: cut at the circle) */
        float x = cx - r + ((float)i + 0.5f) * bw, dx = x - cx, ch2 = r * r - dx * dx, ch, yb, yt;
        if (ch2 < 4.0f)
            continue;
        ch = f_sqrt1(ch2) - 1.5f * s;
        yb = cy + (0.55f * r < ch ? 0.55f * r : ch);
        yt = yb - (0.35f + 0.5f * (float)((i * 37) % 5) / 4.0f) * r;
        if (yt < cy - ch)
            yt = cy - ch;
        if (yb - yt > 0.5f)
            cv_linef(x, yt, x, yb, i & 1 ? c565_mix(K_PANEL, ink, 170) : ink, bw - 1.2f > 0.8f ? bw - 1.2f : 0.8f);
    }
    kp_ring(cx, cy, r, ink, th);
    kp_arc(cx, cy, r * 0.62f, 3.39f, 4.46f, c565_mix(ink, 0xFFFF, 200), th * 0.6f > 1.0f ? th * 0.6f : 1.0f);
}
/* pan: a dot, three waves either way; the side it leans to stronger and wider, the other's waves fading from the
 * outside in (gone at the end) */
static void kp_pan(float cx, float cy, float s, int32_t num, int32_t max, uint16_t ink)
{
    float p = max > 0 ? (float)(2 * num - max) / (float)max : 0.0f;   /* -1 left .. 1 right */
    for (int side = -1; side <= 1; side += 2) {
        float w = side < 0 ? (p < 0.0f ? -p : 0.0f) : (p > 0.0f ? p : 0.0f);
        float o = side < 0 ? (p > 0.0f ? p : 0.0f) : (p < 0.0f ? -p : 0.0f), level = 1.0f - o;
        for (int i = 0; i < 3; i++) {
            float vis = level * 3.0f - (float)i, a, r = (6.0f + (float)i * 5.0f + w * 2.5f) * s, sp = 0.55f + 0.08f * (float)i;
            if (vis <= 0.0f)
                continue;
            a = (vis < 1.0f ? vis : 1.0f) * (0.45f + 0.55f * (1.0f - (float)i * 0.22f));
            if (side < 0)
                kp_arc(cx, cy, r, 3.14159f - sp, 3.14159f + sp, c565_mix(K_PANEL, ink, (uint32_t)(a * 256.0f)),
                       (2.2f - (float)i * 0.35f + w * 0.8f) * s);
            else
                kp_arc(cx, cy, r, -sp, sp, c565_mix(K_PANEL, ink, (uint32_t)(a * 256.0f)),
                       (2.2f - (float)i * 0.35f + w * 0.8f) * s);
        }
    }
    cv_dotf(cx + p * 2.0f * s, cy, 3.2f * s, ink);
}
/* a level: a speaker and up to four waves, coming one by one from the inside out; 0: a cross */
static void kp_vol(float cx, float cy, float s, int32_t num, int32_t max, uint16_t ink, int hot)
{
    float t = max > 0 ? (float)num / (float)max : 0.0f, sc = (1.0f + t * 0.18f) * s, sx = cx - 12.0f * s;
    cv_round((int32_t)(sx - 5.0f * sc + 0.5f), (int32_t)(cy - 3.5f * sc + 0.5f), (int32_t)(4.0f * sc + 0.5f),
             (int32_t)(7.0f * sc + 0.5f), 1, ink);
    for (float x = -1.5f; x <= 4.0f; x += 0.5f) {    /* the cone: wider to the right */
        float h = 3.5f + (x + 1.5f) / 5.5f * 4.5f;
        cv_linef(sx + x * sc, cy - h * sc, sx + x * sc, cy + h * sc, ink, 0.9f * sc);
    }
    if (num <= 0) {
        uint16_t c = hot ? ink : K_DIM;
        float x = cx + 3.0f * s, d = 4.0f * s;
        cv_linef(x - d, cy - d, x + d, cy + d, c, 2.0f * s);
        cv_linef(x + d, cy - d, x - d, cy + d, c, 2.0f * s);
        return;
    }
    for (int i = 0; i < 4; i++) {
        float a = t * 4.0f - (float)i, sp = 0.55f + 0.1f * (float)i;
        if (a <= 0.0f)
            continue;
        if (a > 1.0f)
            a = 1.0f;
        kp_arc(sx + 4.0f * sc - 2.0f * s, cy, (6.0f + (float)i * 4.6f) * s, -sp, sp,
               c565_mix(K_PANEL, ink, (uint32_t)((0.25f + 0.75f * a) * 256.0f)), (1.6f + t * 0.9f) * s);
    }
}
/* on / off: a switch, its knob right and a tick on, left and a ring off */
static void kp_switch(float cx, float cy, float s, int on, uint16_t ink)
{
    uint16_t off = c565_mix(K_PANEL, K_DIM, 110), tr = on ? ink : off;
    int32_t w = (int32_t)(34.0f * s + 0.5f), h = (int32_t)(18.0f * s + 0.5f);
    float r = (float)h * 0.5f, kx = (float)((int32_t)cx - w / 2) + r + (on ? (float)(w - h) : 0.0f);
    cv_round((int32_t)cx - w / 2, (int32_t)cy - h / 2, w, h, h / 2, tr);
    cv_dotf(kx, (float)((int32_t)cy - h / 2) + r, r - 2.5f * s, on ? K_BG : K_TEXT);   /* (on: dark on the lit track) */
    if (on) {
        float ky = (float)((int32_t)cy - h / 2) + r;
        cv_linef(kx - 3.0f * s, ky, kx - 1.0f * s, ky + 2.2f * s, tr, 1.4f * s);
        cv_linef(kx - 1.0f * s, ky + 2.2f * s, kx + 3.0f * s, ky - 2.4f * s, tr, 1.4f * s);
    } else
        kp_ring(kx, (float)((int32_t)cy - h / 2) + r, 2.2f * s, off, 1.3f * s);
}
/* RANDOM: a die showing five */
static void kp_dice(float cx, float cy, float s, uint16_t ink)
{
    int32_t w = (int32_t)(22.0f * s + 0.5f), x = (int32_t)cx - w / 2, y = (int32_t)cy - w / 2;
    float q = (float)w * 0.27f, r = 1.9f * s;
    cv_frame(x, y, w, w, (int32_t)(5.0f * s), ink, K_PANEL);
    cv_dotf(cx, cy, r, ink);
    cv_dotf(cx - q, cy - q, r, ink);
    cv_dotf(cx + q, cy - q, r, ink);
    cv_dotf(cx - q, cy + q, r, ink);
    cv_dotf(cx + q, cy + q, r, ink);
}
static void knob_pic(int32_t cx, int32_t cy, float s, const knob_t *k, int hot)
{
    uint16_t ink = K_TEXT;                          /* (the type's colour, turned or not: no track ink) */
    switch (k->pic) {
    case KP_ZOOM: kp_zoom((float)cx, (float)cy - 0.5f, s * 0.92f, clampi(k->num, 0, 4), ink); break;   /* (its largest: the box's height) */
    case KP_PAN: kp_pan((float)cx, (float)cy, s, k->num, k->max, ink); break;
    case KP_VOL: kp_vol((float)cx, (float)cy, s, k->num, k->max, ink, hot); break;
    case KP_SWITCH: kp_switch((float)cx, (float)cy, s, k->num != 0, ink); break;
    case KP_DICE: kp_dice((float)cx, (float)cy, s, ink); break;
    case KP_VBAR: case KP_VBAR_PUMP: {               /* an upright bar, filled to the value (the pump: its duck hanging
                                                      * from the top, now) */
        int32_t w = (int32_t)(16.0f * s), h = (int32_t)(27.0f * s), x = cx - w / 2, y = cy - h / 2 + 2;   /* (clear
                                                      * of the name above) */
        int32_t v = k->max > 0 ? k->num * h / k->max : 0;
        cv_round(x, y, w, h, 3, K_LINE);
        if (v > 0)
            cv_round(x, y + h - v, w, v, 3, ink);
        if (k->pic == KP_VBAR_PUMP) {
            int32_t d = (int32_t)(eng_pump_db * (float)h / 24.0f);
            if (d > 0)
                cv_round(x + 3, y + 2, w - 6, d < h - 4 ? d : h - 4, 2, K_DIM);
        }
        break;
    }
    }
}
static void knob_large(int32_t cx, const knob_t *k, int hot, uint16_t vc)
{
    char nm[24], a[24];
    const char *v = k->val;
    uint32_t i, sp;
    int32_t w;
    for (i = 0; k->name[i] && i < sizeof nm - 1u; i++)
        nm[i] = (char)(k->name[i] >= 'A' && k->name[i] <= 'Z' ? k->name[i] + 32 : k->name[i]);
    nm[i] = 0;
    if (i > 2 && nm[i - 1] == '%' && nm[i - 2] == ' ' && text_w(&FONT_XS, nm) > KL_LW - 2)
        nm[i - 2] = 0;                               /* ("rhythm %": the value says the %) */
    if (text_w(&FONT_XS, nm) > KL_LW - 2 && s_len(nm) > 4) {   /* a few pixels too wide: the letters 1 px closer */
        loom_track = 1;
        if (text_w(&FONT_XS, nm) > KL_LW - 2)
            loom_track = 0;
    }
    if (text_w(&FONT_XS, nm) <= KL_LW - 2) {
        text_c(cx, cap_y(1, 22, &FONT_XS), &FONT_XS, nm, hot ? K_TEXT : K_DIM);
        loom_track = 0;
    }
    else if (nm[sp = (uint32_t)s_find_sp(nm)]) {
        nm[sp] = 0;
        text_c(cx, 0, &LFONT_S, nm, hot ? K_TEXT : K_DIM);
        text_c(cx, 12, &LFONT_S, nm + sp + 1, hot ? K_TEXT : K_DIM);
    } else
        text_fit(cx - (text_w(&LFONT_S, nm) < KL_LW ? text_w(&LFONT_S, nm) : KL_LW) / 2, cap_y(1, 22, &LFONT_S), &LFONT_S,
                 nm, KL_LW, hot ? K_TEXT : K_DIM);
    if (k->pic) {                                    /* a picture: in the value's and the bar's room */
        knob_pic(cx, 46, 1.3f, k, hot);
        return;
    }
    sp = (uint32_t)s_find_sp(v);
    for (i = 0; i < sp && i < sizeof a - 1u; i++)
        a[i] = v[i];
    a[i] = 0;
    if (text_w(&FONT_M, v) <= KL_VW)
        text_c(cx, cap_y(26, 34, &FONT_M), &FONT_M, v, vc);
    else if (v[sp] && v[sp + 1] >= 'A' && s_len(v + sp + 1) <= 3 && (a[0] <= '9' || a[0] == '-' || a[0] == '+') &&
             text_w(&LFONT_M, a) + 2 + text_w(&LFONT_XS, v + sp + 1) - (int32_t)s_len(a) + 1 <= KL_VW) {
        /* a number and its unit (331 ms, 2.9 kHz: three letters at most): the number at 31 with the unit at 15, or
         * at 23 with the unit at 12 */
        int big = text_w(&FONT_M, a) + 3 + text_w(&LFONT_S, v + sp + 1) <= KL_VW;
        const felucca_font_t *f = big ? &FONT_M : &LFONT_M, *u = big ? &LFONT_S : &LFONT_XS;
        int32_t x, y = cap_y(26, 34, f), gap = big ? 3 : 2;
        if (!big && text_w(f, a) + gap + text_w(u, v + sp + 1) > KL_VW)
            loom_track = 1;                          /* (a pixel or two over: the digits 1 px closer) */
        w = text_w(f, a) + gap + text_w(u, v + sp + 1);
        x = cv_text(cx - w / 2, y, f, a, vc) + gap;
        loom_track = 0;
        cv_text(x, y + f->h - u->h - (big ? 3 : 2), u, v + sp + 1, K_DIM);
    } else if (text_w(&LFONT_M, v) <= KL_VW)
        text_c(cx, cap_y(26, 34, &LFONT_M), &LFONT_M, v, vc);
    else if (v[sp]) {                                /* two words: two lines */
        text_fit(cx - (text_w(&FONT_XS, a) < KL_VW ? text_w(&FONT_XS, a) : KL_VW) / 2, 25, &FONT_XS, a, KL_VW, vc);
        text_fit(cx - (text_w(&FONT_XS, v + sp + 1) < KL_VW ? text_w(&FONT_XS, v + sp + 1) : KL_VW) / 2, 42, &FONT_XS,
                 v + sp + 1, KL_VW, vc);
    } else if (text_w(&FONT_XS, v) <= KL_VW)
        text_c(cx, cap_y(26, 34, &FONT_XS), &FONT_XS, v, vc);
    else {                                           /* (15 px; a pixel or two over: the letters 1 px closer) */
        loom_track = text_w(&LFONT_S, v) > KL_VW;
        text_fit(cx - (text_w(&LFONT_S, v) < KL_VW ? text_w(&LFONT_S, v) : KL_VW) / 2, cap_y(26, 34, &LFONT_S), &LFONT_S,
                 v, KL_VW, vc);
        loom_track = 0;
    }
    if (k->max > 0) {
        int32_t bw = 48 * k->num / k->max;
        cv_round(cx - 24, 62, 48, 6, 3, K_LINE);
        if (bw > 0)
            cv_round(cx - 24, 62, bw < 6 ? 6 : bw, 6, 3, hot ? K_SEL : K_NOW);
        if (k->live >= 0) {
            int32_t lx = cx - 24 + 42 * k->live / k->max;
            cv_round(lx - 1, 60, 8, 10, 4, K_BG);
            cv_round(lx, 61, 6, 8, 3, K_REC);
        }
    }
}
/* a row of knobs into the knob band's canvas (dim: the row the knobs do not turn now, two rows) */
static void knob_row(const knob_t *k, int now_touch, int dim)
{
    uint32_t i;
    cv_round(4, 0, 232, KNB_H - 2, 6, dim ? c565_mix(K_BG, K_PANEL, 150) : K_PANEL);   /* (the row not turned now:
                                                      * its panel a little darker) */
    for (i = 0; i < 4; i++) {
        int32_t x = (int32_t)i * 60, cx = LARGE ? 33 + (int32_t)i * 58 : x + 30, nw;   /* (large: 58 apart in the panel) */
        int hot = !dim && now_touch && ui.touched == (int)i;
        uint16_t vc = hot ? K_SEL : K_TEXT;
        if (i && !LARGE)                             /* (large type: the gaps alone) */
            cv_rect(x, 10, 1, KNB_H - 22, K_LINE);
        if (!k[i].name)
            continue;
        if (LARGE) {
            knob_large(cx, &k[i], hot, vc);
            continue;
        }
        loom_track = text_w(&FONT_XS, k[i].name) > 58;   /* (a long name, "Master Level": the field's width, its
                                                      * letters 1 px closer where it needs) */
        nw = text_w(&FONT_XS, k[i].name);
        if (nw > 58)
            nw = 58;
        text_fit(cx - nw / 2, 0, &FONT_XS, k[i].name, 58, hot ? K_TEXT : K_DIM);
        loom_track = 0;
        if (k[i].pic) {                              /* a picture: in the value's and the bar's room */
            knob_pic(cx, 31, 1.0f, &k[i], hot);
            continue;
        }
        if (upper_only(k[i].val) && text_w(&FONT_M, k[i].val) <= 48)   /* (48 px: clear of the panel's sides) */
            text_c(cx, cap_y(12, 28, &FONT_M), &FONT_M, k[i].val, vc);
        else if (text_w(&FONT_B, k[i].val) <= 48)
            text_c(cx, cap_y(12, 28, &FONT_B), &FONT_B, k[i].val, vc);
        else if (text_w(&FONT_XS, k[i].val) <= 48)
            text_c(cx, cap_y(12, 28, &FONT_XS), &FONT_XS, k[i].val, vc);
        else if (k[i].val[s_find_sp(k[i].val)]) {   /* two words: two lines ("ramp" / "down") */
            char a[24];
            const char *sp = k[i].val + s_find_sp(k[i].val);
            uint32_t n = (uint32_t)(sp - k[i].val) < sizeof a - 1u ? (uint32_t)(sp - k[i].val) : sizeof a - 1u;
            for (uint32_t j = 0; j < n; j++)
                a[j] = k[i].val[j];
            a[n] = 0;
            text_fit(cx - (text_w(&FONT_XS, a) < 48 ? text_w(&FONT_XS, a) : 48) / 2, 11, &FONT_XS, a, 48, vc);
            text_fit(cx - (text_w(&FONT_XS, sp + 1) < 48 ? text_w(&FONT_XS, sp + 1) : 48) / 2, 24, &FONT_XS, sp + 1, 48, vc);
        } else
            text_fit(cx - 24, cap_y(12, 28, &FONT_XS), &FONT_XS, k[i].val, 48, vc);
        if (k[i].max > 0) {
            int32_t bw = 44 * k[i].num / k[i].max;
            cv_round(cx - 22, 41, 44, 6, 3, K_LINE);
            if (bw > 0)
                cv_round(cx - 22, 41, bw < 6 ? 6 : bw, 6, 3, hot ? K_SEL : K_NOW);
            if (k[i].live >= 0) {                    /* a lock or a motion holds it now: where, a dot on the bar */
                int32_t lx = cx - 22 + 38 * k[i].live / k[i].max;
                cv_round(lx - 1, 39, 8, 10, 4, K_BG);
                cv_round(lx, 40, 6, 8, 3, K_REC);
            }
        }
    }
}
static void page_knobs(knob_t *k);
static void two_rows_knobs(knob_t *up, knob_t *down)   /* a two rows page's knobs, the upper row's and the lower's */
{
    int trk = sel_trk();
    if (ui.page == P_MASTER3) {                      /* Master out: drums .. pump above, pump by .. level below */
        uint8_t keep = two_row[2];
        two_row[2] = 0;
        page_knobs(up);
        two_row[2] = 1;
        page_knobs(down);
        two_row[2] = keep;
        return;
    }
    page_knobs(down);
    memset(up, 0, 4 * sizeof up[0]);
    for (int i = 0; i < 4; i++)
        up[i].live = -1;
    if (ui.page == P_FX1 || ui.page == P_FX2) {      /* FX I, FX II: the effect, its track's high-pass, low-pass, a
                                                      * delay's ping width (TO FX II: GLO's Mix, FX1's KNOB 3) */
        int ft = ui.page == P_FX1 ? AUX_FX1 : AUX_FX2, pick = fx_pick_of(ft);
        const uint8_t *par = proj.trk[ft].par;
        int at, n;
        fx_pick_pos(ft, &at, &n);
        kv(&up[0], "Effect", fx_pick_name(pick), at, n > 1 ? n - 1 : 0);   /* (a reverb: its mode; the page says
                                                      * "reverb"; a bar: how far along the effects offered) */
        kn(&up[1], "HP", par[TP_FENV], 127);
        kn(&up[2], "LP", par[TP_CUT], 127);
        if (fx_pick_type(pick) == FXT_DELAY)
            kn(&up[3], "WIDTH", par[TP_FX_WIDTH], 127);
        return;
    }
    if (is_aux(trk))
        return;
    if (ui.page == P_LFO) {                          /* LFO: the type above, its rate, amount, dest below */
        up[0] = down[0];
        up[0].name = "Type";
        down[0] = down[1], down[1] = down[2], down[2] = down[3];
        memset(&down[3], 0, sizeof down[3]);
        down[3].live = -1;
        return;
    }
    ktp(&up[0], trk, ftype_param(trk, P_FILTER));    /* Filter: the type above */
    up[0].name = "Type";
}
/* the tape's tools (SEQ on): the FM-1's keys from F in the knob band, upright pills, white 1-9 the tools (their names
 * in them, two lines where two words), black 1-6 the tracks they mute (a seventh, empty) */
/* the tape tools' pictures, each about 14 px, centred on (x, y): 0 undo (a curved arrow back), 1 redo (forward),
 * 2 split (scissors), 3 join (a plaster), 4 lift (up from a base), 5 drop (down under a line), 6 erase (a bin),
 * 7 loop (a circle of arrows), 8 blank bar (an asterisk), 9 memo set (a bookmark, an arrow down by it), 10 memo jump (a
 * bookmark, an arrow to it) */
static void tool_arrow_head(float x, float y, float dx, float dy, uint16_t c)   /* a head at (x, y) pointing (dx, dy) */
{
    float px = -dy, py = dx;
    cv_linef(x, y, x - dx * 4.0f + px * 3.2f, y - dy * 4.0f + py * 3.2f, c, 1.7f);
    cv_linef(x, y, x - dx * 4.0f - px * 3.2f, y - dy * 4.0f - py * 3.2f, c, 1.7f);
}
static void tool_icon(int i, float x, float y, uint16_t c)
{
    switch (i) {
    case 0:                                          /* undo: a half circle over, its head at the left end */
        kp_arc(x, y + 2.0f, 5.5f, 3.3f, 6.1f, c, 1.5f);
        tool_arrow_head(x - 5.4f, y + 4.0f, -0.25f, 1.0f, c);
        break;
    case 1:                                          /* redo: the same, its head at the right end */
        kp_arc(x, y + 2.0f, 5.5f, 3.3f, 6.1f, c, 1.5f);
        tool_arrow_head(x + 5.4f, y + 4.0f, 0.25f, 1.0f, c);
        break;
    case 2:                                          /* scissors: the blades crossed, two rings below */
        cv_linef(x - 4.0f, y - 7.0f, x + 3.0f, y + 2.0f, c, 1.4f);
        cv_linef(x + 4.0f, y - 7.0f, x - 3.0f, y + 2.0f, c, 1.4f);
        kp_ring(x - 3.5f, y + 5.0f, 2.3f, c, 1.3f);
        kp_ring(x + 3.5f, y + 5.0f, 2.3f, c, 1.3f);
        break;
    case 3:                                          /* join: two arrows from either side onto a line ("->|<-") */
        cv_linef(x, y - 6.5f, x, y + 6.5f, c, 1.6f);
        cv_linef(x - 8.0f, y, x - 2.5f, y, c, 1.5f);
        tool_arrow_head(x - 2.0f, y, 1.0f, 0.0f, c);
        cv_linef(x + 8.0f, y, x + 2.5f, y, c, 1.5f);
        tool_arrow_head(x + 2.0f, y, -1.0f, 0.0f, c);
        break;
    case 4:                                          /* lift: up, from a base */
        cv_linef(x - 5.0f, y + 7.0f, x + 5.0f, y + 7.0f, c, 1.6f);
        cv_linef(x, y + 5.0f, x, y - 6.0f, c, 1.6f);
        tool_arrow_head(x, y - 7.0f, 0.0f, -1.0f, c);
        break;
    case 5:                                          /* drop: down, under a line */
        cv_linef(x - 5.0f, y - 7.0f, x + 5.0f, y - 7.0f, c, 1.6f);
        cv_linef(x, y - 5.0f, x, y + 6.0f, c, 1.6f);
        tool_arrow_head(x, y + 7.0f, 0.0f, 1.0f, c);
        break;
    case 6:                                          /* erase: a bin, its lid, its ribs */
        cv_linef(x - 5.5f, y - 5.0f, x + 5.5f, y - 5.0f, c, 1.5f);
        cv_linef(x - 1.5f, y - 7.0f, x + 1.5f, y - 7.0f, c, 1.5f);
        cv_linef(x - 4.0f, y - 3.5f, x - 3.2f, y + 7.0f, c, 1.4f);
        cv_linef(x + 4.0f, y - 3.5f, x + 3.2f, y + 7.0f, c, 1.4f);
        cv_linef(x - 3.2f, y + 7.0f, x + 3.2f, y + 7.0f, c, 1.4f);
        cv_linef(x, y - 2.0f, x, y + 5.0f, c, 1.0f);
        break;
    case 7: {                                        /* loop: a whole circle, a solid head on it (round again) */
        float a1 = 5.2f, hx = x + 5.5f * kp_cos(a1), hy = y + 5.5f * kp_sin(a1), tx = -kp_sin(a1), ty = kp_cos(a1);
        kp_ring(x, y, 5.5f, c, 1.5f);                /* (a whole circle, the head on it) */
        for (float t = -4.5f; t <= 4.5f; t += 0.5f)   /* (the head: a filled triangle, its tip ahead along the line;
                                                      * large enough to read at 14 px) */
            cv_linef(hx + tx * 5.0f, hy + ty * 5.0f, hx - tx * 2.0f - ty * t, hy - ty * 2.0f + tx * t, c, 1.0f);
        break;
    }
    case 8:                                          /* blank bar: an asterisk */
        cv_linef(x, y - 6.5f, x, y + 6.5f, c, 1.6f);
        cv_linef(x - 5.6f, y - 3.2f, x + 5.6f, y + 3.2f, c, 1.6f);
        cv_linef(x - 5.6f, y + 3.2f, x + 5.6f, y - 3.2f, c, 1.6f);
        break;
    default: {                                       /* memo: a bookmark (a filled ribbon, a V cut at its foot); set: an
                                                      * arrow down onto it, jump: an arrow from the left to it */
        float bx = i == 9 ? x : x + 3.0f;
        int32_t l = (int32_t)(bx - 3.5f), top = (int32_t)(i == 9 ? y - 2.0f : y - 6.0f);
        cv_rect(l, top, 8, 7, c);
        for (int r = 0; r < 4; r++) {                /* (the foot: two points, the V between them) */
            int32_t g = r;
            cv_rect(l, top + 7 + r, 4 - g, 1, c);
            cv_rect(l + 4 + g, top + 7 + r, 4 - g, 1, c);
        }
        if (i == 9) {
            cv_linef(bx + 0.5f, y - 10.0f, bx + 0.5f, y - 4.5f, c, 1.5f);
            tool_arrow_head(bx + 0.5f, y - 3.5f, 0.0f, 1.0f, c);
        } else {
            cv_linef(x - 8.5f, y - 2.0f, x - 2.5f, y - 2.0f, c, 1.5f);
            tool_arrow_head(x - 1.5f, y - 2.0f, 1.0f, 0.0f, c);
        }
        break;
    }
    }
}
/* the punch-in FX' pictures: lines through points (-8..8 about the key's middle; 99 lifts the pen, 98 ends): an
 * octave down, low-pass, high-pass, gate, an octave up, crush, wobble, pan, into FX II, into FX I, tape stop */
static void pfx_icon(int i, float x, float y, uint16_t c)
{
    static const int8_t P[NPF][26] = {
        {0, -7, 0, 6, 99, 99, -4, 2, 0, 7, 4, 2, 98},
        {-7, -3, 0, -3, 6, 5, 98},
        {-6, 5, 0, -3, 7, -3, 98},
        {-7, 4, -7, -4, -2, -4, -2, 4, 2, 4, 2, -4, 7, -4, 7, 4, 98},
        {0, 7, 0, -6, 99, 99, -4, -2, 0, -7, 4, -2, 98},
        {-7, 6, -7, 2, -3, 2, -3, -2, 1, -2, 1, -6, 6, -6, 98},
        {-7, 0, -5, -4, -3, -4, -1, 0, 1, 4, 3, 4, 5, 0, 7, -3, 98},
        {-7, 0, 7, 0, 99, 99, -4, -3, -7, 0, -4, 3, 99, 99, 4, -3, 7, 0, 4, 3, 98},
        {-2, -6, -2, 6, 99, 99, 2, -6, 2, 6, 98},
        {-2, -6, -2, 6, 99, 99, 2, -2, 2, 2, 99, 99, 5, -1, 5, 1, 98},
        {-5, -5, 5, -5, 5, 5, -5, 5, -5, -5, 99, 99, -3, -3, 3, -3, 3, 3, -3, 3, -3, -3, 98}};
    const int8_t *p = P[i % NPF];
    for (int j = 0; p[j] != 98 && p[j + 2] != 98; j += 2) {
        if (p[j] == 99 || p[j + 2] == 99)
            continue;
        cv_linef(x + (float)p[j], y + (float)p[j + 1], x + (float)p[j + 2], y + (float)p[j + 3], c, 1.6f);
    }
}
static void tool_keys(void)
{
    const int32_t H = 240 - ENC_Y, wy = 12, wh = H - 12;   /* (the black keys flat: the white ones long) */
    cv_begin(240, H, K_BG);
    for (int i = 0; i < 11; i++) {                   /* the white keys, upright pills, each tool's picture in it */
        int32_t x = 1 + i * 238 / 11, kw = 1 + (i + 1) * 238 / 11 - x - 2;
        int held = pfx_mode() && (ui.pfx_keys >> i & 1u);
        cv_round(x, wy, kw, wh, kw / 2 - 2, held ? K_NOW : K_TEXT);   /* (white, its picture dark: the white keys) */
        if (pfx_mode()) {
            pfx_icon(i, (float)x + (float)kw * 0.5f, (float)(wy + wh / 2), K_BG);
            continue;
        }
        tool_icon(i, (float)x + (float)kw * 0.5f, (float)(wy + wh / 2 + (i == 7 ? 3 : 0)), K_BG);
        if (i == 7)                                  /* LOOP: a light in its key, lit while the loop is on */
            cv_dotf((float)x + (float)kw * 0.5f, (float)(wy + 5), 2.4f, pats.tape.loop_on ? K_REC : K_LINE);
    }
    for (int i = 0; i < 7; i++) {                    /* (black k between white keys: as the FM-1 has them; T1-T6 the
                                                      * mutes, the seventh nothing: empty) */
        int32_t wl = 0, x;
        int m = i < TAPE_TRK && (seq.mute >> i & 1u);
        while (wl < 11 && WHITE_K[wl] < BLACK_K[i])
            wl++;
        x = 1 + wl * 238 / 11 - 1;
        if (i == TAPE_TRK) {
            cv_frame(x - 7, 0, 14, 10, 4, K_LINE, K_BG);
            continue;
        }
        cv_round(x - 8, 0, 16, 10, 4, m ? K_LINE : trk_ink(i));   /* (flat: the track's colour says which) */
    }
    cv_blit(0, ENC_Y);
}
static void draw_knobs(void)
{
    knob_t k[4], k2[4];
    uint32_t h = hash_u(2166136261u, ui.page | (uint32_t)ui.touched << 8), i;
    int now_touch = plat_ms() < ui.touch_until;
    if (TWO_ROWS)
        two_rows_knobs(k2, k);
    else
        page_knobs(k);
    for (i = 0; i < 4; i++) {
        h = hash_s(h, k[i].val);
        h = hash_s(h, k[i].name);
        h = hash_u(h, (uint32_t)k[i].num << 8 | (uint32_t)(k[i].name != 0) | (uint32_t)(k[i].live + 1) << 20 |
                          (uint32_t)k[i].pic << 28);
        if (TWO_ROWS)
            h = hash_s(h, k2[i].val);
    }
    h = hash_u(h, (uint32_t)now_touch | (uint32_t)TWO_ROWS << 1 | (uint32_t)ACT_ROW << 2);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    if (TWO_ROWS) {                                  /* two rows: the upper above the band, the lower in it */
        cv_begin(240, KNB_H, K_BG);
        knob_row(k2, now_touch && ACT_ROW == 0, ACT_ROW != 0);
        cv_blit(0, KNB_Y - KNB_ROW2);
        cv_begin(240, KNB_H, K_BG);
        knob_row(k, now_touch && ACT_ROW == 1, ACT_ROW != 1);
        cv_blit(0, KNB_Y);
        return;
    }
    cv_begin(240, KNB_H, K_BG);
    if (!(k[0].name || k[1].name || k[2].name || k[3].name)) {
        cv_blit(0, KNB_Y);
        return;
    }
    knob_row(k, now_touch, 0);
    cv_blit(0, KNB_Y);
}

/* ------------------------------------------------- tag, footer, cards --- */
static void track_crumb(char *t)
{
    int trk = sel_trk();
    char *e = s_cat(t, TRACK_NAME[trk]);
    if (!is_aux(trk))
        s_cat(s_cat(e, " "), EG_NAME[proj.trk[trk].par[TP_ENGINE] % NENGINE]);
}
static void page_tag(char *t)
{
    char *e;
    *t = 0;
    switch (ui.page) {
    case P_ARRANGE: {                                /* tape>T1 knit>loop 1-4 */
        int tt = tape_trk();
        e = s_cat(s_cat(s_cat(t, "tape>"), TRACK_NAME[tt]), " ");
        e = s_cat(e, EG_NAME[proj.trk[tt].par[TP_ENGINE] % NENGINE]);
        if (pats.tape.loop_on)
            num_s((uint32_t)pats.tape.loop_out, s_cat(num_s((uint32_t)pats.tape.loop_in + 1u, s_cat(e, ">loop ")), "-"));
        break;
    }
    case P_ENGINE: case P_PLAY: case P_PLAY2: case P_SUB: case P_ENV: case P_FILTER: case P_ENV2: case P_KITF: case P_LFO:
    case P_LFO2:
        track_crumb(t);
        if (is_drum(sel_trk()))                      /* the key the knobs edit (the kit's own pages: the whole kit) */
            s_cat(s_cat(t + s_len(t), ">"), ui.page == P_ENV2 || ui.page == P_KITF ? "all keys"
                                             : DL_SOUND_NAME[ui.dsound % DL_NSOUND]);
        break;
    case P_SENDS:
        s_cat(s_cat(t, TRACK_NAME[inst_trk()]), ">sends");
        break;
    case P_CHARACTER:
        e = s_cat(s_cat(t, TRACK_NAME[inst_trk()]), ">character");
        s_cat(s_cat(e, ">"), CTYPE_NAME(proj.trk[inst_trk()].par));
        break;
    case P_FX1: case P_FX2: {                        /* FX II>delay, FX II>reverb>hall */
        int pick = fx_pick_of(ui.page == P_FX1 ? AUX_FX1 : AUX_FX2);
        e = s_cat(s_cat(s_cat(t, TRACK_NAME[ui.page == P_FX1 ? AUX_FX1 : AUX_FX2]), ">"), FXT_NAME[fx_pick_type(pick)]);
        if (fx_pick_type(pick) == FXT_REVERB)
            s_cat(s_cat(e, ">"), fx_pick_name(pick));
        break;
    }
    case P_MASTER: case P_MASTER2: case P_MASTER3: case P_GLFO: case P_TUNE: case P_METRO: case P_TEMPO: case P_SETUP:
    case P_STATUS:
        s_cat(t, "all tracks");
        break;
    case P_SAVE:
        s_cat(t, "songs");
        break;
    default:
        track_crumb(t);
        break;
    }
}
static void draw_tag(void)
{
    if (!TAG_H)                                      /* (the tape's tools on: no tag band) */
        return;
    char t[80], *v = t;
    int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page);
    int32_t r = 232, x, w;
    uint32_t h;
    int big = LARGE;
    page_tag(t);
    {                                                /* EDIT, HOME, ARP, GLO, LFO, ENV: no path ("T1 cane", "Tape >
                                                      * knit", "all tracks"), the page dots alone */
        int bb = PAGE_BTN[g].btn;
        if (bb == B_EDIT || bb == B_HOME || bb == B_ARP || bb == B_GLO || bb == B_LFO || bb == B_ENV || bb == B_FX)
            *t = 0;
    }
    h = hash_s(hash_u(2166136261u, ui.page | (uint32_t)n << 8 | (uint32_t)big << 7), t);
    if (h == ui.sig[3])
        return;
    ui.sig[3] = h;
    cv_begin(240, TAG_H, K_BG);                      /* (the page dots: the header's, by the menu's button) */
    (void)d;
    while ((w = segs_w(&FONT_XS, v)) > r - 16 && *v) {
        char *c = v;
        while (*c && *c != '>')
            c++;
        if (*c)
            v = c + 1;
        else
            v[s_len(v) - 1] = 0;
    }
    x = r - w;
    if (!*t) {
        cv_blit(0, TAG_Y);
        return;
    }
    segs(x, big ? 1 : -2, &FONT_XS, v, K_TEXT);
    if (x - 16 >= 24)
        cv_rect(8, big ? 12 : 6, x - 16, 1, K_LINE);
    cv_blit(0, TAG_Y);
}

/* the footer: what the keys do here; a list, a question, a card: what does what */
static void page_footer(char *t)
{
    int trk = sel_trk();
    *t = 0;
    if (ui.ask) {
        if (plat_ms() < ui.msg_until) {
            s_cat(s_cat(s_cat(t, ui.msg[0]), " "), ui.msg[1]);
            upcase(t);
        } else
            s_cat(t, "SEL yes|HOME no");
        return;
    }
    if ((ui.btn >> B_REC & 1u) && !home_held()) {   /* (playing: the keys record onto the tape) */
        s_cat(t, "KEYS record notes");
        return;
    }
    if (seq_tools() && home_held() && !lst.open) {   /* the tools with HOME: every track at once */
        s_cat(t, "3 split|4 join");
        return;
    }
    if (seq_tools() && !lst.open) {                 /* SEQ on (or held): the tape's tools on the white keys */
        s_cat(t, "1 undo|2 redo|3 split|4 join");
        return;
    }
    if (ui.card) {
        s_cat(t, "let go: nothing changes");
        return;
    }
    if (lst.open && lst.n) {
        int k = lst.row[lst.sel].kind;
        if (lst.bt && k == LK_ACTION && lst.row[lst.sel].id == A_BT_DEV) {
            s_cat(t, "SEL connect|HOME back");
            return;
        }
        if (k == LK_NOTE) {
            s_cat(t, "HOME back");
            return;
        }
        s_cat(t, k == LK_ACTION ? "SEL confirm|HOME back"                       /* (the menu's rules: an action, a */
               : k == LK_PICK && !pick_sets(lst.row[lst.sel].id) ? "ALGO pick|SEL confirm|HOME back"   /* choice, a */
               : "ALGO change|SEL back");                /* setting or a knob's row) */
        return;
    }
    if (home_held()) {
        s_cat(t, "REC undo|PLAY redo|KNOBS fine");
        return;
    }
    switch (ui.page) {
    case P_ARRANGE:
        s_cat(t, recording() ? "KEYS record|REC punch out|PLAY stop" : "KEYS play|REC+PLAY record|SEQ tools");
        break;
    case P_MIX:
        s_cat(t, "BLACK mute|hold: solo|WHITE play");
        break;
    case P_MASTER3:
        s_cat(t, "KEYS play");
        break;
    case P_GLFO:
        s_cat(t, "BLACK the tracks it moves|WHITE a kit's sound, 12 all");
        break;
    case P_TUNE:
        s_cat(t, "KEYS pick a note|K4 on/off");
        break;
    case P_SETUP:
        s_cat(t, "SEL Bluetooth|KEYS play");
        break;
    case P_METRO: case P_TEMPO:
        s_cat(t, "KEYS play");
        break;
    case P_SAVE:
        s_cat(s_cat(s_cat(t, "SEL "), SONG_ACT[ui.song_act % NSONG_ACT]), "|HOME back");
        break;
    case P_SOUND:
        s_cat(t, "KEYS play");
        break;
    case P_MASTER: case P_MASTER2: case P_STATUS:
        s_cat(t, "KEYS play");
        break;
    case P_SENDS:
        s_cat(t, "KEYS play");
        break;
    case P_CHARACTER:
        s_cat(t, "KEYS play");
        break;
    case P_FX1: case P_FX2:
        s_cat(t, "PRESET effect|SEL filter|KEYS play");
        break;
    default:
        if (ui.rec_armed)                            /* (armed: PLAY starts the take; no step record on the tape) */
            s_cat(t, "PLAY record|REC off");
        else if (is_aux(trk))
            s_cat(s_cat(t, "KEYS play "), TRACK_NAME[ui.last_inst % NTRK]);
        else if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS3 && pl_type(trk) == PL_STRUM)
            s_cat(t, "KEY strums the chord|KEYS together: a new chord");
        else if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS3 && pl_type(trk) == PL_ARP)
            s_cat(t, "KEYS hold notes: they arpeggiate");
        else if (ui.page >= P_PLAYERS && ui.page <= P_PLAYERS3 && pl_type(trk) == PL_RAND)
            s_cat(t, TAPEY_LEGACY ? "POOL on Steps: hold a step, SEQ|steps on or off" : "KEYS held: random notes");
        else if (is_drum(trk) && ui.page == P_FILTER)
            s_cat(t, "PRESET type|KEYS pick a key");
        else if (is_drum(trk) && (ui.page == P_ENV2 || ui.page == P_KITF))
            s_cat(t, ui.page == P_KITF ? "PRESET on or off|KEYS play" : "KEYS play");
        else if (is_drum(trk) && ui.page <= P_LFO2)
            s_cat(t, ui.page == P_SOUND ? "KEYS play" : "KEYS pick a key, play");
        else if (ui.page == P_ENGINE)
            s_cat(t, "KEYS play|SEL engine");
        else if (ui.page == P_FILTER && !is_acid(trk))
            s_cat(t, "PRESET filter type|KEYS play");
        else if (ui.page == P_ENV)
            s_cat(t, "KEYS play|REC held: record");
        else if (ui.page == P_LFO)
            s_cat(t, "KEYS play|REC held: record");
        else
            s_cat(t, "KEYS play|REC held: record");
        break;
    }
}
static void enc_line(char *t)
{
    int g = page_group(ui.page), n = group_n(g), p = ui.page, trk = sel_trk();
    char *e = t;
    *t = 0;
    if (ui.ask || (lst.open && lst.n) || ui.card)
        return;
    if (pfx_mode()) {                                /* the punch-in FX: held, every track; let go, as it was */
        s_cat(t, "PUNCH-IN FX: hold a white key|SEL off");
        return;
    }
    if (p == P_ARRANGE && seq_tools()) {         /* the tape's tools: the white keys (the line below the rest) */
        s_cat(t, home_held() ? "ALL TRACKS: 1 lift|2 drop" : "1 lift|2 drop|3 split|4 join|5 erase");
        return;
    }
    if (home_held()) {
        s_cat(t, "REC undo|PLAY redo|KNOBS fine");
        return;
    }
    if (n > 1)                        /* SELECT names what it turns to where that is the point of the page */
        e = s_cat(t, p == P_CHARACTER ? "SELECT sends" : p == P_SENDS ? "SELECT effects" : p == P_ENV ? "SELECT filter"
                     : p == P_LFO ? "SELECT more" : "SELECT page");
    if (p < P_MASTER)
        e = s_cat(e, *t ? "|ALGO track" : "ALGO track");
    {
        const char *a = p == P_ARRANGE ? "sound"
                        /* (a kit's key: the keys pick it, not PRESETS) */
                        : p == P_ENGINE && is_fx(trk) ? "effect"
                        : p == P_MIX ? "track" : 0;   /* (Engine, Filter, the FX pages: the footer says it) */
        if (a)
            s_cat(s_cat(e, *t ? "|PRESET " : "PRESET "), a);
    }
}
#define BOT_LH 16
#define BOT_PH 15
#define BOT_PAD 3
#define BOT_PAD_E 5
#define BOT_JOB 3
#define BOT_GAP 10
#define BOT_X 6
#define BOT_W 228
#define BOT_PARTS 10
static const char *const CTL_WORD[] = {"SELECT", "ALGO", "PRESET", "SEL", "HOME", "REC", "PLAY", "OCT", "KEYS", "WHITE",
                                       "BLACK", "SAVE", "EDIT", "SEQ", "ENV", "FX", "LFO", "ARP", "GLO", "KNOBS"};
static int ctl_is(const char *s, uint32_t n)
{
    for (uint32_t i = 0; i < sizeof CTL_WORD / sizeof CTL_WORD[0]; i++) {
        const char *w = CTL_WORD[i];
        uint32_t j = 0;
        while (j < n && w[j] && w[j] == s[j])
            j++;
        if (j == n && !w[j])
            return 1;
    }
    return 0;
}
static uint32_t ctl_len(const char *s)
{
    uint32_t n = 0, a = 0;
    if (s[0] == 'O' && s[1] == 'C' && s[2] == 'T' && (s[3] == '+' || s[3] == '-') && (s[4] == ' ' || !s[4]))
        return 4;                                    /* "OCT+ rest": one control, its sign part of the name */
    for (;; n++)
        if (s[n] == '+' || s[n] == ' ' || !s[n]) {
            if (n == a || !ctl_is(s + a, n - a))
                return 0;
            if (s[n] != '+')
                return n;
            a = n + 1;
        }
}
static int s_has_q(const char *s)                   /* a label with a Q: its tail needs the pixel below */
{
    for (; *s; s++)
        if (*s == 'Q')
            return 1;
    return 0;
}
static int32_t bot_part(int32_t x, int32_t y, const char *s, uint32_t n, const felucca_font_t *job, int draw)
{
    char b[48];
    uint32_t c = ctl_len(s), a = 0, i;
    int32_t x0 = x;
    if (c > n)
        c = 0;
    for (i = 0; c && i <= c; i++)
        if (i == c || (s[i] == '+' && !(i == 3 && s[0] == 'O'))) {     /* ("OCT+": its sign is part of the name) */
            uint32_t k;
            int32_t w;
            for (k = 0; k < i - a && k < sizeof b - 1u; k++)
                b[k] = s[a + k];
            b[k] = 0;
            int enc = s_eq(b, "SELECT") || s_eq(b, "ALGO") || s_eq(b, "PRESET") || s_eq(b, "KNOBS");
            if (s_eq(b, "SELECT"))                   /* the encoder shows as SEL too (its round chip tells it from
                                                        the button) */
                b[3] = 0;
            int32_t pad = enc ? BOT_PAD_E : BOT_PAD;
            w = text_w(&FONT_XS, b) + 2 * pad;
            if (draw) {
                cv_round(x, y, w, BOT_PH, enc ? 7 : 2, K_TEXT);
                cv_round(x + 1, y + 1, w - 2, BOT_PH - 2, enc ? 6 : 1, K_BG);
                cv_text(x + pad, cap_y(y, BOT_PH, &FONT_XS) - (s_has_q(b) ? 1 : 0), &FONT_XS, b, K_TEXT);   /* (Q's tail) */
            }
            x += w;
            if (i < c) {
                if (draw)
                    cv_text(x + 2, cap_y(y, BOT_PH, &FONT_XS), &FONT_XS, "+", K_TEXT);
                x += text_w(&FONT_XS, "+") + 4;
            }
            a = i + 1;
        }
    if (c) {
        c++;
        if (c >= n)
            return x - x0;
        x += BOT_JOB;
    }
    for (i = 0; c + i < n && i < sizeof b - 1u; i++)
        b[i] = s[c + i];
    b[i] = 0;
    if (draw)
        cv_text(x, cap_y(y, BOT_PH, job), job, b, c ? K_TEXT : K_DIM);
    return x + text_w(job, b) - x0;
}
static int ne0(const char *e)
{
    int n = *e != 0;
    for (; *e; e++)
        n += *e == '|';
    return n;
}
typedef struct { const char *s[BOT_PARTS]; uint32_t n[BOT_PARTS]; int32_t w[BOT_PARTS]; int cnt; } bot_t;
static void bot_split(bot_t *p, const char *t, const felucca_font_t *job)
{
    while (*t && p->cnt < BOT_PARTS) {
        uint32_t n = 0;
        while (t[n] && t[n] != '|')
            n++;
        p->s[p->cnt] = t;
        p->n[p->cnt] = n;
        p->w[p->cnt] = bot_part(0, 0, t, n, job, 0);
        p->cnt++;
        t += n;
        if (*t)
            t++;
    }
}
static int32_t bot_w(const bot_t *p, int a, int b)
{
    int32_t w = 0;
    for (int i = a; i < b; i++)
        w += p->w[i] + (i > a ? BOT_GAP : 0);
    return w;
}
static void bot_line(const bot_t *p, int a, int b, int32_t y, const felucca_font_t *job)
{
    int32_t tw = 0, gap = 0, x = BOT_X;
    for (int i = a; i < b; i++)
        tw += p->w[i];
    if (b - a > 1) {
        gap = (BOT_W - tw) / (b - a - 1);
        gap = gap > 28 ? 28 : gap;
    }
    for (int i = a; i < b; i++)
        x += bot_part(x, y, p->s[i], p->n[i], job, 1) + gap;
}
static void draw_footer_as(void);
static void draw_footer(void)                        /* the hints keep today's faces in large type: they are hints */
{
    int was = lt_on;
    loom_type(0);
    draw_footer_as();
    loom_type(was);
}
static void draw_footer_as(void)
{
    char t[80], e[64];
    int list = lst.open && !ui.card, ne = 0, split = -1, k;
    const felucca_font_t *job = &FONT_S;
    bot_t p;
    uint32_t h = hash_u(2166136261u, (uint32_t)list);
    page_footer(t);
    enc_line(e);
    if (list)
        *e = 0;
    if ((ui.page == P_ARRANGE || ui.page == P_SAVE) && !list && !ui.ask && !ui.card && !seq_tools())
        *t = *e = 0;                                 /* Tape, Save: no button hints (the tape's tools: their keys) */
    h = hash_s(h, t);
    h = hash_s(h ^ 0x80u, e);
    if (seq_tools() || pfx_mode())                   /* (the tools' keys: the mutes, the loop's light; the FX held) */
        h = hash_u(h, (uint32_t)seq.mute | (uint32_t)pats.tape.loop_on << 20 | 0x5E000000u |
                          ((uint32_t)ui.pfx_keys << 8 ^ (uint32_t)pfx_mode() << 7));
    h = hash_u(h, (uint32_t)ACT_ROW | (uint32_t)TWO_ROWS << 1 | 0x77000000u);   /* (two rows: the lines) */
    if (ui.page == P_ARRANGE)                        /* (HOME: the head's bar, the zoom) */
        h = hash_u(h, (uint32_t)(tape_goto >= 0 ? tape_goto : (int)(tape_now() / TAPE_TPB)) | (uint32_t)tape_zoom << 16);
    if (ui.page == P_KITF)                           /* (the kit filter's switch) */
        h = hash_u(h, (uint32_t)proj.trk[sel_trk()].par[TP_FTYPE] | 0x4B000000u);
    if (knob_foot())                                 /* (its track's pill, its PRESET's job) */
        h = hash_u(h, (uint32_t)sel_trk() | (uint32_t)trk_ink(sel_trk()) << 8 | (uint32_t)ui.page << 24 |
                          (uint32_t)group_n(page_group(ui.page)) << 20 |
                          (uint32_t)home_held() << 31);
    if (h == ui.sig[4])
        return;
    ui.sig[4] = h;
    if (TOOL_BAND && !list && !ui.ask && !ui.card) {   /* the tape's tools: their keys in the foot (46 px) */
        tool_keys();
        return;
    }
    if (knob_foot() && ENC_Y != FOOT_Y && !list && !ui.ask && !ui.card && !seq_tools() && !home_held()) {
        /* EDIT's pages: the four knobs at the left as the FM-1 has them (MASTER, SELECT above, PRESETS, ALGORITHM
         * below: a four's dots), each with what it does here (ALGORITHM: the track's pill); no other hints */
        int trk = sel_trk();
        const char *pj = (ui.page == P_ENGINE && is_fx(trk)) || ui.page == P_FX1 || ui.page == P_FX2 ? "Pick Effect"
                         : ui.page == P_FILTER && !TWO_ROWS ? "Filter Type" : "";
                                                     /* (PRESETS' job here; a kit's key: the keys) */
        const char *KJOB[4] = {"", group_n(page_group(ui.page)) > 1 ? "Swipe Pages" : "", pj, ""};
        cv_begin(240, 2 * BOT_LH, K_BG);
        for (int i = 0; i < 4; i++) {
            float cx = (float)(BOT_X + 5 + (i & 1) * 74), cy = (float)(BOT_LH / 2 + (i >> 1) * BOT_LH);
            kp_ring(cx, cy, 5.0f, K_DIM, 1.4f);
            cv_linef(cx, cy, cx + 2.6f, cy - 2.6f, K_DIM, 1.4f);   /* (its pointer) */
            if (ui.page == P_ARRANGE && (i == 1 || i == 2)) {   /* HOME: SELECT the head (a playhead, its bar),
                                                      * PRESETS the zoom (the magnifier, small) */
                int32_t x = (int32_t)cx + 9, y = (int32_t)cy;
                if (i == 1) {
                    char bt[8];
                    int bar = tape_goto >= 0 ? tape_goto : (int)(tape_now() / TAPE_TPB);
                    cv_rect(x + 2, y - 6, 2, 12, K_TEXT);
                    cv_linef((float)x, (float)(y - 7), (float)(x + 5), (float)(y - 7), K_TEXT, 2.0f);
                    num_s((uint32_t)bar + 1u, bt);
                    cv_text(x + 9, cap_y(y - BOT_LH / 2, BOT_LH, &FONT_XS), &FONT_XS, bt, K_TEXT);
                } else
                    kp_zoom((float)(x + 9), (float)y, 0.55f, NTZOOM - 1 - tape_zoom % NTZOOM, K_TEXT);
                continue;
            }
            if (i == 2 && ui.page == P_KITF && !is_aux(trk)) {   /* Kit filter: PRESETS turns the kit's bus filter
                                                      * on or off: a switch */
                kp_switch(cx + 22.0f, cy, 0.6f, proj.trk[trk].par[TP_FTYPE] == FT_DYNAMIC, K_TEXT);
                continue;
            }
            if (i == 2 && TWO_ROWS) {                /* PRESETS, two rows of knobs: a line each, the row it turns
                                                      * now white */
                int32_t x = (int32_t)cx + 9, y = (int32_t)cy;   /* (two small panels, as the rows are) */
                cv_round(x, y - 6, 24, 5, 2, ACT_ROW == 0 ? K_TEXT : K_LINE);
                cv_round(x, y + 1, 24, 5, 2, ACT_ROW == 1 ? K_TEXT : K_LINE);
                continue;
            }
            if (i == 1 && KJOB[i][0]) {              /* SELECT: the page dots by it, this one lit */
                int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page);
                int32_t x = (int32_t)cx + 9;
                for (int j = 0; j < n; j++)
                    cv_round(x + j * 9, BOT_LH / 2 - 3, 6, 6, 3, j == d ? K_TEXT : K_LINE);
                (void)x;                             /* (the dots alone: no words) */
            } else if (KJOB[i][0])
                cv_text((int32_t)cx + 9, cap_y((i >> 1) * BOT_LH, BOT_LH, &FONT_XS), &FONT_XS, KJOB[i], K_TEXT);
            else if (i == 3) {                       /* ALGORITHM: the track it changes, its pill */
                int pt = sel_trk();
                const char *tn = TRACK_NAME[pt];
                int32_t pw = text_w(&FONT_XS, tn) + 10, ph = 13, py = BOT_LH + (BOT_LH - ph) / 2;
                cv_round((int32_t)cx + 9, py, pw, ph, ph / 2, trk_ink(pt));
                cv_text((int32_t)cx + 14, cap_y(py, ph, &FONT_XS) - 1, &FONT_XS, tn, K_BG);
            }
        }
        cv_blit(0, ENC_Y);
        return;
    }
    if (ENC_Y == FOOT_Y && !list) {                  /* one row (large type, Steps): the page's own hints, the
                                                      * encoders' and "hold a button" in the cards */
        char *c, *o;
        for (c = o = t; *c; ) {                      /* (the footer's parts without "hold a button: help") */
            char *e2 = c;
            while (*e2 && *e2 != '|')
                e2++;
            if (!(e2 - c == 19 && c[0] == 'h' && c[5] == 'a' && c[7] == 'b')) {
                if (o != t)
                    *o++ = '|';
                while (c < e2)
                    *o++ = *c++;
            }
            c = *e2 ? e2 + 1 : e2;
        }
        *o = 0;
        for (int f = 0; f < 2; f++) {
            job = f ? &FONT_XS : &FONT_S;
            memset(&p, 0, sizeof p);
            bot_split(&p, t, job);
            if (bot_w(&p, 0, p.cnt) <= BOT_W)
                break;
        }
        while (p.cnt > 1 && bot_w(&p, 0, p.cnt) > BOT_W)
            p.cnt--;                                 /* (the rest: hold a button) */
        cv_begin(240, BOT_LH, K_BG);
        bot_line(&p, 0, p.cnt, 0, job);
        cv_blit(0, FOOT_Y);
        return;
    }
    for (int f = 0; f < 2 && split < 0; f++)
        for (int drop = 0; drop <= ne0(e) && split < 0; drop++) {
            job = f ? &FONT_XS : &FONT_S;
            memset(&p, 0, sizeof p);
            bot_split(&p, e, job);
            p.cnt -= drop;
            ne = p.cnt;
            bot_split(&p, t, job);
            if (bot_w(&p, 0, p.cnt) <= BOT_W)
                split = 0;
            else if (!list)
                for (int d = 0; d < p.cnt && split < 0; d++)
                    for (int sg = -1; sg <= 1 && split < 0; sg += 2) {
                        k = ne + sg * d;
                        if (k > 0 && k < p.cnt && bot_w(&p, 0, k) <= BOT_W && bot_w(&p, k, p.cnt) <= BOT_W)
                            split = k;
                    }
        }
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (split < 0 || job != &FONT_S) {
        printf("  FAIL bottom lines too wide: %s / %s\n", e, t);
        msg_too_wide++;
    }
#endif
    if (split < 0)
        split = p.cnt > 1 ? ne > 0 && ne < p.cnt ? ne : 1 : 0;
    if (list) {
        cv_begin(240, BOT_LH, K_BG);
        bot_line(&p, 0, p.cnt, 0, job);
        cv_blit(0, FOOT_Y);
        return;
    }
    cv_begin(240, 2 * BOT_LH, K_BG);
    if (!split)
        bot_line(&p, 0, p.cnt, BOT_LH / 2, job);
    else {
        bot_line(&p, 0, split, 0, job);
        bot_line(&p, split, p.cnt, BOT_LH, job);
    }
    cv_blit(0, ENC_Y);
}

/* the help cards: a button held alone for a second says what it does on this page */
#define PG(p) (1u << (p))
#define PG_ANY 0xFFFFFFFFu
#define PG_SOUND (PG(P_ENGINE) | PG(P_PLAY) | PG(P_PLAY2) | PG(P_SUB) | PG(P_ENV) | PG(P_ENV2) | PG(P_KITF) | PG(P_FILTER) | \
                  PG(P_CHARACTER) | PG(P_LFO) | PG(P_LFO2))
static const struct { uint8_t btn; uint32_t pages; const char *title, *l1, *l2; } CARD[] = {
    {B_SEQ, PG_ANY, "Tape tools", "On until tapped again. White 1, 2: undo, redo a take;",
     "3-9: split, join, lift, drop, erase, loop, blank bar; 10, 11: memo."},
    {B_EDIT, PG_ANY, "Instrument", "Instrument: engine, preset, random. Adjust: its knobs.",
     "Held: keys play, ALGORITHM: engine. SEL turned: pages."},
    {B_ENV, PG_ANY, "Envelope", "The amp's envelope, the filter, its envelope.",
     "PRESETS on Filter: its type. A kit: the key's, then the kit's."},
    {B_FX, PG_ANY, "Effects", "Character, sends, FX I, FX II, then Throws: keys fire effects.",
     "PRESETS on FX I, FX II: the effect. SEL: its filter."},
    {B_LFO, PG_ANY, "LFO", "Type, then its first three knobs.", "Page 2 has the type's fourth and fifth."},
    {B_ARP, PG_ANY, "Players", "Arp, strum, hold or random.",
     "Hold keys: the player plays them."},
    {B_GLO, PG_ANY, "Mix", "Sends, pan, level. Black: tap mute, hold solo, 2 taps: stays.",
     "SEL turned: Master EQ, out, Setup. SAVE: songs."},
    {B_HOME, PG_ANY, "Tape", "Four tracks on one tape. KNOB 1 the head, 2 and 3 the loop.",
     "SEQ: the tape's tools. + REC undoes the take."},
    {B_SEL, PG_ANY, "Lists", "The page's actions, then its knobs. SEL runs the one picked.",
     "SEL turned moves, ALGORITHM changes, HOME goes back."},
    {B_SAVE, PG_SOUND, "Save", "Tap: saves the song, opens Songs.",
     "Hold SAVE and press a white key: the sound as that user preset."},
    {B_SAVE, PG_ANY, "Save", "Saves now and opens Songs: load, save to, new.", "The song also saves itself 1.5 s after a change."},
    {B_REC, PG_ANY, "Recording", "Stopped: a tap arms it; PLAY counts in, then records.",
     "Playing: a tap punches in or out. Held, the knobs: click, count-in."},
    {B_PLAY, PG_ANY, "Play", "Plays the tape from the head, stops where it is.",
     "Twice quickly: from the start. HOME + PLAY redoes."},
    {B_OCTDN, PG_ANY, "Octave", "Tap twice: the keys an octave down. Hold: bend down.", 0},
    {B_OCTUP, PG_ANY, "Octave", "Tap twice: the keys an octave up. Hold: bend up.", 0},
};
#define NCARDS (sizeof CARD / sizeof CARD[0])
static int card_find(int btn)
{
    for (uint32_t i = 0; i < NCARDS; i++)
        if (CARD[i].btn == btn && (CARD[i].pages >> ui.page & 1u))
            return (int)i;
    return -1;
}
/* a card's band: the main band (large type: down to the hints, over the tag and the knobs), its lines' pitch */
#define CARD_H (LARGE ? ENC_Y - MAIN_Y : BANDS[0].main_h)   /* (a card: the normal bands, two rows of knobs or not) */
#define CARD_LH (LARGE ? FONT_S.h + 1 : 17)
/* where card i's text ends (the box's top in *top): both lines wrapped at 200 px */
static int32_t card_end(int i, int32_t *top)
{
    int32_t n = wrap_do(0, 0, 200, &FONT_S, CARD[i].l1, 0, 0) / CARD_LH +
                (CARD[i].l2 ? wrap_do(0, 0, 200, &FONT_S, CARD[i].l2, 0, 0) / CARD_LH : 0);
    int32_t bh = 42 + (n - 1) * CARD_LH + (CARD[i].l2 ? 4 : 0), t = 4 + (CARD_H - 8 - bh) / 2;
    if (t < 10)
        t = 10;
    *top = t;
    return t + 30 + n * CARD_LH + (CARD[i].l2 ? 4 : 0);
}
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void cards_audit(void)                  /* every card on every page it is shown: its text fits the box */
{
    for (uint32_t i = 0; i < NCARDS; i++) {
        int32_t top;
        if (card_end((int)i, &top) - 1 > CARD_H - 4) {
            printf("  FAIL card too long: %s (%s)\n", CARD[i].title, CARD[i].l1);
            msg_too_wide++;
        }
    }
}
#endif
static void card_paint(int i);
static void draw_card(void)
{
    int i = card_find(ui.card - 1);
    uint32_t h = hash_u(hash_u(2166136261u, 0xCAu), ui.card + ((uint32_t)ui.page << 8));
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    if (LARGE)
        ui.sig[2] = ui.sig[3] = 0;                   /* (the tag and the knobs under it: drawn again after it) */
    for (int32_t off = 0; off < CARD_H; off += 120) {   /* (taller than the canvas, large type: in two goes) */
        int32_t hh = CARD_H - off < 120 ? CARD_H - off : 120;
        cv_begin(240, (uint32_t)hh, K_BG);
        cv_oy = -off, cv_y0 = 0, cv_y1 = hh;
        card_paint(i);
        cv_blit(0, (uint32_t)(MAIN_Y + off));
    }
}
static void card_paint(int i)
{
    int32_t x, y;
    cv_round(8, 4, 224, CARD_H - 8, 8, K_PANEL);
    {
        int32_t top = 4 + (CARD_H - 8 - 20) / 2;
        if (i >= 0)
            card_end(i, &top);
        else if (top < 10)
            top = 10;
        x = pill_o(18, top, 0, BTN_LABEL[(ui.card - 1) % NB], K_TEXT, K_TEXT);
        y = top + 30;
    }
    if (i >= 0) {
        cv_text(x + 10, cap_y(y - 30, 20, &FONT_B), &FONT_B, CARD[i].title, K_TEXT);
        cv_rect(18, y - 6, 204, 1, K_DIM);
        y = wrap(20, y, 200, &FONT_S, CARD[i].l1, K_TEXT);
        if (CARD[i].l2)
            y = wrap(20, y + 4, 200, &FONT_S, CARD[i].l2, K_DIM);
    }
}

/* ------------------------------------------------------------- lists --- */
static void list_add(const char *name, const char *val, int kind, int id)
{
    if (lst.n >= LIST_ROWS)
        return;
    lst.row[lst.n].name = name;
    lst.row[lst.n].val[0] = 0;
    if (val)
        for (int i = 0; i < 23 && val[i]; i++)
            lst.row[lst.n].val[i] = val[i], lst.row[lst.n].val[i + 1] = 0;
    lst.row[lst.n].kind = (uint8_t)kind;
    lst.row[lst.n].id = (uint8_t)id;
    lst.n++;
}
static void proj_slot_text(int slot, char *t)     /* "Song 2", "Song 3 (open)", "Song 1 (empty)": a song (a project)
                                                   * is its slot (no names) */
{
    char *e = num_s((uint32_t)slot + 1u, s_cat(t, "Song "));
    if (slot == proj_slot)
        s_cat(e, " (open)");
    else if (!project_exists(slot))
        s_cat(e, " (empty)");
}
/* the kits (a kit track's SELECT list): the factory kits (Loom, then tools/gen_kits.py's), then the
 * user's (project.c user_kit_name) */
#include "kits.h"
#define NFKITS (1 + NGKITS)
#define NKITS (NFKITS + NUSER_KITS)
static const char *kit_name(int k) { return k == 0 ? "Loom" : GKIT_NAME[k - 1]; }
static void kit_label(int k, char *t)              /* "Loom", "K2 deep", "K3 (empty)" */
{
    if (k < NFKITS) {
        s_cat(t, kit_name(k));
        return;
    }
    k -= NFKITS;
    t = num_s((uint32_t)k + 1u, s_cat(t, "K"));
    if (user_kit_name[k][0])
        s_cat(s_cat(t, " "), user_kit_name[k]);
    else
        s_cat(t, " (empty)");
}
static void list_midi_out(int trk)                 /* the track's notes out, on its own channel (with Setup's NOTES) */
{
    list_add(ACTION_NAME[A_MIDI_OUT], proj.trk[trk].par[TP_CHAN] ? "on" : "off", LK_PICK, A_MIDI_OUT);
}
/* the Bluetooth lists (GLO's AUDIO DEVICE and MIDI DEVICE, SEL): a first line that says what to do, then the
 * devices (audio: the remembered ones first), each labelled */
static char bt_note[32];
static void list_note(const char *t)
{
    bt_note[0] = 0;
    s_cat(bt_note, t);
    list_add(bt_note, 0, LK_NOTE, 0);
}
static void list_bt_audio(void)
{
    int st = BTA(state)(), n = 0, i, k, look = st == PLAT_BTA_SCANNING;
    list_note("");
    for (i = 0; n < BT_ROWS && BTA(known)(i, bt_nm[n]); i++, n++) {
        bt_ix[n] = (uint8_t)(0x80 | i);
        list_add(bt_nm[n], i == bt.cur && st != PLAT_BTA_OFF && st != PLAT_BTA_SCANNING && st != PLAT_BTA_NONE &&
                           st != PLAT_BTA_FOUND ? bt_state_word(st) : "remembered", LK_ACTION, A_BT_DEV);
    }
    k = n;
    for (i = 0; n < BT_ROWS && BTA(found)(i, bt_nm[n]); i++) {
        int seen = 0;
        for (int j = 0; j < k; j++)                  /* (a remembered one found again: its row already) */
            seen |= s_eq(bt_nm[j], bt_nm[n]);
        if (seen)
            continue;
        bt_ix[n] = (uint8_t)i;
        list_add(bt_nm[n++], "new", LK_ACTION, A_BT_DEV);
    }
    s_cat(bt_note, look ? (n ? "still looking. SEL connects" : "looking for devices...")
                        : n ? "pick a device. SEL connects" : "none found. In pairing mode?");
    list_add(ACTION_NAME[A_BT_LOOK], look ? "looking" : "", LK_ACTION, A_BT_LOOK);
    if (k) {
        char nm[17];
        if (ui.pick_bt >= k)
            ui.pick_bt = 0;
        BTA(known)(ui.pick_bt, nm);
        list_add(ACTION_NAME[A_BT_FORGET], nm, LK_PICK, A_BT_FORGET);
    }
}
static void list_bt_dev(void)
{
    int n;
    if (btdev_busy()) {
        list_note(btdev_ready() ? "connected. SEL lets it go" : "connecting...");
        list_add(ACTION_NAME[A_BT_DISCONNECT], btdev_name(), LK_ACTION, A_BT_DISCONNECT);
        return;
    }
    list_note("");
    for (n = 0; n < BT_ROWS && btdev_found(n, bt_nm[n], 0); n++)
        list_add(bt_nm[n], "found", LK_ACTION, A_BT_DEV);
    s_cat(bt_note, n ? "pick a device. SEL connects" : plat_ms() - bt.t0 < 8000u ? "looking for MIDI devices..."
                                                     : "none found yet. Is it on?");
}
static void list_head(const char *t) { list_add(t, 0, LK_HEAD, 0); }
static void list_page_knobs(int p, uint32_t mask)  /* page P's knobs (bit i: knob i) not listed yet */
{
    knob_t k[4];
    uint8_t keep = ui.page;
    ui.page = (uint8_t)p;
    page_knobs(k);
    ui.page = keep;
    for (int i = 0; i < 4; i++) {
        int seen = 0;
        if (!(mask >> i & 1u) || !k[i].name)
            continue;
        for (int j = 0; j < lst.n; j++)          /* (a knob twice on a page, or on Steps and Bar: GROOVE; on two
                                                  * pages of one name, two things: the filter envelope's attack) */
            seen |= lst.row[j].kind == LK_KNOB && (lst.row[j].id >> 2) == p && s_eq(lst.row[j].name, k[i].name) && s_eq(lst.row[j].val, k[i].val);
        if (!seen)
            list_add(k[i].name, k[i].val, LK_KNOB, p << 2 | i);
    }
}
static void list_page_section(int p)              /* a page's knobs under its name (none new: no name) */
{
    int n = lst.n;
    list_head(page_name_of(p, sel_trk()));
    list_page_knobs(p, 15u);
    if (lst.n == n + 1)
        lst.n = (uint8_t)n;
}
/* HOME: the page's own first (Song: the song; Arrange: the scenes), then the projects */
static void list_home(int keep)               /* (Tape: no list; its tools are SEQ + the white keys, the songs
                                                 * SAVE's page) */
{
    (void)keep;
}
/* EDIT: the sound's actions (EDIT only: the other buttons' lists are their knobs) */
static void list_sound(int trk)
{
    static char slot_t[24], fol_t[24], kit_t[24], nm[NTRK][16], from_t[24], key_t[24];
    int sc = snd_clip ? snd_clip - 1 : -1, paste = sc >= 0 && sc != trk && sc < NTRK && is_drum(sc) == is_drum(trk);
    if (is_fx(trk)) {
        list_add(ACTION_NAME[A_EFFECT], fx_label(ui.pick_fx % NFXPICK), LK_PICK, A_EFFECT);
    } else if (is_drum(trk)) {                     /* the key's play mode, then the kit's */
        list_head("key");
        list_add(ACTION_NAME[A_PLAYMODE], PM_NAME[proj.trk[trk].par[TP_DRUM(ui.dsound % DL_NSOUND, DP_MODE)] % NPM],
                 LK_PICK, A_PLAYMODE);
        list_add(ACTION_NAME[A_COPY_KEY], DL_SOUND_NAME[ui.dsound % DL_NSOUND], LK_ACTION, A_COPY_KEY);
        if (key_clip && key_clip - 1 < NTRK && is_drum(key_clip - 1) &&
            (key_clip - 1 != trk || key_clip_k != ui.dsound % DL_NSOUND)) {
            char *e = s_cat(key_t, "from ");
            if (key_clip - 1 != trk)
                e = s_cat(num_s((uint32_t)key_clip, s_cat(e, "T")), " ");
            s_cat(e, DL_SOUND_NAME[key_clip_k % DL_NSOUND]);
            list_add(ACTION_NAME[A_PASTE_KEY], key_t, LK_ACTION, A_PASTE_KEY);
        }
        list_head("kit");
        kit_label(ui.pick_kit % NKITS, kit_t);
        list_add(ACTION_NAME[A_KIT], kit_t, LK_PICK, A_KIT);
        kit_label(NFKITS + ui.pick_kslot % NUSER_KITS, slot_t);
        list_add(ACTION_NAME[A_SAVE_KIT], slot_t, LK_PICK, A_SAVE_KIT);
        list_add(ACTION_NAME[A_SCRAMBLE], 0, LK_ACTION, A_SCRAMBLE);
        list_add(ACTION_NAME[A_COPY_SOUND], 0, LK_ACTION, A_COPY_SOUND);
        if (paste) {
            num_s((uint32_t)sc + 1u, s_cat(from_t, "from T"));
            list_add(ACTION_NAME[A_PASTE_SOUND], from_t, LK_ACTION, A_PASTE_SOUND);
        }
        list_add(ACTION_NAME[A_ENGINE], EG_NAME[ui.pick_engine % NENGINE], LK_PICK, A_ENGINE);
        list_midi_out(trk);
    } else if (!is_aux(trk)) {
        list_head("sound");
        if (NPRESETS > 0)
            list_add(ACTION_NAME[A_PRESET], PRESETS[ui.pick_preset % NPRESETS].name, LK_PICK, A_PRESET);
        list_add(ACTION_NAME[A_ENGINE], EG_NAME[ui.pick_engine % NENGINE], LK_PICK, A_ENGINE);
        list_add(ACTION_NAME[A_SCRAMBLE], 0, LK_ACTION, A_SCRAMBLE);
        num_s((uint32_t)ui.pick_slot % NUSER_PRESETS + 1u, s_cat(slot_t, "U"));
        list_add(ACTION_NAME[A_SAVE_PRESET], slot_t, LK_PICK, A_SAVE_PRESET);
        list_add(ACTION_NAME[A_INIT], 0, LK_ACTION, A_INIT);
        list_add(ACTION_NAME[A_COPY_SOUND], 0, LK_ACTION, A_COPY_SOUND);
        if (paste) {
            num_s((uint32_t)sc + 1u, s_cat(from_t, "from T"));
            list_add(ACTION_NAME[A_PASTE_SOUND], from_t, LK_ACTION, A_PASTE_SOUND);
        }
        if (TAPEY_LEGACY) {                          /* (the conductor: pattern.h TAPEY_LEGACY) */
            s_cat(fol_t, FOLLOW_NAME[proj.trk[trk].par[TP_BRAIN] % NBM]);
            list_add(ACTION_NAME[A_FOLLOW], fol_t, LK_PICK, A_FOLLOW);
        }
        if (is_midi(trk)) {                          /* its knobs' CCs (its notes always go out: no MIDI OUT) */
            list_head("MIDI");
            for (int k = 0; k < 8; k++) {
                static char v[8][4];
                num_s(proj.trk[trk].par[midi_cc_par(k)] % NMIDI_CC, v[k]);
                list_add(MIDI_CC_ROW[k], v[k], LK_PICK, A_MIDI_CC);
            }
        } else
            list_midi_out(trk);
    }
}
/* GLO's pages but Setup: their knobs, page by page; Master out's settings with its knobs */
static void list_mix(int g)
{
    static char by[8], rel[12], lev[8];
    for (int gi = 0; gi < group_n(g); gi++) {
        int p = grp_page(g, gi);
        if (p == P_SETUP || p == P_STATUS || p == P_TUNE || p == P_METRO || p == P_TEMPO || p == P_MIX || p == P_MASTER ||
            p == P_FLOW ||
            p == P_MASTER2 || p == P_GLFO)          /* (Mix, Master EQ, color, LFO: their knobs alone) (Tuning, Metronome: their own
                                                                           * pages only, no list entry) */
            continue;
        list_page_section(p);
        if (p == P_MASTER3) {
            char *e = num_i((int32_t)(master_pump_ms(proj.master[MS_PUMP_REL]) + 0.5f), rel);
            s_cat(e, " ms");
            num_i(proj.master[MS_LEVEL], lev);
            list_add(ACTION_NAME[A_PUMP_BY], pump_by_text(proj.master[MS_PUMP_BY], by), LK_PICK, A_PUMP_BY);
            list_add(ACTION_NAME[A_PUMP_REL], rel, LK_PICK, A_PUMP_REL);
            list_add(ACTION_NAME[A_PUMP_ACC], proj.master[MS_PUMP_ACC] ? "on" : "off", LK_PICK, A_PUMP_ACC);
            list_add(ACTION_NAME[A_LEVEL], lev, LK_PICK, A_LEVEL);
        }
    }
}
/* GLO's Setup and Debug: the FM-1's own settings, Bluetooth first */
static void list_setup(int g)
{
    static char bmid_t[24], baud_t[24];
    list_head("Bluetooth");
    list_add(ACTION_NAME[A_BT_MIDI], bt.midi ? "on" : "off", LK_PICK, A_BT_MIDI);   /* (two pairs: on / off, then
                                                                                  * where devices are chosen) */
    bt_dev_text(bmid_t, "choose", "BT MIDI off");
    list_add(ACTION_NAME[A_BT_DEVICE], bmid_t, LK_ACTION, A_BT_DEVICE);
#if FM1B_BT_AUDIO                                    /* (Bluetooth audio: off in this build, fm1.toml) */
    list_add(ACTION_NAME[A_BT_AUDIO], bt.want ? "on" : "off", LK_PICK, A_BT_AUDIO);
    bt_adev_text(baud_t);
    list_add(ACTION_NAME[A_BT_ADEV], baud_t, LK_ACTION, A_BT_ADEV);
#else
    (void)baud_t;
#endif
    list_head("USB and MIDI");
    list_add(ACTION_NAME[A_USB_AUDIO], USBA_NAME[proj.usb_full & 1u], LK_PICK, A_USB_AUDIO);
#if FM1B_USB_HOST
    list_add(ACTION_NAME[A_USB_HOST], plat_usb_host_state() ? "MIDI host" : "computer", LK_PICK, A_USB_HOST);
#endif
    list_page_knobs(P_SETUP, 6u);                    /* CLOCK, NOTES */
    list_add(ACTION_NAME[A_CC_IN], proj.rsv[3] & CC_IN_ENDLESS ? "endless" : "absolute", LK_PICK, A_CC_IN);
    list_add(ACTION_NAME[A_CC_OUT], proj.rsv[2] & CC_OUT_OFF ? "off" : "on", LK_PICK, A_CC_OUT);
    if (TAPEY_LEGACY)                                /* (the scenes, the throws: pattern.h TAPEY_LEGACY) */
        list_add(ACTION_NAME[A_SCENES_OUT], proj.rsv[2] & SCENES_OUT ? "on" : "off", LK_PICK, A_SCENES_OUT);
    list_head("Allegro Suite");
    list_page_knobs(P_SETUP, 9u);                    /* LIGHTS, THEME */
    list_add(ACTION_NAME[A_LARGE_TYPE], !large_type() ? "off" : lt_ok ? "on" : "on: reinstall", LK_PICK, A_LARGE_TYPE);
    if (TAPEY_LEGACY)
        list_add(ACTION_NAME[A_LOOP_FREE], proj.rsv[2] & LOOP_FREE ? "drift" : "in time", LK_PICK, A_LOOP_FREE);
    {
        static char bt_t[8];
        s_cat(num_s((uint32_t)bright_level() * 10u, bt_t), "%");
        list_add(ACTION_NAME[A_BRIGHT], bt_t, LK_PICK, A_BRIGHT);
    }
    {
        static char dep[12], spd[12];
        char *e = num_i(bend_depth(), dep);
        s_cat(e, " cents");
        if (BEND_MS[bend_speed()]) {
            e = num_i(BEND_MS[bend_speed()], spd);
            s_cat(e, " ms");
        } else
            s_cat(spd, "at once");
        (void)dep, (void)spd;                        /* (the bend: GLO's Pitch Bend page now) */
    }
    if (group_n(g) > 6)
        list_page_knobs(P_STATUS, 15u);
    list_add(ACTION_NAME[A_PANIC], 0, LK_ACTION, A_PANIC);
}
static int list_is_setup(int p) { return p == P_SETUP || p == P_STATUS; }
static void list_build(void)
{
    int keep = ui.page, g = page_group(keep), trk = sel_trk(), b = PAGE_BTN[g].btn, knobs = 1, heads, i, j;
    lst.n = 0;
    if (lst.bt) {
        if (lst.bt == 1)
            list_bt_audio();
        else
            list_bt_dev();
        if (lst.sel >= lst.n)
            lst.sel = (uint8_t)(lst.n ? lst.n - 1 : 0);
        if (lst.row[lst.sel].kind == LK_NOTE && lst.n > 1)
            lst.sel = 1;                             /* (the note is never picked) */
        return;
    }
    if (keep == P_ARRANGE) {
        list_home(keep);
    } else if (fx_page(keep)) {                     /* an effect: the type, its filter, the feed into FX II, the
                                                     * delay's PING WIDTH */
        int ft = keep == P_FX1 ? AUX_FX1 : AUX_FX2;
        static char hp[8], lp[8], wd[8];
        num_s(proj.trk[ft].par[TP_FENV], hp);
        num_s(proj.trk[ft].par[TP_CUT], lp);
        list_add(ACTION_NAME[A_EFFECT], fx_label(ui.pick_fx % NFXPICK), LK_PICK, A_EFFECT);
        list_add(ACTION_NAME[A_FX_HP], hp, LK_PICK, A_FX_HP);
        list_add(ACTION_NAME[A_FX_LP], lp, LK_PICK, A_FX_LP);
        if (fx_pick_type(fx_pick_of(ft)) == FXT_DELAY) {
            num_s(proj.trk[ft].par[TP_FX_WIDTH], wd);
            list_add(ACTION_NAME[A_FX_WIDTH], wd, LK_PICK, A_FX_WIDTH);
        }
    } else if ((keep == P_ENV || keep == P_FILTER || keep == P_ENV2 || keep == P_KITF) && !is_aux(trk)) {
        int fq = ftype_param(trk, keep);
        const tp_info_t *fi = tp_info_par(fq, proj.trk[trk].par);
        if (is_drum(trk)) {                          /* the key's filter and the kit's bus (on: dynamic, or off), on
                                                      * all four pages */
            fq = TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE);
            fi = tp_info_par(fq, proj.trk[trk].par);
            list_add("KEY FILTER", fi->names[proj.trk[trk].par[fq] % (fi->hi + 1u)], LK_PICK, A_FTYPE);
            list_add(ACTION_NAME[A_KIT_FILTER], proj.trk[trk].par[TP_FTYPE] == FT_DYNAMIC ? "on" : "off", LK_PICK,
                     A_KIT_FILTER);
        } else
            list_add(ACTION_NAME[A_FTYPE], fi->names[proj.trk[trk].par[fq] % (fi->hi + 1u)], LK_PICK, A_FTYPE);
    } else if (b == B_EDIT) {
        list_sound(trk);
    } else if (b == B_GLO) {
        if (list_is_setup(keep))
            list_setup(g);
        else
            list_mix(g);
        knobs = 0;
    }
    if (knobs) {                                     /* the button's knobs, page by page (FX: the page's own) */
        if (b == B_FX)
            list_page_section(keep);
        else
            for (int gi = 0; gi < group_n(g); gi++)
                list_page_section(grp_page(g, gi));
    }
    for (i = j = 0; i < lst.n; i++)
        j += lst.row[i].kind != LK_HEAD;
    heads = j > LIST_SHOWN;                          /* the sections' names only where the list is longer than the
                                                      * screen (and none with nothing under it) */
    for (i = j = 0; i < lst.n; i++)
        if (lst.row[i].kind != LK_HEAD || (heads && i + 1 < lst.n && lst.row[i + 1].kind != LK_HEAD))
            lst.row[j++] = lst.row[i];
    lst.n = (uint8_t)j;
    if (lst.sel >= lst.n)
        lst.sel = (uint8_t)(lst.n ? lst.n - 1 : 0);
}
static void glyph_enter(int32_t x, int32_t y, uint16_t c)
{
    cv_rect(x + 8, y, 2, 7, c);
    cv_rect(x + 2, y + 5, 8, 2, c);
    cv_rect(x + 2, y + 3, 1, 6, c);
    cv_rect(x + 1, y + 4, 1, 4, c);
    cv_rect(x, y + 5, 1, 2, c);
}
static void glyph_pick(int32_t x, int32_t y, uint16_t c)
{
    for (int j = 0; j < 4; j++)
        cv_rect(x + j, y + j, 1, 9 - 2 * j, c);
}
#define LIST_Y HDR_H
#define LIST_H (FOOT_Y - LIST_Y)
#define LIST_VIS (LARGE ? LIST_H : LIST_SHOWN * LIST_RH)
static int list_rh(int i) { return lst.row[i].kind == LK_HEAD ? LIST_HH : LIST_RH; }
static int list_span(int a, int b)                /* rows a..b's height */
{
    int h = 0;
    for (int i = a; i <= b && i < lst.n; i++)
        h += list_rh(i);
    return h;
}
/* the row picked in view, with its section's name when it is the first of a section; open: from its section's
 * name, the list filling the screen (as far up as there is room) */
static void list_scroll(int open)
{
    int s = lst.sel, t = lst.top;
    if (open || t > s)
        t = s;
    if (t == s && s && lst.row[s - 1].kind == LK_HEAD)
        t--;
    if (open)
        while (t > 0 && list_span(t - 1, lst.n - 1) <= LIST_VIS)
            t--;
    while (t < s && list_span(t, s) > LIST_VIS)
        t++;
    lst.top = (uint8_t)t;
}
static void list_paint(int32_t oy)
{
    int32_t y = 1 - oy;
    for (int i = lst.top; i < lst.n && y + oy - 1 + list_rh(i) <= LIST_VIS; y += list_rh(i), i++) {
        int32_t ty = cap_y(y, LIST_RH - 1, &FONT_S) - 1;   /* (descenders clear the foot) */
        int on = i == lst.sel, k = lst.row[i].kind;
        uint16_t fg = on ? K_BG : K_TEXT;
        const char *v = lst.row[i].val;
        if (k == LK_HEAD) {                          /* a section's name: small, a rule after it */
            int32_t e = cv_text(10, cap_y(y, LIST_HH, &FONT_XS) - 1, &FONT_XS, lst.row[i].name, K_DIM);
            if (e + 6 < 226)
                cv_rect(e + 6, y + LIST_HH / 2, 226 - (e + 6), 1, K_FAINT);
            continue;
        }
        if (k == LK_NOTE) {
            cv_text(14, ty, &FONT_S, lst.row[i].name, K_DIM);
            continue;
        }
        cv_round(6, y, 222, LIST_RH - 1, 5, on ? K_TEXT : K_PANEL);
        {   /* every row alike: its name regular, in capitals; its value bold; at the right ↵ where SEL carries it out
             * (an action, a choice), ▸ where ALGORITHM changes it at once and SEL only leaves (a setting, a knob) */
            char nm[24];
            uint32_t j;
            int now = k == LK_KNOB || (k == LK_PICK && pick_sets(lst.row[i].id));
            int32_t ne, room, w;
            for (j = 0; lst.row[i].name[j] && j < sizeof nm - 1u; j++)
                nm[j] = (char)(lst.row[i].name[j] >= 'a' && lst.row[i].name[j] <= 'z' ? lst.row[i].name[j] - 32
                                                                                      : lst.row[i].name[j]);
            nm[j] = 0;
            ne = cv_text(14, ty, &FONT_S, nm, fg);
            room = 202 - (ne + 6);
            if (*v && room > 8) {                    /* (too long bold: regular, then 15 px, then cut) */
                const felucca_font_t *vf = text_w(&FONT_B, v) <= room ? &FONT_B : text_w(&FONT_S, v) <= room ? &FONT_S
                                         : text_w(&LFONT_S, v) <= room ? &LFONT_S : &LFONT_XS;
                w = text_w(vf, v);
                text_fit(202 - (w < room ? w : room), vf != &FONT_B && vf != &FONT_S ? cap_y(y, LIST_RH - 1, vf) - 1
                                                      : ty - (LARGE && vf == &FONT_B),   /* (large: its descenders clear) */
                         vf, v, room, fg);
            }
            if (now)
                glyph_pick(213, ty + 3, fg);
            else
                glyph_enter(208, ty + 3, fg);
        }
    }
    {
        int32_t all = list_span(0, lst.n - 1);
        if (all > LIST_VIS) {
            int32_t th = LIST_VIS - 2, bh = th * LIST_VIS / all, by = lst.top ? th * list_span(0, lst.top - 1) / all : 0;
            cv_round(232, 1 - oy, 4, th, 2, K_PANEL);
            cv_round(232, 1 + by - oy, 4, bh, 2, K_FAINT);
        }
    }
}
static void draw_list(void)
{
    uint32_t h = hash_u(hash_u(2166136261u, 0x4Cu), lst.sel | (uint32_t)lst.top << 8), i;
    list_build();
    h = hash_u(h, lst.n);
    for (i = 0; i < lst.n; i++) {
        h = hash_u(h, lst.row[i].kind | (uint32_t)lst.row[i].id << 4);
        h = hash_s(h, lst.row[i].name);
        h = hash_s(h, lst.row[i].val);
    }
    ui.sig[2] = ui.sig[3] = ui.sig[5] = 0;
    if (h == ui.sig[1])
        return;
    ui.sig[1] = h;
    {                                            /* two bands, split between rows (MAIN_H at most each) */
        int32_t h1 = 1;
        for (int i = lst.top; i < lst.n && h1 + list_rh(i) <= MAIN_H; i++)
            h1 += list_rh(i);
        cv_begin(240, h1, K_BG);
        list_paint(0);
        cv_blit(0, LIST_Y);
        cv_begin(240, LIST_H - h1, K_BG);
        list_paint(h1);
        cv_blit(0, LIST_Y + h1);
    }
}

/* ------------------------------------------------------- the pages --- */
static int begin_main(uint32_t h)
{
    if (h == ui.sig[1])
        return 0;
    ui.sig[1] = h;
    ui.sig[5] = 0;                                   /* (the step record strip over it: drawn again) */
    cv_begin(240, MAIN_H, K_BG);
    return 1;
}

/* Arrange: eleven rows (the tracks), each its pattern and a playhead, mutes dimmed; the scene big at the right */
#define AR_MH 7                                      /* Arrange's track meters: pixels tall */
/* the Tape page: the six tracks as lanes over a window of bars (KNOB 4's zoom), the notes on them as short lines (a
 * note's pitch its height in the lane, its length its length), SPLIT's cuts as marks at their bar lines, the loop as
 * a lighter span, the playhead a line (red while recording); above, the bars' numbers; below, the clipboard and how
 * full the tape is */
#define TP_X0 16
#define TP_W 220
#define TP_Y0 14
#define TP_LH 13                                     /* a lane's height (six: 13 px apart by 2) */
#define TP_LP 15
static int32_t tape_x(uint32_t t, uint32_t t0, uint32_t span)
{
    uint32_t d = t > t0 ? t - t0 : 0;
    if (d > span)
        d = span;
    return TP_X0 + (int32_t)(d * (uint32_t)TP_W / span);
}
/* a note's height in its lane: the lane's lowest note on screen at its grey's bottom, the highest at its top (a
 * note is 2 px: its top from y0 to y0 + TP_LH - 2); one pitch alone, the middle */
static int32_t tape_key_y(int key, int lo, int hi, int32_t y0)
{
    if (hi <= lo)
        return y0 + (TP_LH - 2) / 2;
    key = key < lo ? lo : key > hi ? hi : key;       /* (never out of its lane) */
    return y0 + (int32_t)(hi - key) * (TP_LH - 2) / (hi - lo);
}
static void draw_tape(void)
{
    const tape_t *T = &pats.tape;
    uint32_t Z = TAPE_ZOOM[tape_zoom % NTZOOM], pos = tape_now(), pb = pos / TAPE_TPB, start, T0, span, i, h;
    int sel = tape_trk(), rec = seq.rec && playing();
    int32_t px, lend = TP_Y0 + (TAPE_TRK - 1) * TP_LP + TP_LH;
    int lo[TAPE_TRK], hi[TAPE_TRK];
    uint32_t first;
    char t[24];
    span = Z * TAPE_TPB;
    if (playing()) {                                 /* playing: the head walks to the middle, then the tape moves
                                                      * under it (a pixel at a time) */
        uint32_t px_t = span / TP_W, half = span / 2u;
        T0 = pos > half ? (pos - half) / px_t * px_t : 0u;
        if (T0 + span > TAPE_END)
            T0 = TAPE_END - span;
    } else {                                         /* stopped: the page of Z bars the head is in */
        start = pb / Z * Z;
        if (start + Z > TAPE_BARS)
            start = TAPE_BARS - Z;
        T0 = start * TAPE_TPB;
    }
    start = T0 / TAPE_TPB;                           /* (the first bar line at or before the window) */
    px = tape_x(pos, T0, span);
    h = hash_u(hash_u(2166136261u, 0x7A9Eu), (uint32_t)px | (uint32_t)sel << 8 | (uint32_t)rec << 11 |
                                               (uint32_t)playing() << 12 | (uint32_t)seq.mute << 13);
    h = hash_u(h, T0 ^ (uint32_t)Z << 24 ^ (uint32_t)T->loop_on << 31);
    h = hash_u(h, (uint32_t)ui.seq_lat | (uint32_t)pfx_mode() << 1 | 0x70000000u);   /* (the mode's name) */
    if (seq.tp)                                      /* the keys held into a take: drawn as they grow */
        for (int o = 0; o < TP_OPEN; o++)
            if (seq.tp->open[o].used)
                h = hash_u(h, seq.tp->open[o].at ^ (uint32_t)seq.tp->open[o].key << 24 ^ (uint32_t)o << 20);
    h = hash_u(h, (uint32_t)T->loop_in | (uint32_t)T->loop_out << 16);
    h = hash_u(h, (uint32_t)T->n | (uint32_t)tape_clip.bars << 16);
    h = hash_u(h, (uint32_t)(tape_goto + 1) | (uint32_t)T->memo << 16 | (uint32_t)ui.seq_lat << 28 |
                  (uint32_t)tape_clip.all << 29);
    h = hash_u(h, (uint32_t)ui.solo | (uint32_t)ui.solo_lat << 16);
    for (int k = 0; k < TAPE_TRK; k++)
        for (int w = 0; w < TAPE_CUTW; w++)
            h = hash_u(h, T->cut[k][w]);
    for (i = tape_lower(T, T0); i < T->n && tev_time(&T->ev[i]) < T0 + span; i++)
        h = hash_u(hash_u(h, T->ev[i].w), (uint32_t)T->ev[i].len | (uint32_t)T->ev[i].key << 16);
    /* each lane spans its own lowest to highest note on the whole tape, and while recording the keys held into the
     * take too: it scales as a take goes on (a high note after low ones: the lane fits it at once); played without
     * recording the tape does not change, so nothing moves */
    for (int k = 0; k < TAPE_TRK; k++)
        lo[k] = 128, hi[k] = 0;
    for (i = 0; i < T->n; i++) {
        const tev_t *e = &T->ev[i];
        int k = tev_trk(e);
        if (k >= TAPE_TRK || tev_cc(e))
            continue;
        lo[k] = e->key < lo[k] ? e->key : lo[k];
        hi[k] = e->key > hi[k] ? e->key : hi[k];
    }
    if (seq.tp && seq.tp->moving)
        for (int o = 0; o < TP_OPEN; o++)
            if (seq.tp->open[o].used && seq.tp->open[o].trk < TAPE_TRK) {
                int k = seq.tp->open[o].trk, key = seq.tp->open[o].key;
                lo[k] = key < lo[k] ? key : lo[k];
                hi[k] = key > hi[k] ? key : hi[k];
            }
    for (int k = 0; k < TAPE_TRK; k++)
        h = hash_u(h, (uint32_t)lo[k] | (uint32_t)hi[k] << 8);
    if (!begin_main(h))
        return;
    /* the lanes, the loop over them */
    for (int k = 0; k < TAPE_TRK; k++) {
        int32_t y0 = TP_Y0 + k * TP_LP;
        int muted = seq.mute >> k & 1u;
        cv_rect(TP_X0, y0, TP_W, TP_LH, K_PANEL);
        if (k == sel)
            cv_rect(TP_X0 - 3, y0, 2, TP_LH, rec ? K_REC : trk_ink(k));
        num_s((uint32_t)k + 1u, t);
        text_c(7, y0 - 1, &FONT_XS, ui.solo >> k & 1u ? "s" : t, k == sel ? K_TEXT : muted ? K_FAINT : K_DIM);
        if (muted && !(ui.solo >> k & 1u))           /* (muted: its number struck through, bottom left to top right) */
            cv_linef(2.0f, (float)(y0 + 11), 12.0f, (float)(y0 + 2), k == sel ? K_TEXT : K_DIM, 1.3f);
    }
    if ((uint32_t)T->loop_out * TAPE_TPB > T0 && (uint32_t)T->loop_in * TAPE_TPB < T0 + span) {
        int32_t a = tape_x((uint32_t)T->loop_in * TAPE_TPB, T0, span), b = tape_x((uint32_t)T->loop_out * TAPE_TPB, T0, span);
        for (int k = 0; k < TAPE_TRK; k++)
            cv_rect(a, TP_Y0 + k * TP_LP, b - a, TP_LH, T->loop_on ? K_PANEL2 : K_PANEL);
        cv_rect(a, 12, b - a, 1, T->loop_on ? K_NOW_M : K_LINE);   /* (the loop on the ruler, bright when on) */
    }
    /* the bars: lines in the lanes where there is room, numbers above where they fit */
    {
        uint32_t ppb = TP_W / Z, every = ppb >= 24u ? 1u : (24u + ppb - 1u) / ppb;
        while (Z % every)
            every++;
        for (uint32_t b = start; b <= start + Z + 1u && b <= TAPE_BARS; b++) {
            int32_t x;
            if (b * TAPE_TPB < T0 || b * TAPE_TPB > T0 + span)
                continue;
            x = tape_x(b * TAPE_TPB, T0, span);
            if (ppb >= 6u && x > TP_X0 && x < TP_X0 + TP_W)
                for (int k = 0; k < TAPE_TRK; k++)
                    cv_rect(x, TP_Y0 + k * TP_LP, 1, TP_LH, K_BG);
            cv_rect(x, 12, 1, 2, K_LINE);
            if (b % every == 0 && x + 2 + 12 <= TP_X0 + TP_W) {
                num_s(b + 1u, t);
                cv_text(x + 2, -1, &FONT_XS, t, K_DIM);
            }
        }
    }
    first = tape_lower(T, T0 > TAPE_LEN_MAX ? T0 - TAPE_LEN_MAX : 0);
    for (i = first; i < T->n && tev_time(&T->ev[i]) < T0 + span; i++) {
        const tev_t *e = &T->ev[i];
        int k = tev_trk(e);
        int32_t x, x2, y;
        if (k >= TAPE_TRK || tev_end(e) <= T0)
            continue;
        if (tev_cc(e)) {                             /* a knob's move: a dot, its height the value */
            if (tev_time(e) >= T0)
                cv_rect(tape_x(tev_time(e), T0, span), TP_Y0 + k * TP_LP + TP_LH - 1 - (int32_t)e->vel * (TP_LH - 1) / 255,
                        1, 1, K_DIM);
            continue;
        }
        x = tape_x(tev_time(e) < T0 ? T0 : tev_time(e), T0, span);
        x2 = tape_x(tev_end(e) > T0 + span ? T0 + span : tev_end(e), T0, span);
        y = tape_key_y(e->key, lo[k], hi[k], TP_Y0 + k * TP_LP);
        cv_rect(x, y, x2 - x > 1 ? x2 - x : 2, 2, seq.mute >> k & 1u ? K_FAINT : patch_ink(k, tev_patch(e)));
    }
    if (seq.tp && seq.tp->moving)                    /* the keys held into a take: from where they went down to now */
        for (int o = 0; o < TP_OPEN; o++) {
            uint32_t a = seq.tp->open[o].at;
            int k = seq.tp->open[o].trk, key = seq.tp->open[o].key;
            int32_t x, x2, y;
            if (!seq.tp->open[o].used || k >= TAPE_TRK || pos <= T0 || a >= T0 + span)
                continue;
            x = tape_x(a < T0 ? T0 : a, T0, span);
            x2 = tape_x(pos, T0, span);
            y = tape_key_y(key, lo[k] < key ? lo[k] : key, hi[k] > key ? hi[k] : key, TP_Y0 + k * TP_LP);
            cv_rect(x, y, x2 - x > 1 ? x2 - x : 2, 2, patch_ink(k, seq.tp->open[o].patch));
        }
    /* the cuts */
    for (int k = 0; k < TAPE_TRK; k++)
        for (uint32_t b = start + 1u; b <= start + Z && b < TAPE_BARS; b++)
            if (b * TAPE_TPB > T0 && b * TAPE_TPB < T0 + span && tape_cut_has(T, k, (int)b)) {
                int32_t x = tape_x(b * TAPE_TPB, T0, span), y0 = TP_Y0 + k * TP_LP;
                cv_rect(x, y0, 1, TP_LH, K_TEXT);
                cv_rect(x - 2, y0, 5, 2, K_TEXT);
                cv_rect(x - 2, y0 + TP_LH - 2, 5, 2, K_TEXT);
            }
    /* the bookmark (MEMO): a small flag on the ruler */
    if (T->memo && (uint32_t)(T->memo - 1u) * TAPE_TPB >= T0 && (uint32_t)(T->memo - 1u) * TAPE_TPB < T0 + span) {
        int32_t x = tape_x((uint32_t)(T->memo - 1u) * TAPE_TPB, T0, span);
        cv_rect(x, 9, 1, 5, K_NOW_M);
        cv_rect(x + 1, 9, 3, 2, K_NOW_M);
    }
    /* the playhead (and a jump KNOB 1 queued for the bar line) */
    if (tape_goto >= 0 && (uint32_t)tape_goto * TAPE_TPB >= T0 && (uint32_t)tape_goto * TAPE_TPB < T0 + span)
        cv_rect(tape_x((uint32_t)tape_goto * TAPE_TPB, T0, span), 12, 1, lend - 12, K_DIM);
    cv_rect(px, 12, 1, lend - 12, rec ? K_REC : playing() ? K_NOW : K_TEXT);
    cv_rect(px - 1, 12, 3, 2, rec ? K_REC : playing() ? K_NOW : K_TEXT);
    /* the clipboard, the room left */
    {                                                /* the mode on: its name, under the tape */
        const char *mode = ui.seq_lat ? "Tape Tools" : pfx_mode() ? "Punch-in FX" : 0;
        int32_t mx = mode ? text_w(&FONT_XS, mode) + 6 : 0;
        if (mode)
            cv_text(TP_X0, lend + 1, &FONT_XS, mode, K_NOW);
        if (tape_clip.bars) {
            s_cat(s_cat(num_s(tape_clip.bars, s_cat(t, "lifted: ")), tape_clip.bars == 1 ? " bar" : " bars"),
                  tape_clip.all ? ", all" : "");
            cv_text(TP_X0 + mx, lend + 1, &FONT_XS, t, K_DIM);
        }
    }
    s_cat(num_s((uint32_t)T->n * 100u / TAPE_NEV, t), "% full");
    text_r(236, lend + 1, &FONT_XS, t, T->n * 10u > TAPE_NEV * 9u ? K_REC : K_DIM);
    cv_blit(0, MAIN_Y);
}



/* Steps: what a press writes and the bars' squares, then the bar's 16 cells */
#define ST_X 4
#define ST_CW 29
/* large type: the sound and the bars on the tag (tag_steps), the cells shorter and their rows closer (today's faces) */
#define ST_Y (LARGE ? 2 : 22)       /* (large type: 2 px under the header) */
#define ST_CH 46
#define ST_TW (ST_CW - 8)   /* a cell's line: at most this wide, clear of a held cell's two-pixel frame */
#define ST_MID ((ST_CW - 2) / 2)   /* a line's centre */
#define ST_NUM 0            /* the rows' text y in a cell (ink 3-11, 13-21, 23-31, 33-41; large type: no number, the
                             * lines at 15 px from 4 and 17, the marks from 31) */
#define ST_L1 (LARGE ? 11 : 10)
#define ST_L2 (LARGE ? 23 : 20)
#define ST_MK 30
#define ST_TICK (LARGE ? 29 : 26)  /* a kit's ticks' row */
/* a chord from its notes (3 or 4): its shape (CHORD_SHAPE's, +1; 0 = none) and its root's pitch class. The root is a
 * note whose intervals to the others match a shape (the lowest tried first). A cell names it in full when that fits
 * ("C", "Am", "G7", "Dm7"), else by the short form ("CM7", "C+", "Co", "Ds2"): draw_steps */
static const struct { uint16_t mask; const char *suf, *sh; } CHORD_SHAPE[] = {
    {0x091, "", ""}, {0x089, "m", "m"}, {0x491, "7", "7"}, {0x891, "maj7", "M7"}, {0x489, "m7", "m7"},
    {0x049, "dim", "o"}, {0x111, "aug", "+"}, {0x085, "sus2", "s2"}, {0x0A1, "sus4", "s4"}};


/* the engines' pictures */
/* the engine pictures move while the track sounds and rest when it is quiet: their clock (pic_f) runs only then, and
 * pic_lvl is the track's level (eng_peak, held and falling: a plucked string rings and settles with its note) */
static uint32_t pic_f;
static float pic_lvl;
static void pic_wave(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    /* table: the harmonics; scan: their mix; bend: the phase bent; ripple: a second cycle sliding */
    float cy = (float)(y0 + h / 2), amp = (float)(h / 2 - 8), harm = (float)(1 + p[TP_E1] * 7 / 127);
    pen_t pn = {0};
    (void)f;
    cv_rect(x0, y0 + h / 2, w, 1, K_LINE);
    for (int32_t x = 0; x <= w; x++) {
        float ph = (float)x / (float)w * 2.0f, bend = ph + fm_sin_turns(ph) * (float)p[TP_E3] / 127.0f / 6.0f;
        float a = fm_sin_turns(bend), b = fm_sin_turns(bend * harm + (float)p[TP_E4] / 256.0f);
        pen_to(&pn, (float)(x0 + x), cy - (a * (127 - p[TP_E2]) + b * p[TP_E2]) / 127.0f * amp, K_NOW);
    }
}
static void pic_rayon(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    /* bright: the ring's size; ratio: the modulator's orbit; edge: its dots; wobble: its speed */
    float cx = (float)(x0 + w / 2), cy = (float)(y0 + h / 2), r1 = 14.0f + p[TP_E1] * (float)(h / 2 - 20) / 127.0f;
    float r2 = 4.0f + p[TP_E2] * 16.0f / 127.0f, k = (float)f * (1.0f + (float)(p[TP_E4] / 32)) / 64.0f;
    uint32_t dots = 4u + p[TP_E3] / 10u;
    pen_t ring = {0};
    for (int i = 0; i <= 64; i++) {
        float t = (float)i / 64.0f;
        pen_to(&ring, cx + fm_sin_turns(t + 0.25f) * r1, cy + fm_sin_turns(t) * r1, K_DIM);
    }
    {
        float mx = cx + fm_sin_turns(k + 0.25f) * r1, my = cy + fm_sin_turns(k) * r1;
        cv_linef(cx, cy, mx, my, K_DIM, 1.2f);
        for (uint32_t j = 0; j < dots; j++) {
            float t = (float)j / (float)dots;
            cv_dotf(mx + fm_sin_turns(t + 0.25f) * r2, my + fm_sin_turns(t) * r2, 1.3f, K_NOW);
        }
    }
}
static void pic_organ(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    /* the six drawbars stops and pedal pull out (synth.c organ_bars), each from the top as far as its level, its
     * footage under it; the rotor at the right: a horn turning at rate, as wide as its amount (still at 1) */
    static const char *const FT[6] = {"16", "8", "4", "2 2/3", "2", "1 1/3"};
    float bars[6];
    int32_t bw = 18, gap = 9, bh = h - 22, rx = x0 + w - 24, ry = y0 + bh / 2 + 4, rr = bh / 2 + 2 < 20 ? bh / 2 + 2 : 20;
    int amt = p[TP_E3] < 1 ? 1 : p[TP_E3] > 8 ? 8 : p[TP_E3], rate = p[TP_E4] < 1 ? 1 : p[TP_E4] > 8 ? 8 : p[TP_E4];
    organ_bars(p, bars);
    for (int k = 0; k < 6; k++) {
        int32_t x = x0 + k * (bw + gap), v = 6 + (int32_t)(bars[k] * (float)(bh - 6) + 0.5f);
        cv_round(x, y0, bw, bh, 3, K_PANEL2);
        cv_round(x, y0, bw, v, 3, k == 1 ? K_NOW : K_DIM);
        cv_rect(x + 3, y0 + v - 4, bw - 6, 2, K_BG);        /* the bar's handle */
        text_c(x + bw / 2, y0 + bh + 4, &LFONT_XS, FT[k], K_DIM);   /* (12 px always: 27 px apart) */
    }
    {
        float a = amt > 1 ? (float)f * 0.012f * (float)rate : 0.0f;   /* (rate 1..8: 0.5 .. 8 Hz, drawn slower) */
        float r = 6.0f + (float)(amt - 1) * 2.0f;
        pen_t ring = {0};
        for (int i = 0; i <= 32; i++) {
            float t = (float)i / 32.0f;
            pen_to(&ring, (float)rx + fm_sin_turns(t + 0.25f) * (float)rr, (float)ry + fm_sin_turns(t) * (float)rr, K_LINE);
        }
        cv_linef((float)rx - fm_sin_turns(a + 0.25f) * r, (float)ry - fm_sin_turns(a) * r * 0.4f,
                 (float)rx + fm_sin_turns(a + 0.25f) * r, (float)ry + fm_sin_turns(a) * r * 0.4f, K_NOW, 2.0f);
        text_c(rx, y0 + bh + 4, &LFONT_XS, "rotor", K_DIM);
    }
}
/* knit: the wave (saw .. square .. pulse) a line a voice, the voices drifting apart as detune opens (one voice:
 * its slow drift) and fanned up and down as width opens */
static void pic_knit(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    static const float OFF[7] = {0.0f, 0.3f, -0.3f, 0.6f, -0.6f, 1.0f, -1.0f};
    int n = p[TP_E3] < 1 ? 1 : p[TP_E3] > 7 ? 7 : p[TP_E3];
    float wv = (float)p[TP_E1] / 127.0f, mix = wv < 0.5f ? wv * 2.0f : 1.0f, pw = wv < 0.5f ? 0.5f : 0.5f - (wv - 0.5f) * 0.8f;
    float det = (float)p[TP_E2] / 127.0f, amp = (float)h / 6.0f, fan = (float)p[TP_E4] / 127.0f * ((float)h / 2.0f - amp - 2.0f);
    cv_rect(x0, y0 + h / 2, w, 1, K_LINE);
    for (int j = n - 1; j >= 0; j--) {          /* the centre one last, on top */
        pen_t pn = {0};
        float o = n > 1 ? OFF[j] : 0.0f, drift = n > 1 ? o * det * (float)f / 24.0f : det * 0.1f * fm_sin_turns((float)f / 97.0f);
        float cy = (float)(y0 + h / 2) - o * fan;
        uint16_t col = j == 0 ? K_NOW : K_DIM;
        for (int32_t x = 0; x <= w; x++) {
            float ph = (float)x / (float)w * 3.0f + drift, fr = ph - fm_floorf(ph);
            float saw = 1.0f - 2.0f * fr, pulse = fr < pw ? 1.0f : -1.0f;
            pen_to(&pn, (float)(x0 + x), cy - (saw + (pulse - saw) * mix) * amp, col);
        }
    }
}
/* acid: three cycles of its wave (saw, or the 303's square) through a resonant low-pass at its cutoff, opened by its env
 * mod as a note's start does: the resonance rings at each edge; the decay's curve dim behind */
static void pic_acid(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p)
{
    const int sq = p[TP_E1] & 1;
    const float cut = (float)p[TP_CUT] / 127.0f, res = (float)p[TP_RES] / 127.0f, env = (float)p[TP_FENV] / 127.0f;
    const float dec = (float)p[TP_D] / 127.0f, amp = (float)h * 0.28f, cy = (float)(y0 + h / 2);
    const float g = 0.03f + 0.25f * cut * cut + 0.2f * env, q = 2.0f - 1.85f * res;
    float lo = 0.0f, bp = 0.0f;
    pen_t pe = {0}, pn = {0};
    cv_rect(x0, y0 + h / 2, w, 1, K_LINE);
    for (int32_t x = 0; x <= w; x++) {               /* the decay: from the top, falling over 0.2 .. 2 s */
        float t = (float)x / (float)w;
        pen_to(&pe, (float)(x0 + x), (float)(y0 + 4) + (float)(h - 8) * (1.0f - fm_expf(-t * (5.0f - 4.0f * dec))), K_LINE);
    }
    for (int pass = 0; pass < 2; pass++)             /* (the first pass settles the filter: the second is drawn) */
        for (int32_t x = 0; x <= w; x++) {
            float ph = (float)x / (float)w * 3.0f, fr = ph - fm_floorf(ph);
            float in = sq ? (fr < 0.5f ? 1.0f : -1.0f) : 1.0f - 2.0f * fr, hi;
            for (int k = 0; k < 2; k++) {            /* a state-variable low-pass, twice a pixel */
                hi = in - lo - q * bp;
                bp += g * hi;
                lo += g * bp;
            }
            if (pass)
                pen_to(&pn, (float)(x0 + x), cy - fm_clampf(lo, -1.6f, 1.6f) * amp, K_NOW);
        }
}
/* fm6: the six operators OP1..OP6, each a bar as high as its output level, the carriers bright, the modulators dim,
 * each with its frequency ratio under it (a fixed one: "fix"); the algorithm's number over them. The carriers move
 * with the frame as a held note's would, a little, more with bright */
static void pic_fm6(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    uint8_t ol[6];
    float fr[6];
    char t[12];
    uint32_t sh = fm6_shape(p[TP_E1], p[TP_X1], p[TP_X3], ol, fr);
    const int32_t bw = w / 8, gap = (w - 6 * bw) / 7, top = y0 + 12, hb = h - 36;
    for (int k = 0; k < 6; k++) {
        int32_t x = x0 + gap + k * (bw + gap);
        int car = (int)(sh >> k & 1u);
        float lv = (float)ol[k] / 99.0f;
        if (!car)
            lv *= 0.6f + 0.4f * (float)p[TP_E2] / 127.0f;
        else
            lv *= 0.92f + 0.08f * fm_sin_turns((float)f * 0.02f + (float)k * 0.17f);
        int32_t bh = (int32_t)(lv * (float)hb);
        cv_rect(x, top, bw, 1, K_LINE);
        cv_rect(x, top + hb - bh, bw, bh > 0 ? bh : 1, car ? K_NOW : K_DIM);
        t[0] = (char)('1' + k);
        t[1] = 0;
        text_c(x + bw / 2, top + hb + 2, &FONT_XS, t, car ? K_TEXT : K_DIM);
        if (fr[k] <= 0.0f) {
            text_c(x + bw / 2, y0, &FONT_XS, "fix", K_DIM);
        } else {
            int r = (int)(fr[k] * 100.0f + 0.5f);
            char *e = num_s((uint32_t)(r / 100), t);
            if (r % 100) {
                *e++ = '.';
                *e++ = (char)('0' + r % 100 / 10);
                if (r % 10)
                    *e++ = (char)('0' + r % 10);
                *e = 0;
            }
            text_c(x + bw / 2, y0, &FONT_XS, t, K_DIM);
        }
    }
    num_s(sh >> 8, s_cat(t, "alg "));
    text_c(x0 + w / 2, top + hb + 13, &FONT_XS, t, K_DIM);
}
/* cane: the model's instrument. pluck: a string bent at color's place, swinging (longer at a higher timbre); bow:
 * the string and the bow across it at color's place, heavier with timbre; reed and flute: the tube and its
 * holes, the breath's specks at the mouth (fewer as timbre steadies it), the flute's embouchure at color; bell:
 * the bell and its rings (more as timbre lengthens them); drum: the head, its ripples; damp dims the ink */
static inline float pic_wrap(float x) { return x - fm_floorf(x); }
static void pic_cane(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    int md = p[TP_E1] < NCANE ? p[TP_E1] : 0;
    float tb = (float)p[TP_E2] / 127.0f, co = (float)p[TP_E3] / 127.0f, cy = (float)(y0 + h / 2);
    float xl = (float)(x0 + 8), xr = (float)(x0 + w - 8), xp = xl + (0.1f + 0.8f * co) * (xr - xl);
    uint16_t ink = p[TP_E4] > 64 ? K_DIM : K_NOW;
    uint32_t r = 77u ^ (f / 2);
    pen_t pn = {0};
    if (md <= 1) {                                   /* a string between its nut and its bridge */
        float a = (float)h * 0.3f * fm_sin_turns((float)f * 0.09f) * (md ? 0.25f : 0.3f + 0.7f * tb) * pic_lvl;
        cv_round(x0 + 2, (int32_t)cy - 8, 6, 16, 2, K_DIM);
        cv_round(x0 + w - 8, (int32_t)cy - 8, 6, 16, 2, K_DIM);
        pen_to(&pn, xl, cy, ink);
        if (md == 0) {
            pen_to(&pn, xp, cy - a, ink);
        } else {
            for (int k = 1; k <= 16; k++) {           /* the bowed string's swing, a lens */
                float t = (float)k / 16.0f;
                pen_to(&pn, xl + t * (xr - xl), cy - a * fm_sin_turns(t * 0.5f), ink);
            }
            cv_round((int32_t)xp - 2 - (int32_t)(tb * 3.0f), y0 + 4, 4 + (int32_t)(tb * 6.0f), h - 8, 3, K_DIM);
        }
        pen_to(&pn, xr, cy, ink);
    } else if (md <= 3) {                            /* a tube, its holes; the breath at its mouth */
        int32_t th = md == 2 ? 26 : 16, tx = x0 + 34, tw = w - 40;
        cv_frame(tx, (int32_t)cy - th / 2, tw, th, th / 2, ink, K_BG);
        for (int k = 0; k < 6; k++)
            cv_dotf((float)(tx + tw / 3 + k * (tw * 2 / 3 - 12) / 5), cy, md == 2 ? 3.0f : 2.2f, ink);
        if (md == 2) {                               /* the reed's mouthpiece */
            pen_to(&pn, (float)tx, cy - 9.0f, ink);
            pen_to(&pn, (float)(tx - 16), cy - 3.0f, ink);
            pen_to(&pn, (float)(tx - 16), cy + 3.0f, ink);
            pen_to(&pn, (float)tx, cy + 9.0f, ink);
        } else {                                     /* the embouchure, at color's place along the head */
            cv_round(tx + 6 + (int32_t)(co * 16.0f), (int32_t)cy - 4, 8, 8, 4, K_DIM);
        }
        for (int k = 0; k < 4 + (int)((1.0f - tb) * 20.0f); k++) {
            r = r * 1664525u + 1013904223u;
            cv_rect(x0 + 2 + (int32_t)((r >> 8) % 26u), (int32_t)cy - 10 + (int32_t)((r >> 20) % 20u), 2, 2, K_DIM);
        }
    } else if (md == 4) {                            /* the bell, its clapper swinging, its rings */
        float bx = (float)(x0 + w / 2), sw = 3.0f * fm_sin_turns((float)f * 0.05f);
        for (int k = 0; k <= 20; k++) {
            float t = (float)k / 20.0f, half = 8.0f + 26.0f * t * t * t + 6.0f * t;
            pen_to(&pn, bx - half, (float)(y0 + 10) + t * (float)(h - 26), ink);
        }
        pen_up(&pn);
        for (int k = 0; k <= 20; k++) {
            float t = (float)k / 20.0f, half = 8.0f + 26.0f * t * t * t + 6.0f * t;
            pen_to(&pn, bx + half, (float)(y0 + 10) + t * (float)(h - 26), ink);
        }
        cv_line(x0 + w / 2 - 40, y0 + h - 16, x0 + w / 2 + 40, y0 + h - 16, ink);
        cv_dotf(bx + sw, (float)(y0 + h - 10), 3.5f, K_DIM);
        for (int k = 0; k < 1 + (int)(tb * 4.0f); k++) {
            float rr = 46.0f + (float)((int)(f * 2u + (uint32_t)k * 9u) % 36);
            cv_rect((int32_t)(bx + rr), y0 + h / 2 - 4, 1, 8, K_FAINT);
            cv_rect((int32_t)(bx - rr), y0 + h / 2 - 4, 1, 8, K_FAINT);
        }
    } else {                                         /* the drum: its head, the ripples a strike sends */
        float dx = (float)(x0 + w / 2), dy = (float)(y0 + 26), ex = 60.0f, ey = 12.0f;
        for (int k = 0; k <= 32; k++)
            pen_to(&pn, dx + ex * fm_sin_turns((float)k / 32.0f + 0.25f), dy + ey * fm_sin_turns((float)k / 32.0f), ink);
        cv_line((int32_t)(dx - ex), (int32_t)dy, (int32_t)(dx - ex + 6), y0 + h - 6, ink);
        cv_line((int32_t)(dx + ex), (int32_t)dy, (int32_t)(dx + ex - 6), y0 + h - 6, ink);
        cv_line((int32_t)(dx - ex + 6), y0 + h - 6, (int32_t)(dx + ex - 6), y0 + h - 6, ink);
        {
            float g = (float)(f % 24u) / 24.0f;
            pen_up(&pn);
            for (int k = 0; k <= 24; k++)
                pen_to(&pn, dx + g * ex * fm_sin_turns((float)k / 24.0f + 0.25f), dy + g * ey * fm_sin_turns((float)k / 24.0f),
                       co > 0.5f ? K_DIM : K_FAINT);
        }
    }
}
/* voile: the voice's spectrum: its formants as peaks over the note's harmonics (vosim: timbre's and color's;
 * vowel and choir: the vowel's along timbre, color moving them; whisper: two, sharper with timbre, apart by
 * color), the breath as specks under them */
static void pic_voile(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    int md = p[TP_E1] < NVOILE ? p[TP_E1] : 0, np = md == 0 || md == 3 ? 2 : md == 1 ? 3 : 5;
    float tb = (float)p[TP_E2] / 127.0f, co = (float)p[TP_E3] / 127.0f, cx[5], wd, base = (float)(y0 + h - 4);
    uint32_t r = 31u ^ (f / 3);
    pen_t pn = {0};
    if (md == 0) {
        cx[0] = tb;
        cx[1] = co;
    } else if (md == 3) {
        cx[0] = 0.3f;
        cx[1] = fm_clampf(0.3f + (co - 0.5f) * 0.9f, 0.02f, 0.98f);
    } else {
        float sh = 0.8f + 0.4f * co;
        for (int k = 0; k < np; k++)
            cx[k] = fm_minf((0.08f + 0.19f * (float)k + 0.08f * fm_sin_turns(tb * 0.8f + (float)k * 0.31f)) * sh, 0.97f);
    }
    wd = md == 3 ? 0.012f + (1.0f - tb) * 0.05f : 0.035f;
    if (md != 3)
        for (int32_t x = 6; x < w; x += 12)          /* the harmonics */
            cv_rect(x0 + x, y0 + 30, 1, h - 34, K_PANEL2);
    for (int32_t x = 0; x <= w; x += 2) {
        float t = (float)x / (float)w, y = 0.0f;
        for (int k = 0; k < np; k++) {
            float d = (t - cx[k]) / wd;
            y += fm_expf(-d * d) / (1.0f + 0.5f * (float)k);
        }
        pen_to(&pn, (float)(x0 + x), base - fm_minf(y, 1.2f) * (float)(h - 14), K_NOW);
    }
    for (int k = 0; k < p[TP_E4] / 3; k++) {
        r = r * 1664525u + 1013904223u;
        cv_rect(x0 + (int32_t)((r >> 8) % (uint32_t)w), y0 + h - 4 - (int32_t)((r >> 20) % 24u), 2, 2, K_DIM);
    }
}
/* the sample engine: the sample's waveform (each column its lowest and highest), the region that plays bright,
 * the rest faint, the loop's ends marked; its name, root and the mode above */
static int8_t smp_col_lo[200], smp_col_hi[200];
static int smp_col_for = -1;
static uint32_t smp_col_bank;
static void smp_columns(int idx, const smp_t *sm, int w)
{
    smp_cache_t c;
    uint32_t bank = (uint32_t)smp_user_count() << 16 ^ smp_user_bytes();
    if (idx == smp_col_for && bank == smp_col_bank)
        return;
    smp_col_for = idx;
    smp_col_bank = bank;
    smp_cache_reset(&c);
    for (int x = 0; x < w; x++) {
        int32_t i0 = (int32_t)((uint32_t)x * sm->n / (uint32_t)w), i1 = (int32_t)((uint32_t)(x + 1) * sm->n / (uint32_t)w);
        float lo = 0.0f, hi = 0.0f;
        for (int32_t i = i0; i < i1 || i == i0; i++) {
            float v = smp_one(&c, sm, i);
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
        smp_col_lo[x] = (int8_t)(lo * 127.0f);
        smp_col_hi[x] = (int8_t)(hi * 127.0f);
    }
}
/* what an empty sample's picture says: a moved factory sample (a break since 0.7, the rest on the FM-1 since 0.8:
 * the installer puts them in the bank) is installed from the samples page */
static const char *smp_missing(int idx)
{
    return idx >= smp_factory() ? "empty: the samples page fills it"
         : idx >= SMP_BREAK ? "install the breaks: samples page" : "install the sounds: samples page";
}
static void pic_sample(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p)
{
    int idx = p[TP_E1] < smp_slots() ? p[TP_E1] : smp_slots() - 1, mode = p[TP_E4] % NSM;
    const smp_t *sm = smp_get(idx);
    int32_t wy = y0 + 20, wh = h - 22, cy = wy + wh / 2;
    char t[40], *e;
    static const char *const MODE_ARROW[NSM] = {"once", "loop", "backwards", "forth and back"};
    if (!sm) {
        text_c(x0 + w / 2, cy - 16, &FONT_S, smp_name(idx), K_DIM);
        text_c(x0 + w / 2, cy + 4, &FONT_XS, smp_missing(idx), K_DIM);
        return;
    }
    e = s_cat(t, sm->name);
    e = s_cat(e, ", root ");
    e = note_name(sm->root, e);
    text_fit(x0, y0 + 2, &FONT_XS, t, w - 70, K_TEXT);
    text_r(x0 + w, y0 + 2, &FONT_XS, MODE_ARROW[mode], K_DIM);
    smp_columns(idx, sm, w > 200 ? 200 : w);
    {
        float n = (float)sm->n, s0 = (float)p[TP_E2] * (1.0f / 127.0f), s1;
        int32_t xa, xb, la = -1, lb = -1;
        s0 = (s0 > 0.99f ? 0.99f : s0) * n;
        s1 = s0 + (n - s0) * (float)p[TP_E3] * (1.0f / 127.0f);
        if (s1 < s0 + 32.0f)
            s1 = s0 + 32.0f;
        xa = (int32_t)(s0 * (float)w / n);
        xb = (int32_t)(s1 * (float)w / n);
        if ((mode == SM_LOOP || mode == SM_PINGPONG) && sm->le > sm->ls && (float)sm->ls >= s0 && (float)sm->le <= s1) {
            la = (int32_t)((float)sm->ls * (float)w / n);
            lb = (int32_t)((float)sm->le * (float)w / n);
        }
        if ((mode == SM_LOOP || mode == SM_PINGPONG) && (p[TP_X1] || p[TP_X2])) {   /* the loop page's (synth.c smp_prep) */
            float ls = s0 + (s1 - s0 - 32.0f) * (float)p[TP_X1] * (1.0f / 127.0f), le;
            if (p[TP_X2])
                le = ls + (s1 - ls) * (float)p[TP_X2] * (1.0f / 127.0f);
            else if (sm->le > sm->ls && (float)sm->ls >= ls && (float)sm->le <= s1)
                le = (float)sm->le;
            else
                le = s1;
            if (le < ls + 32.0f)
                le = ls + 32.0f;
            la = (int32_t)(ls * (float)w / n);
            lb = (int32_t)(le * (float)w / n);
        }
        cv_rect(x0, cy, w, 1, K_LINE);
        if (xb > xa)
            cv_rect(x0 + xa, wy, xb - xa, wh, K_TINT);
        for (int32_t x = 0; x < w && x < 200; x++) {
            int32_t yl = cy - smp_col_hi[x] * (wh / 2 - 1) / 127, yh = cy - smp_col_lo[x] * (wh / 2 - 1) / 127;
            cv_rect(x0 + x, yl, 1, yh - yl + 1, x >= xa && x < xb ? K_NOW : K_FAINT);
        }
        if (la >= 0) {
            cv_rect(x0 + la, wy, 1, wh, K_TEXT);
            cv_rect(x0 + lb - 1, wy, 1, wh, K_TEXT);
        }
        if (mode == SM_REVERSE)                      /* where it starts: the region's end */
            cv_round(x0 + xb - 3, wy, 6, 6, 3, K_TEXT);
        else
            cv_round(x0 + xa - 3 < x0 ? x0 : x0 + xa - 3, wy, 6, 6, 3, K_TEXT);
    }
}

/* the slice engine: the loop's waveform cut by its slice lines, each slice's gated part drawn and what the gate
 * leaves out faint; the slice playing tinted and bright, a line where it plays; a dot on slice 1 (the root's).
 * Above: the loop's name and bars (or its own speed), the count or the slice playing */
static void pic_slice(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, int trk)
{
    int idx = p[TP_E1] < smp_slots() ? p[TP_E1] : smp_slots() - 1, ns = sl_count(p[TP_E2]), sl = -1, on;
    const smp_t *sm = smp_get(idx);
    int32_t wy = y0 + 20, wh = h - 22, cy = wy + wh / 2, pos = 0, px = -1;
    int32_t gate = (p[TP_E4] > 127 ? 127 : p[TP_E4]) * 1000 / 127;
    char t[40], *e;
    if (gate < 20)
        gate = 20;                                   /* (as the engine: 2 % at least) */
    if (w > 200)
        w = 200;
    if (!sm) {
        text_c(x0 + w / 2, cy - 16, &FONT_S, smp_name(idx), K_DIM);
        text_c(x0 + w / 2, cy + 4, &FONT_XS, smp_missing(idx), K_DIM);
        return;
    }
    e = s_cat(t, sm->name);
    if (sm->bars) {
        e = num_s(sm->bars, s_cat(e, ", "));
        e = s_cat(e, sm->bars > 1 ? " bars" : " bar");
    } else {
        e = s_cat(e, ", own speed");
    }
    text_fit(x0, y0 + 2, &FONT_XS, t, w - 76, K_TEXT);
    on = engine_slice_now(trk, &sl, &pos) && sl >= 0 && sl < ns;
    if (on) {
        e = num_s((uint32_t)sl + 1u, s_cat(t, "slice "));
        num_s((uint32_t)ns, s_cat(e, " of "));
        px = (int32_t)((float)pos * (float)w / (float)sm->n);
    } else {
        s_cat(num_s((uint32_t)ns, t), " slices");
    }
    text_r(x0 + w, y0 + 2, &FONT_XS, t, on ? K_TEXT : K_DIM);
    smp_columns(idx, sm, w);
    if (on)
        cv_rect(x0 + sl * w / ns, wy, (sl + 1) * w / ns - sl * w / ns, wh, K_TINT);
    cv_rect(x0, cy, w, 1, K_LINE);
    for (int32_t x = 0; x < w; x++) {
        int k = x * ns / w;
        int32_t a = k * w / ns, b = (k + 1) * w / ns, in = (x - a) * 1000 < gate * (b - a);
        int32_t yl = cy - smp_col_hi[x] * (wh / 2 - 1) / 127, yh = cy - smp_col_lo[x] * (wh / 2 - 1) / 127;
        cv_rect(x0 + x, yl, 1, yh - yl + 1, !in ? K_FAINT : on && k == sl ? K_NOW : K_DIM);
    }
    for (int k = 1; k < ns; k++) {                   /* the cuts: a gap through the wave, a tick above and below */
        cv_rect(x0 + k * w / ns, wy, 1, wh, K_BG);
        cv_rect(x0 + k * w / ns, wy, 1, 3, K_LINE);
        cv_rect(x0 + k * w / ns, wy + wh - 3, 1, 3, K_LINE);
    }
    if (px >= 0 && px < w)
        cv_rect(x0 + px, wy, 1, wh, K_TEXT);
    cv_round(x0, wy, 6, 6, 3, K_TEXT);              /* slice 1 */
}

/* the drumline: eleven pads, each key's model, the shown one ringed, hits flashing */
/* a kit's keys as the FM-1's own: its 11 black keys above, its 16 white ones below (both play the key's sound: black
 * k and white k sound k + 1, white 12-16 none), each sound's model written up the key; the key shown lit, a hit
 * flashing */
static const char *const KIT_KEY_NM[] = {"kick", "snare", "hat", "clap", "shaker", "tamb", "string", "conga", "tom", "fm",
                                         "sample", "x kick", "x snare", "x hat", "x clap", "x tom", "x rim", "x fm",
                                         "x noise", "clang", "sophie", "909 kick", "909 snr", "909 tom", "909 rim",
                                         "909 clap", "909 hat", "909 open", "909 ride", "909 crsh"};
_Static_assert(sizeof KIT_KEY_NM / sizeof KIT_KEY_NM[0] == NDM, "a key name for each model");
static void pic_kitkeys(int32_t x0, int32_t y0, int32_t h, const uint8_t *p)
{
    const int32_t pitch = 14, kw = 13, bh = (h - 4) * 9 / 20, wy = y0 + bh + 4, wh = h - bh - 4;
    for (int k = 0; k < DL_NSOUND; k++) {            /* the black keys: at their places between the white ones */
        int32_t wl = 0, x;
        while (wl < 16 && WHITE_K[wl] < BLACK_K[k])
            wl++;
        x = x0 + wl * pitch - pitch / 2;
        {
            int on = k == ui.dsound && ui.page != P_SOUND, hit = eng_drum_hit[k] > 40;   /* (Sound: no key picked) */
            uint16_t fill = hit ? K_NOW : on ? K_TEXT : K_LINE;
            cv_round(x - kw / 2, y0, kw, bh, 4, fill);
            text_up(x - 1, y0 + bh - 4, &FONT_XS, KIT_KEY_NM[p[TP_DRUM(k, DP_MODEL)] % NDM], bh - 8, on || hit ? K_BG : K_TEXT);
        }
    }
    for (int i = 0; i < 16; i++) {                   /* the white keys: 1-11 the sounds, 12-16 none */
        int32_t x = x0 + i * pitch;
        if (i >= DL_NSOUND) {
            cv_frame(x, wy, kw, wh, 4, K_PANEL, K_BG);
            continue;
        }
        {
            int on = i == ui.dsound && ui.page != P_SOUND, hit = eng_drum_hit[i] > 40;
            cv_round(x, wy, kw, wh, 4, hit ? K_NOW : on ? K_TEXT : K_PANEL2);
            text_up(x + kw / 2 - 1, wy + wh - 4, &FONT_XS, KIT_KEY_NM[p[TP_DRUM(i, DP_MODEL)] % NDM], wh - 8,
                    on || hit ? K_BG : K_TEXT);
        }
    }
}
static void pic_drumline(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p, uint32_t f)
{
    int32_t pw = w / 6, ph = h / 2;
    (void)f;
    for (int k = 0; k < DL_NSOUND; k++) {
        int32_t x = x0 + (k % 6) * pw + 2, y = y0 + (k / 6) * ph + 2, hit = eng_drum_hit[k];
        static const char *const PAD[] = {"kick", "snare", "hat", "clap", "shakr", "tamb", "strng", "cong", "tom", "fm",
                                             "smpl", "xkick", "xsnr", "xhat", "xclap", "xtom", "xrim", "xfm",
                                             "xnois", "clang", "sophi", "9kick", "9snr", "9tom", "9rim", "9clap",
                                             "9hat", "9open", "9ride", "9crsh"};
        static const char *const PAD4[] = {"kick", "snr", "hat", "clap", "shk", "tmb", "strg", "cga", "tom", "fm",
                                              "smp", "xkck", "xsnr", "xhat", "xclp", "xtom", "xrim", "xfm",
                                              "xnoi", "clng", "soph", "9kck", "9snr", "9tom", "9rim", "9clp",
                                              "9hat", "9opn", "9rid", "9crs"};   /* (large type: four letters at most) */
        _Static_assert(sizeof PAD / sizeof PAD[0] == NDM && sizeof PAD4 / sizeof PAD4[0] == NDM, "a pad name for each model");
        const char *nm = (LARGE ? PAD4 : PAD)[p[TP_DRUM(k, DP_MODEL)] % NDM];
        char t[4];
        cv_round(x, y, pw - 4, ph - 4, 4, hit > 40 ? K_NOW : k == ui.dsound ? K_PANEL2 : K_PANEL);
        if (k == ui.dsound)
            cv_frame(x, y, pw - 4, ph - 4, 4, K_SEL, hit > 40 ? K_NOW : K_PANEL2);
        if (LARGE) {                                 /* large type: the name alone, the pads in the black keys' order */
            const felucca_font_t *pf = text_w(&FONT_XS, nm) <= pw - 8 ? &FONT_XS : &LFONT_S;   /* (2 px each side) */
            text_c(x + (pw - 4) / 2, cap_y(y, ph - 4, pf), pf, nm, hit > 40 ? K_BG : K_TEXT);
            continue;
        }
        {
            int32_t tw = text_w(&FONT_XS, nm);
            text_fit(tw <= pw - 9 ? x + (pw - 4 - tw) / 2 : x + 3, y + (ph - 4) / 2 - 6, &FONT_XS, nm, pw - 9,
                     hit > 40 ? K_BG : K_TEXT);
        }
        num_s((uint32_t)k + 1u, t);
        cv_text(x + 3, y, &FONT_XS, t, hit > 40 ? K_BG : K_FAINT);
    }
}
static void pic_clock(int trk)                       /* (the clock eases out: its speed follows the sound up at once and
                                                      * down over ~half a second, so a picture slows to rest, not stops) */
{
    static uint32_t last;
    static float ft, spd;
    static int shown = -1;
    float q = (float)ui_peak[trk] * (1.0f / 16383.5f);   /* (meters_take's) */
    if (trk != shown) {                              /* another track: its own level and speed, not the last one's fade */
        shown = trk;
        pic_lvl = 0.0f;
        spd = q > 0.005f ? 1.0f : 0.0f;
    }
    pic_lvl = fm_maxf(fm_minf(q * 2.0f, 1.0f), pic_lvl * 0.86f);
    if (pic_lvl < 0.01f)
        pic_lvl = 0.0f;
    spd += ((pic_lvl > 0.0f ? 1.0f : 0.0f) - spd) * (pic_lvl > 0.0f ? 0.5f : 0.06f);
    if (spd < 0.02f && pic_lvl <= 0.0f)
        spd = 0.0f;
    ft += spd * (float)(ui.frame - last);
    if (ft >= 16777216.0f)                           /* (a float counts whole frames exactly to 2^24) */
        ft -= 16777216.0f;
    pic_f = (uint32_t)ft;
    last = ui.frame;
}
/* a track's parameters as they sound now: its own, a lock's or a motion's value over each (engine_live): what the
 * pages' pictures draw, so a recorded motion moves them as it plays back (one buffer: one track at a time) */
static const uint8_t *par_now(int trk)
{
    static uint8_t now[NTP];
    const uint8_t *par = proj.trk[trk].par;
    for (int i = 0; i < NTP; i++) {
        int lv = engine_live(trk, i);
        now[i] = lv >= 0 ? (uint8_t)lv : par[i];
    }
    return now;
}
/* the MIDI engine: a MIDI port in the middle, lit as a note goes out; its eight knobs' values as thin bars either
 * side, four and four, each with its CC under it, the page's four bright */
static void pic_midi(int32_t x0, int32_t y0, const uint8_t *p, int second, int hit)
{
    static const int8_t PIN[5][2] = {{-13, 0}, {-9, -9}, {0, -13}, {9, -9}, {13, 0}};   /* DIN-5, 180 degrees */
    int32_t cx = 120, cy = y0 + 30;
    char t[8];
    for (int k = 0; k < 8; k++) {
        int v = p[k < 4 ? TP_E1 + k : TP_X1 + k - 4], hb = 1 + v * 55 / 127, on = (k >= 4) == (second != 0);
        int32_t x = k < 4 ? x0 + k * 20 : 2 * cx - 4 - x0 - (7 - k) * 20;   /* (the right four: the left's mirror) */
        cv_round(x, y0, 4, 56, 2, K_LINE);
        cv_round(x, y0 + 56 - hb, 4, hb, 2, on ? K_NOW : K_FAINT);
        num_s(p[midi_cc_par(k)] % NMIDI_CC, t);
        text_c(x + 2, y0 + 62, &FONT_XS, t, on ? K_TEXT : K_DIM);
    }
    cv_round(cx - 25, cy - 25, 50, 50, 25, hit > 40 ? K_NOW : K_LINE);
    cv_round(cx - 21, cy - 21, 42, 42, 21, hit > 40 ? K_NOW : K_BG);
    cv_round(cx - 3, cy + 18, 6, 5, 1, hit > 40 ? K_BG : K_LINE);   /* the key */
    for (int i = 0; i < 5; i++)
        cv_round(cx + PIN[i][0] - 2, cy + PIN[i][1] - 2, 5, 5, 2, hit > 40 ? K_BG : K_TEXT);
}
/* the track's factory preset by its name (its engine's): its role, and whether any of its sound has been turned since
 * (*edited); -1 none (a user preset, a kit, MIDI) */
static int preset_of_track(int trk, int eg, int *edited)
{
    const uint8_t *tp = proj.trk[trk].par;
    const char *nm = proj.trk[trk].name;
    *edited = 0;
    for (int i = 0; i < NPRESETS; i++) {
        const char *a = PRESETS[i].name;
        int j = 0;
        if (PRESETS[i].par[TP_ENGINE] != eg)
            continue;
        while (j < NAME_LEN && a[j] && a[j] == nm[j])
            j++;
        if (!(j == NAME_LEN || (!a[j] && !nm[j])))
            continue;
        for (int q = 0; q < NTP_SOUND; q++)          /* (its fine tune: set on loading, not the preset's) */
            if (q != TP_O2FINE && tp[q] != PRESETS[i].par[q])
                *edited = 1;
        return PRESETS[i].role;
    }
    return -1;
}
static void draw_engine(void)
{
    int trk = sel_trk(), eg = proj.trk[trk].par[TP_ENGINE] % NENGINE;
    const uint8_t *p = par_now(trk);
    uint32_t h;
    pic_clock(trk);
    h = hash_u(hash_u(2166136261u, 0xE0u ^ (uint32_t)ui.page << 8), (uint32_t)trk | (uint32_t)eg << 4 | (uint32_t)ui.dsound << 8 |
                                          (eg == EG_SAMPLE || eg == EG_SLICE ? 0u : (pic_f / 2) << 12));
    h = hash_u(h, (uint32_t)(pic_lvl * 32.0f));
    for (int i = 0; i < 4; i++)
        h = hash_u(h, p[TP_E1 + i]);
    if (eg == EG_ACID)                               /* (its picture draws its filter page too) */
        h = hash_u(h, (uint32_t)p[TP_CUT] | (uint32_t)p[TP_RES] << 8 | (uint32_t)p[TP_FENV] << 16 | (uint32_t)p[TP_D] << 24);
    if (eg == EG_MIDI) {                             /* (the second page's values, the eight CCs, which page; a note
                                                      * out: the port lit, easing out) */
        eng_midi_hit[trk] = (uint8_t)(eng_midi_hit[trk] > 20 ? eng_midi_hit[trk] - 20 : 0);
        h = hash_u(h, eng_midi_hit[trk] > 40);
    }
    if (eg == EG_MIDI)
        for (int k = 0; k < 8; k++)
            h = hash_u(h, (uint32_t)p[k < 4 ? TP_E1 + k : TP_X1 + k - 4] | (uint32_t)p[midi_cc_par(k)] << 8 |
                              (uint32_t)ui.page << 16);
    if (eg == EG_SAMPLE || eg == EG_SLICE)           /* (the bank: an upload changes what the picture shows) */
        h = hash_u(h, (uint32_t)smp_user_count() << 16 ^ smp_user_bytes());
    if (eg == EG_SAMPLE)                             /* (its loop page's knobs mark the loop) */
        h = hash_u(h, (uint32_t)p[TP_X1] | (uint32_t)p[TP_X2] << 8 | (uint32_t)ui.page << 16);
    if (eg == EG_SLICE) {                            /* the slice playing and where (a column of the picture) */
        int sl;
        int32_t pos;
        const smp_t *sm = smp_get(p[TP_E1]);
        if (engine_slice_now(trk, &sl, &pos) && sm)
            h = hash_u(h, (uint32_t)(sl + 1) | (uint32_t)((float)pos * 200.0f / (float)sm->n) << 8);
    }
    if (eg == EG_DRUMLINE)
        for (int k = 0; k < DL_NSOUND; k++) {
            eng_drum_hit[k] = (uint8_t)(eng_drum_hit[k] > 10 ? eng_drum_hit[k] - 10 : 0);   /* the flash eases out */
            h = hash_u(h, p[TP_DRUM(k, DP_MODEL)] | (uint32_t)eng_drum_hit[k] << 8);
        }
    h = hash_s(h, proj.trk[trk].name);
    {
        int ed;
        h = hash_u(h, (uint32_t)(preset_of_track(trk, eg, &ed) + 2) | (uint32_t)ed << 8);   /* (", edited") */
    }
    if (!begin_main(h))
        return;
    cv_text(10, 2, &FONT_B, EG_NAME[eg], K_TEXT);
    if (eg == EG_MIDI) {                             /* where its notes and CCs go */
        char ch[16];
        num_s((uint32_t)trk + 1u, s_cat(ch, "channel "));
        cv_text(60, 6, &FONT_S, ch, K_DIM);
    }
    {
        char nm[NAME_LEN + 1];
        for (int i = 0; i < NAME_LEN; i++)
            nm[i] = proj.trk[trk].name[i];
        nm[NAME_LEN] = 0;
        if (nm[0]) {                                 /* Instrument: a factory preset's role first, "pluck: marimba";
                                                      * a sound turned since: ", edited" */
            char rn[NAME_LEN + 32], *e = rn;
            int ed, role = preset_of_track(trk, eg, &ed);
            if (role >= 0 && role < NRL && ui.page == P_SOUND)
                e = s_cat(s_cat(e, RL_NAME[role]), ": ");
            e = s_cat(e, nm);
            if (ed)
                s_cat(e, ", edited");
            text_r(230, text_w(&FONT_S, rn) <= 150 ? 3 : 5, text_w(&FONT_S, rn) <= 150 ? &FONT_S : &FONT_XS, rn, K_DIM);
        }
    }
    switch (eg) {
    case EG_JACQUARD: pic_wave(20, 24, 200, PIC_H, p, pic_f); break;
    case EG_RAYON: pic_rayon(20, 24, 200, PIC_H, p, pic_f); break;
    case EG_BELLOWS: pic_organ(20, 24, 200, PIC_H, p, pic_f); break;
    case EG_SAMPLE: pic_sample(20, 24, 200, PIC_H, p); break;
    case EG_SLICE: pic_slice(20, 24, 200, PIC_H, p, trk); break;
    case EG_CANE: pic_cane(20, 24, 200, PIC_H, p, pic_f); break;
    case EG_VOILE: pic_voile(20, 24, 200, PIC_H, p, pic_f); break;
    case EG_KNIT: pic_knit(20, 24, 200, PIC_H, p, pic_f); break;
    case EG_MIDI: pic_midi(24, 30, p, ui.page == P_SUB, eng_midi_hit[trk]); break;
    case EG_ACID: pic_acid(20, 24, 200, PIC_H, p); break;
    case EG_FM6: pic_fm6(20, 24, 200, PIC_H, p, pic_f); break;
    default:                                         /* the kit (large type: the pads fill the band, 4 px in) */
        if (LARGE)
            pic_drumline(2, 26, 236, MAIN_H - 26, p, pic_f);
        else
            pic_kitkeys(8, 26, 92, p);                /* (the FM-1's keys, each sound up its key) */
        break;
    }
    cv_blit(0, MAIN_Y);
}

/* the aux tracks' pages */
/* a page's title (FONT_B) and the line that says what it does: today under it; large type, right-aligned on the title's
 * line when it fits there (else under it). Returns the y under them */
static int32_t title_sub(const char *title, const char *sub, uint16_t sc)
{
    int32_t tw = cv_text(12, LY(4, cap_y(0, 26, &FONT_B)), &FONT_B, title, K_TEXT);
    if (!LARGE) {
        cv_text(12, 24, F_CAP, sub, sc);
        return 40;
    }
    if (tw + 10 + text_w(F_CAP, sub) <= 230) {
        text_r(230, cap_y(0, 26, F_CAP), F_CAP, sub, sc);
        return 28;
    }
    cv_text(12, 25, F_CAP, sub, sc);
    return 40;
}
static void draw_fxtrack(int trk)                    /* AUX_FX1 / AUX_FX2: the effect and a picture of it */
{
    int pick = fx_pick_of(trk), type = fx_pick_type(pick);
    uint32_t h = hash_u(hash_u(2166136261u, 0xF0u), (uint32_t)trk | (uint32_t)pick << 4 | (ui.frame / 3) << 8 |
                                          (uint32_t)ui.last_inst << 24);
    char t[48];
    if (!begin_main(h))
        return;
    cv_text(12, 4, &FONT_L, FXT_NAME[type], K_TEXT);
    if (type == FXT_REVERB)                          /* the reverb's mode under the description (two rows of knobs:
                                                      * in its place) */
        cv_text(12, TWO_ROWS ? 40 : 58, &FONT_S, fx_pick_name(pick), K_NOW);
    s_cat(s_cat(t, trk == AUX_FX1 ? "send effect I, keys play " : "send effect II, keys play "), TRACK_NAME[inst_trk()]);
    if (!TWO_ROWS || type != FXT_REVERB)
        cv_text(12, 40, &FONT_XS, t, K_DIM);
    {
        int32_t x0 = 130, y0 = TWO_ROWS ? 6 : 60, w = 100;
        uint32_t f = ui.frame;
        switch (type) {
        case FXT_CHORUS: {
            pen_t p0 = {0}, p1 = {0};
            for (int32_t x = 0; x <= w; x++) {
                float t = (float)x / 192.0f + (float)f / 96.0f;
                pen_to(&p1, (float)(x0 + x), (float)(y0 + 20) + 10.0f * fm_sin_turns(t + 0.16f), K_DIM);
                pen_to(&p0, (float)(x0 + x), (float)(y0 + 20) + 10.0f * fm_sin_turns(t), K_NOW);
            }
            break;
        }
        case FXT_DELAY:
            for (int k = 0; k < 5; k++)
                cv_round(x0 + k * 20, y0 + 30 - (30 >> k), 10, 30 >> k, 2, k ? K_DIM : K_NOW);
            break;
        case FXT_LOFI:
            for (int32_t x = 0; x < w; x += 8)
                cv_rect(x0 + x, y0 + 20 - sin100((uint32_t)(x / 8)) * 16 / 100, 8, 3, K_NOW);
            break;
        case FXT_PHASER:
            for (int k = 0; k < 4; k++) {
                int32_t x = x0 + 10 + k * 24 + sin100(f / 3 + (uint32_t)k * 8) * 6 / 100;
                cv_round(x, y0, 6, 40, 3, k & 1 ? K_DIM : K_NOW);
            }
            break;
        default:
            for (int k = 0; k < 6; k++) {                /* rings spreading out, fainter as they go */
                float rr = 8.0f + (float)k * 7.0f;
                pen_t pn = {0};
                for (int i = 0; i <= 48; i++) {
                    float t = (float)i / 48.0f;
                    pen_to(&pn, (float)(x0 + 50) + rr * fm_sin_turns(t + 0.25f), (float)(y0 + 20) + rr * 0.5f * fm_sin_turns(t),
                           k & 1 ? K_DIM : K_NOW);
                }
            }
            break;
        }
    }
    cv_blit(0, MAIN_Y);
}

static void draw_play(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    uint32_t h = hash_u(hash_u(2166136261u, 0x9Au), (uint32_t)trk | (uint32_t)p[TP_VMODE] << 4 | (uint32_t)eng_voices << 24);
    char t[40];
    if (!begin_main(h))
        return;
    const char *sub = p[TP_ENGINE] == EG_ACID ? "one voice, held notes slide" : p[TP_VMODE] % 3 == VM_POLY ? "up to 6 voices on the track"
                    : p[TP_VMODE] % 3 == VM_MONO ? "one voice, every key restarts it" : "one voice, held keys glide";
    int32_t ty;
    if (LARGE)                                       /* (large type: the line on the title's, right) */
        ty = title_sub(tp_info_par(TP_VMODE, p)->names[p[TP_VMODE] % 3], sub, K_DIM);
    else {
        cv_text(12, 6, &FONT_B, tp_info_par(TP_VMODE, p)->names[p[TP_VMODE] % 3], K_TEXT);
        cv_text(12, 26, F_CAP, sub, K_DIM);
        ty = 0;
    }
    for (int v = 0; v < NVOICE; v++)                 /* (large type: the dots as big as the line's room allows) */
        cv_round(12 + v * LY(13, 16), LY(50, ty + 8), LY(10, 13), LY(10, 13), 3, v < eng_voices ? K_NOW : K_LINE);
    num_s((uint32_t)eng_voices, s_cat(t, "voices sounding "));
    cv_text(12, LY(66, ty + 28), LY(F_CAP, &FONT_XS), t, K_DIM);
    cv_blit(0, MAIN_Y);
}
/* Play 2: the sound's octave, five places, the one now lit */
static void draw_play2(void)
{
    static const char *const WHAT[5] = {"two octaves down: a sub", "an octave down: a bass", "as played",
                                        "an octave up", "two octaves up"};
    int trk = sel_trk(), o = proj.trk[trk].par[TP_OCT] % 5;
    uint32_t h = hash_u(hash_u(2166136261u, 0x0Cu), (uint32_t)trk | (uint32_t)o << 4);
    if (!begin_main(h))
        return;
    cv_text(12, 6, &FONT_B, "octave", K_TEXT);
    cv_text(12, 26, &FONT_XS, WHAT[o], K_DIM);
    for (int i = 0; i < 5; i++) {
        static const char *const LAB[5] = {"-2", "-1", "0", "+1", "+2"};
        int x = 24 + i * 40;
        cv_round(x, 52, 32, 24, 5, i == o ? K_NOW : K_LINE);
        text_c(x + 16, 57, &FONT_XS, LAB[i], i == o ? K_BG : K_DIM);
    }
    cv_blit(0, MAIN_Y);
}
/* orbit's Sub page: the FM index from the note's start over two seconds (fall, floor), and how keyscale lowers it
 * up the keyboard (a second, fainter curve: two octaves up) */
static void draw_rayon_fall(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int fl = p[TP_X1], fo = p[TP_X2], ks = p[TP_X3];
    uint32_t h = hash_u(hash_u(2166136261u, 0x0Fu), (uint32_t)trk | (uint32_t)fl << 4 | (uint32_t)fo << 12 |
                                                    (uint32_t)ks << 20);
    float tau = 0.02f * fm_exp2f((float)fl * (7.64f / 127.0f)), floor_ = (float)fo / 127.0f;
    float hi = fm_exp2f(-2.0f * (float)ks / 127.0f);
    int32_t x0 = 12, y0 = 40, w = 216, hh = 56;
    pen_t pa = {0}, pb = {0};
    if (!begin_main(h))
        return;
    cv_text(12, 6, &FONT_B, fl ? "the brightness falls" : "the brightness holds", K_TEXT);
    cv_text(12, 24, F_CAP, fl ? "from the note's start, over two seconds" : "fall at 0: the index as the knob sets it",
            K_DIM);
    cv_rect(x0, y0 + hh, w, 1, K_LINE);
    for (int i = 0; i <= w; i++) {
        float t = 2.0f * (float)i / (float)w, e = fl ? floor_ + (1.0f - floor_) * fm_expf(-t / tau) : 1.0f;
        pen_to(&pb, (float)(x0 + i), (float)(y0 + hh) - e * hi * (float)hh, K_FAINT);
        pen_to(&pa, (float)(x0 + i), (float)(y0 + hh) - e * (float)hh, K_NOW);
    }
    cv_blit(0, MAIN_Y);
}
/* knit's Sub page: its layers stacked, each as tall as its level: the wave (faint: the first page's), osc 2 at its
 * interval, the sub an octave down, the noise */
static void draw_knit_x(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int st = clampi((int)p[TP_X1] - 64, -24, 24);
    uint32_t h = hash_u(hash_u(2166136261u, 0xA4u), (uint32_t)trk | (uint32_t)p[TP_X1] << 4 | (uint32_t)p[TP_X2] << 12 |
                                                    (uint32_t)p[TP_X3] << 20);
    float wv = (float)p[TP_E1] / 127.0f, mix = wv < 0.5f ? wv * 2.0f : 1.0f, pw = wv < 0.5f ? 0.5f : 0.5f - (wv - 0.5f) * 0.8f;
    float ratio = fm_exp2f((float)st * (1.0f / 12.0f)), lv[4] = {1.0f, (float)p[TP_X2] / 127.0f, (float)p[TP_X3] / 127.0f,
                                                                   (float)p[TP_X4] / 127.0f};
    static const char *const NM[4] = {"wave", "osc 2", "sub", "noise"};
    uint32_t r = 12345u;
    char t[24];
    h = hash_u(h, p[TP_X4]);
    h = hash_u(h, p[TP_E1]);
    if (!begin_main(h))
        return;
    for (int l = 0; l < 4; l++) {
        pen_t pn = {0};
        float cy = (float)MY(14 + l * 26), amp = (float)MY(10) * lv[l];   /* (large type: the rows closer) */
        cv_text(8, (int32_t)cy - LY(6, 7), LY(&FONT_XS, F_CAP), NM[l], lv[l] > 0.0f ? K_DIM : K_FAINT);
        for (int32_t x = 0; x <= 170; x++) {
            float ph = (float)x / 170.0f * 3.0f * (l == 1 ? ratio : l == 2 ? 0.5f : 1.0f), fr = ph - fm_floorf(ph), y;
            if (l == 2)
                y = fm_sin_turns(ph);
            else if (l == 3)
                r = r * 1664525u + 1013904223u, y = (float)(int32_t)r * (1.0f / 2147483648.0f);
            else
                y = (1.0f - 2.0f * fr) + ((fr < pw ? 1.0f : -1.0f) - (1.0f - 2.0f * fr)) * mix;
            pen_to(&pn, (float)(56 + x), cy - y * amp, l == 0 ? K_FAINT : K_NOW);
        }
    }
    if (st)
        num_i(st, s_cat(t, st > 0 ? "osc 2 +" : "osc 2 ")), s_cat(t + s_len(t), " st");
    else
        s_cat(t, "osc 2 in unison");
    text_r(230, LY(100, 64), F_CAP, t, K_DIM);
    cv_blit(0, MAIN_Y);
}
/* acid's Sub page: its drive (TP_X1 amount, TP_X2 off / soft / rat; bass303.c drive_block) on two cycles of a sine,
 * the input faint and what comes out bright, each scaled to the picture's height (the shape, not the level) */
static void draw_acid_x(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int ty = p[TP_X2] % 3;
    float d = (float)p[TP_X1] / 127.0f, g = ty == 1 ? fm_exp2f(d * 24.0f * 0.166096405f) : 1.0f + d * 40.0f;
    float cy = (float)MY(54), amp = (float)MY(34), y[171], top = 0.0f;
    uint32_t h = hash_u(hash_u(2166136261u, 0xA7u), (uint32_t)trk | (uint32_t)p[TP_X1] << 4 | (uint32_t)ty << 12 |
                                                    (uint32_t)p[TP_X3] << 16);
    pen_t a = {0}, b = {0};
    char t[32];
    if (!begin_main(h))
        return;
    for (int x = 0; x <= 170; x++) {                 /* the curve, then its height to scale it to the picture */
        float v = fm_sin_turns((float)x / 85.0f), u = v * g;
        if (ty == 1)
            u = fm_tanhf(u + 0.15f) - 0.14888503f;   /* soft: tanh, a little asymmetric */
        else if (ty == 2) {
            float x2 = u * u, sq = fm_rsqrtf(1.0f + x2 * x2);
            u *= sq * fm_rsqrtf(sq);                 /* rat: x / (1 + x^4)^(1/4) */
        } else
            u = v;
        y[x] = u;
        top = fm_maxf(top, fm_fabsf(u));
    }
    cv_rect(56, (int32_t)cy, 171, 1, K_LINE);
    for (int x = 0; x <= 170; x++) {
        pen_to(&a, (float)(56 + x), cy - fm_sin_turns((float)x / 85.0f) * amp, K_FAINT);
        pen_to(&b, (float)(56 + x), cy - y[x] / (top > 0.0f ? top : 1.0f) * amp, ty && d > 0.0f ? K_NOW : K_DIM);
    }
    cv_text(8, MY(20), F_CAP, "in", K_FAINT);
    cv_text(8, MY(34), F_CAP, "out", ty && d > 0.0f ? K_NOW : K_DIM);
    if (!ty || d <= 0.0f)
        s_cat(t, "drive off");
    else
        num_i((int32_t)(d * 100.0f + 0.5f), s_cat(s_cat(s_cat(t, "drive "), ty == 1 ? "soft" : "rat"), " ")), s_cat(t + s_len(t), " %");
    cv_text(8, LY(100, 64), F_CAP, t, K_DIM);
    text_r(230, LY(100, 64), F_CAP, "shaper: the square's edge", K_FAINT);
    cv_blit(0, MAIN_Y);
}
/* the Sub page: the engine's second page of knobs (TP_X1..X4), knit's layers, rayon's fall or acid's drive */
static void draw_sub(void)
{
    int eg = proj.trk[sel_trk()].par[TP_ENGINE];
    if (eg == EG_RAYON)
        draw_rayon_fall();
    else if (eg == EG_ACID)
        draw_acid_x();
    else if (eg == EG_SAMPLE || eg == EG_MIDI || eg == EG_FM6)
        draw_engine();                           /* (the sample's loop page: the waveform, its loop marked; MIDI's
                                                  * knobs 5..8: its eight bars; fm6's operators: the algorithm and
                                                  * the ratios this page moves) */
    else
        draw_knit_x();
}
/* a drum key's own envelope: its lag (flat), the attack's rise, the hold, the decay's fall (or, off, the level
 * held to the right edge: the sound's own length rules), the key's colour under it */
static void draw_key_env(void)
{
    int trk = sel_trk(), key = ui.dsound % DL_NSOUND;
    const uint8_t *p = par_now(trk) + TP_DRUM(key, 0);
    uint32_t h = hash_u(hash_u(2166136261u, 0xE8u), (uint32_t)trk | (uint32_t)key << 4 | (uint32_t)p[DP_ATTACK] << 8 |
                                          (uint32_t)p[DP_HOLD] << 16 | (uint32_t)p[DP_DECAY] << 24);
    float x0 = 16.0f, w = 208.0f, hh = 84.0f, base = 16.0f + hh, x = x0, px[48], py[48];
    int n = 0, open = p[DP_DECAY] >= 127;
    pen_t pn = {0};
    char t[48];
    h = hash_u(h, p[DP_LAG] | (uint32_t)p[DP_MODEL] << 8);
    if (!begin_main(h))
        return;
    cv_rect(16, 16 + 84, 208, 1, K_LINE);
    px[n] = x, py[n++] = base;
    x += (float)p[DP_LAG] * 20.0f / 127.0f;          /* the lag */
    px[n] = x, py[n++] = base;
    {
        float a = p[DP_ATTACK] ? 2.0f + (float)p[DP_ATTACK] * 42.0f / 127.0f : 0.0f;
        for (int i = 1; i <= 8; i++)
            px[n] = x + a * (float)i / 8.0f, py[n++] = base - hh * (float)i / 8.0f;
        x += a;
    }
    x += (float)p[DP_HOLD] * 36.0f / 127.0f;         /* the hold */
    px[n] = x, py[n++] = base - hh;
    if (open) {
        px[n] = x0 + w, py[n++] = base - hh;
    } else {
        float d = 6.0f + (float)p[DP_DECAY] * 98.0f / 127.0f;
        for (int i = 1; i <= 24; i++) {
            float u = (float)i / 24.0f;
            px[n] = x + d * u, py[n++] = base - hh * ease_exp(u);
        }
    }
    for (int i = 1; i < n; i++)                      /* under the curve, the track's colour thinned */
        for (int32_t xi = f_floor(px[i - 1] + 0.5f); xi < f_floor(px[i] + 0.5f); xi++) {
            float u = px[i] > px[i - 1] ? (xi - px[i - 1]) / (px[i] - px[i - 1]) : 0.0f;
            int32_t yt = f_floor(py[i - 1] + (py[i] - py[i - 1]) * u + 1.5f);
            if (yt < (int32_t)base)
                cv_rect(xi, yt, 1, (int32_t)base - yt, K_TINT);
        }
    for (int i = 0; i < n; i++)
        pen_to(&pn, px[i], py[i], K_NOW);
    s_cat(s_cat(t, DL_SOUND_NAME[key]), open ? "'s envelope, decay off: its own length" : "'s envelope");
    text_fit(16, LY(16 + 84 + 3, MAIN_H - 15), F_CAP, t, 208, K_DIM);
    cv_blit(0, MAIN_Y);
}
/* a filter's response in dB at x px from its cutoff (an octave every 22 px): a resonant two-pole section,
 * squared for the 24 dB types; hp mirrors it, bp is its band-pass with the peak at unity */
static float filt_db(float dx, float q, int hp, int bp, int steep)
{
    float wn = fm_exp2f(dx / 22.0f), m2;
    if (hp)
        wn = 1.0f / wn;
    m2 = (1.0f - wn * wn) * (1.0f - wn * wn) + wn * wn / (q * q);   /* 1 / |H|^2 */
    if (bp)
        m2 = m2 * q * q / (wn * wn > 1e-6f ? wn * wn : 1e-6f);
    return -3.0103f * fm_log2f(m2 > 1e-6f ? m2 : 1e-6f) * (steep ? 2.0f : 1.0f);
}
/* the y of db on a filter picture: 0 dB sits 22 px under the top, -48 dB at the bottom; a peak eases into the top
 * rather than running into it (a resonant 24 dB filter reaches +30 dB: cut off flat, it would look square) */
static float filt_y(float db, int32_t y0, int32_t hh)
{
    float s = (float)(hh - 22) / 48.0f;
    if (db > 0.0f)
        return (float)y0 + 22.0f - 22.0f * (1.0f - fm_exp2f(-db * s * (1.0f / 22.0f) * 1.4427f));
    return (float)y0 + 22.0f - db * s;
}
/* a drum key's own filter: its response at the cutoff (bright), at where the envelope takes the cutoff
 * (faint), the cutoff's mark; off: a flat line */
static void draw_key_filter(void)
{
    int trk = sel_trk(), key = ui.dsound % DL_NSOUND;
    const uint8_t *p = par_now(trk) + TP_DRUM(key, 0);
    int ft = p[DP_FTYPE] % NDF;
    uint32_t h = hash_u(hash_u(2166136261u, 0xF2u), (uint32_t)trk | (uint32_t)key << 4 | (uint32_t)ft << 8 |
                                          (uint32_t)p[DP_CUT] << 12 | (uint32_t)p[DP_RES] << 20);
    int32_t x0 = 16, y0 = TWO_ROWS ? 4 : 12, w = 208, hh = TWO_ROWS ? MAIN_H - 22 : 84, fc = x0 + 10 + p[DP_CUT] * (w - 20) / 127;
    char t[48];
    h = hash_u(h, p[DP_FENV] | (uint32_t)p[DP_DRIVE] << 8);
    if (!begin_main(h))
        return;
    cv_rect(x0, y0 + hh, w, 1, K_LINE);
    if (ft == DF_OFF) {
        cv_rect(x0, y0 + 22, w, 2, K_DIM);
        s_cat(s_cat(t, DL_SOUND_NAME[key]), ": no filter, PRESET picks one");
        text_fit(x0, y0 + hh + 3, LY(&FONT_XS, F_CAP), t, w, K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    {
        float q = 0.7f + (float)p[DP_RES] * 6.0f / 127.0f, ys[209], ye[209];
        float reach = ((float)p[DP_FENV] - 64.0f) * (6.0f / 64.0f) * 22.0f;   /* the envelope's reach, px */
        int hp = ft == DF_HP, bp = ft == DF_BP;
        pen_t pn = {0}, pe = {0};
        for (int32_t x = 0; x <= w; x++) {
            float y = filt_y(filt_db((float)(x0 + x - fc), q, hp, bp, 0), y0, hh);
            float z = filt_y(filt_db((float)(x0 + x - fc) - reach, q, hp, bp, 0), y0, hh);
            ys[x] = y < (float)y0 ? (float)y0 : y > (float)(y0 + hh) ? (float)(y0 + hh) : y;
            ye[x] = z < (float)y0 ? (float)y0 : z > (float)(y0 + hh) ? (float)(y0 + hh) : z;
        }
        for (int32_t x = 0; x < w; x++) {
            int32_t yt = f_floor(ys[x] + 1.5f);
            if (yt < y0 + hh)
                cv_rect(x0 + x, yt, 1, y0 + hh - yt, K_TINT);
        }
        if (p[DP_FENV] != 64)
            for (int32_t x = 0; x <= w; x++)
                pen_to(&pe, (float)(x0 + x), ye[x], K_DIM);
        for (int32_t x = 0; x <= w; x++)
            pen_to(&pn, (float)(x0 + x), ys[x], K_NOW);
    }
    cv_rect(fc, y0, 1, hh, K_FAINT);
    {
        char *e = s_cat(s_cat(s_cat(t, DL_SOUND_NAME[key]), ": "), tp_info_par(TP_DRUM(key, DP_FTYPE), proj.trk[trk].par)->names[ft]);
        if (p[DP_DRIVE])
            e = s_cat(e, ", driven");
        if (p[DP_FENV] != 64)
            s_cat(e, p[DP_FENV] > 64 ? ", the envelope opens it" : ", the envelope closes it");
    }
    text_fit(x0, y0 + hh + 3, &FONT_XS, t, w, K_DIM);
    cv_blit(0, MAIN_Y);
}
static void draw_env(int filter)
{
    int trk = sel_trk(), b = filter ? TP_FA : TP_A, drum = is_drum(trk) && filter;
    const uint8_t *p = par_now(trk);
    uint32_t h = hash_u(hash_u(2166136261u, 0xE7u), (uint32_t)trk | (uint32_t)filter << 4 | (uint32_t)p[b] << 8 |
                                          (uint32_t)p[b + 1] << 16 | (uint32_t)p[b + 2] << 24);
    float x0 = 16.0f, y0 = 16.0f, w = 208.0f, hh = 84.0f, base = y0 + hh, x = x0, a, d, r, s;
    float px[64], py[64];
    int n = 0;
    pen_t pn = {0};
    h = hash_u(h, p[b + 3] | (uint32_t)drum << 8);
    if (is_acid(trk) && !filter) {                   /* the 303's: over 3 s, the filter's opening (its attack's rise,
                                                      * its decay), an accented note's dimmer, the held note's level */
        const float ta = 0.3f * fm_exp2f(p[TP_A] * (13.28771238f / 127.0f)), td = 200.0f * fm_exp2f(p[TP_D] * (3.321928095f / 127.0f));
        const float tc = 30.0f + p[TP_S] * (2970.0f / 127.0f), tl = 30.0f + p[TP_R] * (2970.0f / 127.0f);
        pen_t pa = {0}, pc = {0}, pl = {0};
        if (!begin_main(hash_u(h, 0xAC1Du)))
            return;
        cv_rect(16, 16 + 84, 208, 1, K_LINE);
        for (int32_t xi = 0; xi <= 208; xi++) {
            float ms = (float)xi * (3000.0f / 208.0f);
            float rise = 1.0f - fm_expf(-ms / ta), fl = rise * fm_expf(-ms / td), ac = fm_expf(-ms / tc);
            pen_to(&pl, x0 + (float)xi, base - hh * 0.9f * fm_expf(-ms / tl), K_LINE);
            pen_to(&pc, x0 + (float)xi, base - hh * ac * (1.0f - fm_expf(-ms / 15.0f)), K_DIM);
            if (xi)
                cv_rect((int32_t)x0 + xi, (int32_t)(base - hh * fl + 1.5f), 1, (int32_t)(hh * fl), K_TINT);
            pen_to(&pa, x0 + (float)xi, base - hh * fl, K_NOW);
        }
        cv_text(16, 16 + 84 + 3, &FONT_XS, "filter; dim: accented; line: the note's level", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    if (!begin_main(h))
        return;
    cv_rect(16, 16 + 84, 208, 1, K_LINE);
    /* the shape as points: each stage a curve (attack easing in, decay and release falling exponentially) */
    if (drum) {                                      /* lag (a delay), attack, then the hit's length */
        a = 2.0f + p[TP_A] * 40.0f / 127.0f;
        d = 4.0f + p[TP_D] * 40.0f / 127.0f;
        r = 20.0f + p[TP_R] * 100.0f / 127.0f;
        px[n] = x, py[n++] = base;
        x += a;
        px[n] = x, py[n++] = base;
        for (int i = 1; i <= 12; i++) {
            float t = i / 12.0f;
            px[n] = x + d * t, py[n++] = base - hh * (1.0f - (1.0f - t) * (1.0f - t));
        }
        x += d;
        for (int i = 1; i <= 24; i++) {
            float t = i / 24.0f;
            px[n] = x + r * t, py[n++] = base - hh * ease_exp(t);
        }
    } else {
        a = 4.0f + p[b] * 60.0f / 127.0f;
        d = 4.0f + p[b + 1] * 60.0f / 127.0f;
        r = 4.0f + p[b + 3] * 60.0f / 127.0f;
        s = p[b + 2] / 127.0f;
        px[n] = x, py[n++] = base;
        for (int i = 1; i <= 12; i++) {
            float t = i / 12.0f;
            px[n] = x + a * t, py[n++] = base - hh * (1.0f - (1.0f - t) * (1.0f - t));
        }
        x += a;
        for (int i = 1; i <= 16; i++) {
            float t = i / 16.0f;
            px[n] = x + d * t, py[n++] = base - hh * (s + (1.0f - s) * ease_exp(t));
        }
        x += d;
        x = x0 + w - r;                              /* the sustain, then the release */
        px[n] = x, py[n++] = base - hh * s;
        for (int i = 1; i <= 16; i++) {
            float t = i / 16.0f;
            px[n] = x + r * t, py[n++] = base - hh * s * ease_exp(t);
        }
    }
    for (int i = 1; i < n; i++)                      /* under the curve, the track's colour thinned */
        for (int32_t xi = f_floor(px[i - 1] + 0.5f); xi < f_floor(px[i] + 0.5f); xi++) {
            float t = px[i] > px[i - 1] ? (xi - px[i - 1]) / (px[i] - px[i - 1]) : 0.0f;
            int32_t yt = f_floor(py[i - 1] + (py[i] - py[i - 1]) * t + 1.5f);
            if (yt < (int32_t)base)
                cv_rect(xi, yt, 1, (int32_t)base - yt, K_TINT);
        }
    for (int i = 0; i < n; i++)
        pen_to(&pn, px[i], py[i], K_NOW);
    cv_text(16, 16 + 84 + 3, &FONT_XS, drum ? "every key: lag, attack, random, length"
                                              : filter ? "filter envelope" : "amp envelope", K_DIM);
    cv_blit(0, MAIN_Y);
}
static void draw_filter(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int ft = p[TP_FTYPE] % NFT, cut = p[TP_CUT], res = p[TP_RES], dyn = ft == FT_DYNAMIC;
    uint32_t h = hash_u(hash_u(2166136261u, 0xF1u), (uint32_t)trk | (uint32_t)ft << 4 | (uint32_t)cut << 8 | (uint32_t)res << 16 |
                                          (uint32_t)p[TP_KTRK] << 24);
    int32_t x0 = 16, y0 = TWO_ROWS ? 4 : 12, w = 208, hh = TWO_ROWS ? MAIN_H - 22 : 84;   /* (two rows of knobs: the
                                                      * main band shorter) */
    int32_t fc = x0 + 10 + cut * (w - 20) / 127, py = -1;
    if (is_drum(trk) && ui.page == P_FILTER) {       /* a kit's Filter page: the key's own */
        draw_key_filter();
        return;
    }
    if (!begin_main(h))
        return;
    cv_rect(x0, y0 + hh, w, 1, K_LINE);
    if (is_drum(trk) && !dyn) {                      /* the kit's bus filter, switched off */
        cv_rect(x0, y0 + 22, w, 2, K_DIM);
        cv_text(x0, y0 + hh + 3, &FONT_XS, "all keys: no bus filter, PRESET turns it on", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    if (dyn) {                                       /* low cut .. hi cut: the band that passes */
        int32_t lo = x0 + p[TP_CUT] * (w - 20) / 127, hi = x0 + 20 + p[TP_KTRK] * (w - 20) / 127;
        cv_round(lo, y0 + 10, hi > lo ? hi - lo : 2, hh - 10, 4, K_NOW_T);
        cv_rect(lo, y0 + 10, 2, hh - 10, K_NOW);
        cv_rect(hi, y0 + 10, 2, hh - 10, K_NOW);
        cv_text(x0, y0 + hh + 3, &FONT_XS, "all keys: low cut, compression, drive, hi cut", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    {
        /* the response: a resonant two-pole section (squared for the 24 dB types) on a log frequency axis, an
         * octave every 22 px, in dB, 0 dB 22 px under the top, -48 at the bottom */
        float q = 0.7f + (float)res * 6.0f / 127.0f, ys[209];
        int steep = ft == FT_LP24 || ft == FT_LADDER, hp = ft == FT_HP12, bp = ft == FT_BP12;
        pen_t pn = {0};
        (void)py;
        for (int32_t x = 0; x <= w; x++) {
            float y = filt_y(filt_db((float)(x0 + x - fc), q, hp, bp, steep), y0, hh);
            ys[x] = y < (float)y0 ? (float)y0 : y > (float)(y0 + hh) ? (float)(y0 + hh) : y;
        }
        for (int32_t x = 0; x < w; x++) {            /* under the curve, the track's colour thinned */
            int32_t yt = f_floor(ys[x] + 1.5f);
            if (yt < y0 + hh)
                cv_rect(x0 + x, yt, 1, y0 + hh - yt, K_TINT);
        }
        for (int32_t x = 0; x <= w; x++)
            pen_to(&pn, (float)(x0 + x), ys[x], K_NOW);
    }
    cv_rect(fc, y0, 1, hh, K_FAINT);
    cv_text(x0, y0 + hh + 3, &FONT_XS, tp_info_par(TP_FTYPE, p)->names[ft], K_DIM);
    text_r(x0 + w, y0 + hh + 3, &FONT_XS, is_acid(trk) ? "" : p[TP_KTRK] ? "key tracking on" : "", K_DIM);
    cv_blit(0, MAIN_Y);
}
/* the instrument's character stage: its type, what it does, and a picture of it (synth.c char_picture: the
 * transfer curve, a crushed or ring-modulated wave, the tilt's response), dry dimmed behind */
static void draw_character(void)
{
    static const char *const ABOUT[NCT] = {"the voice as it is", "a soft saturation", "a sine wavefolder",
                                           "fewer bits, a lower rate", "a ring modulator", "a tilt EQ",
                                           "worn tape: warmth and wow", "an old sampler's grain"};
    int trk = inst_trk(), drum = is_drum(trk);
    const uint8_t *p = par_now(trk);
    int ct = p[TP_CTYPE] % NCT;
    uint32_t h = hash_u(hash_u(2166136261u, 0xC4u), (uint32_t)trk | (uint32_t)ct << 4 | (uint32_t)p[TP_CAMT] << 8 |
                                          (uint32_t)p[TP_CTONE] << 16 | (uint32_t)p[TP_CMIX] << 24);
    int32_t x0 = 128, y0 = 8, w = 100, hh = 96, cy = y0 + hh / 2;
    char t[32];
    h = hash_u(h, (uint32_t)drum);
    if (!begin_main(h))
        return;
    cv_text(12, 4, &FONT_L, CTYPE_NAME(p), K_TEXT);
    cv_text(12, 40, &FONT_XS, ABOUT[ct], K_DIM);
    s_cat(s_cat(s_cat(t, drum ? "on all of " : "after "), TRACK_NAME[trk]), drum ? "'s keys" : "'s filter");
    cv_text(12, 56, &FONT_XS, t, K_DIM);
    cv_rect(x0, cy, w, 1, K_LINE);
    if (ct != CT_TILT && ct != CT_CRUSH && ct != CT_RING && ct != CT_SAMPLER)
        cv_rect(x0 + w / 2, y0, 1, hh, K_LINE);
    {
        float ys[101], ds[101];
        pen_t pd = {0}, pn = {0};
        uint8_t dry[NTP_SOUND];
        int32_t i;
        for (i = 0; i < NTP_SOUND; i++)
            dry[i] = p[i];
        dry[TP_CMIX] = 0;                        /* the dry curve: the same with the mix at 0 */
        for (i = 0; i <= w; i++) {
            float u = ct == CT_TILT || ct == CT_CRUSH || ct == CT_RING || ct == CT_SAMPLER ? (float)i / (float)w
                                                                                     : (float)i * 2.0f / (float)w - 1.0f;
            float y = fm_clampf(char_picture(p, u), -1.2f, 1.2f), d = fm_clampf(char_picture(dry, u), -1.2f, 1.2f);
            ys[i] = (float)cy - y * (float)(hh / 2 - 6) / 1.2f;
            ds[i] = (float)cy - d * (float)(hh / 2 - 6) / 1.2f;
        }
        if (ct != CT_OFF)
            for (i = 0; i <= w; i++)
                pen_to(&pd, (float)(x0 + i), ds[i], K_FAINT);
        for (i = 0; i < w; i++) {                /* between the curve and the axis, the track's colour thinned */
            int32_t yt = f_floor(ys[i] + 0.5f);
            if (yt < cy)
                cv_rect(x0 + i, yt, 1, cy - yt, K_TINT);
            else if (yt > cy)
                cv_rect(x0 + i, cy + 1, 1, yt - cy, K_TINT);
        }
        for (i = 0; i <= w; i++)
            pen_to(&pn, (float)(x0 + i), ys[i], ct == CT_OFF ? K_DIM : K_NOW);
    }
    cv_blit(0, MAIN_Y);
}
static void draw_sends(void)                         /* the instrument's two sends (a kit's: the key's), named with
                                                      * the effects on them */
{
    int trk = inst_trk(), key = ui.dsound % DL_NSOUND, drum = is_drum(trk);
    const uint8_t *p = par_now(trk), *sv = drum ? p + TP_DRUM(key, DP_SEND1) : p + TP_SEND1;
    uint32_t h = hash_u(hash_u(2166136261u, 0x5Eu), (uint32_t)trk | (uint32_t)sv[0] << 4 | (uint32_t)sv[1] << 12 |
                                          (uint32_t)p[TP_LEVEL] << 28);
    char t[32];
    h = hash_u(h, proj.trk[AUX_FX1].par[TP_ENGINE] | (uint32_t)proj.trk[AUX_FX2].par[TP_ENGINE] << 8 |
                      (uint32_t)(drum ? key + 1 : 0) << 16);
    if (!begin_main(h))
        return;
    s_cat(s_cat(t, drum ? DL_SOUND_NAME[key] : TRACK_NAME[trk]), " sends to");
    cv_text(12, 4, &FONT_B, t, K_TEXT);
    for (int i = 0; i < 2; i++) {
        int32_t y = 40 + i * 32, v = sv[i] * 132 / 127;
        if (LARGE) {                                 /* large type: the name and the effect on a line, the send under */
            y = 28 + i * 27;
            v = sv[i] * 216 / 127;
            cv_text(12, y - 2, &FONT_S, i == 0 ? "FX I" : "FX II", K_TEXT);
            text_r(228, y, &FONT_XS, fx_label(fx_pick_of(AUX_FX1 + i)), K_DIM);
            cv_round(12, y + 19, 216, 6, 3, K_LINE);
            if (v > 0)
                cv_round(12, y + 19, v < 6 ? 6 : v, 6, 3, K_NOW);
            continue;
        }
        cv_text(12, y - 2, &FONT_S, i == 0 ? "FX I" : "FX II", K_TEXT);
        cv_text(12, y + 11, &FONT_XS, fx_label(fx_pick_of(AUX_FX1 + i)), K_DIM);
        cv_round(92, y + 3, 132, 8, 4, K_LINE);
        if (v > 0)
            cv_round(92, y + 3, v < 8 ? 8 : v, 8, 4, K_NOW);
    }
    cv_blit(0, MAIN_Y);
}
/* an LFO shape at phase ph (0..1), -1..1: 0 sine, 1 saw (falling), 2 exponential, 3 square, 4 blip, 5 ramp (rising) */
static float lfo_shape_v(int shape, float ph)
{
    switch (shape) {
    case 1: return 1.0f - 2.0f * ph;
    case 2: return 2.0f * fm_exp2f(-8.0f * ph) - 1.0f;
    case 3: return ph < 0.5f ? 1.0f : -1.0f;
    case 4: return ph < 0.08f ? 1.0f : -1.0f;
    case 5: return 2.0f * ph - 1.0f;
    default: return fm_sin_turns(ph);
    }
}
static void draw_lfo(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int lt = p[TP_LTYPE] % NLT, sh = p[TP_LX2];
    uint32_t h = hash_u(hash_u(2166136261u, 0x1Fu), (uint32_t)trk | (uint32_t)lt << 4 | (uint32_t)p[TP_LAMT] << 8 |
                                          (uint32_t)sh << 16 | (lt ? ui.frame / 2 : 0u) << 24);
    int32_t x0 = 16, y0 = TWO_ROWS ? 4 : 12, w = 208, hh = TWO_ROWS ? MAIN_H - 22 : 84;   /* (two rows: shorter) */
    int32_t cy = y0 + hh / 2, amp = 6 + p[TP_LAMT] * (hh / 2 - 8) / 127;
    uint32_t r = 12345u;
    if (!begin_main(h))
        return;
    cv_rect(x0, cy, w, 1, K_LINE);
    if (lt == LT_OFF)
        text_c(120, 40, &FONT_S, "LFO off", K_DIM);
    {
        pen_t pn = {0};
        float scroll = (float)(ui.frame / 2u) * 2.0f;     /* the curve slides left as it runs */
        (void)r;
        for (int32_t x = 0; lt && x <= w; x++) {
            float u = (float)x + scroll, v;              /* v: -1..1 */
            if (lt == LT_WAVE || lt == LT_WOBBLE)        /* their shapes (synth.c lfo_wave_value, lfo_wave_trem) */
                v = lfo_shape_v(lt == LT_WAVE ? (sh & 3) == 1 ? 0 : (sh & 3) == 0 ? 3 : (sh & 3) == 2 ? 5 : 1 : sh,
                                u / 128.0f - fm_floorf(u / 128.0f));
            else if (lt == LT_DRIFT) {                   /* a held random value every 24 px, slewed between */
                uint32_t k = (uint32_t)(u / 24.0f), h0 = (k * 2654435761u) >> 8, h1 = ((k + 1u) * 2654435761u) >> 8;
                float t = (u - (float)k * 24.0f) / 24.0f, s0 = (float)(h0 & 1023u) / 511.5f - 1.0f,
                      s1 = (float)(h1 & 1023u) / 511.5f - 1.0f;
                t = t * t * (3.0f - 2.0f * t);
                v = s0 + (s1 - s0) * t;
            } else {                                     /* pump: down at once, back up exponentially */
                float t = (u - fm_floorf(u / 48.0f) * 48.0f) / 48.0f;
                v = 1.0f - 2.0f * ease_exp(t);
            }
            pen_to(&pn, (float)(x0 + x), (float)cy - v * (float)amp, K_NOW);
        }
    }
    if (lt == LT_WAVE || lt == LT_DRIFT) {
        char t[40], num[12], unit[6], *e = s_cat(t, "to ");
        tp_text_par(TP_LDEST, p[TP_LDEST], p, num, unit);
        e = s_cat(s_cat(e, num), " ");
        tp_text_par(TP_LX, p[TP_LX], p, num, unit);
        s_cat(e, num);
        cv_text(x0, y0 + hh + 3, &FONT_XS, t, K_DIM);
    } else if (lt)
        cv_text(x0, y0 + hh + 3, &FONT_XS, tp_info_par(TP_LTYPE, p)->names[lt], K_DIM);
    cv_blit(0, MAIN_Y);
}
#define BLACK_KEY(n) ((0x54Au >> ((n) % 12)) & 1)          /* C# D# F# G# A#: a black key's semitones */
static void draw_players(void)
{
    int trk = sel_trk(), pl = pl_type(trk);
    const player_t *pr = &seq.player[trk < NTRK_RUN ? trk : 0];
    uint32_t h = hash_u(hash_u(2166136261u, 0x9Cu), (uint32_t)trk | (uint32_t)pl << 4 | (uint32_t)pr->nheld << 8 |
                                          (uint32_t)pr->nchord << 12 | (uint32_t)pr->arp_note << 16 | (uint32_t)pr->chord[0] << 24);
    char t[48], *e;
    for (int i = 0; i < 16; i++)
        h = hash_u(h, pr->held[i] | (uint32_t)(i < pr->nsounding ? pr->sounding[i] : 0) << 8);
    for (int i = 0; i < SN * 2; i++)
        h = hash_u(h, pr->chord[i]);
    for (int i = 0; i < 4; i++)
        h = hash_u(h, pr->phys[i]);
    h = hash_u(h, (uint32_t)key_oct() + 8u);
    if (!begin_main(h))
        return;
    if (is_drum(trk)) {
        cv_text(12, 4, &FONT_B, "no player", K_DIM);
        cv_text(12, 24, F_CAP, "a kit's keys are its sounds: no arp, no strum", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    int32_t ty = title_sub(tp_info_par(TP_PLAYER, proj.trk[trk].par)->names[pl],
                           pl == PL_OFF ? "the keys play as they are" : pl == PL_ARP ? "held notes play one after another"
                           : pl == PL_STRUM ? "one key strums the chord; keys together set it"
                           : pl == PL_RAND ? "active slots: the pool picks notes" : "notes stay until the next", K_DIM);
    e = s_cat(t, pl == PL_STRUM ? "chord: " : "held: ");
    if (pl == PL_STRUM) {
        for (int i = 0; i < pr->nchord && i < SN * 2; i++) {
            if (i)
                e = s_cat(e, " ");
            e = note_name(pr->chord[i], e);
        }
    } else {
        for (int i = 0; i < pr->nheld && i < 8; i++) {
            if (i)
                e = s_cat(e, " ");
            e = note_name(pr->held[i], e);
        }
        if (!pr->nheld)
            e = s_cat(e, "-");
    }
    text_fit(12, LY(48, ty), LY(&FONT_S, &FONT_XS), t, 216, K_TEXT);
    {   /* the keys as they are under the hands (F3 .. G5 at this octave): down (held, or latched by hold) in the track's
         * ink, the notes the player sounds now bright, the strum's chord marked under its keys (large type: shorter) */
        int base = KEY_BASE + key_oct() * 12, wi = 0;
        int32_t wx[27], y0 = LY(64, ty + 21), wh = LY(44, MAIN_H - ty - 29), bh = LY(27, (MAIN_H - ty - 29) * 3 / 5), ww = 13;
        uint16_t ink = trk_ink(trk);
        for (int k = 0; k < 27; k++)                 /* the white keys first, then the black on top */
            wx[k] = BLACK_KEY(base + k) ? 6 + wi * ww + 2 - 4 : 6 + (wi++) * ww + 2;
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < 27; k++) {
                int n = base + k, blk = BLACK_KEY(n), down = 0, snd = 0, ch = 0;
                if (blk != pass)
                    continue;
                for (int i = 0; i < pr->nheld && i < 16; i++)
                    down |= pr->held[i] == n;
                down |= n < 128 && (pr->phys[n >> 5] >> (n & 31) & 1u);
                for (int i = 0; i < pr->nsounding && i < 16; i++)
                    snd |= pr->sounding[i] == n;
                snd |= pr->arp_note == n;
                for (int i = 0; i < pr->nchord && i < SN * 2; i++)
                    ch |= pr->chord[i] == n;
                uint16_t c = snd ? K_TEXT : down ? ink : blk ? K_BG : K_PANEL2;
                if (blk) {
                    cv_round(wx[k], y0, 9, bh, 2, c);
                    if (!snd && !down)
                        cv_frame(wx[k], y0, 9, bh, 2, K_LINE, c);
                } else
                    cv_round(wx[k], y0, ww - 1, wh, 2, c);
                if (ch && pl == PL_STRUM)            /* the chord a key strums: a dot under each of its notes */
                    cv_round(wx[k] + (blk ? 2 : 3), blk ? y0 + bh + 3 : y0 + wh + 3, 5, 4, 2, ink);
            }
        for (int i = 0; i < pr->nheld && i < 16; i++)    /* a held note off these keys (another octave): an arrow */
            if (pr->held[i] < base || pr->held[i] >= base + 27)
                cv_text(pr->held[i] < base ? 0 : 232, y0 + 16, &FONT_XS, pr->held[i] < base ? "<" : ">", ink);
    }
    cv_blit(0, MAIN_Y);
}
/* the Mix page: a strip a track, its meter (after the fader, eng_peak) and its fader on one scale in dB, +6 at the
 * top, -48 at the foot, a line at 0 dB. The meter falls 24 dB a second; its peak holds a second, then falls too.
 * The conductor and the throws make no sound: their name alone */
#define MIX_TOP 6
#define MIX_H 80
#define MIX_DB_HI 6.0f
#define MIX_DB_LO (-48.0f)
static int32_t mix_y(float db)                   /* a level in dB: its height in the well, 0 .. MIX_H */
{
    db = db > MIX_DB_HI ? MIX_DB_HI : db < MIX_DB_LO ? MIX_DB_LO : db;
    return (int32_t)((db - MIX_DB_LO) * (float)MIX_H / (MIX_DB_HI - MIX_DB_LO) + 0.5f);
}
static float lin_db(float g) { return g > 1e-6f ? fm_log2f(g) * 6.0206f : -120.0f; }
static int lev_now(int t)                             /* a track's level now (a lock's, a motion's) */
{
    int lv = engine_live(t, TP_LEVEL);
    return lv >= 0 ? lv : proj.trk[t].par[TP_LEVEL];
}
static void draw_mix(void)
{
    static float m_db[NALLTRK], m_hold[NALLTRK];
    static uint32_t m_hold_ms[NALLTRK], m_last;
    static const char *const SHORT_NM[NALLTRK] = {"1", "2", "3", "4", "5", "6", "7", "8", "CO", "TH", "FX1", "FX2", "WV"};
    static const int8_t COL[NALLTRK] = {0, 1, 2, 3, 4, 5, -1, -1, -1, -1, 6, 7, -1};   /* the strips' places: the tape's six
                                                                              * tracks, then the two FX (7, 8, the conductor,
                                                                              * the throws, weave: not on the tape, none) */
    uint32_t now = plat_ms(), dt = now - m_last;
    int sel = sel_trk();
    uint32_t h = hash_u(hash_u(hash_u(2166136261u, 0x3Cu), (uint32_t)sel | (uint32_t)seq.mute << 4), ui.solo | (uint32_t)ui.solo_lat << 16);
    float fall = (float)(dt > 1000u ? 1000u : dt) * 0.024f;
    m_last = now;
    for (int t = 0; t < NALLTRK; t++) {          /* the engine's loudest since the last look, then the fall */
        float db = lin_db((float)ui_peak[t] * (1.0f / 16383.5f));   /* (meters_take's) */
        if (t < NTRK && ui_ghost[t] && lev_now(t))   /* a muted track's steps: a meter in grey all the same (at its
                                                      * fader, less for a softer step), an empty track's none */
            db = fm_maxf(db, lin_db(tp_level_gain(lev_now(t)) * (float)ui_ghost[t] * (1.0f / 127.0f)) - 6.0f);
        if (dt > 250u)                           /* (back on the page: what piled up meanwhile is old) */
            m_db[t] = m_hold[t] = MIX_DB_LO - 1.0f;
        m_db[t] = fm_maxf(db, m_db[t] - fall);
        if (db >= m_hold[t]) {
            m_hold[t] = db;
            m_hold_ms[t] = now;
        } else if (now - m_hold_ms[t] > 1000u) {
            m_hold[t] -= fall;
        }
        h = hash_u(h, (uint32_t)mix_y(m_db[t]) | (uint32_t)mix_y(m_hold[t]) << 8 |
                      (uint32_t)lev_now(t) << 16);
    }
    if (!begin_main(h))
        return;
    int32_t y0 = MIX_TOP + MIX_H;                /* the wells' foot */
    static const int8_t MARK[3] = {0, -12, -24};
    /* (no dB scale at the right: the marks in the strips alone) */
    for (int t = 0; t < NALLTRK; t++) {
        if (COL[t] < 0)
            continue;
        int32_t x = 8 + COL[t] * 28 + (COL[t] >= TAPE_TRK ? 6 : 0);   /* (the screen's width; FX1, FX2 a gap apart) */
        int muted = t < NSEQT && (seq.mute >> t & 1u), sound = t < NTRK || is_fx(t);
        uint16_t ink = muted ? K_FAINT : trk_ink(t);      /* (muted: its steps, grey) */
        text_c(x + 7, 94, &FONT_XS, SHORT_NM[t], t == sel ? K_TEXT : muted || !sound ? K_FAINT : K_DIM);
        if (muted)                                   /* (muted: its name struck through, bottom left to top right) */
            cv_linef((float)(x + 1), 107.0f, (float)(x + 13), 97.0f, t == sel ? K_TEXT : K_DIM, 1.3f);
        if (t == sel)
            cv_frame(x - 2, MIX_TOP - 2, 18, MIX_H + 4, 4, K_SEL, K_BG);
        if (!sound)
            continue;
        int32_t lv = mix_y(m_db[t]), pk = mix_y(m_hold[t]);
        int v = lev_now(t);
        int32_t fy = v ? mix_y(lin_db(tp_level_gain(v))) : 0;
        cv_round(x, MIX_TOP, 14, MIX_H, 3, K_PANEL);
        for (int i = 0; i < 3; i++)              /* 0, -12, -24 dB */
            cv_rect(x + (i ? 4 : 0), y0 - mix_y((float)MARK[i]), i ? 6 : 14, 1, K_PANEL2);
        if (lv > 0)
            cv_round(x + 3, y0 - lv, 8, lv, 2, ink);
        if (pk > 1)
            cv_rect(x + 3, y0 - pk, 8, 1, ink);
        cv_round(x - 1, y0 - fy - 2, 16, 4, 1, t == sel ? K_SEL : K_DIM);   /* the fader */
        cv_rect(x + 1, y0 - fy, 12, 1, K_BG);
    }
    if (ui.solo)
        text_r(236, 108, &FONT_XS, ui.solo_lat ? "SOLO" : "solo", ui.solo_lat ? K_SEL : K_TEXT);
    cv_blit(0, MAIN_Y);
}
/* Master color: the type and what it does, and the Character page's picture of it (synth.c char_picture, through a
 * voice's bytes made from the master's knobs: the same curves) */
static void draw_master_color(void)
{
    static const char *const ABOUT[NMC] = {"the mix as it is", "warmth and wow", "an old sampler's grain"};
    const uint8_t *m = proj.master;
    int ty = m[MS_CTYPE] % NMC;
    uint32_t h = hash_u(hash_u(2166136261u, 0xC0u), (uint32_t)ty | (uint32_t)m[MS_CAMT] << 8 | (uint32_t)m[MS_CTONE] << 16 |
                                                    (uint32_t)m[MS_CMIX] << 24);
    int32_t x0 = 128, y0 = 8, w = 100, hh = 72, cy = y0 + hh / 2;
    uint8_t par[NTP];
    pen_t pn = {0};
    if (!begin_main(h))
        return;
    cv_text(12, 4, &FONT_L, MC_NAME[ty], K_TEXT);
    cv_text(12, 40, &FONT_XS, ABOUT[ty], K_DIM);
    cv_text(12, 56, &FONT_XS, "on the whole mix", K_DIM);
    for (int i = 0; i < NTP; i++)
        par[i] = 0;
    par[TP_CTYPE] = ty == MC_TAPE ? CT_TAPE : ty == MC_SAMPLER ? CT_SAMPLER : CT_OFF;
    par[TP_CAMT] = m[MS_CAMT];
    par[TP_CTONE] = m[MS_CTONE];
    par[TP_CMIX] = m[MS_CMIX];
    cv_rect(x0, cy, w, 1, K_LINE);
    for (int32_t i = 0; i <= w; i++) {
        float u = ty == MC_SAMPLER ? (float)i / (float)w : (float)i * 2.0f / (float)w - 1.0f;
        float y = fm_clampf(char_picture(par, u), -1.2f, 1.2f);
        pen_to(&pn, (float)(x0 + i), (float)cy - y * (float)(hh / 2 - 6) / 1.2f, ty == MC_OFF ? K_FAINT : K_NOW);
    }
    cv_blit(0, MAIN_Y);
}
static void draw_master(void)
{
    int pg = ui.page == P_MASTER ? 0 : 2;
    const uint8_t *m = proj.master;
    uint32_t h = hash_u(hash_u(2166136261u, 0x3Au), (uint32_t)pg);
    int32_t x0 = 16, y0 = 12, w = 208, hh = 84, cy = y0 + hh / 2;
    int pv = pg == 2 ? (int)(eng_pump_db * (float)(hh - 10) / 24.0f) : 0;   /* the pump's duck, now (pixels) */
    for (int i = 0; i < NMS; i++)
        h = hash_u(h, m[i]);
    h = hash_u(h, (uint32_t)pv | (uint32_t)two_row[2] << 16);
    if (!begin_main(h))
        return;
    cv_rect(x0, cy, w, 1, K_LINE);
    if (pg == 0) {
        pen_t pn = {0};
        for (int32_t x = 0; x <= w; x++) {           /* the three bands, eased into each other */
            float u = (float)x / (float)w * 3.0f - 0.5f, g0, g1, t, b;
            int i = u < 0.0f ? 0 : u >= 2.0f ? 2 : (int)u;
            static const uint8_t BAND[3] = {MS_EQ_LO, MS_EQ_MID, MS_EQ_HI};
            t = u - (float)i;
            t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            t = t * t * (3.0f - 2.0f * t);
            g0 = (float)m[BAND[i]];
            g1 = (float)m[BAND[i < 2 ? i + 1 : 2]];
            b = g0 + (g1 - g0) * t;
            pen_to(&pn, (float)(x0 + x), (float)cy - (b - 64.0f) * (float)(hh / 2 - 6) / 64.0f, K_NOW);
        }
        cv_text(x0, y0 + hh + 3, &FONT_XS, "low  mid  high: 64 is flat", K_DIM);
    } else {
        /* Master out: its levels are the knobs' upright bars below (the pump's duck in its own); here what the page is */
        cv_rect(0, 0, 240, MAIN_H, K_BG);            /* (no centre line) */
        cv_text(12, 4, &FONT_B, "the mix's last stage", K_TEXT);
        cv_text(12, 24, &FONT_XS, "levels, compression, the pump", K_DIM);
        cv_text(12, 38, &FONT_XS, "and the pump's source, its release", K_DIM);
    }
    cv_blit(0, MAIN_Y);
}
static const felucca_font_t *setup_f;                /* setup_row's face (0: FONT_S) */
static void setup_row(int32_t y, const char *name, const char *val)
{
    const felucca_font_t *f = setup_f ? setup_f : &FONT_S;
    cv_text(12, y, f, name, K_DIM);
    text_r(228, y, f, val, K_TEXT);
}
/* the shared LFO: its shape across a cycle, a dot where it is now; the tracks it moves, lit */
static void draw_glfo(void)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    int sh = g[TP_LTYPE] % (NGS + 1), now = (int)(engine_glfo_now() * 24.0f), route = (int)glfo_route();
    uint32_t h = hash_u(hash_u(2166136261u, 0x6F0u), (uint32_t)sh | (uint32_t)route << 4 | (uint32_t)g[TP_LDEST] << 12 |
                                           (uint32_t)(now + 32) << 16 | (uint32_t)g[TP_LAMT] << 24);
    h = hash_u(h, g[TP_P1]);
    int32_t x0 = 16, w = 208, cy = 40;
    pen_t pn = {0};
    char t[24];
    if (!begin_main(h))
        return;
    if (!sh) {
        text_c(120, 24, &FONT_B, "the shared LFO is off", K_TEXT);
        text_c(120, 50, &FONT_S, "KNOB 1: a shape to turn it on", K_DIM);
    } else {
        cv_rect(x0, cy, w, 1, K_LINE);
        for (int i = 0; i <= 52; i++) {           /* (the random shape: a few steps, as it holds a value a cycle) */
            float ph = (float)i / 52.0f, v;
            switch (sh - 1) {
            case GS_TRI: v = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
            case GS_UP: v = 2.0f * ph - 1.0f; break;
            case GS_DOWN: v = 1.0f - 2.0f * ph; break;
            case GS_SQUARE: v = ph < 0.5f ? 1.0f : -1.0f; break;
            case GS_RANDOM: v = (float)((i / 13 * 5 + 3) % 7 - 3) / 3.0f; break;
            default: v = fm_sin_turns(ph); break;
            }
            pen_to(&pn, (float)x0 + ph * (float)w, (float)cy - v * 24.0f, K_NOW);
        }
        cv_round(x0 + w + 4, cy - now - 3, 6, 6, 3, K_TEXT);   /* (where it is now, at the right) */
        s_cat(s_cat(t, "moves "), GLFO_DEST[g[TP_LDEST] % NGD]);
        cv_text(16, 72, &FONT_XS, t, K_DIM);
        {                                         /* (on a kit: the sound it moves) */
            int ks = g[TP_P1];
            char kt[24];
            s_cat(s_cat(kt, "kits: "), ks >= 1 && ks <= NDRUM ? DL_SOUND_NAME[ks - 1] : "every sound");
            text_r(224, 72, &FONT_XS, kt, K_DIM);
        }
    }
    for (int i = 0; i < TAPE_TRK; i++) {         /* the tracks it moves: black keys 1-6 (the tape's) */
        int32_t x = 16 + i * 26, on = route >> i & 1;
        cv_round(x, 90, 22, 16, 4, on ? trk_ink(i) : K_PANEL);
        text_c(x + 11, 92, &FONT_XS, TRACK_NAME[i], on ? K_BG : K_DIM);
    }
    cv_blit(0, MAIN_Y);
}
/* Tuning: an octave of keys, C to B, each with its cents (under a white key, over a black one); the note name picked
 * light (framed when it is detuned), a detuned key in the track's ink and its cents bright; off: the detuned keys
 * dim, "off: equal temperament" under them */
/* a key whose lower third bends sideways by bend pixels at its foot (eased in: straight down to two thirds, then a
 * curve), row by row with soft edges */
static void bent_key(int32_t x, int32_t y, int32_t w, int32_t h, float bend, uint16_t c)
{
    int32_t y2 = y + h * 2 / 3;
    for (int32_t j = y; j < y + h; j++) {
        float u = j < y2 ? 0.0f : (float)(j - y2) / (float)(y + h - y2), o = bend * u * u, l = (float)x + o, r = l + (float)w;
        int32_t il = f_floor(l), ir = f_floor(r);
        if (ir - il > 1)
            cv_rect(il + 1, j, ir - il - 1, 1, c);
        cv_blend(il, j, c, (uint32_t)((1.0f - (l - (float)il)) * 256.0f));
        cv_blend(ir, j, c, (uint32_t)((r - (float)ir) * 256.0f));
    }
}
#define TUNE_BEND 0.275f                             /* a key's foot at +-TUNE_CENTS: this much of its width aside */
static void draw_tune(void)
{
    static const uint8_t WHITE[7] = {0, 2, 4, 5, 7, 9, 11}, BLACK[5] = {1, 3, 6, 8, 10}, BAT[5] = {0, 1, 3, 4, 5};
    const int on = proj.tune_on != 0, sel = ui.tune_k % 12;
    const uint16_t ink = trk_ink(sel_trk() < NTRK ? sel_trk() : 0);
    uint32_t h = hash_u(hash_u(2166136261u, 0x7E4Eu), (uint32_t)sel | (uint32_t)on << 4);
    const int32_t x0 = 8, ww = 32, top = 14, wh = MAIN_H - 46, bw = 20, bh = (MAIN_H - 46) * 3 / 5;
    char t[8];
    for (int k = 0; k < 12; k++)
        h = hash_u(h, (uint8_t)proj.tune[k]);
    if (!begin_main(h))
        return;
    for (int i = 0; i < 14; i++) {                   /* the white keys (plain: the black keys' boxes over them): the
                                                      * tuned ones above the others (untuned first, then tuned, each
                                                      * left to right) */
        int n = WHITE[i % 7], c = proj.tune[n], lit = c && on;
        if ((c != 0) != (i >= 7))
            continue;
        i %= 7;
        {
        int32_t x = x0 + i * ww;
        uint16_t fill = lit ? ink : c ? K_DIM : n == sel ? K_TEXT : K_PANEL;
        float bd = (float)c / (float)TUNE_CENTS * (float)(ww - 2) * TUNE_BEND;   /* (detuned: its foot bent that way) */
        bent_key(x, top, ww, wh, bd, K_BG);          /* (a black edge: a key bent over its left neighbour lies on it,
                                                      * drawn left to right; the black keys over all of them) */
        if (n == sel && c) {                         /* (picked and detuned: a light frame round its ink) */
            bent_key(x + 1, top, ww - 2, wh, bd, K_TEXT);
            bent_key(x + 3, top, ww - 6, wh - 2, bd, fill);
        } else {
            bent_key(x + 1, top, ww - 2, wh, bd, fill);
        }
        text_c(x + ww / 2 + (int32_t)(bd * 0.8f), top + wh - 14, &FONT_XS, NOTE_NAME[n], n == sel || c ? K_BG : K_DIM);
        num_i(c, c > 0 ? s_cat(t, "+") : (t[0] = 0, t));
        text_c(x + ww / 2, top + wh + 3, &FONT_XS, c ? t : "0", lit ? K_TEXT : K_DIM);
        }
        if (c)
            i += 7;                                  /* (back to the pass's count) */
    }
    for (int i = 0; i < 10; i++) {                   /* the black keys over them (the same: tuned above untuned) */
        int n = BLACK[i % 5], c = proj.tune[n], lit = c && on;
        if ((c != 0) != (i >= 5))
            continue;
        i %= 5;
        {
        int32_t x = x0 + (BAT[i] + 1) * ww - bw / 2;
        uint16_t fill = lit ? ink : c ? K_DIM : n == sel ? K_TEXT : K_LINE;
        float bd = (float)c / (float)TUNE_CENTS * (float)bw * TUNE_BEND;
        bent_key(x - 1, top, bw + 2, bh + 1, bd, K_BG);
        if (n == sel && c) {
            bent_key(x, top, bw, bh, bd, K_TEXT);
            bent_key(x + 2, top, bw - 4, bh - 2, bd, fill);
        } else {
            bent_key(x, top, bw, bh, bd, fill);
        }
        num_i(c, c > 0 ? s_cat(t, "+") : (t[0] = 0, t));
        text_c(x + bw / 2, top - 12, &FONT_XS, c ? t : "", lit ? K_TEXT : K_DIM);
        text_c(x + bw / 2 + (int32_t)(bd * 0.8f), top + bh - 16, &FONT_XS, NOTE_NAME[n], n == sel || c ? K_BG : K_DIM);
        }
        if (c)
            i += 5;
    }
    if (!on)
        text_c(120, top + wh + 15, &FONT_XS, "off: equal temperament", K_DIM);
    cv_blit(0, MAIN_Y);
}
static void draw_setup(void)
{
    char ta[24], td[24], song_t[32];
    uint32_t h = hash_u(2166136261u + proj.clock, 0x5E700u | (uint32_t)proj_slot | (uint32_t)proj.usb_full << 4 | (uint32_t)seq.ext << 8 |
                                          (uint32_t)proj.rsv[0] << 12 | (uint32_t)proj.send_notes << 17 |
                                          (uint32_t)proj.rsv[1] << 20 | (uint32_t)ui.dirty << 26);
    song_t[0] = 0;
    if (proj_slot < NPROJ)                           /* (saved by itself: autosave, ui.c) */
        s_cat(num_s((uint32_t)proj_slot + 1u, s_cat(song_t, "Song ")), ui.dirty ? ", saving" : ", saved");
    else
        s_cat(song_t, "no slot: SAVE TO");
    bt_audio_text(ta);
    bt_dev_text(td, "on", "off");
    h = hash_s(hash_s(h, ta), td);
    if (!begin_main(h))
        return;
    if (LARGE) {                                     /* large type: the rows the knobs under them do not show (clock,
                                                      * notes, theme: their values right there), at 15 px */
        setup_f = &LFONT_S;
        setup_row(1, "tempo from", seq.ext ? "MIDI clock in" : "Allegro Suite");
        setup_row(17, "USB audio", USBA_NAME[proj.usb_full & 1u]);
        setup_row(33, "song", song_t);
        setup_row(49, "BT audio", ta);
        setup_row(65, "BT MIDI", td);
        setup_f = 0;
        cv_blit(0, MAIN_Y);
        return;
    }
    setup_row(2, "tempo from", seq.ext ? "MIDI clock in" : "Allegro Suite");
    setup_row(16, "clock", CLOCK_ROW[proj.clock % SEQ_NCLK]);
    setup_row(30, "sends notes", proj.send_notes ? "yes" : "no");
    setup_row(44, "USB audio", USBA_NAME[proj.usb_full & 1u]);
    setup_row(58, "song", song_t);
    setup_row(72, "theme", THEME_OF_PROJ()->name);
    setup_row(86, "BT audio", ta);
    setup_row(100, "BT MIDI", td);
    cv_blit(0, MAIN_Y);
}
static uint32_t status_peak;                          /* the highest peak shown since the screen reader said it (ui.c) */
static void draw_status(void)
{
    char t[24], *e;
    uint32_t cpu = plat_cpu_pct(), peak = plat_cpu_peak_pct(), xr = plat_xruns();
    if (peak > status_peak)
        status_peak = peak;
    uint32_t h = hash_u(2166136261u, 0x57A00u | cpu | peak << 8 | (uint32_t)eng_voices << 16 | (uint32_t)eng_voices_max << 24);
    h = hash_u(h, xr ^ eng_guard_count << 8 ^ (uint32_t)engine_core2_state() << 28 ^ (uint32_t)d909_res_ok() << 31);
    if (!begin_main(h))
        return;
    if (LARGE)                                       /* (large type: the debug build's seven rows at 12 px) */
        setup_f = &LFONT_XS;
    e = num_s(cpu, t);
    e = s_cat(e, "%, peak ");
    e = num_s(peak, e);
    s_cat(e, "%");
    setup_row(LY(2, 1), "audio load", t);
    e = num_s((uint32_t)eng_voices, t);
    e = s_cat(e, " of ");
    e = num_s((uint32_t)eng_voices_max, e);
    setup_row(LY(18, 14), "voices", t);
    setup_row(LY(34, 27), "second core", CORE2_NAME[engine_core2_state() & 3]);
    if (LARGE) {                                     /* (large type: the guard and the dropouts one row) */
        s_cat(num_s(xr, s_cat(num_s(eng_guard_count, t), " / ")), "");
        setup_row(40, "guard trips / dropouts", t);
    } else {
        num_s(eng_guard_count, t);
        setup_row(50, "guard trips", t);
        num_s(xr, t);
        setup_row(66, "dropouts", t);
    }
    setup_row(LY(82, 53), "version", APP_VERSION);
    setup_row(LY(98, 66), "909 cymbals", d909_res_ok() ? "there" : "missing: reinstall");
    setup_f = 0;   /* (the resource region: the
                                                                                     * installer writes them) */
    cv_blit(0, MAIN_Y);
}

/* step record on a play page: the cursor's bar as a strip of 16 cells along the main band's foot, so the
 * keys' writes are not blind */
#define RS_H 16
static void ink_follow(void)                         /* another track: its ink, every band drawn again */
{
    /* (two rows of knobs: each page keeps its row; the upper after a reboot or a new song) */
    int trk = sel_trk();
    const bands_t *b = &BANDS[!loom_type(large_type()) ? (lst.open || ui.card ? 0 : seq_tools() || pfx_mode() ? 4
                                                          : two_rows_page(ui.page) ? 3 : 0) : 1];
                                                     /* (large type: its faces there, gfx_thetapesuite.c; ENV's Filter: two
                                                      * rows of knobs, but for a list or a card: they take the
                                                      * normal bands, a list two of MAIN_H at most) */
    theme = THEME_OF_PROJ();
    if (k_th == theme && k_now == trk_ink(trk) && band == b)
        return;
    if (k_th != theme || band != b)                  /* another theme or type: the whole screen, the gaps between the
                                                      * bands too */
        lcd_fill(0, 0, 240, 240, K_BG);
    band = b;
    k_th = theme;
    k_now = trk_ink(trk);
    k_tint = trk_tint(trk);
    k_mid = ink_mix(k_now, theme->mid);
    for (uint32_t i = 0; i < sizeof ui.sig / sizeof ui.sig[0]; i++)
        ui.sig[i] ^= 0x5A5A5A5Au;
}
/* SAVE's songs and GLO's Metronome: as the FX pages, the pick large, a line on it, the knobs below */
static void draw_songs(void)
{
    char t[40];
    int a = ui.song_act % NSONG_ACT;
    uint32_t h = hash_u(hash_u(2166136261u, 0x50Cu), (uint32_t)a | (uint32_t)ui.song_slot << 4 |
                                                        (uint32_t)proj_slot << 12 | (uint32_t)ui.dirty << 20);
    if (!begin_main(h))
        return;
    cv_text(12, 4, &FONT_L, SONG_ACT[a], K_TEXT);
    cv_text(12, 40, &FONT_XS, SONG_ABOUT[a], K_DIM);
    t[0] = 0;
    if (proj_slot < NPROJ)
        s_cat(s_cat(num_s((uint32_t)proj_slot + 1u, s_cat(t, "open: Song ")), ", "), ui.dirty ? "saving" : "saved");
    else
        s_cat(t, "this song has no slot yet: save to");
    cv_text(12, 56, &FONT_XS, t, K_DIM);
    if (song_act_slot()) {
        proj_slot_text(ui.song_slot % NPROJ, t);
        cv_text(12, 80, &FONT_S, t, K_NOW);
    }
    cv_blit(0, MAIN_Y);
}
/* GLO's Pitch Bend (P_TEMPO): how far, how fast OCT+ / OCT- held bend the keys' track */
static void draw_bend(void)
{
    char t[16];
    uint32_t h = hash_u(hash_u(2166136261u, 0xBE4Du), (uint32_t)bend_depth() | (uint32_t)bend_speed() << 16);
    if (!begin_main(h))
        return;
    s_cat(num_i(bend_depth(), t), " cents");
    cv_text(12, 4, &FONT_L, t, K_TEXT);
    cv_text(12, 40, &FONT_XS, "OCT+ / OCT- held: the keys' track bent", K_DIM);
    cv_text(12, 56, &FONT_XS, "up / down this far, back when let go", K_DIM);
    {                                                /* (the bend's shape: a ramp up as fast as SPEED, held) */
        int32_t x0 = 140, y0 = 112, w = 84, rise = 4 + bend_speed() * 40 / (NBEND_MS - 1), top = y0 - 8 - bend_depth() * 22 / BEND_MAX;
        cv_rect(x0, y0, w, 1, K_LINE);
        cv_linef((float)x0, (float)y0, (float)(x0 + rise), (float)top, K_NOW, 2.0f);
        cv_linef((float)(x0 + rise), (float)top, (float)(x0 + w), (float)top, K_NOW, 2.0f);
    }
    cv_blit(0, MAIN_Y);
}
/* GLO's Tempo (P_METRO): the BPM large, where it comes from, the metronome under it */
static void draw_tempo(void)
{
    char t[12];
    uint32_t h = hash_u(hash_u(2166136261u, 0x7E3Bu), (uint32_t)proj.tempo_x10 | (uint32_t)seq.ext << 16 |
                                                        (uint32_t)metro_sound() << 20 | (uint32_t)proj.metronome << 26);
    if (!begin_main(h))
        return;
    tempo_text(t);
    cv_text(12, 4, &FONT_L, seq.ext ? "ext" : t, K_TEXT);
    cv_text(12, 40, &FONT_XS, seq.ext ? "BPM, from MIDI clock in" : "BPM", K_DIM);
    {                                                /* the metronome: its sound, when it clicks; the bar's four beats */
        static const char *const WHEN[3] = {"never clicks", "clicks while recording", "always clicks"};
        char mt[48];
        s_cat(s_cat(s_cat(mt, METRO_SOUND[metro_sound()]), ", "), WHEN[proj.metronome % 3u]);
        cv_text(12, 56, &FONT_XS, mt, K_DIM);
        for (int i = 0; i < 4; i++)
            cv_round(140 + i * 22, 78, i ? 12 : 16, i ? 12 : 16, i ? 6 : 8, proj.metronome ? (i ? K_DIM : K_NOW) : K_LINE);
    }
    cv_blit(0, MAIN_Y);
}
/* ARP's Chords: the key and mode large, then the seven degrees, each with the chord a key there plays */
static void draw_chords(void)
{
    int t = sel_trk(), key = ch_key(t), mode = ch_mode(t), ty = ch_type(t), d = 0;
    int dm = ch_degrees(key, mode, ty);
    char s[24];
    if (!begin_main(hash_u(hash_u(2166136261u, 0xC4u), (uint32_t)proj.trk[t].rsv[1] | (uint32_t)proj.trk[t].rsv[2] << 8 |
                                                   (uint32_t)proj.trk[t].rsv[3] << 16)))
        return;
    s_cat(s_cat(s_cat(s, NOTE_NAME[key]), " "), CMODE_NAME[mode]);
    cv_text(12, 4, &FONT_B, s, ch_on(t) ? K_TEXT : K_DIM);
    cv_text(12, 26, &FONT_XS, ch_on(t) ? "a key plays its chord" : "CHORDS off: a key plays itself", K_DIM);
    for (int r = 0; r < 12; r++) {                   /* the degrees: their root, lit where the chord fits */
        uint8_t nt[4];
        int x = 8 + d * 33, on;
        if (!(CMODE_SET[mode] >> r & 1u))
            continue;
        on = dm >> d & 1u;
        cv_round(x, 48, 30, 40, 5, on ? K_NOW : K_PANEL);
        text_c(x + 15, 52, &FONT_XS, NOTE_NAME[(key + r) % 12], on ? K_BG : K_TEXT);
        ch_notes(t, 60 + (key + r) % 12, nt);         /* (what a key there plays: its chord's name, or the mode's) */
        text_c(x + 15, 70, &FONT_XS, on ? CTYPE_NAME[ty] : "own", on ? K_BG : K_DIM);
        d++;
    }
    s_cat(s_cat(s, "chord: "), CTYPE_NAME[ty]);
    cv_text(12, 96, &FONT_XS, dm ? s : "not in this key: each degree its own", dm ? K_TEXT : K_REC);
    cv_blit(0, MAIN_Y);
}
/* GLO's Signal Flow: how the sound runs, in four lines of words (what each stage is, then its chain) */
static void draw_flow(void)
{
    static const char *const ROW[4][2] = {
        {"each track", "ARP > engine > filter > char > amp > mix"},
        {"sends", "mix > FX I, FX II > master"},
        {"master", "EQ > color > comp > level > OUT"},
        {"moves", "LFO, env: the track; M-LFO: picked"}};
    if (!begin_main(0xF10Au))
        return;
    for (int i = 0; i < 4; i++) {
        cv_text(8, 6 + i * 28, &FONT_XS, ROW[i][0], K_DIM);
        cv_text(8, 18 + i * 28, &FONT_XS, ROW[i][1], i == 3 ? K_REC : K_TEXT);
    }
    cv_blit(0, MAIN_Y);
}
static void draw_page(void)
{
    int trk = sel_trk();
    if (ui.card) {
        draw_card();
        return;
    }
    if (lst.open) {
        draw_list();
        return;
    }
    switch (ui.page) {
    case P_ARRANGE: draw_tape(); break;
    case P_CHARACTER: draw_character(); break;
    case P_SENDS: draw_sends(); break;
    case P_FX1: draw_fxtrack(AUX_FX1); break;
    case P_FX2: draw_fxtrack(AUX_FX2); break;
    case P_SAVE: draw_songs(); break;
    case P_METRO: draw_tempo(); break;             /* (Tempo: the BPM and the metronome) */
    case P_FLOW: draw_flow(); break;
    case P_CHORDS: draw_chords(); break;
    case P_TEMPO: draw_bend(); break;              /* (Pitch Bend) */
    case P_SOUND:
    case P_ENGINE: case P_PLAY: case P_PLAY2: case P_SUB: case P_ENV: case P_ENV2: case P_KITF: case P_FILTER: case P_LFO:
    case P_LFO2: case P_PLAYERS: case P_PLAYERS2: case P_PLAYERS3:
        if (is_aux(trk))
            draw_fxtrack(trk);
        else if (ui.page == P_ENGINE || ui.page == P_SOUND || (is_drum(trk) && (ui.page == P_PLAY || ui.page == P_SUB)))
            draw_engine();
        else if (ui.page == P_PLAY)
            draw_play();
        else if (ui.page == P_PLAY2 && is_drum(trk))
            draw_sends();
        else if (ui.page == P_PLAY2)
            draw_play2();
        else if (ui.page == P_SUB)
            draw_sub();
        else if (ui.page == P_ENV && is_drum(trk))
            draw_key_env();
        else if (ui.page == P_ENV || ui.page == P_ENV2)
            draw_env(ui.page == P_ENV2);
        else if (ui.page == P_FILTER || ui.page == P_KITF)
            draw_filter();
        else if (ui.page == P_LFO || ui.page == P_LFO2)
            draw_lfo();
        else
            draw_players();
        break;
    case P_MIX: draw_mix(); break;
    case P_MASTER: case P_MASTER3: draw_master(); break;
    case P_MASTER2: draw_master_color(); break;
    case P_GLFO: draw_glfo(); break;
    case P_TUNE: draw_tune(); break;
    case P_SETUP: draw_setup(); break;
    default: draw_status(); break;
    }
}
