/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite's pages: the state the input layer (ui.c) and the screen share, and the drawing. Part of the unity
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
/* the tapes' colours, on the paper and off it alike (2026-11-27: the foot's were lighter; the user: always the same) */
#define TAPE_INKS {RGB(52, 128, 62), RGB(40, 118, 176), RGB(112, 146, 34), RGB(164, 128, 0), RGB(196, 70, 136), \
                   RGB(84, 92, 118), RGB(102, 146, 138), RGB(173, 156, 105)}
/* the themes (Setup: THEME; the project keeps it in rsv[1]: theme_ix); b/w is the default */
static const theme_t THEMES[] = {
    /* (b/w gone, 2026-12-02) */
    /* teyp: walnut, ivory, gold, burgundy (the tape on paper: SKEUO, draw_tape); the default since 2026-11-13 */
    {"teyp", RGB(38, 24, 15), RGB(24, 15, 9), RGB(70, 48, 30), RGB(92, 64, 40), RGB(112, 90, 66),
     RGB(191, 175, 142), RGB(237, 227, 207), RGB(201, 162, 74), RGB(190, 52, 58), RGB(232, 214, 170),
     TAPE_INKS, 6, 9},   /* (the paper's inks everywhere, the main band the reference: 2026-11-27) */   /* (2026-11-27: green, sky blue, lime, yellow,
                                                      * pink, slate: not the knobs' karmin, petrol, orange, violet) */
};
#define NTHEMES (sizeof THEMES / sizeof THEMES[0])
#define THEME_BW 0   /* (teyp alone, 2026-12-02) */                                  /* (tape deck, blueprint: gone, 2026-11-15; a
                                                      * project's old index read modulo the two) */
#define THEME_TEYP 0
static uint8_t skeuo_on;                             /* the teyp look on (ink_follow: its theme picked) */
#define SKEUO (skeuo_on != 0)                        /* the teyp look: wood grain, brass, the main band on paper */
/* teyp's main band: ivory paper, dark ink, the voices' inks deepened (draw_page swaps it in) */
static const theme_t PAPER_TH = {"paper", RGB(230, 219, 195), RGB(220, 206, 178), RGB(206, 190, 160), RGB(196, 180, 150),
    RGB(170, 152, 124), RGB(107, 90, 68), RGB(42, 31, 21), RGB(122, 31, 43), RGB(170, 30, 40), RGB(90, 70, 50),
    TAPE_INKS, 6, 9};   /* (the inks: the voices' own, a sixth darker on paper) */
/* teyp: the voices' names, Roman (I .. VI), set slanted (the canvas sheared over the text: no italic face) */
static const char *const ROMAN_TRK[6] = {"I", "II", "III", "IV", "V", "VI"};
#define TRK_LABEL(t) (SKEUO && (t) >= 0 && (t) < 6 ? ROMAN_TRK[t] : TRACK_NAME[t])
static uint16_t c565_mix(uint16_t a, uint16_t b, uint32_t t);
static void slant(int32_t x, int32_t y, int32_t w, int32_t h)   /* the box's rows pushed right, more toward its top (a
                                                      * quarter pixel a row, blended: no steps) */
{
    uint16_t row_px[240];
    y += cv_oy;
    for (int32_t r = 0; r < h; r++) {
        int32_t q = (h - 1 - r) * 64 / 4, di = q >> 6, row = y + r;   /* (the shift in 64ths of a pixel) */
        uint32_t f = (uint32_t)(q & 63) * 4u;
        if (q <= 0 || row < 0 || row >= (int32_t)cv_h || w > 240)
            continue;
        uint16_t *px = &cv_px[(uint32_t)row * cv_w], bg = px[x + w < (int32_t)cv_w ? x + w : x > 0 ? x - 1 : 0];
        for (int32_t c = 0; c < w; c++)
            row_px[c] = x + c >= 0 && x + c < (int32_t)cv_w ? px[x + c] : bg;
        for (int32_t c = 0; c < w; c++) {
            uint16_t a = c - di >= 0 ? row_px[c - di] : bg, b = c - di - 1 >= 0 ? row_px[c - di - 1] : bg;
            if (x + c >= 0 && x + c < (int32_t)cv_w)
                px[x + c] = f ? swap16(c565_mix(swap16(a), swap16(b), f)) : a;
        }
    }
}
static void shade(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c, uint32_t a)   /* c over the box at a/256:
                                                      * what is under it still shows (a text's backing) */
{
    y += cv_oy;
    for (int32_t r = y; r < y + h; r++)
        for (int32_t q = x; q < x + w; q++)
            if (r >= 0 && r < (int32_t)cv_h && q >= 0 && q < (int32_t)cv_w &&
                !((r == y || r == y + h - 1) && (q == x || q == x + w - 1)))   /* (its corners left: round) */
                cv_px[(uint32_t)r * cv_w + (uint32_t)q] = swap16(c565_mix(swap16(cv_px[(uint32_t)r * cv_w + (uint32_t)q]), c, a));
}
/* teyp: the letters slanted, alone: only their pixels move (what they were drawn on stays where it is: a pill's
 * round ends kept, 2026-11-16; slant() pushed the whole box, its ends too) */
static void text_slant(int32_t x, int32_t y, const felucca_font_t *f, const char *t, uint16_t c)
{
    enum { SW = 96, SH = 24 };
    static uint16_t o[SW * SH];
    uint16_t tt[SW];
    int32_t bx = x - 1, h = f->h, w = text_w(f, t) + 4 + h / 4, yy = y + cv_oy;   /* (w: room for the lean too) */
    if (!SKEUO || w > SW || w * h > SW * SH) {      /* (by its area: a tall face fits too, 2026-11-28: the box pushed
                                                      * whole cut its right edge) */
        cv_text(x, y, f, t, c);
        if (SKEUO)
            slant(bx, y, w, h);
        return;
    }
    for (int32_t r = 0; r < h; r++)                  /* what lies under them */
        for (int32_t k = 0; k < w; k++) {
            int32_t row = yy + r, col = bx + k;
            o[r * w + k] = row >= 0 && row < (int32_t)cv_h && col >= 0 && col < (int32_t)cv_w
                         ? cv_px[(uint32_t)row * cv_w + (uint32_t)col] : 0u;
        }
    cv_text(x, y, f, t, c);
    for (int32_t r = 0; r < h; r++) {                /* each row's letters a quarter pixel a row further right toward
                                                      * the top, blended over what was under them */
        int32_t q = (h - 1 - r) * 16, di = q >> 6, row = yy + r;
        uint32_t fr = (uint32_t)(q & 63) * 4u;
        uint16_t *px;
        if (row < 0 || row >= (int32_t)cv_h)
            continue;
        px = &cv_px[(uint32_t)row * cv_w];
        for (int32_t k = 0; k < w; k++)
            tt[k] = bx + k >= 0 && bx + k < (int32_t)cv_w ? px[bx + k] : o[r * w + k];
        for (int32_t k = 0; k < w; k++) {
            int32_t s0 = k - di, s1 = k - di - 1;
            uint16_t ov = o[r * w + k];
            uint16_t a = s0 >= 0 && tt[s0] != o[r * w + s0] ? tt[s0] : ov;
            uint16_t b = s1 >= 0 && tt[s1] != o[r * w + s1] ? tt[s1] : ov;
            if (bx + k >= 0 && bx + k < (int32_t)cv_w)
                px[bx + k] = fr ? swap16(c565_mix(swap16(a), swap16(b), fr)) : a;
        }
    }
}
#define PAPER RGB(239, 230, 210)
#define PAPER_OFF c565_mix(PAPER, RGB(90, 70, 40), 28)   /* (a tape not picked: its paper a little darker) */
#define TAPE_HI RGB(196, 236, 176)                    /* (the tape picked, or all in ALL: a soft green, 2026-12-13) */
#define PAPER_LINE RGB(200, 186, 156)
#define PAPER_INK RGB(70, 52, 36)
#define TAPE_BED RGB(58, 40, 26)                      /* teyp: the dark bed under the tapes */
#define THEME_SET 0x80u                               /* rsv[1]: a theme picked since 0.11 (before: 0 the default, then the
                                                       * tape deck, now b/w; 1 and 2 as they were) */
#define LARGE_TYPE 0x40u                              /* rsv[1] with THEME_SET: large type (Setup > SEL > LARGE TYPE) */
static int theme_ix(void)
{
    uint32_t v = proj.rsv[1];
    (void)v;
    return THEME_TEYP;                            /* (the one theme left, 2026-12-02) */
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
#define AUTOSAVE_OFF 4u                              /* proj.rsv[2]: The Teyp Suite saves only when SAVE is pressed */
#define LOOP_FREE 8u                                  /* proj.rsv[2]: a loop throw let go drifts (seq.loop_free) */
#define SCENES_AT_END 2u                              /* proj.rsv[2]: a scene's key waits for T1's pattern's end (bit 0: REC's mode) */
#define CC_OUT_OFF 16u                                /* proj.rsv[2]: no MIDI CCs out (midicc.c; on by default) */
#define SCENES_OUT 32u                                 /* proj.rsv[2]: a scene change's Program Change out (midicc.c;
                                                        * off by default, old and new projects alike) */
#define HARDCORE 0x80u                                /* proj.rsv[3]: Setup's HARDCORE, the tape tools without undo
                                                      * and redo (2026-11-21) */
#define LCD_DBL 0x40u                                 /* proj.rsv[3]: the screen double-buffered (Debug, 2026-11-21) */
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
#define PILL_DARK (SKEUO ? RGB(84, 64, 46) : K_LINE)    /* a tape's pill: dark, its number light, everywhere (Mix's;
                                                      * not where a knob colours it, 2026-12-13) */
/* Character on / off and its kind (2026-12-13): off is CT_OFF; the kind it had kept here (RAM) to come back on */
static uint8_t ct_last[NTRK];
static int ct_on(int t)
{
    int ct = t >= 0 && t < NTRK ? proj.trk[t].par[TP_CTYPE] % NCT : CT_OFF;
    return ct == CT_DRIVE || ct == CT_FOLD;
}
static int ct_kind(int t)                            /* drive or fold: the one on, or the one it comes back as */
{
    if (t < 0 || t >= NTRK)
        return CT_DRIVE;
    if (ct_on(t))
        ct_last[t] = proj.trk[t].par[TP_CTYPE] % NCT;
    return ct_last[t] == CT_FOLD ? CT_FOLD : CT_DRIVE;
}
static float glfo_morph = -1.0f, ct_morph = -1.0f;   /* (Master LFO's, Character's switch: stroke 0 .. frame 1, as
                                                      * Tuning's, 2026-12-13) */
static uint8_t quant_last[NTRK] = {1, 1, 1, 1, 1, 1, 1, 1};   /* (Quant's grid while off: KNOB 1 on brings it back) */
static float morph_step(float *m, int on)          /* (by the clock, 2026-12-13: 300 ms from stroke to frame however
                                                      * slowly the card draws; it was 0.08 a frame, jerky) */
{
    /* (each switch its own clock, 2026-12-13: every page's 300 ms alike, however fast it draws; a page just opened
     * starts from now) */
    static float *key[10];
    static uint32_t tt[10];
    uint32_t now = plat_ms(), dt;
    int sl = 0;
    float d;
    while (sl < 9 && key[sl] && key[sl] != m)
        sl++;
    if (key[sl] != m)
        key[sl] = m, tt[sl] = now;
    dt = now - tt[sl];
    tt[sl] = now;
    if (dt > 250u)                                   /* (not drawn for a while: opened just now) */
        dt = 0u;
    d = (float)dt / 300.0f;
    if (*m < 0.0f)                                   /* (opened: as it is, no change to show) */
        *m = on ? 1.0f : 0.0f;
    *m += on ? (*m < 1.0f ? d : 0.0f) : (*m > 0.0f ? -d : 0.0f);
    *m = *m < 0.0f ? 0.0f : *m > 1.0f ? 1.0f : *m;
    return *m;
}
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
       P_FX1, P_FX2, P_LFO, P_LFO2, P_PLAYERS, P_PLAYERS2, P_PLAYERS3, P_MIX, P_MASTER, P_MASTER3, P_GLFO, P_TUNE,
       P_METRO, P_TEMPO, P_SETUP, P_FLOW, P_STATUS, P_SAVE, P_SOUND, P_CHORDS, P_GFX, P_SCALE, P_STEP, P_REFINE, P_SREC, P_CLICK, P_QUANT, P_CHAIN, P_DEBUG, P_MIDIDBG, P_MIDIDIAG, NPAGES };   /* (P_QUANT: SEL's Quant, a tape's own, 2026-12-13) */   /* (P_CLICK: Metronome, after Tempo, 2026-12-13) */   /* (P_REFINE: EDIT's Engine, P_SREC: Sample Record,
                                                                 * 2026-11-27) */   /* P_SAVE: SAVE's songs; P_SOUND: EDIT's first page (the
                                                                 * engine, the preset, scramble), before Engine */
static const char *const PAGE_NAME[NPAGES] = {"Tape", "Adjust", "Polyphony", "Pitch", "Sub", "Amplitude",
                                              "Filter", "Filter env", "Kit filter", "Character", "FX Sends", "FX I",
                                              "FX II", "LFO", "LFO 2", "Arpeggiator", "Players 2", "Hold", "Mix",
                                              "Master EQ", "Master out", "Master LFO", "Tuning", "Tempo",
                                              "Pitch Bend", "Setup", "Signal Flow", "System", "Projects", "Preset", "Chords", "Background Noise", "Scale",
                                              "Sequencer", "Combination", "Sample Recorder", "Metronome", "Quantization",
                                              "Scene Remix", "Debug", "MIDI", "MIDI Diag"};
static char *s_cat(char *b, const char *s);
static char *num_s(uint32_t v, char *b);
static const char *const GLFO_SHAPE[NGS + 1] = {"off", "sine", "triangle", "saw up", "saw down", "square", "random"};
/* the master LFO's kinds: a shape and what it moves (synth.h GS_*, GD_*), on all six tapes */
#define NGLFO_KIND 6
static const char *const GLFO_KIND[NGLFO_KIND] = {"off", "vibrato", "tremolo", "filter", "pan", "swell"};
static const uint8_t GLFO_ORD[NGLFO_KIND - 1] = {1, 2, 5, 3, 4};   /* (KNOB 2's order: swell after tremolo, 2026-12-13) */
static int glfo_pos(int kd)
{
    for (int i = 0; i < NGLFO_KIND - 1; i++)
        if (GLFO_ORD[i] == kd)
            return i;
    return 0;
}
static const uint8_t GLFO_KSHAPE[NGLFO_KIND] = {0, 1, 1, 2, 1, 3}, GLFO_KDEST[NGLFO_KIND] = {0, 2, 4, 0, 3, 4};
static uint8_t glfo_last = 1;                        /* (the kind it had: KNOB 1 on brings it back, 2026-12-13) */
static int glfo_kind(void)
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    for (int i = 1; i < NGLFO_KIND; i++)
        if (g[TP_LTYPE] == GLFO_KSHAPE[i] && g[TP_LDEST] == GLFO_KDEST[i])
            return glfo_last = (uint8_t)i, i;
    return 0;
}
/* GLO's Global FX (engine.h GX_*): the weave track's settings, free since it went (par[TP_E1..E4]) */
static const char *const GFX_NAME[NGX] = {"off", "vinyl", "tape wobble", "rain", "sea"};   /* ("sea": wind's name,
                                                      * its picture kept, 2026-11-25) */
static int gfx_type(int i)                           /* (rain gone, 2026-12-04: an old song's rain is off) */
{
    const int t = proj.trk[AUX_WEAVE].par[TP_E1 + 2 * i] % NGX;
    return t == GX_RAIN ? GX_OFF : t;
}
static uint8_t gfx_last = 1;                        /* (Background Noise off: the noise KNOB 2 picks, shown faint, on
                                                      * again with KNOB 1; RAM, 2026-12-14) */
static int gfx_amt(int i) { int v = proj.trk[AUX_WEAVE].par[TP_E2 + 2 * i]; return v > 100 ? 100 : v; }
static const char *const GLFO_DEST[NGD] = {"cutoff", "reso", "pitch", "pan", "level", "FX I", "FX II", "character"};
static void glfo_rate_text(int v, char *t)       /* synth.c glfo_hz: 16 bars .. 1/16 synced, then 0.02 .. 10 Hz */
{
    static const char *const SYNC[GL_SYNC_N] = {"16 bars", "8 bars", "4 bars", "2 bars", "1 bar", "1/2 bar", "1/4 bar",
                                               "1/8 bar", "1/16 bar"};   /* ("bar" also after the parts, 2026-12-13) */
    if (v < GL_SYNC_N) {
        s_cat(t, SYNC[v]);
        return;
    }
    {
        uint32_t c = GLFO_CHZ[v - GL_SYNC_N];        /* (as synth.c plays it) */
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
static int mst_base(int p) { return p == P_MASTER ? MS_EQ_LO : MS_PERC; }   /* its first knob */
/* Master out (2026-11-20: one card): comp, pump, what pumps it, its release; drums, melodic, accent and the level gone
 * (unity, by the velocity, full: project.c) */
static const uint8_t MO_KNOB[4] = {MS_COMP, MS_PUMP, MS_PUMP_BY, MS_PUMP_REL};
static int mst_knob(int p, int k) { return p == P_MASTER3 ? MO_KNOB[k & 3] : mst_base(p) + k; }
static const struct { uint8_t btn, first, n; } PAGE_BTN[] = {
    {B_HOME, P_ARRANGE, 1}, {B_EDIT, P_ENGINE, 4}, {B_ENV, P_ENV, 4}, {B_FX, P_CHARACTER, 4},
    {B_LFO, P_LFO, 2}, {B_ARP, P_PLAYERS, 3}, {B_GLO, P_MIX, 10}, {B_SAVE, P_SAVE, 1},
    {B_SEQ, P_STEP, 1}};                             /* (SEQ: the step sequencer, 2026-11-20) */   /* (GLO: P_MIX .. P_STATUS, Master color gone) */
#define NPAGE_BTN (sizeof PAGE_BTN / sizeof PAGE_BTN[0])
static int page_group(int p)
{
    if (p == P_SOUND || p == P_REFINE || p == P_SREC || p == P_QUANT)
        return 1;                                    /* (EDIT's: PAGE_BTN[1]) */
    if (p == P_CHORDS || p == P_SCALE)
        return 5;
    if (p == P_CHAIN)
        return 6;                                    /* (GLO's, after Pitch Bend, 2026-12-14; SEQ's before) */                                    /* (SEQ's: the Sequencer, then Scene Chain, 2026-12-14) */                                    /* (ARP's: PAGE_BTN[5]) */
    if (p == P_GFX || p == P_GLFO || p == P_FX1 || p == P_FX2 || p == P_MIX || p == P_MASTER || p == P_MASTER3)
        return 4;                                    /* (LFO's, "Global: Sound", 2026-12-02: the LFO, FX I, FX II,
                                                      * Background Noise, Mix, the Master LFO, Master EQ, Master out) */
    if (p == P_METRO || p == P_CLICK || p == P_TUNE || p == P_TEMPO || p == P_STATUS || p == P_DEBUG || p == P_MIDIDBG || p == P_MIDIDIAG)
        return 6;                                    /* (GLO's, "Global: Setup", 2026-12-02: Tempo, Tuning, Pitch
                                                      * Bend, System Settings) */
    for (uint32_t i = 0; i < NPAGE_BTN; i++)
        if (p >= PAGE_BTN[i].first && p < PAGE_BTN[i].first + PAGE_BTN[i].n)
            return (int)i;
    return 0;
}
static uint8_t dbg_on;                               /* (DEBUG unlocked this boot: SYSTEM, the lowest and highest key, 2026-12-18) */
static int group_n(int g);                           /* the pages a button has now (the track decides) */
static const char *const BTN_LABEL[NB] = {"FX", "EDIT", "ENV", "LFO", "SEL", "GLO", "HOME", "SAVE", "ARP", "SEQ",   /* (B_SEL on the
                                                      * button marked EDIT and B_EDIT on SEL: device/panel.c, 2026-12-02) */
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
/* Setup's CLOCK: the knob's order (internal, receive, send) and the stored SEQ_CLK_* (0, 1 were off, on) */
static const char *const CLOCK_NAME[SEQ_NCLK] = {"internal", "receive", "send"};
static const uint8_t CLOCK_POS[SEQ_NCLK] = {0, 2, 1};                  /* SEQ_CLK_* -> the knob's position */
static const uint8_t CLOCK_AT[SEQ_NCLK] = {SEQ_CLK_INTERNAL, SEQ_CLK_RECEIVE, SEQ_CLK_SEND};
static const char *const CLOCK_ROW[SEQ_NCLK] = {"internal", "sends", "receives"};
static const char *const METRO_NAME[3] = {"off", "rec", "on"};
static const char *const ONOFF[2] = {"off", "on"};
/* the engines in the order ENGINE turns through: the drum kit first, then the synths as they were */
#define NENG_ORDER (NENGINE - 1)                     /* (MIDI: gone; its place after the last: the favorites) */
static const uint8_t ENG_ORDER[NENG_ORDER] = {EG_DRUMLINE, EG_KNIT, EG_RAYON, EG_JACQUARD, EG_BELLOWS, EG_CANE, EG_VOILE,
                                              EG_SAMPLE, EG_ORIENTAL, EG_FM6};   /* (slice gone 2026-11-20) */
static int eng_pos(int eg)                           /* an engine's place in that order */
{
    for (int i = 0; i < NENG_ORDER; i++)
        if (ENG_ORDER[i] == eg)
            return i;
    return 0;
}
static int eng_next(int eg, int d)                   /* d places on from eg (it stops at the ends) */
{
    int i = eng_pos(eg) + d;
    return ENG_ORDER[i < 0 ? 0 : i > NENG_ORDER - 1 ? NENG_ORDER - 1 : i];
}
/* ARP's Chords: a key, a mode, a chord's kind; on, a key played plays the mode's own chord of that kind on it (its
 * degree's: in C major "triad" plays C major on C, D minor on D ... B diminished on B; 2026-11-18, the kinds were fixed
 * chords before, a chord not in the key there falling back to the mode's own). A key off the scale plays the chord of
 * the degree under it. A track's settings: rsv[1] the key (bit 7 on), rsv[2] the mode, rsv[3] the kind (kept as the
 * fixed chord's number it was: songs from before play their nearest kind). Changing the key moves nothing played */
static int clampi(int v, int lo, int hi);
#define NCMODE 10                                    /* (blues last, 2026-11-26: six notes) */
#define NCTYPE 19                                    /* (the fixed chords: their shapes, to name the chord a key plays) */
#define NCT 8                                        /* the kinds */
static const char *const CMODE_NAME[NCMODE] = {"major", "minor", "harm. minor", "mel. minor", "dorian", "phrygian",
                                               "lydian", "mixolyd.", "locrian", "blues"};   /* (major, the minors, the modes;
                                                      * blues: 1 b3 4 #4 5 b7) */
static const uint16_t CMODE_SET[NCMODE] = {0xAB5, 0x5AD, 0x9AD, 0xAAD, 0x6AD, 0x5AB, 0xAD5, 0x6B5, 0x56B, 0x4E9};
static const char *const CTYPE_NAME[NCTYPE] = {"maj", "min", "dim", "aug", "sus2", "sus4", "6", "m6", "7", "maj7",
                                               "m7", "m7b5", "dim7", "mMaj7", "7sus4", "add9", "madd9", "+maj7", "Power"};
static const uint8_t CTYPE_IV[NCTYPE][4] = {
    {0, 4, 7, 0}, {0, 3, 7, 0}, {0, 3, 6, 0}, {0, 4, 8, 0}, {0, 2, 7, 0}, {0, 5, 7, 0}, {0, 4, 7, 9}, {0, 3, 7, 9},
    {0, 4, 7, 10}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 3, 6, 10}, {0, 3, 6, 9}, {0, 3, 7, 11}, {0, 5, 7, 10},
    {0, 4, 7, 14}, {0, 3, 7, 14}, {0, 4, 8, 11}, {0, 7, 12, 0}};
#define CT_RANDOM NCT                                /* (the last kind: random, each key one of the eight, 2026-12-02) */
static const char *const CT_NAME[NCT + 1] = {"triad", "7th", "6th", "sus2", "sus4", "7sus4", "add9", "power", "random"};
static const int8_t CT_STEP[NCT + 1][4] = {      /* (each kind: its notes, steps of the mode up from the degree; -1 none;
                                                      * random: shown as a triad) */
    {0, 2, 4, -1}, {0, 2, 4, 6}, {0, 2, 4, 5}, {0, 1, 4, -1}, {0, 3, 4, -1}, {0, 3, 4, 6}, {0, 2, 4, 8}, {0, 4, 7, -1},
    {0, 2, 4, -1}};
static const uint8_t CT_OLD[NCT + 1] = {0, 8, 6, 4, 5, 14, 15, 3, 11};   /* (a kind kept as: the fixed chord's number; in
                                                      * rsv[3]'s bits 0..3, 4..7 the keys' octave: power kept as 3,
                                                      * 2026-11-20; random as 11, m7b5's, 2026-12-02) */
static const uint8_t CT_OF[NCTYPE] = {0, 0, 0, 7, 3, 4, 2, 2, 1, 1, 1, CT_RANDOM, 1, 1, 5, 6, 6, 1, 7};   /* (and back) */
static int8_t ch_force = -1;                         /* (random: the kind a key drew, for ch_notes; -1 none: a triad) */
static int ch_key(int t) { return proj.trk[t].rsv[1] % 128u % 12u; }
static int ch_on(int t) { return proj.trk[t].rsv[1] >> 7; }
static int ch_mode(int t) { return (proj.trk[t].rsv[2] & 0x3Fu) % NCMODE; }
/* ARP's Scale (2026-11-20): Chords' key and mode; on (rsv[0] bit 7), the white keys play the scale, one degree each,
 * in a row (C's key its root, the root the nearest to C: below it from F# up), so two white keys side by side never
 * play the same note; a black key as the white key left of it */
/* SEQ's step sequencer (2026-11-20): the tape it plays (the selected, one of the tapes; -1 none), its steps (a bar's
 * sixteenths), the step a key writes next */
static int sel_trk(void);
static uint8_t stp_cur[TAPE_N];
static uint8_t sc_cur;                               /* (SEQ's Scene Chain: the place the keys fill, 2026-12-14) */
static uint8_t chain_slot[20];                       /* (the chain playing: the place each of its scenes came from) */
static int chain_running(void);
static uint8_t stp_hold_len, stp_hold_n, stp_hold_note[SQ_NN];   /* (Melodic: the notes put on while their keys are
                                                      * down, their length, 2026-12-02) */
static int stp_trk(void) { int t = sel_trk(); return t >= 0 && t < TAPE_N ? t : -1; }
static int stp_len_ui(void) { int n = tape_bar16; return n < 1 ? 16 : n > SQ_MAX ? SQ_MAX : n; }
static uint8_t (*stp_steps(int t))[SQ_NN]          /* the steps SEQ's page edits: the sequence, or Fingers' pattern */
{
    int m = pats.tape.sq_mode[t];
    return m >= 1 && m <= SQ_FING ? pats.tape.sq_fing[t][m - 1] : pats.tape.sq[t];
}
static int stp_any_in(const uint8_t (*q)[SQ_NN])
{
    for (int i = 0; i < stp_len_ui(); i++)
        for (int k = 0; k < SQ_NN; k++)
            if (q[i][k] & 127)                       /* (bit 7: a held note's, a ratchet's, 2026-12-02) */
                return 1;
    return 0;
}
/* (2026-12-02) Melodic's NOTE LENGTH: a note held on through the steps after its own, a slot 0x80 | note each (round
 * the sequence's end too; at most all its steps); Pattern-Mix's RATCHET: bit 7 of a step's slots 0, 1, its hits - 1 */
static int stp_melodic(int t) { return t >= 0 && t < TAPE_N && pats.tape.sq_mode[t] == 0; }
static void stp_untie(int t, int s, int note)
{
    const int n = stp_len_ui();
    for (int j = 1; j < n; j++) {
        uint8_t *q = pats.tape.sq[t][(s + j) % n];
        int k;
        for (k = 0; k < SQ_NN && q[k] != (0x80 | note); k++)
            ;
        if (k == SQ_NN)
            return;
        q[k] = 0;
    }
}
static int stp_note_len(int t, int s, int note)  /* (its steps: 1 its own) */
{
    const int n = stp_len_ui();
    int j;
    for (j = 1; j < n; j++) {
        const uint8_t *q = pats.tape.sq[t][(s + j) % n];
        int k;
        for (k = 0; k < SQ_NN && q[k] != (0x80 | note); k++)
            ;
        if (k == SQ_NN)
            break;
    }
    return j;
}
static void stp_tie(int t, int s, int note, int len)
{
    const int n = stp_len_ui();
    stp_untie(t, s, note);
    for (int j = 1; j < len && j < n; j++) {
        uint8_t *q = pats.tape.sq[t][(s + j) % n];
        int k, fr = -1;
        for (k = 0; k < SQ_NN; k++) {
            if ((q[k] & 127) == note)            /* (the note there already: it ends before) */
                return;
            if (!q[k] && fr < 0)
                fr = k;
        }
        if (fr < 0)                              /* (no room: it ends there) */
            return;
        q[fr] = (uint8_t)(0x80 | note);
    }
}
static int stp_ratchet(int t, int s)             /* (a pattern's step: its hits, 1..4) */
{
    const uint8_t *q = stp_steps(t)[s % stp_len_ui()];
    return stp_melodic(t) ? 1 : 1 + (q[0] >> 7) + 2 * (q[1] >> 7);
}
static int stp_step_len(int t, int s)            /* (a melodic step: its notes' longest, 0 none) */
{
    int L = 0;
    for (int k = 0; k < SQ_NN; k++) {
        int v = pats.tape.sq[t][s][k];
        if (v >= 1 && v <= 127) {
            int l = stp_note_len(t, s, v);
            if (l > L)
                L = l;
        }
    }
    return L;
}
static int stp_any(int t) { return stp_any_in(stp_steps(t)); }
static int sc_on(int t) { return t >= 0 && t < NTRK ? proj.trk[t].rsv[0] >> 7 : 0; }   /* (off: "chromatic") */
static const char *const SC_NAME[NCMODE + 1] = {"chromatic", "major", "minor", "harm. minor", "mel. minor", "dorian",
                                                "phrygian", "lydian", "mixolyd.", "locrian", "blues"};
static int sc_map(int t, int note)                   /* a white key's note: the scale's (a black key's: as it is) */
{
    static const int8_t WD[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};   /* (C .. B: a white key's place) */
    int key = proj.trk[t].rsv[1] % 128u % 12u, set = CMODE_SET[(proj.trk[t].rsv[2] & 0x3Fu) % NCMODE];
    int deg[12], n = 0, w = WD[note % 12], r, W, oct;
    if (w < 0) {                                     /* a black key: as the white key left of it plays (2026-11-20) */
        note--;
        w = WD[note % 12];
    }
    for (int i = 0; i < 12; i++)
        if (set >> i & 1)
            deg[n++] = i;
    if (n < 1)
        return note;
    /* (the white keys from C4 in a row over the degrees: seven a scale, an octave a scale; fewer notes, blues, the
     * octave on another white key, 2026-11-26) */
    W = (note / 12 - 5) * 7 + w;
    oct = W >= 0 ? W / n : -((-W + n - 1) / n);
    r = 60 + 12 * oct + (key > 5 ? key - 12 : key) + deg[W - oct * n];
    return r < 0 ? r + 12 : r > 127 ? r - 12 : r;
}   /* (bits 6, 7: the play mode before
                                                      * the chords came on, + 1: chords_set) */
static int ch_type(int t)                            /* (bits 4..7 an octave: the kind in 0..3; else the byte as it
                                                      * was kept before, 18 power) */
{
    uint32_t v = proj.trk[t].rsv[3], o = v >> 4;
    return CT_OF[o >= 4u && o <= 12u ? v & 15u : v % NCTYPE];
}
static int ch_n(int ty) { return CT_STEP[ty][3] >= 0 ? 4 : 3; }
/* the rarer chords a kind gives on some degrees (2026-11-18): short names, a key's width (s: sus, M: major, +: aug) */
#define NCX 27
static const uint8_t CX_IV[NCX][4] = {
    {0, 1, 6, 0}, {0, 1, 7, 0}, {0, 2, 6, 0}, {0, 2, 8, 0}, {0, 3, 6, 8}, {0, 3, 6, 13}, {0, 3, 6, 14}, {0, 3, 7, 8},
    {0, 3, 7, 13}, {0, 4, 6, 0}, {0, 4, 6, 9}, {0, 4, 6, 10}, {0, 4, 7, 8}, {0, 4, 7, 13}, {0, 4, 7, 15}, {0, 4, 8, 9},
    {0, 4, 8, 14}, {0, 5, 6, 0}, {0, 5, 6, 10}, {0, 5, 7, 11}, {0, 5, 8, 0}, {0, 5, 8, 11}, {0, 6, 7, 0}, {0, 6, 7, 10},
    {0, 6, 7, 11}, {0, 6, 8, 0}, {0, 6, 8, 11}};
static const char *const CX_NAME[NCX] = {"sb2b5", "sb2", "s2b5", "s2#5", "dimb6", "dimb9", "dim9", "mb6", "mb9", "Mb5",
                                         "6b5", "7b5", "Mb6", "Mb9", "M#9", "+6", "+9", "s4b5", "7s4b5", "M7s4", "s4#5",
                                         "M7s4+", "s#4", "7s#4", "M7s#4", "s#4#5", "M7#4+"};
static const char *ch_name(const uint8_t *nt, int n)   /* a chord's name from its notes (the root first; 0: none) */
{
    for (int x = 0; x < NCX; x++) {                  /* (the rarer ones) */
        int ok = (CX_IV[x][3] ? 4 : 3) == n;
        for (int i = 0; ok && i < n; i++)
            ok = nt[i] - nt[0] == CX_IV[x][i];
        if (ok)
            return CX_NAME[x];
    }
    for (int ty = 0; ty < NCTYPE; ty++) {
        int ok = (CTYPE_IV[ty][3] ? 4 : 3) == n;
        for (int i = 0; ok && i < n; i++)
            ok = nt[i] - nt[0] == CTYPE_IV[ty][i];
        if (ok)
            return ty == NCTYPE - 1 ? "Pow" : ty == 13 ? "mM7" : ty == 16 ? "m(9)" : CTYPE_NAME[ty];   /* (the preview's
                                                      * keys: "Power", "mMaj7", "madd9" do not fit) */
    }
    return 0;
}
/* the chord a key plays (its notes into out, how many): the mode's own of the kind on its degree (off the scale: the
 * degree under it); a power chord its root, the fifth, the octave, always pure */
static int ch_notes(int t, int note, uint8_t out[4])
{
    int key = ch_key(t), mode = ch_mode(t), ty = ch_type(t), n;
    int deg[12], d = 0, r = note, at = 0;
    if (ty == CT_RANDOM)                             /* (random: the kind the key drew; shown: a triad) */
        ty = ch_force >= 0 ? ch_force : 0;
    n = ch_n(ty);
    for (int i = 0; i < 12; i++)
        if (CMODE_SET[mode] >> i & 1u)
            deg[d++] = i;
    while (!(CMODE_SET[mode] >> ((r - key + 120) % 12) & 1u))   /* (down to the scale) */
        r--;
    for (int i = 0; i < d; i++)                      /* (d: the scale's notes, six for blues) */
        if (deg[i] == (r - key + 120) % 12)
            at = i;
    for (int i = 0; i < n; i++) {
        int j = at + CT_STEP[ty][i];
        out[i] = (uint8_t)clampi(ty == NCT - 1 ? r + (i == 1 ? 7 : 12 * (i / 2)) : r + deg[j % d] - deg[at] + 12 * (j / d),
                                 0, 127);
    }
    return n;
}
static const char *const LINK_NAME[9] = {"off", "T1", "T2", "T3", "T4", "T5", "T6", "T7", "T8"};
static const char *const FOLLOW_NAME[NBM] = {"no", "diatonic", "transpose", "harmony", "ch. deg"};
static const char *const CORE2_NAME[4] = {"one core", "two cores", "lost", "barred"};
/* how full every project's store is (2026-12-05), for the Tape Tools' "% full": measured in the main loop before the
 * frame is drawn (ui_frame), never while a page draws: on the FM-1 the packing's table is the canvas (lz.c); measured
 * in the header it struck a black-and-white bar across it. When the tape or the slot changed (at most every 2 s, the
 * packing takes a while), else every 10 s (a save changes the store, not the tape); -1 not yet, or no pool */
static int st_pct = -1;
static void store_pct_service(int shown)
{
    static uint32_t st_n = 0xFFFFFFFFu, st_t;
    static uint8_t st_slot = 0xFEu, st_once;
    const uint32_t n = pats.tape.n;
    if (!shown)
        return;
    if (((n != st_n || proj_slot != st_slot) && (!st_once || plat_ms() - st_t >= 2000u)) || plat_ms() - st_t >= 10000u) {
        st_pct = project_store_pct();
        st_n = n, st_slot = proj_slot, st_once = 1;
        st_t = plat_ms();
    }
}
static const char *const USBA_NAME[2] = {"follows knob", "full"};
static const char *const BRAIN_KNOB[3] = {"key", "scale", "link"};

/* the keys: 0 = F3; the white and the black ones in order */
static const uint8_t WHITE_K[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK_K[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
#define KEY_BASE 53                                  /* F3 at octave 0 */
enum { KM_NONE, KM_PLAY, KM_PUNCH, KM_BRAIN, KM_SAVE, KM_SOLO, KM_ROUTE, KM_IDLE, KM_PFX, KM_CHORD, KM_STEP };   /* what a held key does
                                                                                                * (KM_IDLE: nothing) */

/* the input's and the screen's state */
static struct {
    uint32_t btn, keys, btn_used, btn_t[NB];
    uint32_t enc_t[NE];
    uint32_t act_t;
    char msg[2][32];                             /* (the second part up to 31: "no weave set: its ARP, Weave") */
    uint32_t msg_until;
    uint8_t msg_kind, msg_no, msg_tool;          /* (msg_tool: a tape tool's message, its picture + 1) */
    int8_t touched;
    uint32_t touch_until;
    uint32_t frame;
    uint8_t page;
    uint8_t any_btn;
    uint8_t card;                                    /* a help card on screen: its button + 1 */
    uint8_t ask;                                     /* a question on screen (SEL yes, HOME no) */
    uint8_t ask_g;                                   /* (asked with the gauge, as Projects' erase: ask_gauge, 2026-11-25) */
    int8_t ask_dial;                                 /* Projects' question: the needle, -ASK_DIAL (YES) .. ASK_DIAL (NO) */
    uint32_t ask_zone_t;                             /* (since when it rests in a field; 0 not) */
    char ask_q[48];
    void (*ask_yes)(void);
    void (*ask_no)(void);
    uint8_t ask_arg;
    uint8_t dirty;                                   /* the project changed since it was saved */
    uint8_t bar;                                     /* Steps: the bar shown 0..3 */
    uint8_t dsound;                                  /* a drum track: the key shown 0..10 */
    uint8_t ukey;                                    /* a user kit's key picked (its Kit page), white 0..15 */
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
    uint8_t fav_on, fav_pick[TAPE_N];              /* a track's Instrument on the "favorites" engine (bit t), the
                                                      * favorite it plays (0xFF none yet) */
    uint8_t pick_kit, pick_kslot;                    /* a kit track's KIT (0..3 factory, 4.. user) and SAVE KIT */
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
/* a question answered by the gauge's needle (KNOB 1), not by SEL / HOME: Projects', the sample's erase (2026-11-25) */
static int ask_gauge_on(void) { return ui.ask && (ui.page == P_SAVE || ui.ask_g); }

/* the tape (seq/tape.h): the Tape page (HOME) shows it, SEQ held + white keys 1-7 cut it (ui.c tape_tool) */
static tape_clip_t tape_clip PLAT_POOL;              /* LIFT's: what DROP puts down */
static int16_t big_split;                            /* (the big card's halves' seam; 0: the middle) */
static uint8_t tape_goto_wait;                       /* (playing: the jump waits for its popup to go) */
static int16_t tape_goto = -1;                       /* playing: the bar KNOB 1 queued for the next bar line, -1 none */
static uint8_t tape_take;                            /* a take recorded since the last: HOME + REC takes it away */
static uint8_t tape_zoom = 2;                        /* the bars the page shows: TAPE_ZOOM[tape_zoom] */
static uint32_t tape_pos;                            /* the position while playing (the bar it stops in: the head) */
static const uint8_t TAPE_ZOOM[6] = {2, 4, 8, 16, 32, 64};   /* (2 bars: 2026-12-15) */
#define NTZOOM 6
static int tape_trk(void);                           /* the track the keys record onto, 0..3 */
/* a tape track's playing quantise, 0..100 % (its trk_t rsv[0]; seq.c tp_qtime) */
/* QUANT (2026-11-25): the grid a tape's notes play on, not changing them: 0 off, 1 sixteenths, 2 eighths, 3 quarters
 * (a value saved as a percent before: sixteenths) */
static int tape_quant(int t)
{
    int v = t >= 0 && t < TAPE_N ? proj.trk[t].rsv[0] & 0x7F : 0;   /* (bit 7: ARP's Scale on, 2026-11-20) */
    return v > 3 ? 1 : v;
}
static const char *const QUANT_N[4] = {"off", "1/16", "1/8", "1/4"};
/* Chords' STRUM (KNOB 3, 2026-11-25): a chord's notes one after another, the first to the last in 0..200 ms (10 ms a
 * step; the song's, pats.tape.sq_rsv[0]) */
static int ch_strum_ms(void) { return (pats.tape.sq_rsv[0] > 20u ? 20 : pats.tape.sq_rsv[0]) * 10; }
static int playing(void);
static uint32_t tape_now(void)                       /* the head: playing, where it plays; stopped, where it stopped (to
                                                      * the sixteenth: the tape's rsv0) */
{
    return playing() ? seq_tape_now(&seq) : ((uint32_t)pats.tape.head * tape_bar16 + pats.tape.rsv0 % tape_bar16) * TAPE_TPS;
}

/* SEL: the screen as a list: the page's knobs, then its actions */
enum { LK_KNOB, LK_MORE, LK_ACTION, LK_PICK, LK_NOTE, LK_HEAD };   /* LK_NOTE: a line that says what to do; LK_HEAD:
                                                                    * a section's name (neither ever picked) */
enum { A_ENGINE, A_PRESET, A_SCRAMBLE, A_SAVE_PRESET, A_INIT, A_FOLLOW, A_LOAD_PROJ, A_NEW_PROJ, A_USB_AUDIO,
       A_PANIC, A_EFFECT, A_PLAYMODE, A_FTYPE, A_FX_HP, A_FX_LP, A_FX_SEND,
       A_SAVE_TO, A_RANDOM_SOUNDS, A_MIDI_OUT, A_LOOP_FREE, A_CC_OUT, A_SCENES_OUT, A_KIT, A_SAVE_KIT, A_MIDI_CC,
       A_USB_HOST,
       A_COPY_SOUND, A_PASTE_SOUND, A_COPY_KEY, A_PASTE_KEY, A_KIT_FILTER, A_LARGE_TYPE, A_CC_IN, A_FX_WIDTH, A_LIFT,
       A_DROP, A_SPLIT, A_JOIN, A_ERASE, A_LOOP, A_TO_START, A_UNDO_TAKE, A_CLEAR_TRACK, A_INSERT_BAR, A_MEMO,
       A_TUNE_RESET, A_BEND_DEPTH, A_BEND_SPEED, A_BRIGHT, A_TUTORIAL, NACTIONS };
static const char *const ACTION_NAME[NACTIONS] = {
    "ENGINE", "PRESET", "SCRAMBLE", "SAVE AS PRESET", "RESET SOUND", "FOLLOWS CONDUCTOR", "LOAD SONG", "NEW SONG",
    "USB AUDIO", "ALL NOTES OFF", "EFFECT", "PLAY MODE", "FILTER TYPE", "HIGH-PASS", "LOW-PASS", "TO FX II",
    "SAVE TO", "RANDOMIZE PRESETS", "MIDI OUT", "LOOP THROWS",
    "CC OUT", "SCENES OUT", "KIT", "SAVE KIT", "KNOB CC", "USB PORT",
    "COPY SOUND", "PASTE SOUND", "COPY DRUM",
    "PASTE DRUM", "KIT FILTER", "LARGE TYPE", "CC IN", "PING WIDTH", "LIFT", "DROP", "SPLIT", "GLUE", "ERASE",
    "LOOP", "TO START", "UNDO TAKE", "CLEAR TRACK", "INSERT BAR", "MEMO", "RESET TUNING", "BEND DEPTH",
    "BEND SPEED", "BRIGHTNESS", "START TUTORIAL"};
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
static int metro_sound(void)                          /* (stored 0 and 1 swapped, 2026-11-25: soft kick the default) */
{
    int v = (proj.rsv[3] >> 1 & 15u) % NMETRO_SOUND;
    return v == 0 ? 1 : v == 1 ? 0 : v;
}
/* the sounds KNOB 4 offers, in order (2026-11-18: no clave, no blip; a song with one: project.c settings_fix) */
#define NMETRO_PICK 5                                /* (2026-11-20: no rim, no cowbell, no tick either) */
static const uint8_t METRO_PICK[NMETRO_PICK] = {1, 0, 2, 3, 6};   /* (soft kick first, 2026-11-25) */
/* SAVE's songs: what SEL does (the song it does it to: K2, for load and save) */
#define NSONG_ACT 3
#define ASK_DIAL 20                                  /* (Projects' question: KNOB 1's detents to the gauge's end) */
#define ASK_ZONE 14                                  /* (from here on: in YES's or NO's field) */
#define ASK_REST 1000u                               /* (ms resting in a field: the answer) */
static const char *const SONG_ACT[NSONG_ACT] = {"save", "load", "erase"};   /* (no save: autosave saves, 2026-11-14; SAVE's page: KNOB 1 the action, 2 the
                                                      * song, 4 GO; asked: KNOB 1 yes, KNOB 4 no) */
static int song_act_slot(void) { return 1; }
int project_erase(int slot);
/* OCT+ / OCT- held: the keys' track bent up / down (settings_t tune_rsv[0]: the cents + 1, 0 the default; [1] the
 * speed's index + 1, 0 the default); tapped twice: the octave */
#define BEND_DEF 100
#define BEND_MS_DEF 2
static int bend_depth(void)                          /* (5 cents at least, 2026-11-16) */
{
    int v = proj.tune_rsv[0] && proj.tune_rsv[0] <= BEND_MAX + 1 ? proj.tune_rsv[0] - 1 : BEND_DEF;
    return v < 5 ? 5 : v;
}
static int bend_speed(void) { return proj.tune_rsv[1] && proj.tune_rsv[1] <= NBEND_MS ? proj.tune_rsv[1] - 1 : BEND_MS_DEF; }
static const char *const CLEAR_WHAT[3] = {"notes", "locks", "notes and locks"};
/* a pick ALGORITHM sets at once (a setting: SEL only leaves the list), as against a choice SEL then carries out */
static int pick_sets(int a)
{
    switch (a) {
    case A_FOLLOW: case A_USB_AUDIO: case A_LARGE_TYPE: case A_PLAYMODE: case A_FTYPE:
    case A_FX_HP: case A_FX_LP: case A_FX_SEND:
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
        trk_t s[NTRK_RUN - 1];          /* (T2-T6 at once: the tracks that run, pattern.h TEYP_LEGACY) */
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
#define HN18_Y 2                                     /* (the header's page name in 18B: its top, measured 2026-12-15) */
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
    if (loom_ink_k(c) >= 0) {                        /* (in a knob's colour: the shadow of its straight right and
                                                      * bottom edges; the round corners' comes with them, cv_blend) */
        int32_t rr = r < 1 ? 0 : r;
        for (int32_t i = rr; i < w - rr; i++)
            loom_fx(x + i, y + h - 1 + cv_oy, c, 256u);
        for (int32_t j = rr; j < h - rr; j++)
            loom_fx(x + w - 1, y + j + cv_oy, c, 256u);
    }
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
    int32_t c2 = f == &FONT_31 ? 28 : f == &FONT_23 ? 21 : f == &FONT_21 ? 19 : f == &FONT_19 ? 17 : 14;
    return (2 * top + h - 1 - c2) >> 1;
}
/* a tape's number in its pill, its ink in the pill's middle (2026-11-16: measured: the slant leans it right, the
 * advance leaves a pixel after it) */
#define PILL_LEAN(f) ((f) == &FONT_31 ? 3 : (f) == &FONT_12 ? 1 : 2)   /* (the lean's ink measured, 2026-12-13: 12 px 1, 18 and 23 2, 31 3; was h / 8 + 1, a px too far left) */
static void pill_text(int32_t px, int32_t py, int32_t pw, int32_t ph, const felucca_font_t *f, const char *s, uint16_t c)
{
    text_slant(px + (pw - text_w(f, s)) / 2 - PILL_LEAN(f), cap_y(py, ph, f), f, s, c);   /* (the slant's
                                                      * lean: more the taller, measured 2026-11-27) */
}
/* a tape's pill everywhere as pump by's (2026-12-13): 44 x 32 at its height, corners of 10 / 32, every tape's as wide
 * (the widest number's room) */
static int32_t tpill_w(const felucca_font_t *f, int32_t h)
{
    int32_t w = h * 44 / 32;
    for (int q = 0; q < TAPE_N; q++)
        if (text_w(f, TRK_LABEL(q)) + h / 2 + 2 > w)
            w = text_w(f, TRK_LABEL(q)) + h / 2 + 2;
    return w;
}
static int32_t tpill_ws(const felucca_font_t *f, int32_t h, const char *s)   /* (and wider for a longer name: FX I,
                                                      * FX II on Mix, 2026-12-14) */
{
    int32_t w = tpill_w(f, h), t = text_w(f, s) + h / 2 + 4;
    return t > w ? t : w;
}
static void tape_pill(int32_t x, int32_t y, int32_t w, int32_t h, const felucca_font_t *f, const char *s, uint16_t fill,
                      uint16_t ink)
{
    cv_round(x, y, w, h, h * 10 / 32, fill);
    pill_text(x, y, w, h, f, s, ink);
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
static const bands_t BANDS[6] = {{24, 24, 120, 144, 14, 158, 50, 208, 224},
                                 {30, 30, 82, 112, 24, 136, 72, 208, 224},
                                 {30, 30, 98, 128, 24, 152, 72, 224, 224},    /* (large, Steps: one hint row) */
                                 {24, 24, 64, 88, 14, 158, 50, 208, 224},     /* (two rows of knobs, ENV's Filter: the
                                                      * main band shorter, the second row at KNB_Y - KNB_ROW2) */
                                 {24, 24, 180, 208, 0, 208, 0, 208, 224},   /* (the tools: the card down to
                                                      * their keys, no knobs' row: 2026-11-16) */
                                 {24, 24, 184, 208, 0, 208, 0, 208, 224}};   /* (GLO's Tempo: no tag, no knobs: the card
                                                      * down to the hints, 2026-11-16) */   /* (the tape's tools on: no tag, the
                                                      * knobs up, the tools' keys in the 46 px below them) */
#define KNB_ROW2 54
/* the pages with two rows of knobs (PRESETS picks the row the knobs turn): ENV's Filter (the type; cutoff .. keytrk),
 * LFO's first (the type; rate, amount, dest), GLO's Master out (drums .. pump; pump by .. level) */
static uint8_t two_row[8];
static int sampler_on(void);                         /* (sampler.c: the sample engine's sampler, over Instrument) */
static void draw_sampler(void);                           /* (0: the upper row; each page opens on it) */
static int is_drum(int t);
static int sel_trk(void);
/* EDIT's Adjust on a synth track (2026-11-15): FAVORITE and RANDOM above, the engine's knobs below */
static int fm6_hidden(int p) { return p == TP_E1 || p == TP_E3 || p == TP_E4; }   /* fm6's Adjust: bright only */
static int adjust_two(void) { return 0; }        /* (RANDOM gone, its row with it: one row, the engine's four, 2026-12-15) */   /* (a sample kit's Kit 2: one row, 2026-11-28) */   /* (a kit's: one row since
                                                      * 2026-11-27, its FAVORITE and RANDOM on Combination) */
static int fx_pick_of(int trk);
static int fx_pick_type(int pick);
static int fx_page_type(int p) { return fx_pick_type(fx_pick_of(p == P_FX1 ? AUX_FX1 : AUX_FX2)); }
static int fx_delay_page(int p)                      /* FX I, II with a delay or a lofi on: one card (2026-11-16; the
                                                      * lofi 2026-11-18: rate, bits, smooth; no LP, HP, width) */
{
    return p == P_FX1 || p == P_FX2;                 /* (every effect one card, 2026-11-25: chorus, phaser, the
                                                      * reverbs too) */
}
static int is_drum(int t);
static int filter_card(int p)                        /* ENV's Filter on a synth (2026-11-18): one card, KNOB 1 the low cut,
                                                      * KNOB 2 the high cut */
{
    int t = sel_trk();
    return p == P_FILTER && t < NTRK && !is_drum(t);
}
static int env_card(int p)                           /* ENV's Envelope on a synth (2026-11-19): one card, as the Filter's */
{
    int t = sel_trk();
    return p == P_ENV && t < NTRK;                   /* (a kit's too: its key's, 2026-11-21) */
}
static int adjust_card(int p);
static int ukit_card(int p);
static void draw_adjust(void);
static int adj_slot(int trk, int i);
static const felucca_font_t *fit_big(const char *t, int32_t w);
static int play_card(int p)                          /* EDIT's Polyphony on a synth (2026-11-19): one card */
{
    int t = sel_trk();
    return p == P_PLAY && t < NTRK && !is_drum(t);
}
static int pitch_card(int p)                         /* EDIT's Pitch on a synth (2026-11-19): one card */
{
    int t = sel_trk();
    return p == P_PLAY2 && t < NTRK && !is_drum(t);
}
static int kit_filter_card(int p)                    /* ENV's Filter on a kit (2026-11-25): one card, the key's */
{
    int t = sel_trk();
    return p == P_FILTER && t < NTRK && is_drum(t);
}
static int two_rows_page(int p) { return (p == P_FILTER && !filter_card(p) && !kit_filter_card(p)) || p == P_LFO || ((p == P_FX1 || p == P_FX2) && !fx_delay_page(p)) ||
                                         (p == P_ENGINE && adjust_two()) || p == P_SETUP; }   /* (System Settings: a card, 2026-12-02) */
#define ACT_ROW two_row[ui.page == P_FILTER ? 0 : ui.page == P_LFO ? 1 : ui.page == P_MASTER3 ? 2 : ui.page == P_FX1 ? 3                         : ui.page == P_ENGINE ? 5 : ui.page == P_SETUP || ui.page == P_STATUS ? 6 : ui.page == P_SOUND ? 7 : 4]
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
/* Engine's model knob (2026-11-27): cane's and voile's model, jacquard's table, fm6's algorithm; none (-1) on the
 * others */
static int model_param(int eg)
{
    return eg == EG_CANE || eg == EG_VOILE || eg == EG_JACQUARD ? TP_E1 : eg == EG_FM6 ? TP_X1 : -1;
}
/* the sample engine (2026-11-25): a track on a user sample, its slot (R22: its settings kept apart from the songs);
 * a track on a user kit, the kit (R25); -1 none */
static int uslot_of(int t)
{
    int u = t < NTRK ? proj.trk[t].par[TP_E1] : -1;   /* (any sample's number, a factory one's too, 2026-11-26) */
    return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_SAMPLE && u >= 0 && u < SMP_NSET && u < smp_slots() ? u : -1;
}
static int ukit_of(int t)
{
    int k = t < NTRK ? proj.trk[t].par[TP_E1] - smp_slots() : -1;
    return t < NTRK && proj.trk[t].par[TP_ENGINE] == EG_SAMPLE && k >= 0 && k < SMP_NUKIT ? k : -1;
}
/* a page's name: a drum track's Play page is its Key page, its Filter env page the kit's envelope */
static int sampler_on(void);
/* (2026-12-02) a choice confirmed (a question, Projects' GO, Tempo's TAP, the sampler's DONE): by the button marked SEL
 * as ever; elsewhere the buttons SEL and EDIT stay swapped (device/panel.c) */
static int sel_confirm(void)
{
    return ui.ask || ui.page == P_SAVE || ui.page == P_METRO || (ui.page == P_SREC && sampler_on());
}
static uint32_t sel_swap(uint32_t b)             /* (B_SEL's and B_EDIT's bits swapped) */
{
    const uint32_t s = b >> B_SEL & 1u, e = b >> B_EDIT & 1u;
    return (b & ~(1u << B_SEL | 1u << B_EDIT)) | s << B_EDIT | e << B_SEL;
}
static int kit_x_page(int t);
static const char *page_name_of(int p, int trk)
{
    if (is_drum(trk) && p == P_PLAY)                /* (a kit's key: its one Adjust page, 2026-12-02) */
        return "Adjust";
    if (is_drum(trk) && p == P_ENV2)
        return "Kit env";
    if (is_drum(trk) && p == P_PLAY2)
        return "Sends";
    if (trk < NTRK && !is_drum(trk) && !is_aux(trk) && p == P_PLAYERS3 && proj.trk[trk].par[TP_PLAYER] % NPL == PL_RAND)
        return "Players 3";                          /* (the arp's page 3 is Hold) */
    if (trk < NTRK && p == P_SUB && ukit_of(trk) >= 0)
        return "Kit";                                /* (a user kit: its keys' samples, 2026-11-25) */
    if (trk < NTRK && p == P_ENGINE && ukit_of(trk) >= 0)
        return "Sample Parameters";                  /* (the key's sample: start, length, mode, level; 2026-11-28; Kit 2
                                                      * until 2026-12-15) */
    if (trk < NTRK && p == P_SUB && proj.trk[trk].par[TP_ENGINE] == EG_SAMPLE)
        return "Loop";
    if ((is_drum(trk) || 0) && p == P_SUB)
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
#define CIN_NOTE 3
static int recording(void) { return seq.rec || seq.rec_wait || ui.rec_armed; }
static int page_btn_held(int b);
static int home_held(void) { return ui.btn >> B_HOME & 1u; }
static int snd_page(int p) { return (p >= P_ENGINE && p <= P_PLAYERS3) || p == P_SOUND || p == P_CHORDS || p == P_SCALE ||
                                   p == P_STEP || p == P_REFINE || p == P_SREC; }   /* a track's pages */
static int seq_tools(void) { return ui.seq_lat; }
/* the Tape page's knobs, in one place (the turning, the hints, the pictures and their colours all ask here; 2026-11-20):
 * KNOB 1 the tools' switch; the tools open: KNOB 2 QUANT, the loop's IN and OUT on 3 and 4; else IN and OUT on 2 and 3.
 * The knob's number from 0 (-1: none) */
static int tape_k_quant(void) { return seq_tools() ? 1 : -1; }
static int tape_k_in(void) { return 2; }   /* (OUT: the next; KNOB 3 and 4 in each mode, 2026-11-21) */   /* the white keys the tape's tools (SEL opens them, 2026-11-20:
                                                      * SEQ is the step sequencer's) */
static int pfx_mode(void) { return ui.pfx && ui.page == P_ARRANGE && !seq_tools() && !lst.open; }   /* the punch-in FX */
/* the menus whose foot is the four knobs (the page dots by SELECT, the track by ALGORITHM; no hint lines): EDIT, FX,
 * ENV, LFO, ARP */
static uint32_t knob_live(void);                     /* (the hints: the knobs with a job here) */
static int page_global(int p)                        /* (on every tape alike: no tape's pill in the hints) */
{
    return p == P_MASTER || p == P_MASTER3 || p == P_SETUP || p == P_FLOW || p == P_STATUS || p == P_TUNE ||
           p == P_METRO || p == P_CLICK || p == P_TEMPO || p == P_SAVE || p == P_GLFO || p == P_FX1 || p == P_FX2 || p == P_GFX ||
           p == P_CHAIN || p == P_DEBUG || p == P_MIDIDBG || p == P_MIDIDIAG;   /* (Scene Chain: the song's, 2026-12-14) */   /* (Master LFO: all tapes, 2026-11-21) */
}
static int knob_foot(void)
{
    int b = PAGE_BTN[page_group(ui.page)].btn;
    return b == B_EDIT || b == B_FX || b == B_ENV || b == B_LFO || b == B_ARP || b == B_GLO || ui.page == P_ARRANGE ||
           b == B_SAVE || b == B_SEQ;                 /* (SEQ's sequencer too, 2026-11-20) */                              /* (Projects: its knobs in the hints, 2026-11-17) */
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
    return e == EG_RAYON || e == EG_KNIT || e == EG_FM6 || (e == EG_SAMPLE && (m == SM_LOOP || m == SM_PINGPONG)) ||   /* (the
                                                                                     * sample's loop page: looping) */
           kit_x_page(t) || ukit_of(t) >= 0;         /* (a user kit: its Kit page there, 2026-11-25) */
}
/* EDIT's pages on an instrument (2026-11-27, the rework): Instrument; a synth's Engine; Adjust; the engine's own page
 * (a kit's Adjust 2, a sample kit's Kit, a looping sample's Loop, knit's, rayon's, fm6's Sub); Polyphony; a synth's
 * Pitch; a sample's Sample Record last. Their count */
static int edit_pages(int trk, uint8_t *o)
{
    int n = 0, eg = proj.trk[trk].par[TP_ENGINE] % NENGINE, drum = is_drum(trk), smp = eg == EG_SAMPLE;
    o[n++] = P_SOUND;
    if (!smp)                                        /* (a kit's too: its name, its keys, the heart, 2026-11-27) */
        o[n++] = P_REFINE;
    if (drum) {                                      /* a kit: Preset, Combination, Adjust (model, random, level: P_PLAY,
                                                      * 2026-12-02; its model's knobs gone) */
        o[n++] = P_PLAY;
        o[n++] = P_QUANT;                            /* (after Adjust: no Polyphony, 2026-12-13) */
        return n;
    }
    if (!smp)                                        /* (a sample, a sample kit: no Adjust, 2026-11-27) */
        o[n++] = P_ENGINE;
    if (smp)                                         /* (the Sample Recorder before Kit / Loop, the user 2026-12-18) */
        o[n++] = P_SREC;
    if (x_page(trk) && smp)                          /* (Sub hidden: knit's osc 2, sub, noise, rayon's fall, fm6's
                                                      * ratios kept as the presets set them, 2026-12-15; a sample's Loop,
                                                      * a sample kit's Kit stay) */
        o[n++] = P_SUB;
    if (smp && ukit_of(trk) >= 0)                    /* (a sample kit: Kit 2 after Kit, 2026-11-28) */
        o[n++] = P_ENGINE;
    o[n++] = P_PLAY;
    o[n++] = P_QUANT;                                /* (after Polyphony, 2026-12-13) */
    if (!drum && !smp)
        o[n++] = P_PLAY2;
    return n;
}
static int group_n(int g)
{
    int trk = sel_trk(), b = PAGE_BTN[g].btn;
    if (b == B_EDIT && trk < NTRK) {
        uint8_t o[8];
        return edit_pages(trk, o);
    }
    if (b == B_EDIT)                                 /* (grp_page: the conductor's Sub third; a kit, an FX track: two) */
        return is_aux(trk) ? 2
             : is_drum(trk) ? (x_page(trk) ? 4 : 3)   /* (a kit: no Sends here, FX's FX Sends has them) */
             : ukit_of(trk) >= 0 ? 4                /* (a sample kit: no Pitch, 2026-11-27) */
             : x_page(trk) ? 5 : 4;   /* (an instrument: Sound first) */      /* (a kit: Engine, Key, Sends: the key's own; Engine 2 after Engine when the
                                          * key's model has eight knobs) */
    if (b == B_ARP)                                  /* (grp_page: Players, Players 2, Hold the arp's; the Weave
                                                      * page went with the patterns) */
        return is_aux(trk) || is_drum(trk) ? 1 : 3;   /* (Scale, the Arpeggiator, then Chords: 2026-11-20) */
    if (b == B_ENV)                                  /* (fm6: Filter only, its patch's own envelopes, 2026-11-27) */
        return trk < NTRK && proj.trk[trk].par[TP_ENGINE] % NENGINE == EG_FM6 ? 1 : 2;                                    /* (Envelope, Filter; a kit's the key's, its own Kit env and Kit
                                                      * filter gone, 2026-11-25) */
    if (b == B_LFO)
        return 7;                                    /* (Global: Sound, 2026-12-02: grp_page's LFOP; the tape's LFO
                                                      * gone) */
    if (b == B_FX && 0)
        return 2;                                    /* (grp_page: FX I, FX II: no Character, no Sends; the Throws went
                                                      * with the patterns) */
    if (b == B_FX)
        return 2;                                    /* (Sends, Character last; FX I, II, Background Noise: GLO's,
                                                      * 2026-11-25) */
    if (b == B_GLO)
        return 5 + 3 * dbg_on;   /* (DEBUG, MIDI, MIDI Diag: unlocked) */                                    /* (Global: Setup, 2026-12-02: grp_page's GLOP) */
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
/* a user kit (R25): the kit's key (0..15) a white key w plays at the keys' octave; the 27 keys from F3 as synth.c
 * smp_prep wraps them, an octave up or down alike (2026-11-26) */
static int ukit_key(int w)
{
    int k = WHITE_K[w % 16] + 12 * key_oct();    /* (past the kit's keys: none, -1; folded back, the lights
                                                  * came round again, 2026-11-26) */
    for (int i = 0; i < 16; i++)
        if (WHITE_K[i] == k)
            return i;
    return -1;
}
static void key_oct_set(int o)
{
    int t = inst_trk();
    proj.trk[t].rsv[3] = (uint8_t)(CT_OLD[ch_type(t)] | (uint32_t)(o + 8) << 4);   /* (the chord's kind kept) */
}
static int grp_page(int g, int i)
{
    if (PAGE_BTN[g].btn == B_SEQ)                    /* (SEQ: the Sequencer, Scene Chain, 2026-12-14) */
        return P_STEP;                               /* (Scene Chain on GLO since 2026-12-14) */
    if ((PAGE_BTN[g].btn == B_ENV || PAGE_BTN[g].btn == B_LFO) && 0)
        return P_ENGINE;                             /* (a MIDI track has no sound to shape: its knobs instead) */
    if (PAGE_BTN[g].btn == B_EDIT && sel_trk() < NTRK) {   /* an instrument: its pages (edit_pages, 2026-11-27) */
        uint8_t o[8];
        int n = edit_pages(sel_trk(), o);
        return o[i < 0 ? 0 : i >= n ? n - 1 : i];
    }
    if (PAGE_BTN[g].btn == B_EDIT && sel_trk() < NTRK && is_drum(sel_trk())) {   /* a kit: Engine, (Engine 2,) Key; its
                                                      * sends: FX's FX Sends */
        static const uint8_t KP[3] = {P_ENGINE, P_SUB, P_PLAY};
        return x_page(sel_trk()) ? KP[(i % 3 + 3) % 3] : KP[(i % 2 + 2) % 2 ? 2 : 0];
    }
    if (PAGE_BTN[g].btn == B_EDIT && sel_trk() < NTRK && (proj.trk[sel_trk()].par[TP_ENGINE] == EG_SAMPLE ||
        is_drum(sel_trk()) || 0) && x_page(sel_trk())) {  /* a looping sample: its Loop page second, after Engine (a
                                                      * kit's key of eight knobs: Engine 2) */
        static const uint8_t SMPP[4] = {P_ENGINE, P_SUB, P_PLAY, P_PLAY2};
        if (ukit_of(sel_trk()) >= 0)             /* (a sample kit: Adjust, Kit, Polyphony; no Pitch, 2026-11-27) */
            return SMPP[(i % 3 + 3) % 3];
        return SMPP[i & 3];
    }
    if (PAGE_BTN[g].btn == B_FX && 0)
        return P_FX1 + i % 3;                        /* (a MIDI track: no sound for Character or Sends) */
    if (PAGE_BTN[g].btn == B_ARP) {
        static const uint8_t ARPP[3] = {P_PLAYERS, P_PLAYERS2, P_PLAYERS3};
        static const uint8_t OTHER[2] = {P_PLAYERS, P_PLAYERS2};
        int trk = sel_trk();
        int n = group_n(g);
        if (is_aux(trk) || is_drum(trk))
            return is_drum(trk) ? P_SCALE : P_PLAYERS;   /* (a kit: Scale, saying it has none, 2026-11-20) */
        i = (i % n + n) % n;
        (void)ARPP, (void)OTHER;
        return i == 0 ? P_SCALE : i == 1 ? P_PLAYERS : P_CHORDS;   /* Scale (2026-11-20), the Arpeggiator, Chords */
    }
    if (PAGE_BTN[g].btn == B_ENV && sel_trk() < NTRK && proj.trk[sel_trk()].par[TP_ENGINE] % NENGINE == EG_FM6)
        return P_FILTER;                             /* (fm6: no Envelope, 2026-11-27) */
    if (PAGE_BTN[g].btn == B_FX)                     /* FX: Sends, then Character (2026-11-25) */
        return (i % 2 + 2) % 2 ? P_CHARACTER : P_SENDS;
    if (PAGE_BTN[g].btn == B_LFO) {                  /* (Global: Sound, 2026-12-02: the tape's LFO, then every tape's) */
        static const uint8_t LFOP[7] = {P_FX1, P_FX2, P_GFX, P_GLFO, P_MASTER, P_MASTER3, P_MIX};   /* (Mix last, 2026-12-05) */
        return LFOP[(i % 7 + 7) % 7];
    }
    if (PAGE_BTN[g].btn == B_GLO) {                  /* GLO (2026-11-25): the effects, the mix, the master, then the
                                                      * tempo, tuning, bend and the settings */
        static const uint8_t GLOP[8] = {P_CHAIN, P_METRO, P_TUNE, P_TEMPO, P_STATUS, P_DEBUG, P_MIDIDBG, P_MIDIDIAG};   /* (the
                                                      * secret menu: DEBUG, MIDI, MIDI Diag, the user 2026-12-19) */   /* (DEBUG and MIDI: unlocked on System,
                                                      * the user 2026-12-18) */   /* (MIDI after DEBUG, unlocked with it, 2026-12-18) */   /* (Scene Remix first, the user 2026-12-18) */   /* (Debug: unlocked, 2026-12-18) */   /* (Scene Chain after Pitch
                                                      * Bend, 2026-12-14) */   /* (the metronome on Tempo again,
                                                      * 2026-12-13) */   /* (the sound's pages: LFO's,
                                                      * 2026-12-02) */
        return GLOP[(i % (5 + 3 * dbg_on) + 5 + 3 * dbg_on) % (5 + 3 * dbg_on)];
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
        {TP_E1, TP_E2, TP_E3, TP_E4}, {TP_VMODE, TP_PORTA, -1, -1}, {TP_OCT, -1, -1, -1},   /* (bend, level: gone,
                                                      * 2026-11-14: a tape's level is GLO's Mix's) */
        {TP_X1, TP_X2, TP_X3, TP_X4},
        {TP_A, TP_D, TP_S, TP_R},
        {TP_CUT, TP_RES, TP_FENV, TP_KTRK}, {TP_FA, TP_FD, TP_FS, TP_FR}, {TP_CUT, TP_RES, TP_FENV, TP_KTRK},
        {TP_CTYPE, TP_CAMT, TP_CTONE, TP_CMIX},
        {-1, TP_SEND1, TP_SEND2, -1},              /* (FX Sends: KNOB 2, 3; KNOB 1 a kit's key; no level, no pan) */
        {TP_E1, TP_E2, TP_E3, TP_E4}, {TP_E1, TP_E2, TP_E3, TP_E4},
        {TP_LTYPE, TP_LSPEED, TP_LAMT, TP_LDEST},
        {TP_LX, TP_LX2, -1, -1}, {TP_PLAYER, TP_P1, TP_P2, TP_P3}, {TP_AP1, TP_AP2, TP_AP3, TP_AP4},
        {TP_P4, -1, -1, -1}, {-1, TP_LEVEL, TP_PAN, -1}};   /* (2026-12-15: KNOB 1 the tape, 2 the level, 3 the pan) */   /* (Mix: KNOB 1 the level, 2 the pan; the sends FX's,
                                                      * 2026-11-16) */
    (void)sizeof(char[sizeof M / sizeof M[0] == P_MIX - P_ENGINE + 1 ? 1 : -1]);   /* (a row a page) */
    if (p < P_ENGINE || p > P_MIX || k < 0 || k > 3)
        return -1;
    if (fx_page(p))                                  /* (the effect tracks' own knobs, whatever trk is) */
        return M[p - P_ENGINE][k];
    if (p == P_SENDS)                                /* (a kit's: the key's own, below) */
        return is_aux(trk) || k < 1 || k > 2 ? -1 : is_drum(trk) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_SEND1 + k - 1)
                                                        : M[p - P_ENGINE][k];
    if (p == P_CHORDS)                               /* (ARP's Chords: the track's rsv, no parameter) */
        return -1;
    if (p == P_CHARACTER)                            /* (a kit's: the whole kit's, after its bus filter) */
        return is_aux(trk) ? -1 : M[p - P_ENGINE][k];
    if (is_aux(trk)) {
        if (p == P_MIX)                              /* (the conductor and the throws: no sound, no fader) */
            return k == 1 && is_fx(trk) ? TP_LEVEL : -1;   /* (KNOB 2, 2026-12-15) */
        if (p == P_ENGINE)
            return TP_E1 + k;
        if (p == P_PLAY && is_fx(trk)) {             /* an FX track's page 2: high-pass, low-pass, a delay's PING WIDTH */
            static const int8_t F2[4] = {TP_FENV, TP_CUT, -1, TP_FX_WIDTH};
            return k == 3 && fx_pick_type(fx_pick_of(trk)) != FXT_DELAY ? -1 : F2[k];
        }
        return -1;
    }
    if (!is_drum(trk) && k == 0 && ((p == P_ENGINE && model_param(proj.trk[trk].par[TP_ENGINE] % NENGINE) == TP_E1) ||
                                    (p == P_SUB && model_param(proj.trk[trk].par[TP_ENGINE] % NENGINE) == TP_X1)))
        return -1;                                   /* (the model: Engine's, 2026-11-27) */
    if (is_drum(trk)) {
        int key = ui.dsound % DL_NSOUND;
        if (p == P_ENGINE)
            return TP_DRUM(key, DP_K1 + k);
        if (p == P_SUB)                              /* the key's knobs 5..8 (a model's with eight) */
            return kit_x_page(trk) ? TP_DRUMX(key, k) : -1;
        if (p == P_PLAY) {
            static const uint8_t K2[3] = {DP_MODEL, DP_RANDOM, DP_VOLUME};   /* (no pan: 2026-11-16) */
            return k < 3 ? TP_DRUM(key, K2[k]) : -1;
        }
        if (p == P_ENV) {                            /* the key's own envelope */
            static const uint8_t KE[3] = {DP_LAG, DP_ATTACK, DP_DECAY};   /* (lag first, no hold: 2026-11-21) */
            return k < 3 ? TP_DRUM(key, KE[k]) : -1;
        }
        if (p == P_FILTER) {                         /* the kit's filter as a synth's: the key's low cut, high cut,
                                                      * drive (2026-11-27, DF_LH; the bus's until then) */
            static const uint8_t KF[2] = {DP_RES, DP_CUT};   /* (no drive: 2026-12-02) */
            return k < 2 ? TP_DRUM(key, KF[k]) : -1;
        }
        if (p == P_MIX)                              /* (a kit: its level, its pan, as any) */
            return M[p - P_ENGINE][k];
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
static uint8_t say_tool;                             /* (ui.c: the tape tool speaking now, its picture + 1; say takes it) */
#define SAY_FLOPPY 200                               /* (say_tool: the floppy, SAVED's) */
static void act_save(float cx, float cy, float sc, uint16_t c);
static void tool_icon(int i, float x, float y, uint16_t c);
static uint16_t tool_bg = RGB(252, 249, 242);          /* (what a tool's picture lies on: the tools' keys) */
/* the tools' white keys (2026-12-14: REDO gone, the rest a key left, CHAIN on the last): key i's tool (0 undo, 2 split,
 * 3 glue, 4 lift, 5 drop, 6 erase bar, 7 loop, 8 blank bar, 9 memo set, 10 memo jump, 11 chain), -1 none */
static int key_tool(int i)                           /* the tool on white key i (2026-12-14: 1 undo, 2 split, 3 glue, 4 lift,
                                                      * 5 drop, 6 erase bar, 7 new bar, 8 memo set, 9 memo jump, 10 chain,
                                                      * 11 loop) */
{
    static const int8_t T[11] = {0, 2, 3, 4, 5, 6, 8, 9, 10, 11, 7};
    return i >= 0 && i < 11 ? T[i] : -1;
}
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
/* (2026-11-21) the battery lying, the nub at the right, three bars from the left; its percent right of it (the
 * reading between 501 and 621 counts: the bars' thresholds 531 / 561 / 591 a quarter each) */
#define BATT_HW (LARGE ? 24 : 18)
static int batt_pct(void)
{
    int32_t r = plat_battery_raw();
    return r <= 0 ? -1 : clampi((int)((r - 501) * 100 / 120), 0, 100);
}
static void draw_batt_h(int32_t x, int b)
{
    const int32_t h = LARGE ? 14 : 10, y = LARGE ? 7 : 6, w = BATT_HW - 3;
    const int pc = batt_pct();                       /* (the bars by the percent, 2026-11-25: 70..100 three, 30..69
                                                      * two, 15..29 one, under 15 none; red under 20 %) */
    uint16_t c = pc >= 0 ? (pc < 20 ? K_REC : K_DIM) : b >= 0 && b <= 1 ? K_REC : K_DIM;
    if (pc >= 0 && b != 4)
        b = pc >= 70 ? 3 : pc >= 30 ? 2 : pc >= 15 ? 1 : 0;
    cv_round(x + w, y + h / 2 - 2, 3, 4, 0, c);
    cv_round(x, y, w, h, 2, c);
    cv_round(x + 1, y + 1, w - 2, h - 2, 1, K_BG);
    if (b == 4) {                                    /* (USB powers it: the bolt, lying) */
        const float cy = (float)y + (float)h * 0.5f, x0 = (float)x + 3.0f, x1 = (float)(x + w) - 3.0f, xm = (x0 + x1) * 0.5f;
        cv_linef(x0, cy + 1.5f, xm + 1.0f, cy - 1.5f, K_TEXT, 1.4f);
        cv_linef(xm + 1.0f, cy - 1.5f, xm - 1.0f, cy + 1.5f, K_TEXT, 1.4f);
        cv_linef(xm - 1.0f, cy + 1.5f, x1, cy - 1.5f, K_TEXT, 1.4f);
        return;
    }
    for (int i = 0; i < b && i < 3; i++) {           /* (all as wide, 2026-11-25) */
        const int32_t bw = (w - 4 - 2) / 3;
        cv_rect(x + 2 + i * (bw + 1), y + 2, bw, h - 4, c == K_REC ? K_REC : K_TEXT);
    }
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
static uint8_t ci_beat, ci_ph;                       /* the count-in's beat (0-3), its hop's sixteenth */
/* the loop's place in a menu (2026-11-20): the loop on and the roll not on the screen, a small loop right of the
 * page's name, grey (a ring at each end, a line between), a tick on the line where the playhead is in the loop (as
 * long whatever the loop's length). -1: none, else the tick's pixel 0 .. HL_LEN */
#define HL_LEN 78                                    /* (at the right, three times its first length: 2026-11-20;
                                                      * shorter where the name needs the room) */
static int hdr_loop_at(void)
{
    const tape_t *T = &pats.tape;
    uint32_t a, b, p;
    if (ui.page == P_ARRANGE || !T->loop_on || T->loop_out <= T->loop_in || (ui.page == P_SREC && sampler_on()))
        return -1;                               /* (the sampler: none, 2026-11-20) */
    a = (uint32_t)T->loop_in * TAPE_TPB, b = (uint32_t)T->loop_out * TAPE_TPB, p = tape_now();
    p = p < a ? a : p > b ? b : p;
    return (int)((p - a) * HL_LEN / (b - a));
}
static void hdr_loop(int32_t x, int32_t cy, int at, int32_t len)   /* (at: 0 .. HL_LEN; len its line's) */
{
    /* (bolder, 2026-12-13: rings 2 px, the line 3, the tick 3 wide) */
    cv_round(x, cy - 5, 11, 11, 5, K_DIM);           /* (the rings) */
    cv_round(x + 2, cy - 3, 7, 7, 3, K_BG);
    cv_round(x + 11 + len, cy - 5, 11, 11, 5, K_DIM);
    cv_round(x + 13 + len, cy - 3, 7, 7, 3, K_BG);
    cv_rect(x + 10, cy - 1, len + 2, 3, K_DIM);      /* (the line) */
    cv_rect(x + 10 + at * len / HL_LEN, cy - 5, 3, 11, K_TEXT);   /* (where it plays) */
}
static void knob_c_try(void);
static void draw_header(void)
{
    knob_c_try();
    char t[40];
    int mh = 0, hl = hdr_loop_at();
    int msg = plat_ms() < ui.msg_until, rec = recording(), ext = seq.ext, ask = ui.ask, cnt = seq.count_in;
    uint32_t h = hash_u(2166136261u, ui.page | (uint32_t)msg << 8 | (uint32_t)ui.dirty << 9 | (uint32_t)rec << 11 |
                                         (uint32_t)ext << 12 | (uint32_t)ask << 14 | (uint32_t)proj.tempo_x10 << 16);
    h = hash_u(h, (uint32_t)(plat_battery() + 1) | (uint32_t)(PAGE_BTN[page_group(ui.page)].btn == B_GLO) << 16 |
                  (uint32_t)(batt_pct() + 1) << 20);
    h = hash_u(h, (uint32_t)cnt | (uint32_t)playing() << 8 | (uint32_t)is_drum(sel_trk()) << 9 |
                      (uint32_t)page_trk(ui.page) << 10 | (uint32_t)trk_ink(page_trk(ui.page)) << 16);
    h = hash_u(h, (uint32_t)seq.rec_wait << 24 | (uint32_t)(hl + 1) << 8);
    h = hash_u(h, seq_tools() ? (uint32_t)pats.tape.n * 100u / TAPE_NEV + 1u : 0u);   /* (the tools: how full, 2026-12-02) */
    if (cnt && playing()) {                          /* (the count-in's dots: the beat, its hop in sixteen steps) */
        float fp = 0.0f;                             /* (the meter's beats, the click's own: as Tempo's dots, 2026-11-18) */
        int sb = seq_meter_now(&seq, &fp);
        uint32_t beat = sb < 0 ? 0u : (uint32_t)sb, ph = (uint32_t)(fp * 16.0f);
        ci_beat = (uint8_t)beat;
        ci_ph = (uint8_t)(ph > 15u ? 15u : ph);
        h = hash_u(h, 0xC1000000u | ci_beat << 4 | ci_ph);
    }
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
    h = hash_u(h, (uint32_t)mh ^ (uint32_t)(seq.rec && playing()) << 30);   /* (the red dot, 2026-12-13) */
    if (h == ui.sig[0])
        return;
    ui.sig[0] = h;
    cv_begin(240, HDR_H, K_BG);
    if (ask) {
        alert_box(AL_ASK);
        if (text_w(&FONT_15B, ui.ask_q) <= 206)
            cv_text(AL_X, 4, &FONT_15B, ui.ask_q, K_TEXT);
        else if (text_w(&FONT_15, ui.ask_q) <= 208)
            cv_text(AL_X, 5, &FONT_15, ui.ask_q, K_TEXT);
        else if (text_w(&FONT_12, ui.ask_q) <= 232 - AL_X)
            cv_text(AL_X, 5, &FONT_12, ui.ask_q, K_TEXT);
        else {                                       /* (too long for one line: two, split after ". ",
                                                      * 2026-11-25: the sample's erase) */
            const char *dot = 0;
            for (const char *c = ui.ask_q; c[0] && c[1]; c++)
                if (c[0] == '.' && c[1] == ' ')
                    dot = c;
            if (dot) {
                char l1[48];
                int n = (int)(dot - ui.ask_q) + 1;
                for (int i = 0; i < n; i++)
                    l1[i] = ui.ask_q[i];
                l1[n] = 0;
                text_fit(AL_X, 0, &FONT_12, l1, 232 - AL_X, K_TEXT);
                text_fit(AL_X, 9, &FONT_12, dot + 2, 232 - AL_X, K_TEXT);
            } else
                text_fit(AL_X, 5, &FONT_12, ui.ask_q, 232 - AL_X, K_TEXT);
        }
    } else if (cnt && playing()) {                   /* the count-in: Tempo's four dots, the beat's one hopping, white
                                                      * (no words, 2026-11-16) */
        float by = (float)HDR_H - 7.0f;
        const int nb = METER_NUM[meter_i()];
        const float sp = nb > 1 ? fm_minf(18.0f, 150.0f / (float)(nb - 1)) : 0.0f;
        for (int i = 0; i < nb; i++) {
            float x = 120.0f - sp * (float)(nb - 1) * 0.5f + (float)i * sp, up = 0.0f, r = i ? 3.0f : 4.0f;
            if (ci_beat == i)
                up = ((float)HDR_H - 15.0f) * fm_sin_turns((float)ci_ph / 32.0f);
            cv_dotf(x, by - up, r, ci_beat == i ? RGB(250, 250, 250) : K_DIM);
        }
    } else if (msg) {
        int no = ui.msg_no;
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
#define hdr_cut(f, s, room) hdr_cut_(f, s, room)
#else
#define hdr_cut(f, s, room) ((void)0)
#endif
        int32_t x;
        alert_box(no ? AL_NO : ui.msg_kind);
        if (ui.msg_tool == SAY_FLOPPY) {             /* (saved: a floppy where the mark was) */
            cv_round(5, 3, 20, HDR_H - 6, 4, K_PANEL);
            act_save(15.0f, (float)HDR_H * 0.5f + 1.0f, 0.36f, K_TEXT);
        } else if (ui.msg_tool) {                    /* a tape tool's: its own picture where the mark was (no
                                                      * badge: it stays inside the frame, 2026-11-16) */
            static const int8_t NUDGE[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 2, 0};   /* (the memo's arrows reach up) */
            int t = (ui.msg_tool - 1) % 12;
            cv_round(5, 3, 20, HDR_H - 6, 4, ui.msg_no ? K_PANEL2 : K_PANEL);   /* (the mark gone) */
            tool_icon(t, 15.0f, (float)HDR_H * 0.5f + (float)NUDGE[t], K_TEXT);
        }
        {   /* (large type: a long first part a size down, the second after it as room allows) */
            const felucca_font_t *mf = LARGE && text_w(&FONT_15B, ui.msg[0]) > 140 ? &LFONT_B : &FONT_15B;
            x = cv_text(AL_X, LARGE ? cap_y(0, HDR_H, mf) : 4, mf, ui.msg[0], K_TEXT);
        }
        {   /* the second part smaller when it does not fit (cut only past the smallest) */
            int32_t room = 232 - (x + 8);
            const felucca_font_t *f = text_w(&FONT_15B, ui.msg[1]) <= room ? &FONT_15B
                                    : text_w(&FONT_15, ui.msg[1]) <= room ? &FONT_15
                                    : !LARGE || text_w(&FONT_12, ui.msg[1]) <= room ? &FONT_12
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
                text_fit(x + 8, LARGE ? cap_y(0, HDR_H, f) : f == &FONT_12 ? 6 : 4, f, ui.msg[1], room, K_DIM);
            }
        }
    } else if (seq.rec_wait && playing()) {      /* recording on the first note: waiting for it */
        cv_text(8, 4, &FONT_15B, "Play a note", K_TEXT);
    } else {                                     /* the menu's button and the page's name first, then the track
                                                  * (its meter, its pill); at the right the battery, the tempo, REC
                                                  * and the CPU's load. Tape (HOME): no button, no name */
        int32_t r = 232, x = 8, py = LARGE ? 3 : 4, ph = LARGE ? 24 : 17;   /* (large type: taller pills, 30 px) */
        int home = ui.page == P_ARRANGE;
        const int bb = PAGE_BTN[page_group(ui.page)].btn;
        const char *bn = bb == B_LFO ? "GLOBAL - SOUND" : bb == B_GLO ? "GLOBAL - GENERAL" : BTN_LABEL[bb];   /* (2026-12-02;
                                                      * the menus' long names, the user 2026-12-15) */
        const char *pn = page_name_of(ui.page, sel_trk());   /* (SAVE: "Projects", 2026-11-17) */
        if (s_eq(bn, "FX"))
            bn = "EFFECTS";
        else if (s_eq(bn, "SEL"))
            bn = "INSTRUMENT";
        else if (s_eq(bn, "ENV"))
            bn = "ENVELOPE";
        else if (s_eq(bn, "SAVE"))
            bn = "GLOBAL - SAVE", pn = "";       /* (no "Projects" after it, the user 2026-12-15) */
        else if (s_eq(bn, "SEQ"))
            bn = "SEQUENCER", pn = "";           /* (no "Sequencer" after it) */
        {                                        /* (every page's name in capitals, the user 2026-12-15) */
            static char pu[32];
            int i = 0;
            for (; pn[i] && i < 31; i++)
                pu[i] = pn[i];
            pu[i] = 0;
            pn = upcase(pu);
        }
        int32_t w = text_w(&FONT_12B, bn) + 6 + (LARGE ? 4 : 0);   /* (bold, the user 2026-12-15) */
        int st = snd_page(ui.page) && !knob_foot(), pt = page_trk(ui.page);
                                                     /* (EDIT's pages: the track by ALGORITHM, in the footer) */
        const char *tn = TRK_LABEL(pt);
        int32_t tw = st ? 9 + tpill_ws(&FONT_12, ph, tn) + 6 : 0;   /* (the meter, the track's pill,
                                                      * the gap; teyp: room for the slant) */
        if (st && !home) {                       /* the track at the far right: its meter's well and level, its pill */
            int32_t pw = tw - 9 - 6;
            r -= pw;
            tape_pill(r, py, pw, ph, &FONT_12, tn, PILL_DARK, K_BG);
            r -= 9;
            cv_round(r, py, 5, ph, 2, K_PANEL);
            if (mh)
                cv_round(r, py + ph - mh * ph / HM_H, 5, mh * ph / HM_H, 2, trk_ink(pt));
            r -= 6;
            tw = 0;                              /* (its room taken at the right) */
        }
        if (plat_battery() >= 0 && PAGE_BTN[page_group(ui.page)].btn == B_GLO) {   /* the battery at the right, by the
                                                  * tempo: in GLO's menu alone (2026-11-18) */
            char pc[8];
            const int p = batt_pct();
            pc[0] = 0;
            if (p >= 0)
                s_cat(num_s((uint32_t)p, pc), "%");
            if (!LARGE && x + w + 6 + text_w(&FONT_18B, pn) + 8 + tw > r - 4 - text_w(&FONT_12, pc) - BATT_HW - 5)
                pc[0] = 0;                       /* (no room for the page's name: the battery without its percent,
                                                  * System Settings whole, 2026-12-02) */
            if (pc[0]) {                         /* (its percent at the right, 2026-11-21) */
                r -= text_w(&FONT_12, pc);
                cv_text(r, LARGE ? cap_y(7, 14, &FONT_12) : cap_y(6, 10, &FONT_12), &FONT_12, pc, K_DIM);   /* (level with
                                                      * the battery's body) */
                r -= 4;
            }
            r -= BATT_HW;
            draw_batt_h(r, plat_battery());
            r -= 5;
        }
        if (home && 0) {                         /* the tempo (hidden, 2026-11-20: GLO > Tempo shows it) */
            if (ext)
                s_cat(t, "ext");
            else
                tempo_text(t);
            r -= text_w(&FONT_15, t);
            cv_text(r, LARGE ? cap_y(0, HDR_H, &FONT_15) : 4, &FONT_15, t, K_TEXT);
            r -= 6;
        }
        if (ui.page >= P_ENGINE && ui.page <= P_MIX && !fx_page(ui.page)) {
            r -= 14;                             /* (where the page's knobs go onto the tape, e.g. Mix, 2026-12-13:
                                                  * always, to learn which; recording: filled, else a ring; larger,
                                                  * the user 2026-12-14) */
            cv_round(r, HDR_H / 2 - 7, 14, 14, 7, K_REC);
            if (!(seq.rec && playing()))
                cv_round(r + 3, HDR_H / 2 - 4, 8, 8, 4, K_BG);
            r -= 6;
        }
        if (hl >= 0 && !home) {                  /* the loop: at the right, by REC; the name keeps its room, the loop
                                                  * shortens (2026-11-20) */
            int g = page_group(ui.page), n = group_n(g);
            int32_t xn = x + (!LARGE || w + 6 + text_w(&LFONT_B, pn) <= r - 8 - x - tw ? w + 6 : 0) +
                         (n > 1 && !knob_foot() ? n * 9 - 3 + 8 : 0) + text_w(&FONT_18B, pn), len = r - 6 - (xn + 8) - 22;
            len = len > HL_LEN ? HL_LEN : len;
            if (len >= 12) {
                r -= len + 22;
                hdr_loop(r, py + ph / 2, hl, len);
                r -= 6;
            }
        }
        if (!home) {
            const felucca_font_t *nf = &FONT_18B;   /* (larger, in capitals, the user 2026-12-15; was 15B) */
            if (!LARGE || w + 6 + text_w(&LFONT_B, pn) <= r - 8 - x - tw) {   /* (large type: the pill gives way) */
                cv_round(x, py, w, ph, 3, K_DIM);
                cv_round(x + 1, py + 1, w - 2, ph - 2, 2, K_BG);
                cv_text(x + (LARGE ? 5 : 3), cap_y(py, ph, &FONT_12) + 1, &FONT_12B, bn, K_DIM);   /* (12B: 2 px lower, measured mid 12 as its frame) */
                x += w + 6;
            }
            {                                    /* the menu's pages: a dot each, this one lit, by its button */
                int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page);
                if (n > 1 && !knob_foot()) {   /* (EDIT, FX, ENV, LFO, ARP: by SELECT, below) */
                    for (int i = 0; i < n; i++)
                        cv_round(x + i * 9, py + ph / 2 - 3, 6, 6, 3, i == d ? K_TEXT : K_LINE);
                    x += n * 9 - 3 + 8;
                }
            }
            {
                int32_t room = r - 8 - x - tw;
                if (LARGE && text_w(nf, pn) > room)
                    nf = &LFONT_B;
                if (!LARGE && text_w(nf, pn) > room)
                    nf = &FONT_15B;                  /* (too wide in 18: as before) */
                if (!LARGE && text_w(nf, pn) > room && text_w(&FONT_15, pn) <= room)
                    nf = &FONT_15;                   /* (not bold rather than cut: System Settings by the battery,
                                                      * 2026-12-02) */
                if (!LARGE && text_w(nf, pn) > room && text_w(&FONT_12B, pn) <= room)
                    nf = &FONT_12B;                  /* (SAMPLE PARAMETERS by the record dot: whole rather than cut,
                                                      * 2026-12-15) */
                if (text_w(nf, pn) > room) {         /* (still too long: as far as it goes) */
                    x = text_fit(x, LARGE ? cap_y(0, HDR_H, nf) : nf == &FONT_18B ? HN18_Y : nf == &FONT_12B ? cap_y(py, ph, &FONT_12) + 1 : 4, nf, pn, room, K_TEXT);
                } else {
                    x = cv_text(x, LARGE ? cap_y(0, HDR_H, nf) : nf == &FONT_18B ? HN18_Y : nf == &FONT_12B ? cap_y(py, ph, &FONT_12) + 1 : 4, nf, pn, K_TEXT);   /* (pn: page_name_of) */
                }
            }
        }
        s_cat(num_s(ui.cpu_shown, s_cat(t, "CPU ")), "%");   /* the CPU's load (HOME's alone) */
        if (home && 0 && r - text_w(&FONT_15, t) >= x + 6) {   /* (hidden, 2026-11-20) */
            r -= text_w(&FONT_15, t);
            cv_text(r, LARGE ? cap_y(0, HDR_H, &FONT_15) : 4, &FONT_15, t, K_DIM);
        }
        if (home && (seq_tools() || pfx_mode())) {   /* the tools (the punch-in FX too, 2026-12-02): how full the tape is, at the right (from under the
                                                      * switch, 2026-12-02) */
            const tape_t *T = &pats.tape;
            uint32_t pct = (uint32_t)T->n * 100u / TAPE_NEV;
            if (st_pct > (int)pct)
                pct = (uint32_t)(st_pct > 100 ? 100 : st_pct);
            s_cat(num_s(pct, t), "% full");
            r -= text_w(&FONT_15, t);
            cv_text(r, LARGE ? cap_y(0, HDR_H, &FONT_15) : 4, &FONT_15, t, pct >= 90u ? K_REC : K_DIM);
            t[0] = 0;
        }
        if (home) {                                  /* HOME: the playhead's time, m:ss, at the tempo (a beat is four
                                                      * sixteenths), at the far left */
            uint32_t sec = home_secs(), m = sec / 60u, sc = sec % 60u;
            char *e = num_s(m, t);
            *e++ = ':';
            *e++ = (char)('0' + sc / 10u);
            *e++ = (char)('0' + sc % 10u);
            *e = 0;
            cv_text(8, LARGE ? cap_y(0, HDR_H, &FONT_15) : 4, &FONT_15, t, K_TEXT);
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
    uint8_t off;                                     /* greyed: the row's switch (KNOB 1) is off */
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
    num_i(v - PB_T1 + 1, s_cat(t, "T"));
    return t;
}
static int name_eq_n(const char *a, const char *b)   /* two preset names (NAME_LEN at most, maybe unterminated; b a
                                                      * tape's, cut at NAME_LEN - 1: a long one matches, 2026-11-27) */
{
    for (int i = 0; i < NAME_LEN; i++) {
        if (i == NAME_LEN - 1 && !b[i])
            return 1;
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
    v = v < in->lo ? in->lo : v > in->hi ? in->hi : v;   /* (a stored value out of range shown as it plays: the arp's
                                                      * range 0 of old presets plays 1, 2026-11-27) */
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
    else if (in->kind == PK_FADER || (s_eq(in->name, "level") && (in->kind == PK_DB || in->kind == PK_PCT)))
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
    return engine_fx_has(trk - AUX_FX1, t) && t != FXT_LOFI && (trk != AUX_FX2 || t == FXT_REVERB + RV_LUSH || t == FXT_REVERB + RV_STUDIO_S) &&
           t != FXT_REVERB + RV_HALF_ECHO && t != FXT_REVERB + RV_CHAOS_ECHO && t != FXT_REVERB + RV_ECHO_ONE;   /* (those
                                                      * three gone, 2026-11-18) */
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
/* EDIT's Instrument (2026-11-27, the rework): CATEGORY (KNOB 1) a kind of sound, PRESET (KNOB 2) its sounds whatever
 * their engine: Drums the factory kits; Sampler the sample kits, then every sample; Favorites the user presets; the
 * others the factory presets by name (tools/presets: renamed and sorted so, the rest gone) */
enum { CAT_DRUMS, CAT_BASS, CAT_BELLOWS, CAT_BRASS, CAT_PLUCKED, CAT_MALLETS, CAT_PADS, CAT_KEYS, CAT_SAMPLER,
       CAT_STRINGS, CAT_LEAD, CAT_VOICE, CAT_WIND, CAT_FAV, NCAT };
static const char *const CAT_NAME[NCAT] = {"Drums", "Bass", "Bellows", "Brass", "Plucked", "Mallets", "Pads", "Keys",
                                           "Sampler", "Strings", "Lead", "Voice", "Wind", "Favorites"};
static const char *const CAT_PRE[] = {
    "reese", "round sub", "angry bass", "acoustic bass", "dx bass", "slap", "grumpy growl", "round bass", "saw bass",
    "salon organ", "organ bass", "gospel", "organ stab", "church", "flute stop", "combo", "harmonium", "rotor pad",
    "brass swell", "trombone", "dx brass", "brass sec",
    "palm mute", "damp pluck", "plastic pail", "electro lute", "koto", "tiny electric", "kanun", "ud bass", "nylon pick",
    "glass bell", "marimba", "temple bell", "dx bell", "fm bells", "steel drum", "wood bars",
    "dusty pad", "glass pad", "octave pad", "spiral pad", "soft pad", "crystal pad",
    "baby piano", "mellow baby", "tubular", "toy keys", "glass keys", "shimmer",
    "bowed", "fm strings",
    "plain saw", "soft lead", "nasal lead", "chip lead", "sync lead",
    "vowel pad", "lament", "chorale", "ooh choir", "soprano", "vocal lead", "vocal chop", "vosim bass", "whisper pad",
    "reed lead", "breath lead", "ney"};
static const uint8_t CAT_FIRST[NCAT] = {0, 0, 9, 18, 22, 31, 38, 44, 0, 50, 52, 57, 66, 0},
                     CAT_CNT[NCAT] = {0, 9, 9, 4, 9, 7, 6, 6, 0, 2, 5, 9, 3, 0};
_Static_assert(sizeof CAT_PRE / sizeof CAT_PRE[0] == 69, "the categories' presets");
static uint8_t cat_pick[NTRK];                       /* a tape's category picked by KNOB 1 + 1 (0: its sound's) */
static uint8_t snd_edited;                           /* a tape's sound changed since its preset (bit t; any change
                                                      * to it since 2026-11-27, ui.c set_tp) */
#define HEART_N 8                                    /* Combination's heart: KNOB 3's detents to fill it */
static uint8_t heart_fill;                           /* how full (0 .. HEART_N; full: saved, ui.c heart_turn) */
static uint8_t snd_fav;                              /* a tape's sound a favorite, unchanged since (bit t: "favorite") */
static void mark_edited(int trk)                     /* the sound changed: "edited"; the heart shown anew starts empty */
{
    if (trk < 0 || trk >= NTRK)
        return;
    if (!(snd_edited >> trk & 1u))
        heart_fill = 0;
    snd_edited |= (uint8_t)(1u << trk);
    snd_fav &= (uint8_t)~(1u << trk);
}
static uint8_t bin_fill;                             /* Preset's bin (Favorites, KNOB 3): how full (0 .. HEART_N) */
static uint32_t bin_t;                               /* emptied a favorite: when (its pulse) */
static int8_t cat_last[NTRK];                        /* the item picked last + 1 (two favorites of one name) */
static uint32_t heart_t;                             /* saved: when (its pulse, 0.3 s later, twice) */
static int8_t heart_trk = -1;
static uint8_t heart_new;                            /* (saved: the pulse's clock not yet started) */
static uint32_t sc_pulse_t;                          /* CHAIN gave a scene its letter: when (its pulse, as the heart's) */
static int sc_pulse_bar = -1;                        /* (that scene's first bar) */
static uint8_t sc_pulse_new;                         /* (set: the pulse's clock not yet started) */
static float sc_pulse(void)                          /* the letter's size now (0: none) */
{
    /* (2026-12-14, as the heart's: the clock starts at the first drawing, a long gap (a slow frame, the flash) counts
     * as 100 ms only: on the device a quick second press's pulse could be over before it was drawn) */
    static uint32_t seen;
    uint32_t t, now = plat_ms();
    if (!sc_pulse_t)
        return 0.0f;
    if (sc_pulse_new)
        sc_pulse_t = now | 1u, sc_pulse_new = 0;
    else if (now - seen > 250u)
        sc_pulse_t += now - seen - 100u;
    seen = now;
    t = now - sc_pulse_t;
    if (t >= 3u * 220u) {
        sc_pulse_t = 0;
        return 0.0f;
    }
    return 1.0f + 0.95f * fm_sinf(FM_PI * (float)(t % 220u) / 220.0f);   /* (half as large again, 2026-12-14; 30 % more: 1.95, the user 2026-12-14) */
}
static void text_scaled(int32_t cx, int32_t y, const felucca_font_t *f, const char *t, uint16_t c, float sc);
static int32_t sc_pl_x = -1;                         /* (draw_tape: the pulsing letter's middle, drawn last) */
static char sc_pl_c;
static uint16_t ts_bg;                               /* text_scaled: its ground (0: K_BG), its top kept (ts_top) */
static uint8_t ts_top;
static float heart_pulse(int trk)                    /* the heart's size now (0: no pulse running) */
{
    /* (2026-12-13: the clock starts at the first drawing, and a long gap between drawings (the flash written) does not
     * count: on the device a knit sound's pulse was over before the heart was drawn again) */
    static uint32_t seen;
    uint32_t t, now = plat_ms();
    if (!heart_t || trk != heart_trk)
        return 0.0f;
    if (heart_new)
        heart_t = now | 1u, heart_new = 0;
    else if (now - seen > 80u)
        heart_t += now - seen - 40u;
    seen = now;
    t = now - heart_t;
    if (t >= 3u * 220u) {                            /* (at once, three times: 2026-11-27) */
        heart_t = 0;
        return 0.0f;
    }
    return 1.0f + 0.3f * fm_sinf(FM_PI * (float)(t % 220u) / 220.0f);
}
static uint8_t dice_fill;                            /* a kit's Combination die (RANDOM, KNOB 4): turned full as the heart
                                                      * (0 .. HEART_N), then rolled (2026-12-15) */
static uint32_t dice_t;                              /* rolled: when (its pulse, as the heart's) */
static uint8_t dice_new;                             /* (rolled: the pulse's clock not yet started) */
static float dice_pulse(void)                        /* the die's size now (0: none), its clock as the heart's */
{
    static uint32_t seen;
    uint32_t t, now = plat_ms();
    if (!dice_t)
        return 0.0f;
    if (dice_new)
        dice_t = now | 1u, dice_new = 0;
    else if (now - seen > 80u)
        dice_t += now - seen - 40u;
    seen = now;
    t = now - dice_t;
    if (t >= 3u * 220u) {
        dice_t = 0;
        return 0.0f;
    }
    return 1.0f + 0.3f * fm_sinf(FM_PI * (float)(t % 220u) / 220.0f);
}
static float bin_pulse(void)                         /* the bin's size now, as the heart's (0: none) */
{
    uint32_t t;
    if (!bin_t)
        return 0.0f;
    t = plat_ms() - bin_t;
    if (t >= 3u * 220u) {
        bin_t = 0;
        return 0.0f;
    }
    return 1.0f + 0.3f * fm_sinf(FM_PI * (float)(t % 220u) / 220.0f);
}
static int pre_ix(const char *nm)                    /* a factory preset by its full name, -1 none */
{
    for (int k = 0; k < NPRESETS; k++)
        if (s_eq(PRESETS[k].name, nm))
            return k;
    return -1;
}
static int smp_mine(int s)                           /* the user's own sample (no factory one: 2026-12-18, "sample" is
                                                      * the user's alone) */
{
    return s >= smp_factory() && smp_get(s) != 0;
}
static int cat_smp(int i)                            /* the Sampler's i-th sample (after the kits): its number, -1 */
{
    for (int s = 0, n = 0; s < smp_slots(); s++)
        if (smp_mine(s) && n++ == i)
            return s;
    return -1;
}
static int cat_n(int c)
{
    int n = 0;
    if (c == CAT_DRUMS)
        return NFKITS;
    if (c == CAT_SAMPLER) {
        for (int s = 0; s < smp_slots(); s++)
            n += smp_mine(s);
        return SMP_NUKIT + n;
    }
    if (c == CAT_FAV) {                              /* (the user presets, then the user kits: 2026-11-27) */
        for (int u = 0; u < NUSER_PRESETS; u++)
            n += user_presets[u].name[0] != 0;
        for (int u = 0; u < NUSER_KITS; u++)
            n += user_kit_name[u][0] != 0;
        return n;
    }
    return CAT_CNT[c];
}
static int cat_fav(int i)                            /* Favorites' i-th: its user preset slot, a user kit's
                                                      * NUSER_PRESETS + its slot, -1 */
{
    int n = 0;
    for (int u = 0; u < NUSER_PRESETS; u++)
        if (user_presets[u].name[0] && n++ == i)
            return u;
    for (int u = 0; u < NUSER_KITS; u++)
        if (user_kit_name[u][0] && n++ == i)
            return NUSER_PRESETS + u;
    return -1;
}
static int cat_fav_is(int i, int trk)                /* is Favorites' i-th the tape's sound */
{
    const int u = cat_fav(i);
    if (u < 0)
        return 0;
    if (u >= NUSER_PRESETS)
        return is_drum(trk) && name_eq_n(user_kit_name[u - NUSER_PRESETS], proj.trk[trk].name);
    return !is_drum(trk) && user_presets[u].engine == proj.trk[trk].par[TP_ENGINE] &&
           name_eq_n(user_presets[u].name, proj.trk[trk].name);
}
static const char *cat_label(int c, int i)           /* the i-th sound's name in category c */
{
    static char t[NAME_LEN + 12];
    t[0] = 0;
    if (i < 0 || i >= cat_n(c))
        return "-";
    if (c == CAT_DRUMS)
        return kit_name(i);
    if (c == CAT_SAMPLER) {
        if (i < SMP_NUKIT) {
            num_s((uint32_t)i + 1u, s_cat(t, "sample kit "));
            return t;
        }
        return smp_name(cat_smp(i - SMP_NUKIT));
    }
    if (c == CAT_FAV) {
        const int u = cat_fav(i);
        const char *nm = u >= NUSER_PRESETS ? user_kit_name[u - NUSER_PRESETS] : user_presets[u].name;
        for (int k = 0; k < NAME_LEN - 1 && nm[k]; k++)
            t[k] = nm[k], t[k + 1] = 0;
        return t;
    }
    return CAT_PRE[CAT_FIRST[c] + i];
}
/* the tape's sound: its category and place there (-1: not one of them, an edited or an old song's sound) */
static int cat_of_snd(int trk, int *item)
{
    const uint8_t *par = proj.trk[trk].par;
    *item = -1;
    if (is_drum(trk)) {
        for (int k = 0; k < NFKITS; k++)
            if (name_eq_n(kit_name(k), proj.trk[trk].name))
                *item = k;
        if (*item < 0)                               /* (a user kit: Favorites, 2026-11-27) */
            for (int i = 0; cat_fav(i) >= 0; i++)
                if (cat_fav(i) >= NUSER_PRESETS && cat_fav_is(i, trk)) {
                    *item = i;
                    return CAT_FAV;
                }
        if (*item < 0 && (!proj.trk[trk].name[0] || name_eq_n("kit", proj.trk[trk].name)))
            *item = 0;                               /* (a new song's kit, unnamed or "kit": Loom's, project.c) */
        return CAT_DRUMS;
    }
    if (par[TP_ENGINE] == EG_SAMPLE) {
        if (par[TP_E1] >= smp_slots())
            *item = (par[TP_E1] - smp_slots()) % SMP_NUKIT;
        else
            for (int i = 0, s; (s = cat_smp(i)) >= 0; i++)
                if (s == par[TP_E1])
                    *item = SMP_NUKIT + i;
        return CAT_SAMPLER;
    }
    if (!proj.trk[trk].name[0])
        return -1;
    for (int c = 0; c < NCAT; c++)
        for (int i = 0; i < CAT_CNT[c]; i++)
            if (name_eq_n(CAT_PRE[CAT_FIRST[c] + i], proj.trk[trk].name)) {
                *item = i;
                return c;
            }
    for (int i = 0; cat_fav(i) >= 0; i++)
        if (cat_fav_is(i, trk)) {
            *item = i;
            return CAT_FAV;
        }
    return -1;
}
static int cat_now_b(int trk, int *item);
static int cat_now(int trk, int *item)               /* the category shown: picked, else the sound's (a favorite named as
                                                      * another: the one picked last, 2026-11-27) */
{
    int c = cat_now_b(trk, item);
    if (c == CAT_FAV && trk < NTRK && cat_last[trk] > 0 && cat_last[trk] - 1 != *item && cat_fav_is(cat_last[trk] - 1, trk))
        *item = cat_last[trk] - 1;
    return c;
}
static int cat_now_b(int trk, int *item)
{
    int c = cat_of_snd(trk, item);
    if (trk < NTRK && cat_pick[trk] && cat_pick[trk] - 1 != c) {
        const int pc = cat_pick[trk] - 1;            /* (the sound in the picked one too: a favorite named as a
                                                      * factory preset, 2026-11-27, else no place and stuck) */
        *item = -1;
        if (pc == CAT_FAV) {
            for (int i = 0; cat_fav(i) >= 0; i++)
                if (cat_fav_is(i, trk))
                    *item = i;
        } else if (pc != CAT_DRUMS && pc != CAT_SAMPLER && proj.trk[trk].name[0]) {
            for (int i = 0; i < CAT_CNT[pc]; i++)
                if (name_eq_n(CAT_PRE[CAT_FIRST[pc] + i], proj.trk[trk].name))
                    *item = i;
        }
        return pc;
    }
    return c < 0 ? CAT_BASS : c;
}
/* the full name of the tape's sound (a factory preset's longer than a tape keeps: its own) */
/* a name as shown (2026-12-18, the user): each word capitalised, "baby piano" -> "Baby Piano", "sample kit 1" ->
 * "Sample Kit 1"; a few short words all capitals (FM, FM6, EP, DX). Only on screen: the names kept, saved and
 * compared stay as they are. Four buffers in turn (four names on one line at most) */
static const char *tc(const char *s)
{
    static char b[4][NAME_LEN + 24];
    static uint8_t at;
    char *t = b[at++ & 3u];
    int n = 0;
    while (s[n] && n < (int)sizeof b[0] - 1) {
        int w = 0;
        while (s[n + w] && s[n + w] != ' ' && n + w < (int)sizeof b[0] - 1)
            w++;
        {
            const int up = (w == 2 && ((s[n] == 'f' && s[n + 1] == 'm') || (s[n] == 'e' && s[n + 1] == 'p') ||
                                       (s[n] == 'd' && s[n + 1] == 'x'))) ||
                           (w == 3 && s[n] == 'f' && s[n + 1] == 'm' && s[n + 2] == '6');
            for (int i = 0; i < w; i++) {
                char c = s[n + i];
                if ((i == 0 || up) && c >= 'a' && c <= 'z')
                    c = (char)(c - 32);
                t[n + i] = c;
            }
        }
        n += w;
        if (s[n] == ' ' && n < (int)sizeof b[0] - 1)
            t[n] = ' ', n++;
    }
    t[n] = 0;
    return t;
}
static const char *snd_name(int trk)
{
    static char t[NAME_LEN];
    int k;
    for (k = 0; k < NPRESETS; k++)
        if (name_eq_n(PRESETS[k].name, proj.trk[trk].name))
            return PRESETS[k].name;
    for (k = 0; k < NAME_LEN - 1 && proj.trk[trk].name[k]; k++)
        t[k] = proj.trk[trk].name[k];
    t[k] = 0;
    return k ? t : EG_NAME[proj.trk[trk].par[TP_ENGINE] % NENGINE];
}
/* Engine's engines (KNOB 1): the synths; its model knob (KNOB 2): cane's and voile's model, jacquard's table, fm6's
 * algorithm; none (-1) on the others */
static const uint8_t SYN_ENG[8] = {EG_KNIT, EG_RAYON, EG_JACQUARD, EG_BELLOWS, EG_CANE, EG_VOILE, EG_ORIENTAL, EG_FM6};
static void sampler_knobs(knob_t *k);
static void hz_s(float hz, char *t);
/* a kit's bus filter (dsp/drumline.c drumline_filter): the low cut 20 Hz .. 2 kHz, the high cut 300 Hz .. 20 kHz
 * (127: off) */
static float kit_lc_hz(int v) { return 20.0f * fm_exp2f((float)v * (6.64f / 127.0f)); }
static float kit_hc_hz(int v) { return 50.0f * fm_exp2f((float)v * (8.64f / 127.0f)); }   /* (50 Hz as the others', 2026-11-27) */
/* a sample kit's key picked (2026-11-27: its Kit, Envelope and Filter pages; the white key played last there): its
 * sample (0..), -1 none */
static int ukit_idx(int trk)
{
    const int k = ukit_of(trk);
    const int s = k >= 0 ? smp_ukit[k % SMP_NUKIT][ui.ukey % SMP_KITW] : 0;
    return s >= 1 && s <= SMP_NSET && s <= smp_slots() ? s - 1 : -1;
}
static int ukit_page(int p) { return p == P_SUB || p == P_ENV || p == P_FILTER; }   /* (a key picked by playing it) */
/* the picked key's envelope (attack, decay, sustain, release): its sample's own, else the track's (the key's not set
 * yet: the kit's own, as it plays) */
static void ukit_env(int trk, uint8_t v[4])
{
    const int ix = ukit_idx(trk);
    for (int i = 0; i < 4; i++)
        v[i] = ix >= 0 && smp_uset[ix][US_ROOT] ? smp_uset[ix][US_A + i] : proj.trk[trk].par[TP_A + i];
}
/* the picked key's low cut (TP_LOCUT's scale) and high cut (TP_CUT's; 127 open): its sample's, else the track's */
static void ukit_flt(int trk, int *lo, int *hi)
{
    const int ix = ukit_idx(trk);
    const uint8_t *par = proj.trk[trk].par;
    if (ix >= 0 && smp_uset[ix][US_ROOT]) {
        *lo = smp_uset[ix][US_LC];
        *hi = 127 - smp_uset[ix][US_HC];
    } else {
        const int ft = par[TP_FTYPE] % NFT;
        *lo = par[TP_LOCUT];
        *hi = ft == FT_LP24 || ft == FT_LP12 || ft == FT_LADDER ? par[TP_CUT] : 127;
    }
}
static void page_knobs(knob_t *k)
{
    int trk = sel_trk(), p = ui.page;
    if (p == P_SREC && sampler_on()) {              /* the sampler (sampler.c): one card, four knobs */
        sampler_knobs(k);
        return;
    }
    memset(k, 0, 4 * sizeof k[0]);
    for (int i = 0; i < 4; i++)
        k[i].live = -1;
    if (ui.ask_g && ui.ask && p != P_SAVE) {         /* (the gauge asks: KNOB 1 swings the needle) */
        kv(&k[0], "ANSWER", "", 0, 0);
        return;
    }
    if (p == P_ENV && ukit_of(trk) >= 0) {           /* a sample kit's Envelope (2026-11-27): the picked key's */
        uint8_t v[4];
        ukit_env(trk, v);
        for (int i = 0; i < 4; i++) {
            ktp_val(&k[i], trk, TP_A + i, v[i]);
            k[i].off = ukit_idx(trk) < 0;
        }
        return;
    }
    if (kit_filter_card(p)) {                        /* a kit's Filter: the picked key's low cut, high cut, drive
                                                      * (2026-11-27; its bus's until then); its filter not yet the cuts:
                                                      * as neutral */
        static char kf[3][12];
        const uint8_t *par = proj.trk[trk].par + TP_DRUM(ui.dsound % DL_NSOUND, 0);
        const int on = par[DP_FTYPE] % NDF == DF_LH, lo = on ? par[DP_RES] : 0, hi = on ? par[DP_CUT] : 127,
                  dr = par[DP_DRIVE];
        hz_s(lo ? kit_lc_hz(lo) : 20.0f, kf[0]);
        hz_s(hi < 127 ? kit_hc_hz(hi) : 20000.0f, kf[1]);
        kf[2][0] = 0;
        s_cat(num_i(dr * 100 / 127, kf[2]), " %");
        kv(&k[0], "LOW CUT", kf[0], lo, 127);
        kv(&k[1], "HIGH CUT", kf[1], hi, 127);
        (void)dr;                                    /* (no drive: 2026-12-02) */
        return;
    }
    if (p == P_SUB && ukit_of(trk) >= 0) {           /* a user kit's Kit page (R25): the key picked (a white key), its
                                                      * user sample; the sample's own start, length, mode (R22) */
        static char sv[3][8];
        const int w = ui.ukey % SMP_KITW, s = smp_ukit[ukit_of(trk)][w];
        const uint8_t *us = s >= 1 && s <= SMP_NSET ? smp_uset[s - 1] : 0;   /* (a factory sample's too, 2026-11-26) */
        static const char *const MODE[NSM] = {"one-shot", "loop", "reverse", "ping-pong", "warp"};   /* (synth.c SMODE_N) */
        (void)MODE;
        kv(&k[0], "SAMPLE", s ? smp_name(s - 1) : "empty", s, smp_slots());   /* (start, length, mode: Kit 2) */
        if (us) {                                    /* (2026-12-04, back from Adjust: RECORDED, PITCH TO of the key's
                                                      * sample) */
            const smp_t *sm = smp_get(s - 1);
            const int r = us[US_ROOT] ? us[US_ROOT] : sm ? sm->root : 60, pt = us[US_PT] ? us[US_PT] : r;
            sv[0][0] = sv[1][0] = 0;
            num_i(r / 12 - 1, s_cat(sv[0], NOTE_NAME[r % 12]));
            num_i(pt / 12 - 1, s_cat(sv[1], NOTE_NAME[pt % 12]));
            kv(&k[1], "RECORDED", sv[0], r, 127);   /* (KNOB 2, 3 since the card, 2026-12-18) */
            kv(&k[2], "PITCH TO", sv[1], pt, 127);
            if (!sm)
                k[1].off = k[2].off = 1;
        }
        return;
    }
    if (p == P_ENGINE && ukit_of(trk) >= 0) {        /* a sample kit's Kit 2 (2026-11-28): the picked key's sample's start,
                                                      * length, mode, level (as a drum kit's Adjust 2) */
        static char sv[4][8];
        const int w = ui.ukey % SMP_KITW, s = smp_ukit[ukit_of(trk)][w];
        const uint8_t *us = s >= 1 && s <= SMP_NSET ? smp_uset[s - 1] : 0;
        static const char *const MODE[NSM] = {"one-shot", "loop", "reverse", "ping-pong", "warp"};   /* (synth.c SMODE_N) */
        if (us) {
            const int st = us[US_ROOT] ? us[US_START] : 0, ln = us[US_ROOT] ? us[US_LEN] : 127, md = us[US_ROOT] ? us[US_MODE] % NSM : 0;
            const int lv = 127 - us[US_LV];
            s_cat(num_i(st * 100 / 127, sv[0]), "%");
            s_cat(num_i(ln * 100 / 127, sv[1]), "%");
            s_cat(num_i(lv * 100 / 127, sv[3]), "%");
            kv(&k[2], "START", sv[0], st, 127);   /* (KNOB 1 MODE, 2 LEVEL, 3 START, 4 END, 2026-12-18) */
            kv(&k[3], "END", sv[1], ln, 127);
            kv(&k[0], "MODE", MODE[md], md, NSM - 1);
            kv(&k[1], "LEVEL", sv[3], lv, 127);
        }
        return;
    }
    switch (p) {
    case P_ARRANGE: {                                /* the tape: its track's quantise (the bar in the track's ink), the
                                                      * loop (the head: SELECT, the zoom: PRESETS, in the foot) */
        static char qt[8];
        const tape_t *T = &pats.tape;
        int q = tape_quant(tape_trk());
        static const char *const MODE_N[2] = {"tape tools", "punch-in"};
        s_cat(qt, QUANT_N[q & 3]);
        if (seq_tools() || pfx_mode())               /* (KNOB 1 the switch; the tools: KNOB 2 QUANT, the loop on 3, 4;
                                                      * 2026-11-20) */
            kname(&k[0], "MODE", MODE_N, pfx_mode(), 2);
        if (tape_k_quant() >= 0) {                   /* (ONE / ALL where QUANT was, 2026-12-13: QUANT on Tempo) */
            static const char *const OA[2] = {"one", "all"};
            (void)q;
            kname(&k[tape_k_quant()], "ONE/ALL", OA, tools_all != 0, 2);
        }
        kn(&k[tape_k_in()], "IN", T->loop_in + 1, TAPE_BARS);
        kn(&k[tape_k_in() + 1], "OUT", T->loop_out, TAPE_BARS);
        break;
    }
    case P_ENGINE:
        if (is_aux(trk))
            aux_engine_knobs(k, trk);
        else
            for (int i = 0; i < 4; i++)
                if (!(proj.trk[trk].par[TP_ENGINE] % NENGINE == EG_FM6 && fm6_hidden(tp_page_param(p, i, trk))))
                    ktp(&k[i], trk, tp_page_param(p, i, trk));   /* (fm6: patch, env, detune hidden, 2026-11-27) */
        break;
    case P_FX1: case P_FX2: {                        /* an effect: its four knobs (the type: PRESETS, SEL) */
        int ft = P_FX1 == p ? AUX_FX1 : AUX_FX2, pick = fx_pick_of(ft);
        for (int i = 0; i < 4; i++)
            kn(&k[i], short_name(fx_knob_name(pick, i)), proj.trk[ft].par[TP_E1 + i] * 100 / 128, 99);
        break;
    }
    case P_CHARACTER: {                              /* the instrument's character stage (no MIX: always full, 2026-12-02;
                                                      * 2026-12-13: KNOB 1 on / off, 2 drive / fold, 3 the amount) */
        static const char *const CTN[2] = {"drive", "fold"};
        int it = inst_trk(), on = ct_on(it);
        kname(&k[0], "CHARACTER", ONOFF, on, 2);
        kname(&k[1], "TYPE", CTN, ct_kind(it) == CT_FOLD, 2);
        ktp(&k[2], it, TP_CAMT);
        k[2].name = "AMOUNT";
        k[1].off = k[2].off = !on;
        break;
    }
    case P_SENDS: {                                  /* the instrument's sends (a kit's: the key's), pan and level */
        int it = inst_trk();
        ktp(&k[0], it, is_drum(it) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_SEND1) : TP_SEND1);
        ktp(&k[1], it, is_drum(it) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_SEND2) : TP_SEND2);
        k[0].name = "FX I";
        k[1].name = "FX II";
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
    case P_MASTER3:                                  /* (EQ, color: no knobs' row, 2026-11-16) */
        for (int i = 0; i < 4; i++) {
            int m = mst_knob(p, i);
            if (m == MS_RSV3)
                continue;                            /* (EQ: three knobs) */
            if (m == MS_PUMP_BY) {
                static char by[8];
                kv(&k[i], MS_NAME[m], pump_by_text(proj.master[m], by), proj.master[m], 0);
            } else if (m == MS_PUMP_REL) {
                char t[12];
                s_cat(num_i((int32_t)(master_pump_ms(proj.master[m]) + 0.5f), t), " ms");
                kv(&k[i], MS_NAME[m], t, proj.master[m], 127);
            } else if (m == MS_PUMP_ACC)
                kname(&k[i], MS_NAME[m], ONOFF, proj.master[m] != 0, 2);
            else if (m == MS_LEVEL) {
                kn(&k[i], SKEUO ? "master level" : "master  level", proj.master[m], 127);   /* (two spaces: the small face's one is narrow) */
                k[i].pic = KP_VOL;
            } else if (m == MS_PUMP) {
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
        const int kd = glfo_kind(), sh = kd ? kd : glfo_last;   /* (2026-12-13: KNOB 1 on / off, 2 the kind, 3 rate,
                                                      * 4 depth) */
        kname(&k[0], "LFO", ONOFF, kd != 0, 2);
        kv(&k[1], "KIND", GLFO_KIND[sh], glfo_pos(sh), NGLFO_KIND - 2);   /* (in GLFO_ORD's order) */
        kn(&k[2], "DEPTH", g[TP_LAMT] > 64 ? g[TP_LAMT] - 64 : 0, 63);   /* (2026-12-13: 3 depth, 4 rate) */
        kv(&k[3], "RATE", rt, g[TP_LSPEED], 127);
        k[1].off = k[2].off = k[3].off = !kd;
        break;
    }
    case P_SETUP:
        kv(&k[3], "THEME", THEME_OF_PROJ()->name, 0, 0);
        break;
    case P_STATUS: {                                 /* (System Settings, a card, one row, 2026-12-02: HARDCORE, BRIGHT,
                                                      * the USB port; THEME gone) */
        static char bt[8];
        kname(&k[0], "HARDCORE", ONOFF, (proj.rsv[3] & HARDCORE) != 0, 2);
        bt[0] = 0;
        s_cat(num_s((uint32_t)bright_pct(), bt), "%");
        kv(&k[1], "BRIGHT", bt, bright_level() - 1, 9);
        break;                                       /* (USB PORT, MIDI OUT: the page MIDI, the user 2026-12-18) */
    }
    case P_DEBUG:                                    /* (DEBUG: KNOB 1 clears the counts, 2026-12-18) */
        kv(&k[0], "RESET", "turn", 0, 1);
        break;
    case P_MIDIDBG:                                  /* (MIDI: KNOB 1 the USB port's role, 2026-12-18) */
        kv(&k[0], "USB", plat_usb_host_state() ? "HOST" : "DEVICE", plat_usb_host_state() ? 1 : 0, 1);
        kname(&k[1], "MIDI OUT", ONOFF, midi_out_on != 0, 2);   /* (from System, 2026-12-18) */
        break;
    case P_PLAYERS:                                  /* the Arpeggiator: on/off, its pattern, range, speed (off: greyed) */
        if (is_aux(trk) || is_drum(trk))
            break;
        {
            const uint8_t *par = proj.trk[trk].par;
            int on = par[TP_PLAYER] % NPL == PL_ARP;
            kname(&k[0], "ARP", ONOFF, on, 2);
            ktp(&k[1], trk, TP_P2);
            ktp(&k[2], trk, TP_P3);
            ktp(&k[3], trk, TP_P1);
            k[1].off = k[2].off = k[3].off = !on;
            (void)par;
        }
        break;
    case P_STEP: {                                   /* SEQ's step sequencer: on/off, STEP, erase / stop / play
                                                      * (2026-11-20) */
        static const char *const PLAY_N[3] = {"erase", "stop", "play"};
        static const char *const MODE_N[SQ_FING + 1] = {"melodic", "pattern 1", "pattern 2", "pattern 3", "pattern 4",
                                                        "pattern 5", "pattern 6", "pattern 7", "pattern 8"};   /* (Basic,
                                                      * Pattern-Mix's patterns: 2026-11-21) */
        static char sn[12];
        int t = stp_trk();
        if (t < 0)
            break;
        {
            char *e = num_s((uint32_t)stp_cur[t] % (uint32_t)stp_len_ui() + 1u, sn);
            *e++ = '/';
            num_s((uint32_t)stp_len_ui(), e);
        }
        kname(&k[0], "SEQUENCER", ONOFF, pats.tape.sq_on >> t & 1u, 2);
        kname(&k[1], "MODE", MODE_N, pats.tape.sq_mode[t] % (SQ_FING + 1), SQ_FING + 1);   /* (normal, Fingers' 1..8) */
        if (stp_melodic(t)) {                        /* (KNOB 3: Melodic's NOTE LENGTH, Pattern-Mix's RATCHET; the
                                                      * step: ALGORITHM, 2026-12-02) */
            const int L = stp_hold_len ? stp_hold_len : stp_step_len(t, stp_cur[t] % stp_len_ui());
            sn[0] = 0;
            if (L)
                s_cat(num_i(L, sn), L == 1 ? " step" : " steps");
            else
                s_cat(sn, "-");
            kv(&k[2], "LENGTH", sn, L > 0 ? L - 1 : 0, stp_len_ui() - 1);
        } else {
            const int r = stp_ratchet(t, stp_cur[t]);
            sn[0] = 0;
            s_cat(num_i(r, sn), r == 1 ? " hit" : " hits");
            kv(&k[2], "RATCHET", sn, r - 1, 3);
        }
        kname(&k[3], "PLAY", PLAY_N, (seq.stp_want >> t & 1u) + 1, 3);
        k[1].off = k[2].off = k[3].off = !(pats.tape.sq_on >> t & 1u);   /* (off: nothing changes) */
        break;
    }
    case P_CHAIN: {                                  /* SEQ's Scene Chain (2026-12-14): KNOB 4 erase / stop / play */
        static const char *const PLAY_N[3] = {"erase", "stop", "play"};
        kname(&k[3], "PLAY", PLAY_N, chain_running() + 1, 3);
        break;
    }
    case P_QUANT: {                                  /* SEL's Quant: the tape's (2026-12-13) */
        static char qt[8];
        qt[0] = 0;
        const int q = tape_quant(tape_trk());        /* (2026-12-13: KNOB 1 on / off as Tuning's, 2 the grid) */
        s_cat(qt, QUANT_N[(q ? q : quant_last[tape_trk()]) & 3]);
        kname(&k[0], "QUANT", ONOFF, q != 0, 2);
        kv(&k[1], "GRID", qt, 4 - (q ? q : quant_last[tape_trk()]), 3);   /* (1/4 first, 2026-12-13) */
        k[1].off = !q;
        break;
    }
    case P_SCALE:                                    /* ARP's Scale: on/off, KEY, MODE (Chords' own, 2026-11-20) */
        if (is_aux(trk) || is_drum(trk))
            break;
        kname(&k[0], "KEY", NOTE_NAME, ch_key(trk), 12);   /* (KNOB 1 the key, 2 the scale, 2026-12-13) */
        kname(&k[1], "SCALE", SC_NAME, sc_on(trk) ? ch_mode(trk) + 1 : 0, NCMODE + 1);
        k[0].off = !sc_on(trk);                      /* (chromatic: no key, KNOB 2 grey, 2026-12-13) */
        break;
    case P_CHORDS: {                                 /* ARP's Chords: KEY, MODE, CHORD (its kind), on/off */
        static char ct[12];
        s_cat(ct, CT_NAME[ch_type(trk)]);
        kname(&k[0], "CHORDS", ONOFF, ch_on(trk), 2);   /* (KNOB 1 on / off, KNOB 2 the chord, 2026-11-20) */
        kv(&k[1], "CHORD", ct, ch_type(trk), CT_RANDOM);
        {
            static char sm[8];
            sm[0] = 0;
            s_cat(num_i(ch_strum_ms(), sm), "ms");
            kv(&k[2], "STRUM", sm, ch_strum_ms() / 10, 20);
        }
        k[1].off = k[2].off = !ch_on(trk);   /* (2026-11-17: KNOB 1 the switch, 2 the root, 3 the mode,
                                                      * 4 the chord) */
                                                     /* (the key and the mode: Scale's, its first page, 2026-11-20) */
        break;
    }
    case P_SAVE: {                                   /* the songs: what SEL does, the song it does it to */
        static char st[24];
        if (ui.ask) {                                /* (asked: KNOB 1 swings the needle to YES or NO) */
            kv(&k[0], "ANSWER", "", 0, 0);
            break;
        }
        num_s((uint32_t)(ui.song_slot % NPROJ) + 1u, s_cat(st, "Song "));
        kv(&k[0], "WHICH", st, ui.song_slot % NPROJ, NPROJ - 1);   /* (KNOB 1 the song, KNOB 2 what SEL does,
                                                      * 2026-11-17) */
        kname(&k[1], "WHAT", SONG_ACT, ui.song_act % NSONG_ACT, NSONG_ACT);
        break;
    }
    case P_SOUND: {                                  /* Instrument (2026-11-27): CATEGORY, PRESET */
        int it, c;
        if (is_aux(trk))
            break;
        c = cat_now(trk, &it);
        kv(&k[0], "CATEGORY", CAT_NAME[c], c, NCAT - 1);
        kv(&k[1], "PRESET", it >= 0 ? cat_label(c, it) : "-", it < 0 ? 0 : it, cat_n(c) > 1 ? cat_n(c) - 1 : 0);
        if ((c == CAT_FAV || c == CAT_SAMPLER) && cat_n(c) > 0)   /* (the bin, KNOB 3: 2026-11-27) */
            kv(&k[2], "DELETE", "", bin_fill, HEART_N);
        break;
    }
    case P_REFINE: {                                 /* Engine (2026-11-27): the engine, its model */
        const int eg = proj.trk[trk].par[TP_ENGINE] % NENGINE, mp = model_param(eg);
        int at = 0;
        if (is_aux(trk))
            break;
        if (trk < NTRK && (snd_edited >> trk & 1u))  /* the heart (KNOB 3): filled, the sound a favorite (only
                                                      * edited, 2026-11-27) */
            kv(&k[1], "FAVORITE", "", heart_fill, HEART_N);   /* (KNOB 2: it was free, 2026-12-18) */
        if (is_drum(trk)) {                          /* a kit: RANDOM (KNOB 4) the key played last */
            kv(&k[3], "RANDOM", "turn", 0, 0);
            k[3].pic = KP_DICE;
            break;
        }
        for (int i = 0; i < 8; i++)
            if (SYN_ENG[i] == eg)
                at = i;
        (void)at;                                    /* (the engine no longer turned here: the model on KNOB 1, the
                                                      * user 2026-12-18) */
        if (mp >= 0) {
            ktp(&k[0], trk, mp);
            k[0].name = eg == EG_JACQUARD ? "TABLE" : eg == EG_FM6 ? "ALGO" : "MODEL";
        }
        break;
    }
    default:                                         /* the sound pages: every knob through tp_info_par */
        if (!is_aux(trk))
            for (int i = 0; i < 4; i++) {
                const int sk = adjust_card(p) ? adj_slot(trk, i) : i;   /* (Adjust: closed up, 2026-12-18) */
                if (sk >= 0)
                    ktp(&k[i], trk, tp_page_param(p, sk, trk));
            }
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
    float t = (float)lv / (float)(NTZOOM - 1), r = (5.0f + t * 8.0f) * s, hl = (4.0f + t * 6.0f) * s, th = (2.0f + t * 1.6f) * s;
    float k = 0.7071f, ext = k * r + hl + th * 0.5f, lt = r + th * 0.5f, dn = ext > lt ? ext : lt;
    float cx = mx - (ext - lt) * 0.5f, cy = my - (dn - lt) * 0.5f;
    int n = 2 + (int)((float)(NTZOOM - 1 - lv) * 1.2f + 0.5f);
    float bw = 2.0f * r / (float)n;
    cv_linef(cx + k * r, cy + k * r, cx + k * r + hl, cy + k * r + hl, ink, th + 1.4f * s);
    cv_dotf(cx + k * r + hl, cy + k * r + hl, (th + 1.4f * s) * 0.5f, ink);
    cv_dotf(cx, cy, r, c565_mix(K_PANEL, ink, 56));
    (void)n, (void)bw;                               /* (no bars in the glass: they confused, 2026-12-13) */
    kp_ring(cx, cy, r, ink, th);
    kp_arc(cx, cy, r * 0.62f, 3.39f, 4.46f, c565_mix(ink, 0xFFFF, 200), th * 0.6f > 1.0f ? th * 0.6f : 1.0f);
}
/* pan: a dot, three waves either way; the side it leans to stronger and wider, the other's waves fading from the
 * outside in (gone at the end) */
static void kp_pan(float cx, float cy, float s, int32_t num, int32_t max, uint16_t ink)
{
    float p = max > 0 ? (float)(2 * num - max) / (float)max : 0.0f;   /* -1 left .. 1 right */
    s *= 1.25f;                                      /* (two waves a side, a size larger, 2026-11-18) */
    for (int side = -1; side <= 1; side += 2) {
        float w = side < 0 ? (p < 0.0f ? -p : 0.0f) : (p > 0.0f ? p : 0.0f);
        float o = side < 0 ? (p > 0.0f ? p : 0.0f) : (p < 0.0f ? -p : 0.0f), level = 1.0f - o;
        for (int i = 0; i < 2; i++) {
            float vis = level * 2.0f - (float)i, a, r = (6.0f + (float)i * 5.0f + w * 2.5f) * s, sp = 0.55f + 0.08f * (float)i;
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
    float t = max > 0 ? (float)num / (float)max : 0.0f, sc = s, sx = cx - 12.0f * s;   /* (the speaker one size
                                                      * whatever the level: its waves say it; growing, it shimmered) */
    uint16_t fb = SKEUO ? c565_mix(K_PANEL, RGB(255, 255, 255), 16) : K_PANEL;   /* (the field's own ground) */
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
               c565_mix(fb, ink, (uint32_t)((0.25f + 0.75f * a) * 256.0f)), 2.0f * s);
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
    const uint16_t eye = RGB(24, 18, 14);            /* (a white die, its eyes black) */
    cv_round(x, y, w, w, (int32_t)(5.0f * s), ink);
    cv_dotf(cx, cy, r, eye);
    cv_dotf(cx - q, cy - q, r, eye);
    cv_dotf(cx + q, cy - q, r, eye);
    cv_dotf(cx - q, cy + q, r, eye);
    cv_dotf(cx + q, cy + q, r, eye);
}
static void knob_pic(int32_t cx, int32_t cy, float s, const knob_t *k, int hot)
{
    uint16_t ink = K_TEXT;                          /* (the type's colour, turned or not: no track ink) */
    switch (k->pic) {
    case KP_ZOOM: kp_zoom((float)cx, (float)cy - 0.5f, s * 0.92f, clampi(k->num, 0, NTZOOM - 1), ink); break;   /* (its largest: the box's height) */
    case KP_PAN: kp_pan((float)cx, (float)cy, s, k->num, k->max, ink); break;
    case KP_VOL: kp_vol((float)cx + 2.0f, (float)cy, s * 0.78f, k->num, k->max, ink, hot); break;   /* (inside its field at
                                                      * full level too) */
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
    if (i > 2 && nm[i - 1] == '%' && nm[i - 2] == ' ' && text_w(&FONT_12, nm) > KL_LW - 2)
        nm[i - 2] = 0;                               /* ("rhythm %": the value says the %) */
    if (text_w(&FONT_12, nm) > KL_LW - 2 && s_len(nm) > 4) {   /* a few pixels too wide: the letters 1 px closer */
        loom_track = 1;
        if (text_w(&FONT_12, nm) > KL_LW - 2)
            loom_track = 0;
    }
    if (text_w(&FONT_12, nm) <= KL_LW - 2) {
        text_c(cx, cap_y(1, 22, &FONT_12), &FONT_12, nm, hot ? K_TEXT : K_DIM);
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
    if (text_w(&FONT_23, v) <= KL_VW)
        text_c(cx, cap_y(26, 34, &FONT_23), &FONT_23, v, vc);
    else if (v[sp] && v[sp + 1] >= 'A' && s_len(v + sp + 1) <= 3 && (a[0] <= '9' || a[0] == '-' || a[0] == '+') &&
             text_w(&LFONT_M, a) + 2 + text_w(&LFONT_XS, v + sp + 1) - (int32_t)s_len(a) + 1 <= KL_VW) {
        /* a number and its unit (331 ms, 2.9 kHz: three letters at most): the number at 31 with the unit at 15, or
         * at 23 with the unit at 12 */
        int big = text_w(&FONT_23, a) + 3 + text_w(&LFONT_S, v + sp + 1) <= KL_VW;
        const felucca_font_t *f = big ? &FONT_23 : &LFONT_M, *u = big ? &LFONT_S : &LFONT_XS;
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
        text_fit(cx - (text_w(&FONT_12, a) < KL_VW ? text_w(&FONT_12, a) : KL_VW) / 2, 25, &FONT_12, a, KL_VW, vc);
        text_fit(cx - (text_w(&FONT_12, v + sp + 1) < KL_VW ? text_w(&FONT_12, v + sp + 1) : KL_VW) / 2, 42, &FONT_12,
                 v + sp + 1, KL_VW, vc);
    } else if (text_w(&FONT_12, v) <= KL_VW)
        text_c(cx, cap_y(26, 34, &FONT_12), &FONT_12, v, vc);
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
/* teyp: a brass knob (its rim dark, the face lit from the upper left), a pointer from 7:30 (0) to 4:30 (full) */
#define BRASS_D RGB(110, 84, 32)
#define BRASS_M RGB(184, 145, 62)
#define BRASS_L RGB(241, 216, 148)
#define BRASS_P RGB(58, 42, 16)
#define PANEL_EDGE RGB(90, 62, 37)
static uint8_t brass_fade;                           /* (a greyed knob: its brass sunk into the panel) */
static uint16_t brass_c(uint16_t c) { return brass_fade ? c565_mix(c, K_PANEL, 190) : c; }
/* the four knobs' colours (2026-11-16): KNOB 1 dark green, 2 light green, 3 dark yellow, 4 light yellow; a ring round
 * each field's knob, and what a knob sets in the main band drawn in its colour (Tuning first) */
/* the knobs' colours: every picture a knob turns is drawn in KNOB_C[its knob] (the rings, Tuning, Pitch, Tempo's
 * pictures, the hints' knobs): one change here changes them all */
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static uint16_t KNOB_C[4] = {RGB(160, 30, 50), RGB(30, 110, 140), RGB(255, 112, 0), RGB(205, 90, 255)};   /* (the host:
                                                      * LOOM_K2=R,G,B tries another KNOB 2 colour, knob_c_try) */
#else
static const uint16_t KNOB_C[4] = {RGB(160, 30, 50), RGB(30, 110, 140), RGB(255, 112, 0), RGB(205, 90, 255)};
#endif
static void knob_c_try(void)                         /* (the host: LOOM_K2=R,G,B, a colour tried for KNOB 2) */
{
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    static int once;
    const char *e;
    int r, g, b;
    if (once)
        return;
    once = 1;
    if ((e = getenv("LOOM_K2")) != 0 && sscanf(e, "%d,%d,%d", &r, &g, &b) == 3)
        KNOB_C[1] = RGB(r, g, b);
    if ((e = getenv("LOOM_K1")) != 0 && sscanf(e, "%d,%d,%d", &r, &g, &b) == 3)   /* (KNOB 1's too, 2026-11-26) */
        KNOB_C[0] = RGB(r, g, b);
    if ((e = getenv("LOOM_K3")) != 0 && sscanf(e, "%d,%d,%d", &r, &g, &b) == 3)   /* (KNOB 3, 4: 2026-11-27) */
        KNOB_C[2] = RGB(r, g, b);
    if ((e = getenv("LOOM_K4")) != 0 && sscanf(e, "%d,%d,%d", &r, &g, &b) == 3)
        KNOB_C[3] = RGB(r, g, b);
#endif
}
/* (2026-11-18: forest and petrol: KNOB 3 a petrol, KNOB 4 a light one of it; tape IV's sky blue now the amber KNOB 3
 * had) */
static void big_pass_begin(int pass);              /* (the big card: below, by Tempo's) */
static void big_pass_end(void);
static int big_begin(uint32_t h);
static uint16_t knob_tint;                           /* (knob_row: the field's knob's colour, brass_knob rings it) */
static void brass(float cx, float cy, float r)
{
    cv_dotf(cx, cy, r, brass_c(BRASS_D));
    cv_dotf(cx - r * 0.08f, cy - r * 0.08f, r * 0.86f, brass_c(BRASS_M));
    cv_dotf(cx - r * 0.3f, cy - r * 0.3f, r * 0.45f, brass_c(c565_mix(BRASS_M, BRASS_L, 150)));
    cv_dotf(cx - r * 0.38f, cy - r * 0.38f, r * 0.2f, brass_c(BRASS_L));
}
static float brass_angle(int32_t num, int32_t max)   /* the pointer's angle (screen: y down), 135 .. 405 degrees */
{
    float f = max > 0 ? (float)(num < 0 ? 0 : num > max ? max : num) / (float)max : 0.0f;
    return 2.3561945f + f * 4.712389f;
}
static void brass_knob(float cx, float cy, float r, int32_t num, int32_t max, int hot, int32_t live)
{
    float a = brass_angle(num, max);
    if (hot)                                         /* (the knob turned now: a gold ring) */
        kp_ring(cx, cy, r + 2.0f, K_NOW_M, 1.2f);
    if (knob_tint) {                                 /* the knob itself in its knob's colour (no ring round it,
                                                      * 2026-11-16): a darker rim, a light on it, a dark pointer */
        cv_dotf(cx, cy, r, c565_mix(knob_tint, RGB(0, 0, 0), 70));
        cv_dotf(cx - r * 0.06f, cy - r * 0.06f, r * 0.86f, knob_tint);
        cv_dotf(cx - r * 0.3f, cy - r * 0.3f, r * 0.4f, c565_mix(knob_tint, RGB(255, 255, 255), 60));
        cv_linef(cx, cy, cx + kp_cos(a) * r * 0.85f, cy + kp_sin(a) * r * 0.85f, c565_mix(knob_tint, RGB(0, 0, 0), 150), 2.0f);
    } else {
        brass(cx, cy, r);
        cv_linef(cx, cy, cx + kp_cos(a) * r * 0.85f, cy + kp_sin(a) * r * 0.85f, BRASS_P, 2.0f);
    }
    if (live >= 0) {                                 /* a lock or a motion holds it: a red dot on the rim */
        float b = brass_angle(live, max);
        cv_dotf(cx + kp_cos(b) * (r + 1.5f), cy + kp_sin(b) * (r + 1.5f), 2.0f, K_REC);
    }
}
static void knob_row(const knob_t *k, int now_touch, int dim)
{
    uint32_t i;
    if (SKEUO && !LARGE) {                           /* (teyp: the panel dark, a brown edge; two rows: the row PRESETS
                                                      * turns now edged in gold, the other one faded) */
        cv_round(4, 0, 232, KNB_H - 2, 6, TWO_ROWS && !dim ? K_NOW_M : PANEL_EDGE);
        cv_round(5, 1, 230, KNB_H - 4, 5, dim ? c565_mix(K_PANEL, K_BG, 170) : K_PANEL);
        for (int f = 0; f < 4; f++)                  /* the four fields: a faint white, round corners */
            cv_round(6 + f * 59, 2, 50, KNB_H - 6, 5, c565_mix(dim ? c565_mix(K_PANEL, K_BG, 170) : K_PANEL,
                                                             RGB(255, 255, 255), 16));
    } else
        cv_round(4, 0, 232, KNB_H - 2, 6, dim ? c565_mix(K_BG, K_PANEL, 150) : K_PANEL);   /* (the row not turned
                                                      * now: its panel a little darker) */
    for (i = 0; i < 4; i++) {
        int32_t x = (int32_t)i * 60, cx = LARGE ? 33 + (int32_t)i * 58 : SKEUO ? 31 + (int32_t)i * 59 : x + 30, nw;
                                                     /* (large: 58 apart in the panel; teyp: its fields' middles) */
        int hot = !dim && now_touch && ui.touched == (int)i;
        uint16_t vc = k[i].off ? K_FAINT : hot ? K_SEL : SKEUO && dim ? K_DIM : K_TEXT;   /* (teyp: the row not
                                                      * turned now faded; greyed: its switch off) */
        brass_fade = k[i].off;
        knob_tint = k[i].off ? c565_mix(K_PANEL, KNOB_C[i], 110) : KNOB_C[i];
        if (i && !LARGE && !SKEUO)                   /* (large type: the gaps alone; teyp: none) */
            cv_rect(x, 10, 1, KNB_H - 22, K_LINE);
        if (!k[i].name)
            continue;
        if (LARGE) {
            knob_large(cx, &k[i], hot, vc);
            continue;
        }
        loom_track = text_w(&FONT_12, k[i].name) > (SKEUO ? 50 : 58);   /* (a long name, "Master Level": the field's width, its
                                                      * letters 1 px closer where it needs) */
        nw = text_w(&FONT_12, k[i].name);
        if (nw > (SKEUO ? 50 : 58))
            nw = SKEUO ? 50 : 58;
        text_fit(cx - nw / 2, SKEUO ? 1 : 0, &FONT_12, k[i].name, SKEUO ? 50 : 58, k[i].off ? K_FAINT : hot ? K_TEXT : K_DIM);
        loom_track = 0;
        if (k[i].pic) {                              /* a picture: in the value's and the bar's room */
            knob_pic(cx, 31, 1.0f, &k[i], hot);
            continue;
        }
        if (SKEUO && k[i].max <= 0) {                /* teyp: every field a knob (GO, YES, NO, a value alone: at rest,
                                                      * pointing up), its value under it */
            const felucca_font_t *vf = text_w(&FONT_15, k[i].val) <= 48 ? &FONT_15 : &FONT_12;
            brass_knob((float)cx, 21.0f, 9.0f, 1, 2, hot, -1);
            text_fit(cx - (text_w(vf, k[i].val) < 48 ? text_w(vf, k[i].val) : 48) / 2, 29, vf, k[i].val, 48, vc);
            continue;
        }
        if (SKEUO && k[i].max > 0 && text_w(&FONT_12, k[i].val) > 48 && !k[i].val[s_find_sp(k[i].val)]) {
            loom_track = 1;                          /* (one word a pixel or two too wide, "parameters": closer) */
            if (text_w(&FONT_12, k[i].val) > 50)
                loom_track = 0;
        }
        if (SKEUO && k[i].max > 0 && (text_w(&FONT_12, k[i].val) <= 48 || loom_track)) {   /* teyp: the brass knob,
                                                      * its value under it */
            const felucca_font_t *vf = !loom_track && text_w(&FONT_15, k[i].val) <= 48 ? &FONT_15 : &FONT_12;
            brass_knob((float)cx, 21.0f, 9.0f, k[i].num, k[i].max, hot, k[i].live);
            text_c(cx, 29, vf, k[i].val, vc);
            loom_track = 0;
            continue;
        }
        if (SKEUO && k[i].max > 0) {                 /* (too long a value: the knob as ever, the words in two lines
                                                      * over it) */
            int sp = s_find_sp(k[i].val);
            brass_knob((float)cx, 21.0f, 9.0f, k[i].num, k[i].max, hot, k[i].live);
            if (k[i].val[sp]) {
                char a[24];
                const char *rest = k[i].val + sp + 1;
                uint32_t n = (uint32_t)sp < sizeof a - 1u ? (uint32_t)sp : sizeof a - 1u;
                for (uint32_t j = 0; j < n; j++)
                    a[j] = k[i].val[j];
                a[n] = 0;
                int32_t wa = text_w(&FONT_12, a) < 48 ? text_w(&FONT_12, a) : 48;
                int32_t wr = text_w(&FONT_12, rest) < 48 ? text_w(&FONT_12, rest) : 48, wm = wa > wr ? wa : wr;
                shade(cx - wm / 2 - 2, 19, wm + 4, 24, K_PANEL, 170);   /* (the words over the knob: a half-clear backing) */
                text_fit(cx - wa / 2, 18, &FONT_12, a, 48, vc);
                text_fit(cx - wr / 2, 30, &FONT_12, rest, 48, vc);
            } else
                text_fit(cx - 24, 27, &FONT_12, k[i].val, 48, vc);
            continue;
        }
        if (upper_only(k[i].val) && text_w(&FONT_23, k[i].val) <= 48)   /* (48 px: clear of the panel's sides) */
            text_c(cx, cap_y(12, 28, &FONT_23), &FONT_23, k[i].val, vc);
        else if (text_w(&FONT_15B, k[i].val) <= 48)
            text_c(cx, cap_y(12, 28, &FONT_15B), &FONT_15B, k[i].val, vc);
        else if (text_w(&FONT_12, k[i].val) <= 48)
            text_c(cx, cap_y(12, 28, &FONT_12), &FONT_12, k[i].val, vc);
        else if (k[i].val[s_find_sp(k[i].val)]) {   /* two words: two lines ("ramp" / "down") */
            char a[24];
            const char *sp = k[i].val + s_find_sp(k[i].val);
            uint32_t n = (uint32_t)(sp - k[i].val) < sizeof a - 1u ? (uint32_t)(sp - k[i].val) : sizeof a - 1u;
            for (uint32_t j = 0; j < n; j++)
                a[j] = k[i].val[j];
            a[n] = 0;
            text_fit(cx - (text_w(&FONT_12, a) < 48 ? text_w(&FONT_12, a) : 48) / 2, 11, &FONT_12, a, 48, vc);
            text_fit(cx - (text_w(&FONT_12, sp + 1) < 48 ? text_w(&FONT_12, sp + 1) : 48) / 2, 24, &FONT_12, sp + 1, 48, vc);
        } else
            text_fit(cx - 24, cap_y(12, 28, &FONT_12), &FONT_12, k[i].val, 48, vc);
        if (k[i].max > 0 && !SKEUO) {
            int32_t bw = 44 * k[i].num / k[i].max;
            cv_round(cx - 22, 41, 44, 6, 3, K_LINE);
            if (bw > 0)
                cv_round(cx - 22, 41, bw < 6 ? 6 : bw, 6, 3, k[i].off ? K_FAINT : hot ? K_SEL : K_NOW);
            if (k[i].live >= 0) {                    /* a lock or a motion holds it now: where, a dot on the bar */
                int32_t lx = cx - 22 + 38 * k[i].live / k[i].max;
                cv_round(lx - 1, 39, 8, 10, 4, K_BG);
                cv_round(lx, 40, 6, 8, 3, K_REC);
            }
        }
    }
    brass_fade = 0;
    knob_tint = 0;
}
static void page_knobs(knob_t *k);
static void two_rows_knobs(knob_t *up, knob_t *down)   /* a two rows page's knobs, the upper row's and the lower's */
{
    int trk = sel_trk();
    if (ui.page == P_SETUP || ui.page == P_STATUS) {   /* Setup's knobs, on Settings since 2026-11-25 (Setup
                                                      * (2026-11-15: its list gone): the lights, the brightness, the
                                                      * theme, the tutorial again above; USB audio, the USB port below */
        static char bt[8];
        memset(up, 0, 4 * sizeof up[0]);
        memset(down, 0, 4 * sizeof down[0]);
        for (int i = 0; i < 4; i++)
            up[i].live = down[i].live = -1;
        kname(&up[0], "HARDCORE", ONOFF, (proj.rsv[3] & HARDCORE) != 0, 2);   /* (LIGHTS' place: always on,
                                                      * 2026-11-21) */
        bt[0] = 0;
        s_cat(num_s((uint32_t)bright_pct(), bt), "%");   /* (the colours' %, 2026-11-26) */
        kv(&up[1], "BRIGHT", bt, bright_level() - 1, 9);
        kv(&up[2], "THEME", THEME_OF_PROJ()->name, theme_ix(), (int32_t)NTHEMES - 1);
        (void)USBA_NAME;                         /* (USB AUDIO: always full, no knob, 2026-11-21) */
#if FM1B_USB_HOST
        kv(&down[1], "USB PORT", plat_usb_host_state() ? "MIDI" : "computer", plat_usb_host_state() ? 1 : 0, 1);
#endif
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
        if (fx_pick_type(pick) == FXT_DELAY) {      /* (a delay: the effect, its TIME and REPEATS only, 2026-11-16) */
            down[1].name = down[3].name = 0;
            return;
        }
        kn(&up[1], "LP", par[TP_CUT], 127);         /* (LP on KNOB 2, HP on KNOB 3: 2026-11-16) */
        kn(&up[2], "HP", par[TP_FENV], 127);
        return;
    }
    if (is_aux(trk))
        return;
    if (ui.page == P_ENGINE) {                       /* Adjust: FAVORITE and RANDOM above (where Instrument had them),
                                                      * the engine's four below */
        /* (FAVORITE: Combination's heart since 2026-11-27) */
        /* (RANDOM gone, 2026-12-15) */
        if (uslot_of(trk) >= 0) {                    /* a user sample: ROOT, the note it was recorded at (R22: kept
                                                      * with the sample, not the song) */
            static char rn[8];
            const smp_t *sm = smp_get(proj.trk[trk].par[TP_E1]);
            int r = smp_uset[uslot_of(trk)][US_ROOT] ? smp_uset[uslot_of(trk)][US_ROOT] : sm ? sm->root : 60;
            static char pn[8];
            int pt = smp_uset[uslot_of(trk)][US_PT] ? smp_uset[uslot_of(trk)][US_PT] : r;
            num_i(r / 12 - 1, s_cat(rn, NOTE_NAME[r % 12]));
            kv(&up[2], "RECORDED", rn, r, 127);       /* (once ROOT; RECORDED AS cut short, the user, 2026-11-27) */
            num_i(pt / 12 - 1, s_cat(pn, NOTE_NAME[pt % 12]));
            kv(&up[3], "PITCH TO", pn, pt, 127);      /* (a sample kit's key plays it at this note, 2026-11-27) */
            if (!sm)
                up[2].off = up[3].off = 1;
        }
        return;
    }
    if (ui.page == P_LFO) {                          /* LFO: the type above, its rate, amount, dest below */
        up[0] = down[0];
        up[0].name = "Type";
        if (proj.trk[trk].par[TP_LTYPE] % NLT != LT_OFF) {   /* its shape and envelope (once LFO 2's page) */
            ktp(&up[1], trk, TP_LX);
            ktp(&up[2], trk, TP_LX2);
        }
        down[0] = down[1], down[1] = down[2], down[2] = down[3];
        memset(&down[3], 0, sizeof down[3]);
        down[3].live = -1;
        return;
    }
    ktp(&up[0], trk, ftype_param(trk, P_FILTER));    /* Filter: the type above */
    if (ftype_param(trk, P_FILTER) == TP_FTYPE)      /* (off at the knob's left end) */
        up[0].num = (proj.trk[trk].par[TP_FTYPE] % NFT + 1) % NFT;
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
/* loop's head (a filled triangle, its tip 5 ahead along (tx, ty) from (hx, hy), its base 2 behind): undo's and
 * redo's too (2026-11-16) */
static void tool_solid_head(float hx, float hy, float tx, float ty, uint16_t c)
{
    for (float t = -4.5f; t <= 4.5f; t += 0.5f)
        cv_linef(hx + tx * 5.0f, hy + ty * 5.0f, hx - tx * 2.0f - ty * t, hy - ty * 2.0f + tx * t, c, 1.0f);
}
static void tool_icon(int i, float x, float y, uint16_t c)
{
    switch (i) {
    case 0:                                          /* undo: a half circle over, loop's solid head at its left end
                                                      * pointing down; redo (1) the same mirrored */
    case 1: {
        const float a = 3.3f, r = 5.5f, cy = y + 1.0f, sx = i ? 1.0f : -1.0f;
        float hx = x + sx * r * -kp_cos(a), hy = cy + r * kp_sin(a);   /* (the arc's end: undo's left, redo's right) */
        kp_arc(x, cy, r, a, 6.2831853f - (a - 3.1415927f), c, 1.5f);
        tool_solid_head(hx, hy, sx * -kp_sin(a), -kp_cos(a), c);   /* (on along the arc: down) */
        break;
    }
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
        tool_solid_head(hx, hy, tx, ty, c);          /* (the head: a filled triangle, its tip ahead along the line;
                                                      * large enough to read at 14 px) */
        break;
    }
    case 8:                                          /* blank bar: an asterisk */
        cv_linef(x, y - 6.5f, x, y + 6.5f, c, 1.6f);
        cv_linef(x - 5.6f, y - 3.2f, x + 5.6f, y + 3.2f, c, 1.6f);
        cv_linef(x - 5.6f, y + 3.2f, x + 5.6f, y - 3.2f, c, 1.6f);
        break;
    case 11: {                                       /* scene remix (2026-12-18, was a chain): A, B, C down a
                                                      * slant, large, each overlapping the one before (the user) */
        static const char *const L[2] = {"A", "B"};   /* (A and B alone, large: three did not fit the key) */
        ga_pic = 1;
        for (int l = 1; l >= 0; l--) {               /* (B first, A in front of it; each ringed in the key's colour:
                                                      * the overlap reads as one laid on the other) */
            const float lx = x + (l ? 3.0f : -3.0f), ly = y + (l ? 5.5f : -5.5f);
            const int32_t tx = (int32_t)(lx - (float)text_w(&FONT_18B, L[l]) * 0.5f + 0.5f), ty = (int32_t)(ly - 9.0f);
            for (int o = 0; o < 9; o++)
                if (o != 4)
                    cv_text(tx + o % 3 - 1, ty + o / 3 - 1, &FONT_18B, L[l], tool_bg);
            cv_text(tx, ty, &FONT_18B, L[l], c);
        }
        ga_pic = 0;
        break;
    }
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
        if (i == 9) {                                /* (the arrow on the bookmark's middle: l + 4, 2026-11-16) */
            float mx = (float)l + 3.5f;       /* (pixel centres: l .. l + 7, the middle 3.5, 2026-12-14) */
            cv_linef(mx, y - 10.0f, mx, y - 4.5f, c, 2.0f);
            tool_arrow_head(mx, y - 3.5f, 0.0f, 1.0f, c);
        } else {
            cv_linef(x - 8.5f, y - 2.0f, x - 2.5f, y - 2.0f, c, 1.5f);
            tool_arrow_head(x - 1.5f, y - 2.0f, 1.0f, 0.0f, c);
        }
        break;
    }
    }
}
/* the punch-in FX' white keys, left to right: their bits (engine.h PF_*; 2026-11-20: the octave up beside the octave
 * down) */
static const uint8_t PF_KEY[NPF] = {PF_OCTDN, PF_OCTUP, PF_LP, PF_HP, PF_GATE, PF_SCRATCH, PF_WOBBLE, PF_CRUSH, PF_RISER,
                                    PF_MOREN, PF_STOP};
/* the punch-in FX' pictures (by bit): lines through points (-8..8 about the key's middle; 99 lifts the pen, 98 ends):
 * an octave down, low-pass, high-pass, gate, an octave up, scratch (a record, a hand's stroke on it), wobble, echo
 * throw (a note and its echoes), riser (a curve climbing, an arrow up), morendo (a hairpin closing), tape stop */
static void pfx_icon(int i, float x, float y, uint16_t c)
{
    static const int8_t P[NPF][32] = {
        {0, -7, 0, 6, 99, 99, -4, 2, 0, 7, 4, 2, 98},
        {-7, -3, 0, -3, 6, 5, 98},
        {-6, 5, 0, -3, 7, -3, 98},
        {-7, 4, -7, -4, -2, -4, -2, 4, 2, 4, 2, -4, 7, -4, 7, 4, 98},
        {0, 7, 0, -6, 99, 99, -4, -2, 0, -7, 4, -2, 98},
        {98, 98},
        {-7, 0, -5, -4, -3, -4, -1, 0, 1, 4, 3, 4, 5, 0, 7, -3, 98},
        {98, 98},
        {-7, 6, -3, 5, 0, 3, 3, -1, 5, -6, 99, 99, 2, -5, 5, -7, 7, -4, 98},
        {-7, -4, 7, 0, -7, 4, 98},
        {-5, -5, 5, -5, 5, 5, -5, 5, -5, -5, 99, 99, -3, -3, 3, -3, 3, 3, -3, 3, -3, -3, 98}};
    const int8_t *p = P[i % NPF];
    if (i == PF_CRUSH) {                             /* (the echo throw: a note, its echoes fading away) */
        cv_dotf(x - 5.0f, y, 3.2f, c);
        cv_dotf(x + 1.0f, y, 2.3f, c);
        cv_dotf(x + 5.5f, y, 1.6f, c);
        cv_dotf(x + 9.0f, y, 1.0f, c);
        return;
    }
    if (i == PF_SCRATCH) {                           /* (a record, its spindle; a stroke across it, back and forth) */
        kp_ring(x, y, 6.0f, c, 1.5f);
        cv_dotf(x, y, 1.3f, c);
        cv_linef(x - 8.0f, y + 6.5f, x - 3.0f, y + 2.5f, c, 1.6f);
        cv_linef(x - 3.0f, y + 2.5f, x - 6.0f, y + 1.5f, c, 1.6f);
        return;
    }
    for (int j = 0; p[j] != 98 && p[j + 2] != 98; j += 2) {
        if (p[j] == 99 || p[j + 2] == 99)
            continue;
        cv_linef(x + (float)p[j], y + (float)p[j + 1], x + (float)p[j + 2], y + (float)p[j + 3], c, 1.6f);
    }
}
static void draw_knobs(void)
{
    knob_t k[4], k2[4];
    uint32_t h = hash_u(2166136261u, ui.page | (uint32_t)ui.touched << 8), i;
    int now_touch = plat_ms() < ui.touch_until;
    if (!KNB_H) {                                    /* (Tempo: no knobs' row; the row's next page drawn whole,
                                                      * 2026-11-21: a card covered it) */
        ui.sig[2] = 0;
        return;
    }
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
    h = hash_u(h, (uint32_t)now_touch | (uint32_t)TWO_ROWS << 1 | (uint32_t)ACT_ROW << 2 | (uint32_t)seq_tools() << 5);
    if (h == ui.sig[2])
        return;
    ui.sig[2] = h;
    if (ui.page == P_ARRANGE && !seq_tools()) {      /* the tape: QUANT, IN, OUT only with the tools on (not in the main
                                                      * view, not with the punch-in FX): the walnut there */
        cv_begin(240, KNB_H, K_BG);
        cv_blit(0, KNB_Y);
        return;
    }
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
    case P_MASTER: case P_MASTER3: case P_GLFO: case P_TUNE: case P_METRO: case P_CLICK: case P_TEMPO: case P_SETUP:
    case P_STATUS:
        s_cat(t, "all tracks");
        break;
    case P_SAVE:                                     /* (no title, no crumb) */
        break;
    default:
        track_crumb(t);
        break;
    }
}
static void draw_tag(void)
{
    if (!TAG_H) {                                    /* (the tape's tools on: no tag band; its next page drawn whole) */
        ui.sig[3] = 0;
        return;
    }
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
    while ((w = segs_w(&FONT_12, v)) > r - 16 && *v) {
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
    segs(x, big ? 1 : -2, &FONT_12, v, K_TEXT);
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
            s_cat(t, ask_gauge_on() ? "" : "SEL yes|HOME no");   /* (SAVE: the gauge says it, KNOB 1 turns it) */
        return;
    }
    if ((ui.btn >> B_REC & 1u) && !home_held()) {   /* (playing: the keys record onto the tape) */
        s_cat(t, "KEYS record notes");
        return;
    }
    if (seq_tools() && home_held() && !lst.open) {   /* the tools with HOME: every track at once */
        s_cat(t, "2 split|3 glue");
        return;
    }
    if (seq_tools() && !lst.open) {                 /* SEQ on (or held): the tape's tools on the white keys */
        s_cat(t, proj.rsv[3] & HARDCORE ? "2 split|3 glue" : "1 undo|2 split|3 glue");
        return;
    }
    if (ui.card) {
        s_cat(t, "let go: nothing changes");
        return;
    }
    if (lst.open && lst.n) {
        int k = lst.row[lst.sel].kind;
        if (k == LK_NOTE) {
            s_cat(t, "HOME back");
            return;
        }
        s_cat(t, k == LK_ACTION ? "SEL confirm|HOME back"                       /* (the menu's rules: an action, a */
               : k == LK_PICK && !pick_sets(lst.row[lst.sel].id) ? "ALGO pick|SEL confirm|HOME back"   /* choice, a */
               : "ALGO change|SEL back");                /* setting or a knob's row) */
        return;
    }
                                                 /* (HOME held: no hints of its own, 2026-11-16) */
    switch (ui.page) {
    case P_ARRANGE:
        s_cat(t, recording() ? "KEYS record|REC punch out|PLAY stop" : "KEYS play|REC+PLAY record|SEL tools");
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
        s_cat(t, "SEL settings|KEYS play");
        break;
    case P_METRO: case P_CLICK: case P_TEMPO:
        s_cat(t, "KEYS play");
        break;
    case P_SAVE:
        s_cat(s_cat(s_cat(t, "SEL "), SONG_ACT[ui.song_act % NSONG_ACT]), "|HOME back");
        break;
    case P_SOUND:
        s_cat(t, "KEYS play");
        break;
    case P_MASTER: case P_STATUS:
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
            s_cat(t, TEYP_LEGACY ? "POOL on Steps: hold a step, SEQ|steps on or off" : "KEYS held: random notes");
        else if (is_drum(trk) && ui.page == P_FILTER)
            s_cat(t, "PRESET type|KEYS pick a key");
        else if (is_drum(trk) && (ui.page == P_ENV2 || ui.page == P_KITF))
            s_cat(t, ui.page == P_KITF ? "PRESET on or off|KEYS play" : "KEYS play");
        else if (is_drum(trk) && ui.page <= P_LFO2)
            s_cat(t, ui.page == P_SOUND ? "KEYS play" : "KEYS pick a key, play");
        else if (ui.page == P_ENGINE)
            s_cat(t, "KEYS play|SEL engine");
        else if (ui.page == P_FILTER)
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
        s_cat(t, home_held() ? "ALL TRACKS: 1 lift|2 drop" : "1 lift|2 drop|3 split|4 glue|5 erase");
        return;
    }
                                                 /* (HOME held: no hints of its own, 2026-11-16) */
    if (n > 1)                        /* SELECT names what it turns to where that is the point of the page */
        e = s_cat(t, p == P_CHARACTER ? "SELECT sends" : p == P_SENDS ? "SELECT effects" : p == P_ENV ? "SELECT filter"
                     : p == P_LFO ? "SELECT more" : "SELECT page");
    if (p < P_MASTER)
        e = s_cat(e, *t ? "|ALGO track" : "ALGO track");
    {
        const char *a = p == P_ARRANGE ? "sound"
                        /* (a kit's key: the keys pick it, not PRESETS) */
                        : p == P_ENGINE && is_fx(trk) ? "effect"
: 0;   /* (Mix: KNOB 1 the tape, 2026-12-15) */   /* (Engine, Filter, the FX pages: the footer says it) */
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
            if (s_eq(b, "SELECT"))                   /* (the roles swapped, 2026-11-20, ui.c ui_enc: what the hints
                                                      * call SELECT is the knob marked ALGO, ALGO's PRESETS, PRESETS'
                                                      * SELECT) */
                s_cat(b, "ALGO");
            else if (s_eq(b, "ALGO"))
                s_cat(b, "PRESET");
            else if (s_eq(b, "PRESET"))
                s_cat(b, "SEL");                     /* (the encoder SELECT shows as SEL: its round chip tells it from
                                                        the button) */
            else if (s_eq(b, "SEL") && !sel_confirm())   /* (the buttons SEL and EDIT swapped, 2026-12-02: each by
                                                      * the name on its button; a choice confirmed: SEL's own) */
                b[0] = 0, s_cat(b, "EDIT");
            else if (s_eq(b, "EDIT") && !sel_confirm())
                b[0] = 0, s_cat(b, "SEL");
            int32_t pad = enc ? BOT_PAD_E : BOT_PAD;
            w = text_w(&FONT_12, b) + 2 * pad;
            if (draw) {
                cv_round(x, y, w, BOT_PH, enc ? 7 : 2, K_TEXT);
                cv_round(x + 1, y + 1, w - 2, BOT_PH - 2, enc ? 6 : 1, K_BG);
                cv_text(x + pad, cap_y(y, BOT_PH, &FONT_12) - (s_has_q(b) ? 1 : 0), &FONT_12, b, K_TEXT);   /* (Q's tail) */
            }
            x += w;
            if (i < c) {
                if (draw)
                    cv_text(x + 2, cap_y(y, BOT_PH, &FONT_12), &FONT_12, "+", K_TEXT);
                x += text_w(&FONT_12, "+") + 4;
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
/* the footer's band: a little darker than the walnut, set off (round corners, as the knobs' panel) */
static void foot_panel(void)
{
    cv_round(4, 0, 232, 2 * BOT_LH - 1, 6, SKEUO ? PANEL_EDGE : K_LINE);   /* (as the knobs' panel: its edge, darker in) */
    cv_round(5, 1, 230, 2 * BOT_LH - 3, 5, c565_mix(K_PANEL, RGB(0, 0, 0), 60));
}
/* the footer's knobs: the left column and the right always as far apart as PRESETS' widest job needs (every page the
 * same: the knobs stay where they are) */
static int32_t foot_gap(void)
{
    return 9 + 24 + 2 + 6;                           /* (PRESETS' two bars, 24 px from 9 right of its knob, a breath of
                                                      * air, then the next knob's edge) */
}
/* PRESETS' job as a picture in its 24 px (no room for words): pick an effect, a list with a row marked; the filter's
 * type, a low-pass's curve */
static void foot_job_pic(int32_t x, int32_t cy, int fx)
{
    if (fx) {
        for (int r = 0; r < 3; r++)
            cv_round(x + 6, cy - 6 + r * 5, 16, 2, 1, r == 1 ? K_TEXT : K_DIM);
        cv_dotf((float)(x + 2), (float)(cy - 1) + 0.5f, 1.8f, K_TEXT);
    } else {
        pen_t pn = {0};
        for (int i = 0; i <= 22; i++) {
            float u = (float)i / 22.0f, y = u < 0.55f ? -3.0f : u < 0.7f ? -3.0f - (u - 0.55f) * 20.0f
                                                             : -6.0f + (u - 0.7f) * 40.0f;
            pen_to(&pn, (float)(x + 1 + i), (float)cy + fm_minf(y, 6.0f), K_TEXT);
        }
    }
}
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
    const felucca_font_t *job = &FONT_15;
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
    if ((ui.page == P_STEP && stp_trk() >= 0) || ui.page == P_CHAIN)   /* (SEQ: the step SELECT picks, Scene Chain its place) */
        h = hash_u(h, (uint32_t)stp_cur[stp_trk() >= 0 ? stp_trk() : 0] | (uint32_t)sc_cur << 8 | 0x5C000000u);
    if (knob_foot())                                 /* (its track's pill, its PRESET's job) */
        h = hash_u(h, (uint32_t)sel_trk() | (uint32_t)trk_ink(sel_trk()) << 8 | (uint32_t)ui.page << 24 |
                          (uint32_t)group_n(page_group(ui.page)) << 20 |
                          (uint32_t)home_held() << 31);
    h = hash_u(h, (uint32_t)(ui.page == P_SREC && sampler_on()) | 0x5D000000u | knob_live() << 8);
    if (h == ui.sig[4])
        return;
    ui.sig[4] = h;
    if (knob_foot() && ENC_Y != FOOT_Y && !list && (!ui.ask || ask_gauge_on()) && !ui.card) {   /* (the tools too: their keys in the
                                                      * tape's card since 2026-11-16) */
        /* EDIT's pages: the four knobs at the left as the FM-1 has them (MASTER, SELECT above, PRESETS, ALGORITHM
         * below: a four's dots), each with what it does here (ALGORITHM: the track's pill); no other hints */
        int trk = sel_trk();
        const char *pj = (ui.page == P_ENGINE && is_fx(trk)) || ((ui.page == P_FX1 || ui.page == P_FX2) && !fx_delay_page(ui.page))
                         ? "Pick Effect"
                         : ui.page == P_FILTER && !TWO_ROWS && !filter_card(ui.page) && !is_drum(trk) ? "Filter Type" : "";   /* (a kit: none, 2026-11-26) */
                                                     /* (PRESETS' job here; a kit's key: the keys) */
        int popup = 0;                                /* (the sampler: Sample Record's own page since 2026-11-27) */
        const char *KJOB[4] = {"", group_n(page_group(ui.page)) > 1 && !popup ? "Swipe Pages" : "", pj, ""};
        cv_begin(240, 2 * BOT_LH, K_BG);
        foot_panel();
        /* every knob's job right by it: PRESETS' (the left column's only one) between the columns, so they stand
         * that much further apart; SELECT's and ALGORITHM's right of the right column */
        /* (2026-11-20: SELECT and PRESETS swapped, ui.c ui_enc: the knob marked PRESETS, below at the left, turns the
         * pages and the head, its dots between the columns, as wide as they need; the knob marked SELECT, above at
         * the right, picks: its picture right of it) */
        int32_t need = 24;                           /* (2026-11-20 again: PRESETS and ALGORITHM swapped too: below at
                                                      * the left the track's pill, at the right the pages' dots) */
        if (ui.page != P_GFX && ui.page != P_SREC && !popup && !page_global(ui.page))   /* (Sample Recorder: no tape,
                                                      * 2026-12-04) */
            need = text_w(&FONT_12, TRK_LABEL(sel_trk())) + 10 + (SKEUO ? 2 : 0) + 0;
        int32_t gap = foot_gap() + (need > 24 ? need - 24 : 0), px0 = BOT_X + 5 + 9, jx = BOT_X + 5 + gap + 10;
        for (int i = 0; i < 4; i++) {
            float cx = (float)(BOT_X + 5 + (i & 1) * gap), cy = (float)(BOT_LH / 2 + (i >> 1) * BOT_LH);
            const int j = i == 1 ? 2 : i == 2 ? 3 : i == 3 ? 1 : i;   /* (the role the knob here has: 1 SELECT's, 2
                                                      * PRESETS', 3 ALGORITHM's; ui.c ui_enc) */
            const int32_t rx = (i & 1) ? jx : px0;    /* (where its job goes) */
            if (SKEUO) {                             /* (teyp: small brass knobs) */
                brass(cx, cy, 5.5f);
                cv_linef(cx, cy, cx + 3.0f, cy - 3.0f, BRASS_P, 1.4f);
            } else {
                kp_ring(cx, cy, 5.0f, K_DIM, 1.4f);
                cv_linef(cx, cy, cx + 2.6f, cy - 2.6f, K_DIM, 1.4f);   /* (its pointer) */
            }
            if (ui.page == P_ARRANGE && (j == 1 || j == 2)) {   /* HOME: SELECT the head (a playhead, its bar),
                                                      * PRESETS the zoom (the magnifier, small) */
                int32_t x = rx, y = (int32_t)cy;
                if (j == 1) {
                    char bt[8];
                    int bar = tape_goto >= 0 ? tape_goto : (int)(tape_now() / TAPE_TPB);
                    cv_rect(x + 2, y - 3, 2, 10, K_TEXT);   /* (the playhead as on the tape: a line, its chevron
                                                      * on top; black and white) */
                    for (int r = 0; r < 4; r++)
                        cv_rect(x - 1 + r, y - 7 + r, 8 - 2 * r, 1, K_TEXT);
                    num_s((uint32_t)bar + 1u, bt);
                    cv_text(x + 9, cap_y(y - BOT_LH / 2, BOT_LH, &FONT_15B), &FONT_15B, bt, K_TEXT);   /* (larger,
                                                      * 2026-12-13) */
                } else {
                    int lv = NTZOOM - 1 - tape_zoom % NTZOOM;   /* (its size as it grows, but within the row's
                                                      * 16 px: the panel's edge never cuts it, 2026-11-16) */
                    float t = (float)lv / (float)(NTZOOM - 1), unit = (5.0f + 8.0f * t) * 1.7071f + 6.0f + 7.6f * t;
                    kp_zoom((float)(rx + 9), (float)y, (6.0f + 8.0f * t) / unit, lv, K_TEXT);   /* (every
                                                      * level its own size: 6 .. 14 px tall) */
                }
                continue;
            }
            if (j == 2 && ui.page == P_KITF && !is_aux(trk)) {   /* Kit filter: PRESETS turns the kit's bus filter
                                                      * on or off: a switch */
                kp_switch((float)(rx + 13), cy, 0.6f, proj.trk[trk].par[TP_FTYPE] == FT_DYNAMIC, K_TEXT);
                continue;
            }
            if (j == 2 && TWO_ROWS) {   /* PRESETS, two rows of knobs: a line each, the row it turns
                                                      * now white */
                int32_t x = rx, y = (int32_t)cy;     /* (two small panels, as the rows are) */
                uint16_t on = SKEUO ? BRASS_M : K_TEXT;   /* (teyp: the row turned now in bronze) */
                cv_round(x, y - 6, 24, 5, 2, ACT_ROW == 0 ? on : K_LINE);
                cv_round(x, y + 1, 24, 5, 2, ACT_ROW == 1 ? on : K_LINE);
                continue;
            }
            if (j == 2 && ((ui.page == P_STEP && stp_trk() >= 0) || ui.page == P_CHAIN)) {   /* (SEQ: SELECT picks the
                                                      * step, Scene Chain's place: < 3 >; ALGORITHM's till 2026-12-14) */
                char sn[4];
                const int32_t y = (int32_t)cy;
                num_s(ui.page == P_CHAIN ? (uint32_t)sc_cur + 1u : (uint32_t)(stp_cur[stp_trk()] % stp_len_ui()) + 1u, sn);
                cv_linef((float)rx + 5.0f, (float)y - 4.0f, (float)rx + 1.0f, (float)y, K_TEXT, 1.6f);
                cv_linef((float)rx + 1.0f, (float)y, (float)rx + 5.0f, (float)y + 4.0f, K_TEXT, 1.6f);
                text_c(rx + 20, cap_y(y - BOT_LH / 2, BOT_LH, &FONT_15B), &FONT_15B, sn, K_TEXT);   /* (as HOME's bar,
                                                      * 2026-12-13) */
                cv_linef((float)rx + 35.0f, (float)y - 4.0f, (float)rx + 39.0f, (float)y, K_TEXT, 1.6f);
                cv_linef((float)rx + 39.0f, (float)y, (float)rx + 35.0f, (float)y + 4.0f, K_TEXT, 1.6f);
            } else if (j == 1 && KJOB[1][0]) {       /* SELECT: the page dots by it, this one lit */
                int g = page_group(ui.page), n = group_n(g), d = grp_index(ui.page);
                for (int q = 0; q < n; q++)
                    cv_round(rx + q * 11, (int32_t)cy - 4, 8, 8, 4, q == d ? K_TEXT : K_LINE);   /* (the dots alone; larger,
                                                      * 2026-12-02) */
            } else if (j == 2 && KJOB[2][0])         /* PRESETS: its job a picture */
                foot_job_pic(rx, (int32_t)cy, KJOB[2][1] == 'i');
            else if (KJOB[j][0])
                cv_text(rx, cap_y((i >> 1) * BOT_LH, BOT_LH, &FONT_12), &FONT_12, KJOB[j], K_TEXT);
            else if (j == 3 && ui.page != P_GFX && ui.page != P_SREC && ui.page != P_MIX && !popup && !page_global(ui.page)) {   /* (Mix:
                                                      * KNOB 1 picks the tape, no pill, 2026-12-15) */  /* ALGORITHM: the track it changes, its pill (Global FX: no tape) */
                int pt = sel_trk();
                const char *tn = TRK_LABEL(pt);
                int32_t ph = 13, pw = tpill_ws(&FONT_12, ph, tn), py = BOT_LH + (BOT_LH - ph) / 2;
                tape_pill(rx, py, pw, ph, &FONT_12, tn, RGB(238, 232, 218), RGB(24, 20, 16));   /* (the footer: white
                                                      * pill, black number, the dark one too faint here, 2026-12-13) */
                                                     /* (Mix's black keys: under its strips, 2026-11-21) */
            }
        }
        uint32_t live = knob_live();
        for (int i = 0; i < 4; i++) {                /* the right half: KNOB 1-4 in a row, each knob itself in its
                                                      * colour (as the knobs' fields: which knob turns what, 2026-11-16) */
            float cx = 170.0f + (float)i * 19.0f, cy = (float)(BOT_LH / 2);   /* (raised to the upper knob's row,
                                                      * 2026-12-02) */
            uint16_t kc = live >> i & 1u ? KNOB_C[i] : RGB(96, 90, 84);   /* (no job here: grey, still there, so the
                                                      * four keep their places, 2026-11-16) */
            cv_dotf(cx, cy, 5.5f, c565_mix(kc, RGB(0, 0, 0), 70));    /* (its rim, a shade darker; as small as
                                                      * the left ones, 2026-11-16) */
            cv_dotf(cx, cy, 4.6f, kc);
            cv_dotf(cx - 1.0f, cy - 1.0f, 2.2f, c565_mix(kc, RGB(255, 255, 255), live >> i & 1u ? 50 : 20));   /* (a light on it) */
            cv_linef(cx, cy, cx + 3.0f, cy - 3.0f, c565_mix(kc, RGB(0, 0, 0), 150), 1.4f);   /* (its pointer) */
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
            job = f ? &FONT_12 : &FONT_15;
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
            job = f ? &FONT_12 : &FONT_15;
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
    if (split < 0 || job != &FONT_15) {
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
    foot_panel();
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
/* a card's band: the main band (large type: down to the hints, over the tag and the knobs), its lines' pitch */
#define CARD_H (LARGE ? ENC_Y - MAIN_Y : BANDS[0].main_h)   /* (a card: the normal bands, two rows of knobs or not) */
#define CARD_LH (LARGE ? FONT_15.h + 1 : 17)
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
#endif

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
    static char slot_t[24], fol_t[24], kit_t[24], from_t[24], key_t[24];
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
        if (TEYP_LEGACY) {                          /* (the conductor: pattern.h TEYP_LEGACY) */
            s_cat(fol_t, FOLLOW_NAME[proj.trk[trk].par[TP_BRAIN] % NBM]);
            list_add(ACTION_NAME[A_FOLLOW], fol_t, LK_PICK, A_FOLLOW);
        }
    }
}
/* GLO's pages but Setup: their knobs, page by page; Master out's settings with its knobs */
static void list_mix(int g)
{
    for (int gi = 0; gi < group_n(g); gi++) {
        int p = grp_page(g, gi);
        if (p == P_SETUP || p == P_STATUS || p == P_TUNE || p == P_METRO || p == P_CLICK || p == P_TEMPO || p == P_MIX || p == P_MASTER ||
            p == P_FLOW || p == P_MASTER3 ||         /* (Master out: no SEL list, 2026-11-20) */
            p == P_GLFO)                            /* (Mix, Master EQ, LFO: their knobs alone) (Tuning, Metronome: their own
                                                                           * pages only, no list entry) */
            continue;
        list_page_section(p);
    }
}
/* GLO's Setup and Debug: the FM-1's own settings */
static void list_setup(int g)
{
    list_head("USB and MIDI");
#if FM1B_USB_HOST
    list_add(ACTION_NAME[A_USB_HOST], plat_usb_host_state() ? "MIDI" : "computer", LK_PICK, A_USB_HOST);
#endif
    list_head("The Teyp Suite");
    list_page_knobs(P_SETUP, 9u);                    /* LIGHTS, THEME */
    if (TEYP_LEGACY)
        list_add(ACTION_NAME[A_LOOP_FREE], proj.rsv[2] & LOOP_FREE ? "drift" : "in time", LK_PICK, A_LOOP_FREE);
    {
        static char bt_t[8];
        s_cat(num_s((uint32_t)bright_pct(), bt_t), "%");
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
            s_cat(spd, "0 ms");
        (void)dep, (void)spd;                        /* (the bend: GLO's Pitch Bend page now) */
    }
    if (group_n(g) > 6)
        list_page_knobs(P_STATUS, 15u);
}
static int list_is_setup(int p) { return p == P_SETUP || p == P_STATUS; }
static void list_build(void)
{
    int keep = ui.page, g = page_group(keep), trk = sel_trk(), b = PAGE_BTN[g].btn, knobs = 1, heads, i, j;
    lst.n = 0;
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
        int32_t ty = cap_y(y, LIST_RH - 1, &FONT_15) - 1;   /* (descenders clear the foot) */
        int on = i == lst.sel, k = lst.row[i].kind;
        uint16_t fg = on ? K_BG : K_TEXT;
        const char *v = lst.row[i].val;
        if (k == LK_HEAD) {                          /* a section's name: small, a rule after it */
            int32_t e = cv_text(10, cap_y(y, LIST_HH, &FONT_12) - 1, &FONT_12, lst.row[i].name, K_DIM);
            if (e + 6 < 226)
                cv_rect(e + 6, y + LIST_HH / 2, 226 - (e + 6), 1, K_FAINT);
            continue;
        }
        if (k == LK_NOTE) {
            cv_text(14, ty, &FONT_15, lst.row[i].name, K_DIM);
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
            ne = cv_text(14, ty, &FONT_15, nm, fg);
            room = 202 - (ne + 6);
            if (*v && room > 8) {                    /* (too long bold: regular, then 15 px, then cut) */
                const felucca_font_t *vf = text_w(&FONT_15B, v) <= room ? &FONT_15B : text_w(&FONT_15, v) <= room ? &FONT_15
                                         : text_w(&LFONT_S, v) <= room ? &LFONT_S : &LFONT_XS;
                w = text_w(vf, v);
                text_fit(202 - (w < room ? w : room), vf != &FONT_15B && vf != &FONT_15 ? cap_y(y, LIST_RH - 1, vf) - 1
                                                      : ty - (LARGE && vf == &FONT_15B),   /* (large: its descenders clear) */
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
static uint8_t main_open_foot;                       /* (draw_tutorial: the tape's card open at its foot) */
static int16_t main_card_h;                          /* (draw_tape: the card this tall, the walnut under it; 0 the band's) */
static int begin_main(uint32_t h)
{
    if (h == ui.sig[1])
        return 0;
    ui.sig[1] = h;
    ui.sig[5] = 0;                                   /* (the step record strip over it: drawn again) */
    if (SKEUO && theme == &PAPER_TH) {               /* teyp: the paper a card on the walnut, its corners round, a
                                                      * thin brown edge (every page's main band) */
        cv_begin(240, MAIN_H > 120 ? 120 : MAIN_H, THEMES[THEME_TEYP].bg);   /* (taller than the canvas: the
                                                      * top 120 here, the rest the page's own, draw_tape's strip) */
        int32_t ch = main_card_h && !main_open_foot ? main_card_h : MAIN_H;
        cv_round(1, 0, 238, ch + (main_open_foot ? 14 : 0), 7, PANEL_EDGE);   /* (the tutorial: its card goes on
                                                      * under it, no foot here) */
        cv_round(2, 1, 236, ch - 2 + (main_open_foot ? 14 : 0), 6, K_BG);
        cv_wood(K_BG);                               /* (the paper's faint wood, 2026-11-16) */
    } else
        cv_begin(240, MAIN_H > 120 ? 120 : MAIN_H, K_BG);
    return 1;
}

/* Arrange: eleven rows (the tracks), each its pattern and a playhead, mutes dimmed; the scene big at the right */
#define AR_MH 7                                      /* Arrange's track meters: pixels tall */
/* the Tape page: the six tracks as lanes over a window of bars (KNOB 4's zoom), the notes on them as short lines (a
 * note's pitch its height in the lane, its length its length), SPLIT's cuts as marks at their bar lines, the loop as
 * a lighter span, the playhead a line (red while recording); above, the bars' numbers; below, the clipboard and how
 * full the tape is */
#define TP_X0 (SKEUO ? 41 : 19)   /* (the pills' room in the tools too, 2026-12-13) */   /* (the pills half as large again, 2026-12-13) */                  /* (teyp: room for the Roman numbers before the cursor; their
                                                      * face a size up, the roll narrower, 2026-11-18) */
#define TP_W (233 - TP_X0)                           /* (a little paper right of it too, 2026-11-16) */
#define TP_LBL (SKEUO ? TP_X0 / 2 : 9)                      /* the numbers' middle */
#define TP_TOP 7                                     /* (paper over the bars' numbers, 2026-11-17; 5 lower for their
                                                      * numbers half as large again, 2026-12-13) */
#define TP_Y0 (14 + TP_TOP)
static int32_t tp_lh = 13, tp_lp = 15;              /* (2026-11-20: taller with no tools nor punch-in FX: the roll
                                                      * down to the hints, draw_tape) */
#define TP_LH tp_lh                                  /* a lane's height (six: 13 px apart by 2) */
#define TP_LP tp_lp
static int32_t tape_x(uint32_t t, uint32_t t0, uint32_t span)
{
    uint32_t d = t > t0 ? t - t0 : 0;
    if (d > span)
        d = span;
    return TP_X0 + (int32_t)(d * (uint32_t)TP_W / span);
}
/* a note's height in its lane: the lane's lowest note on screen at its grey's bottom, the highest at its top (a
 * note is 2 px: its top from y0 to y0 + TP_LH - 2); one pitch alone, the middle */
/* a note's row in its lane (2026-12-18, as the Sequencer's Melodic grid): the pitches the lane has share its height,
 * one alone fills it, two half each, a pixel between rows (the user 2026-12-18); tape_km: the pitches seen */
static uint32_t tape_km[TAPE_N][4];
static int km_n(const uint32_t *m) { return __builtin_popcount(m[0]) + __builtin_popcount(m[1]) + __builtin_popcount(m[2]) + __builtin_popcount(m[3]); }
static int32_t tape_row(int k, int key, int32_t *ph)   /* the row's top; *ph its height */
{
    const uint32_t *m = tape_km[k];
    const int32_t H = TP_LH - 2;
    int n = km_n(m), r = 0;
    for (int b = key + 1; b < 128; b++)              /* (higher pitches above) */
        r += (int)(m[b >> 5] >> (b & 31) & 1u);
    if (n < 1)
        n = 1;
    if (r >= n)
        r = n - 1;
    const int32_t R = H - (n - 1);                   /* (the rows' pixels: 1 px over the top one, under the bottom one
                                                      * and between each two, 2026-12-19) */
    if (R < n) {                                     /* (too many for a pixel between: 1 px rows, spread) */
        *ph = 1;
        return TP_Y0 + k * TP_LP + 1 + (n > 1 ? r * (H - 1) / (n - 1) : 0);
    }
    *ph = (r + 1) * R / n - r * R / n;
    return TP_Y0 + k * TP_LP + 1 + r * R / n + r;
}
static uint8_t tape_lo[TAPE_N] = {128, 128, 128, 128, 128}, tape_hi[TAPE_N], tape_range_reset;
/* the paper a lane has (2026-11-16): from its first note to its last note's end, whole between them (SPLIT's cuts
 * gaps in it, as ever); none where nothing is recorded. While recording, the tape recorded onto has its paper all
 * along (trimmed to its notes again when the take ends). In pixels, the window's part (sq: an end the window cuts,
 * square) */
#define TP_NSEG 12
static int32_t tseg_a[TAPE_N][TP_NSEG], tseg_b[TAPE_N][TP_NSEG];
static uint8_t tseg_sq[TAPE_N][TP_NSEG], tseg_n[TAPE_N];
static int tape_lane_span(const tape_t *T, int k, uint32_t *s, uint32_t *e)   /* its first note, its last's end (0:
                                                      * none) */
{
    *s = 0xFFFFFFFFu, *e = 0u;
    for (uint32_t i = 0; i < T->n; i++) {
        const tev_t *ev = &T->ev[i];
        if (tev_trk(ev) != k || tev_cc(ev))
            continue;
        if (tev_time(ev) < *s)
            *s = tev_time(ev);
        if (tev_end(ev) > *e)
            *e = tev_end(ev);
    }
    return *s < *e;
}
static void tape_seg(int k, uint32_t s, uint32_t e, uint32_t T0, uint32_t span)   /* a piece of paper, the window's
                                                      * part (one just after the last: the same piece) */
{
    int n = tseg_n[k];
    if (e <= T0 || s >= T0 + span || e <= s)
        return;
    int32_t a = tape_x(s < T0 ? T0 : s, T0, span), b = tape_x(e > T0 + span ? T0 + span : e, T0, span);
    uint8_t sq = (uint8_t)((s < T0) | (e > T0 + span) << 1);
    if (b - a < 3)
        b = a + 3;
    if (n && (a <= tseg_b[k][n - 1] || n == TP_NSEG)) {   /* (touching the last, or no room: the last grows) */
        tseg_b[k][n - 1] = b;
        tseg_sq[k][n - 1] = (uint8_t)((tseg_sq[k][n - 1] & 1) | (sq & 2));
        return;
    }
    tseg_a[k][n] = a, tseg_b[k][n] = b, tseg_sq[k][n] = sq;
    tseg_n[k] = (uint8_t)(n + 1);
}
/* the paper (2026-11-18, to the bar): each piece between cuts that has notes (one starting in it) has paper from its
 * left cut (the tape's start: the bar of its first note) to its right cut (the tape's end: the end of the bar its last
 * note ends in); a piece without notes (lifted, erased) none. Into ps / pe (ticks), merged where they touch; their
 * number */
static int tape_paper_list(const tape_t *T, int k, uint32_t *ps, uint32_t *pe, int max)
{
    int n = 0;
    for (int a = 0; a < TAPE_BARS;) {
        int c = tape_cut_after(T, k, a), b = c < 0 ? TAPE_BARS : c;
        uint32_t A = (uint32_t)a * TAPE_TPB, B = (uint32_t)b * TAPE_TPB, fs = 0xFFFFFFFFu, le = 0u;
        for (uint32_t i = tape_lower(T, A); i < T->n && tev_time(&T->ev[i]) < B; i++) {
            const tev_t *ev = &T->ev[i];
            uint32_t t, e;
            if (tev_trk(ev) != k || tev_cc(ev))
                continue;
            t = tev_time(ev), e = tev_end(ev);
            if (t < fs)
                fs = t;
            if (e > le)
                le = e;
        }
        if (fs < B) {
            uint32_t s0 = a > 0 ? A : fs / TAPE_TPB * TAPE_TPB, e0;
            for (int q = a; q < b && (uint32_t)q * TAPE_TPB < s0; q++)   /* (kept bars before the notes: paper too, a
                                                      * recording's bars without notes, 2026-12-13) */
                if (tape_keep_has(T, k, q)) {
                    const uint32_t k0 = (uint32_t)q * TAPE_TPB, k1 = k0 + TAPE_TPB;
                    if (n && k0 <= pe[n - 1])
                        pe[n - 1] = k1 > pe[n - 1] ? k1 : pe[n - 1];
                    else if (n < max)
                        ps[n] = k0, pe[n] = k1, n++;
                }
            if (b < TAPE_BARS)
                e0 = B;
            else {
                le = le > fs ? le : fs + 1u;
                e0 = (le + TAPE_TPB - 1u) / TAPE_TPB * TAPE_TPB;
                if (e0 > TAPE_END)
                    e0 = TAPE_END;
            }
            if (n && s0 <= pe[n - 1])
                pe[n - 1] = e0 > pe[n - 1] ? e0 : pe[n - 1];
            else if (n < max)
                ps[n] = s0, pe[n] = e0, n++;
            for (int q = (int)(s0 / TAPE_TPB); q < b; q++)   /* (and after them) */
                if (tape_keep_has(T, k, q)) {
                    const uint32_t k0 = (uint32_t)q * TAPE_TPB, k1 = k0 + TAPE_TPB;
                    if (n && k0 <= pe[n - 1])
                        pe[n - 1] = k1 > pe[n - 1] ? k1 : pe[n - 1];
                    else if (n < max)
                        ps[n] = k0, pe[n] = k1, n++;
                }
        } else                                       /* (no notes: its bars SPLIT kept, paper still, 2026-12-13) */
            for (int q = a; q < b; q++)
                if (tape_keep_has(T, k, q)) {
                    const uint32_t s0 = (uint32_t)q * TAPE_TPB, e0 = s0 + TAPE_TPB;
                    if (n && s0 <= pe[n - 1])
                        pe[n - 1] = e0 > pe[n - 1] ? e0 : pe[n - 1];
                    else if (n < max)
                        ps[n] = s0, pe[n] = e0, n++;
                }
        a = b;
    }
    return n;
}
/* SCENES (2026-12-14): between two bar lines where every tape with paper on both sides has a cut (bar 1 counts as one;
 * a tape not playing there does not count), with paper between them, that stretch is a scene. Found
 * again as the tape changes (scene_service); each gets a letter A..Z, the first found A, kept by its start bar (one
 * moved by a blank bar keeps its own: the lost and the new paired in order). Stored in tape 6's patch room after the
 * kept paper (tape.c TK_OFF: "KP", 32 bytes a tape): a letter's start bar, the letters used, the chain's 20 places
 * (letter + 1, 0 empty) */
#define SC_OFF 168
#define SC_BAR SC_OFF                                /* (26: a letter's start bar) */
#define SC_MASK (SC_OFF + 26)                        /* (4: the letters in use) */
#define SC_CHAIN (SC_OFF + 30)                       /* (20: the chain) */
#define SC_CHN 20
#define SC_MAXN 26
static uint8_t sc_n, sc_a[SC_MAXN], sc_b[SC_MAXN], sc_l[SC_MAXN];   /* the scenes, by bar: bars a .. b - 1, the letter */
static uint8_t *sc_room(void)
{
    tape_keep_set(&pats.tape, 0, 0, tape_keep_has(&pats.tape, 0, 0));   /* ("KP": made if not there) */
    return &pats.tape.patch[TAPE_N][0][0];
}
static uint32_t sc_mask_get(void)
{
    const uint8_t *R = sc_room();
    return (uint32_t)R[SC_MASK] | (uint32_t)R[SC_MASK + 1] << 8 | (uint32_t)R[SC_MASK + 2] << 16 | (uint32_t)R[SC_MASK + 3] << 24;
}
static void sc_mask_put(uint32_t m)
{
    uint8_t *R = sc_room();
    for (int i = 0; i < 4; i++)
        R[SC_MASK + i] = (uint8_t)(m >> (8 * i));
}
static int scene_at(int bar)                         /* the scene bar is in, -1 */
{
    for (int i = 0; i < sc_n; i++)
        if (bar >= sc_a[i] && bar < sc_b[i])
            return i;
    return -1;
}
static int scene_of_letter(int L)
{
    for (int i = 0; i < sc_n; i++)
        if (sc_l[i] == L)
            return i;
    return -1;
}
static void scene_scan(void)
{
    const tape_t *T = &pats.tape;
    static uint8_t pap[TAPE_N][TAPE_BARS / 8];
    uint8_t na[SC_MAXN], nb[SC_MAXN], nl[SC_MAXN], *R;
    uint32_t old, taken = 0;
    int used = 0, nn = 0, prev = 0;
    for (int k = 0; k < TAPE_N; k++) {               /* (each tape's paper, a bit a bar) */
        uint32_t ps[TP_NSEG], pe[TP_NSEG];
        int n = tape_paper_list(T, k, ps, pe, TP_NSEG);
        for (int q = 0; q < TAPE_BARS / 8; q++)
            pap[k][q] = 0;
        for (int g = 0; g < n; g++)
            for (uint32_t b = ps[g] / TAPE_TPB; b < (pe[g] + TAPE_TPB - 1u) / TAPE_TPB && b < TAPE_BARS; b++)
                pap[k][b >> 3] |= (uint8_t)(1u << (b & 7));
        if (n)
            used |= 1 << k;
    }
    /* (2026-12-14, the user: always NO SCENE HERE) a bar line is a scene's edge where every tape with paper on both its
     * sides has a cut there, and one tape at least has a cut or its paper starts or ends there; a tape without paper on
     * both sides does not stand in the way. Between two edges (bar 1 the first): a scene, paper on a tape there */
    for (int c = 1; used && c < TAPE_BARS && nn < SC_MAXN; c++) {
        int edge = 1, cut = 0, paper = 0, ends = 0;
        for (int k = 0; k < TAPE_N; k++) {
            const int l = pap[k][(c - 1) >> 3] >> ((c - 1) & 7) & 1, r = pap[k][c >> 3] >> (c & 7) & 1, h = tape_cut_has(T, k, c);
            cut |= h;
            ends |= l != r;                          /* (paper starting or ending there: an edge too) */
            if (l && r && !h)
                edge = 0;
        }
        if (!edge || !(cut || ends))
            continue;
        for (int k = 0; k < TAPE_N && !paper; k++)
            for (int q = prev; q < c && !paper; q++)
                paper = pap[k][q >> 3] >> (q & 7) & 1;
        if (paper)
            na[nn] = (uint8_t)prev, nb[nn] = (uint8_t)c, nl[nn] = 0xFF, nn++;
        prev = c;
    }
    R = sc_room();
    old = sc_mask_get();
    for (int i = 0; i < nn; i++)                     /* (a scene where one was: its letter) */
        for (int L = 0; L < SC_MAXN; L++)
            if ((old >> L & 1u) && !(taken >> L & 1u) && R[SC_BAR + L] == na[i]) {
                nl[i] = (uint8_t)L, taken |= 1u << L;
                break;
            }
    for (int i = 0; i < nn; i++) {                   /* (moved ones: the lost letters to the new scenes, in order) */
        int best = -1;
        if (nl[i] != 0xFF)
            continue;
        for (int L = 0; L < SC_MAXN; L++)
            if ((old >> L & 1u) && !(taken >> L & 1u) && (best < 0 || R[SC_BAR + L] < R[SC_BAR + best]))
                best = L;
        if (best < 0)
            break;
        nl[i] = (uint8_t)best, taken |= 1u << best;
    }
    for (int i = 0; i < nn; i++)                     /* (new: the first letter free) */
        if (nl[i] == 0xFF)
            for (int L = 0; L < SC_MAXN; L++)
                if (!(taken >> L & 1u)) {
                    nl[i] = (uint8_t)L, taken |= 1u << L;
                    break;
                }
    for (int i = 0; i < nn; i++)
        if (nl[i] != 0xFF && R[SC_BAR + nl[i]] != na[i])
            R[SC_BAR + nl[i]] = na[i];
    if (taken != old)
        sc_mask_put(taken);
    sc_n = (uint8_t)nn;
    for (int i = 0; i < nn; i++)
        sc_a[i] = na[i], sc_b[i] = nb[i], sc_l[i] = nl[i];
}
static void scene_service(void)                      /* (ui_frame, before the drawing: the scenes as the tape changes) */
{
    static uint32_t t0, sig0 = 1u;
    const tape_t *T = &pats.tape;
    uint32_t h = 2166136261u;
    if (plat_ms() - t0 < 250u && sig0 != 1u)
        return;
    t0 = plat_ms();
    h = hash_u(h, T->n);
    for (int k = 0; k < TAPE_N; k++)
        for (int q = 0; q < TAPE_CUTW; q++)
            h = hash_u(h, T->cut[k][q]);
    for (int q = 0; q < SC_OFF; q++)
        h = hash_u(h, (&T->patch[TAPE_N][0][0])[q] | (uint32_t)q << 8);
    for (uint32_t i = 0; i < T->n; i++)
        h = hash_u(h, T->ev[i].w ^ (uint32_t)T->ev[i].len << 8);
    if (h == sig0)
        return;
    sig0 = h;
    scene_scan();
}
static void tape_spans(const tape_t *T, uint32_t T0, uint32_t span, uint32_t pos)
{
    int rec = seq.rec && playing();
    (void)pos;
    for (int k = 0; k < TAPE_N; k++) {
        uint32_t ps[TP_NSEG], pe[TP_NSEG];
        int n;
        tseg_n[k] = 0;
        if (rec && k == tape_trk()) {                /* (recording onto it: its paper all along) */
            tape_seg(k, 0u, TAPE_END, T0, span);
            continue;
        }
        n = tape_paper_list(T, k, ps, pe, TP_NSEG);
        for (int j = 0; j < n; j++)
            tape_seg(k, ps[j], pe[j], T0, span);
    }
}
static int tape_on_paper(int k, int32_t x)        /* (x on the lane's paper) */
{
    for (int j = 0; j < tseg_n[k]; j++)
        if (x >= tseg_a[k][j] && x < tseg_b[k][j])
            return 1;
    return 0;
}
static void tape_paper(int32_t a, int32_t y, int32_t w, int sq, uint16_t c)   /* a piece of paper, round where it
                                                      * ends, square where the window or a span cuts it */
{
    if (w <= 0)
        return;
    if (!SKEUO) {
        cv_rect(a, y, w, TP_LH, c);
        return;
    }
    cv_round(a, y, w, TP_LH, 3, c);
    if ((sq & 1) && w > 4)
        cv_rect(a, y, 4, TP_LH, c);
    if ((sq & 2) && w > 4)
        cv_rect(a + w - 4, y, 4, TP_LH, c);
}
/* the tools' card below the tape (2026-11-16: no knobs' row): its rows past the canvas' 120 in a canvas of their own,
 * the card's foot; at its left QUANT (KNOB 1): notes on a grid, pulled onto its lines as far as it quantises */
/* the knobs that do something on this page, a bit each (the hints colour those, grey the rest) */
static uint32_t knob_live(void)
{
    int trk = sel_trk();
    if (ask_gauge_on())                              /* (the gauge: KNOB 1 alone) */
        return 1u;
    switch (ui.page) {
    case P_QUANT: return 3u;                         /* (Quant: KNOB 1, 2026-12-13) */
    case P_CLICK: return 3u;                         /* (Metronome: KNOB 1 when it clicks, 2 its sound, 2026-12-13) */
    case P_METRO: return 15u;                        /* (Tempo: KNOB 1 the meter, 2 the BPM, 3 the click, 4 its sound,
                                                      * 2026-11-18) */
    case P_TUNE: case P_MASTER: return 7u;           /* (Tuning: on, note, cents; EQ) */
    case P_TEMPO: return 3u;                         /* (Pitch Bend: depth, speed) */
    case P_SAVE: return ui.ask ? 1u : 3u;            /* (Projects: the song, load / erase; asked: the needle) */
    case P_GFX: return 7u;                           /* (KNOB 1 on/off, 2 the noise, 3 how much, 2026-12-14) */
    case P_FLOW: return 0u;
    case P_ARRANGE: return (seq_tools() || pfx_mode() ? 1u : 0u) | (tape_k_quant() >= 0 ? 1u << tape_k_quant() : 0u) |
                           (pats.tape.loop_on ? 3u << tape_k_in() : 0u);   /* (the tools: QUANT; IN, OUT
                                                      * with the loop on) */
    case P_MIX: return is_fx(trk) ? 3u : is_aux(trk) ? 1u : 7u;   /* (the tape, level, pan: 2026-12-15) */
    case P_SENDS: return is_aux(inst_trk()) ? 0u : is_drum(inst_trk()) ? 7u : 6u;
    case P_FILTER:
        if (filter_card(ui.page))
            return 3u;
        if (kit_filter_card(ui.page))
            return 7u;                                /* (the low cut, the high cut, the drive) */
        /* fall through */
    case P_FX1: case P_FX2:
        if (fx_delay_page(ui.page))
            return fx_page_type(ui.page) == FXT_DELAY ? 7u : fx_page_type(ui.page) == FXT_REVERB ? 7u : 15u;   /* (a
                                                      * reverb: no tone, 2026-12-14) */   /* (a delay: the effect, TIME, REPEATS; a lofi: the
                                                      * effect, RATE, BITS, SMOOTH) */
        /* fall through */   /* (a kit: KNOB 1 its key) */
    default: {
        knob_t k[4], k2[4];
        uint32_t m = 0;
        if (TWO_ROWS) {
            two_rows_knobs(k2, k);
            if (ACT_ROW == 0)
                for (int i = 0; i < 4; i++)
                    k[i] = k2[i];
        } else
            page_knobs(k);
        for (int i = 0; i < 4; i++)              /* (the sampler: a knob that does nothing yet not lit, 2026-11-20) */
            m |= (uint32_t)(k[i].name != 0 && !k[i].off) << i;   /* (a knob off: grey in the foot, 2026-12-13) */
        return m;
    }
    }
}
/* the tools' keys (or the punch-in FX') in the tape's card (2026-11-16: up from the hints, which are back): the black
 * keys a row of chips (the punch-in FX: T1-T6 the mutes, each its tape's number), the white keys pills with the
 * tools' pictures; dark on the paper, framed, so they read on it */
static const felucca_font_t *fit_face(const char *t, int32_t w);
static int tape_can_undo(void);                      /* (ui.c: something to undo, to redo on the tape) */
static int tape_can_redo(void);
static void tool_keys_at(int32_t y0, int32_t H)
{
    const uint16_t KW = RGB(252, 249, 242), KF = RGB(112, 86, 62), KI = RGB(58, 42, 30), KB = RGB(70, 52, 38);
    const int32_t by = y0, bh = 8, wy = y0 + 10, wh = 32;   /* (the white keys as long as they were in the foot;
                                                      * the black a little flatter: room under them, 2026-11-16) */
    (void)H;
    for (int i = 0; i < 11; i++) {                   /* the white keys: pills, each tool's picture in it */
        int32_t x = 5 + i * 231 / 11, kw = 5 + (i + 1) * 231 / 11 - x - 2;   /* (off the card's edges) */
        int held = pfx_mode() && (ui.pfx_keys >> PF_KEY[i] & 1u), loop = !pfx_mode() && key_tool(i) == 7 && pats.tape.loop_on;
        cv_frame(x, wy, kw, wh, kw / 2 - 2, KF, held ? RGB(236, 204, 128) : loop ? RGB(206, 196, 176) : KW);   /* (LOOP
                                                      * on: the whole key shaded, 2026-11-25; neutral, not pink,
                                                      * 2026-11-27) */
        if (pfx_mode()) {
            pfx_icon(PF_KEY[i], (float)x + (float)kw * 0.5f, (float)wy + (float)wh * 0.5f, KI);
            continue;
        }
        if (key_tool(i) >= 2 || (!(proj.rsv[3] & HARDCORE) && tape_can_undo()))   /* (HARDCORE, or nothing to undo:
                                                      * the key blank, 2026-11-25) */
            tool_icon(key_tool(i), (float)x + (float)kw * 0.5f, (float)wy + (float)wh * 0.5f + (key_tool(i) == 7 ? 2.0f : 0.0f), KI);
        if (key_tool(i) == 7)                        /* LOOP: a light in its key, lit while the loop is on */
            cv_dotf((float)x + (float)kw * 0.5f, (float)wy + 4.0f, 2.2f, pats.tape.loop_on ? KI : RGB(200, 190, 172));
        (void)loop;
    }
    for (int i = 0; i < 8; i++) {                    /* the black keys between them, as the FM-1 has them */
        int32_t wl = 0, x;
        int m = i < TAPE_N && (seq.mute >> i & 1u);
        while (wl < 11 && WHITE_K[wl] < BLACK_K[i])
            wl++;
        x = 5 + wl * 231 / 11 - 1;
        if (i >= TAPE_N || !pfx_mode()) {
            cv_frame(x - 7, by, 14, bh, 4, KF, KB);
            continue;
        }
        tape_pill(x - 9, by - 4, 18, bh + 5, &FONT_12, TRK_LABEL(i), m ? RGB(150, 140, 126) : PILL_DARK,
                  m ? RGB(90, 82, 72) : KW);         /* (the keys' pitch: 18 wide; pump by's corners) */
    }
}
#define TOOLS_BG (SKEUO ? RGB(214, 200, 174) : c565_mix(K_BG, RGB(0, 0, 0), 24))   /* (the tools' part: warm, darker paper,
                                                      * no green, 2026-11-16) */
static void speech_bubble(float rx, float my);
/* the tools' part's pattern (2026-11-18, card coordinates): the tape's tools film's perforated edges down both sides
 * (above the keys: holes in the paper), the punch-in FX waves */
static void tools_pattern(float ly)
{
    const int32_t y0 = (int32_t)ly + 2, y1 = MAIN_H - 2;
    const int pf = pfx_mode();
    if (!SKEUO || !pf)                               /* (no film's edges on the tools any more, 2026-12-02) */
        return;
    for (int32_t x = 3; x < 237; x++) {              /* (a column at a time: the waves' heights once each, 2026-11-18) */
        int32_t u = x - 3;
        float wy[3];
        static uint8_t wq[3][234], wq_ok;            /* (the waves' heights, x4: made once, 2026-11-18) */
        if (pf && !wq_ok) {
            for (int k = 0; k < 3; k++)
                for (int j = 0; j < 234; j++)
                    wq[k][j] = (uint8_t)((10.0f + (float)k * 18.0f +
                                          5.0f * fm_sin_turns((float)j * (0.010f + 0.006f * (float)k) + 0.2f * (float)k)) * 4.0f + 0.5f);
            wq_ok = 1;
        }
        if (pf)
            for (int k = 0; k < 3; k++)
                wy[k] = (float)wq[k][u] * 0.25f;
        for (int32_t y = y0; y < y1; y++) {
            uint16_t c = 0;
            uint32_t a = 0;
            int32_t v = y - y0;
            if (y > MAIN_H - 8 && (x < 9 || x > 230))
                continue;                            /* (the card's round corners) */
            if (!pf) {                               /* film's edges: sprocket holes punched in the paper, a fine line
                                                      * inside them */
                if (y < MAIN_H - 47) {
                    float hx = u < 120 ? (float)u - 4.5f : (float)u - 228.5f, hy = (float)((v + 900) % 9) - 4.0f;
                    if (hx > -3.0f && hx < 3.0f && hy > -2.5f && hy < 2.5f)
                        c = RGB(70, 52, 38), a = 256;
                    else if (u == 11 || u == 222)
                        c = RGB(190, 176, 156), a = 160;
                }
            } else
                for (int k = 0; k < 3 && !a; k++) {  /* waves */
                    float dd = (float)v - wy[k];
                    dd = dd < 0.0f ? -dd : dd;
                    if (dd < 1.2f)
                        c = RGB(176, 152, 122), a = (uint32_t)((1.2f - dd) / 1.2f * 200.0f);
                }
            if (a)
                cv_blend(x, y, c, a);
        }
    }
}
#define TOOLS_LEND (TP_Y0 + (TAPE_N - 1) * TP_LP + TP_LH)
static void tape_oval(float x, float y, float w, float h, uint16_t c)   /* an oval's line, 1.3 px, smooth */
{
    const float cx = x + w * 0.5f, cy = y + h * 0.5f, rx = w * 0.5f, ry = h * 0.5f;
    for (int q = 0; q < 40; q++) {
        float a0 = (float)q / 40.0f, a1 = (float)(q + 1) / 40.0f;
        cv_linef(cx + rx * fm_sin_turns(a0 + 0.25f), cy + ry * fm_sin_turns(a0), cx + rx * fm_sin_turns(a1 + 0.25f),
                 cy + ry * fm_sin_turns(a1), c, 1.3f);
    }
}
static float tools_kx;                               /* (the tools' switch: 0 the tools, 1 the punch-in FX, sliding) */
static void tools_head(void)
{
    const float ly = (float)TOOLS_LEND + 3.0f, r = 3.0f, xl = 2.0f, xr = 238.0f;   /* (2 px up, 2026-11-20: room
                                                      * under it for the switch) */   /* (under the roll's bed: its
                                                      * corner whole, 2026-11-16) */
    const char *mode = seq_tools() ? "Tape Tools" : pfx_mode() ? "Punch-in FX" : 0;
    for (int32_t x = 2; x < 238; x++) {              /* the darker paper: each column from its top down */
        float fx = (float)x + 0.5f, yb = ly;
        if (fx < xl + r)
            yb = ly - r + f_sqrt1(r * r - (fx - xl - r) * (fx - xl - r) > 0.0f ? r * r - (fx - xl - r) * (fx - xl - r) : 0.0f);
        else if (fx > xr - r)
            yb = ly - r + f_sqrt1(r * r - (fx - xr + r) * (fx - xr + r) > 0.0f ? r * r - (fx - xr + r) * (fx - xr + r) : 0.0f);
        {                                            /* down to the card's foot, its corners as round as the card's
                                                      * (each pixel there as much as the corner covers it, 2026-11-17) */
            const float R = 6.0f, cyb = (float)(MAIN_H - 1) - R;
            float ccx = fx < 2.0f + R ? 2.0f + R : fx > 238.0f - R ? 238.0f - R : -1.0f;
            int32_t y0 = (int32_t)(yb + 0.5f), yc = ccx < 0.0f ? MAIN_H - 1 : (int32_t)cyb;
            cv_rect(x, y0, 1, yc - y0, TOOLS_BG);
            if (ccx >= 0.0f)
                for (int32_t y = yc; y < MAIN_H - 1; y++) {
                    float dx = fx - ccx, dy = (float)y + 0.5f - cyb, d = fm_sqrtf(dx * dx + dy * dy), cov = R - d + 0.5f;
                    if (dy < 0.0f)
                        cov = 1.0f;
                    if (cov > 0.0f)
                        cv_blend(x, y, TOOLS_BG, cov >= 1.0f ? 256u : (uint32_t)(cov * 256.0f));
                }
        }
    }
    if (SKEUO)
        cv_wood(TOOLS_BG);
    tools_pattern(ly);
    cv_linef(xl + r, ly, xr - r, ly, K_DIM, 1.3f);   /* its line, the curls up into the edges */
    for (int q = 0; q < 8; q++) {
        float a0 = (float)q / 32.0f, a1 = (float)(q + 1) / 32.0f;
        cv_linef(xl + r - r * fm_sin_turns(a0), ly - r + r * fm_sin_turns(a0 + 0.25f),
                 xl + r - r * fm_sin_turns(a1), ly - r + r * fm_sin_turns(a1 + 0.25f), K_DIM, 1.3f);
        cv_linef(xr - r + r * fm_sin_turns(a0), ly - r + r * fm_sin_turns(a0 + 0.25f),
                 xr - r + r * fm_sin_turns(a1), ly - r + r * fm_sin_turns(a1 + 0.25f), K_DIM, 1.3f);
    }
    ga_seam = 1;                                     /* (the names cross the canvases' seam: whole on the glass) */
    if (mode) {                                      /* KNOB 1's switch (2026-11-20, the sampler's look): the tape's
                                                      * tools left, the punch-in FX right, the knob sliding between;
                                                      * under the head's line, clear of the roll */
        const uint16_t C = KNOB_C[0];
        const int32_t w = 162, x0 = 8, y0 = TOOLS_LEND + 6, h = 18, hw = w / 2;   /* (its words two faces larger, 15
                                                      * bold: wider, taller, 2026-12-02) */   /* (the words inside the knob; a
                                                      * little left, clear of how full the tape is: 2026-11-20) */   /* (in the middle,
                                                      * 2026-11-20) */   /* (clear of the roll: 2026-11-20) */
        const int32_t kw = hw + 4 - (int32_t)(8.0f * tools_kx + 0.5f);   /* (the knob longer under TAPE TOOLS, its S clear
                                                      * of the end; shorter under PUNCH-IN, clear of that S: 2026-12-02) */
        const float kl = (float)x0 + 1.0f + tools_kx * (float)(w - 2 - kw), r = (float)(h - 2) * 0.5f;
        cv_round(x0, y0, w, h, h / 2, C);
        cv_round(x0 + 1, y0 + 1, w - 2, h - 2, h / 2 - 1, TOOLS_BG);
        cv_rect((int32_t)(kl + r), y0 + 1, kw - (int32_t)(2.0f * r), h - 2, C);   /* (the knob: a bar, round ends;
                                                      * the words stay over it while it slides) */
        cv_dotf(kl + r, (float)y0 + 1.0f + r, r, C);
        cv_dotf(kl + (float)kw - r, (float)y0 + 1.0f + r, r, C);
        text_c(x0 + 1 + (hw + 4) / 2, cap_y(y0, h, &FONT_15B), &FONT_15B, "TAPE TOOLS", tools_kx < 0.5f ? K_BG : C);
        text_c(x0 + w - 1 - (hw - 4) / 2, cap_y(y0, h, &FONT_15B), &FONT_15B, "PUNCH-IN", tools_kx >= 0.5f ? K_BG : C);
    }
    if (seq_tools()) {                               /* right of the switch: ONE <-> ALL (2026-12-13, where QUANT was),
                                                      * a slide: the side on in its knob's colour, the other faint */
        const uint16_t qc = KNOB_C[tape_k_quant() >= 0 ? tape_k_quant() : 1];
        const int32_t w = 64, h = 18, x0 = 171, y0 = TOOLS_LEND + 6, hw = w / 2;   /* (clear of the switch, 170) */
        const int al = tools_all != 0;
        const uint16_t faint = c565_mix(TOOLS_BG, qc, 80);
        cv_round(x0, y0, w, h, h / 2, faint);
        cv_round(x0 + 1, y0 + 1, w - 2, h - 2, h / 2 - 1, TOOLS_BG);
        {                                            /* (the knob on the side that is on, its word wholly on it,
                                                      * 2026-12-13) */
            const int32_t wo = text_w(&FONT_15B, "ONE") + 6;
            const int32_t ko = wo > hw - 1 ? wo : hw - 1, ka = w - 2 - ko;   /* (each half its word's) */
            cv_round(al ? x0 + w - 1 - ka : x0 + 1, y0 + 1, al ? ka : ko, h - 2, h / 2 - 1, qc);
            text_c(x0 + 1 + ko / 2, cap_y(y0, h, &FONT_15B), &FONT_15B, "ONE", al ? faint : K_BG);
            text_c(x0 + w - 1 - ka / 2, cap_y(y0, h, &FONT_15B), &FONT_15B, "ALL", al ? K_BG : faint);
        }
    }
    ga_seam = 0;
}
static void tape_strip(void)
{
    int32_t h = ENC_Y - MAIN_Y - 120;                /* (the card's rest, the walnut under it to the hints) */
    int q = tape_quant(tape_trk());                  /* (QUANT: tools_head draws it, 2026-11-27) */
    {                                                /* drawn again only when it shows something else (the punch-in
                                                      * waves, the keys: not every frame, 2026-11-18); or after a
                                                      * frame it was not drawn in (another page may have been there) */
        static uint32_t sig, fr;
        const tape_t *T = &pats.tape;
        uint32_t g = hash_u(hash_u(2166136261u, 0x5791u), (uint32_t)q | (uint32_t)tape_trk() << 8 |
                                                (uint32_t)seq_tools() << 12 | (uint32_t)pfx_mode() << 13 |
                                                (uint32_t)SKEUO << 14 | (uint32_t)T->loop_on << 15 | (uint32_t)MAIN_H << 16);
        g = hash_u(g, (uint32_t)ui.pfx_keys | (uint32_t)seq.mute << 16 | (uint32_t)tools_all << 24);
        {                                            /* (the switch's knob, sliding to its place) */
            tools_kx = pfx_mode() ? 1.0f : 0.0f;    /* (at once, no sliding: the user 2026-12-13) */
            g = hash_u(g, (uint32_t)(tools_kx * 64.0f));
        }
        g = hash_u(g, (uint32_t)T->n * 100u / TAPE_NEV | (uint32_t)T->memo << 8 | (uint32_t)(theme == &PAPER_TH) << 31);
        if (g == sig && ui.frame - fr <= 1u) {
            fr = ui.frame;
            return;
        }
        sig = g, fr = ui.frame;
    }
    cv_begin(240, (uint32_t)h, SKEUO ? THEMES[THEME_TEYP].bg : K_BG);
    cv_oy = -120;
    cv_y0 = 0;
    cv_y1 = h;
    if (SKEUO && theme == &PAPER_TH) {
        cv_round(1, 0, 238, MAIN_H, 7, PANEL_EDGE);
        cv_round(2, 1, 236, MAIN_H - 2, 6, K_BG);
    } else
        cv_rect(0, 0, 240, MAIN_H, K_BG);
    tools_head();                                    /* (the tools' paper, its line, its names: their rows here) */
    tool_keys_at(MAIN_H - 45, 42);                   /* (paper under the keys, walnut under the card) */                   /* (the keys under it: 46 px, as in the foot) */
    cv_oy = 0;
    cv_blit(0, (uint32_t)(MAIN_Y + 120));
}
static int16_t tape_focus = -1;                     /* (ui.c tape_knob: the loop end turned now, its bar; till then) */
static uint32_t tape_focus_until;
/* the head as the roll shows it, playing (2026-11-20): the time the player hears comes a sound block at a time, the
 * frames not evenly between: the roll jerked. Here it runs on at the tempo, frame by frame, and is pulled gently to the
 * player's time (a jump, the loop coming round: there at once) */
static uint32_t tape_smooth(uint32_t real)
{
    static float sm;
    static uint32_t last_ms;
    static uint8_t on;
    uint32_t now = plat_ms();
    float dt = (float)(now - last_ms), pred, err;
    last_ms = now;
    if (!playing() || seq.count_in) {               /* (counting in: the head waits where the take begins; run on
                                                      * by the tempo, it was pulled back each beat, 2026-12-18) */
        on = 0;
        return real;
    }
    pred = sm + dt * (float)(proj.tempo_x10 ? proj.tempo_x10 : 1200u) * (4.0f * (float)TAPE_TPS / 600000.0f);
    err = (float)real - pred;
    if (!on || dt > 250.0f || err > 2.0f * (float)TAPE_TPS || err < -2.0f * (float)TAPE_TPS) {
        sm = (float)real;                            /* (started, a jump, the loop round, a frame long late) */
        on = 1;
        return real;
    }
    pred += err * 0.12f;
    if (pred > sm)                                   /* (never back: a frame early is waited out) */
        sm = pred;
    return (uint32_t)sm;
}
static void draw_tape(void)
{
    const int tall = MAIN_H > 120 && !seq_tools() && !pfx_mode();   /* (the roll down to the hints, 2026-11-20) */
    tp_lp = tall ? (MAIN_H - (14 + TP_TOP) - 6) / TAPE_N : 17;   /* (the tools' five lanes: where six were, 2026-12-13) */
    tp_lh = tp_lp - 2;
    const tape_t *T = &pats.tape;
    uint32_t Z = TAPE_ZOOM[tape_zoom % NTZOOM], pos = tape_smooth(tape_now()), pb = pos / TAPE_TPB, start, T0, span, i,
             h;
    if (tape_goto >= 0 && !tape_goto_wait && playing())   /* (the jump asked, not taken yet: the head shown there
                                                      * already, not a frame back where it was, 2026-11-18) */
        pos = (uint32_t)tape_goto * TAPE_TPB;
    int sel = tape_trk(), rec = seq.rec && playing();
    int32_t px, lend = TP_Y0 + (TAPE_N - 1) * TP_LP + TP_LH;
    int lo[TAPE_N], hi[TAPE_N];
    uint32_t first;
    char t[24];
    span = Z == 2u ? TAPE_TPB * 12u / 5u : Z * TAPE_TPB;   /* (the closest: the two bars and a fifth of the bars beside
                                                      * them each side, 2026-12-18) */
    {                                                /* playing or moved by SELECT: the head walks to the middle,
                                                      * then the tape moves under it (a pixel at a time) */
        uint32_t px_t = span / TP_W, half = span / 2u;
        T0 = pos > half ? (pos - half) / px_t * px_t : 0u;
        if (T0 + span > TAPE_END)
            T0 = TAPE_END - span;
        (void)pb;
    }
    if ((tape_focus >= 0 && plat_ms() < tape_focus_until) || tape_goto >= 0) {   /* a loop end
                                                      * turned (KNOB 2, 3), the bar a jump goes to being picked
                                                      * (2026-11-18): the window follows it where it leaves the sight */
        uint32_t f = (uint32_t)(tape_focus >= 0 && plat_ms() < tape_focus_until ? tape_focus : tape_goto) * TAPE_TPB,
                 px_t = span / TP_W;
        T0 = f > span / 2u ? (f - span / 2u) / px_t * px_t : 0u;   /* (in the middle, as the playhead: a loop end
                                                      * turned, the jump's mark, 2026-11-25) */
        if (T0 + span > TAPE_END)
            T0 = TAPE_END - span;
    }
    start = T0 / TAPE_TPB;                           /* (the first bar line at or before the window) */
    px = tape_x(pos, T0, span);
    h = hash_u(hash_u(2166136261u, 0x7A9Eu), (uint32_t)px | (uint32_t)sel << 8 | (uint32_t)rec << 11 |
                                               (uint32_t)playing() << 12 | (uint32_t)seq.mute << 13);
    h = hash_u(h, T0 ^ (uint32_t)Z << 24 ^ (uint32_t)T->loop_on << 31);
    for (int k = 0; k < TAPE_N; k++)               /* (the cuts: the paper's pieces) */
        for (int w = 0; w < TAPE_CUTW; w++)
            h = hash_u(h, T->cut[k][w]);
    h = hash_u(h, (uint32_t)seq_tools() | (uint32_t)pfx_mode() << 1 | (uint32_t)(tools_kx * 64.0f) << 4 | 0x70000000u |
                  (uint32_t)(proj.rsv[3] & HARDCORE) << 16 | (uint32_t)tape_can_undo() << 24 | (uint32_t)tape_can_redo() << 25);   /* (the
                                                      * switch, sliding) */
    if (seq.tp)                                      /* the keys held into a take: drawn as they grow */
        for (int o = 0; o < TP_OPEN; o++)
            if (seq.tp->open[o].used)
                h = hash_u(h, seq.tp->open[o].at ^ (uint32_t)seq.tp->open[o].key << 24 ^ (uint32_t)o << 20);
    h = hash_u(h, (uint32_t)T->loop_in | (uint32_t)T->loop_out << 16);
    h = hash_u(h, (uint32_t)T->n | (uint32_t)tape_clip.bars << 16);
    for (int q = 0; q < sc_n; q++)                   /* (the scenes' letters, 2026-12-14) */
        h = hash_u(h, (uint32_t)sc_a[q] | (uint32_t)sc_b[q] << 8 | (uint32_t)sc_l[q] << 16);
    h = hash_u(h, 0x5CE0u + sc_n);
    const float scp = sc_pulse();                    /* (CHAIN's new letter pulsing, as the heart, 2026-12-14) */
    h = hash_u(h, (uint32_t)(scp * 64.0f) | (uint32_t)(sc_pulse_bar + 1) << 8);
    h = hash_u(h, (uint32_t)(tape_goto + 1) | (uint32_t)T->memo << 16 | (uint32_t)ui.seq_lat << 28 |
                  (uint32_t)tape_clip.all << 29);
    h = hash_u(h, (uint32_t)ui.solo | (uint32_t)ui.solo_lat << 16 | (uint32_t)tape_quant(sel) << 17 | (uint32_t)tools_all << 20 |
                  (uint32_t)MAIN_H << 24);
    h = hash_u(h, (uint32_t)ui.pfx_keys | (uint32_t)pfx_mode() << 16 | 0x6B000000u);   /* (the keys in the card) */
    for (int k = 0; k < TAPE_N; k++)
        for (int w = 0; w < TAPE_CUTW; w++)
            h = hash_u(h, T->cut[k][w]);
    for (i = tape_lower(T, T0); i < T->n && tev_time(&T->ev[i]) < T0 + span; i++)
        h = hash_u(hash_u(h, T->ev[i].w), (uint32_t)T->ev[i].len | (uint32_t)T->ev[i].key << 16);
    /* each lane spans its own lowest to highest note on the whole tape, and while recording the keys held into the
     * take too: it scales as a take goes on (a high note after low ones: the lane fits it at once); played without
     * recording the tape does not change, so nothing moves */
    for (int k = 0; k < TAPE_N; k++) {
        lo[k] = 128, hi[k] = 0;
        tape_km[k][0] = tape_km[k][1] = tape_km[k][2] = tape_km[k][3] = 0;   /* (the pitches on the tape now: the
                                                      * rows follow them, 2026-12-18) */
    }
    for (i = 0; i < T->n; i++) {
        const tev_t *e = &T->ev[i];
        int k = tev_trk(e);
        if (k >= TAPE_N || tev_cc(e))
            continue;
        lo[k] = e->key < lo[k] ? e->key : lo[k];
        hi[k] = e->key > hi[k] ? e->key : hi[k];
        tape_km[k][e->key >> 5 & 3] |= 1u << (e->key & 31);
    }
    if (seq.tp && seq.tp->moving)
        for (int o = 0; o < TP_OPEN; o++)
            if (seq.tp->open[o].used && seq.tp->open[o].trk < TAPE_N) {
                int k = seq.tp->open[o].trk, key = seq.tp->open[o].key;
                lo[k] = key < lo[k] ? key : lo[k];
                hi[k] = key > hi[k] ? key : hi[k];
                tape_km[k][key >> 5 & 3] |= 1u << (key & 31);
            }
    if (tape_range_reset) {                          /* (a song loaded or new: its own ranges) */
        tape_range_reset = 0;
        for (int k = 0; k < TAPE_N; k++)
            tape_lo[k] = 128, tape_hi[k] = 0;
    }
    for (int k = 0; k < TAPE_N; k++) {             /* a lane's range only widens while the song is open: notes lifted
                                                      * away (or undone) leave the rest where they were */
        lo[k] = tape_lo[k] < lo[k] ? tape_lo[k] : lo[k];
        hi[k] = tape_hi[k] > hi[k] ? tape_hi[k] : hi[k];
        tape_lo[k] = (uint8_t)lo[k];
        tape_hi[k] = (uint8_t)hi[k];
    }
    for (int k = 0; k < TAPE_N; k++)
        h = hash_u(h, (uint32_t)lo[k] | (uint32_t)hi[k] << 8 | (uint32_t)tape_quant(k) << 16 | (uint32_t)km_n(tape_km[k]) << 24);
    h = hash_u(h, (uint32_t)seq_tools() | 0x7A000000u | (uint32_t)tall << 8 | (uint32_t)MAIN_H << 12);
    main_card_h = (int16_t)(MAIN_H > 120 ? 0 : TOOLS_LEND + 6);   /* (no tools: the card ends under the roll, as it
                                                      * does with them, 2026-11-16) */
    if (tall ? !big_begin(h) : !begin_main(h)) {
        main_card_h = 0;
        return;
    }
    main_card_h = 0;
    for (int pass = 0; pass < (tall ? 2 : 1); pass++) {   /* (tall: the big card's two halves) */
    if (tall)
        big_pass_begin(pass);
    /* the lanes, the loop over them (teyp: six paper tapes on a dark bed, a little apart) */
    tape_spans(T, T0, span, pos);
    if (SKEUO)
        cv_round(TP_X0 - 1, TP_Y0 - 2, TP_W + 2, TAPE_N * TP_LP + 2, 3, TAPE_BED);
    for (int k = 0; k < TAPE_N; k++) {
        int32_t y0 = TP_Y0 + k * TP_LP, ly = y0 + (TP_LH - 13) / 2;   /* (ly: its number's row, in the lane's middle) */
        const felucca_font_t *lf = TP_LP > 17 ? &FONT_23 : &FONT_18;   /* (between the two: 23, 2026-12-13) */   /* (half as large again, 2026-12-13) */   /* (20 in the tall roll; the tools' lanes: 15) */
        const int32_t lph = TP_LP > 17 ? 22 : 17, lpo = TP_LP > 17 ? (22 - 13) / 2 : 2;   /* (half as large again:
                                                      * 28 in the tall roll, the tools' lane its height, 2026-12-13) */   /* (its pill: a lane of 15, the
                                                      * tools': as before, clear of the next, 2026-11-27) */
        int muted = seq.mute >> k & 1u;
        static const char *const ROMAN[6] = {"I", "II", "III", "IV", "V", "VI"};
        if (SKEUO)
            ;                                        /* (the paper: where it is recorded, tape_spans) */
        const int hi = k == sel || (seq_tools() && tools_all);   /* (ALL: every tape lit, 2026-12-13) */
        if (hi)                                      /* the tape picked: its row a shade lighter, as a spreadsheet's
                                                      * row (its bed, its paper; 2026-11-16); soft green, not white
                                                      * (2026-12-13) */
            cv_rect(TP_X0, y0 - 1, TP_W, TP_LH + 2, SKEUO ? c565_mix(TAPE_BED, TAPE_HI, 30)
                                                          : c565_mix(K_BG, TAPE_HI, 20));
        if (SKEUO)                                   /* (its paper the faint wood too) */
            cv_wood(hi ? c565_mix(PAPER, TAPE_HI, 120) : PAPER_OFF);
        for (int j = 0; j < tseg_n[k]; j++)   /* (the others' paper a little darker, 2026-11-26) */
            tape_paper(tseg_a[k][j], y0, tseg_b[k][j] - tseg_a[k][j], tseg_sq[k][j],
                       hi ? c565_mix(SKEUO ? PAPER : K_PANEL, TAPE_HI, 120) : SKEUO ? PAPER_OFF : K_PANEL);
        if (SKEUO)                                   /* (teyp: the voices' Roman numbers) */
            s_cat(t, ROMAN[k]);
        else
            num_s((uint32_t)k + 1u, t);
        float scx = (float)TP_LBL, slw = (float)text_w(lf, t);   /* (the number's middle, its width: the mute's
                                                      * stroke across it) */
        if (k == sel) {                              /* the tape picked: its number on a pill of its ink (the footer's),
                                                      * its own colour recording too; the letters slanted alone; soloed:
                                                      * its number still (2026-11-16: no "s") */
            const char *lt = t;
            int32_t tw = text_w(lf, lt), pw = tpill_w(lf, lph), x;   /* (pump by's pill, every tape's as wide) */
            x = TP_LBL - pw / 2;
            const int32_t xl = SKEUO ? 4 : 1, xr = TP_X0 - 1;   /* (teyp: inside the paper, 2026-11-16) */
            if (pw > xr - xl)
                pw = xr - xl;
            x = x < xl ? xl : x + pw > xr ? xr - pw : x;
            cv_round(x, ly - lpo, pw, lph, lph * 10 / 32, PILL_DARK);   /* (a px
                                                      * taller each way: the larger number in it, 2026-11-18) */
            if (SKEUO)                               /* (where the others stand: picked, it stays put, 2026-12-13) */
                text_slant(TP_LBL - tw / 2 - PILL_LEAN(lf), cap_y(ly - lpo, lph, lf), lf, lt, PAPER);
            else
                text_c(TP_LBL, cap_y(ly - lpo, lph, lf), lf, lt, K_BG);
            scx = (float)x + (float)pw * 0.5f + (SKEUO ? 0.5f : 0.0f);
        } else {
            if (SKEUO)                               /* (teyp: the numbers slanted, the letters alone) */
                text_slant(TP_LBL - (int32_t)slw / 2 - PILL_LEAN(lf), cap_y(ly - lpo, lph, lf), lf, t,
                           muted ? K_FAINT : K_DIM);
            else
                text_c(TP_LBL, cap_y(ly - lpo, lph, lf), lf, t, muted ? K_FAINT : K_DIM);
            scx = (float)TP_LBL + (SKEUO ? 1.5f : 0.0f);   /* (the slant moves the letters right by about 1.5) */
        }
        if (muted && !(ui.solo >> k & 1u)) {         /* (muted: its number struck through, bottom left to top right,
                                                      * on its middle) */
            float hw = slw * 0.5f + 2.5f;
            cv_linef(scx - hw, (float)ly + 10.5f, scx + hw, (float)ly + 2.5f, k == sel ? K_TEXT : K_DIM, 1.3f);
        }
    }
    if (T->loop_on && (uint32_t)T->loop_out * TAPE_TPB > T0 && (uint32_t)T->loop_in * TAPE_TPB < T0 + span) {   /* (the
                                                      * loop off: nothing of it shown, 2026-11-18) */
        int32_t a = tape_x((uint32_t)T->loop_in * TAPE_TPB, T0, span), b = tape_x((uint32_t)T->loop_out * TAPE_TPB, T0, span);
        /* (the papers in the loop: no whiter, the tape picked alone a shade lighter as anywhere, 2026-11-26) */
        {                                            /* its ends: red lines over the lanes (faint when off) */
            uint16_t ec = T->loop_on ? K_DIM : c565_mix(K_BG, K_DIM, 120);   /* (no red: 2026-11-16) */
            for (int k = 0; k < TAPE_N; k++)
                for (int j = 0; j < tseg_n[k]; j++) {
                    int32_t y = TP_Y0 + k * TP_LP;
                    if (a >= tseg_a[k][j] && a < tseg_b[k][j])
                        cv_rect(a, y, 1, TP_LH, ec);
                    if (b > tseg_a[k][j] && b <= tseg_b[k][j])
                        cv_rect(b - 1, y, 1, TP_LH, ec);
                }
        }
        {                                            /* (on the ruler, the loop on: tools or not, 2026-11-18) */                                            /* (its first half IN's colour, the rest OUT's: the knobs that
                                                      * move them, 2026-11-16; off: faint) */
            int32_t m = (tape_x((uint32_t)T->loop_in * TAPE_TPB, T0, span) + tape_x((uint32_t)T->loop_out * TAPE_TPB, T0, span)) / 2;
            int32_t l = a < TP_X0 ? TP_X0 : a, r = b > TP_X0 + TP_W ? TP_X0 + TP_W : b;
            const uint16_t kin = KNOB_C[tape_k_in()], kout = KNOB_C[tape_k_in() + 1];   /* (the knobs' as they are now:
                                                      * tape_k_in, 2026-11-21) */
            uint16_t ci = T->loop_on ? kin : c565_mix(K_BG, kin, 110);
            uint16_t co = T->loop_on ? kout : c565_mix(K_BG, kout, 110);
            if (m > l)                               /* (5 px: half as thick again, 2026-12-13) */
                cv_rect(l, 9 + TP_TOP, (m < r ? m : r) - l, 5, ci);
            if (r > m)
                cv_rect(m > l ? m : l, 9 + TP_TOP, r - (m > l ? m : l), 5, co);
        }
    }
    int crowd = 0;                                   /* (zoomed out, two scenes' letters would overlap: a black rounded
                                                      * bar where each begins instead, no shading, till zoomed in enough;
                                                      * only then, the user 2026-12-14. The starts on screen alone, not
                                                      * clamped to its edge: a scene begun left of it is no neighbour) */
    for (int q = 0; q < sc_n && !crowd; q++) {
        const uint32_t A = (uint32_t)sc_a[q] * TAPE_TPB;
        char L[2] = {(char)('A' + sc_l[q]), 0};
        if (sc_l[q] >= SC_MAXN || A < T0 || A > T0 + span)
            continue;
        for (int o = 0; o < sc_n; o++) {
            const uint32_t B = (uint32_t)sc_a[o] * TAPE_TPB;
            if (o == q || sc_l[o] >= SC_MAXN || B <= A || B > T0 + span)
                continue;
            if (tape_x(B, T0, span) - tape_x(A, T0, span) < text_w(&FONT_18B, L) + 1)
                crowd = 1;
        }
    }
    for (int q = 0; q < sc_n && !crowd; q++) {       /* the scenes: their bars shaded over the roll, round at the ends
                                                      * (2026-12-14) */
        const uint32_t A = (uint32_t)sc_a[q] * TAPE_TPB, B = (uint32_t)sc_b[q] * TAPE_TPB;
        int32_t xa, xb;
        if (B <= T0 || A >= T0 + span)
            continue;
        xa = A > T0 ? tape_x(A, T0, span) + 1 : TP_X0;
        xb = B < T0 + span ? tape_x(B, T0, span) - 1 : TP_X0 + TP_W;
        if (xa < TP_X0)
            xa = TP_X0;
        if (xb > TP_X0 + TP_W)
            xb = TP_X0 + TP_W;
        if (xb - xa >= 4)
            cv_round(xa, 1, xb - xa, 10 + TP_TOP, 5, c565_mix(K_BG, K_DIM, 70));
    }
    /* the bars: lines in the lanes where there is room, numbers above where they fit */
    {
        uint32_t ppb = TP_W / Z, every = ppb >= 32u ? 1u : (32u + ppb - 1u) / ppb;   /* (32: the larger numbers) */
        while (Z % every)
            every++;
        for (uint32_t b = start; b <= start + Z + 1u && b <= TAPE_BARS; b++) {
            int32_t x;
            if (b * TAPE_TPB < T0 || b * TAPE_TPB > T0 + span)
                continue;
            x = tape_x(b * TAPE_TPB, T0, span);
            if (ppb >= 6u && x > TP_X0 && x < TP_X0 + TP_W)
                for (int k = 0; k < TAPE_N; k++)
                    if (tape_on_paper(k, x) && tape_on_paper(k, x - 2))   /* (on the paper only; not on a piece's
                                                      * first column: its round corners kept, 2026-12-02) */
                        cv_rect(x, TP_Y0 + k * TP_LP, 1, TP_LH, SKEUO ? PAPER_LINE : K_BG);
            cv_rect(x, 12 + TP_TOP, 1, 2, K_LINE);
            {
                int si = scene_at((int)b), nx = 0x7FFF;   /* (a scene's first bar: its letter, not the number, always;
                                                      * a number running into the next letter left out, 2026-12-14) */
                if (si >= 0 && sc_a[si] == b && sc_l[si] < SC_MAXN) {
                    char L[2] = {(char)('A' + sc_l[si]), 0};
                    if (crowd) {                     /* (a black bar for each letter: all as narrow, as tall as the
                                                      * letters' ink (measured: rows 3 .. 15), the user 2026-12-14) */
                        if (x + 2 + 4 <= TP_X0 + TP_W)
                            cv_round(x + 2, TP_TOP - 4, 4, 13, 2, K_TEXT);
                    } else if (x + 2 + text_w(&FONT_18B, L) <= TP_X0 + TP_W - 2) {
                        if (scp > 0.0f && (int)b == sc_pulse_bar)
                            sc_pl_x = x + 2 + text_w(&FONT_18B, L) / 2, sc_pl_c = L[0];   /* (pulsing: drawn last, over
                                                      * the playhead, the user 2026-12-14) */
                        else
                            cv_text(x + 2, -7 + TP_TOP, &FONT_18B, L, K_TEXT);
                    }
                } else if (b % every == 0) {
                    for (int q = 0; q < sc_n; q++)
                        if (sc_a[q] > b && sc_l[q] < SC_MAXN && (uint32_t)sc_a[q] * TAPE_TPB <= T0 + span) {
                            nx = tape_x((uint32_t)sc_a[q] * TAPE_TPB, T0, span);
                            break;
                        }
                    if (x + 2 + text_w(&FONT_18B, num_s(b + 1u, t)) <= TP_X0 + TP_W - 6 &&
                        x + 2 + text_w(&FONT_18B, t) + 4 <= nx)   /* (18: half as large again, 2026-12-13) */
                        cv_text(x + 2, -7 + TP_TOP, &FONT_18B, t, K_DIM);   /* (bold, 2026-12-13) */
                }
            }
        }
    }
    first = tape_lower(T, T0 > TAPE_LEN_MAX ? T0 - TAPE_LEN_MAX : 0);
    for (i = first; i < T->n && tev_time(&T->ev[i]) < T0 + span; i++) {
        const tev_t *e = &T->ev[i];
        int k = tev_trk(e);
        int32_t x, x2, y;
        if (k >= TAPE_N || tev_end(e) <= T0)
            continue;
        if (tev_cc(e)) {                             /* a knob's move: a dot, its height the value */
            if (tev_time(e) >= T0)
                cv_rect(tape_x(tev_time(e), T0, span), TP_Y0 + k * TP_LP + TP_LH - 1 - (int32_t)e->vel * (TP_LH - 1) / 255,
                        1, 1, SKEUO ? PAPER_LINE : K_DIM);
            continue;
        }
        {                                            /* a note where it plays: its tape's QUANT of the way to its
                                                      * nearest sixteenth (seq.c tp_qtime), its length kept */
            uint32_t et = tev_time(e), q = (uint32_t)tape_quant(k), gr = TAPE_TPS * (q == 3u ? 4u : q);
            uint32_t qt = !q ? et : (et + gr / 2u) / gr * gr, qe = tev_end(e) - et + qt;
            x = tape_x(qt < T0 ? T0 : qt, T0, span);
            x2 = tape_x(qe > T0 + span ? T0 + span : qe, T0, span);
        }
        int32_t nh;
        y = tape_row(k, e->key, &nh);
        if (x2 - x < 2)
            x2 = x + 2;
        for (int j = 0; j < tseg_n[k]; j++) {        /* (on its paper only: none in the air past its ends, 2026-11-18) */
            int32_t a = x > tseg_a[k][j] + 1 ? x : tseg_a[k][j] + 1, b = x2 < tseg_b[k][j] - 1 ? x2 : tseg_b[k][j] - 1;
            if (b > a)
                cv_rect(a, y, b - a, nh, seq.mute >> k & 1u ? (SKEUO ? PAPER_LINE : K_FAINT) : patch_ink(k, tev_patch(e)));
        }
    }
    if (seq.tp && seq.tp->moving)                    /* the keys held into a take: from where they went down to now */
        for (int o = 0; o < TP_OPEN; o++) {
            uint32_t a = seq.tp->open[o].at;
            int k = seq.tp->open[o].trk, key = seq.tp->open[o].key;
            int32_t x, x2, y;
            if (!seq.tp->open[o].used || k >= TAPE_N || pos <= T0 || a >= T0 + span)
                continue;
            x = tape_x(a < T0 ? T0 : a, T0, span);
            x2 = tape_x(pos, T0, span);
            int32_t nh;
            y = tape_row(k, key, &nh);
            cv_rect(x, y, x2 - x > 1 ? x2 - x : 2, nh, patch_ink(k, seq.tp->open[o].patch));
        }
    /* the cuts */
    for (int k = 0; k < TAPE_N; k++)
        for (uint32_t b = start + 1u; b <= start + Z + 1u && b < TAPE_BARS; b++)
            if (b * TAPE_TPB > T0 && b * TAPE_TPB < T0 + span && tape_cut_has(T, k, (int)b)) {
                int32_t x = tape_x(b * TAPE_TPB, T0, span), y0 = TP_Y0 + k * TP_LP;
                if (SKEUO) {                         /* (teyp: the tape cut through: a gap to the bed as wide as
                                                      * the bed's edge at the tapes' ends, 1 px, both ends round) */
                    cv_rect(x - 2, y0, 4, TP_LH, TAPE_BED);   /* (4 px: the playhead does not hide it, 2026-11-18) */
                    for (int c = 0; c < 2; c++) {        /* (each end's corners: two pixels round) */
                        int32_t ex = c ? x + 2 : x - 3, ox = c ? 1 : -1;
                        cv_rect(ex, y0, 1, 2, TAPE_BED);
                        cv_rect(ex + ox, y0, 1, 1, TAPE_BED);
                        cv_rect(ex, y0 + TP_LH - 2, 1, 2, TAPE_BED);
                        cv_rect(ex + ox, y0 + TP_LH - 1, 1, 1, TAPE_BED);
                    }
                } else {
                    cv_rect(x - 2, y0, 4, TP_LH, K_TEXT);
                    cv_rect(x - 4, y0, 8, 2, K_TEXT);
                    cv_rect(x - 4, y0 + TP_LH - 2, 8, 2, K_TEXT);
                }
            }
    /* the bookmark (MEMO): a small flag on the ruler */
    if (T->memo && (uint32_t)(T->memo - 1u) * TAPE_TPB >= T0 && (uint32_t)(T->memo - 1u) * TAPE_TPB < T0 + span) {
        int32_t x = tape_x((uint32_t)(T->memo - 1u) * TAPE_TPB, T0, span);
        cv_rect(x, 9 + TP_TOP, 1, 5, K_NOW_M);
        cv_rect(x + 1, 9 + TP_TOP, 3, 2, K_NOW_M);
    }
    /* the playhead (and a jump KNOB 1 queued for the bar line) */
    if (tape_goto >= 0 && (uint32_t)tape_goto * TAPE_TPB >= T0 && (uint32_t)tape_goto * TAPE_TPB < T0 + span)
    {                                                /* (the head's jump to come: a dashed line, 4 px, 2026-11-25) */
        int32_t gx = tape_x((uint32_t)tape_goto * TAPE_TPB, T0, span) - 1;
        for (int32_t gy = 12 + TP_TOP; gy < lend; gy += 4)
            cv_rect(gx, gy, 4, gy + 2 < lend ? 2 : lend - gy, SKEUO ? RGB(236, 226, 206) : K_TEXT);   /* (the playhead's cream, 2026-11-26) */
    }
    {                                                /* (teyp: the playhead burgundy, red recording) */
        uint16_t pc = RGB(236, 226, 206);         /* (a soft cream, recording too: no knob's colour, 2026-11-16) */
        (void)rec;
        int32_t hx = px < TP_X0 ? TP_X0 : px;       /* (at bar 1: at the very left, 2026-11-16) */
        int32_t bed = TP_Y0 + TAPE_N * TP_LP - (hx > TP_X0 + TP_W - 5 ? 2 : 0);   /* (at bar 1 down to the foot
                                                      * too, 2026-11-18) */   /* (down to the
                                                      * bed's foot, 2026-11-18; in its round corners a little short) */
        const uint16_t oc = RGB(46, 34, 26);         /* (a 1 px dark rim round it, 2026-11-18) */
        cv_rect(hx - 1, 12 + TP_TOP + 4, 4, bed - 12 - TP_TOP - 4 + 1, oc);   /* (one row below it: its rim at the foot,
                                                      * 2026-11-18) */
        for (int r = -1; r < 6; r++)                 /* (the chevron's rim: a row wider each side, one above, one below) */
            cv_rect(hx - 5 + (r < 0 ? 0 : r), 12 + TP_TOP + r, r < 0 ? 12 : 12 - 2 * r, 1, oc);
        cv_rect(hx, 12 + TP_TOP, 2, bed - 12 - TP_TOP, pc);            /* (2 px wide) */
        for (int r = 0; r < 5; r++)                  /* its chevron on top, in the bed's top (clear of the bars'
                                                      * numbers, on the dark: plain to see; larger, 2026-11-18) */
            cv_rect(hx - 4 + r, 12 + TP_TOP + r, 10 - 2 * r, 1, pc);
    }
    if (T->loop_on) {                                /* the loop's ends: IN (KNOB 2) and OUT (KNOB 3), a circle each in
                                                      * the knob's colour, over the playhead's chevron (2026-11-16) */
        uint32_t ai = (uint32_t)T->loop_in * TAPE_TPB, ao = (uint32_t)T->loop_out * TAPE_TPB;
        for (int e = 0; e < 2; e++) {
            uint32_t at = e ? ao : ai;
            float x = -100.0f;
            if (at >= T0 && at <= T0 + span)
                x = (float)tape_x(at, T0, span);
            else if (e && ao < T0)                   /* (the loop off to the left: OUT at the left edge, a hint) */
                x = (float)TP_X0 + 6.0f;
            else if (!e && ai > T0 + span)           /* (off to the right: IN at the right edge) */
                x = (float)(TP_X0 + TP_W) - 6.0f;
            if (x > -50.0f) {
                cv_dotf(x, 11.0f + TP_TOP, 9.6f, K_BG);   /* (larger, 2026-12-13) */
                cv_dotf(x, 11.0f + TP_TOP, 8.0f, KNOB_C[tape_k_in() + e]);   /* (its knob's colour, as it is
                                                      * now: tape_k_in) */
            }
        }
    }
    if (sc_pl_x >= 0) {                              /* (CHAIN's new letter, pulsing half as large again, in front) */
        char L[2] = {sc_pl_c, 0};
        ts_bg = c565_mix(K_BG, K_DIM, 70), ts_top = 1;
        text_scaled(sc_pl_x, -7 + TP_TOP, &FONT_18B, L, K_TEXT, scp);
        ts_bg = 0, ts_top = 0;
        sc_pl_x = -1;
    }
    if (tall)
        big_pass_end();
    }
    if (tall)
        return;
    /* the clipboard, the room left */
    {                                                /* the mode on: its name, under the tape */
        const char *mode = seq_tools() ? "Tape Tools" : pfx_mode() ? "Punch-in FX" : 0;
        if (mode)
            tools_head();                            /* (its rows past 120: the strip draws them) */
    }
    cv_blit(0, MAIN_Y);
    if (MAIN_H > 120)                                /* (the tools: the card's rest below, QUANT in it) */
        tape_strip();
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
static void pic_ring(float cx, float cy, float rx, float ry, uint16_t c)
{
    pen_t pn = {0};
    for (int k = 0; k <= 28; k++)
        pen_to(&pn, cx + rx * fm_sin_turns((float)k / 28.0f + 0.25f), cy + ry * fm_sin_turns((float)k / 28.0f), c);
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
/* what an empty sample's picture says: a moved factory sample (on the FM-1 since 0.8: the installer puts them in the
 * bank) is installed from the samples page */
static const char *smp_missing(int idx)
{
    (void)idx;
    return "empty";                                  /* (no word of installing, 2026-12-18) */
}
/* a user kit (2026-11-25, R25): the FM-1's 16 white keys, each its sample's name up it (an empty one a frame), the key
 * picked full on the Kit page (as Sends' kit keys) */
static void pic_ukit(int32_t x0, int32_t y0, int32_t h, int kit)
{
    const int32_t pitch = 14, kw = 13;
    for (int i = 0; i < SMP_KITW; i++) {
        int32_t x = x0 + i * pitch;
        const int s = smp_ukit[kit % SMP_NUKIT][i], on = i == ui.ukey % SMP_KITW && (ui.page == P_SUB || ui.page == P_ENGINE);
        if (!s) {
            cv_frame(x, y0, kw, h, 4, on ? K_TEXT : K_PANEL, K_BG);
            continue;
        }
        cv_round(x, y0, kw, h, 4, on ? K_TEXT : K_PANEL2);
        text_up(x + kw / 2 - 1, y0 + h - 4, &FONT_12, smp_name(s - 1), h - 8, on ? K_BG : K_TEXT);
    }
}
static void pic_sample(int32_t x0, int32_t y0, int32_t w, int32_t h, const uint8_t *p)
{
    if (p[TP_E1] >= smp_slots()) {                   /* (a user kit: its keys) */
        pic_ukit(x0 - 12, y0, h, p[TP_E1] - smp_slots());
        return;
    }
    int idx = p[TP_E1] < smp_slots() ? p[TP_E1] : smp_slots() - 1, mode = p[TP_E4] % NSM;
    const smp_t *sm = smp_get(idx);
    int32_t wy = y0 + 20, wh = h - 22, cy = wy + wh / 2;
    char t[40], *e;
    static const char *const MODE_ARROW[NSM] = {"once", "loop", "backwards", "forth and back",
                                                                "once, same speed"};
    if (!sm) {
        text_c(x0 + w / 2, cy - 16, &FONT_15, smp_name(idx), K_DIM);
        if (h >= 50)                             /* (a short picture, Adjust's two rows: the name says it) */
            text_c(x0 + w / 2, cy + 4, &FONT_12, smp_missing(idx), K_DIM);
        return;
    }
    e = s_cat(t, sm->name);
    e = s_cat(e, ", recorded as ");               /* (once "root", 2026-11-27) */
    e = note_name(idx >= 0 && idx < SMP_NSET && smp_uset[idx][US_ROOT] ? smp_uset[idx][US_ROOT] : sm->root, e);   /* (its own, R22) */
    text_fit(x0, y0 + 2, &FONT_12, t, w - 70, K_TEXT);
    text_r(x0 + w, y0 + 2, &FONT_12, MODE_ARROW[mode], K_DIM);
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


/* the drumline: eleven pads, each key's model, the shown one ringed, hits flashing */
/* a kit's keys as the FM-1's own: its 11 black keys above, its 16 white ones below (both play the key's sound: black
 * k and white k sound k + 1, white 12-16 none), each sound's model written up the key; the key shown lit, a hit
 * flashing */
static const char *const KIT_KEY_NM[] = {"kick", "snare", "hat", "clap", "shaker", "tamb", "string", "conga", "tom", "fm",
                                         "sample", "x kick", "x snare", "x hat", "x clap", "x tom", "x rim", "x fm",
                                         "x noise", "clang", "sophie", "909 kick", "909 snr", "909 tom", "909 rim",
                                         "909 clap", "909 hat", "909 open", "909 ride", "909 crsh"};
_Static_assert(sizeof KIT_KEY_NM / sizeof KIT_KEY_NM[0] == NDM, "a key name for each model");
/* a kit key's name (2026-11-27): its model's, without the x models' "x"; a model that names no drum (clang, sophie, fm,
 * string) by the key's part in the kits' layout (tools/gen_kits.py: 1 kick, 2 snare, 3 and 4 the hats, 5 clap, 6 and 7
 * the toms, 8-11 percussion), a hat on 4 "open hat", on 10 and 11 the ride and the crash, a tom on 6 and 7 low and high
 * (Wire's keys were all "clang") */
static const char *kit_key_nm(int k, int m)
{
    static const char *const ROLE[DL_NSOUND] = {"kick", "snare", "hat", "open hat", "clap", "low tom", "high tom",
                                                "perc 1", "perc 2", "perc 3", "perc 4"};
    const char *nm = KIT_KEY_NM[m % NDM];
    if (k < 0 || k >= DL_NSOUND)
        return nm;
    if (m == DM_CLANG || m == DM_SOPHIE || m == DM_FM || m == DM_XFM || m == DM_RESO)
        return ROLE[k];
    if (m == DM_HIHAT || m == DM_XHAT)
        return k == 3 ? "open hat" : k == 9 ? "ride" : k == 10 ? "crash" : "hat";
    if ((m == DM_TOM || m == DM_XTOM || m == DM_909TOM) && (k == 5 || k == 6))
        return ROLE[k];
    return nm[0] == 'x' && nm[1] == ' ' ? nm + 2 : nm;
}
static void pic_kitkeys(int32_t x0, int32_t y0, int32_t h, const uint8_t *p)
{
    const int32_t pitch = 14, kw = 13, bh = (h - 4) * 9 / 20, wy = y0, wh = h;   /* (the white keys alone, the whole
                                                      * height: a kit plays on them only, 2026-11-28) */
    for (int k = 0; k < DL_NSOUND && 0; k++) {       /* the black keys: at their places between the white ones */
        int32_t wl = 0, x;
        while (wl < 16 && WHITE_K[wl] < BLACK_K[k])
            wl++;
        x = x0 + wl * pitch - pitch / 2;
        {
            int on = k == ui.dsound && ui.page != P_SOUND, hit = eng_drum_hit[k] > 40;   /* (Sound: no key picked) */
            uint16_t fill = hit ? K_NOW : on ? K_TEXT : K_LINE;
            cv_round(x - kw / 2, y0, kw, bh, 4, fill);
            text_up(x - 1, y0 + bh - 4, &FONT_12, kit_key_nm(k, p[TP_DRUM(k, DP_MODEL)] % NDM), bh - 8, on || hit ? K_BG : K_TEXT);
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
            text_up(x + kw / 2 - 1, wy + wh - 4, &FONT_12, kit_key_nm(i, p[TP_DRUM(i, DP_MODEL)] % NDM), wh - 8,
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
            const felucca_font_t *pf = text_w(&FONT_12, nm) <= pw - 8 ? &FONT_12 : &LFONT_S;   /* (2 px each side) */
            text_c(x + (pw - 4) / 2, cap_y(y, ph - 4, pf), pf, nm, hit > 40 ? K_BG : K_TEXT);
            continue;
        }
        {
            int32_t tw = text_w(&FONT_12, nm);
            text_fit(tw <= pw - 9 ? x + (pw - 4 - tw) / 2 : x + 3, y + (ph - 4) / 2 - 6, &FONT_12, nm, pw - 9,
                     hit > 40 ? K_BG : K_TEXT);
        }
        num_s((uint32_t)k + 1u, t);
        cv_text(x + 3, y, &FONT_12, t, hit > 40 ? K_BG : K_FAINT);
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
    if (adjust_card(ui.page)) {                      /* (a synth's Adjust: the card, 2026-12-18) */
        draw_adjust();
        return;
    }
    int trk = sel_trk(), eg = proj.trk[trk].par[TP_ENGINE] % NENGINE;
    const uint8_t *p = par_now(trk);
    uint32_t h;
    pic_clock(trk);
    h = hash_u(hash_u(2166136261u, 0xE0u ^ (uint32_t)ui.page << 8), (uint32_t)trk | (uint32_t)eg << 4 | (uint32_t)ui.dsound << 8 |
                                          (eg == EG_SAMPLE ? 0u : (pic_f / 2) << 12));
    h = hash_u(h, (uint32_t)(pic_lvl * 32.0f));
    for (int i = 0; i < 4; i++)
        h = hash_u(h, p[TP_E1 + i]);
    if (eg == EG_SAMPLE)                             /* (the bank: an upload changes what the picture shows) */
        h = hash_u(h, (uint32_t)smp_user_count() << 16 ^ smp_user_bytes());
    if (eg == EG_SAMPLE)                             /* (its loop page's knobs mark the loop) */
        h = hash_u(h, (uint32_t)p[TP_X1] | (uint32_t)p[TP_X2] << 8 | (uint32_t)ui.page << 16);
    if (uslot_of(trk) >= 0)                          /* (a user sample: its own root, R22) */
        h = hash_u(h, smp_uset[uslot_of(trk)][US_ROOT] | 0x0E000000u);
    if (ukit_of(trk) >= 0) {                         /* (a user kit: its keys' samples, the one picked) */
        h = hash_u(h, (uint32_t)ui.ukey | 0x0C17000u);
        for (int w = 0; w < SMP_KITW; w++)
            h = hash_u(h, smp_ukit[ukit_of(trk)][w]);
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
    if (eg == EG_DRUMLINE && ui.page != P_SOUND && !LARGE) {   /* a kit's Adjust pages (2026-11-16): its keys the
                                                      * whole band, no name over them (two rows of knobs: the band too
                                                      * short for both; the next pages the same) */
        pic_kitkeys(8, 3, MAIN_H - 6, p);
        cv_blit(0, MAIN_Y);
        return;
    }
    cv_text(10, 2, &FONT_15B, EG_NAME[eg], K_TEXT);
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
            text_r(230, text_w(&FONT_15, rn) <= 150 ? 3 : 5, text_w(&FONT_15, rn) <= 150 ? &FONT_15 : &FONT_12, rn, K_DIM);
        }
    }
    {
    int32_t ph = PIC_H - (ui.page == P_SOUND ? 18 : 0);   /* (Instrument: room under the picture for its line) */
    switch (eg) {
    case EG_SAMPLE: pic_sample(20, 24, 200, ph, p); break;
    case EG_JACQUARD: case EG_RAYON: case EG_BELLOWS: case EG_CANE: case EG_VOILE: case EG_KNIT:
    case EG_ORIENTAL: case EG_FM6: break;   /* (their Adjust: draw_adjust, 2026-12-18) */
    default:                                         /* the kit (large type: the pads fill the band, 4 px in) */
        if (LARGE)
            pic_drumline(2, 26, 236, MAIN_H - 26, p, pic_f);
        else
            pic_kitkeys(8, 26, ph, p);   /* (the FM-1's keys, each sound up its key) */
        break;
    }
    if (ui.page == P_SOUND && !LARGE)            /* what a preset brings besides the engine's knobs */
    {
        text_c(120, MAIN_H - 19, &FONT_12, "Presets also set Character, Sends, ENV, LFO", K_DIM);
    }
    }
    cv_blit(0, MAIN_Y);
}

/* the aux tracks' pages */
/* a page's title (FONT_15B) and the line that says what it does: today under it; large type, right-aligned on the title's
 * line when it fits there (else under it). Returns the y under them */
static int32_t title_sub(const char *title, const char *sub, uint16_t sc)
{
    int32_t tw = cv_text(12, LY(4, cap_y(0, 26, &FONT_15B)), &FONT_15B, title, K_TEXT);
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
/* FX I, FX II with a delay (2026-11-16): one card. PRESETS picks the effect; KNOB 1 the time: the echoes' spacing,
 * KNOB 3 the repeats: an echo a repeat, each a bar as FX Sends' (a well, its fill), fading */
/* the effect picked, a carousel (2026-11-18): the one on large in the middle, the one before and the one after it
 * (of those the slot offers) small and faint either side; y its top */
static void fx_carousel(int trk, int32_t y, uint16_t c)
{
    int cur = proj.trk[trk].par[TP_ENGINE] % NFXPICK, prev = -1, next = -1;
    for (int t = cur - 1; t >= 0 && prev < 0; t--)
        if (fx_pick_ok(trk, t))
            prev = t;
    for (int t = cur + 1; t < NFXPICK && next < 0; t++)
        if (fx_pick_ok(trk, t))
            next = t;
    const uint16_t dim = c565_mix(K_BG, c, 100);
    text_c(120, y, &FONT_31, fx_pick_name(cur), c);
    for (int side = 0; side < 2; side++) {           /* (in from the card's edges; a long name a face smaller) */
        int t = side ? next : prev;
        if (t < 0)
            continue;
        const char *nm = fx_pick_name(t);   /* (half as large again, close by the effect's name, 2026-11-19) */
        const int32_t wm = text_w(&FONT_31, fx_pick_name(cur)), room = 120 - wm / 2 - 10 - 4;
        const felucca_font_t *f = text_w(&FONT_23, nm) <= room ? &FONT_23 : text_w(&FONT_21, nm) <= room ? &FONT_21 :
                                  text_w(&FONT_20, nm) <= room ? &FONT_20 : &FONT_18;   /* (larger, 2026-12-05) */
        int32_t yy = y + (f == &FONT_23 ? 6 : f == &FONT_21 ? 7 : f == &FONT_20 ? 8 : 10), wn = text_w(f, nm);
        if (side)
            cv_text(wn <= room ? 120 + wm / 2 + 10 : 236 - wn, yy, f, nm, dim);
        else
            cv_text(wn <= room ? 120 - wm / 2 - 10 - wn : 4, yy, f, nm, dim);
    }
}
static void cv_poly(const float *p, int n, uint16_t c);
static void draw_delay_card(int trk)                 /* (2026-12-14: KNOB 2 the repeats, KNOB 3 the time) */
{
    const uint8_t *par = proj.trk[trk].par;
    int n = 1 + par[TP_E3] * 15 / 127;               /* (1 .. 16 echoes, 2026-11-16) */
    uint32_t h = hash_u(hash_u(2166136261u, 0xD2u), (uint32_t)trk | (uint32_t)par[TP_E1] << 8 | (uint32_t)par[TP_E3] << 16 |
                                          (uint32_t)MAIN_H << 24);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        const int32_t top = 42, bh = 92, base = top + bh, room = 212;
        /* (all of them in the card, however many; the time the gaps between them: wider gaps, the bars narrower where
         * they must be, 2026-11-16) */
        float t = (float)par[TP_E1] / 127.0f, slot = (float)(room - (n - 1) * 2) / (float)n, fbw, fg;
        int32_t bw, sp, x0;
        fbw = slot * (1.0f - 0.6f * t);              /* (the bars narrower as the time widens the gaps) */
        fbw = fbw > 18.0f ? 18.0f : fbw < 4.0f ? 4.0f : fbw;
        fg = n > 1 ? ((float)room - (float)n * fbw) / (float)(n - 1) : 0.0f;
        fg = fg > 2.0f + 40.0f * t ? 2.0f + 40.0f * t : fg < 2.0f ? 2.0f : fg;
        bw = (int32_t)(fbw + 0.5f), sp = (int32_t)(fbw + fg + 0.5f);
        x0 = 120 - ((n - 1) * sp + bw) / 2;
        big_pass_begin(pass);
        fx_carousel(trk, 2, KNOB_C[0]);              /* (KNOB 1 picks the effect: a carousel, 2026-11-18) */
        for (int i = 0; i < n; i++) {                /* the echoes: each a bar (KNOB 2's: the time spaces them),
                                                      * fainter and lower as they go */
            int32_t x = x0 + i * sp, v = (int32_t)((float)(bh - 6) * fm_exp2f(-(float)i * 0.3f));
            uint16_t c = c565_mix(K_BG, KNOB_C[1], (uint32_t)(256.0f * fm_exp2f(-(float)i * 0.18f)));   /* (KNOB 3's, the
                                                      * repeats', 2026-12-04) */
            int32_t rr = bw >= 12 ? 6 : bw / 2;
            cv_round(x, base - v - 6, bw, v + 6, rr, c565_mix(K_BG, KNOB_C[1], 60));   /* (the well as low as its echo: lower too, 2026-11-16) */
            if (v > 2)
                cv_round(x + (bw >= 12 ? 3 : 1), base - 3 - v, bw - (bw >= 12 ? 6 : 2), v, rr > 4 ? 4 : rr, c);
        }
        if (n > 1) {                                 /* KNOB 2, the time: a double arrow under the first two bars */
            float a = (float)x0 + (float)bw * 0.5f, b = (float)(x0 + sp) + (float)bw * 0.5f, y = (float)base + 7.0f;
            float hl = b - a > 24.0f ? 9.0f : (b - a) * 0.38f;   /* (the heads filled, to a point, as Master
                                                      * LFO's, the user 2026-12-14) */
            cv_linef(a + hl - 1.0f, y, b - hl + 1.0f, y, KNOB_C[2], 3.0f);
            cv_poly((const float[]){a, y, a + hl, y - 6.0f, a + hl, y + 6.0f}, 3, KNOB_C[2]);
            cv_poly((const float[]){b, y, b - hl, y - 6.0f, b - hl, y + 6.0f}, 3, KNOB_C[2]);
        }
        big_pass_end();
    }
}
static void cv_poly(const float *p, int n, uint16_t c);
/* a value's ruler (Master LFO's rate, 2026-12-13; the FX's): its values along it, the one over the chevron large in
 * its knob's colour, the others small and faint; rp where it is (eased), 0 .. top; a line over it sets it apart */
static void val_ruler(float rp, int top, void (*txt)(int, char *), uint16_t rc)
{
    const float S = 80.0f, ly = 156.0f;   /* (80: a flanger's "0.339 Hz" beside it whole) */
    const int c0 = (int)(rp + 0.5f);
    const uint16_t fl = c565_mix(K_BG, K_DIM, 130);
    float wb;
    int strip = 0;
    {                                                /* (the neighbours' units off when either, where it stands, would
                                                      * touch the large value: both alike) */
        char t[20];
        t[0] = 0;
        txt(c0, t);
        wb = (float)text_w(&FONT_31, t);
        for (int sd = -1; sd <= 1; sd += 2)
            if (c0 + sd >= 0 && c0 + sd <= top) {
                t[0] = 0;
                txt(c0 + sd, t);
                if (S - (float)text_w(&FONT_18, t) * 0.5f - wb * 0.5f < 6.0f)
                    strip = 1;
            }
    }
    cv_rect(6, 112, 228, 2, c565_mix(K_BG, K_DIM, 160));
    cv_rect(6, (int32_t)ly, 228, 1, fl);
    for (int i = -3; i <= 3; i++) {
        const int vv = c0 + i;
        const float x = 120.0f + ((float)vv - rp) * S;
        if (vv < 0 || vv > top)
            continue;
        for (int m = 0; m < 4; m++) {                /* (its tick, three small ones to the next) */
            const float tx = x + (float)m * S / 4.0f;
            if (tx > 5.0f && tx < 235.0f && (m == 0 || vv < top))
                cv_rect((int32_t)(tx + 0.5f), (int32_t)ly - (m ? 4 : 9), m ? 1 : 2, m ? 4 : 9, fl);
        }
        {
            char t[20];
            const felucca_font_t *f = i ? &FONT_18 : &FONT_31;
            int32_t tw;
            t[0] = 0;
            txt(vv, t);
            tw = text_w(f, t);
            if (i && strip) {                        /* (too close to the large one: without its unit) */
                for (int q = 0; t[q]; q++)
                    if (t[q] == ' ')
                        t[q] = 0;
                tw = text_w(f, t);
            }
            if (i && fm_fabsf(x - 120.0f) - (float)tw * 0.5f - wb * 0.5f < 4.0f)
                continue;
            if (x - (float)tw * 0.5f < 6.0f || x + (float)tw * 0.5f > 234.0f)
                continue;                            /* (not cut by the card's edge) */
            text_c((int32_t)(x + 0.5f), i ? 132 : 120, f, t, i ? fl : rc);
        }
    }
    cv_poly((const float[]){120.0f, ly + 4.0f, 113.0f, ly + 13.0f, 127.0f, ly + 13.0f}, 3, rc);   /* the chevron */
}
static void ruler_ease(float *rp, uint32_t *rt, float to)   /* (eased to its value, 120 ms) */
{
    const uint32_t t = plat_ms();
    float k = (float)(t - *rt) / 120.0f;
    *rt = t;
    if (*rp < 0.0f || k > 1.0f)
        k = 1.0f;
    *rp += (to - *rp) * k;
    if (*rp - to < 0.02f && *rp - to > -0.02f)
        *rp = to;
}
static void glfo_arrow(float x, float y, float hl, int vert, uint16_t c)   /* a double arrow, hl long each way */
{
    const float a = vert ? 0.0f : 1.0f, b = vert ? 1.0f : 0.0f;
    hl = hl < 10.0f ? 10.0f : hl;
    cv_linef(x - a * (hl - 6.0f), y - b * (hl - 6.0f), x + a * (hl - 6.0f), y + b * (hl - 6.0f), c, 3.0f);
    for (int s = -1; s <= 1; s += 2) {
        const float tx = x + a * (float)s * (hl + 2.0f), ty = y + b * (float)s * (hl + 2.0f),
                    bx = x + a * (float)s * (hl - 8.0f), by = y + b * (float)s * (hl - 8.0f);
        cv_poly((const float[]){tx, ty, bx - b * 7.0f, by - a * 7.0f, bx + b * 7.0f, by + a * 7.0f}, 3, c);
    }
}
/* FX I, FX II with a chorus, a phaser, a reverb (2026-11-25, as the lofi's): one card. KNOB 1 the effect (a carousel);
 * a picture of what it does; under it KNOB 2..4, the effect's first three, a name and a value each */
static void fx_hz_text(float hz, char *t)       /* 3 decimals under 1 Hz, else 2: a detent's step always seen */
{
    const int d = hz < 1.0f ? 3 : 2;
    uint32_t c = (uint32_t)(hz * (d == 3 ? 1000.0f : 100.0f) + 0.5f), q = d == 3 ? 1000u : 100u;
    char *e = num_s(c / q, t);
    *e++ = '.';
    for (uint32_t m = q / 10u; m; m /= 10u)
        *e++ = (char)('0' + c / m % 10u);
    *e = 0;
    s_cat(e, " Hz");
}
static void cho_rate_text(int v, char *t) { fx_hz_text(0.05f * fm_exp2f((float)v / 127.0f * 6.9f), t); }   /* (fx.c) */
static void fla_rate_text(int v, char *t) { fx_hz_text(0.03f * fm_exp2f((float)v / 127.0f * 8.06f), t); }
static void pct_text(int v, char *t) { s_cat(num_i(v, t), " %"); }
static void draw_fx3_card(int trk)
{
    /* (2026-12-13, as Master LFO's: no names, no values; the picture's parts in their knobs' colours, KNOB 2..4 the
     * effect's first three; under a line the ruler of one: a chorus's rate (KNOB 2), a flanger's (KNOB 4), a reverb's
     * decay (KNOB 3, a percent a detent)) */
    const uint8_t *par = proj.trk[trk].par;
    const int pick = fx_pick_of(trk), ty = fx_pick_type(pick), rv = ty != FXT_CHORUS && ty != FXT_PHASER;
    const float a = (float)par[TP_E1] / 127.0f, b = (float)par[TP_E2] / 127.0f, c = (float)par[TP_E3] / 127.0f;
    const int rk = ty == FXT_CHORUS ? 0 : ty == FXT_PHASER ? 2 : 1;   /* (the ruler's: E1 .. E3) */
    const int rv0 = rv ? par[TP_E2] * 100 / 128 : par[TP_E1 + rk], top = rv ? 99 : 127;
    static float rp = -1.0f;
    static uint32_t rp_t;
    static int rp_pick = -1;
    if (rp_pick != pick + trk * 64)
        rp = -1.0f, rp_pick = pick + trk * 64;
    ruler_ease(&rp, &rp_t, (float)rv0);
    uint32_t h = hash_u(hash_u(2166136261u, 0xF3C1u), (uint32_t)trk | (uint32_t)par[TP_E1] << 8 | (uint32_t)par[TP_E2] << 16 |
                                            (uint32_t)par[TP_E3] << 24);
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)pick << 12 | (uint32_t)(rp * 16.0f) << 18);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        if (rv) {                                    /* a reverb (FX II): "reverb" over its name, plain (2026-11-26) */
            text_c(120, 0, &FONT_23, "reverb", K_DIM);   /* (larger, 2026-11-26; 23: 2026-12-05) */
            fx_carousel(trk, 21, KNOB_C[0]);
        } else
            fx_carousel(trk, 10, KNOB_C[0]);         /* (as Master LFO's) */
        {
            const uint16_t k2 = KNOB_C[1], k3 = KNOB_C[2], k4 = KNOB_C[3], fa = c565_mix(K_BG, K_DIM, 110);
            if (ty == FXT_CHORUS) {                  /* two voices: the second (KNOB 2's, the rate's: waving as fast)
                                                      * off the first as far as the double arrow (KNOB 3's, the depth);
                                                      * its echoes (KNOB 4's, the feedback) as many and as strong */
                /* (2026-12-14: KNOB 2 the depth (the arrow, over the wave), KNOB 3 the feedback (the echoes),
                 * KNOB 4 the rate (the second voice, the ruler)) */
                const float cy = 80.0f, A = 18.0f, x0 = 20.0f, x1 = 220.0f;
                const int ne = (int)(c * 3.0f + 0.5f);
                for (int e = ne; e >= 0; e--) {
                    pen_t pn = {0};
                    const uint16_t col = e ? c565_mix(K_BG, k3, (uint32_t)(220 - 50 * e)) : k4;
                    for (float x = x0; x <= x1; x += 1.0f) {
                        const float u = (x - x0) / 200.0f;
                        const float off = (1.0f + (float)e * 0.6f) * (0.03f + 0.16f * b) * (0.5f + 0.5f * fm_sin_turns(u * (1.0f + 5.0f * a)));
                        pen_to(&pn, x, cy - A * fm_sin_turns(u * 3.0f + off), col);
                    }
                }
                {
                    pen_t p0 = {0};
                    for (float x = x0; x <= x1; x += 1.0f)
                        pen_to(&p0, x, cy - A * fm_sin_turns((x - x0) / 200.0f * 3.0f), fa);
                }
                glfo_arrow(120.0f, cy - A - 12.0f, 14.0f + 70.0f * b, 0, k2);
            } else if (ty == FXT_PHASER) {           /* the flanger: its notches (KNOB 2's: closer as the delay is
                                                      * longer), swept as far as the double arrow (KNOB 3's, the depth) */
                const float cy = 70.0f, A = 22.0f, x0 = 20.0f, x1 = 220.0f;
                pen_t pn = {0};
                for (float x = x0; x <= x1; x += 1.0f) {
                    const float u = (x - x0) / 200.0f, n = fm_sin_turns(u * (1.5f + 5.0f * a) + 0.25f);
                    pen_to(&pn, x, cy - A + 2.0f * A * n * n, k2);
                }
                cv_linef(x0, cy + A + 2.0f, x1, cy + A + 2.0f, fa, 1.0f);
                glfo_arrow(120.0f, cy + 32.0f, 14.0f + 80.0f * b, 0, k3);
                (void)k4;
            } else {                                 /* a reverb: the reflections (KNOB 3's, their decay) over as wide as
                                                      * the size (its double arrow, KNOB 2's); the tone (KNOB 4's) right
                                                      * of them: a sun bright, a cloud dark, "tone" under it (the user
                                                      * 2026-12-14) */
                const float base = 102.0f, x0 = 20.0f, len = 40.0f + 120.0f * a, H = 30.0f, dk = 1.0f + 5.0f * (1.0f - b);
                uint32_t r = 0x1234567u;
                for (int i = 0; i < 48; i++) {
                    const float t = (float)i / 47.0f, x = x0 + len * t;
                    float v = H * fm_exp2f(-t * dk);
                    r = r * 1664525u + 1013904223u;
                    v *= 0.55f + 0.45f * (float)(r >> 24) / 255.0f;
                    cv_linef(x, base, x, base - v, c565_mix(K_BG, k3, (uint32_t)(255.0f - 120.0f * t)), 1.6f);
                }
                cv_linef(x0, base + 1.0f, 180.0f, base + 1.0f, fa, 1.0f);
                glfo_arrow(x0 + len * 0.5f, base - H - 10.0f, len * 0.5f, 0, k2);   /* (over the reflections, the user
                                                      * 2026-12-14) */
                (void)c;                             /* (the tone: fixed in the middle, no picture, the user 2026-12-14) */
            }
        }
        val_ruler(rp, top, rv ? pct_text : ty == FXT_CHORUS ? cho_rate_text : fla_rate_text, KNOB_C[ty == FXT_CHORUS ? 3 : 1 + (rv ? 1 : rk)]);
        big_pass_end();
    }
}
static void draw_fxtrack(int trk)                    /* AUX_FX1 / AUX_FX2: the effect and a picture of it */
{
    if (fx_page(ui.page) && MAIN_H > 120) {          /* (a delay, a lofi: its one card) */
        if (fx_pick_type(fx_pick_of(trk)) == FXT_DELAY)
            draw_delay_card(trk);
        else
            draw_fx3_card(trk);
        return;
    }
    int pick = fx_pick_of(trk), type = fx_pick_type(pick);
    uint32_t h = hash_u(hash_u(2166136261u, 0xF0u), (uint32_t)trk | (uint32_t)pick << 4 | (ui.frame / 3) << 8 |
                                          (uint32_t)ui.last_inst << 24);
    char t[48];
    if (!begin_main(h))
        return;
    fx_carousel(trk, MAIN_H > 90 ? 6 : (MAIN_H - FONT_31.h) / 2, K_TEXT);   /* (the effect: a carousel, 2026-11-18) */
    if (MAIN_H <= 90) {                              /* (no room for its picture beside it) */
        cv_blit(0, MAIN_Y);
        return;
    }
    (void)t;
    {
        int32_t x0 = 70, y0 = MAIN_H - 48, w = 100;   /* (the picture: about 40 px tall, under the carousel) */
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

/* EDIT's Polyphony on a synth (2026-11-19, one card): poly, mono, legato as pictures, the one on in KNOB 1's colour,
 * each its name; under them the portamento (KNOB 2's colour): a note gliding up to the next, the glide as long as it
 * takes, its time beside it */
static void draw_play_card(int trk)
{
    const uint8_t *p = par_now(trk);
    const int m = p[TP_VMODE] % 3, pt = p[TP_PORTA];
    static const char *const NM[3] = {"poly", "mono", "legato"};
    knob_t k[4];
    uint32_t h = hash_u(hash_u(2166136261u, 0x9B2u), (uint32_t)trk | (uint32_t)m << 4 | (uint32_t)pt << 8 | (uint32_t)MAIN_H << 16);
    page_knobs(k);
    h = hash_s(h, k[1].val);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        for (int i = 0; i < 3; i++) {
            int32_t x = 12 + i * 76, on = i == m;
            uint16_t c = on ? KNOB_C[0] : K_DIM, bg = on ? c565_mix(K_BG, KNOB_C[0], 50) : c565_mix(K_BG, K_LINE, 50);
            cv_round(x, 12, 64, 66, 8, bg);   /* (4 px down: measured, the card's margins even) */
            if (i == VM_POLY)
                for (int n = 0; n < 3; n++)
                    cv_round(x + 8, 60 - n * 17, 48, 8, 3, c);
            else if (i == VM_MONO)                   /* (2026-12-18, the user: two notes, larger: a low one, a high
                                                      * one, each struck: its line at its start) */
                for (int n = 0; n < 3; n++) {       /* (three again, rising, each struck, 2026-12-18) */
                    const int32_t a = x + 5 + n * 18, y = 60 - n * 19;
                    cv_round(a, y, 18, 12, 5, c);
                    cv_rect(a, y - 5, 3, 22, c);
                }
            else {                                   /* legato (2026-12-18, the user): low, high, low again; the first
                                                      * held on under the second (fainter there) till it is struck
                                                      * again; straight up and down between them */
                const int32_t a0 = x + 6, a1 = x + 23, a2 = x + 41, a3 = x + 58, yl = 58, yh = 20;
                cv_round(a1 - 5, yl, a2 - a1 + 10, 12, 5, c565_mix(bg, c, 90));
                cv_round(a0, yl, a1 - a0, 12, 5, c);
                cv_round(a1, yh, a2 - a1, 12, 5, c);
                cv_round(a2, yl, a3 - a2, 12, 5, c);
                cv_linef((float)a1, (float)yl + 6.0f, (float)a1, (float)yh + 6.0f, c, 3.0f);
                cv_linef((float)a2, (float)yh + 6.0f, (float)a2, (float)yl + 6.0f, c, 3.0f);
            }
            text_c(x + 32, 82, &FONT_23, NM[i], on ? KNOB_C[0] : K_DIM);
        }
        cv_rect(14, 108, 212, 1, K_LINE);
        {                                            /* the portamento: a note, the glide, the next note higher */
            const uint16_t c = m == VM_POLY ? K_DIM : KNOB_C[1];   /* (poly: greyed, at 0 ms, 2026-11-27) */
            const float x0 = 16.0f, yl = 156.0f, yh = 126.0f, gw = 4.0f + (float)pt * 36.0f / 127.0f;
            const float xa = x0 + 24.0f, xb = xa + gw;
            cv_round((int32_t)x0, (int32_t)yl - 4, 26, 9, 4, c);
            for (float x = xa; x < xb; x += 1.0f) {
                float t0 = (x - xa) / gw, t1 = (x + 1.0f - xa) / gw;
                t0 = t0 * t0 * (3.0f - 2.0f * t0), t1 = t1 > 1.0f ? 1.0f : t1, t1 = t1 * t1 * (3.0f - 2.0f * t1);
                cv_linef(x, yl - (yl - yh) * t0, x + 1.0f, yl - (yl - yh) * t1, c, 2.6f);
            }
            cv_round((int32_t)xb - 2, (int32_t)yh - 4, 26, 9, 4, c);
            text_c(172, 116, &FONT_23, "portamento", c);
            text_c(172, 140, &FONT_23, k[1].val, c);
        }
        big_pass_end();
    }
}
static void draw_play(void)                          /* Polyphony: poly, mono, legato as pictures, the one on lit */
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int m = p[TP_VMODE] % 3;
    (void)p, (void)m;
    draw_play_card(trk);                             /* (only a synth's comes here: the card, 2026-11-19; the old
                                                      * picture gone 2026-11-20) */
}
/* Play 2: the sound's octave, five places, the one now lit */
static void draw_pitch_card(int trk);
static void draw_play2(void)
{
    static const char *const WHAT[5] = {"two octaves down: a sub", "an octave down: a bass", "as played",
                                        "an octave up", "two octaves up"};
    int trk = sel_trk(), o = proj.trk[trk].par[TP_OCT] % 5;
    uint32_t h = hash_u(hash_u(2166136261u, 0x0Du), (uint32_t)trk | (uint32_t)o << 4);
    (void)WHAT, (void)h, (void)o;
    draw_pitch_card(trk);                            /* (only a synth's comes here: the card; the old picture gone,
                                                      * 2026-11-20) */
}
/* ENV's Envelope on a synth (2026-11-19, after the Filter's card): the shape over the card, each stage in its knob's
 * colour (attack KNOB 1, decay 2, sustain 3, release 4), a handle at each stage's end on a dashed line; under it each
 * stage's name and value in its colour */
/* a thick stroke as a row of soft dots half a pixel apart, radius r: no column left out where a curve turns (the
 * lines' ends left holes in it: Pitch Bend's, 2026-11-20; the envelopes' and Master EQ's too) */
static void dot_seg(float x0, float y0, float x1, float y1, float r, uint16_t c)
{
    float dx = x1 - x0, dy = y1 - y0, l = fm_fabsf(dx) > fm_fabsf(dy) ? fm_fabsf(dx) : fm_fabsf(dy);
    int n = (int)(l * 2.0f) + 1;
    for (int i = 1; i <= n; i++)
        cv_dotf(x0 + dx * (float)i / (float)n, y0 + dy * (float)i / (float)n, r, c);
}
/* an envelope's card (ENV's Envelope): TP_A's four (b: its first) */
static void draw_env_card_b(int trk, int b)
{
    const uint8_t *p = par_now(trk);
    knob_t k[4];
    static const char *const NM[4] = {"attack", "decay", "sustain", "release"};
    uint32_t h = hash_u(hash_u(2166136261u, 0xE7C4u ^ (uint32_t)b << 20), (uint32_t)trk | (uint32_t)p[b] << 8 |
                                                          (uint32_t)p[b + 1] << 16 | (uint32_t)p[b + 2] << 24);
    page_knobs(k);
    h = hash_u(h, (uint32_t)p[b + 3] | (uint32_t)MAIN_H << 8);
    for (int i = 0; i < 4; i++)
        h = hash_s(h, k[i].val);
    if (!big_begin(h))
        return;
    const float x0 = 18.0f, w = 204.0f, yt = 27.0f, yb = 107.0f, hh = yb - yt;   /* (7 down: the card's margins even, 2026-11-27) */
    const float a = 4.0f + (float)p[b] * 56.0f / 127.0f, d = 4.0f + (float)p[b + 1] * 56.0f / 127.0f;
    const float sl = (float)p[b + 2] / 127.0f, r = 4.0f + (float)p[b + 3] * 56.0f / 127.0f;
    const float xa = x0 + a, xd = xa + d, xs = x0 + w - r, xe = x0 + w, ys = yb - hh * sl;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* the shape, a pixel at a time: its area tinted, each stage its
                                                      * knob's colour */
            float px = x0, py = yb;
            for (float x = x0 + 1.0f; x <= xe + 0.5f; x += 1.0f) {
                float y;
                int st;
                if (x <= xa)
                    st = 0, y = yb - hh * (1.0f - (1.0f - (x - x0) / a) * (1.0f - (x - x0) / a));
                else if (x <= xd)
                    st = 1, y = yb - hh * (sl + (1.0f - sl) * ease_exp((x - xa) / d));
                else if (x <= xs)
                    st = 2, y = ys;
                else
                    st = 3, y = yb - hh * sl * ease_exp((x - xs) / r);
                if (y < yb - 1.0f)
                    cv_rect((int32_t)x, (int32_t)(y + 1.5f), 1, (int32_t)(yb - y - 1.0f), c565_mix(K_BG, KNOB_C[st], 40));
                dot_seg(px, py, x, y, 1.3f, KNOB_C[st]);
                px = x, py = y;
            }
        }
        cv_linef(x0, yb + 0.5f, xe, yb + 0.5f, K_LINE, 1.0f);
        {                                            /* the handles: the attack's top, the decay's end, the sustain's
                                                      * middle, the release's start; a dashed line down from each */
            const float hx[4] = {xa, xd, (xd + xs) * 0.5f, xs}, hy[4] = {yt, ys, ys, ys};
            for (int i = 0; i < 4; i++) {
                for (float y = hy[i] + 5.0f; y < yb; y += 5.0f)
                    cv_linef(hx[i], y, hx[i], y + 2.5f < yb ? y + 2.5f : yb, KNOB_C[i], 1.4f);
                cv_dotf(hx[i], hy[i], 4.5f, KNOB_C[i]);
                if (i == 2)
                    cv_dotf(hx[i], hy[i], 2.0f, K_BG);
            }
        }
        for (int i = 0; i < 4; i++) {                /* the names and values, a column each, one row each (2026-11-27:
                                                      * in 19, the largest face they fit in; the outer two toward the
                                                      * edges if need be) */
            const int32_t nw = text_w(&FONT_19, NM[i]);
            int32_t cx = 31 + i * 59;
            if (i == 0 && cx - nw / 2 < 6)
                cx = 6 + nw / 2;
            if (i == 3 && cx + nw / 2 > 234)
                cx = 234 - nw / 2;
            text_c(cx, 144, &FONT_19, NM[i], KNOB_C[i]);   /* (the value over its name, 2026-12-13) */
            text_c(cx, 123, text_w(&FONT_19, k[i].val) <= 56 ? &FONT_19 : fit_face(k[i].val, 56), k[i].val, KNOB_C[i]);
        }
        big_pass_end();
    }
}
static void draw_env_card(int trk) { draw_env_card_b(trk, TP_A); }
/* ENV's Envelope on a kit (2026-11-21, as a synth's card): the picked key's lag, attack, decay (no hold), each stage in its
 * knob's colour, the names and values under it; under them the kit's keys (Sends' look), each its sound's name, the
 * key played last full, a hit flashing */
/* a kit's keys under its Envelope and Filter cards (2026-11-27, from the kit's Envelope card): a drum kit's eleven
 * (Sends' look), each its sound's name, the key picked full, a hit flashing; a sample kit's sixteen white keys, each
 * its sample's name up it (an empty one faint), the key picked full */
static uint32_t keys_row_hash(int trk, uint32_t h)
{
    if (is_drum(trk)) {
        const uint8_t *P0 = par_now(trk);
        h = hash_u(h, (uint32_t)ui.dsound | 0xD500u);
        for (int i = 0; i < DL_NSOUND; i++) {
            eng_drum_hit[i] = (uint8_t)(eng_drum_hit[i] > 10 ? eng_drum_hit[i] - 10 : 0);   /* (the flash eases out) */
            h = hash_u(h, P0[TP_DRUM(i, DP_MODEL)] | (uint32_t)(eng_drum_hit[i] > 40) << 8 | (uint32_t)i << 16);
        }
    } else if (ukit_of(trk) >= 0) {
        h = hash_u(h, (uint32_t)ui.ukey | 0x5A00u);
        for (int i = 0; i < SMP_KITW; i++)
            h = hash_u(h, smp_ukit[ukit_of(trk) % SMP_NUKIT][i] | (uint32_t)i << 8);
    }
    return h;
}
static void keys_row_h(int trk, int32_t ky, int32_t kh);
static void ukit_keys(int trk, int32_t ky, int32_t kh);
static void keys_row(int trk, int32_t ky) { keys_row_h(trk, ky, MAIN_H - ky - 6); }
static void keys_row_h(int trk, int32_t ky, int32_t kh)
{
    if (is_drum(trk)) {
        const uint8_t *P0 = par_now(trk);
        const int key = ui.dsound % DL_NSOUND;
        for (int i = 0; i < DL_NSOUND; i++) {
            int32_t x = 10 + i * 20, on = i == key;
            cv_round(x, ky, 17, kh, 5, on ? K_TEXT : eng_drum_hit[i] > 40 ? c565_mix(K_PANEL2, K_TEXT, 70) : K_PANEL2);
            text_up(x + 17 / 2 - 1, ky + kh - 4, &FONT_15, kit_key_nm(i, P0[TP_DRUM(i, DP_MODEL)] % NDM), kh - 8,   /* (15, 2026-12-02) */
                    on ? K_BG : K_TEXT);
        }
    } else if (ukit_of(trk) >= 0)
        ukit_keys(trk, ky, kh);                      /* (as on Sample Parameters: the picked key wide, the black keys
                                                      * between, the user 2026-12-18) */
}
static void draw_kit_env_card(int trk)
{
    const uint8_t *P0 = par_now(trk);
    const int key = ui.dsound % DL_NSOUND;
    const uint8_t *p = P0 + TP_DRUM(key, 0);
    knob_t k[4];
    static const char *const NM[3] = {"lag", "attack", "decay"};   /* (the knobs' order: KE) */
    uint32_t h = hash_u(hash_u(2166136261u, 0xE7D1u), (uint32_t)trk | (uint32_t)key << 4 | (uint32_t)p[DP_ATTACK] << 8 |
                                                     (uint32_t)p[DP_LAG] << 16 | (uint32_t)p[DP_DECAY] << 24);
    page_knobs(k);
    h = hash_u(h, (uint32_t)MAIN_H);
    for (int i = 0; i < 3; i++)
        h = hash_s(h, k[i].val);
    h = keys_row_hash(trk, h);
    if (!big_begin(h))
        return;
    const int open = p[DP_DECAY] >= 127;
    const float x0 = 18.0f, w = 204.0f, yt = 12.0f, yb = 64.0f, hh = yb - yt;
    const float xl = x0 + (float)p[DP_LAG] * 40.0f / 127.0f, xa = xl + 2.0f + (float)p[DP_ATTACK] * 60.0f / 127.0f;
    const float xe = x0 + w, xd = open ? xe : xa + 6.0f + (float)p[DP_DECAY] * 96.0f / 127.0f;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* the shape, a pixel at a time: its area tinted, each stage its
                                                      * knob's colour (KNOB 1 lag, 2 attack, 3 decay) */
            float px = x0, py = yb;
            for (float x = x0 + 1.0f; x <= xd + 0.5f; x += 1.0f) {
                float y;
                int st;
                if (x <= xl)
                    st = 0, y = yb;
                else if (x <= xa)
                    st = 1, y = yb - hh * (1.0f - (1.0f - (x - xl) / (xa - xl)) * (1.0f - (x - xl) / (xa - xl)));
                else
                    st = 2, y = open ? yt : yb - hh * ease_exp((x - xa) / (xd - xa));
                if (y < yb - 1.0f)
                    cv_rect((int32_t)x, (int32_t)(y + 1.5f), 1, (int32_t)(yb - y - 1.0f), c565_mix(K_BG, KNOB_C[st], 40));
                dot_seg(px, py, x, y, 1.3f, KNOB_C[st]);
                px = x, py = y;
            }
        }
        cv_linef(x0, yb + 0.5f, xe, yb + 0.5f, K_LINE, 1.0f);
        {                                            /* the handles: the lag's end, the attack's top, the decay's end;
                                                      * a dashed line down from each above the line */
            const float hx[3] = {xl, xa, xd}, hy[3] = {yb, yt, open ? yt : yb};
            for (int i = 0; i < 3; i++) {
                for (float y = hy[i] + 5.0f; y < yb; y += 5.0f)
                    cv_linef(hx[i], y, hx[i], y + 2.5f < yb ? y + 2.5f : yb, KNOB_C[i], 1.4f);
                cv_dotf(hx[i], hy[i], 4.5f, KNOB_C[i]);
            }
        }
        for (int i = 0; i < 3; i++) {                /* the names and values, a column each (as the knobs: 1 2 3) */
            int32_t cx = 31 + i * 59;
            text_c(cx, 89, &FONT_21, NM[i], KNOB_C[i]);   /* (MS: M too wide, 2026-11-27; under its value, 2026-12-13) */
            text_c(cx, 69, text_w(&FONT_21, k[i].val) <= 56 ? &FONT_21 : fit_face(k[i].val, 56), k[i].val, KNOB_C[i]);
        }
        keys_row(trk, 114);
        big_pass_end();
    }
}

/* a kit's Adjust (2026-12-02, after its Envelope card): the picked key's model (its name), random (a die), level (a
 * bar), each its knob's colour, the names and values under them, the keys under those */
/* the kit keys' models offered (2026-12-18): not the sample model nor the 909 cymbals, the factory bank's and the
 * installer's samples (old songs keep them, they still play) */
static int dm_hidden(int m) { return m == DM_SAMPLE || (m >= DM_909CH && m <= DM_909CRASH); }
static int dm_vis_n(void)
{
    int n = 0;
    for (int m = 0; m < NDM; m++)
        n += !dm_hidden(m);
    return n;
}
static int dm_vis(int i)                             /* the i-th model offered */
{
    for (int m = 0; m < NDM; m++)
        if (!dm_hidden(m) && i-- == 0)
            return m;
    return 0;
}
static int dm_vis_ix(int m)                          /* a model's place among them (a hidden one: the one before) */
{
    int i = -1;
    for (int k = 0; k <= m && k < NDM; k++)
        i += !dm_hidden(k);
    return i < 0 ? 0 : i;
}
static void inst_col(int32_t x, int32_t w, int32_t y0, int rows, int n, int sel, int cat, uint16_t c, const char *lab);
static void draw_kit_adjust_card(int trk)
{
    const int key = ui.dsound % DL_NSOUND;
    knob_t k[4];
    static const char *const NM[3] = {"model", "random", "level"};
    uint32_t h = hash_u(hash_u(2166136261u, 0xAD71u), (uint32_t)trk | (uint32_t)key << 4);
    page_knobs(k);
    h = hash_u(h, (uint32_t)MAIN_H);
    for (int i = 0; i < 3; i++)
        h = hash_s(h, k[i].val) ^ (uint32_t)k[i].num;
    h = keys_row_hash(trk, h);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* (2026-12-02) the model: a rolling list as Preset's; RANDOM: a
                                                      * large %, its number, its name; the level: a bar */
            const int m = proj.trk[trk].par[TP_DRUM(key, DP_MODEL)] % NDM;
            char rn[12];
            int q = 0;
            inst_col(4, 88, 0, 3, dm_vis_n(), dm_vis_ix(m), -2, KNOB_C[0], 0);   /* (the models offered) */
            text_c(48, 94, &FONT_19, "model", KNOB_C[0]);
            text_c(132, 14, &FONT_31, "%", KNOB_C[1]);   /* (lower, "random" level with "model", 2026-12-13) */
            for (const char *v = k[1].val; *v && *v != '%' && q < 11; v++)
                rn[q++] = *v;
            rn[q] = 0;
            text_c(132, 50, &FONT_21, rn, KNOB_C[1]);
            text_c(132, 94 + cap_y(0, 30, &FONT_19) - cap_y(0, 30, &FONT_21), &FONT_21, "random", KNOB_C[1]);
            {                                        /* the level: a bar filled as far */
                const int32_t bx = 174, bw = 52, by = 26, bh = 16, v = k[2].max > 0 ? k[2].num * (bw - 4) / k[2].max : 0;
                cv_round(bx, by, bw, bh, 7, c565_mix(K_BG, KNOB_C[2], 60));
                if (v > 0)
                    cv_round(bx + 2, by + 2, v, bh - 4, 5, KNOB_C[2]);
            }
        }
        {                                            /* the level's name and value */
            const char *v = k[2].val;
            text_c(200, 50, text_w(&FONT_21, v) <= 70 ? &FONT_21 : fit_face(v, 70), v, KNOB_C[2]);   /* (the value
                                                      * first, its name under it, level with "random", 2026-12-13) */
            text_c(200, 94 + cap_y(0, 30, &FONT_19) - cap_y(0, 30, &FONT_21), &FONT_21, NM[2], KNOB_C[2]);
        }
        keys_row(trk, 114);
        big_pass_end();
    }
}
/* ENV's Envelope on a sample kit (2026-11-27): the synth's card, shorter, the picked key's attack, decay, sustain,
 * release (its sample's; not set yet: the kit's own); the keys under it */
static void draw_ukit_env_card(int trk)
{
    uint8_t p[4];
    knob_t k[4];
    static const char *const NM[4] = {"attack", "decay", "sustain", "release"};
    ukit_env(trk, p);
    const int has = smp_ukit[ukit_of(trk) % SMP_NUKIT][ui.ukey % SMP_KITW] != 0;   /* (the curve only for a key with a
                                                      * sample, 2026-11-28) */
    uint32_t h = hash_u(hash_u(2166136261u, 0xE7C5u), (uint32_t)trk | (uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 |
                                                     (uint32_t)p[2] << 24);
    h = hash_u(h, (uint32_t)has);
    page_knobs(k);
    h = hash_u(h, (uint32_t)p[3] | (uint32_t)MAIN_H << 8);
    for (int i = 0; i < 4; i++)
        h = hash_s(h, k[i].val);
    h = keys_row_hash(trk, h);
    if (!big_begin(h))
        return;
    const float x0 = 18.0f, w = 204.0f, yt = 12.0f, yb = 64.0f, hh = yb - yt;
    const float a = 4.0f + (float)p[0] * 56.0f / 127.0f, d = 4.0f + (float)p[1] * 56.0f / 127.0f;
    const float sl = (float)p[2] / 127.0f, r = 4.0f + (float)p[3] * 56.0f / 127.0f;
    const float xa = x0 + a, xd = xa + d, xs = x0 + w - r, xe = x0 + w, ys = yb - hh * sl;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        if (has) {
            float px = x0, py = yb;
            for (float x = x0 + 1.0f; x <= xe + 0.5f; x += 1.0f) {
                float y;
                int st;
                if (x <= xa)
                    st = 0, y = yb - hh * (1.0f - (1.0f - (x - x0) / a) * (1.0f - (x - x0) / a));
                else if (x <= xd)
                    st = 1, y = yb - hh * (sl + (1.0f - sl) * ease_exp((x - xa) / d));
                else if (x <= xs)
                    st = 2, y = ys;
                else
                    st = 3, y = yb - hh * sl * ease_exp((x - xs) / r);
                if (y < yb - 1.0f)
                    cv_rect((int32_t)x, (int32_t)(y + 1.5f), 1, (int32_t)(yb - y - 1.0f), c565_mix(K_BG, KNOB_C[st], 40));
                dot_seg(px, py, x, y, 1.3f, KNOB_C[st]);
                px = x, py = y;
            }
        }
        cv_linef(x0, yb + 0.5f, xe, yb + 0.5f, K_LINE, 1.0f);
        if (has) {                                   /* (the handles too: only a key with a sample) */
            const float hx[4] = {xa, xd, (xd + xs) * 0.5f, xs}, hy[4] = {yt, ys, ys, ys};
            for (int i = 0; i < 4; i++) {
                for (float y = hy[i] + 5.0f; y < yb; y += 5.0f)
                    cv_linef(hx[i], y, hx[i], y + 2.5f < yb ? y + 2.5f : yb, KNOB_C[i], 1.4f);
                cv_dotf(hx[i], hy[i], 4.5f, KNOB_C[i]);
                if (i == 2)
                    cv_dotf(hx[i], hy[i], 2.0f, K_BG);
            }
        }
        for (int i = 0; i < 4 && has; i++) {        /* (an empty key: no words either, 2026-11-28) */
            int32_t cx = 31 + i * 59;
            text_c(cx, 90, &FONT_19, NM[i], KNOB_C[i]);   /* (19, as an instrument's Envelope, 2026-11-27; under its
                                                      * value, 2026-12-13) */
            text_c(cx, 70, text_w(&FONT_19, k[i].val) <= 56 ? &FONT_19 : fit_face(k[i].val, 56), k[i].val, KNOB_C[i]);
        }
        keys_row(trk, 126);                          /* (as low as Filter's, 2026-12-18) */
        big_pass_end();
    }
}

static void cv_poly(const float *p, int n, uint16_t c);
static void bent_key(int32_t x, int32_t y, int32_t w, int32_t h, float bend, uint16_t c);
/* a sample kit's Kit and Sample Parameters as cards (2026-12-18, the user): all the FM-1's keys on top, the white ones
 * filled as Tuning's, the black ones narrow bars (they hold no sample); the key picked framed thick in black, filled in
 * KNOB 1's colour and far wider, its neighbours squeezed, so its sample's name reads. Kit: under the keys RECORDED and
 * PITCH TO, each a staff with its note; Sample Parameters: the sample's waveform with its start and end, the mode a
 * picture, the level a loudspeaker */
static int ukit_card(int p)
{
    const int t = sel_trk();
    return (p == P_SUB || p == P_ENGINE) && t < NTRK && !is_aux(t) && ukit_of(t) >= 0;
}
static void ukit_keys(int trk, int32_t ky, int32_t kh)
{
    const uint8_t *K = smp_ukit[ukit_of(trk) % SMP_NUKIT];
    const int sel = ui.ukey % SMP_KITW;
    static const uint8_t BLK[7] = {1, 1, 1, 0, 1, 1, 0};   /* (from F: a black key after F, G, A, C, D) */
    float wt[SMP_KITW], sum = 0.0f, xs[SMP_KITW + 1];
    const int32_t bh = kh * 9 / 20;
    for (int i = 0; i < SMP_KITW; i++) {
        const int d = i > sel ? i - sel : sel - i;
        wt[i] = d == 0 ? 2.2f : d == 1 ? 1.4f : 1.0f;   /* (Kit as wide as Sample Parameters, 2026-12-18) */   /* (Sample Parameters: the
                                                      * picked key less wide, its name upright, 2026-12-18) */
        sum += wt[i];
    }
    xs[0] = 6.0f;
    for (int i = 0; i < SMP_KITW; i++)
        xs[i + 1] = xs[i] + wt[i] * 228.0f / sum;
    for (int i = 0; i < SMP_KITW; i++) {             /* the white keys */
        const int32_t x = (int32_t)(xs[i] + 0.5f), w = (int32_t)(xs[i + 1] + 0.5f) - x;
        const int s = K[i];
        if (i == sel) {
            cv_round(x, ky, w, kh, 5, K_TEXT);       /* (framed thick, filled in KNOB 1's colour on Kit, where KNOB 1
                                                      * picks its sample; elsewhere dark: no knob's, 2026-12-18) */
            cv_round(x + 3, ky + 3, w - 6, kh - 6, 3, ui.page == P_SUB ? KNOB_C[0] : c565_mix(K_TEXT, K_BG, 60));
            if (s >= 1 && s <= smp_slots()) {
                const char *nm = smp_name(s - 1);
                const felucca_font_t *f = fit_big(nm, kh - 12);   /* (upright as the others, as large as the key
                                                      * lets it, 2026-12-18) */
                while (f->h > w - 8 && f != &FONT_12)
                    f = f == &FONT_31 ? &FONT_23 : f == &FONT_23 ? &FONT_21 : f == &FONT_21 ? &FONT_20 : f == &FONT_20 ? &FONT_18 : f == &FONT_18 ? &FONT_15 : &FONT_12;
                text_up(x + w / 2 - 1, ky + kh - 6, f, nm, kh - 12, K_BG);
            }
            continue;
        }
        bent_key(x, ky, w, kh, 0.0f, K_BG);
        bent_key(x + 1, ky, w - 2, kh, 0.0f, s ? K_PANEL : c565_mix(K_BG, K_PANEL, 110));
        if (s >= 1 && s <= smp_slots() && w - 2 >= 8)
            text_up(x + w / 2 - 1, ky + kh - 4, &FONT_12, smp_name(s - 1), kh - 8, K_TEXT);   /* (the whole name:
                                                      * the black bars sit at the seams, "rec" alone before, 2026-12-18) */
    }
    for (int i = 0; i + 1 < SMP_KITW; i++)           /* the black keys: narrow bars at the seams */
        if (BLK[i % 7]) {
            const int32_t x = (int32_t)(xs[i + 1] + 0.5f) - 3;
            cv_round(x - 1, ky, 8, bh + 1, 2, K_BG);
            cv_round(x, ky, 6, bh, 2, SKEUO ? RGB(84, 64, 46) : K_LINE);
        }
}
static void comic_clef_in(float x, float y, float sc, uint16_t INK, int gleam);
static void ukit_staff(float cx, float top, int note, uint16_t c)   /* a treble stave (2026-12-18: as real ones),
                                                      * the note where it sits: E4 the bottom line, ledger lines out of
                                                      * it; past two of them an octave sign (8va / 8vb, 15ma / 15mb) */
{
    static const uint8_t DEG[12] = {0, 0, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6};
    static const int8_t ACC[12] = {0, 1, 0, -1, 0, 0, 1, 0, -1, 0, -1, 0};
    const float sp = 7.0f, w = 80.0f, x0 = cx - w / 2, yb = top + 4.0f * sp;
    const uint16_t lc = c565_mix(K_BG, K_DIM, 170);
    const int n = ((note % 12) + 12) % 12, oct = note / 12 - 1;
    const int pos = (DEG[n] + 4) % 7 + 1;        /* (steps over the bottom line, E: F the first space ... E the top
                                                  * space; the next F from below again, every octave alike: no
                                                  * ledger lines, no octave signs, the user 2026-12-18) */
    (void)oct;
    {
        const float y = yb - (float)pos * sp * 0.5f, x = cx + 10.0f;
        for (int l = 0; l < 5; l++)
            cv_linef(x0, yb - (float)l * sp, x0 + w, yb - (float)l * sp, lc, 1.2f);
        comic_clef_in(x0 + 10.0f, yb - sp, 0.62f, lc, 0);   /* (its G line: the second from below) */
        for (int i = 0; i <= 20; i++) {              /* the head: a slanted oval, filled */
            const float a = (float)i / 20.0f;
            cv_linef(x - 5.0f * fm_sin_turns(0.25f + a * 0.5f) - 1.2f * fm_sin_turns(a * 0.5f), y - 3.4f * fm_sin_turns(a * 0.5f) + 1.5f * fm_sin_turns(0.25f + a * 0.5f),
                     x + 5.0f * fm_sin_turns(0.25f + a * 0.5f) + 1.2f * fm_sin_turns(a * 0.5f), y + 3.4f * fm_sin_turns(a * 0.5f) - 1.5f * fm_sin_turns(0.25f + a * 0.5f), c, 1.6f);
        }
        /* (no stem: the head alone, the user 2026-12-18) */
        if (ACC[n] > 0) {                            /* a sharp */
            const float ax = x - 14.0f;
            cv_linef(ax - 1.6f, y - 7.0f, ax - 1.6f, y + 7.0f, c, 1.3f);
            cv_linef(ax + 1.6f, y - 8.0f, ax + 1.6f, y + 6.0f, c, 1.3f);
            cv_linef(ax - 4.0f, y - 1.5f, ax + 4.0f, y - 3.5f, c, 2.0f);
            cv_linef(ax - 4.0f, y + 3.5f, ax + 4.0f, y + 1.5f, c, 2.0f);
        } else if (ACC[n] < 0) {                     /* a flat */
            const float ax = x - 13.0f;
            cv_linef(ax - 2.5f, y - 11.0f, ax - 2.5f, y + 4.0f, c, 1.5f);
            for (int i = 0; i <= 10; i++) {
                const float a = (float)i / 10.0f;
                cv_dotf(ax - 2.5f + 4.5f * fm_sin_turns(a * 0.5f), y + 0.5f + 3.5f * (a - 0.5f) * 2.0f * (1.0f - a) + 3.5f * a - 1.5f, 0.9f, c);
            }
        }
    }
}
static void ukit_mode_pic(float cx, float cy, float s, int m, uint16_t c)   /* one-shot, loop, reverse, ping-pong,
                                                  * warp; s its size (back in MODE's frame, the user 2026-12-19) */
{
    const float w = 50.0f * s, x0 = cx - w / 2, x1 = cx + w / 2;
    if (m == SM_LOOP) {                              /* a circle, its arrow round it */
        const float r = 14.0f * s;
        float px = cx + r, py = cy;
        for (int i = 1; i <= 30; i++) {
            const float a = 0.8f * (float)i / 30.0f, x = cx + r * fm_sin_turns(0.25f + a), y = cy - r * fm_sin_turns(a);
            cv_linef(px, py, x, y, c, 3.0f * s);
            px = x, py = y;
        }
        {
            const float hx = cx + r * fm_sin_turns(0.25f + 0.8f), hy = cy - r * fm_sin_turns(0.8f);
            const float hd[6] = {hx + 7.0f * s, hy + 1.0f * s, hx - 3.0f * s, hy - 6.0f * s, hx - 2.0f * s, hy + 6.0f * s};
            cv_poly(hd, 3, c);
        }
        return;
    }
    cv_linef(x0 + 4.0f * s, cy, x1 - 4.0f * s, cy, c, 3.0f * s);
    if (m == SM_ONESHOT || m == SM_STEADY || m == SM_PINGPONG) {   /* the head right */
        const float hd[6] = {x1 + 2.0f * s, cy, x1 - 10.0f * s, cy - 7.0f * s, x1 - 10.0f * s, cy + 7.0f * s};
        cv_poly(hd, 3, c);
    }
    if (m == SM_REVERSE || m == SM_PINGPONG) {       /* the head left */
        const float hd[6] = {x0 - 2.0f * s, cy, x0 + 10.0f * s, cy - 7.0f * s, x0 + 10.0f * s, cy + 7.0f * s};
        cv_poly(hd, 3, c);
    }
    if (m == SM_ONESHOT)                             /* once: a stop at the end */
        cv_linef(x1 + 4.0f * s, cy - 9.0f * s, x1 + 4.0f * s, cy + 9.0f * s, c, 3.0f * s);
    if (m == SM_STEADY)                              /* the same speed: even ticks */
        for (int i = 0; i < 4; i++)
            cv_linef(x0 + 6.0f * s + (float)i * 10.0f * s, cy + 6.0f * s, x0 + 6.0f * s + (float)i * 10.0f * s, cy + 11.0f * s, c, 2.0f * s);
}
static void ukit_speaker(float cx, float cy, float lv, uint16_t c)   /* a loudspeaker, its waves as loud as the level */
{
    const float body[8] = {cx - 22.0f, cy - 6.0f, cx - 14.0f, cy - 6.0f, cx - 14.0f, cy + 6.0f, cx - 22.0f, cy + 6.0f};
    const float cone[8] = {cx - 14.0f, cy - 6.0f, cx - 3.0f, cy - 15.0f, cx - 3.0f, cy + 15.0f, cx - 14.0f, cy + 6.0f};
    const int n = lv <= 0.01f ? 0 : 1 + (int)(lv * 2.99f);
    cv_poly(body, 4, c);
    cv_poly(cone, 4, c);
    for (int k = 0; k < 3; k++) {
        const float r = 7.0f + (float)k * 7.0f;
        const uint16_t wc = k < n ? c : c565_mix(K_BG, c, 70);
        float px = 0.0f, py = 0.0f;
        for (int i = 0; i <= 12; i++) {
            const float a = -0.11f + 0.22f * (float)i / 12.0f, x = cx + r * fm_sin_turns(0.25f + a), y = cy + r * fm_sin_turns(a);
            if (i)
                cv_linef(px, py, x, y, wc, 2.6f);
            px = x, py = y;
        }
    }
    if (!n) {                                        /* silent: struck through */
        cv_linef(cx + 2.0f, cy - 8.0f, cx + 16.0f, cy + 8.0f, c, 2.6f);
        cv_linef(cx + 2.0f, cy + 8.0f, cx + 16.0f, cy - 8.0f, c, 2.6f);
    }
}
static void draw_ukit_card(int trk)
{
    const int kit = ui.page == P_SUB, w = ui.ukey % SMP_KITW, s = smp_ukit[ukit_of(trk) % SMP_NUKIT][w];
    const smp_t *sm = s >= 1 && s <= smp_slots() ? smp_get(s - 1) : 0;
    const uint8_t *us = s >= 1 && s <= SMP_NSET ? smp_uset[s - 1] : 0;
    const int r = us && us[US_ROOT] ? us[US_ROOT] : sm ? sm->root : 60, pt = us && us[US_PT] ? us[US_PT] : r;
    const uint8_t *kk = smp_kkey[ukit_of(trk) % SMP_NUKIT][w];   /* (the key's own slice, 2026-12-18) */
    const int st = kk[2] ? kk[0] : us && us[US_ROOT] ? us[US_START] : 0, ln = kk[2] ? kk[1] : us && us[US_ROOT] ? us[US_LEN] : 127;
    const int md = kk[2] ? (kk[2] - 1) % NSM : us && us[US_ROOT] ? us[US_MODE] % NSM : 0, lv = us ? 127 - us[US_LV] : 127;
    uint32_t h = hash_u(hash_u(2166136261u, 0x0C4Du), (uint32_t)kit | (uint32_t)w << 4 | (uint32_t)s << 8);
    h = hash_u(h, (uint32_t)r | (uint32_t)pt << 8 | (uint32_t)st << 16 | (uint32_t)ln << 24);
    h = hash_u(h, (uint32_t)md | (uint32_t)lv << 8 | (uint32_t)MAIN_H << 16);
    h = keys_row_hash(trk, h);
    if (sm)
        h = hash_u(h, (uint32_t)smp_user_count() << 16 ^ smp_user_bytes());
    const int pp = !kit && sm ? engine_smp_pos(trk, s - 1) : -1;   /* (the playhead while it sounds, 2026-12-18) */
    const int32_t px = pp >= 0 && sm->n ? (int32_t)((float)pp * 200.0f / (float)sm->n) : -1;
    h = hash_u(h, (uint32_t)(px + 1));
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        ukit_keys(trk, 8, 56);
        if (kit && sm) {                             /* RECORDED (KNOB 2), PITCH TO (KNOB 3): a staff each, under it
                                                      * the name, then the note large (2026-12-18) */
            static const char *const LB[2] = {"RECORDED:", "PITCH TO:"};
            char t[2][8];
            const felucca_font_t *f = fit_big(LB[0], 108), *g = fit_big(LB[1], 108), *nf = &FONT_31;
            if (g->h < f->h)
                f = g;
            if (f == &FONT_31)
                f = &FONT_23;
            for (int i = 0; i < 2; i++) {
                t[i][0] = 0;
                note_name(i ? pt : r, t[i]);
            }
            for (int i = 0; i < 2; i++) {
                const int32_t cx = 63 + i * 114;
                ukit_staff((float)cx, 82.0f, i ? pt : r, KNOB_C[1 + i]);
                text_c(cx, 128, f, LB[i], KNOB_C[1 + i]);
                text_c(cx, 128 + f->h, nf, t[i], KNOB_C[1 + i]);
            }
        } else if (!kit && sm) {                     /* the waveform, START (KNOB 1) and END (KNOB 2) on it; the mode,
                                                      * the level under it */
            const int32_t x0 = 20, ww = 200, wy = 138, wh = 36, cy = wy + wh / 2;   /* (under the mode and the level,
                                                      * 2026-12-18) */
            const float n = (float)sm->n, s0 = (float)st * (1.0f / 127.0f) * (st >= 126 ? 0.99f : 1.0f) * n;
            float s1 = s0 + (n - s0) * (float)ln * (1.0f / 127.0f);
            int32_t xa, xb;
            if (s1 < s0 + 32.0f)
                s1 = s0 + 32.0f;
            xa = (int32_t)(s0 * (float)ww / n);
            xb = (int32_t)(s1 * (float)ww / n);
            smp_columns(s - 1, sm, ww);
            cv_rect(x0, cy, ww, 1, K_LINE);
            for (int32_t x = 0; x < ww; x++) {
                int32_t yl = cy - smp_col_hi[x] * (wh / 2 - 1) / 127, yh = cy - smp_col_lo[x] * (wh / 2 - 1) / 127;
                cv_rect(x0 + x, yl, 1, yh - yl + 1, x >= xa && x < xb ? K_TEXT : K_FAINT);
            }
            for (int e = 0; e < 2; e++) {            /* as the Sample Recorder's: a line and a ring on it */
                const float x = (float)(x0 + (e ? xb : xa)) + 0.5f;
                cv_linef(x, (float)(wy - 2), x, (float)(wy + wh + 2), KNOB_C[2 + e], 2.0f);   /* (START KNOB 3, END
                                                      * KNOB 4, 2026-12-18) */
                cv_dotf(x, (float)(wy - 7), 5.5f, KNOB_C[2 + e]);
                cv_dotf(x, (float)(wy - 7), 2.6f, K_BG);
            }
            if (px >= 0 && px < ww)                  /* (the playhead: dark, past the waveform, as the Sample Recorder's) */
                cv_rect(x0 + px - 1, wy - 4, 3, wh + 8, K_TEXT);
            {
                static const char *const MN[NSM] = {"one-shot", "loop", "reverse", "ping-pong", "warp"};
                const int32_t lx0 = 6, lx1 = 182, cx = (lx0 + lx1) / 2, fy = 70, fh = 32, gap = 12;
                const uint16_t c = KNOB_C[0], cf = c565_mix(K_BG, c, 120);
                const int32_t tw = text_w(&FONT_23, MN[md]), pw = 44, cw = pw + 6 + tw + 16;   /* MODE as Preset's list,
                                                      * across (the user 2026-12-18/19): the pick framed in the middle,
                                                      * its picture left of its name, the others in a row on both sides,
                                                      * cut off at the strip's ends (loom_cx0/1) */
                cv_frame(cx - cw / 2, fy, cw, fh, 6, c, K_BG);
                ukit_mode_pic((float)(cx - cw / 2 + 8 + pw / 2), (float)fy + (float)fh * 0.5f - 1.0f, 0.72f, md, c);
                cv_text(cx - cw / 2 + 8 + pw + 6, cap_y(fy, fh - 1, &FONT_23), &FONT_23, MN[md], c);
                loom_cx0 = lx0, loom_cx1 = lx1, ga_pic = 1;   /* (cut off on purpose: not for the layout check) */
                for (int d = -1; d <= 1; d += 2) {
                    int32_t x = d < 0 ? cx - cw / 2 - gap : cx + cw / 2 + gap;
                    for (int i = md + d; i >= 0 && i < NSM; i += d) {
                        const int32_t w = text_w(&FONT_20, MN[i]);
                        if (d < 0)
                            x -= w;
                        if (x + w > lx0 && x < lx1)
                            cv_text(x, cap_y(fy, fh - 1, &FONT_20), &FONT_20, MN[i], cf);
                        x = d < 0 ? x - gap : x + w + gap;
                    }
                }
                loom_cx0 = 0, loom_cx1 = 1 << 20, ga_pic = 0;
                ukit_speaker(210.0f, 86.0f, (float)lv / 127.0f, KNOB_C[1]);   /* (LEVEL KNOB 2) */
            }
        }                                            /* (no "empty" under the keys, 2026-12-18) */
        big_pass_end();
    }
}
static void cv_poly(const float *p, int n, uint16_t c);
/* EDIT's Instrument (2026-11-27): two rolling lists, CATEGORY (KNOB 1's colour) left, its sounds (KNOB 2's) right, the
 * one picked framed, all in M, the others faint; a drum kit: four rows, its keys under them */
static void inst_col(int32_t x, int32_t w, int32_t y0, int rows, int n, int sel, int cat, uint16_t c, const char *lab)
{
    const int32_t rh = 28, sh = 36, mid = rows / 2;  /* (the picked one's row taller: L's tails in it) */
    const uint16_t cf = c565_mix(K_BG, c, 120);
    int32_t y = y0;
    for (int r = 0; r < rows; r++) {                 /* the frame stays in the middle, the names roll by it */
        const int i = sel - mid + r, on = r == mid;
        const int32_t h = on ? sh : rh;
        if (i >= 0 && i < n) {
            const char *nm = cat == -2 ? DM_NAME[dm_vis(i)] : cat < 0 ? CAT_NAME[i] : tc(cat_label(cat, i));   /* (-2: a kit key's
                                                      * models, 2026-12-02) */
            const felucca_font_t *f = text_w(&FONT_23, nm) <= w - 6 ? &FONT_23 : text_w(&FONT_21, nm) <= w - 6 ? &FONT_21 :
                                      &FONT_20;      /* (all in M, the user 2026-11-27; a capitalised name too wide:
                                                      * a step smaller, 2026-12-18) */
            int32_t tw = text_w(f, nm);
            tw = tw > w - 6 ? w - 6 : tw;
            if (on)
                cv_frame(x, y, w, h - 2, 6, c, K_BG);
            text_fit(x + (w - tw) / 2, cap_y(y, h - 1, f), f, nm, w - 6, on ? c : cf);
        }
        y += h;
    }
    if (lab) {                                       /* the knob's name under its list (CATEGORY: off the frame) */
        const int32_t lw = text_w(&FONT_23, lab), cx = x + w / 2 - lw / 2 < 6 ? 6 + lw / 2 : x + w / 2;
        text_c(cx, y + 6, &FONT_23, lab, c);
    }
}
static void act_bin(float cx, float cy, float sc, uint16_t c);
static void pic_bin_fill(float cx, float cy, float sc, float f, uint16_t c)   /* the bin faint, filled from below by f */
{
    const int32_t y0 = cv_y0, top = (int32_t)(cy - 28.0f * sc), bot = (int32_t)(cy + 28.0f * sc);
    const int32_t lvl = bot - (int32_t)(f * (float)(bot - top) + 0.5f);
    act_bin(cx, cy, sc, c565_mix(K_BG, c, 70));
    if (f <= 0.0f)
        return;
    if (lvl + cv_oy > cv_y0)                         /* (the rows under the level only) */
        cv_y0 = lvl + cv_oy;
    if (cv_y0 < cv_y1)
        act_bin(cx, cy, sc, c);
    cv_y0 = y0;
}
static void draw_inst(void)
{
    const int trk = sel_trk();
    int it, c = cat_now(trk, &it);
    const int n = cat_n(c), drum = 0, rows = 5;
    if (it < 0 && n > 0)                             /* (the sound not in the list: its first picked, 2026-12-04) */
        it = 0;     /* (a kit's keys: on Combination since 2026-11-27) */
    uint32_t h = hash_u(hash_u(2166136261u, 0x1A58u), (uint32_t)c | (uint32_t)(it + 1) << 8 | (uint32_t)n << 16);
    const float bp = bin_pulse();
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)trk << 12 | (uint32_t)drum << 20);
    h = hash_u(h, (uint32_t)bin_fill | (uint32_t)(bp * 100.0f) << 8);
    for (int i = 0; i < n && i < 64; i++)
        h = hash_s(h, cat_label(c, i));
    if (drum)
        h = keys_row_hash(trk, h);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        const int32_t y0 = 3;                        /* (measured: the card's margins even) */
        big_pass_begin(pass);
        inst_col(6, 92, y0, rows, NCAT, c, -1, KNOB_C[0], "CATEGORY");
        const int bin = c == CAT_FAV || c == CAT_SAMPLER;   /* (Favorites, Sampler: the bin, 2026-11-27) */
        inst_col(103, 131, y0, bin ? rows - 2 : rows, n, it, c, KNOB_C[1], bin ? 0 : "PRESET");   /* (the bin two rows high:
                                                      * a row given for it, the user 2026-12-18) */
        if (bin)                                     /* (its name where the others have it: the bin in the last row) */
            text_c(103 + 131 / 2, y0 + 4 * 28 + 36 + 6, &FONT_23, "PRESET", KNOB_C[1]);
        if (bin && (n > 0 || bp > 0.0f))   /* Favorites: the bin (KNOB 3), filled turning; full: the one
                                                      * picked gone (2026-11-27) */
            pic_bin_fill(168.0f, (float)(y0 + 3 * 28 + 36), 0.84f * (bp > 0.0f ? bp : 1.0f), bp > 0.0f ? 1.0f : (float)bin_fill / (float)HEART_N,
                         KNOB_C[2]);
        if (drum)
            keys_row(trk, 124);
        big_pass_end();
    }
}
/* EDIT's Combination (2026-11-27): the preset's name left (marked "edited" once its engine or model moved), "=", the
 * engine (KNOB 1) and, under a plus, its model (KNOB 2), each its knob's name under it; an engine without one: "next
 * page" grey. Since 2026-11-27 the name in L (two lines if need be), a tall brace instead of the "=", the right half on
 * a tinted panel */
/* a heart (Combination's FAVORITE, 2026-11-27): its outline in c, filled from below by f (0 .. 1) */
static void pic_heart(float cx, float cy, float r, float f, uint16_t c)
{
    /* (2026-11-27: a line round it, as the other pictures: even, its shadow theirs; filled from below by f.
     * 2026-11-28: the line in dots (a line's segments left notches where they met, as Master EQ's curve once); the
     * fill row by row (smooth polygons were slow: the pulse jerked); full only at f = 1, its top to its foot) */
    enum { NH = 48 };
    float pt[2 * NH], y0 = 1e9f, y1 = -1e9f;
    for (int i = 0; i < NH; i++) {                   /* (the heart curve: 16 sin^3 t, 13 cos t - 5 cos 2t - ...) */
        const float t = FM_TWO_PI * (float)i / (float)NH, sn = fm_sinf(t), cs = fm_cosf(t);
        const float y = 13.0f * cs - 5.0f * fm_cosf(2.0f * t) - 2.0f * fm_cosf(3.0f * t) - fm_cosf(4.0f * t);
        pt[2 * i] = cx + r * sn * sn * sn;
        pt[2 * i + 1] = cy - r * (y + 2.5f) / 16.0f;  /* (its middle at cy) */
        y0 = pt[2 * i + 1] < y0 ? pt[2 * i + 1] : y0;
        y1 = pt[2 * i + 1] > y1 ? pt[2 * i + 1] : y1;
    }
    if (f > 0.0f)                                    /* the fill: each row under the level, its spans inside */
        for (int32_t y = (int32_t)(y1 - f * (y1 - y0)); y <= (int32_t)y1; y++) {
            float xs[8], yc = (float)y + 0.5f;
            int nx = 0;
            for (int i = 0; i < NH && nx < 8; i++) {
                const float ax = pt[2 * i], ay = pt[2 * i + 1], bx = pt[2 * ((i + 1) % NH)], by = pt[2 * ((i + 1) % NH) + 1];
                if ((ay > yc) != (by > yc))
                    xs[nx++] = ax + (yc - ay) * (bx - ax) / (by - ay);
            }
            for (int a = 1; a < nx; a++)             /* (a few: sorted by hand) */
                for (int b = a; b > 0 && xs[b - 1] > xs[b]; b--) {
                    float q = xs[b];
                    xs[b] = xs[b - 1], xs[b - 1] = q;
                }
            for (int a = 0; a + 1 < nx; a += 2)
                cv_rect((int32_t)(xs[a] + 0.5f), y, (int32_t)(xs[a + 1] + 0.5f) - (int32_t)(xs[a] + 0.5f), 1, c);
        }
    for (int i = 0; i < NH; i++) {
        const int j = (i + 1) % NH;
        dot_seg(pt[2 * i], pt[2 * i + 1], pt[2 * j], pt[2 * j + 1], r > 12.0f ? 1.6f : 1.4f, c);
    }
}
/* a kit's Combination (2026-11-27): its name, a level brace opening down over its keys, the heart (FAVORITE, KNOB 3,
 * only edited) and the die (RANDOM, KNOB 4: the key played last) under them */
static void draw_refine_kit(int trk)
{
    const int ed = snd_edited >> trk & 1u;
    const char *nm = !proj.trk[trk].name[0] || name_eq_n("kit", proj.trk[trk].name) ? "Loom" : tc(snd_name(trk));
    const float pu = heart_pulse(trk);
    uint32_t h = hash_u(hash_u(2166136261u, 0x2EF3u),   /* (a new song's kit "kit": Loom's, as Preset says) */ (uint32_t)ed | (uint32_t)heart_fill << 4 | (uint32_t)trk << 12);
    const float dp = dice_pulse();
    h = hash_u(h, (uint32_t)(pu * 100.0f) | (uint32_t)(dp * 100.0f) << 10 | (uint32_t)dice_fill << 20);
    h = keys_row_hash(trk, hash_s(hash_u(h, (uint32_t)MAIN_H), nm));
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        const int32_t ky = 59, kh = 66;   /* (measured: top and bottom even) */
        big_pass_begin(pass);
        text_c(120, cap_y(11, 28, &FONT_31), &FONT_31, nm, K_TEXT);
        {                                            /* the brace: its tip up at the name, its arms over the keys */
            const float yt = 43.0f, ym = 48.0f, yb = 53.0f, x0 = 12.0f, x1 = 228.0f, xm = 120.0f, r = 7.0f;
            for (int side = 0; side < 2; side++) {
                const float sg = side ? 1.0f : -1.0f, xe = side ? x1 : x0, span = (xe - xm) * sg;
                float px = xe, py = yb;
                for (int s2 = 1; s2 <= 40; s2++) {
                    const float d = span * (1.0f - (float)s2 / 40.0f);   /* (how far from the tip) */
                    const float e = span - d;                            /* (how far from the end) */
                    float x = xm + sg * d, y;
                    if (e < r) {
                        const float a = e / r;
                        y = ym + (yb - ym) * (1.0f - a) * (1.0f - a);
                    } else if (d < r) {
                        const float a = (r - d) / r;
                        y = ym - (ym - yt) * a * a;
                    } else
                        y = ym;
                    cv_linef(px, py, x, y, K_DIM, 2.2f);
                    px = x, py = y;
                }
            }
        }
        keys_row_h(trk, ky, kh);
        if (ed || pu > 0.0f)
            pic_heart(84.0f, 154.0f, 13.0f * (pu > 0.0f ? pu : 1.0f), pu > 0.0f ? 1.0f : (float)heart_fill / (float)HEART_N,
                      KNOB_C[1]);
        if (dp > 0.0f)                               /* the die (RANDOM, KNOB 4): faint, filled from below as turned;
                                                      * full: rolled, it pulses (2026-12-15) */
            kp_dice(120.0f, 154.0f, 1.3f * dp, KNOB_C[3]);
        else {
            const int32_t y0 = cv_y0, top = 154 - 14, bot = 154 + 15;
            const int32_t lvl = bot - (bot - top) * (int32_t)dice_fill / HEART_N;
            kp_dice(120.0f, 154.0f, 1.3f, c565_mix(K_BG, KNOB_C[3], 90));
            if (dice_fill) {
                if (lvl + cv_oy > cv_y0)
                    cv_y0 = lvl + cv_oy;
                if (cv_y0 < cv_y1)
                    kp_dice(120.0f, 154.0f, 1.3f, KNOB_C[3]);
                cv_y0 = y0;
            }
        }
        big_pass_end();
    }
}
static void draw_refine(void)
{
    const int trk = sel_trk(), eg = proj.trk[trk].par[TP_ENGINE] % NENGINE, mp = model_param(eg);
    const int ed = trk < NTRK && (snd_edited >> trk & 1u);
    const char *nm = tc(snd_name(trk));
    knob_t k[4];
    if (is_drum(trk)) {
        draw_refine_kit(trk);
        return;
    }
    page_knobs(k);
    const int fav = trk < NTRK && (snd_fav >> trk & 1u);
    const float pu = heart_pulse(trk);
    uint32_t h = hash_u(hash_u(2166136261u, 0x2EF2u), (uint32_t)eg | (uint32_t)ed << 8 | (uint32_t)trk << 12 |
                                                     (uint32_t)heart_fill << 16 | (uint32_t)fav << 24);
    h = hash_u(h, (uint32_t)(pu * 100.0f));
    h = hash_s(hash_s(hash_u(h, (uint32_t)MAIN_H), nm), mp >= 0 ? k[0].val : "");   /* (the model: KNOB 1's since
                                                      * 2026-12-18; k[1] left it stale) */
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        /* the right half on a faintly tinted panel, a tall brace from the name around it (the user, 2026-11-27) */
        const int32_t cy = 92, px = 124, pw = 110, py = 7, ph = 170, bx = 129, bw = 100, bh = 40, lx = 2, lw = 98;
        big_pass_begin(pass);
        cv_frame(px, py, pw, ph, 10, c565_mix(K_BG, K_DIM, 70), c565_mix(K_BG, K_DIM, 34));
        {                                            /* the name in L, centred on the brace's tip (too wide: two
                                                      * lines, split where the longer is shortest; still too wide: M) */
            char l1[NAME_LEN + 6];
            const char *l2 = 0;
            int q = 0, best = -1;
            int32_t bwd = 9999;
            while (q < (int)sizeof l1 - 1 && nm[q])
                l1[q] = nm[q], q++;
            l1[q] = 0;
            if (text_w(&FONT_31, nm) > lw)
                for (q = 0; l1[q]; q++)
                    if (l1[q] == ' ') {
                        int32_t w1, w2;
                        l1[q] = 0;
                        w1 = text_w(&FONT_31, l1), w2 = text_w(&FONT_31, nm + q + 1);
                        l1[q] = ' ';
                        if ((w1 > w2 ? w1 : w2) < bwd)
                            bwd = w1 > w2 ? w1 : w2, best = q;
                    }
            if (best >= 0)
                l1[best] = 0, l2 = nm + best + 1;
            {
                const felucca_font_t *f1 = text_w(&FONT_31, l1) <= lw ? &FONT_31 : &FONT_23;
                const felucca_font_t *f2 = l2 && text_w(&FONT_31, l2) > lw ? &FONT_23 : &FONT_31;
                const int32_t lh = l2 ? 31 : 28, eh = 22, tot = (l2 ? 2 * lh : lh) + (ed || fav ? eh : 0);
                int32_t y = cy - tot / 2;
                text_fit(lx + lw / 2 - (text_w(f1, l1) < lw ? text_w(f1, l1) : lw) / 2, cap_y(y, lh, f1), f1, l1, lw,
                         K_TEXT);
                y += lh;
                if (l2) {
                    text_fit(lx + lw / 2 - (text_w(f2, l2) < lw ? text_w(f2, l2) : lw) / 2, cap_y(y, lh, f2), f2, l2,
                             lw, K_TEXT);
                    y += lh;
                }
                if (ed || fav)                       /* ("favorite" once saved, "edited" again once changed) */
                    text_c(lx + lw / 2, cap_y(y, eh, &FONT_23), &FONT_23, ed ? "edited" : "favorite", K_DIM);
                if (ed || pu > 0.0f)                 /* the heart under it, centred (FAVORITE, KNOB 3) */
                    pic_heart((float)(lx + lw / 2), (float)(y + eh + MAIN_H - 4) * 0.5f - 1.4f, 14.0f * (pu > 0.0f ? pu : 1.0f),
                              pu > 0.0f ? 1.0f : (float)heart_fill / (float)HEART_N, KNOB_C[1]);
            }
        }
        {                                            /* the brace "{": its tip at the name, its arms the panel's height */
            const float xl = 104.0f, xm = 111.0f, xr = 118.0f, t0 = (float)py + 2.0f, t1 = (float)(py + ph) - 3.0f;
            const float ym = (float)cy, r = 7.0f;
            float px0 = xr, py0 = t0;
            for (int s2 = 1; s2 <= 64; s2++) {
                const float u = (float)s2 / 64.0f;
                float x, y;
                const float hu = u < 0.5f ? u * 2.0f : (1.0f - u) * 2.0f;   /* 0 at an end, 1 at the tip */
                const float sg = u < 0.5f ? 1.0f : -1.0f, yb = u < 0.5f ? t0 : t1;
                const float span = ym - t0;                /* (the half's height) */
                const float d = hu * span;                 /* how far from the end */
                if (d < r) {                               /* the hook at the end: a quarter round */
                    const float a = d / r;
                    x = xm + (xr - xm) * (1.0f - a) * (1.0f - a);
                } else if (d > span - r) {                 /* the bend into the tip */
                    const float a = (d - (span - r)) / r;
                    x = xm - (xm - xl) * a * a;
                } else
                    x = xm;
                y = yb + sg * d;
                cv_linef(px0, py0, x, y, K_DIM, 2.2f);
                px0 = x, py0 = y;
            }
        }
        {                                            /* the engine, framed: no knob's colour, it is the preset's
                                                      * (2026-12-18: not turned here any more) */
            const char *en = tc(EG_NAME[eg]);
            const felucca_font_t *f = text_w(&FONT_23, en) <= bw - 10 ? &FONT_23 : &FONT_20;   /* (a step smaller,
                                                      * 2026-11-27) */
            cv_frame(bx, 9, bw, bh - 10, 6, K_DIM, K_BG);   /* (the column's gaps even, measured 2026-12-18) */   /* (6 px lower than the model's: room for "+ fixed
                                                      * params +" one over another, 2026-12-18) */
            text_c(bx + bw / 2, cap_y(9, bh - 10, f), f, en, K_TEXT);
            text_c(bx + bw / 2, 43, &FONT_23, "ENGINE", K_DIM);
        }
        {                                            /* "+ / fixed params / +" one over another (the user 2026-12-18):
                                                      * there is more to a preset than its engine and model, set and
                                                      * not turned */
            static const char *const FP = "fixed params";
            const felucca_font_t *f = fit_big(FP, pw - 4);   /* (the panel's whole width) */
            const float mx = (float)(bx + bw / 2);
            if (f->h > FONT_23.h)
                f = &FONT_23;
            for (int q = 0; q < 2; q++) {
                const float y = q ? 111.0f : 72.0f;
                cv_linef(mx - 5.5f, y, mx + 5.5f, y, K_DIM, 2.6f);
                cv_linef(mx, y - 5.5f, mx, y + 5.5f, K_DIM, 2.6f);
            }
            text_c(bx + bw / 2, cap_y(80, 24, f), f, FP, K_DIM);   /* (caps mid 91.5: between the plusses at 72 and 111, 2026-12-18) */
        }
        if (mp >= 0) {                               /* the model, framed in KNOB 1's colour (2026-12-18) */
            const felucca_font_t *f = text_w(&FONT_23, k[0].val) <= bw - 10 ? &FONT_23 : &FONT_20;
            cv_frame(bx, 122, bw, bh - 10, 6, KNOB_C[0], K_BG);
            text_fit(bx + bw / 2 - (text_w(f, k[0].val) < bw - 10 ? text_w(f, k[0].val) : bw - 10) / 2,
                     cap_y(122, bh - 10, f), f, k[0].val, bw - 10, KNOB_C[0]);
            text_c(bx + bw / 2, 156, &FONT_23, k[0].name, KNOB_C[0]);
        } else                                       /* none: grey, the next page's way */
            text_c(bx + bw / 2, cap_y(122, bh - 10, &FONT_23), &FONT_23, "next page", K_DIM);
        big_pass_end();
    }
}
/* EDIT's Pitch on a synth (2026-11-19: one card): five keyboards an octave each, rising like stairs, the one it plays
 * in KNOB 1's colour, a note on it; each its octave under it */
static void draw_pitch_card(int trk)
{
    int o = proj.trk[trk].par[TP_OCT] % 5;
    uint32_t h = hash_u(hash_u(2166136261u, 0x0D2u), (uint32_t)trk | (uint32_t)o << 4 | (uint32_t)MAIN_H << 8);
    static const char *const LAB[5] = {"-2", "-1", "0", "+1", "+2"};
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        for (int i = 0; i < 5; i++) {
            int32_t kx = 10 + i * 45, ky = 96 - i * 12, kh = 44 + i * 12, on = i == o;   /* (ky: +2's note to the labels
                                                      * centred in the card, measured 2026-11-27) */
            uint16_t wk = on ? KNOB_C[0] : K_PANEL2, ln = on ? K_TEXT : K_LINE;
            cv_round(kx - 1, ky - 1, 42, kh + 2, 4, ln);
            cv_round(kx, ky, 40, kh, 3, wk);
            for (int q = 1; q < 7; q++)              /* the white keys' gaps */
                cv_rect(kx + q * 40 / 7, ky + 2, 1, kh - 3, ln);
            for (int q = 0; q < 6; q++)              /* the black keys */
                if (q != 2)
                    cv_round(kx + (q + 1) * 40 / 7 - 2, ky, 5, kh * 3 / 5, 1, on ? K_TEXT : K_DIM);
            text_c(kx + 20, ky + kh + 6, &FONT_23, LAB[i], on ? KNOB_C[0] : K_FAINT);
            if (on) {                                /* the note on top: a head, a stem, a flag */
                float nx = (float)(kx + 16), ny = (float)(ky - 11);
                cv_dotf(nx, ny, 5.2f, KNOB_C[0]);
                cv_linef(nx + 4.6f, ny, nx + 4.6f, ny - 19.0f, KNOB_C[0], 2.2f);
                cv_linef(nx + 4.6f, ny - 19.0f, nx + 11.0f, ny - 12.0f, KNOB_C[0], 2.2f);
            }
        }
        big_pass_end();
    }
}
/* the Sub page: a sample's Loop page (the other engines' Sub pages hidden) */
static void draw_sub(void)
{
    int eg = proj.trk[sel_trk()].par[TP_ENGINE];
    (void)eg;                                    /* (knit's, rayon's, fm6's Sub hidden since 2026-12-15, their
                                                  * pictures gone 2026-12-18: the sample's Loop page only) */
    draw_engine();                               /* (the sample's loop page: the waveform, its loop marked) */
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
    if (!filter && env_card(ui.page)) {              /* (one card, 2026-11-19) */
        if (is_drum(trk))
            draw_kit_env_card(trk);
        else
            draw_env_card(trk);
        return;
    }
    h = hash_u(h, p[b + 3] | (uint32_t)drum << 8);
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
    cv_text(16, 16 + 84 + 3, &FONT_12, drum ? "every key: lag, attack, random, length"
                                              : filter ? "filter envelope" : "amp envelope", K_DIM);
    cv_blit(0, MAIN_Y);
}
/* ENV's Filter on a synth (2026-11-18): one card. KNOB 1 the low cut (TP_LOCUT: 20 Hz .. 5.1 kHz, its left end off),
 * KNOB 2 the high cut (the voice's low-pass, TP_CUT: 50 Hz .. 20 kHz, its right end off). The band that passes on a
 * frequency axis (20 Hz .. 20 kHz, log), each edge in its knob's colour, its kHz under it */
static float lc_hz(int v) { return 20.0f * fm_exp2f((float)v * (8.0f / 127.0f)); }
static float hc_hz(int v) { return 50.0f * fm_exp2f((float)v * (8.64385619f / 127.0f)); }
static int hc_off(const uint8_t *p) { return p[TP_FTYPE] % NFT == FT_DYNAMIC; }
static void hz_s(float hz, char *t)                  /* "80 Hz", "1.2 kHz", "12 kHz" */
{
    if (hz < 999.5f)
        s_cat(num_s((uint32_t)(hz + 0.5f), t), " Hz");
    else if (hz < 9950.0f) {
        uint32_t d = (uint32_t)(hz / 100.0f + 0.5f);
        char *e = num_s(d / 10u, t);
        *e++ = '.', *e++ = (char)('0' + d % 10u), *e = 0;
        s_cat(e, " kHz");
    } else
        s_cat(num_s((uint32_t)(hz / 1000.0f + 0.5f), t), " kHz");
}
static void draw_filter_card(int trk)
{
    /* (a kit, 2026-11-26: the same card, its drive, KNOB 3, a third column; 2026-11-27: the picked key's (DF_LH), a
     * sample kit's too (its sample's), the keys under it, the card shorter) */
    const uint8_t *p = par_now(trk), *kp = p + TP_DRUM(ui.dsound % DL_NSOUND, 0);   /* (as it plays now: a recorded
                                                      * move shown live, 2026-12-02) */
    const int kit = is_drum(trk), uk = !kit && ukit_of(trk) >= 0, keys = kit || uk, kon = kit && kp[DP_FTYPE] % NDF == DF_LH;
    int lo = kit ? (kon ? kp[DP_RES] : 0) : p[TP_LOCUT], hi = kit ? (kon ? kp[DP_CUT] : 127) : p[TP_CUT];
    int off = kit ? hi >= 127 : hc_off(p), dr = 0;   /* (a key's drive gone, 2026-12-02) */
    if (uk) {
        ukit_flt(trk, &lo, &hi);
        off = hi >= 127;
    }
    uint32_t h = hash_u(hash_u(2166136261u, 0xF17Eu), (uint32_t)trk | (uint32_t)lo << 4 | (uint32_t)hi << 12 | (uint32_t)off << 20);
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)dr << 12 | (uint32_t)kit << 20);
    h = keys_row_hash(trk, h);
    if (!big_begin(h))
        return;
    const float x0 = 22.0f, x1 = 218.0f, yt = keys ? 8.0f : 18.0f, yb = keys ? 48.0f : 100.0f;   /* (the axis: 20 Hz ..
                                                      * 20 kHz, ten octaves) */
#define FX_OF(hz) (x0 + (x1 - x0) * (fm_log2f((hz) / 20.0f) / 9.9657843f))
    float fl = lo ? (kit ? kit_lc_hz(lo) : lc_hz(lo)) : 20.0f, fh = off ? 20000.0f : kit ? kit_hc_hz(hi) : hc_hz(hi);
    float xl = FX_OF(fl), xh = FX_OF(fh);
    char tl[16], th[16];
    hz_s(fl, tl);                                    /* (no "off" at either end, 2026-11-18: 20 Hz, 20 kHz) */
    hz_s(fh, th);
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* the response: flat in the band, 12 dB an octave below the low
                                                      * cut, 24 above the high cut; its area tinted */
            const float top = yt + 6.0f, xm = (xl + xh) * 0.5f;   /* (as the Envelope's, 2026-11-20: each half its
                                                      * knob's colour, its area tinted so, the stroke in soft dots) */
            float px = x0, py = -1.0f;
            for (float x = x0; x <= x1; x += 1.0f) {
                float oct = (x - x0) / (x1 - x0) * 9.9657843f, hz = 20.0f * fm_exp2f(oct), db = 0.0f;
                if (lo && hz < fl)
                    db -= 12.0f * fm_log2f(fl / hz);
                if (!off && hz > fh)
                    db -= (kit ? 12.0f : 24.0f) * fm_log2f(hz / fh);   /* (a kit's: two one-poles) */
                float y = top - db * (yb - top) / 36.0f;
                y = y > yb ? yb : y;
                const uint16_t c = KNOB_C[x < xm ? 0 : 1];
                if (y < yb - 1.0f)
                    cv_rect((int32_t)x, (int32_t)(y + 1.5f), 1, (int32_t)(yb - y - 1.0f), c565_mix(K_BG, c, 40));
                if (py >= 0.0f)
                    dot_seg(px, py, x, y, 1.3f, c);
                px = x, py = y;
            }
            (void)px, (void)py;
        }
        cv_linef(x0, yb + 0.5f, x1, yb + 0.5f, K_LINE, 1.0f);   /* the axis, its ticks: 100 Hz, 1 kHz, 10 kHz */
        {
            static const float TK[3] = {100.0f, 1000.0f, 10000.0f};
            static const char *const TN[3] = {"100", "1k", "10k"};
            for (int i = 0; i < 3; i++) {
                float x = FX_OF(TK[i]);
                cv_linef(x, yb, x, yb + 4.0f, K_DIM, 1.0f);
                text_c((int32_t)x, (int32_t)yb + 4, &FONT_23, TN[i], K_DIM);   /* (M, 2026-11-27) */
            }
        }
        for (int e = 0; e < 2; e++) {                /* the two edges: a line, a handle, its name and value below */
            float x = e ? xh : xl;
            uint16_t c = KNOB_C[e];
            {
                for (float y = yt; y < yb; y += 5.0f)
                    cv_linef(x, y, x, y + 2.5f, c, 1.4f);
                cv_dotf(x, yt, 4.5f, c);
            }
        }
        {
            const int32_t ly = keys ? 84 : 136;
            /* KNOB 1: low cut (left), KNOB 2: high cut (right); a picture each: a slope rising (the low cut), falling */
            for (int e = 0; e < 2; e++) {
                const int32_t vy = kit ? ly - 8 : ly - 4, ny = kit ? ly + 12 : ly + 17;   /* (the value over the name
                                                      * and its picture, 2026-12-13) */
                float cx = e ? 172.0f : 68.0f, cy = (float)ny + (kit ? 10.0f : 12.0f);   /* (a kit's too: no drive, 2026-12-02) */
                uint16_t c = KNOB_C[e];
                const felucca_font_t *nf = kit ? &FONT_21 : &FONT_23;
                const float vx = cx;                 /* (the value's middle) */
                if (kit) {                           /* (a kit's: the picture and the name together over the value's
                                                      * middle, 2026-12-02: the picture 4..26 px from cx, the name 4 px
                                                      * from it on the other side) */
                    const float nw = (float)text_w(nf, e ? "high" : "low");
                    cx = vx + (e ? 1.0f : -1.0f) * (nw - 22.0f) * 0.5f;
                }
                if (e == 0) {
                    cv_linef(cx - 26.0f, cy + 6.0f, cx - 12.0f, cy - 5.0f, c, 2.2f);
                    cv_linef(cx - 12.0f, cy - 5.0f, cx - 4.0f, cy - 6.0f, c, 2.2f);
                } else {
                    cv_linef(cx + 4.0f, cy - 6.0f, cx + 12.0f, cy - 5.0f, c, 2.2f);
                    cv_linef(cx + 12.0f, cy - 5.0f, cx + 26.0f, cy + 6.0f, c, 2.2f);
                }
                if (kit) {
                    const float nw = (float)text_w(nf, e ? "high" : "low");
                    text_c((int32_t)(e ? cx - 4.0f - nw * 0.5f : cx + 4.0f + nw * 0.5f), ny, nf, e ? "high" : "low", c);
                } else
                    text_c((int32_t)cx + (e ? -18 : 18), ny, nf, e ? "high" : "low", c);   /* (a kit's: MS, M too close) */
                text_c((int32_t)vx, vy, nf, e ? th : tl, c);
            }
            if (kit && 0) {                          /* KNOB 3 the drive: a curve bent the more, its name, its value (gone,
                                                      * 2026-12-02) */
                const float cx = 196.0f, cy = (float)ly + 4.0f, b = 1.0f + 5.0f * (float)dr / 127.0f;
                const uint16_t c = KNOB_C[2];
                char dv[8];
                float px = 0.0f, py = 0.0f;
                for (int i = 0; i <= 12; i++) {      /* (x - x^3 / 3 bent by b, flat at its ends) */
                    float u = ((float)i / 6.0f - 1.0f), v = fm_clampf(u * b, -1.0f, 1.0f);
                    float x = cx - 27.0f + 11.0f * (u + 1.0f), y = cy - 6.0f * (1.5f * v - 0.5f * v * v * v);
                    if (i)
                        cv_linef(px, py, x, y, c, 2.2f);
                    px = x, py = y;
                }
                dv[0] = 0;
                s_cat(num_i(dr * 100 / 127, dv), " %");
                text_c((int32_t)cx + 18, ly - 8, &FONT_21, "drive", c);
                text_c((int32_t)cx, ly + 15, &FONT_21, dv, c);
            }
        }
        if (keys)
            keys_row(trk, ukit_of(trk) >= 0 ? 126 : 118);   /* (a sample kit's keys clear of low / high, 2026-12-18) */
        big_pass_end();
    }
#undef FX_OF
}
static void draw_filter(void)
{
    int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    int ft = p[TP_FTYPE] % NFT, cut = p[TP_CUT], res = p[TP_RES], dyn = ft == FT_DYNAMIC;
    uint32_t h = hash_u(hash_u(2166136261u, 0xF1u), (uint32_t)trk | (uint32_t)ft << 4 | (uint32_t)cut << 8 | (uint32_t)res << 16 |
                                          (uint32_t)p[TP_KTRK] << 24);
    int32_t x0 = 16, y0 = TWO_ROWS ? 4 : 12, w = 208, hh = TWO_ROWS ? MAIN_H - 24 : 84;   /* (two rows of knobs: the
                                                      * main band shorter) */
    int32_t fc = x0 + 10 + cut * (w - 20) / 127, py = -1;
    if (filter_card(ui.page) || kit_filter_card(ui.page)) {   /* (a kit's: the same card, 2026-11-26) */
        draw_filter_card(trk);
        return;
    }
    if (!begin_main(h))
        return;
    if (dyn && !is_drum(trk)) {                      /* a synth's filter off: no picture, no words but that
                                                      * (2026-11-16) */
        text_c(120, y0 + hh / 2 - 8, &FONT_15, "filter off", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    cv_rect(x0, y0 + hh, w, 1, K_LINE);
    if (is_drum(trk) && !dyn) {                      /* the kit's bus filter, switched off */
        cv_rect(x0, y0 + 22, w, 2, K_DIM);
        cv_text(x0, y0 + hh + 3, &FONT_12, "all keys: no bus filter, SELECT turns it on", K_DIM);
        cv_blit(0, MAIN_Y);
        return;
    }
    if (dyn) {                                       /* the kit's bus filter: low cut .. hi cut, the band that passes */
        int32_t lo = x0 + p[TP_CUT] * (w - 20) / 127, hi = x0 + 20 + p[TP_KTRK] * (w - 20) / 127;
        cv_round(lo, y0 + 10, hi > lo ? hi - lo : 2, hh - 10, 4, K_NOW_T);
        cv_rect(lo, y0 + 10, 2, hh - 10, K_NOW);
        cv_rect(hi, y0 + 10, 2, hh - 10, K_NOW);
        cv_text(x0, y0 + hh + 3, &FONT_12, "all keys: low cut, compression, drive, hi cut", K_DIM);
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
    cv_text(x0, y0 + hh + 3, &FONT_12, tp_info_par(TP_FTYPE, p)->names[ft], K_DIM);
    text_r(x0 + w, y0 + hh + 3, &FONT_12, p[TP_KTRK] ? "key tracking on" : "", K_DIM);
    cv_blit(0, MAIN_Y);
}
/* the instrument's character stage: its type, what it does, and a picture of it (synth.c char_picture: the
 * transfer curve, a crushed or ring-modulated wave, the tilt's response), dry dimmed behind */
/* the knob-coloured cards (2026-11-16): Master EQ, Global FX, as Tempo's: no knobs' row, each knob's picture in its
 * colour (KNOB_C), its value under it */
static void kc_value(int32_t cx, int32_t y, const char *val, const char *word, uint16_t c)
{
    text_c(cx, y, &FONT_15, val, c);
    if (word)
        text_c(cx, y + 17, &FONT_12, word, K_DIM);
}
static float kc_time(uint32_t *fr)                   /* seconds now; *fr the frame (30 a second) for the hash */
{
    uint32_t now = plat_ms();
    *fr = now / 33u;
    return (float)(now % 600000u) * 0.001f;
}
/* Master EQ: its curve, the three bands eased into each other, each band's stretch in its knob's colour (nothing
 * under it: the curve says it, 2026-11-16) */
static void draw_eq(void)
{
    const uint8_t *m = proj.master;
    static const uint8_t BAND[3] = {MS_EQ_LO, MS_EQ_MID, MS_EQ_HI};
    uint32_t h = hash_u(hash_u(2166136261u, 0xE9u), (uint32_t)MAIN_H << 24);
    for (int i = 0; i < 3; i++)
        h = hash_u(h, m[BAND[i]]);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        const float x0 = 20.0f, w = 200.0f, cy = (float)MAIN_H * 0.5f - 6.0f, hh = (float)MAIN_H * 0.5f - 30.0f;
        float px = 0.0f, py = 0.0f;
        big_pass_begin(pass);
        cv_linef(x0, cy, x0 + w, cy, K_LINE, 1.0f);  /* (flat: 0 dB) */
        for (int q = 1; q < 3; q++)                  /* (the bands' borders, faint) */
            cv_linef(x0 + w * (float)q / 3.0f, cy - hh, x0 + w * (float)q / 3.0f, cy + hh, c565_mix(K_BG, K_LINE, 120), 1.0f);
        for (int x = 0; x <= (int)w; x++) {
            float u = (float)x / w * 3.0f - 0.5f, tt, b, y;
            int i = u < 0.0f ? 0 : u >= 2.0f ? 2 : (int)u;
            tt = u - (float)i;
            tt = tt < 0.0f ? 0.0f : tt > 1.0f ? 1.0f : tt;
            tt = tt * tt * (3.0f - 2.0f * tt);
            b = (float)m[BAND[i]] + ((float)m[BAND[i < 2 ? i + 1 : 2]] - (float)m[BAND[i]]) * tt;
            y = cy - (b - 64.0f) * hh / 64.0f;
            if (x) {
                float uu = (float)x / w * 3.0f;      /* (its colour: the band it is in, blended) */
                int j = uu >= 3.0f ? 2 : (int)uu;
                float f = uu - (float)j - 0.5f;
                uint16_t c = KNOB_C[j];
                if (f > 0.3f && j < 2)
                    c = c565_mix(KNOB_C[j], KNOB_C[j + 1], (uint32_t)((f - 0.3f) / 0.4f * 128.0f));
                else if (f < -0.3f && j > 0)
                    c = c565_mix(KNOB_C[j], KNOB_C[j - 1], (uint32_t)((-0.3f - f) / 0.4f * 128.0f));
                dot_seg(px, py, x0 + (float)x, y, 2.25f, c);   /* (thicker, 2026-11-19; dots, no holes: 2026-11-20) */
            }
            px = x0 + (float)x, py = y;
        }
        for (int i = 0; i < 3; i++) {                /* the bands' names under it, each its knob's colour */
            static const char *const W[3] = {"low", "mid", "high"};
            text_c((int32_t)(x0 + w * ((float)i + 0.5f) / 3.0f), (int32_t)(cy + hh) - 2, &FONT_31, W[i], KNOB_C[i]);   /* (31: Background Noise's name, 2026-12-13) */   /* (Master out's
                                                      * face, 2026-11-20) */
        }
        big_pass_end();
    }
}
/* FX's Character: as it was (2026-11-16: back, the knobs' row with it) */
#define NCT_SHOWN 3
static const uint8_t CT_SHOWN[NCT_SHOWN] = {CT_OFF, CT_DRIVE, CT_FOLD};   /* (the types offered; crush, tape gone
                                                      * 2026-12-04) */
static const char *ct_nm(int ct, const uint8_t *par, char *num)   /* a character type's name (synth.c CTYPE_N) */
{
    char unit[8];
    num[0] = 0;
    tp_text_par(TP_CTYPE, ct, par, num, unit);
    return num;
}
static void knob1_switch(float morph, uint16_t sw_c);
static void draw_character(void)
{
    /* (2026-12-13: KNOB 1 on / off, off the card struck through as the Sequencer's; KNOB 2 drive / fold, a carousel
     * in its colour; KNOB 3 the amount: the picture in its colour, no words. The picture a sine through the stage as
     * it sounds (drive: its tops rounded flat; fold: folded back down), the dry sine faint, thick strokes) */
    int trk = inst_trk(), drum = is_drum(trk), on = ct_on(trk), kind = ct_kind(trk);
    const uint8_t *p = par_now(trk);
    const float mo = morph_step(&ct_morph, on);
    uint32_t h = hash_u(hash_u(2166136261u, 0xC5u), (uint32_t)trk | (uint32_t)kind << 4 | (uint32_t)p[TP_CAMT] << 8 |
                                                     (uint32_t)on << 16 | (uint32_t)(mo * 64.0f) << 17);
    h = hash_u(h, (uint32_t)drum | (uint32_t)MAIN_H << 4);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* the carousel: the kind large, the other faint */
            const uint16_t c = KNOB_C[1], dim = c565_mix(K_BG, c, 100);
            const char *nm = kind == CT_FOLD ? "fold" : "drive", *n2 = kind == CT_FOLD ? "drive" : "fold";
            const int32_t wm = text_w(&FONT_31, nm), wn = text_w(&FONT_23, n2);
            text_c(120, 10, &FONT_31, nm, c);         /* (8 lower: clear of the on frame, 2026-12-13) */
            cv_text(kind == CT_FOLD ? 120 - wm / 2 - 12 - wn : 120 + wm / 2 + 12, 17, &FONT_23, n2, dim);
        }
        {                                            /* the picture: a sine and a half through it */
            const int32_t x0 = 24, w = 192, cy = MAIN_H / 2 + 14, hh = 96;
            const uint16_t ink = KNOB_C[2], faint = c565_mix(K_BG, KNOB_C[2], 80);
            uint8_t wet[NTP_SOUND];
            float pdx = 0.0f, pdy = 0.0f, pwx = 0.0f, pwy = 0.0f;
            for (int32_t q = 0; q < NTP_SOUND; q++)
                wet[q] = p[q];
            wet[TP_CTYPE] = (uint8_t)kind, wet[TP_CMIX] = 127;
            cv_rect(x0, cy, w, 1, c565_mix(K_BG, K_LINE, 160));
            for (int32_t q = 0; q <= w; q += 2) {
                const float u = 0.95f * fm_sin_turns(1.5f * (float)q / (float)w);
                const float y = fm_clampf(char_picture(wet, u), -1.2f, 1.2f);
                const float x = (float)(x0 + q), dy = (float)cy - u * (float)(hh / 2) / 1.2f,
                            wy = (float)cy - y * (float)(hh / 2) / 1.2f;
                if (q)                               /* (the bold line alone: no faint dry one, 2026-12-13) */
                    dot_seg(pwx, pwy, x, wy, 2.8f, ink);   /* (bold, 2026-12-13) */
                (void)faint, (void)dy, (void)pdx, (void)pdy;
                pdx = x, pdy = dy, pwx = x, pwy = wy;
            }
        }
        knob1_switch(mo, KNOB_C[0]);                 /* (KNOB 1: on, framed; off, struck through, as Tuning's) */
        big_pass_end();
    }
}
/* FX Sends on a synth's tape (2026-11-16, the knobs' colours): "Tape III" over it, from its number two dashed arrows
 * swinging down to FX I (KNOB 1) and FX II (KNOB 2), each a bar filled as far as it sends; no pan (GLO's Mix has it) */
static void sends_arrow(float x0, float y0, float x1, float y1, uint16_t c)   /* from under the tape's number down,
                                                      * out and down into its bar: an S, dashed, a solid head */
{
    float c1x = x0, c1y = y0 + 20.0f, c2x = x1, c2y = y0 + 4.0f, px = x0, py = y0, dx = 0.0f, dy = 1.0f;
    for (int i = 1; i <= 30; i++) {
        float t = (float)i / 30.0f, u = 1.0f - t;
        float x = u * u * u * x0 + 3.0f * u * u * t * c1x + 3.0f * u * t * t * c2x + t * t * t * x1;
        float y = u * u * u * y0 + 3.0f * u * u * t * c1y + 3.0f * u * t * t * c2y + t * t * t * y1;
        if ((i / 3) & 1 || i > 27)                   /* (dashed) */
            cv_linef(px, py, x, y, c, 2.2f);
        dx = x - px, dy = y - py;
        px = x, py = y;
    }
    {
        float l = f_sqrt1(dx * dx + dy * dy);
        if (l > 0.001f)
            tool_solid_head(x1, y1, dx / l, dy / l, c);   /* (a filled triangle, as LOOP's) */
    }
}
static void draw_sends_big(int trk, const uint8_t *sv, uint32_t h)
{
    const char *tn = TRK_LABEL(trk);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        int32_t w1 = text_w(&FONT_23, "Tape") + 7, ph = 26, pw = tpill_w(&FONT_23, ph),   /* (M, 2026-11-27) */
                x = 120 - (w1 + pw) / 2;
        float nx = (float)(x + w1) + (float)pw * 0.5f, ny = 6.0f + (float)ph;
        big_pass_begin(pass);
        cv_text(x, cap_y(6, ph, &FONT_23), &FONT_23, "Tape", K_TEXT);   /* (half as large again, 2026-11-19) */
        tape_pill(x + w1, 6, pw, ph, &FONT_23, tn, PILL_DARK, K_BG);   /* (the tape's number as everywhere: its pill) */
        if (is_drum(trk)) {                          /* a kit: its keys, each its sends as two bars (FX I KNOB 2's
                                                      * colour, FX II KNOB 3's), the picked one (KNOB 1) in KNOB 1's */
            const uint8_t *p = par_now(trk);
            const int32_t pitch = 20, kw = 17, ky = 36, kh = 98, bz = kh * 2 / 5;
            int key = ui.dsound % DL_NSOUND;
            for (int k = 0; k < DL_NSOUND; k++) {
                int32_t x = 10 + k * pitch, on = k == key;
                int32_t b1 = p[TP_DRUM(k, DP_SEND1)] * (bz - 4) / 127, b2 = p[TP_DRUM(k, DP_SEND2)] * (bz - 4) / 127;
                cv_round(x, ky, kw, kh, 5, on ? KNOB_C[0] : eng_drum_hit[k] > 40 ? c565_mix(K_PANEL2, K_TEXT, 70) : K_PANEL2);
                text_up(x + kw / 2 - 1, ky + kh - bz - 3, &FONT_12, kit_key_nm(k, p[TP_DRUM(k, DP_MODEL)] % NDM), kh - bz - 8,
                        on ? RGB(255, 255, 255) : K_TEXT);
                cv_round(x + 3, ky + kh - 3 - (bz - 4), 5, bz - 4, 2, c565_mix(on ? KNOB_C[0] : K_PANEL2, K_BG, 120));
                cv_round(x + 9, ky + kh - 3 - (bz - 4), 5, bz - 4, 2, c565_mix(on ? KNOB_C[0] : K_PANEL2, K_BG, 120));
                if (b1 > 0)                          /* (round, as a synth's bars, 2026-11-16) */
                    cv_round(x + 3, ky + kh - 3 - b1, 5, b1, 2, KNOB_C[1]);
                if (b2 > 0)
                    cv_round(x + 9, ky + kh - 3 - b2, 5, b2, 2, KNOB_C[2]);
            }
            for (int i = 0; i < 2; i++) {            /* under them: FX I, FX II, the picked key's sends, their effects */
                int32_t cx = i ? 180 : 60;
                char t[24], *e = s_cat(t, i ? "FX II " : "FX I ");
                s_cat(num_i(p[TP_DRUM(key, DP_SEND1 + i)] * 100 / 127, e), "%");
                text_c(cx, 138, &FONT_23, t, KNOB_C[1 + i]);
                text_c(cx, 160, &FONT_21, fx_label(fx_pick_of(AUX_FX1 + i)), K_DIM);
            }
            big_pass_end();
            continue;
        }
        for (int i = 0; i < 2; i++) {
            const int32_t bx = i ? 154 : 62, bw = 20, top = 64, bh = 64;   /* (FX I 8 right, FX II 12 left: "100%" in M, 2026-11-27) */
            int32_t v = sv[i] * (bh - 4) / 127;
            uint16_t c = KNOB_C[i + 1];                /* (FX I KNOB 2, FX II KNOB 3) */
            char t[8];
            sends_arrow(nx + (i ? 7.0f : -7.0f), ny + 3.0f, (float)(bx + bw / 2), (float)top - 8.0f, c);
            cv_round(bx, top, bw, bh, 6, c565_mix(K_BG, c, 60));   /* (the bar's well, faint) */
            if (v > 0)
                cv_round(bx + 3, top + bh - 2 - v, bw - 6, v, 4, c);
            s_cat(num_i(sv[i] * 100 / 127, t), "%");
            {                                        /* (by the bar's top; in M kept clear of its name under it) */
                int32_t ty = top + bh - 2 - v - 6;
                ty = ty < top ? top : ty > top + bh - 20 ? top + bh - 20 : ty;
                cv_text(bx + bw + 6, ty, &FONT_23, t, c);
            }
            text_c(bx + bw / 2, top + bh + 4, &FONT_23, i ? "FX II" : "FX I", c);
            text_c(bx + bw / 2 < 60 ? 60 : bx + bw / 2 > 180 ? 180 : bx + bw / 2, top + bh + 27, &FONT_21, fx_label(fx_pick_of(AUX_FX1 + i)), K_DIM);
        }
        big_pass_end();
    }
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
    for (int k = 0; drum && k < DL_NSOUND; k++) {
        eng_drum_hit[k] = (uint8_t)(eng_drum_hit[k] > 10 ? eng_drum_hit[k] - 10 : 0);   /* (a sound hit: lit a moment,
                                                      * grey, 2026-11-20; the flash eases out) */
        h = hash_u(h, p[TP_DRUM(k, DP_SEND1)] | (uint32_t)p[TP_DRUM(k, DP_SEND2)] << 8 | (uint32_t)p[TP_DRUM(k, DP_MODEL)] << 16 |
                          (uint32_t)(eng_drum_hit[k] > 40) << 24);
    }
    if (MAIN_H > 120) {                              /* (the big card, no knobs' row, 2026-11-16; a kit's too) */
        draw_sends_big(trk, sv, hash_u(h, (uint32_t)MAIN_H));
        return;
    }
    if (!begin_main(h))
        return;
    {                                                /* the track's pill (its ink, its number), then the words, on
                                                      * one line (both centred on the pill's middle) */
        const char *tn = TRK_LABEL(trk);
        int32_t ph = 17, pw = tpill_w(&FONT_12, ph), x = 12, py = 6;
        s_cat(t, "Sends on tape");                   /* ("Sends on tape", then the tape's pill) */
        cv_text(x, cap_y(py, ph, &FONT_15B), &FONT_15B, t, K_TEXT);
        x += text_w(&FONT_15B, t) + 6;
        tape_pill(x, py, pw, ph, &FONT_12, tn, PILL_DARK, K_BG);
    }
    if (drum && !LARGE) {                            /* a kit: its eleven sounds as the keys (Instrument's), each with
                                                      * what it sends: FX I bright, FX II dim, from the key's foot */
        const int32_t pitch = 20, kw = 17, ky = 30, kh = MAIN_H - ky - 6, bz = kh * 2 / 5;
                                                     /* (no FX I / FX II legend: the knobs name them, 2026-11-16) */
        for (int k = 0; k < DL_NSOUND; k++) {
            int32_t x = 10 + k * pitch, on = k == key;
            int32_t b1 = p[TP_DRUM(k, DP_SEND1)] * (bz - 4) / 127, b2 = p[TP_DRUM(k, DP_SEND2)] * (bz - 4) / 127;
            cv_round(x, ky, kw, kh, 5, on ? K_TEXT : K_PANEL2);
            text_up(x + kw / 2 - 1, ky + kh - bz - 3, &FONT_12, kit_key_nm(k, p[TP_DRUM(k, DP_MODEL)] % NDM), kh - bz - 8,
                    on ? K_BG : K_TEXT);
            cv_rect(x + 3, ky + kh - 3 - b1, 5, b1, K_NOW);
            cv_rect(x + 9, ky + kh - 3 - b2, 5, b2, K_DIM);
        }
        cv_blit(0, MAIN_Y);
        return;
    }
    for (int i = 0; i < 2; i++) {
        int32_t y = 40 + i * 32, v = sv[i] * 132 / 127;
        if (LARGE) {                                 /* large type: the name and the effect on a line, the send under */
            y = 28 + i * 27;
            v = sv[i] * 216 / 127;
            cv_text(12, y - 2, &FONT_15, i == 0 ? "FX I" : "FX II", K_TEXT);
            text_r(228, y, &FONT_12, fx_label(fx_pick_of(AUX_FX1 + i)), K_DIM);
            cv_round(12, y + 19, 216, 6, 3, K_LINE);
            if (v > 0)
                cv_round(12, y + 19, v < 6 ? 6 : v, 6, 3, K_NOW);
            continue;
        }
        cv_text(12, y - 2, &FONT_15, i == 0 ? "FX I" : "FX II", K_TEXT);
        cv_text(12, y + 11, &FONT_12, fx_label(fx_pick_of(AUX_FX1 + i)), K_DIM);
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
    int32_t x0 = 16, y0 = TWO_ROWS ? 4 : 12, w = 208, hh = TWO_ROWS ? MAIN_H - 24 : 84;   /* (two rows: shorter) */
    int32_t cy = y0 + hh / 2, amp = 6 + p[TP_LAMT] * (hh / 2 - 8) / 127;
    uint32_t r = 12345u;
    if (!begin_main(h))
        return;
    cv_rect(x0, cy, w, 1, K_LINE);
    if (lt == LT_OFF)
        text_c(120, 40, &FONT_15, "LFO off", K_DIM);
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
        char t[40], num[12], unit[6], *e = s_cat(t, "moves ");   /* (what it moves: DEST, then the knob) */
        tp_text_par(TP_LDEST, p[TP_LDEST], p, num, unit);
        e = s_cat(s_cat(e, num), " ");
        tp_text_par(TP_LX, p[TP_LX], p, num, unit);
        s_cat(e, num);
        cv_text(x0, y0 + hh + 3, &FONT_12, t, K_DIM);
    } else if (lt)
        cv_text(x0, y0 + hh + 3, &FONT_12, tp_info_par(TP_LTYPE, p)->names[lt], K_DIM);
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
        cv_text(12, 4, &FONT_15B, "no player", K_DIM);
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
    text_fit(12, LY(48, ty), LY(&FONT_15, &FONT_12), t, 216, K_TEXT);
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
                uint16_t c = snd ? K_TEXT : down ? ink : blk ? (SKEUO ? RGB(84, 64, 46) : K_BG) : K_PANEL2;   /* (teyp: on paper the black keys dark) */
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
                cv_text(pr->held[i] < base ? 0 : 232, y0 + 16, &FONT_12, pr->held[i] < base ? "<" : ">", ink);
    }
    cv_blit(0, MAIN_Y);
}
/* the Mix page: a strip a track, its meter (after the fader, eng_peak) and its fader on one scale in dB, +6 at the
 * top, -48 at the foot, a line at 0 dB. The meter falls 24 dB a second; its peak holds a second, then falls too.
 * The conductor and the throws make no sound: their name alone */
#define MIX_TOP 10
#define MIX_H 112                                    /* (8 px taller, the pans where they were: less room over them, 2026-12-18) */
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
static const felucca_font_t *fit_big(const char *t, int32_t w);
static void draw_mix(void)
{
    static float m_db[NALLTRK];                      /* (no peak hold any more, the user 2026-12-14) */
    static uint32_t m_last;
    static const char *const SHORT_NM[NALLTRK] = {"1", "2", "3", "4", "5", "6", "7", "8", "CO", "TH", "FX1", "FX2", "WV"};
    static const int8_t COL[NALLTRK] = {0, 1, 2, 3, 4, -1, -1, -1, -1, -1, 5, 6, -1};   /* (tape 6 gone, 2026-12-13) */   /* the strips' places: the tape's six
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
            m_db[t] = MIX_DB_LO - 1.0f;
        m_db[t] = fm_maxf(db, m_db[t] - fall);
        h = hash_u(h, (uint32_t)mix_y(m_db[t]) |
                      (uint32_t)lev_now(t) << 16);
    }
    for (int t = 0; t < TAPE_N; t++)
        h = hash_u(h, proj.trk[t].par[TP_PAN]);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {           /* (no knobs' row, 2026-11-16: the big card, two halves) */
    big_pass_begin(pass);
    {
    int32_t y0 = MIX_TOP + MIX_H;                /* the wells' foot */
    /* (2026-12-14, the user: the strips spread over the width, some air at the edges; the bars shorter, the pills,
     * their numbers and the pans as large as the room lets them; the level a fill as FX Sends' bars) */
    const int32_t P = 31, BW = 18, PH = 21, PW = 29;
    const felucca_font_t *pf = &FONT_31;
    for (int t = 0; t < TAPE_N; t++) {           /* (one face for every tape's number, the widest fitting) */
        const felucca_font_t *f = fit_big(TRK_LABEL(t), PW - 8);
        if (f->h < pf->h)
            pf = f;
    }
    for (int t = 0; t < NALLTRK; t++) {
        if (COL[t] < 0)
            continue;
        const int32_t cx = 120 + (COL[t] - 3) * P, x = cx - BW / 2;
        int muted = t < NSEQT && (seq.mute >> t & 1u), sound = t < NTRK || is_fx(t);
        {                                            /* its pill: the tape's Roman number; FX I, FX II */
            const uint16_t dark = SKEUO ? RGB(84, 64, 46) : K_LINE;
            const int32_t kx = cx - PW / 2, ky = y0 + 7;
            const char *nm = t < TAPE_N ? TRK_LABEL(t) : t == AUX_FX1 ? "FX I" : t == AUX_FX2 ? "FX II" : SHORT_NM[t];
            const felucca_font_t *f = t < TAPE_N ? pf : fit_big(nm, PW - 4);
            const uint16_t fill = muted || !sound ? c565_mix(K_BG, dark, 110) : dark;
            cv_round(kx, ky, PW, PH, PH * 10 / 32, fill);   /* (pump by's corners, 2026-12-13) */
            if (SKEUO)
                pill_text(kx, ky, PW, PH, f, nm, K_BG);
            else
                text_c(cx, cap_y(ky, PH, f), f, nm, K_BG);
            if (muted)                               /* (muted: struck through, bottom left to top right) */
                cv_linef((float)(kx + 2), (float)(ky + PH - 3), (float)(kx + PW - 2), (float)(ky + 3), t == sel ? K_TEXT : K_BG, 1.5f);
        }
        if (t == sel)                                /* (the track KNOB 1 levels: its colour, 2026-11-16) */
            {
                cv_round(x - 4, MIX_TOP - 4, BW + 8, MIX_H + 8, 6, KNOB_C[0]);
                cv_round(x - 1, MIX_TOP - 1, BW + 2, MIX_H + 2, 4, K_BG);
            }
        if (!sound)
            continue;
        {
            const uint16_t c = muted ? K_FAINT : t == sel ? KNOB_C[1] : K_DIM;   /* (KNOB 2 the level now, its frame KNOB 1's:
                                                      * the tape, the user 2026-12-15) */   /* (the level KNOB 1 sets: its
                                                      * colour on the picked one) */
            int32_t lv = mix_y(m_db[t]);   /* (no peak tick, the user 2026-12-14) */
            int v = lev_now(t);
            int32_t fy = v ? mix_y(lin_db(tp_level_gain(v))) : 0;
            if (fy > MIX_H - 4)
                fy = MIX_H - 4;
            cv_round(x, MIX_TOP, BW, MIX_H, 6, c565_mix(K_BG, c, 60));   /* (the well, faint: as FX Sends') */
            if (fy > 0)                              /* (the level: filled up to it) */
                cv_round(x + 3, y0 - 2 - fy, BW - 6, fy, 4, c);
            if (lv > 0)                              /* (what sounds now: a line up the middle, its peak a tick) */
                cv_rect(cx - 1, y0 - 2 - (lv > MIX_H - 4 ? MIX_H - 4 : lv), 2, lv > MIX_H - 4 ? MIX_H - 4 : lv, K_BG);
        }
    }
    if (ui.solo)
        text_r(234, y0 + 38, &FONT_18, ui.solo_lat ? "SOLO" : "solo", ui.solo_lat ? K_SEL : K_TEXT);
    for (int t = 0; t < TAPE_N; t++) {             /* under each tape track: its pan, as large as its column lets it */
        int pan = proj.trk[t].par[TP_PAN], on = t == sel;
        kp_pan((float)(120 + (COL[t] - 3) * P), (float)(y0 + 46), 0.88f, pan, 127, on ? KNOB_C[2] : K_DIM);   /* (KNOB 3, 2026-12-15) */
    }
    }
    big_pass_end();
    }
}
static void metro_pic(int snd, float cx, float cy, uint16_t c);
static void bend_seg(float x0, float y0, float x1, float y1, uint16_t c);
/* Master out (2026-11-20, one card): four columns in the knobs' colours, a picture, its name, its value. comp: a wave
 * squeezed between two plates (closer the more it presses); pump: a level bar falling live by the duck now, a line
 * where it goes at most; by: the kick, or the tape's own pill (its colour, its number, as left of the tape); release:
 * the level ducked and coming back, slower the longer */
static void draw_master(void)
{
    const uint8_t *m = proj.master;
    static const char *const NM[4] = {"comp", "pump", "by", "release"};
    int duck = (int)(eng_pump_db * 4.0f + 0.5f);     /* (the duck now, quarter dB: the bar moves live) */
    uint32_t h = hash_u(hash_u(2166136261u, 0x3A5u), (uint32_t)m[MS_COMP] | (uint32_t)m[MS_PUMP] << 8 |
                                                        (uint32_t)m[MS_PUMP_BY] << 16 | (uint32_t)m[MS_PUMP_REL] << 24);
    h = hash_u(h, (uint32_t)duck | (uint32_t)MAIN_H << 12 | (uint32_t)SKEUO << 24);
    if (!big_begin(h))
        return;
    const int32_t oy = MAIN_H > 158 ? (MAIN_H - 158) / 2 : 0;   /* (the pictures and words in the card's middle, not
                                                      * at its top, 2026-11-20) */
    const float cy = 50.0f + (float)oy;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* comp: the plates, the wave between them */
            const float cx = 31.0f, c = (float)m[MS_COMP] / 127.0f, gap = 27.0f - 14.0f * c, lim = gap - 5.0f;
            const uint16_t col = KNOB_C[0];          /* (always its knob's colour, 2026-11-20) */
            float px = cx - 22.0f, py = cy;
            cv_round((int32_t)(cx - 24.0f), (int32_t)(cy - gap - 4.0f), 48, 5, 2, col);
            cv_round((int32_t)(cx - 24.0f), (int32_t)(cy + gap), 48, 5, 2, col);
            if (m[MS_COMP])                          /* (the press: an arrow on each plate) */
                for (int sgn = -1; sgn <= 1; sgn += 2) {
                    float y0 = cy + (float)sgn * (gap + 15.0f), y1 = cy + (float)sgn * (gap + 6.0f);
                    cv_linef(cx, y0, cx, y1, col, 2.6f);
                    cv_linef(cx, y1, cx - 5.0f, y1 - (float)sgn * 5.0f, col, 2.6f);
                    cv_linef(cx, y1, cx + 5.0f, y1 - (float)sgn * 5.0f, col, 2.6f);
                }
            for (float x = cx - 21.0f; x <= cx + 22.0f; x += 1.0f) {
                float a = 24.0f * fm_sin_turns((x - cx + 22.0f) / 22.0f), y = cy - a / (1.0f + fm_fabsf(a) / lim);
                bend_seg(px, py, x, y, col);
                px = x, py = y;
            }
        }
        {                                            /* pump: the level bar, live */
            const float cx = 102.0f, top = 6.0f + (float)oy, hb = 40.0f, dep = 24.0f * (float)m[MS_PUMP] / 127.0f;   /* (the middle
                                                      * column's top half, 2026-11-20) */
            const uint16_t col = m[MS_PUMP] ? KNOB_C[1] : K_DIM;
            float d = eng_pump_db < 0.0f ? 0.0f : eng_pump_db > 24.0f ? 24.0f : eng_pump_db;
            int32_t ft = (int32_t)(top + hb * d / 24.0f + 0.5f);
            cv_round((int32_t)cx - 13, (int32_t)top - 2, 26, (int32_t)hb + 4, 5, col);
            cv_round((int32_t)cx - 11, (int32_t)top, 22, (int32_t)hb, 4, K_BG);
            if ((int32_t)(top + hb) - ft > 1)
                cv_round((int32_t)cx - 9, ft + 2, 18, (int32_t)(top + hb) - ft - 4, 3, col);
            if (m[MS_PUMP]) {                        /* (how deep it goes: a line across) */
                float y = top + hb * dep / 24.0f;
                for (float x = cx - 21.0f; x < cx + 21.0f; x += 6.0f)
                    cv_linef(x, y, x + 3.0f, y, K_TEXT, 1.6f);
                if (d > 0.3f) {                      /* (ducking now: an arrow down beside it) */
                    float ay = top + 6.0f + 20.0f * d / 24.0f;
                    cv_linef(cx + 20.0f, top + 4.0f, cx + 20.0f, ay, col, 2.6f);
                    cv_linef(cx + 20.0f, ay, cx + 16.0f, ay - 5.0f, col, 2.6f);
                    cv_linef(cx + 20.0f, ay, cx + 24.0f, ay - 5.0f, col, 2.6f);
                }
            }
        }
        {                                            /* by: the kick, or the tape's pill (under pump, 2026-11-20) */
            const float cx = 208.0f, cy = 36.0f + (float)oy;   /* (right of pump, right of its name, 2026-11-20) */
            int b = m[MS_PUMP_BY];
            if (b == PB_KICK || b - PB_T1 >= TAPE_N)
                metro_pic(1, cx, cy - 4.0f, KNOB_C[2]);
            else {
                int t = b - PB_T1;
                cv_round((int32_t)cx - 22, (int32_t)cy - 16, 44, 32, 10, KNOB_C[2]);   /* (KNOB 3's colour) */
                pill_text((int32_t)cx - 22, (int32_t)cy - 16, 44, 32, &FONT_31, TRK_LABEL(t), RGB(255, 250, 240));   /* (31, 2026-11-28) */
            }
        }
        {                                            /* release: the level, ducked, coming back */
            const float cx = 112.0f, x0 = cx - 24.0f, hi = 108.0f + (float)oy, lo = 150.0f + (float)oy;   /* (under
                                                      * pump and by, its words right of it, 2026-11-20) */
            float ms = master_pump_ms(m[MS_PUMP_REL]), fr = fm_log2f(ms / 10.0f) / fm_log2f(150.0f), span;
            float px = x0 + 8.0f, py = lo;
            fr = fr < 0.0f ? 0.0f : fr > 1.0f ? 1.0f : fr;
            span = 4.0f + 34.0f * fr;
            for (float x = x0; x < cx + 24.0f; x += 5.0f)   /* (the level it comes back to) */
                cv_linef(x, hi, x + 2.0f, hi, K_LINE, 1.4f);
            bend_seg(x0, hi, x0 + 8.0f, hi, KNOB_C[3]);
            bend_seg(x0 + 8.0f, hi, x0 + 8.0f, lo, KNOB_C[3]);
            for (float x = x0 + 9.0f; x <= cx + 24.0f; x += 1.0f) {
                float u = (x - x0 - 8.0f) / span, y = u >= 1.0f ? hi : lo + (hi - lo) * (1.0f - fm_expf(-4.0f * u)) / 0.98168f;
                y = y < hi ? hi : y;
                bend_seg(px, py, x, y, KNOB_C[3]);
                px = x, py = y;
            }
        }
        cv_rect(66, 8, 1, MAIN_H - 16, K_LINE);      /* (comp, then a line down: pump and by, release, 2026-11-20) */
        for (int i = 0; i < 4; i++) {                /* the names, the values */
            char v[16];
            int32_t cx = 31;
            v[0] = 0;
            if (i == 0) {
                if (m[MS_COMP])
                    s_cat(num_i(m[MS_COMP] * 100 / 127, v), "%");
                else
                    s_cat(v, "off");
            } else if (i == 1) {
                if (m[MS_PUMP])
                    pump_text(m[MS_PUMP], v);
                else
                    s_cat(v, "off");
            } else if (i == 2) {
                if (m[MS_PUMP_BY] == PB_KICK)
                    s_cat(v, "kick");
            } else
                s_cat(num_i((int32_t)(master_pump_ms(m[MS_PUMP_REL]) + 0.5f), v), " ms");
            if (i == 1) {                            /* (pump: its words under its bar) */
                text_c(102, 50 + oy, &FONT_23, NM[i], KNOB_C[i]);
                text_c(102, 74 + oy, &FONT_23, v, KNOB_C[i]);
                continue;
            }
            if (i == 2) {                            /* (by: its name left of its picture, level with its middle; "kick"
                                                      * under the kick's picture, 2026-11-20) */
                cv_text(148, 23 + oy, &FONT_23, NM[i], K_DIM);   /* (neutral, 2026-11-20) */
                if (v[0])
                    text_c(208, 56 + oy, &FONT_23, v, KNOB_C[i]);
                continue;
            }
            if (i == 3) {                            /* (release: right of its picture) */
                cv_text(148, 106 + oy, &FONT_23, NM[i], KNOB_C[i]);
                if (v[0])
                    cv_text(148, 132 + oy, &FONT_23, v, KNOB_C[i]);
                continue;
            }
            text_c(cx, 102 + oy, &FONT_23, NM[i], KNOB_C[i]);   /* (the largest face, names and values alike) */
            if (v[0])
                text_c(cx, 128 + oy, &FONT_23, v, KNOB_C[i]);
        }
        big_pass_end();
    }
}
static const felucca_font_t *setup_f;                /* setup_row's face (0: FONT_15) */
static void setup_row(int32_t y, const char *name, const char *val)
{
    const felucca_font_t *f = setup_f ? setup_f : &FONT_15;
    cv_text(12, y, f, name, K_DIM);
    text_r(228, y, f, val, K_TEXT);
}
/* the shared LFO: its shape across a cycle, a dot where it is now; the tracks it moves, lit */
static float glfo_shape_v(int sh, float ph, int i)   /* (the shape at ph, 0..1; i: the random's step) */
{
    switch (sh - 1) {
    case GS_TRI: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
    case GS_UP: return 2.0f * ph - 1.0f;
    case GS_DOWN: return 1.0f - 2.0f * ph;
    case GS_SQUARE: return ph < 0.5f ? 1.0f : -1.0f;
    case GS_RANDOM: return (float)((i / 13 * 5 + 3) % 7 - 3) / 3.0f;
    default: return fm_sin_turns(ph);
    }
}
static void bub_curve(float x0, float y0, float mx, float my2, float tx, float ty, uint16_t c, float w0);
/* ------------------------------------------------- Adjust as a card --- */
/* (2026-12-18, the user: the preset's name large; under it, a picture for each knob that shows what the knob does to
 * the sound, the picture moved by the value instead of a number, the parameter's name under it in the knob's colour.
 * A synth's Adjust only: not a kit's, a sample's or MIDI's) */
enum { AP_NONE, AP_WAVE, AP_DETUNE, AP_VOICES, AP_WIDTH, AP_SPECT, AP_RATIO, AP_EDGE, AP_TINE, AP_SCAN, AP_BEND,
       AP_RIPPLE, AP_STOPS, AP_PEDAL, AP_ROTOR, AP_SPEED, AP_DECAY, AP_TONE, AP_DAMP, AP_PLUCK, AP_BOWPOS, AP_PRESS,
       AP_NOISE, AP_CLEAN, AP_BLOW, AP_PARTS, AP_FORM, AP_SHARP, AP_MOUTH, AP_VIB, AP_INSTR, AP_BURST, AP_SUN };
static void pic_sun(float cx, float cy, int lv, uint16_t c);
typedef struct { uint8_t pic; const char *nm; } adj_t;
static const adj_t ADJ_ENG[NENGINE][4] = {
    {{AP_WAVE, "Wave"}, {AP_DETUNE, "Detune"}, {AP_VOICES, "Voices"}, {AP_WIDTH, "Width"}},      /* knit */
    {{AP_SUN, "Bright"}, {AP_RATIO, "Ratio"}, {AP_EDGE, "Edge"}, {AP_TINE, "Tine"}},            /* rayon */
    {{0, 0}, {AP_SCAN, "Scan"}, {AP_BEND, "Bend"}, {AP_RIPPLE, "Ripple"}},                       /* jacquard */
    {{AP_STOPS, "Stops"}, {AP_PEDAL, "Pedal"}, {AP_ROTOR, "Rotor"}, {AP_SPEED, "Speed"}},        /* bellows */
    {{0, 0}}, {{0, 0}}, {{0, 0}}, {{0, 0}}, {{0, 0}},                                          /* cane, voile: below */
    {{AP_INSTR, "Instrument"}, {AP_TONE, "Tone"}, {AP_DECAY, "Decay"}, {AP_VIB, "Vibrato"}},     /* oriental */
    {{0, 0}, {AP_SUN, "Bright"}, {0, 0}, {0, 0}}};                                               /* fm6 */
static const adj_t ADJ_CANE[NCANE][3] = {                /* (braids.h: timbre, color, damp by the model) */
    {{AP_DECAY, "Decay"}, {AP_PLUCK, "Pluck"}, {AP_DAMP, "Damp"}},                               /* pluck */
    {{AP_PRESS, "Pressure"}, {AP_BOWPOS, "Position"}, {AP_DAMP, "Damp"}},                        /* bow */
    {{AP_CLEAN, "Breath"}, {AP_TONE, "Body"}, {AP_DAMP, "Damp"}},                                /* reed */
    {{AP_CLEAN, "Breath"}, {AP_BLOW, "Blow"}, {AP_DAMP, "Damp"}},                                /* flute */
    {{AP_DECAY, "Ring"}, {AP_PARTS, "Detune"}, {AP_DAMP, "Damp"}},                               /* bell */
    {{AP_DECAY, "Decay"}, {AP_NOISE, "Rattle"}, {AP_DAMP, "Damp"}}};                             /* drum */
static const adj_t ADJ_VOILE[NVOILE][3] = {
    {{AP_FORM, "Formant 1"}, {AP_FORM, "Formant 2"}, {AP_NOISE, "Breath"}},                       /* vosim */
    {{AP_MOUTH, "Vowel"}, {AP_FORM, "Shift"}, {AP_BURST, "Consonant"}},                          /* vowel */
    {{AP_MOUTH, "Vowel"}, {AP_FORM, "Voice"}, {AP_NOISE, "Breath"}},                             /* choir */
    {{AP_SHARP, "Sharpness"}, {AP_FORM, "Peak"}, {AP_NOISE, "Breath"}}};                         /* whisper */
static int adjust_card(int p)
{
    const int t = sel_trk();
    int eg;
    if (p != P_ENGINE || t >= NTRK)
        return 0;
    eg = proj.trk[t].par[TP_ENGINE] % NENGINE;
    return eg != EG_SAMPLE && eg != EG_DRUMLINE && eg != EG_MIDI;
}
static adj_t adj_of(int trk, int k, const uint8_t *p)    /* knob k's picture and name ({0}: no knob there) */
{
    const int eg = p[TP_ENGINE] % NENGINE, par = tp_page_param(P_ENGINE, k, trk);
    const adj_t none = {0, 0};
    if (par < 0 || (eg == EG_FM6 && fm6_hidden(par)))
        return none;
    if (eg == EG_JACQUARD && k == 1) {           /* (its scan by the table: what moving through it does, 2026-12-18) */
        static const adj_t JQ[9] = {{AP_SCAN, "Shape"}, {AP_FORM, "Nasal"}, {AP_NOISE, "Grit"}, {AP_MOUTH, "Vowel"},
                                    {AP_SCAN, "Spiral"}, {AP_EDGE, "Fold"}, {AP_SPECT, "Octaves"}, {AP_PARTS, "Glass"},
                                    {AP_SCAN, "Chirp"}};
        return JQ[p[TP_E1] % 9];
    }
    if (eg == EG_CANE || eg == EG_VOILE) {
        const int n = eg == EG_CANE ? NCANE : NVOILE, m = p[TP_E1] % n;
        if (k < 1)
            return none;
        return eg == EG_CANE ? ADJ_CANE[m][k - 1] : ADJ_VOILE[m][k - 1];
    }
    return ADJ_ENG[eg][k];
}
static float ap_noise(int i)                             /* the same rough noise every time, -1..1 */
{
    uint32_t h = (uint32_t)i * 2654435761u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return (float)(h >> 24 & 255u) / 127.5f - 1.0f;
}
static float ap_frac(float x) { return x - (float)(int)x; }
static float ap_fn(int kind, float x, float v, int i)    /* a curve at x (0..1): -1..1 */
{
    const float TP = 6.2831853f;
    switch (kind) {
    case AP_WAVE: {                                      /* knit's oscillator: saw .. square .. a narrow pulse */
        const float ph = ap_frac(2.0f * x);
        if (v < 0.5f) {
            const float m = v * 2.0f;
            return (1.0f - 2.0f * ph) * (1.0f - m) + (ph < 0.5f ? 1.0f : -1.0f) * m;
        }
        return ph < 0.5f - (v - 0.5f) * 0.8f ? 1.0f : -1.0f;
    }
    case AP_EDGE: {                                      /* the modulator's feedback: a sine leaning into a saw */
        const float ph = TP * 2.0f * x;
        float y = fm_sinf(ph);
        for (int n = 0; n < 6; n++)
            y = fm_sinf(ph + 1.5f * v * y);
        return y;
    }
    case AP_BEND: {                                      /* the phase bent: the crest moves */
        const float ph = ap_frac(2.0f * x), k = 0.1f + 0.8f * v;
        const float q = ph < k ? 0.25f * ph / k : 0.25f + 0.75f * (ph - k) / (1.0f - k);
        return fm_sinf(TP * q);
    }
    case AP_RIPPLE: return fm_sinf(TP * 2.0f * x + v * 1.6f * fm_sinf(TP * 13.0f * x));
    case AP_DECAY: return fm_sinf(TP * 7.0f * x) * fm_expf(-x / (0.06f + 0.6f * v));
    case AP_NOISE: case AP_CLEAN: {                      /* a tone and noise in it */
        const float n = kind == AP_NOISE ? v : 1.0f - v;
        return (1.0f - 0.8f * n) * fm_sinf(TP * 3.0f * x) + 0.8f * n * ap_noise(i);
    }
    case AP_BURST:                                       /* the consonant: a burst of noise, then the vowel */
        return x < 0.08f + 0.5f * v ? 0.8f * ap_noise(i) : fm_sinf(TP * 5.0f * x);
    case AP_VIB: return v * fm_sinf(TP * 3.0f * x);
    default: return 0.0f;
    }
}
static void ap_curve(float x0, float cy, float w, float a, int kind, float v, uint16_t c, float lw)
{
    float px = 0.0f, py = 0.0f;
    for (int i = 0; i <= 96; i++) {
        const float x = (float)i / 96.0f, X = x0 + x * w, Y = cy - ap_fn(kind, x, v, i) * a;
        if (i)
            cv_linef(px, py, X, Y, c, lw);
        px = X, py = Y;
    }
}
static void ap_sine(float x0, float cy, float w, float a, float cyc, uint16_t c, float lw)
{
    float px = 0.0f, py = 0.0f;
    for (int i = 0; i <= 64; i++) {
        const float x = (float)i / 64.0f, X = x0 + x * w, Y = cy - a * fm_sinf(6.2831853f * cyc * x);
        if (i)
            cv_linef(px, py, X, Y, c, lw);
        px = X, py = Y;
    }
}
static void ap_ellipse(float cx, float cy, float rx, float ry, uint16_t c, float lw, int fill)
{
    float pt[2 * 32], px = 0.0f, py = 0.0f;
    for (int i = 0; i <= 32; i++) {
        const float a = 6.2831853f * (float)i / 32.0f, X = cx + rx * fm_cosf(a), Y = cy + ry * fm_sinf(a);
        if (i < 32)
            pt[2 * i] = X, pt[2 * i + 1] = Y;
        if (i && !fill)
            cv_linef(px, py, X, Y, c, lw);
        px = X, py = Y;
    }
    if (fill)
        cv_poly(pt, 32, c);
}
static void ap_string(float x0, float x1, float y, uint16_t c)   /* a string between two bridges */
{
    const float t[6] = {x0 - 4.0f, y + 7.0f, x0 + 4.0f, y + 7.0f, x0, y};
    const float u[6] = {x1 - 4.0f, y + 7.0f, x1 + 4.0f, y + 7.0f, x1, y};
    cv_poly(t, 3, c);
    cv_poly(u, 3, c);
}
/* knob k's picture: centred at (cx, cy), w x h, v the value 0..1, n its raw value (counts, the model) */
static void ap_draw(int pic, float cx, float cy, float w, float h, float v, int n, uint16_t c)
{
    const float x0 = cx - w / 2.0f, x1 = cx + w / 2.0f, y0 = cy - h / 2.0f, y1 = cy + h / 2.0f, lw = 3.0f;
    const uint16_t fa = c565_mix(K_BG, c, 90), ink = K_TEXT;
    (void)lw;
    switch (pic) {
    case AP_WAVE: case AP_EDGE: case AP_BEND: case AP_RIPPLE: case AP_DECAY: case AP_NOISE: case AP_CLEAN:
    case AP_BURST:
        cv_linef(x0, cy, x1, cy, fa, 1.0f);
        ap_curve(x0, cy, w, h * 0.38f, pic, v, c, lw);
        break;
    case AP_SUN:                                         /* brightness: a sun, its rays lit as far as the value (as
                                                          * System's BRIGHT) */
        pic_sun(cx, cy, 1 + (int)(v * 9.0f + 0.5f), c);
        break;
    case AP_VIB:                                         /* a note, its pitch wavering as far as the value */
        ap_ellipse(x0 + 7.0f, cy, 7.0f, 5.0f, c, 0.0f, 1);
        cv_linef(x0 + 13.0f, cy, x0 + 13.0f, cy - 26.0f, c, 2.4f);
        ap_curve(x0 + 16.0f, cy, w - 16.0f, h * 0.38f, AP_VIB, 0.06f + 0.94f * v, c, lw);
        break;
    case AP_DETUNE:                                      /* two voices drifting apart: they beat */
        ap_sine(x0, cy, w, h * 0.32f, 3.0f, fa, lw);
        ap_sine(x0, cy, w, h * 0.32f, 3.0f * (1.0f + 0.35f * v), c, lw);
        break;
    case AP_RATIO:                                       /* the modulator against the carrier: so many times faster */
        ap_sine(x0, cy + h * 0.22f, w, h * 0.16f, 1.0f, fa, lw);
        ap_sine(x0, cy - h * 0.2f, w, h * 0.14f, 1.0f + 7.0f * v, c, lw);
        break;
    case AP_VOICES: {                                    /* so many saws, stacked */
        const int m = n < 1 ? 1 : n > 8 ? 8 : n;
        const float gap = m > 1 ? (h * 0.7f) / (float)(m - 1) : 0.0f, yt = cy - gap * (float)(m - 1) / 2.0f;
        for (int i = 0; i < m; i++) {
            const float y = yt + gap * (float)i, xs = x0, ww = w, a = gap > 0.0f && gap < 12.0f ? gap * 0.4f : 5.0f;
            for (int s = 0; s < 2; s++) {
                const float xa = xs + ww * (float)s / 2.0f, xb = xs + ww * (float)(s + 1) / 2.0f;
                cv_linef(xa, y + a, xb, y - a, c, 2.2f);
                if (s < 1)
                    cv_linef(xb, y - a, xb, y + a, c, 2.2f);
            }
        }
        break;
    }
    case AP_WIDTH: {                                     /* a listener, the sound spread around the head */
        const float hx = cx, hy = y1 - 8.0f, r = h * 0.55f < w * 0.5f - 4.0f ? h * 0.55f : w * 0.5f - 4.0f, sp = 0.15f + 1.4f * v;
        ap_ellipse(hx, hy, 8.0f, 8.0f, ink, 0.0f, 1);
        cv_dotf(hx - 8.5f, hy, 2.5f, ink);
        cv_dotf(hx + 8.5f, hy, 2.5f, ink);
        for (int i = 0; i < 7; i++) {
            const float a = -1.5707963f + sp * ((float)i / 3.0f - 1.0f);
            cv_dotf(hx + r * fm_cosf(a), hy + r * fm_sinf(a), i == 3 ? 4.0f : 3.2f, c);
        }
        break;
    }
    case AP_SPECT: case AP_PARTS: case AP_FORM: case AP_SHARP: {   /* partials: bars */
        const int nb = pic == AP_SPECT ? 7 : pic == AP_PARTS ? 6 : 11;
        const float pk = 0.08f + 0.84f * v, wd = pic == AP_SHARP ? 0.4f - 0.33f * v : 0.16f;
        float px = 0.0f, py = 0.0f;
        cv_linef(x0, y1, x1, y1, fa, 1.0f);
        for (int i = 0; i < nb; i++) {
            float x = (float)(i + 0.5f) / (float)nb, a;
            if (pic == AP_SPECT)
                a = fm_expf(-(float)i / (0.25f + 4.0f * v));
            else if (pic == AP_PARTS)
                x = (float)(i + 0.5f) / (float)nb * (1.0f - 0.25f * v) + (float)(i * i) * 0.012f * v, a = 1.0f - 0.12f * (float)i;
            else {
                const float pp = pic == AP_SHARP ? 0.5f : pk, d = (x - pp) / wd;
                a = 0.12f + 0.88f * fm_expf(-d * d);
            }
            cv_rect((int32_t)(x0 + x * w - 2.0f), (int32_t)(y1 - a * h * 0.85f), 4, (int32_t)(a * h * 0.85f), c);
        }
        if (pic == AP_FORM || pic == AP_SHARP)           /* the bars' outline: where the formant stands */
            for (int i = 0; i <= 48; i++) {
                const float x = (float)i / 48.0f, pp = pic == AP_SHARP ? 0.5f : pk, d = (x - pp) / wd;
                const float X = x0 + x * w, Y = y1 - (0.12f + 0.88f * fm_expf(-d * d)) * h * 0.85f - 4.0f;
                if (i)
                    cv_linef(px, py, X, Y, fa, 1.6f);
                px = X, py = Y;
            }
        break;
    }
    case AP_TONE: case AP_DAMP: {                        /* a low-pass: open (bright) or closed (dark) */
        const float fc = pic == AP_TONE ? 0.15f + 0.75f * v : 0.9f - 0.75f * v;
        float px = 0.0f, py = 0.0f;
        cv_linef(x0, y1, x1, y1, fa, 1.0f);
        for (int i = 0; i <= 64; i++) {
            const float x = (float)i / 64.0f, r = x / fc, g = 1.0f / (1.0f + r * r * r * r);
            const float X = x0 + x * w, Y = y1 - 4.0f - g * h * 0.7f;
            if (i)
                cv_linef(px, py, X, Y, c, lw);
            px = X, py = Y;
        }
        break;
    }
    case AP_TINE: {                                      /* a tine struck by its hammer: it swings as far as the value */
        const float bx = cx + 6.0f, by = y1 - 4.0f, ty = y0 + 6.0f, d = 2.0f + 14.0f * v;
        cv_rect((int32_t)(bx - 12.0f), (int32_t)by, 24, 5, ink);
        for (int s = -1; s <= 1; s += 2) {
            float px = bx, py = by;
            for (int i = 1; i <= 12; i++) {
                const float q = (float)i / 12.0f, X = bx + (float)s * d * q * q, Y = by - (by - ty) * q;
                cv_linef(px, py, X, Y, s > 0 ? c : fa, 2.4f);
                px = X, py = Y;
            }
        }
        ap_ellipse(bx - d - 13.0f, ty + 8.0f, 5.0f, 5.0f, ink, 0.0f, 1);   /* the hammer */
        cv_linef(bx - d - 13.0f, ty + 8.0f, bx - d - 28.0f, ty + 24.0f, ink, 2.2f);
        break;
    }
    case AP_SCAN: {                                      /* the table's frames, one behind the other; the one played */
        const int nf = 6, on = (int)(v * (float)(nf - 1) + 0.5f);
        for (int f = nf - 1; f >= 0; f--) {
            const float dx = (float)f * 4.0f - 10.0f, dy = -(float)f * 6.0f + 14.0f, m = (float)f / (float)(nf - 1);
            float px = 0.0f, py = 0.0f;
            for (int i = 0; i <= 40; i++) {
                const float x = (float)i / 40.0f, X = x0 + dx + x * (w - 12.0f);
                const float Y = cy + dy - 9.0f * ((1.0f - 0.6f * m) * fm_sinf(6.2831853f * x) + 0.6f * m * fm_sinf(18.849556f * x));
                if (i)
                    cv_linef(px, py, X, Y, f == on ? c : fa, f == on ? 2.6f : 1.4f);
                px = X, py = Y;
            }
        }
        break;
    }
    case AP_STOPS: case AP_PEDAL: {                      /* drawbars pulled out: the registration; the pedal's one bar */
        static const uint8_t REG[8][6] = {{8, 8, 0, 0, 0, 0}, {8, 8, 8, 0, 0, 0}, {6, 8, 4, 6, 0, 0}, {8, 6, 8, 4, 2, 0},
                                          {4, 8, 8, 6, 6, 4}, {8, 8, 8, 8, 8, 0}, {8, 6, 8, 6, 8, 6}, {8, 8, 8, 8, 8, 8}};
        const int s = (n < 1 ? 1 : n > 8 ? 8 : n) - 1, nb = pic == AP_STOPS ? 6 : 1;
        const float bw = pic == AP_STOPS ? 6.0f : 12.0f, gap = pic == AP_STOPS ? (w - bw) / 5.0f : 0.0f;
        cv_rect((int32_t)x0, (int32_t)y0, (int32_t)w, 3, ink);
        for (int b = 0; b < nb; b++) {
            const float len = pic == AP_STOPS ? (float)REG[s][b] / 8.0f : (float)(s + 1) / 8.0f;
            const float x = pic == AP_STOPS ? x0 + gap * (float)b : cx - bw / 2.0f, l = 4.0f + len * (h - 14.0f);
            cv_round((int32_t)x, (int32_t)(y0 + 3.0f), (int32_t)bw, (int32_t)l, 2, b % 2 && pic == AP_STOPS ? fa : c);
            cv_round((int32_t)(x - 2.0f), (int32_t)(y0 + 3.0f + l - 4.0f), (int32_t)bw + 4, 8, 3, ink);
        }
        break;
    }
    case AP_ROTOR: case AP_SPEED: {                      /* the rotor's horn; the turning: an arc, as long as fast */
        const float r = h * 0.32f, m = (float)((n < 1 ? 1 : n > 8 ? 8 : n) - 1) / 7.0f, a0 = 0.5f;
        if (pic == AP_ROTOR) {
            const float ca = fm_cosf(a0) * r, sa = fm_sinf(a0) * r * 0.45f;
            cv_linef(cx - ca, cy - sa, cx + ca, cy + sa, ink, 3.0f);
            ap_ellipse(cx + ca, cy + sa, 5.0f, 8.0f, ink, 0.0f, 1);
            ap_ellipse(cx, cy, 4.0f, 4.0f, ink, 0.0f, 1);
            for (int i = 0; i < 4; i++) {                /* the sound thrown about: more as the value */
                const float rr = r + 6.0f + 6.0f * (float)i;
                const uint16_t cc = (float)i < m * 4.0f ? c : c565_mix(K_BG, c, 50);
                for (int s = -1; s <= 1; s += 2) {
                    float px = 0.0f, py = 0.0f;
                    for (int j = 0; j <= 8; j++) {
                        const float a = (s > 0 ? 0.0f : 3.1415926f) - 0.5f + (float)j / 8.0f;
                        const float X = cx + rr * fm_cosf(a), Y = cy + rr * 0.8f * fm_sinf(a);
                        if (j)
                            cv_linef(px, py, X, Y, cc, 2.0f);
                        px = X, py = Y;
                    }
                }
            }
        } else {
            const float span = 1.2f + 3.8f * m;
            float px = 0.0f, py = 0.0f, a = 0.0f;
            for (int j = 0; j <= 32; j++) {
                a = -1.5707963f + span * (float)j / 32.0f;
                const float X = cx + r * fm_cosf(a), Y = cy + r * fm_sinf(a);
                if (j)
                    cv_linef(px, py, X, Y, c, 3.0f);
                px = X, py = Y;
            }
            {                                            /* the arrow's head */
                const float tx = -fm_sinf(a), ty = fm_cosf(a), hx = px + tx * 8.0f, hy = py + ty * 8.0f;
                const float t[6] = {hx, hy, px - ty * 6.0f - tx * 2.0f, py + tx * 6.0f - ty * 2.0f,
                                    px + ty * 6.0f - tx * 2.0f, py - tx * 6.0f - ty * 2.0f};
                cv_poly(t, 3, c);
            }
            ap_ellipse(cx, cy, 4.0f, 4.0f, ink, 0.0f, 1);
        }
        break;
    }
    case AP_PLUCK: case AP_BOWPOS: case AP_PRESS: {      /* a string between two bridges */
        const float sy = cy + 8.0f, xa = x0 + 4.0f, xb = x1 - 4.0f;
        ap_string(xa, xb, sy, ink);
        if (pic == AP_PLUCK) {                           /* plucked: the bend as wide as the value */
            const float px = xa + (xb - xa) * 0.35f, wd = 3.0f + v * (xb - xa) * 0.3f, ty = sy - 18.0f;
            cv_linef(xa, sy, px - wd, sy, c, 2.4f);
            cv_linef(px - wd, sy, px, ty, c, 2.4f);
            cv_linef(px, ty, px + wd, sy, c, 2.4f);
            cv_linef(px + wd, sy, xb, sy, c, 2.4f);
            cv_linef(px, ty - 10.0f, px, ty - 2.0f, ink, 2.0f);   /* the finger's pull */
            ap_ellipse(px, ty - 13.0f, 4.0f, 4.0f, ink, 0.0f, 1);
        } else if (pic == AP_BOWPOS) {                   /* the bow across it, nearer the bridge or the middle */
            const float bx = xa + (xb - xa) * (0.08f + 0.42f * v);
            ap_sine(xa, sy, xb - xa, 5.0f, 0.5f, fa, 2.0f);
            cv_linef(xa, sy, xb, sy, c, 2.0f);
            cv_round((int32_t)(bx - 3.0f), (int32_t)(sy - 24.0f), 6, 40, 3, c);
        } else {                                         /* pressed down by the bow, as hard as the value */
            const float mx = (xa + xb) / 2.0f, dd = 2.0f + 12.0f * v, al = 8.0f + 18.0f * v;
            cv_linef(xa, sy, mx, sy + dd, c, 2.4f);
            cv_linef(mx, sy + dd, xb, sy, c, 2.4f);
            cv_round((int32_t)(mx - 14.0f), (int32_t)(sy + dd - 7.0f), 28, 6, 3, ink);   /* the bow, end on */
            cv_linef(mx, sy + dd - 9.0f - al, mx, sy + dd - 13.0f, c, 3.0f);
            {
                const float t[6] = {mx - 6.0f, sy + dd - 15.0f, mx + 6.0f, sy + dd - 15.0f, mx, sy + dd - 8.0f};
                cv_poly(t, 3, c);
            }
        }
        break;
    }
    case AP_BLOW: {                                      /* a flute, the breath across its hole: harder, longer */
        const float fx = cx - 6.0f, fy = cy + 10.0f;
        cv_round((int32_t)fx, (int32_t)(fy - 8.0f), (int32_t)(x1 - fx), 16, 7, ink);
        ap_ellipse(fx + 11.0f, fy - 4.0f, 4.5f, 3.0f, K_BG, 0.0f, 1);
        for (int i = 0; i < 3; i++)
            cv_dotf(fx + 26.0f + 9.0f * (float)i, fy, 2.2f, K_BG);
        for (int i = 0; i < 3; i++) {
            const float l = 8.0f + v * 30.0f - (float)i * 4.0f, yy = fy - 10.0f - (float)i * 6.0f;
            cv_linef(fx + 6.0f - l, yy - l * 0.25f, fx + 6.0f, yy, (float)i < 1.0f + v * 2.5f ? c : fa, 2.4f);
        }
        break;
    }
    case AP_MOUTH: {                                     /* the mouth: a, e, i, o, u as the value */
        static const float MW[5] = {1.0f, 1.15f, 1.25f, 0.7f, 0.45f}, MH[5] = {0.95f, 0.5f, 0.25f, 0.8f, 0.5f};
        const float q = v * 4.0f;
        const int a = q >= 4.0f ? 3 : (int)q;
        const float f = q - (float)a, mw = MW[a] + (MW[a + 1] - MW[a]) * f, mh = MH[a] + (MH[a + 1] - MH[a]) * f;
        const float rx = w * 0.36f * mw, ry = h * 0.3f * mh + 2.0f;
        ap_ellipse(cx, cy, rx + 3.0f, ry + 3.0f, c, 0.0f, 1);
        ap_ellipse(cx, cy, rx - 1.0f, ry - 1.0f, c565_mix(K_BG, ink, 200), 0.0f, 1);
        break;
    }
    case AP_INSTR:                                       /* kanun, ud, ney */
        if (n % 3 == 0) {
            const float t[8] = {x0, y1 - 6.0f, x1, y1 - 6.0f, x1, y0 + 8.0f, x0 + w * 0.35f, y1 - 6.0f - h * 0.2f};
            cv_poly(t, 4, c565_mix(K_BG, c, 70));
            cv_linef(x0, y1 - 6.0f, x1, y1 - 6.0f, c, 2.4f);
            cv_linef(x1, y1 - 6.0f, x1, y0 + 8.0f, c, 2.4f);
            cv_linef(x1, y0 + 8.0f, x0 + w * 0.35f, y1 - 6.0f - h * 0.2f, c, 2.4f);
            cv_linef(x0 + w * 0.35f, y1 - 6.0f - h * 0.2f, x0, y1 - 6.0f, c, 2.4f);
            for (int i = 1; i < 6; i++) {                /* its strings */
                const float yy = y1 - 6.0f - (float)i * (h - 14.0f) / 6.5f;
                const float xl = x0 + (x1 - x0) * 0.35f * (float)i / 5.0f + 2.0f;
                if (yy > y0 + 8.0f)
                    cv_linef(xl + w * 0.1f, yy, x1 - 3.0f, yy, ink, 1.2f);
            }
        } else if (n % 3 == 1) {
            ap_ellipse(cx - 6.0f, cy + 6.0f, w * 0.3f, h * 0.32f, c, 0.0f, 1);
            ap_ellipse(cx - 6.0f, cy + 4.0f, 5.0f, 5.0f, K_BG, 0.0f, 1);
            cv_linef(cx + w * 0.18f, cy - 4.0f, x1 - 4.0f, y0 + 6.0f, c, 5.0f);
            cv_linef(x1 - 4.0f, y0 + 6.0f, x1 + 2.0f, y0 + 14.0f, c, 4.0f);
        } else {
            cv_linef(x0 + 2.0f, y1 - 6.0f, x1 - 2.0f, y0 + 6.0f, c, 7.0f);
            for (int i = 0; i < 4; i++) {
                const float q = 0.35f + 0.12f * (float)i;
                cv_dotf(x0 + 2.0f + (w - 4.0f) * q, y1 - 6.0f - (h - 12.0f) * q, 1.8f, K_BG);
            }
        }
        break;
    default: break;
    }
}
/* each picture's ink bottom under its middle, the most over all values (measured with the host's apmeasure,
 * 2026-12-18; h 60, h 76): the pictures stand on one line, each name the same gap under its picture */
static const int8_t AP_BOT[AP_SUN + 1][2] = {{0, 0}, {25, 31}, {22, 26}, {25, 31}, {29, 37}, {30, 38}, {24, 30}, {26, 32}, {30, 38}, {25, 25}, {26, 31}, {25, 31}, {26, 34}, {26, 34}, {18, 20}, {21, 26}, {20, 25}, {30, 38}, {30, 38}, {14, 14}, {24, 24}, {24, 24}, {25, 30}, {25, 30}, {17, 17}, {30, 38}, {30, 38}, {30, 38}, {22, 26}, {24, 30}, {29, 34}, {25, 31}, {26, 26}};
static int adj_slot(int trk, int i)                      /* Adjust's knob i: the engine's knob it turns (the knobs close
                                                          * up, the first parameter always on KNOB 1, 2026-12-18; none -1) */
{
    const uint8_t *p = proj.trk[trk].par;
    for (int k = 0; k < 4; k++)
        if (adj_of(trk, k, p).pic && i-- == 0)
            return k;
    return -1;
}
static int32_t big_off, big_hh;                  /* (tentative: defined with the big card below) */
static int big_rows(float y0, float y1)                  /* (a big card's pass: these rows in it) */
{
    return y1 >= (float)big_off && y0 < (float)(big_off + big_hh);
}
static void draw_adjust(void)
{
    const int trk = sel_trk();
    const uint8_t *p = par_now(trk);
    const char *nm = tc(snd_name(trk));
    const int ed = trk < NTRK && (snd_edited >> trk & 1u);
    adj_t a[4];
    int sl[4], nv = 0;
    uint32_t h = hash_u(2166136261u, 0xAD1u ^ (uint32_t)trk << 8 ^ (uint32_t)p[TP_ENGINE] << 12 ^ (uint32_t)ed << 20);
    for (int k = 0; k < 4; k++) {
        const adj_t q = adj_of(trk, k, p);
        if (q.pic)
            a[nv] = q, sl[nv++] = k;
        h = hash_u(h, p[TP_E1 + k]);
    }
    h = hash_s(h, nm);
    h = hash_u(h, (uint32_t)MAIN_H);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* the name; "edited" beside it as on Combination (2026-12-18) */
            const int32_t ew = ed ? text_w(&FONT_23, "edited") + 8 : 0;
            const felucca_font_t *f = fit_big(nm, 224 - ew);
            const int32_t w = text_w(f, nm), x = 120 - (w + ew) / 2, y = f == &FONT_31 ? 8 : 12;
            cv_text(x, y, f, nm, K_TEXT);
            if (ed)
                cv_text(x + w + 8, cap_y(y, f->h, &FONT_23) + (f == &FONT_31 ? 1 : 0), &FONT_23, "edited", K_DIM);   /* (bottoms level, measured 2026-12-18) */
        }
        if (nv) {                                    /* (the names as large as they go, one face for all: in a row,
                                                      * or staggered in two rows with the pictures smaller, when that
                                                      * lets them be larger; each name the same distance under its
                                                      * picture, 2026-12-18) */
            const float cw = 232.0f / (float)nv, pw1 = cw - 10.0f > 96.0f ? 96.0f : cw - 10.0f,
                        pw2 = cw * 0.62f > 96.0f ? 96.0f : cw * 0.62f;
            const felucca_font_t *f1 = nv <= 2 ? &FONT_31 : &FONT_23, *f2 = f1;
            const char *lab[4];
            int stag;
            for (int i = 0; i < nv; i++) {
                const int par = tp_page_param(P_ENGINE, sl[i], trk);
                const tp_info_t *in = tp_info_par(par, p);
                lab[i] = a[i].pic == AP_INSTR && in && in->names ? tc(in->names[p[par] % 3]) : a[i].nm;
                {
                    const float c0 = 4.0f + cw * ((float)i + 0.5f),
                                lb = i > 0 ? c0 - cw + pw2 * 0.5f + 5.0f : 6.0f,
                                rb = i < nv - 1 ? c0 + cw - pw2 * 0.5f - 5.0f : 234.0f;
                    const felucca_font_t *g = fit_big(lab[i], (int32_t)cw - 4),
                                         *g2 = fit_big(lab[i], (int32_t)(rb - lb));   /* (clear of the neighbours'
                                                      * pictures, also at the card's edge: vosim's "Formant 1" ran
                                                      * into "Formant 2"'s picture, 2026-12-18) */
                    if (g->h < f1->h) f1 = g;
                    if (g2->h < f2->h) f2 = g2;
                }
            }
            stag = nv > 1 && f2->h > f1->h;
            for (int i = 0; i < nv; i++) {
                const int par = tp_page_param(P_ENGINE, sl[i], trk);
                const tp_info_t *in = tp_info_par(par, p);
                const int lo = in ? in->lo : 0, hi = in ? in->hi : 127, raw = p[par];
                const float v = hi > lo ? (float)((raw < lo ? lo : raw > hi ? hi : raw) - lo) / (float)(hi - lo) : 0.0f;
                const float cx = 4.0f + cw * ((float)i + 0.5f);
                const felucca_font_t *lf = stag ? f2 : f1;
                const float ph = stag ? 60.0f : 76.0f, base = stag ? (i % 2 ? 130.0f : 106.0f) : 130.0f,
                            cy = base - (float)AP_BOT[a[i].pic][stag ? 0 : 1];   /* (its ink's bottom on the line) */
                const int32_t ly = (int32_t)base + 6;    /* (the same gap under every picture) */
                if (big_rows(cy - ph * 0.5f - 8.0f, cy + ph * 0.5f + 8.0f))   /* (the pictures only in the pass they
                                                      * lie in: Glass Keys' curves drawn twice were slow, 2026-12-18) */
                    ap_draw(a[i].pic, cx, cy, stag ? pw2 : pw1, ph, v, raw, KNOB_C[i]);
                {
                    int32_t lx = (int32_t)cx, lw = text_w(lf, lab[i]);
                    const int32_t lb = stag && i > 0 ? (int32_t)(cx - cw + pw2 * 0.5f + 5.0f) : 6,
                                  rb = stag && i < nv - 1 ? (int32_t)(cx + cw - pw2 * 0.5f - 5.0f) : 234;
                    if (lx - lw / 2 < lb) lx = lb + lw / 2;        /* (a wide name kept on the card, clear of the
                                                      * neighbours' pictures) */
                    if (lx + lw / 2 > rb) lx = rb - lw / 2;
                    text_c(lx, cap_y(ly, 24, lf), lf, lab[i], KNOB_C[i]);
                }
            }
        }
        big_pass_end();
    }
}
static void draw_glfo(void)
{
    /* (2026-12-13: KNOB 1 on / off, struck through or framed as Tuning; the kind a carousel (KNOB 2, in GLFO_ORD's
     * order) without "off"; a picture of what it moves, its moving part in RATE's colour (KNOB 3), how far in DEPTH's
     * (KNOB 4): no names, no depth value; the rate on a ruler under it, its value large over a chevron, the others
     * beside it on the ruler, sliding as the knob turns) */
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    const int on = glfo_kind() != 0, kd = on ? glfo_kind() : glfo_last, dp = g[TP_LAMT] > 64 ? g[TP_LAMT] - 64 : 0;
    const int sh = GLFO_KSHAPE[kd] % (NGS + 1), rate = g[TP_LSPEED];
    const int now = on ? (int)(engine_glfo_now() * 12.0f) : 0;
    const float mo = morph_step(&glfo_morph, on);
    static float rp = -1.0f;                         /* (the ruler where it is: eased to the rate) */
    static uint32_t rp_t;
    ruler_ease(&rp, &rp_t, (float)rate);
    uint32_t h = hash_u(hash_u(2166136261u, 0x6F2u), (uint32_t)kd | (uint32_t)sh << 4 | (uint32_t)dp << 8 |
                                           (uint32_t)rate << 16 | (uint32_t)(now + 32) << 24);
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)(mo * 64.0f) << 10 | (uint32_t)on << 20 | (uint32_t)(rp * 16.0f) << 21);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* the carousel: the kind large, its neighbours faint */
            const uint16_t c = KNOB_C[1], dim = c565_mix(K_BG, c, 100);
            const char *nm = GLFO_KIND[kd];
            const int32_t wm = text_w(&FONT_31, nm), room = 120 - wm / 2 - 10 - 4;
            const int ps = glfo_pos(kd);
            text_c(120, 10, &FONT_31, nm, c);        /* (8 lower: clear of the frame, 2026-12-13) */
            for (int side = 0; side < 2; side++) {
                const int q = ps + (side ? 1 : -1);
                if (q < 0 || q >= NGLFO_KIND - 1)
                    continue;
                const char *n2 = GLFO_KIND[GLFO_ORD[q]];
                const felucca_font_t *f = text_w(&FONT_23, n2) <= room ? &FONT_23 : text_w(&FONT_21, n2) <= room ? &FONT_21 :
                                          text_w(&FONT_20, n2) <= room ? &FONT_20 : &FONT_18;
                const int32_t wn = text_w(f, n2), yy = 8 + (f == &FONT_23 ? 8 : f == &FONT_21 ? 9 : f == &FONT_20 ? 10 : 12);
                cv_text(side ? 120 + wm / 2 + 10 : 120 - wm / 2 - 10 - wn, yy, f, n2, dim);
            }
        }
        {                                            /* the picture: what it moves, the moving part RATE's colour, how
                                                      * far DEPTH's */
            const uint16_t rc = KNOB_C[3], dc = KNOB_C[2], fa = c565_mix(K_BG, K_DIM, 110);   /* (2026-12-13: RATE on
                                                      * KNOB 4, DEPTH on KNOB 3) */
            const float cy = 76.0f, dd = 0.25f + 0.75f * (float)dp / 63.0f, v = on ? (float)now / 12.0f : 0.0f;
            const float rt = (float)rate / 127.0f;   /* (0 the slowest, 1 the quickest) */
            pen_t pn = {0};
            switch (kd) {
            case 1: {                                /* vibrato: a note, its pitch swaying as deep as DEPTH; the up
                                                      * and down beside it in DEPTH's colour, as long */
                const float nx = 124.0f, am = 4.0f + 18.0f * (float)dp / 63.0f, ny = cy + 6.0f - v * am;
                for (int i = -2; i <= 2; i++)        /* (the staff's lines) */
                    cv_rect(90, (int32_t)cy + 6 + i * 10, 84, 1, fa);
                for (float a = 0.0f; a < 1.0f; a += 0.02f)   /* (the head, tilted, filled) */
                    cv_linef(nx, ny, nx + 11.0f * fm_sin_turns(a + 0.25f) + 3.0f * fm_sin_turns(a),
                             ny + 7.5f * fm_sin_turns(a) - 3.0f * fm_sin_turns(a + 0.25f), rc, 2.0f);
                cv_linef(nx + 10.0f, ny - 2.0f, nx + 10.0f, ny - 36.0f, rc, 2.8f);   /* (its stem, its flag) */
                bub_curve(nx + 10.0f, ny - 36.0f, nx + 24.0f, ny - 26.0f, nx + 19.0f, ny - 12.0f, rc, 2.8f);
                glfo_arrow(68.0f, cy + 1.0f, am + 6.0f, 1, dc);   /* (5 higher: air over the line, 2026-12-13) */   /* (left of the note, 2026-12-13) */
                break;
            }
            case 2: {                                /* tremolo: a tone loud and soft by turns (DEPTH's), a speaker
                                                      * with it; under it the double arrow of one swell, as long as
                                                      * the rate is slow (RATE's) */
                const float pw = 36.0f + 110.0f * (1.0f - rt), x0 = 20.0f, x1 = 220.0f;   /* (no speaker, 2026-12-13) */
                for (int i = 0; i <= (int)(x1 - x0); i++) {
                    float env = 1.0f - dd * 0.5f * (1.0f + fm_sin_turns((float)i / pw));
                    pen_to(&pn, x0 + (float)i, cy - 4.0f - 22.0f * (0.15f + 0.85f * env) * fm_sin_turns((float)i / 7.0f), dc);
                }
                glfo_arrow(x0 + pw * 0.75f, cy + 26.0f, pw * 0.5f, 0, rc);
                break;
            }
            case 3: {                                /* filter: a low-pass curve (RATE's), its corner sliding to and
                                                      * fro as far as the double arrow under it (DEPTH's) */
                const float ah = 60.0f * dd + 36.0f;   /* (the arrow's half length; its heads' tips at ah + 2) */
                const float fc = 120.0f + v * (ah + 2.0f - 33.0f), fy = cy + 8.0f;   /* (down: the arrow over it; the
                                                      * curved part, 33 px each side of the corner, swept to the arrow's
                                                      * tips, not its heads' feet, the user 2026-12-14) */
                cv_rect(20, (int32_t)fy + 20, 200, 1, fa);
                for (int i = 0; i <= 200; i++) {
                    float x = 20.0f + (float)i, d = (x - fc) / 22.0f;
                    float y = d < -1.5f ? fy - 22.0f : fy - 22.0f + 42.0f * fm_maxf(0.0f, d + 1.5f) * fm_maxf(0.0f, d + 1.5f) / 9.0f
                                                       - (d > -1.5f && d < 0.5f ? 8.0f * fm_sin_turns((d + 1.5f) / 4.0f) : 0.0f);
                    pen_to(&pn, x, y < fy + 20.0f ? y : fy + 20.0f, rc);
                }
                glfo_arrow(120.0f, cy - 24.0f, ah, 0, dc);   /* (wide: the curve's slope, wherever it
                                                      * goes, between its heads, 2026-12-13; over the curve, 2026-12-14) */
                break;
            }
            case 4: {                                /* pan: left and right, the sound a dot between them (RATE's);
                                                      * under it the double arrow as far as it goes (DEPTH's) */
                const float py = cy + 10.0f;         /* (down: the arrow over it, as the filter's, 2026-12-14) */
                for (int side = 0; side < 2; side++) {
                    const float sx = side ? 214.0f : 26.0f, d = side ? -1.0f : 1.0f;
                    cv_rect((int32_t)(sx - (side ? 0.0f : 7.0f)), (int32_t)py - 6, 7, 12, fa);
                    cv_poly((const float[]){sx, py - 6.0f, sx + 10.0f * d, py - 15.0f, sx + 10.0f * d, py + 15.0f, sx, py + 6.0f}, 4, fa);
                }
                cv_rect(60, (int32_t)py, 120, 1, fa);
                cv_dotf(120.0f + v * 60.0f * dd, py, 7.0f, rc);
                glfo_arrow(120.0f, cy - 24.0f, 60.0f * dd, 0, dc);   /* (as high as the filter's) */
                break;
            }
            default: {                               /* swell: the level rising again and again, a crescendo's
                                                      * hairpin each time, open as deep (DEPTH's), filling as it swells
                                                      * now (RATE's) */
                const float ph = on ? (v + 1.0f) * 0.5f : 1.0f;
                for (int r = 0; r < 3; r++) {
                    const float x0 = 24.0f + (float)r * 66.0f, w = 58.0f, hh = 24.0f * dd, xe = x0 + w * ph;
                    for (float x = x0 + 1.0f; x < xe; x += 1.0f) {
                        const float o = hh * (x - x0) / w;
                        cv_linef(x, cy - o, x, cy + o, c565_mix(K_BG, rc, 110), 1.0f);
                    }
                    cv_linef(x0, cy, x0 + w, cy - hh, dc, 2.6f);
                    cv_linef(x0, cy, x0 + w, cy + hh, dc, 2.6f);
                }
                break;
            }
            }
        }
        val_ruler(rp, 127, glfo_rate_text, KNOB_C[3]);   /* the rate's ruler (2026-12-13: a function, the FX's too) */
        knob1_switch(mo, KNOB_C[0]);                 /* (KNOB 1: on, framed; off, struck through, as Tuning's) */
        big_pass_end();
    }
}
/* Tuning: an octave of keys, C to B, each with its cents (under a white key, over a black one); the note name picked
 * light (framed when it is detuned), a detuned key in the track's ink and its cents bright; off: the detuned keys
 * dim, "off: equal temperament" under them */
/* a key whose lower third bends sideways by bend pixels at its foot (eased in: straight down to two thirds, then a
 * curve), row by row with soft edges */
static void bent_key(int32_t x, int32_t y, int32_t w, int32_t h, float bend, uint16_t c)
{
    /* (2026-11-16: the bend from half way down, eased in and out, and each row's edges from four sub-rows: smooth
     * however far it bends) */
    const float y2 = (float)y + (float)h * 0.45f, hb = (float)(y + h) - y2;
    for (int32_t j = y; j < y + h; j++) {
        float ls[4], ws[4], lmin = 1e9f, lmax = -1e9f, rmin = 1e9f, rmax = -1e9f;
        for (int s = 0; s < 4; s++) {
            float yy = (float)j + ((float)s + 0.5f) * 0.25f, u = yy < y2 ? 0.0f : (yy - y2) / hb;
            const float R = 3.0f, dy = (float)(y + h) - yy;   /* (the foot's corners rounded a little, the user
                                                      * 2026-12-18) */
            float in = 0.0f;
            if (dy < R) {
                const float q = R - dy;
                in = R - fm_sqrtf(R * R - q * q);
            }
            u = u > 1.0f ? 1.0f : u;
            ls[s] = (float)x + bend * u * u * (3.0f - 2.0f * u) * 0.5f + bend * u * u * 0.5f + in;
            ws[s] = (float)w - 2.0f * in;
            lmin = ls[s] < lmin ? ls[s] : lmin;
            lmax = ls[s] > lmax ? ls[s] : lmax;
            rmin = ls[s] + ws[s] < rmin ? ls[s] + ws[s] : rmin;
            rmax = ls[s] + ws[s] > rmax ? ls[s] + ws[s] : rmax;
        }
        {
            int32_t i0 = f_floor(lmin), i1 = f_floor(lmax) + 1, j0 = f_floor(rmin), j1 = f_floor(rmax) + 1;
            if (j0 - i1 > 0)
                cv_rect(i1, j, j0 - i1, 1, c);       /* (the middle: whole) */
            for (int32_t px = i0; px < i1 + 1 && px < j0 + 2; px++) {   /* the left edge */
                float cov = 0.0f;
                for (int s = 0; s < 4; s++) {
                    float a = ls[s] > (float)px ? ls[s] : (float)px, b = ls[s] + ws[s] < (float)(px + 1) ? ls[s] + ws[s] : (float)(px + 1);
                    cov += b > a ? b - a : 0.0f;
                }
                if (px < i1 || j0 - i1 <= 0)
                    cv_blend(px, j, c, (uint32_t)(cov * 64.0f));
            }
            for (int32_t px = j0 > i1 ? j0 : i1 + 1; px < j1; px++) {   /* the right edge */
                float cov = 0.0f;
                for (int s = 0; s < 4; s++) {
                    float a = ls[s] > (float)px ? ls[s] : (float)px, b = ls[s] + ws[s] < (float)(px + 1) ? ls[s] + ws[s] : (float)(px + 1);
                    cov += b > a ? b - a : 0.0f;
                }
                cv_blend(px, j, c, (uint32_t)(cov * 64.0f));
            }
        }
    }
}
#define TUNE_BEND 0.275f                             /* a key's foot at +-TUNE_CENTS: this much of its width aside */
/* a key's cents on an oval of KNOB 3's colour (KNOB 3 changes it): the picked key's full, the others' faint */
static void tune_num(int32_t cx, int32_t y, const char *t, int picked, int lit)
{
    int32_t w = text_w(&FONT_18, t) + 10, h = 18;    /* (half as large again, 2026-11-19) */
    if (t[0] == '0' && !t[1] && !picked) {           /* (in tune: no oval, 2026-11-16; the picked key's: its oval) */
        text_c(cx, cap_y(y - 1, h, &FONT_18), &FONT_18, t, lit ? K_TEXT : K_DIM);
        return;
    }
    cv_round(cx - w / 2, y - 1, w, h, 9, picked ? KNOB_C[2] : c565_mix(K_BG, KNOB_C[2], 70));
    text_c(cx, cap_y(y - 1, h, &FONT_18), &FONT_18, t, picked ? RGB(255, 255, 255) : lit ? K_TEXT : K_DIM);   /* (in the
                                                      * oval's middle) */
}
/* a knob's switch over a big card (Tuning's KNOB 1, Chords' KNOB 4), in that knob's colour: off, the card greyed under a stroke across it; on, a frame round
 * it; morph 0 .. 1 between (drawn back into its corners and on round the edge) */
static void knob1_switch(float morph, uint16_t sw_c)
{
        if (morph < 0.999f)                         /* off: the keys greyed under the stroke (fading as it turns
                                                          * into the frame) */
            shade(4, 3, 232, MAIN_H - 6, K_BG, (uint32_t)((1.0f - morph) * 170.0f));
        {   /* KNOB 1 (the switch) in its colour over the band: off, a stroke across it; on, a frame round it. Switched, the
             * stroke draws back into its two corners and runs on from them round the edge (or back), eased: the first of
             * the main band's own settings in the knobs' colours, 2026-11-16. The frame drawn a pixel at a time from its
             * distance to the edge (each pixel once: no beads where pieces overlap) */
            const float fx0 = 3.8f, fy0 = 2.8f, fx1 = 236.2f, fy1 = (float)MAIN_H - 2.8f, r = 4.8f, lw = 3.8f;   /* (thicker,
                                                      * 2026-11-16: plain to see) */
                                                         /* (on the paper's edge (begin_main: 2..238, 1..MAIN_H - 1,
                                                          * corners of 6): its outer side over the brown rim, nothing of
                                                          * the paper beyond it) */
            const float cx = (fx0 + fx1) * 0.5f, cy = (fy0 + fy1) * 0.5f, hx = (fx1 - fx0) * 0.5f, hy = (fy1 - fy0) * 0.5f;
            const float wl = 2.0f * hx - 2.0f * r, hl = 2.0f * hy - 2.0f * r, arc = r * 1.5707963f;
            const float L = 2.0f * wl + 2.0f * hl + 4.0f * arc;
            const float m = morph * morph * (3.0f - 2.0f * morph);   /* (eased) */
            const uint16_t c = sw_c;
            const float bx = fx0 + r * 0.2929f, by = fy1 - r * 0.2929f, tx = fx1 - r * 0.2929f, ty = fy0 + r * 0.2929f;
            if (m < 0.001f)                              /* the stroke whole (one line: no blob where halves meet) */
                cv_linef(bx, by, tx, ty, c, 3.6f);
            else if (m < 0.999f) {                       /* drawing back into its corners */
                float k = (1.0f - m) * 0.5f;
                cv_linef(bx, by, bx + (tx - bx) * k, by + (ty - by) * k, c, 3.6f);
                cv_linef(tx, ty, tx + (bx - tx) * k, ty + (by - ty) * k, c, 3.6f);
            }
            if (m > 0.001f) {                            /* the frame: from those corners (the arcs' middles) both ways */
                const float s0a = arc * 0.5f, s0b = 2.0f * arc + hl + wl + arc * 0.5f, reach = m * L * 0.25f + 1.0f;
                for (int32_t y = 0; y < MAIN_H; y++) {
                    int edge_row = (float)y < fy0 + r + 4.0f || (float)y > fy1 - r - 4.0f;
                    for (int32_t x = 0; x < 240; x++) {
                        float ax, ay, qx, qy, d, sd, s, v, da, db, al;
                        if (!edge_row && x > 9 && x < 230) {         /* (the middle rows: only near the sides) */
                            x = 229;
                            continue;
                        }
                        ax = (float)x + 0.5f - cx, ay = (float)y + 0.5f - cy;
                        qx = fm_fabsf(ax) - (hx - r), qy = fm_fabsf(ay) - (hy - r);
                        if (qx > 0.0f && qy > 0.0f)
                            d = f_sqrt1(qx * qx + qy * qy) - r;
                        else
                            d = (qx > qy ? qx : qy) - r;
                        sd = d;                                  /* (signed: outside the line > 0) */
                        d = fm_fabsf(d);
                        if (sd < 0.0f ? d > lw * 0.5f + 1.0f : sd > lw * 0.5f + 3.0f)
                            continue;
                        {                                        /* (outward: to the card's own edge, no further) */
                            float ex = fm_fabsf(ax) - (119.0f - 7.0f), ey = fm_fabsf(ay) - ((float)MAIN_H * 0.5f - 7.0f), ed;
                            ed = ex > 0.0f && ey > 0.0f ? f_sqrt1(ex * ex + ey * ey) - 7.0f : (ex > ey ? ex : ey) - 7.0f;
                            if (sd > 0.0f && ed > 0.0f)
                                continue;
                        }
                        if (qx > 0.0f && qy > 0.0f) {            /* a corner: how far round it */
                            float f = qx / (qx + qy);
                            s = ax > 0.0f ? (ay < 0.0f ? arc * f : arc + hl + arc * (1.0f - f))
                                          : (ay > 0.0f ? 2.0f * arc + hl + wl + arc * f : 3.0f * arc + 2.0f * hl + wl + arc * (1.0f - f));
                        } else if (qx > qy)                      /* the right edge down, the left one up */
                            s = ax > 0.0f ? arc + ((float)y + 0.5f - (fy0 + r)) : 3.0f * arc + hl + wl + ((fy1 - r) - (float)y - 0.5f);
                        else                                     /* the bottom edge leftward, the top one rightward */
                            s = ay > 0.0f ? 2.0f * arc + hl + ((fx1 - r) - (float)x - 0.5f)
                                          : 4.0f * arc + 2.0f * hl + wl + ((float)x + 0.5f - (fx0 + r));
                        da = fm_fabsf(s - s0a), db = fm_fabsf(s - s0b);
                        da = da > L * 0.5f ? L - da : da;
                        db = db > L * 0.5f ? L - db : db;
                        v = reach - (da < db ? da : db);         /* (its ends soft over a pixel) */
                        v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
                        al = sd > 0.0f ? 1.0f : lw * 0.5f + 0.5f - d;   /* (its outer side solid to the edge) */
                        al = al < 0.0f ? 0.0f : al > 1.0f ? 1.0f : al;
                        cv_blend(x, y, c, (uint32_t)(al * v * 256.0f));
                    }
                }
            }
        }
}
static float tune_morph = -1.0f;                     /* Tuning's stroke (0) to its frame (1); -1: not drawn yet */
static void draw_tune(void)
{

    static const uint8_t WHITE[7] = {0, 2, 4, 5, 7, 9, 11}, BLACK[5] = {1, 3, 6, 8, 10}, BAT[5] = {0, 1, 3, 4, 5};
    const int on = proj.tune_on != 0, sel = ui.tune_k % 12;
    uint32_t h;
    morph_step(&tune_morph, on);   /* (the switch:
                                                      * thirteen frames from stroke to frame) */
    tune_morph = tune_morph < 0.0f ? 0.0f : tune_morph > 1.0f ? 1.0f : tune_morph;
    h = hash_u(hash_u(2166136261u, 0x7E4Fu), (uint32_t)sel | (uint32_t)on << 4 | (uint32_t)(tune_morph * 64.0f) << 8);
    const int32_t x0 = 8, ww = 32, top = 30, wh = MAIN_H - top - 34, bw = 20, bh = wh * 3 / 5;   /* (no knobs' row:
                                                      * the whole band, 2026-11-16) */
    const uint16_t SEL_C = KNOB_C[1], SEL_T = c565_mix(KNOB_C[1], RGB(0, 0, 0), 170);
    char t[8];
    for (int k = 0; k < 12; k++)
        h = hash_u(h, (uint8_t)proj.tune[k]);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {   /* (taller than the canvas: two halves) */
        big_pass_begin(pass);
        for (int i = 0; i < 14; i++) {                   /* the white keys (plain: the black keys' boxes over them): the
                                                          * tuned ones above the others (untuned first, then tuned, each
                                                          * left to right) */
            int n = WHITE[i % 7], c = proj.tune[n], lit = c && on;
            if ((c != 0) != (i >= 7))
                continue;
            i %= 7;
            {
            int32_t x = x0 + i * ww;
            uint16_t fill = n == sel ? SEL_C : K_PANEL;   /* (picked: KNOB 2's colour; detuned: as it is, its bend
                                                          * says it, 2026-11-16) */
            float bd = (float)c / (float)TUNE_CENTS * (float)(ww - 2) * TUNE_BEND;   /* (detuned: its foot bent that way) */
            bent_key(x, top, ww, wh, bd, K_BG);          /* (a black edge: a key bent over its left neighbour lies on it,
                                                          * drawn left to right; the black keys over all of them) */
            if (c) {                                 /* (detuned: a brown frame round it, 2026-11-16) */
                bent_key(x + 1, top, ww - 2, wh, bd, RGB(150, 144, 136));   /* (neutral: no brown) */
                bent_key(x + 3, top + 2, ww - 6, wh - 4, bd, fill);   /* (its frame along the top too) */
            } else
                bent_key(x + 1, top, ww - 2, wh, bd, fill);
            text_c(x + ww / 2 + (int32_t)(bd * 0.8f), top + wh - 23, &FONT_18, NOTE_NAME[n], n == sel ? SEL_T : K_DIM);
            num_i(c, c > 0 ? s_cat(t, "+") : (t[0] = 0, t));
            tune_num(x + ww / 2, top + wh + 5, c ? t : "0", n == sel, lit);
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
            uint16_t fill = n == sel ? SEL_C : SKEUO ? RGB(84, 64, 46) : K_LINE;   /* (teyp:
                                                          * on paper the black keys dark) */
            float bd = (float)c / (float)TUNE_CENTS * (float)bw * TUNE_BEND;
            bent_key(x - 1, top, bw + 2, bh + 1, bd, K_BG);
            bent_key(x, top, bw, bh, bd, fill);
            num_i(c, c > 0 ? s_cat(t, "+") : (t[0] = 0, t));
            tune_num(x + bw / 2, top - 21, c ? t : "0", n == sel, lit);   /* (0 too) */
            text_c(x + bw / 2 + (int32_t)(bd * 0.8f), top + bh - 22, &FONT_18, NOTE_NAME[n], n == sel ? SEL_T : SKEUO ? K_BG : K_DIM);
            }
            if (c)
                i += 5;
        }
        knob1_switch(tune_morph, KNOB_C[0]);
        big_pass_end();
    }
}
static void draw_setup(void)
{
    char song_t[32];
    uint32_t h = hash_u(2166136261u + proj.clock, 0x5E700u | (uint32_t)proj_slot | (uint32_t)proj.usb_full << 4 | (uint32_t)seq.ext << 8 |
                                          (uint32_t)proj.send_notes << 17 |
                                          (uint32_t)proj.rsv[1] << 20 | (uint32_t)ui.dirty << 26);
    song_t[0] = 0;
    if (proj_slot < NPROJ)                           /* (saved by itself: autosave, ui.c) */
        s_cat(num_s((uint32_t)proj_slot + 1u, s_cat(song_t, "Song ")), ui.dirty ? ", unsaved" : ", saved");
    else
        s_cat(song_t, "no slot: SAVE TO");
    if (!begin_main(h))
        return;
    if (LARGE) {                                     /* large type: the rows the knobs under them do not show (clock,
                                                      * notes, theme: their values right there), at 15 px */
        setup_f = &LFONT_S;
        setup_row(1, "USB audio", USBA_NAME[proj.usb_full & 1u]);
        setup_row(17, "song", song_t);
        setup_f = 0;
        cv_blit(0, MAIN_Y);
        return;
    }
    setup_row(2, "USB audio", USBA_NAME[proj.usb_full & 1u]);
    setup_row(16, "song", song_t);
    setup_row(30, "theme", THEME_OF_PROJ()->name);
    cv_blit(0, MAIN_Y);
}
/* a dropout (the audio's block late: plat_xruns counted one): a small dot at the bottom right corner for two seconds */
static void draw_xrun_dot(void)
{
    static uint32_t seen, until;
    static uint8_t shown, init;
    uint32_t x = plat_xruns(), now = plat_ms();
    if (!init || x < seen) {                     /* (the first frame: what came before not shown) */
        init = 1;
        seen = x;
    }
    if (x != seen) {
        until = now + 2000u;
        seen = x;
    }
    if ((int32_t)(until - now) > 0) {            /* (every frame while on: over whatever the footer drew) */
        cv_begin(4, 4, c565_mix(K_PANEL, RGB(0, 0, 0), 60));   /* (on the footer's panel, its inside's colour) */
        cv_dotf(1.5f, 1.5f, 1.5f, K_REC);
        cv_blit(229, 233);
        shown = 1;
    } else if (shown) {
        shown = 0;
        ui.sig[4] = 0;                           /* (the footer drawn again where it was) */
    }
}
/* (2026-12-02) System Settings as a card: a column a knob, its picture, its name, its value; the load small above */
static void pic_skull_s(float cx, float cy, uint16_t c, float s)   /* (s: its size, 1 as drawn; the pulse, 2026-12-13) */
{
#define SK(v) ((int32_t)((v) * s + ((v) < 0.0f ? -0.5f : 0.5f)))
    cv_round((int32_t)cx + SK(-21.0f), (int32_t)cy + SK(-26.0f), SK(42.0f), SK(36.0f), SK(18.0f), c);
    cv_round((int32_t)cx + SK(-13.0f), (int32_t)cy + SK(2.0f), SK(26.0f), SK(17.0f), SK(5.0f), c);
    cv_dotf(cx - 9.0f * s, cy - 9.0f * s, 6.0f * s, K_BG);
    cv_dotf(cx + 9.0f * s, cy - 9.0f * s, 6.0f * s, K_BG);
    {
        const float n[6] = {cx, cy - 1.0f * s, cx - 3.5f * s, cy + 5.0f * s, cx + 3.5f * s, cy + 5.0f * s};
        cv_poly(n, 3, K_BG);
    }
    for (int i = 0; i < 3; i++)                      /* (its teeth) */
        cv_rect((int32_t)cx + SK(-6.0f + (float)i * 5.0f), (int32_t)cy + SK(11.0f), SK(2.0f), SK(8.0f), K_BG);
#undef SK
}
static void pic_skull(float cx, float cy, uint16_t c) { pic_skull_s(cx, cy, c, 1.0f); }
static uint8_t hc_fill;                              /* HARDCORE's skull turned full as the heart (0 .. HEART_N) */
static uint32_t hc_t;                                /* switched on: when (its pulse, three times, as the heart's) */
static float hc_pulse(void)
{
    uint32_t t;
    if (!hc_t)
        return 0.0f;
    t = plat_ms() - hc_t;
    if (t >= 3u * 220u) {
        hc_t = 0;
        return 0.0f;
    }
    return 1.0f + 0.3f * fm_sinf(FM_PI * (float)(t % 220u) / 220.0f);
}
static void pic_sun(float cx, float cy, int lv, uint16_t c)   /* (lv of 10 rays lit) */
{
    static const float U[10][2] = {{0.0f, -1.0f}, {0.588f, -0.809f}, {0.951f, -0.309f}, {0.951f, 0.309f},
                                   {0.588f, 0.809f}, {0.0f, 1.0f}, {-0.588f, 0.809f}, {-0.951f, 0.309f},
                                   {-0.951f, -0.309f}, {-0.588f, -0.809f}};
    const uint16_t f = c565_mix(K_BG, c, 70);
    cv_dotf(cx, cy, 12.0f, c);
    for (int i = 0; i < 10; i++)
        cv_linef(cx + U[i][0] * 17.0f, cy + U[i][1] * 17.0f, cx + U[i][0] * 26.0f, cy + U[i][1] * 26.0f,
                 i < lv ? c : f, 3.2f);
}
static uint8_t usb_quiet;                            /* (the start's switch to MIDI: its "plug in a keyboard" unsaid) */
static int8_t usb_want = -1;                         /* (USB PORT turned: computer 0, MIDI 1; -1 not yet) */
static void pic_usb(float cx, float cy, uint16_t c)
{
    cv_round((int32_t)cx - 9, (int32_t)cy - 26, 18, 20, 2, c);   /* (its metal end) */
    cv_rect((int32_t)cx - 6, (int32_t)cy - 23, 12, 14, K_BG);
    cv_rect((int32_t)cx - 4, (int32_t)cy - 20, 3, 3, c);
    cv_rect((int32_t)cx + 1, (int32_t)cy - 20, 3, 3, c);
    cv_round((int32_t)cx - 12, (int32_t)cy - 7, 24, 22, 4, c);   /* (its grip) */
    cv_linef(cx, cy + 15.0f, cx, cy + 22.0f, c, 5.0f);
    cv_linef(cx, cy + 22.0f, cx + 8.0f, cy + 30.0f, c, 4.0f);   /* (the cable) */
}
/* DEBUG (2026-12-18; after System, unlocked for this boot by the lowest and highest key held together on System):
 * what the audio and the main loop did since the counts were cleared (KNOB 1), all of it ("all") and while a take
 * was recording ("rec"), to read after a crackle. Counted each frame from what the platform and the engine count:
 * dropouts (the audio's block late, plat_xruns), samples clipped at the output (eng_dbg_clip), the load's peak, the
 * voices at most, notes that took a voice by the load check (synth_load_steals), the guard's voice cuts
 * (eng_guard_count), flash saves and the longest (a save stops the code read from flash: the audio too), the longest
 * time the app kept interrupts off (the device's lock_max) and its caller, the longest frame of the main loop, the
 * takes and the time recorded */
#ifndef PLAT_HOST
extern uint32_t lock_max, lock_from, store_n, store_max_ms, store_last_ms;
#else
static uint32_t lock_max, lock_from, store_n, store_max_ms, store_last_ms;
#endif
enum { DB_XRUN, DB_CLIP, DB_LOAD, DB_VOICES, DB_STEAL, DB_GUARD, DB_SAVES, DB_SAVE_MS, DB_LOCK_US, DB_FRAME_MS,
       DB_TAKES, DB_REC_S, DB_N };
static uint32_t dbg_v[2][DB_N], dbg_lock_from[2];
static uint32_t dbg_prev[5], dbg_frame_t, dbg_rec_ms;
static uint8_t dbg_was_rec;
static void dbg_reset(void)
{
    memset(dbg_v, 0, sizeof dbg_v);
    dbg_lock_from[0] = dbg_lock_from[1] = 0;
    dbg_prev[0] = plat_xruns(), dbg_prev[1] = eng_dbg_clip, dbg_prev[2] = synth_load_steals;
    dbg_prev[3] = eng_guard_count, dbg_prev[4] = store_n;
    lock_max = 0;
    dbg_rec_ms = 0;
}
static void dbg_max(int r, int i, uint32_t v)
{
    if (v > dbg_v[0][i])
        dbg_v[0][i] = v;
    if (r && v > dbg_v[1][i])
        dbg_v[1][i] = v;
}
static void dbg_add(int r, int i, uint32_t d)
{
    dbg_v[0][i] += d;
    if (r)
        dbg_v[1][i] += d;
}
static void dbg_service(void)                         /* each frame (ui_frame's first): the counts on */
{
    static uint8_t started;
    const uint32_t now = plat_ms();
    const int r = seq.rec != 0;
    uint32_t c[5];
    if (!started) {
        started = 1;
        dbg_reset();
        dbg_frame_t = now;
        return;
    }
    c[0] = plat_xruns(), c[1] = eng_dbg_clip, c[2] = synth_load_steals, c[3] = eng_guard_count, c[4] = store_n;
    dbg_add(r, DB_XRUN, c[0] - dbg_prev[0]);
    dbg_add(r, DB_CLIP, c[1] - dbg_prev[1]);
    dbg_add(r, DB_STEAL, c[2] - dbg_prev[2]);
    dbg_add(r, DB_GUARD, c[3] - dbg_prev[3]);
    if (c[4] != dbg_prev[4]) {
        dbg_add(r, DB_SAVES, c[4] - dbg_prev[4]);
        dbg_max(r, DB_SAVE_MS, store_last_ms);
    }
    memcpy(dbg_prev, c, sizeof c);
    dbg_max(r, DB_LOAD, plat_cpu_peak_pct());
    dbg_max(r, DB_VOICES, eng_voices);
    {                                                 /* (the lock's longest since the last frame, its caller) */
        const uint32_t lm = lock_max, lf = lock_from;
        lock_max = 0;
        if (lm > dbg_v[0][DB_LOCK_US])
            dbg_lock_from[0] = lf;
        if (r && lm > dbg_v[1][DB_LOCK_US])
            dbg_lock_from[1] = lf;
        dbg_max(r, DB_LOCK_US, lm);
    }
    dbg_max(r, DB_FRAME_MS, now - dbg_frame_t);
    if (r) {
        dbg_rec_ms += now - dbg_frame_t;
        dbg_v[0][DB_REC_S] = dbg_v[1][DB_REC_S] = dbg_rec_ms / 1000u;
    }
    if (r && !dbg_was_rec)
        dbg_v[0][DB_TAKES]++, dbg_v[1][DB_TAKES]++;
    dbg_was_rec = (uint8_t)r;
    dbg_frame_t = now;
}
static char *hex_s(uint32_t v, char *b)
{
    for (int i = 7; i >= 0; i--)
        *b++ = "0123456789abcdef"[v >> (4 * i) & 15u];
    *b = 0;
    return b;
}
static void draw_debug(void)
{
    static const char *const NM[DB_N] = {"dropouts", "clipped samples", "audio peak %", "voices at most", "load steals",
                                         "guard cuts", "flash saves", "longest save ms", "irq off at most us",
                                         "longest frame ms", "takes", "recorded s"};
    uint32_t h = 2166136261u;
    for (int i = 0; i < DB_N; i++)
        h = hash_u(hash_u(h, dbg_v[0][i]), dbg_v[1][i]);
    h = hash_u(hash_u(h, dbg_lock_from[0]), dbg_lock_from[1] ^ (uint32_t)MAIN_H << 24);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        const int32_t rh = 12, y0 = 1, xa = 172, xr = 230;
        text_r(xa, y0, &FONT_12B, "ALL", K_DIM);
        text_r(xr, y0, &FONT_12B, "REC", K_SEL);
        for (int i = 0; i <= DB_N; i++) {
            const int32_t y = y0 + (i + 1) * rh;
            char a[12], b[12];
            if (i == DB_N) {                          /* (the longest lock's caller: an address in the .dis) */
                cv_text(8, y, &FONT_12, "irq off from", K_TEXT);
                hex_s(dbg_lock_from[0], a), hex_s(dbg_lock_from[1], b);
                text_r(xa, y, &FONT_12, a + 1, K_TEXT);
                text_r(xr, y, &FONT_12, b + 1, K_SEL);
                break;
            }
            num_s(dbg_v[0][i], a), num_s(dbg_v[1][i], b);
            cv_text(8, y, &FONT_12, NM[i], K_TEXT);
            text_r(xa, y, &FONT_12, a, K_TEXT);
            text_r(xr, y, &FONT_12, b, K_SEL);
        }
        big_pass_end();
    }
}
/* MIDI (2026-12-18; after DEBUG, unlocked with it): KNOB 1 the USB port HOST (a keyboard plugged into the FM-1) or
 * DEVICE (the FM-1 plugged into a computer); under it what the host saw at its last probe (usb_host.c uh_dg) and the
 * MIDI through USB both ways, to tell why a device says "no USB MIDI" */
static void draw_mididbg(void)
{
    static const char *const ST[10] = {"-", "no device descriptor", "set address failed", "no config header",
                                       "config read failed", "no MIDI interface", "set config failed",
                                       "set interface failed", "MIDI ok", "a hub"};
    const int hs = plat_usb_host_state();
    const int host = usb_want >= 0 ? usb_want : hs != USBH_OFF;
    const uint16_t *dg = plat_usb_host_diag();
    const uint32_t ni = plat_midi_count(PORT_USB, 0), no = plat_midi_count(PORT_USB, 1);
#ifdef APP_USB_HOST_NAME
    const char *nm = plat_usb_host_name();
#else
    const char *nm = "";                             /* (the device's name read only with APP_USB_HOST_NAME) */
#endif
    uint32_t h = hash_u(hash_u(2166136261u, 0x3D1Du), (uint32_t)hs | (uint32_t)host << 4 | (uint32_t)MAIN_H << 8 |
                        (uint32_t)(ui.page == P_MIDIDIAG) << 29 | (uint32_t)midi_out_on << 30 | (uint32_t)dbg_on << 31);
    for (int i = 0; i < 8; i++)
        h = hash_u(h, dg[i]);
    h = hash_s(hash_u(hash_u(h, ni), no), nm);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        for (int r = 0; r < 2 && ui.page == P_MIDIDBG; r++) {   /* HOST, DEVICE: the pick framed (as System's USB
                                                      * list) */
            const int32_t cx = 62 + r * 116, fw = 104;
            const int pk = host == (r == 0);
            const uint16_t c = KNOB_C[0];
            if (pk)
                cv_frame(cx - fw / 2, 4, fw, 30, 6, c, K_BG);
            text_c(cx, cap_y(4, 29, &FONT_21), &FONT_21, r ? "DEVICE" : "HOST", pk ? c : c565_mix(K_BG, c, 120));
        }
        if (ui.page == P_MIDIDBG) {                  /* MIDI: the plug, MIDI's arrows out of and into it: out KNOB 2's,
                                                      * faint while MIDI OUT is off (back, the user 2026-12-19) */
            const float cx = 74.0f, cy = 107.0f;   /* (the group in the card's middle, measured) */
            pic_usb(cx, cy, K_DIM);
            for (int a = 0; a < 2; a++) {
                const uint16_t oc = a ? K_DIM : midi_out_on ? KNOB_C[1] : c565_mix(K_BG, KNOB_C[1], 90);
                const float ay = a ? cy + 20.0f : cy - 20.0f, x0 = cx + 26.0f, x1 = cx + 66.0f,
                            tip = a ? x0 : x1, bk = a ? x0 + 14.0f : x1 - 14.0f;
                const float hd[6] = {tip, ay, bk, ay - 9.0f, bk, ay + 9.0f};
                cv_linef(a ? bk - 1.0f : x0, ay, a ? x1 : bk + 1.0f, ay, oc, 5.0f);
                cv_poly(hd, 3, oc);
                cv_text((int32_t)x1 + 10, cap_y((int32_t)ay - 14, 29, &FONT_23), &FONT_23, a ? "in" : "out", oc);
            }
        } else {                                     /* MIDI Diag: what the host saw at its last try (the keyboard's
                                                      * test, 2026-12-18; its own page, the user 2026-12-19) */
            static const char *const HS[3] = {"off", "looking", "connected"};
            char v[12][24];
            const char *L[12] = {"host", "device", "probe", "VID:PID", "config bytes", "device class", "interfaces",
                                 "MIDI ep in/out", "probes", "MIDI in, USB", "MIDI out, USB", "MIDI OUT"};
            const int32_t rh = 14, y0 = 8;
            for (int i = 0; i < 12; i++)
                v[i][0] = 0;
            s_cat(v[0], HS[hs < 3 ? hs : 0]);
            s_cat(v[1], nm[0] ? nm : "-");
            s_cat(v[2], ST[dg[0] < 10 ? dg[0] : 0]);
            hex_s((uint32_t)dg[1] << 16 | dg[2], v[3] + 1);   /* (VVVVPPPP: a colon put between) */
            for (int i = 0; i < 4; i++)
                v[3][i] = v[3][i + 1];
            v[3][4] = ':';
            num_s(dg[3], v[4]);
            num_s(dg[4], v[5]);
            num_s(dg[6], v[6]);
            num_s(dg[7] & 255u, s_cat(num_s(dg[7] >> 8, v[7]), " / "));
            num_s(dg[5], v[8]);
            num_s(ni, v[9]);
            num_s(no, v[10]);
            s_cat(v[11], midi_out_on ? "on" : "off");
            for (int i = 0; i < 12; i++) {
                cv_text(8, y0 + i * rh, &FONT_12, L[i], K_TEXT);
                text_r(232, y0 + i * rh, &FONT_12, v[i], i == 2 ? KNOB_C[0] : i == 11 ? KNOB_C[1] : K_DIM);
            }
        }
        big_pass_end();
    }
}
static uint32_t status_peak;                          /* the highest peak shown since the screen reader said it (ui.c) */
static void draw_status(void)
{
    const uint32_t peak = plat_cpu_peak_pct();
    const int hc = (proj.rsv[3] & HARDCORE) != 0, lv = bright_level();
    const int usb = 0, nc = 2;                       /* (the USB port, MIDI OUT: the page MIDI, 2026-12-18) */
    if (peak > status_peak)
        status_peak = peak;
    uint32_t h = hash_u(2166136261u, 0x57A01u);   /* (no load line: the page still between turns, 2026-12-18) */
    const float hp = hc_pulse();
    h = hash_u(h, (uint32_t)hc | (uint32_t)lv << 1 | (uint32_t)usb << 5 | (uint32_t)d909_res_ok() << 7 | (uint32_t)MAIN_H << 8);
    h = hash_u(h, (uint32_t)hc_fill | (uint32_t)(hp * 64.0f) << 8 | 0u);
    if (!big_begin(h))
        return;
    /* (no "909 cymbals missing": no factory samples asked for, 2026-12-18) */
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        for (int q = 0; q < nc; q++) {
            const int32_t cx = q ? 172 : 68;   /* ("hardcore" clear of the edge) */   /* (a little left: room for the USB list's frame, 2026-12-13) */
            const uint16_t c = KNOB_C[q];
            char v[12];
            const char *nm = q == 0 ? "hardcore" : "bright";
            v[0] = 0;
            if (q == 0) {                            /* (the three pictures' middles level, measured 2026-12-13) */
                /* (as the heart, 2026-12-13: off, faint, turned it fills from below; full, on, three pulses) */
                pic_skull_s((float)cx, 69.5f, hc ? c : c565_mix(K_BG, c, 90), hp > 0.0f ? hp : 1.0f);
                if (!hc && hc_fill) {
                    const int32_t y0 = cv_y0, top = 69 - 26, bot = 69 + 19,
                                  lvl = bot - (bot - top) * (int32_t)hc_fill / HEART_N;
                    if (lvl + cv_oy > cv_y0)
                        cv_y0 = lvl + cv_oy;
                    if (cv_y0 < cv_y1)
                        pic_skull((float)cx, 69.5f, c);
                    cv_y0 = y0;
                }
                s_cat(v, hc ? "on" : "off");
            } else if (q == 1) {
                pic_sun((float)cx, 65.0f, lv, c);
                s_cat(num_s((uint32_t)bright_pct(), v), "%");
            }
            if (q == 0)                              /* (HARDCORE: its name alone, a face larger, faint when off;
                                                      * BRIGHT: its percent alone, in the knob's colour, 2026-12-02) */
                text_c(cx, 116, &FONT_21, nm, hc ? c : c565_mix(K_BG, c, 90));
            else if (q == 1)
                (void)v;                             /* (no percent: the sun says it, the user 2026-12-13) */
        }
        big_pass_end();
    }
}

/* step record on a play page: the cursor's bar as a strip of 16 cells along the main band's foot, so the
 * keys' writes are not blind */
#define RS_H 16
static void ink_follow(void)                         /* another track: its ink, every band drawn again */
{
    /* (two rows of knobs: each page keeps its row; the upper after a reboot or a new song) */
    int trk = sel_trk();
    const bands_t *b = &BANDS[!loom_type(large_type()) ? (lst.open || ui.card ? 0 : seq_tools() || pfx_mode() ? 4
                                                          : fx_delay_page(ui.page) || filter_card(ui.page) || kit_filter_card(ui.page) || env_card(ui.page) ||
                                                            pitch_card(ui.page) || play_card(ui.page) || adjust_card(ui.page) || ukit_card(ui.page) || ui.page == P_MASTER3 ? 5   /* (a delay, the
                                                      * Filter: one card, 2026-11-16/18) */
                                                          : ui.page == P_SAVE || ask_gauge_on() || ui.page == P_CHORDS || ui.page == P_SCALE ||
                                                            ui.page == P_STEP || ui.page == P_CHAIN ||
                                                            (ui.page == P_PLAYERS && !is_aux(trk) && !is_drum(trk)) ||
                                                            ui.page == P_SOUND || ui.page == P_REFINE || ui.page == P_SREC ||
                                                            ui.page == P_CHARACTER || (is_drum(trk) && ui.page == P_PLAY) ||
                                                            ui.page == P_STATUS || ui.page == P_GLFO || ui.page == P_DEBUG || ui.page == P_MIDIDBG || ui.page == P_MIDIDIAG ||
                                                            ui.page == P_ARRANGE ? 5   /* (Projects,
                                                      * Chords: one card, 2026-11-17) */
                                                          : two_rows_page(ui.page) ? 3
                                                          : ui.page == P_METRO || ui.page == P_CLICK || ui.page == P_QUANT || ui.page == P_TEMPO || ui.page == P_TUNE ||
                                                            ui.page == P_MIX || ui.page == P_MASTER ||
                                                            ui.page == P_GFX ||
                                                            ui.page == P_SENDS ? 5
                                                          : 0) : 1];
                                                     /* (large type: its faces there, gfx_thetapesuite.c; ENV's Filter: two
                                                      * rows of knobs, but for a list or a card: they take the
                                                      * normal bands, a list two of MAIN_H at most) */
    theme = THEME_OF_PROJ();
    for (int k = 0; k < 4; k++)                      /* (their shadow: gfx_thetapesuite.c loom_fx) */
        loom_ink[k] = KNOB_C[k];
    skeuo_on = theme == &THEMES[THEME_TEYP];
    cv_grain(SKEUO ? K_BG : 0);                      /* (teyp: the background's walnut grain) */
    if (k_th == theme && k_now == trk_ink(trk) && band == b)
        return;
    if (k_th != theme || band != b) {                /* another theme or layout: the gaps between the bands filled (only
                                                      * them: the bands are all drawn again over what was there, so the
                                                      * screen never goes blank between, no flicker, 2026-11-17) */
        uint8_t cov[240] = {0};
        const int16_t sp[2][2] = {{0, b->hdr_h}, {b->main_y, (int16_t)(b->main_y + b->main_h)}};   /* (only these are
                                                      * drawn whole every time; the tag, the knobs' row, the hints may
                                                      * leave rows of what was there: cleared, 2026-11-17) */
        for (int i = 0; i < 2; i++)
            for (int y = sp[i][0]; y < sp[i][1] && y < 240; y++)
                cov[y] = 1;
        if (knob_foot() && b->enc_y != b->foot_y && !lst.open && !ui.card && (!ui.ask || ask_gauge_on()))   /* (the knobs' hints: drawn whole, two rows
                                                      * from ENC_Y to the foot: not cleared first, no blink of the
                                                      * hints on a page turn, 2026-11-18) */
            for (int y = b->enc_y; y < b->enc_y + 2 * BOT_LH && y < 240; y++)
                cov[y] = 1;
        for (int y = 0; y < 240;) {
            int e = y;
            if (cov[y]) {
                y++;
                continue;
            }
            while (e < 240 && !cov[e])
                e++;
            lcd_fill(0, (uint32_t)y, 240, (uint32_t)(e - y), K_BG);
            y = e;
        }
    }
    band = b;
    k_th = theme;
    k_now = trk_ink(trk);
    k_tint = trk_tint(trk);
    k_mid = ink_mix(k_now, theme->mid);
    for (uint32_t i = 0; i < sizeof ui.sig / sizeof ui.sig[0]; i++)
        ui.sig[i] ^= 0x5A5A5A5Au;
}
static void sel_key(int32_t bx, float sy, int down, const char *word);
static const felucca_font_t *sk_kf, *sk_wf;          /* (sel_key's faces: 0 the usual 12 and 15) */
static void text_scaled(int32_t cx, int32_t y, const felucca_font_t *f, const char *t, uint16_t c, float sc);
/* a filled polygon, smooth (each pixel 4 x 4 samples, even-odd), only its rows in the band drawn now */
static void cv_poly(const float *p, int n, uint16_t c)
{
    float x0 = p[0], x1 = p[0], y0 = p[1], y1 = p[1];
    for (int i = 1; i < n; i++) {
        x0 = fm_minf(x0, p[2 * i]), x1 = fm_maxf(x1, p[2 * i]);
        y0 = fm_minf(y0, p[2 * i + 1]), y1 = fm_maxf(y1, p[2 * i + 1]);
    }
    int32_t ya = (int32_t)y0 - 1, yb = (int32_t)y1 + 1;
    if (ya < cv_y0 - cv_oy)
        ya = cv_y0 - cv_oy;
    if (yb > cv_y1 - cv_oy - 1)
        yb = cv_y1 - cv_oy - 1;
    for (int32_t y = ya; y <= yb; y++)
        for (int32_t x = (int32_t)x0 - 1; x <= (int32_t)x1 + 1; x++) {
            uint32_t hit = 0;
            for (int sy = 0; sy < 4; sy++) {
                float py = (float)y + 0.125f + 0.25f * (float)sy;
                for (int sx = 0; sx < 4; sx++) {
                    float px = (float)x + 0.125f + 0.25f * (float)sx;
                    int in = 0;
                    for (int i = 0, j = n - 1; i < n; j = i++) {
                        float xi = p[2 * i], yi = p[2 * i + 1], xj = p[2 * j], yj = p[2 * j + 1];
                        if ((yi > py) != (yj > py) && px < (xj - xi) * (py - yi) / (yj - yi) + xi)
                            in = !in;
                    }
                    hit += (uint32_t)in;
                }
            }
            if (hit)
                cv_blend(x, y, c, hit * 16u);
        }
}
/* Projects' question (2026-11-17): a gauge; KNOB 1 swings its needle (green, KNOB 1's) over an arc, YES at its left end,
 * NO at its right; resting a second in an end's field answers, its word blinking meanwhile (the fields, the words:
 * neutral, never green). The arc
 * from -GA to GA degrees about (gx, gy) */
#define GA 80.0f
static void gauge_arc(float gx, float gy, float r, float a0, float a1, float w, uint16_t c)   /* (degrees, 0 up) */
{
    /* a band of the ring r +- w/2 between the rays at a0, a1 (< 180 apart): each pixel as much as it is covered (the
     * ring's edges by radius, its ends straight along their rays) */
    float u0 = a0 / 360.0f, u1 = a1 / 360.0f, s0 = fm_sin_turns(u0), c0 = fm_sin_turns(u0 + 0.25f), s1 = fm_sin_turns(u1),
          c1 = fm_sin_turns(u1 + 0.25f), ro = r + w * 0.5f, ri = r - w * 0.5f;
    int32_t ya = (int32_t)(gy - ro) - 1, yb = (int32_t)gy + 1;
    if (ya < cv_y0 - cv_oy)
        ya = cv_y0 - cv_oy;
    if (yb > cv_y1 - cv_oy - 1)
        yb = cv_y1 - cv_oy - 1;
    for (int32_t y = ya; y <= yb; y++)
        for (int32_t x = (int32_t)(gx - ro) - 1; x <= (int32_t)(gx + ro) + 1; x++) {
            float px = (float)x + 0.5f - gx, py = (float)y + 0.5f - gy, d2 = px * px + py * py, d, e0, e1, cv;
            if (d2 > (ro + 1.0f) * (ro + 1.0f) || d2 < (ri - 1.0f) * (ri - 1.0f))
                continue;
            d = fm_sqrtf(d2);
            e0 = px * c0 + py * s0;                  /* (past the ray at a0: > 0; before the ray at a1: < 0) */
            e1 = -(px * c1 + py * s1);
            cv = fm_minf(fm_minf(ro - d, d - ri), fm_minf(e0, e1)) + 0.5f;
            if (cv > 0.0f)
                cv_blend(x, y, c, cv >= 1.0f ? 256u : (uint32_t)(cv * 256.0f));
        }
}
/* by the gauge's ends: a skull (YES: erased for good) and a dove of peace (NO: nothing happens); comic, inked, cream */
static void poly_ink(const float *p, int n, uint16_t fill)
{
    cv_poly(p, n, fill);
    for (int i = 0, j = n - 1; i < n; j = i++)
        cv_linef(p[2 * j], p[2 * j + 1], p[2 * i], p[2 * i + 1], K_TEXT, 1.6f);
}
static void comic_skull(float cx, float cy)
{
    const uint16_t INK = K_TEXT, CR = RGB(250, 244, 230);
    for (int s = -1; s <= 1; s += 2) {               /* the crossed bones behind it */
        float ax = cx - 14.0f * (float)s, ay = cy + 4.0f, bx = cx + 14.0f * (float)s, by = cy + 19.0f;
        cv_linef(ax, ay, bx, by, INK, 5.0f);
        cv_dotf(ax, ay, 3.4f, INK), cv_dotf(bx, by, 3.4f, INK);
    }
    for (int s = -1; s <= 1; s += 2) {
        float ax = cx - 14.0f * (float)s, ay = cy + 4.0f, bx = cx + 14.0f * (float)s, by = cy + 19.0f;
        cv_linef(ax, ay, bx, by, CR, 2.4f);
        cv_dotf(ax, ay, 2.0f, CR), cv_dotf(bx, by, 2.0f, CR);
    }
    cv_dotf(cx, cy - 2.0f, 12.6f, INK);              /* the skull, its jaw */
    cv_round((int32_t)cx - 7, (int32_t)cy + 5, 14, 10, 3, INK);
    cv_dotf(cx, cy - 2.0f, 11.0f, CR);
    cv_round((int32_t)cx - 6, (int32_t)cy + 5, 12, 9, 3, CR);
    cv_dotf(cx - 4.6f, cy - 1.0f, 3.4f, INK), cv_dotf(cx + 4.6f, cy - 1.0f, 3.4f, INK);   /* its eyes, its nose */
    {
        const float no[6] = {cx, cy + 3.0f, cx - 1.8f, cy + 6.2f, cx + 1.8f, cy + 6.2f};
        cv_poly(no, 3, INK);
    }
    for (int k = -1; k <= 1; k++)                    /* its teeth */
        cv_linef(cx + 3.0f * (float)k, cy + 9.0f, cx + 3.0f * (float)k, cy + 13.0f, INK, 1.0f);
}
static void comic_dove(float cx, float cy, float dir)   /* (dir -1: looking left) */
{
    const uint16_t CR = RGB(252, 250, 244), OL = RGB(122, 128, 70), BK = RGB(214, 150, 60);
#define DV(x, y) cx + dir * (x), cy + (y)
    const float tail[6] = {DV(-9.0f, 1.0f), DV(-21.0f, -3.0f), DV(-19.0f, 7.0f)};
    const float body[16] = {DV(-11.0f, 2.0f), DV(-6.0f, -3.0f), DV(3.0f, -4.0f), DV(9.0f, -3.0f), DV(11.0f, 2.0f),
                            DV(6.0f, 7.0f), DV(-2.0f, 8.0f), DV(-8.0f, 6.0f)};
    const float wing[10] = {DV(-5.0f, -1.0f), DV(5.0f, -2.0f), DV(1.0f, -12.0f), DV(-6.0f, -19.0f), DV(-9.0f, -10.0f)};
    const float beak[6] = {DV(14.5f, -6.0f), DV(19.5f, -4.0f), DV(14.5f, -2.5f)};
    cv_linef(DV(17.0f, -4.0f), DV(25.0f, 4.0f), OL, 1.6f);   /* the olive twig in its beak, its leaves */
    cv_dotf(DV(21.0f, -1.0f), 2.2f, OL), cv_dotf(DV(24.0f, 2.0f), 2.2f, OL), cv_dotf(DV(19.0f, 1.5f), 2.0f, OL);
    poly_ink(tail, 3, CR);
    poly_ink(body, 8, CR);
    cv_dotf(DV(11.0f, -4.0f), 6.0f, K_TEXT);         /* its head */
    cv_dotf(DV(11.0f, -4.0f), 4.4f, CR);
    cv_linef(DV(4.0f, -1.5f), DV(9.0f, -2.5f), CR, 3.0f);   /* (head and body one) */
    poly_ink(beak, 3, BK);
    cv_dotf(DV(12.0f, -5.0f), 1.3f, K_TEXT);         /* its eye */
    poly_ink(wing, 5, CR);
#undef DV
}
static void draw_gauge(int d, float prog)
{
    const float gx = 120.0f, gy = 150.0f, R = 84.0f, zone = GA * ((float)ASK_ZONE - 0.5f) / (float)ASK_DIAL;   /* (the
                                                      * field where the needle counts as in it) */
    const uint16_t TRACK = c565_mix(K_BG, K_TEXT, 36), FIELD = c565_mix(K_BG, K_TEXT, 92), INK = K_TEXT;
    float ang = GA * (float)d / (float)ASK_DIAL, u = ang / 360.0f, sn = fm_sin_turns(u), cs = fm_sin_turns(u + 0.25f);
    comic_skull(24.0f, 50.0f);                       /* (by YES: gone for good; by NO: peace; over the arc's ends) */
    comic_dove(212.0f, 54.0f, -1.0f);
    gauge_arc(gx, gy, R, -GA, GA, 14.0f, TRACK);     /* the arc, its two fields at the ends */
    gauge_arc(gx, gy, R, -GA, -zone, 14.0f, FIELD);
    gauge_arc(gx, gy, R, zone, GA, 14.0f, FIELD);
    for (int k = -10; k <= 10; k++) {                /* its ticks, inside */
        float t = GA * (float)k / 10.0f / 360.0f, r0 = R - 13.0f, r1 = R - (k % 5 ? 17.0f : 21.0f);
        cv_linef(gx + r0 * fm_sin_turns(t), gy - r0 * fm_sin_turns(t + 0.25f), gx + r1 * fm_sin_turns(t),
                 gy - r1 * fm_sin_turns(t + 0.25f), INK, k % 5 ? 1.2f : 1.8f);
    }
    for (int w = 0; w < 2; w++) {                    /* YES, NO; resting in its field: the word blinks with TAP's
                                                      * strokes (three either side, fanned; 4 times a second) till the
                                                      * second is up */
        const char *wd = w ? "NO" : "YES";
        int32_t cx = w ? 206 : 34, tw = text_w(&FONT_15B, wd);
        int lit = prog > 0.0f && (w ? d > 0 : d < 0) && !((int)(prog * 8.0f) & 1);
        text_c(cx, 158, &FONT_15B, wd, INK);
        if (lit)
            for (int si = -1; si <= 1; si += 2)
                for (int k = 0; k < 3; k++) {
                    float a = ((float)k - 1.0f) * 5.0f, ty = 167.0f, x0 = (float)cx + (float)si * ((float)tw * 0.5f + 4.0f);
                    float x1 = x0 + (float)si * 7.0f;
                    if (x1 > 3.0f && x1 < 237.0f)
                        cv_linef(x0, ty + a * 0.6f, x1, ty + a, INK, 1.6f);
                }
    }
    {                                                /* the needle: a slim tapered blade, inked, a tail behind its hub */
        static const float BL[5][2] = {{0.0f, -76.0f}, {4.6f, -6.0f}, {3.4f, 16.0f}, {-3.4f, 16.0f}, {-4.6f, -6.0f}};
        float p[10], q[10];
        for (int i = 0; i < 5; i++) {
            float x = BL[i][0], y = BL[i][1], ox = x == 0.0f ? 0.0f : x > 0.0f ? 1.6f : -1.6f, oy = y < -50.0f ? -2.2f : y > 0.0f ? 1.6f : 0.0f;
            p[2 * i] = gx + (x + ox) * cs - (y + oy) * sn, p[2 * i + 1] = gy + (x + ox) * sn + (y + oy) * cs;
            q[2 * i] = gx + x * cs - y * sn, q[2 * i + 1] = gy + x * sn + y * cs;
        }
        cv_poly(p, 5, INK);
        cv_poly(q, 5, KNOB_C[0]);
        cv_linef(gx + 1.4f * cs + 2.0f * sn, gy + 1.4f * sn - 2.0f * cs, gx + 0.6f * cs + 60.0f * sn, gy + 0.6f * sn - 60.0f * cs,
                 c565_mix(KNOB_C[0], RGB(255, 255, 255), 90), 1.2f);   /* (its sheen) */
        cv_dotf(gx, gy, 11.0f, INK);                 /* its hub */
        cv_dotf(gx, gy, 9.2f, KNOB_C[0]);
        cv_dotf(gx - 2.5f, gy - 2.5f, 2.6f, c565_mix(KNOB_C[0], RGB(255, 255, 255), 120));
    }
}
/* Projects' pictures: load (an arrow up out of a tray), erase (a waste bin), about (cx, cy), sc their size (1: 56 px) */
static void act_load(float cx, float cy, float sc, uint16_t c)   /* (a floppy, an arrow up off it: loaded from it) */
{
#define AP(x, y) cx + (x) * sc, cy + (y) * sc
    const float body[10] = {AP(-19.0f, -9.0f), AP(13.0f, -9.0f), AP(19.0f, -3.0f), AP(19.0f, 27.0f), AP(-19.0f, 27.0f)};
    const float head[6] = {AP(-10.0f, -20.0f), AP(10.0f, -20.0f), AP(0.0f, -33.0f)};
    cv_poly(body, 5, c);
    cv_round((int32_t)(cx - 10.0f * sc), (int32_t)(cy - 9.0f * sc), (int32_t)(19.0f * sc), (int32_t)(12.0f * sc),
             (int32_t)(2.0f * sc), K_BG);                 /* its shutter, the slot in it */
    cv_round((int32_t)(cx - 13.0f * sc), (int32_t)(cy + 9.0f * sc), (int32_t)(26.0f * sc), (int32_t)(15.0f * sc),
             (int32_t)(2.0f * sc), K_BG);                 /* its label, lines on it */
    cv_linef(AP(-9.0f, 14.0f), AP(9.0f, 14.0f), c, 1.4f * sc);
    cv_linef(AP(-9.0f, 19.0f), AP(5.0f, 19.0f), c, 1.4f * sc);
    cv_linef(AP(0.0f, -11.0f), AP(0.0f, -22.0f), c, 5.0f * sc);   /* the arrow up off it */
    cv_poly(head, 3, c);
#undef AP
}
static void act_save(float cx, float cy, float sc, uint16_t c)   /* (a floppy, an arrow down into it: saved to it) */
{
#define AP(x, y) cx + (x) * sc, cy + (y) * sc
    const float body[10] = {AP(-19.0f, -9.0f), AP(13.0f, -9.0f), AP(19.0f, -3.0f), AP(19.0f, 27.0f), AP(-19.0f, 27.0f)};
    const float head[6] = {AP(-10.0f, -21.0f), AP(10.0f, -21.0f), AP(0.0f, -8.0f)};
    cv_poly(body, 5, c);
    cv_round((int32_t)(cx - 10.0f * sc), (int32_t)(cy - 9.0f * sc), (int32_t)(19.0f * sc), (int32_t)(12.0f * sc),
             (int32_t)(2.0f * sc), K_BG);                 /* its shutter, the slot in it */
    cv_round((int32_t)(cx - 13.0f * sc), (int32_t)(cy + 9.0f * sc), (int32_t)(26.0f * sc), (int32_t)(15.0f * sc),
             (int32_t)(2.0f * sc), K_BG);                 /* its label, lines on it */
    cv_linef(AP(-9.0f, 14.0f), AP(9.0f, 14.0f), c, 1.4f * sc);
    cv_linef(AP(-9.0f, 19.0f), AP(5.0f, 19.0f), c, 1.4f * sc);
    cv_linef(AP(0.0f, -33.0f), AP(0.0f, -19.0f), c, 5.0f * sc);   /* the arrow down into it, over its shutter */
    {
        const float hb[6] = {AP(-12.0f, -23.0f), AP(12.0f, -23.0f), AP(0.0f, -6.0f)};
        cv_poly(hb, 3, K_BG);                        /* (a rim: the head clear of the shutter) */
    }
    cv_poly(head, 3, c);
#undef AP
}
static void act_bin(float cx, float cy, float sc, uint16_t c)
{
#define AP(x, y) cx + (x) * sc, cy + (y) * sc
    const float body[12] = {AP(-21.0f, -13.0f), AP(21.0f, -13.0f), AP(17.0f, 23.0f), AP(14.0f, 27.0f), AP(-14.0f, 27.0f),
                            AP(-17.0f, 23.0f)};
    cv_poly(body, 6, c);
    for (int i = -1; i <= 1; i++)                    /* its ribs */
        cv_linef(AP(10.0f * (float)i, -7.0f), AP(8.0f * (float)i, 21.0f), K_BG, 2.6f * sc);
    cv_linef(AP(-24.0f, -19.0f), AP(24.0f, -19.0f), c, 6.0f * sc);   /* its lid, its handle */
    cv_linef(AP(-7.0f, -21.0f), AP(-7.0f, -27.0f), c, 3.0f * sc);
    cv_linef(AP(-7.0f, -27.0f), AP(7.0f, -27.0f), c, 3.0f * sc);
    cv_linef(AP(7.0f, -27.0f), AP(7.0f, -21.0f), c, 3.0f * sc);
#undef AP
}
/* SAVE's Projects (2026-11-17: one card, no knobs' row, Tempo's halves, no line between): left the song (large, KNOB
 * 1's colour) over what SEL does (load and erase side by side, the one picked large and full: KNOB 2's colour), right
 * SEL with GO, at the foot that it saves itself; asked (erase?): YES left, NO right, a gauge
 * between them whose needle KNOB 1 swings: a second in YES's or NO's field answers */
static void draw_songs(void)
{
    int a = ui.song_act % NSONG_ACT, down = (int)(ui.btn >> B_SEL & 1u), d = ui.ask_dial;
    uint32_t h = hash_u(hash_u(2166136261u, 0x50Du), (uint32_t)a | (uint32_t)ui.ask << 4 | (uint32_t)down << 5 |
                                                       (uint32_t)ui.dirty << 7 |
                                                       (uint32_t)(ui.song_slot % NPROJ) << 8 | (uint32_t)(uint8_t)d << 16 |
                                                       (uint32_t)MAIN_H << 24);
    if (ui.ask && ui.ask_zone_t)                     /* (resting in a field: the word's blinking) */
        h = hash_u(h, (plat_ms() - ui.ask_zone_t) * 8u / ASK_REST + 1u);
    if (!big_begin(h))
        return;
    big_split = 0;                                   /* (asked: the needle; the seam finds its own place, big_pass_end) */
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        if (ui.ask) {
            draw_gauge(d, ui.ask_zone_t ? (float)(plat_ms() - ui.ask_zone_t) / (float)ASK_REST : 0.0f);
        } else {                                     /* (as Tempo: left the song and what SEL does, right GO) */
            char t[16];
            const float iy = 106.0f;                 /* (4 px lower for UNSAVED CHANGES, 2026-12-14; 2 px up again, SEL
                                                      * 2 px down: the large load's floppy clear of SEL, 2026-12-18) */   /* (2026-11-18: all centred and large; SEL at the foot's right, as
                                                      * the sampler's) */
            for (int i = 0; i < NPROJ; i++) {        /* the songs as tiles, all three seen; the one picked large, full (KNOB 1's) */
                int on = i == (int)(ui.song_slot % NPROJ);
                int32_t w = on ? 52 : 42, hh = on ? 52 : 42, cx = 120 + (i - 1) * 62, y = on ? 4 : 9;   /* (4 px higher, 2026-12-14) */
                t[0] = 0;
                num_s((uint32_t)i + 1u, t);
                cv_round(cx - w / 2, y, w, hh, 7, KNOB_C[0]);
                if (!on)
                    cv_round(cx - w / 2 + 2, y + 2, w - 4, hh - 4, 6, K_BG);
                text_c(cx, y + hh / 2 - (on ? 16 : 12), on ? &FONT_31 : &FONT_23, t, on ? K_BG : KNOB_C[0]);
            }
            for (int i = 0; i < NSONG_ACT; i++) {    /* save, load, erase side by side; the one picked large and full */
                float sc = i == a ? 1.05f : 0.72f, cx = 120.0f + (float)(i - 1) * 64.0f, cy = iy + (i == a ? 0.0f : 6.0f);
                uint16_t c = i == a ? KNOB_C[1] : c565_mix(K_BG, KNOB_C[1], 110);
                if (i == 2)
                    act_bin(cx, cy, sc, c);
                else if (i == 1)
                    act_load(cx, cy, sc, c);
                else
                    act_save(cx, cy, sc, c);
            }
            sk_kf = &FONT_21, sk_wf = &FONT_23;      /* (SEL GO as large as Tempo's SEL TAP, 2026-12-02) */
            {
                sel_key(120 - 50 / 2, (float)(MAIN_H - 26), down, "GO");   /* (SEL in the screen's middle, GO
                                                      * right of it, 2026-12-04) */
            }
            sk_kf = sk_wf = 0;
            if (ui.dirty) {                          /* (no autosave, 2026-11-18: what is not saved yet, said; a face
                                                      * larger, two lines by the key, 2026-12-02) */
                text_c(120, cap_y(59, 11, &FONT_15B), &FONT_15B, "UNSAVED CHANGES", K_REC);   /* (under the songs,
                                                      * one line, capitals, the user 2026-12-14) */
            }
        }
        big_pass_end();
    }
    big_split = 0;
}
/* GLO's Pitch Bend (P_TEMPO): how far, how fast OCT+ / OCT- held bend the keys' track */
/* the big card (GLO's Tempo, Pitch Bend: no knobs' row, 2026-11-16): taller than the canvas, so drawn in two halves,
 * each the whole picture shifted up and clipped; big_pass_begin gives the half's canvas, the card on it.
 * (2026-11-18, every big card alike) No tear between the halves: each row drawn is checked against the last time (a
 * hash a row), a half with no row changed is not sent at all; and the seam moves so the rows that changed last time
 * (a needle, a picked icon, a number) lie in one half: shown at once, never half old, half new */
static int32_t big_off, big_hh;
static int big_pass, big_c0, big_c1, big_any;       /* (this time: the rows changed, from .. to; in this half) */
static int16_t big_seam;                             /* (the seam the changed rows chose for next time; 0: the middle) */
static uint8_t big_valid;                            /* (the rows' hashes stand for what the screen shows) */
static uint32_t big_lsig, big_rh[192];
/* (2026-11-21) Debug's BUFFER double: the screen's rows from 160 down double-buffered in the panel (device/lcd.c
 * lcd_dbl); a big card's lower half drawn first, out of sight, shown the moment its upper half is sent: no seam */
static uint8_t dbl_now, big_dbl, big_flip;
static void ui_redraw_all(void);
/* the panel's test (Debug's BUFFER turned on past "double"): the strip's two buffers, A green and B red, shown in
 * turn six times, half a second each: green and red by turns, the panel scrolls (double works); green alone, it
 * does not (double cannot work there) */
static void dbl_test(void)
{
    lcd_dbl(0);
    lcd_dbl(1);                                      /* (A shown) */
    lcd_back(1);
    lcd_fill(0, 160, 240, 80, RGB(220, 0, 0));       /* (B: red) */
    lcd_back(0);
    lcd_flip();                                      /* (B shown) */
    lcd_back(1);
    lcd_fill(0, 160, 240, 80, RGB(0, 190, 0));       /* (A: green) */
    lcd_back(0);
    for (int i = 0; i < 6; i++) {
        uint32_t t0 = plat_ms();
        while (plat_ms() - t0 < 500u)
            ;
        lcd_flip();
    }
    lcd_dbl(0);
    dbl_now = 0;                                     /* (app_frame: back as the setting is, all drawn again) */
    ui_redraw_all();
}
static void ui_redraw_all(void)                      /* (every band again, a big card's rows too) */
{
    big_valid = 0;
    big_seam = 0;
    ui_redraw();
}
static void big_pass_begin(int pass)
{
    const int32_t lo = MAIN_H - 120, hi = 120;
    int32_t half = big_split > 0 ? big_split : big_seam > 0 ? big_seam : (MAIN_H + 1) / 2, hh;
    half = half < lo ? lo : half > hi ? hi : half;
    big_dbl = (uint8_t)(dbl_now && MAIN_Y < 160 && MAIN_Y + MAIN_H > 160 && 160 - MAIN_Y >= MAIN_H - 144 &&
                        160 - MAIN_Y <= 144);
    if (big_dbl) {                                   /* (the seam at the strip's top; the lower half first) */
        half = 160 - MAIN_Y;
        pass = 1 - pass;
    }
    hh = pass ? MAIN_H - half : half;
    big_pass = pass;
    big_off = pass * half;
    big_hh = hh;
    big_any = 0;
    ga_seam = 1;
    cv_begin(240, (uint32_t)hh, SKEUO ? THEMES[THEME_TEYP].bg : K_BG);
    cv_oy = -big_off;
    cv_y0 = 0;
    cv_y1 = hh;
    if (SKEUO && theme == &PAPER_TH) {               /* (the paper card, as begin_main's) */
        cv_round(1, 0, 238, MAIN_H, 7, PANEL_EDGE);
        cv_round(2, 1, 236, MAIN_H - 2, 6, K_BG);
        cv_wood(K_BG);
    } else
        cv_rect(0, 0, 240, MAIN_H, K_BG);
}
static void sampler_service(void);               /* (sampler.c: the take's input; between the halves too) */
static void ui_keys_poll(void);                  /* (ui.c: the keys, between the halves too) */
static void big_pass_end(void)
{
    sampler_service();                               /* (recording: the USB ring read between the halves, never more
                                                      * than a half's drawing behind, 2026-11-19) */
    ui_keys_poll();
    ga_seam = 0;
    cv_oy = 0;
    for (int32_t r = 0; r < big_hh; r++) {           /* each row's hash: what changed */
        const uint16_t *p = cv_px + (uint32_t)r * 240u;
        uint32_t h = 2166136261u;
        int32_t y = big_off + r;
        for (int x = 0; x < 240; x += 2)
            h = (h ^ ((uint32_t)p[x] | (uint32_t)p[x + 1] << 16)) * 16777619u;
        if (y < 192 && (big_rh[y] != h || !big_valid)) {
            big_rh[y] = h;
            big_any = 1;
            if (big_c0 > y)
                big_c0 = y;
            if (big_c1 < y)
                big_c1 = y;
        }
    }
    if (big_any) {                                   /* (an unchanged half: not sent) */
        if (big_dbl && big_pass == 1)
            lcd_back(1);                             /* (double: the lower half out of sight) */
        cv_blit(0, (uint32_t)(MAIN_Y + big_off));
        lcd_back(0);
        if (big_dbl && big_pass == 1)
            big_flip = 1;
    }
    if (big_dbl && big_pass == 0 && big_flip) {      /* (the upper half sent: the lower one shown with it) */
        lcd_flip();
        big_flip = 0;
    }
    if (big_pass == (big_dbl ? 0 : 1)) {             /* the seam for next time: the changed rows in one half */
        const int32_t lo = MAIN_H - 120, hi = 120;
        if (big_c1 >= 0 && big_valid && !big_dbl) {
            if (big_c0 >= lo)
                big_seam = (int16_t)(big_c0 < hi ? big_c0 : hi);
            else if (big_c1 + 1 <= hi)
                big_seam = (int16_t)(big_c1 + 1 > lo ? big_c1 + 1 : lo);
        }
        big_valid = 1;
    }
}
static int big_begin(uint32_t h)                     /* (as begin_main: 0 when nothing changed) */
{
    if (h == ui.sig[1])
        return 0;
    if (ui.sig[1] != big_lsig)                       /* (another page drew there since: every row sent again) */
        big_valid = 0, big_seam = 0;
    ui.sig[1] = h;
    big_lsig = h;
    ui.sig[5] = 0;
    big_c0 = 9999, big_c1 = -1;
    return 1;
}
/* text a size between the faces: drawn at f's size on plain K_BG, read back as coverage, then drawn again scaled by
 * sc (smooth), centred on cx; its box must lie in the band drawn now (else nothing) */
static void text_scaled(int32_t cx, int32_t y, const felucca_font_t *f, const char *t, uint16_t c, float sc)
{
    enum { TW = 120, TH = 24 };
    uint8_t *al = (uint8_t *)(cv_px + cv_w * cv_h);  /* (the canvas' rows past this one: free, no RAM of its own) */
    int32_t w = text_w(f, t) + 2, h = f->h, x0 = cx - w / 2;
    int32_t r0 = y + cv_oy, W = (int32_t)((float)w * sc + 0.5f), H = (int32_t)((float)h * sc + 0.5f);
    int32_t dx = cx - W / 2, dy = ts_top ? y : y - (H - h) / 2;
    uint16_t bg = ts_bg ? ts_bg : K_BG;
    int dr = (int)(c >> 11) - (int)(bg >> 11), dg = (int)(c >> 5 & 63u) - (int)(bg >> 5 & 63u), db = (int)(c & 31u) - (int)(bg & 31u);
    int ad = dr < 0 ? -dr * 2 : dr * 2, ag = dg < 0 ? -dg : dg, ab = db < 0 ? -db * 2 : db * 2, ch = ad >= ag && ad >= ab ? 0 : ag >= ab ? 1 : 2;
    if ((cv_w * cv_h) * 2u + (uint32_t)(TW * TH) > CV_MAX * 2u || w > TW || h > TH || x0 < 0 || x0 + w > (int32_t)cv_w || r0 < cv_y0 || r0 + h > cv_y1) {
        if (r0 + h > cv_y0 && r0 < cv_y1)
            text_c(cx, y, f, t, c);              /* (cut by the band: as it is) */
        return;
    }
    cv_rect(x0, y, w, h, bg);
    cv_text(x0 + 1, y, f, t, c);
    for (int32_t r = 0; r < h; r++)
        for (int32_t k = 0; k < w; k++) {
            uint16_t p = swap16(cv_px[(uint32_t)(r0 + r) * cv_w + (uint32_t)(x0 + k)]);
            int v = ch == 0 ? (int)(p >> 11) - (int)(bg >> 11) : ch == 1 ? (int)(p >> 5 & 63u) - (int)(bg >> 5 & 63u)
                                                               : (int)(p & 31u) - (int)(bg & 31u);
            int d = ch == 0 ? dr : ch == 1 ? dg : db, a = d ? v * 255 / d : 0;
            al[r * w + k] = (uint8_t)(a < 0 ? 0 : a > 255 ? 255 : a);
        }
    cv_rect(x0, y, w, h, bg);
    for (int32_t Y = 0; Y < H; Y++)
        for (int32_t X = 0; X < W; X++) {
            float u = ((float)X + 0.5f) / sc - 0.5f, v = ((float)Y + 0.5f) / sc - 0.5f;
            int32_t iu = (int32_t)(u + 1.0f) - 1, iv = (int32_t)(v + 1.0f) - 1;
            float fu = u - (float)iu, fv = v - (float)iv, a = 0.0f;
            for (int q = 0; q < 4; q++) {
                int32_t xx = iu + (q & 1), yy = iv + (q >> 1);
                float wgt = ((q & 1) ? fu : 1.0f - fu) * ((q >> 1) ? fv : 1.0f - fv);
                if (xx >= 0 && xx < w && yy >= 0 && yy < h)
                    a += wgt * (float)al[yy * w + xx];
            }
            if (a > 1.0f)
                cv_blend(dx + X, dy + Y, c, (uint32_t)a + 1u);
        }
}
static void bend_seg(float x0, float y0, float x1, float y1, uint16_t c)   /* a thick stroke as a row of soft dots
                                                      * half a pixel apart: no column left out where it turns
                                                      * (2026-11-20: the lines' ends had holes in the curve) */
{
    dot_seg(x0, y0, x1, y1, 2.0f, c);
}
static void key_cap(int32_t bx, int32_t by, int32_t bw, int32_t bh, const char *lab)   /* a button as Tempo's SEL: dark,
                                                      * its name in it as large as fits (2026-12-18) */
{
    const felucca_font_t *kf = fit_big(lab, bw - 8);
    if (kf->h > FONT_21.h)
        kf = &FONT_21;
    cv_round(bx, by + 3, bw, bh, 5, RGB(40, 40, 44));
    cv_round(bx, by, bw, bh, 5, RGB(30, 30, 33));
    cv_round(bx + 1, by + 1, bw - 2, bh - 2, 4, RGB(84, 84, 90));
    cv_rect(bx + 4, by + 2, bw - 8, 1, RGB(108, 108, 114));
    text_c(bx + bw / 2, cap_y(by, bh, kf), kf, lab, RGB(226, 226, 230));
}
static void draw_bend(void)
{
    /* GLO's Pitch Bend (2026-11-16, as Tempo: no knobs' row): the bend's curve, flat, up, flat again, its bends
     * round; KNOB 1's colour its depth (the flats, the double arrow as tall as it bends, its cents by it), KNOB 2's its
     * speed (the rise, its ms under it). 2026-11-19: half as large again, the hint one line at the foot */
    char t[16], nt[8];
    int dep = bend_depth(), spd = bend_speed();
    uint32_t h = hash_u(hash_u(2166136261u, 0xBE4Du), (uint32_t)dep | (uint32_t)spd << 16 | (uint32_t)MAIN_H << 24);
    const float foot = (float)MAIN_H - 46.0f, my = foot * 0.5f + 2.0f;   /* (the keys under it: 2026-12-18) */
    const float hgt = 27.0f + 99.0f * (float)dep / (float)BEND_MAX, yl = my + hgt * 0.5f, yh = yl - hgt;
    int32_t lw, cw;
    num_i(dep, nt);
    lw = text_w(&FONT_31, nt), cw = text_w(&FONT_31, "cents");   /* ("cents" half as large again, 2026-12-13) */
    const float lx = 8.0f + (float)(lw > cw ? lw : cw), ax = lx + 12.0f, xa = ax + 12.0f, xe = 232.0f, x1 = xa + 22.0f;
    float rw = BEND_MS[spd] ? 3.0f + (xe - x1 - 30.0f) * (float)spd / (float)(NBEND_MS - 1) : 0.0f, x2 = x1 + rw;
    const float R = 13.0f;                           /* (the bends' roundness: the line averaged over 2R) */
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* at the foot: the two keys, what they do by them (the user's
                                                      * words, 2026-12-18) */
            static const char *const L2 = "Press 2x: Change Octave";   /* (the user's words, 2026-12-18) */
            const int32_t bw = 34, bh = 29, by = MAIN_H - 9 - bh, tx = 6 + 2 * bw + 4 + 5, tw = 233 - tx;   /* (the text a size
                                                      * larger: the keys 2 px narrower, closer, 2026-12-18) */
            const felucca_font_t *f = fit_big(L2, tw);   /* (as large as fits; "Pitch Bend" over "Change Octave") */
            if (text_w(f, "Press 2x: ") + text_w(f, "Pitch Bend") > tw)
                f = fit_big("Press 2x: Pitch Bend", tw);
            const int32_t gap = 3, th = 2 * (f->h) + gap, ty = by + (bh - th) / 2;   /* (both lines on the keys' middle) */
            cv_rect(6, by - 7, 228, 2, c565_mix(K_BG, K_DIM, 160));   /* (the keys apart from the bend: a line, as
                                                      * Master LFO's, the user 2026-12-18) */
            key_cap(6, by, bw, bh, "OCT-");
            key_cap(6 + bw + 4, by, bw, bh, "OCT+");
            cv_text(tx, ty, f, "Hold:", K_TEXT);     /* ("Pitch Bend" right over "Change Octave", the user 2026-12-18) */
            cv_text(tx + text_w(f, "Press 2x: "), ty, f, "Pitch Bend", K_TEXT);
            cv_text(tx, ty + f->h + gap, f, L2, K_TEXT);
        }
        if (rw < 0.5f) {                             /* 0 ms: a step, the rise straight up */
            cv_dotf(xa, yl, 2.0f, KNOB_C[0]);
            bend_seg(xa, yl, x1, yl, KNOB_C[0]);
            bend_seg(x1, yl, x1, yh, KNOB_C[1]);
            bend_seg(x1, yh, xe, yh, KNOB_C[0]);
        } else {                                     /* the curve: each x the line's mean over [x-R, x+R] (round bends);
                                                      * wherever it is not level, KNOB 2's colour */
            float px = xa, py = yl;
            for (float x = xa + 1.0f; x <= xe; x += 1.0f) {
                float sum = 0.0f;
                for (int k = -8; k <= 8; k++) {
                    float u = x + R * (float)k / 8.0f;
                    sum += u <= x1 ? yl : u >= x2 ? yh : yl + (yh - yl) * (u - x1) / rw;
                }
                float y = sum / 17.0f;
                if (x < xa + 1.5f)
                    cv_dotf(px, py, 2.0f, KNOB_C[0]);
                bend_seg(px, py, x, y, fm_fabsf(y - py) > 0.02f ? KNOB_C[1] : KNOB_C[0]);
                px = x;
                py = y;
            }
        }
        {                                            /* left of it: the double arrow, as tall as the bend; its cents */
            cv_linef(ax, yh + 1.0f, ax, yl - 1.0f, KNOB_C[0], 4.0f);
            cv_linef(ax, yh, ax - 7.0f, yh + 8.0f, KNOB_C[0], 4.0f);
            cv_linef(ax, yh, ax + 7.0f, yh + 8.0f, KNOB_C[0], 4.0f);
            cv_linef(ax, yl, ax - 7.0f, yl - 8.0f, KNOB_C[0], 4.0f);
            cv_linef(ax, yl, ax + 7.0f, yl - 8.0f, KNOB_C[0], 4.0f);
            text_r((int32_t)lx, (int32_t)my - 30, &FONT_31, nt, KNOB_C[0]);
            text_r((int32_t)lx, (int32_t)my + 2, &FONT_31, "cents", KNOB_C[0]);
        }
        num_i(BEND_MS[spd], t);                      /* under the rise: its speed ("ms" as small as "cents") */
        {                                            /* (under the upper flat, right of the rise: clear of the foot) */
            int32_t nw = text_w(&FONT_31, t), mw = text_w(&FONT_20, "ms"), x0, y0;
            const int32_t TWX = text_w(&FONT_31, "2000") + 4 + mw;   /* (2026-11-20: its place by the widest it gets,
                                                      * right-aligned at the edge: the number no longer hops about) */
            (void)TWX;                               /* (2026-12-13: always where a long rise has it: no hop up at short
                                                      * ones) */
            y0 = (int32_t)(hgt >= 60.0f ? yl - 30.0f : yh + 10.0f);
            x0 = 234 - (nw + 4 + mw);
            if (rw >= 0.5f) {                        /* (2026-12-18, the user: a long rise through the number: only
                                                      * then the number moved, just under the line where it runs over
                                                      * the number's width, or over it if that leaves no room above the
                                                      * keys' line) */
                float lo = -1.0f, top = 1e9f, bot = -1.0f;
                for (float x = (float)x0 - 3.0f; x <= (float)(x0 + nw + 4 + mw) + 3.0f; x += 1.0f) {
                    float sum = 0.0f;
                    for (int k = -8; k <= 8; k++) {
                        float u = x + R * (float)k / 8.0f;
                        sum += u <= x1 ? yl : u >= x2 ? yh : yl + (yh - yl) * (u - x1) / rw;
                    }
                    const float y = sum / 17.0f;
                    if (y > (float)y0 + 2.0f && y < (float)y0 + 31.0f)   /* (the digits' ink: about 6 .. 29 of the box) */
                        lo = y;
                    if (y < top) top = y;
                    if (y > bot) bot = y;
                }
                if (lo >= 0.0f) {
                    const int32_t under = (int32_t)(bot + 3.0f) - 4, lim = (int32_t)MAIN_H - 9 - 29 - 7 - 30;
                    y0 = under <= lim ? under : (int32_t)(top - 32.0f);
                }
            }
            cv_text(x0, y0, &FONT_31, t, KNOB_C[1]);
            cv_text(x0 + nw + 4, y0 + 8, &FONT_20, "ms", KNOB_C[1]);
        }
        big_pass_end();
    }
}
/* GLO's Tempo (P_METRO): no words; four dots hopping one after another at the tempo (always, playing or not), the
 * first the bar's; beside them the metronome's sound as a picture */
static void metro_pic(int snd, float cx, float cy, uint16_t c)
{
    pen_t pn = {0};
    switch (snd) {
    case 0:                                          /* beep: a short sine */
        for (int i = 0; i <= 40; i++)
            pen_to(&pn, cx - 20.0f + (float)i, cy - 10.0f * fm_sin_turns((float)i / 10.0f) * (1.0f - fm_fabsf((float)i - 20.0f) / 22.0f), c);
        break;
    case 1:                                          /* soft kick: a bass drum, its head */
        cy += 3.0f;                                  /* (smaller, lower: clear of the bubble's top, 2026-12-13) */
        pic_ring(cx, cy, 13.0f, 13.0f, c);
        pic_ring(cx, cy, 8.0f, 8.0f, c565_mix(c, K_BG, 120));
        cv_linef(cx - 11.0f, cy + 12.0f, cx - 14.0f, cy + 17.0f, c, 2.0f);
        cv_linef(cx + 11.0f, cy + 12.0f, cx + 14.0f, cy + 17.0f, c, 2.0f);
        break;
    case 2:                                          /* wood: a woodblock, its slot */
        cv_round((int32_t)cx - 20, (int32_t)cy - 10, 40, 20, 6, c);
        cv_round((int32_t)cx - 14, (int32_t)cy - 2, 28, 4, 2, K_BG);
        break;
    case 3:                                          /* click: a spark */
        for (int k = 0; k < 8; k++) {
            float a = (float)k / 8.0f;
            cv_linef(cx + 6.0f * fm_sin_turns(a + 0.25f), cy + 6.0f * fm_sin_turns(a), cx + 16.0f * fm_sin_turns(a + 0.25f),
                     cy + 16.0f * fm_sin_turns(a), c, 2.0f);
        }
        break;
    case 6:                                          /* hat: two cymbals on a stand */
        cv_round((int32_t)cx - 20, (int32_t)cy - 6, 40, 4, 2, c);
        cv_round((int32_t)cx - 20, (int32_t)cy, 40, 4, 2, c);
        cv_rect((int32_t)cx - 1, (int32_t)cy - 12, 2, 32, c);
        break;
    default:                                         /* (rim, cowbell, clave, tick, blip: gone, 2026-11-18/20) */
        (void)pn;
        break;
    }
}
static uint8_t tap_over;                             /* (tapped faster than 220 BPM: ">220") */
static uint32_t tap_last;                            /* (ui.c tap_tempo: SEL's last tap on Tempo) */
/* SEL (the FM-1's own: a grey rounded square, its name on it; pressed: down by 2, its shadow gone, a shade darker),
 * a word right of it with its strokes, three either side, fanned (Tempo's TAP, Projects' GO): 90 px wide from bx */
/* (sk_kf, sk_wf: declared by sel_key's prototype) */          /* (sel_key's faces: 0 the usual 12 and 15) */
static void sel_key(int32_t bx, float sy, int down, const char *word)
{
    const felucca_font_t *kf = sk_kf ? sk_kf : &FONT_12, *wf = sk_wf ? sk_wf : &FONT_15;
    int32_t bw = sk_kf ? 50 : 36, bh = sk_kf ? 40 : 24,   /* (larger, its shape kept: 5 : 4, 2026-11-28; the name EDIT
                                                      * since 2026-12-02: a little wider) */
            by = (int32_t)sy - bh / 2 + (down ? 2 : 0);
    const float hw = (float)text_w(wf, word) * 0.5f + 5.0f;   /* (the strokes clear of the word, 2026-11-18) */
    float tx = (float)(bx + bw + 6) + hw + 6.0f, tyy = sy;   /* (the word close by the key, 2026-11-18) */
    cv_round(bx, by + (down ? 1 : 3), bw, bh, 5, RGB(40, 40, 44));
    cv_round(bx, by, bw, bh, 5, RGB(30, 30, 33));
    cv_round(bx + 1, by + 1, bw - 2, bh - 2, 4, down ? RGB(72, 72, 78) : RGB(84, 84, 90));
    cv_rect(bx + 4, by + 2, bw - 8, 1, down ? RGB(56, 56, 61) : RGB(108, 108, 114));
    text_c(bx + bw / 2, sk_kf ? cap_y(by, bh, kf) : by + bh / 2 - 7, kf, "SEL", down ? RGB(200, 200, 206) : RGB(226, 226, 230));   /* (B_SEL: the
                                                      * button marked EDIT, 2026-12-02) */
    text_c((int32_t)tx, sk_wf ? cap_y((int32_t)tyy - 15, 30, wf) : (int32_t)tyy - 8, wf, word, K_TEXT);
    for (int si = -1; si <= 1; si += 2)
        for (int k = 0; k < 3; k++) {
            float a = ((float)k - 1.0f) * 4.0f, x0 = tx + (float)si * hw, x1 = tx + (float)si * (hw + (down ? 8.0f : 5.0f));
            cv_linef(x0, tyy + a * 0.6f, x1, tyy + a, down ? K_TEXT : K_DIM, 1.5f);
        }
}
static void draw_metronome(void);
/* SEL's Quant (2026-12-13; Tempo's till then, the tools' before): the tape's QUANT, KNOB 1: two notes on a grid's
 * lines, the grid's name large under it; off: faint, the notes off the lines, struck through */
static float quant_morph = -1.0f;                    /* (Quant's switch: stroke 0 .. frame 1, as Tuning's) */
static void draw_quant(void)
{
    /* (2026-12-13: KNOB 1 on / off as Tuning's, KNOB 2 the grid. The picture: four bold lines (the quarters), thin ones
     * between (the sixteenths); three notes played a little off, drawn on to where the grid pulls them as it changes:
     * 1/4 onto the bold lines, 1/8 and 1/16 onto the thin; off: where they were played. Its middle the page's) */
    static const float RAW[3] = {2.6f, 7.4f, 10.6f};  /* (in sixteenths: played, a little off) */
    static const float GRID[3][3] = {{3.0f, 7.0f, 11.0f}, {2.0f, 6.0f, 10.0f}, {0.0f, 4.0f, 8.0f}};   /* (2026-12-13, the
                                                      * user's: 1/4 on the first three bold lines, 1/8 an eighth right of
                                                      * them, 1/16 a sixteenth further: a picture, not the rounding) */
    static float at[3] = {-1.0f, -1.0f, -1.0f};
    static uint32_t last;
    const int t = tape_trk(), q0 = tape_quant(t), on = q0 != 0, q = on ? q0 : quant_last[t];
    const float mo = morph_step(&quant_morph, on);
    const uint32_t now = plat_ms();
    float k = (float)(now - last) / 110.0f;
    int moving = 0;
    last = now;
    k = k > 1.0f ? 1.0f : k;
    for (int n = 0; n < 3; n++) {                    /* (live: each note eased on to its place) */
        const float to = on && q >= 1 && q <= 3 ? GRID[q - 1][n] : RAW[n];   /* (q 1: 1/16, 2: 1/8, 3: 1/4) */
        if (at[n] < 0.0f)
            at[n] = to;
        at[n] += (to - at[n]) * k;
        if (to - at[n] < 0.02f && at[n] - to < 0.02f)
            at[n] = to;
        else
            moving = 1;
    }
    uint32_t h = hash_u(hash_u(2166136261u, 0x9A47u), (uint32_t)q | (uint32_t)t << 4 | (uint32_t)MAIN_H << 8 |
                                                     (uint32_t)on << 20 | (uint32_t)(mo * 64.0f) << 21);
    for (int n = 0; n < 3; n++)
        h = hash_u(h, (uint32_t)(at[n] * 64.0f));
    (void)moving;
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        const uint16_t qc = KNOB_C[1];
        const float x0 = 36.0f, st = 14.0f, gy = (float)MAIN_H * 0.5f - 18.0f;   /* (lines and value: the page's middle) */
        for (int i = 0; i <= 12; i++) {
            const int bold = i % 4 == 0;
            const float x = x0 + (float)i * st;
            cv_linef(x, gy - (bold ? 32.0f : 24.0f), x, gy + (bold ? 32.0f : 24.0f),
                     bold ? c565_mix(K_BG, K_DIM, 230) : c565_mix(K_BG, K_DIM, 110), bold ? 4.0f : 1.4f);
        }
        for (int n = 0; n < 3; n++) {
            const float x = x0 + at[n] * st;
            cv_round((int32_t)(x + 0.5f), (int32_t)gy - 21 + n * 15, 24, 12, 6, qc);
        }
        text_c(120, (int32_t)gy + 42, &FONT_31, QUANT_N[q & 3], qc);
        knob1_switch(mo, KNOB_C[0]);                 /* (KNOB 1: on, framed; off, struck through, as Tuning's) */
        big_pass_end();
    }
}
static void draw_tempo(void)
{
    /* (no knobs' row, 2026-11-16: the card the whole band; left the tempo (its BPM, the dots, SEL and TAP), right the
     * metronome (when it clicks) over its sound, every picture in its knob's colour: KNOB_C, the knobs' own) */
    uint32_t bpm10 = proj.tempo_x10 ? proj.tempo_x10 : 1200u;
    const int mi = meter_i(), nb = METER_NUM[mi];   /* (the meter: its beats a bar, a beat a quarter or an eighth) */
    uint32_t beat_ms = 600000u / bpm10 * METER_BEAT[mi] / 4u, now = plat_ms(), beat, ph16;
    static float ph;                                 /* (the dots' phase in beats, 0-4: a new tempo changes only how
                                                      * fast it runs on, never where it is: smooth, 2026-11-16) */
    static uint32_t ph_ms;
    {
        uint32_t dt = now - ph_ms;
        ph_ms = now;
        if (dt > 1000u)
            dt = 0u;
        {                                            /* (the clock running: the metronome's own beat, so the dot that
                                                      * hops is the click heard, the first the accented, 2026-11-18) */
            float fp;
            int sb = seq_meter_now(&seq, &fp);
            if (sb >= 0)
                ph = (float)sb + fp;
            else
                ph += (float)dt / (float)beat_ms;
        }
        while (ph >= (float)nb)
            ph -= (float)nb;
        beat = (uint32_t)ph;
        ph16 = (uint32_t)((ph - (float)beat) * 16.0f);
        if (ph16 > 15u)
            ph16 = 15u;
    }
    int snd = metro_sound(), down = now - tap_last < 160u;   /* (just tapped: SEL pressed in) */
    int wh = proj.metronome % 3u, sw = wh == 2 || (wh == 1 && recording());
    uint32_t h = hash_u(hash_u(2166136261u, 0x7E3Du), (beat & 15u) | ph16 << 4 | (uint32_t)snd << 8 | (uint32_t)down << 12 |
                                                          (uint32_t)mi << 13);
    float my = (float)MAIN_H * 0.5f, lx = 68.0f, rx = 188.0f;   /* (the band's middle; the two columns' middles) */
    char bt[12];
    h = hash_u(h, bpm10 | (uint32_t)seq.ext << 20 | (uint32_t)wh << 21 | (uint32_t)sw << 23 | (uint32_t)MAIN_H << 24);
    h = hash_u(h, tap_over);
    if (!big_begin(h))
        return;
    big_split = 110;                                 /* (the halves' seam under the hopping dots, the pendulum: never
                                                      * through them; it moved with them and cut a dot's foot,
                                                      * 2026-11-20) */
    for (int pass = 0; pass < 2; pass++) {
    big_pass_begin(pass);
    cv_rect(136, 14, 1, MAIN_H - 28, K_LINE);        /* (a thin upright line, midway between the two sides' pictures) */
    {                                                /* left: the BPM, the dots, SEL with TAP by it */
        float ty = my - 42.0f, dy = my - 2.0f, sy = my + 42.0f;   /* (the BPM close over the dots, 2026-11-16; SEL TAP 6 px lower, 2026-12-02) */
        if (seq.ext)
            s_cat(bt, "ext");
        else
            tempo_text(bt);
        if (tap_over && !seq.ext)
            s_cat(bt, ">220");
        {                                        /* the meter (KNOB 1's): a time signature on a bit of stave */
            const float mx = 36.0f, mt = ty - 15.0f;   /* (with the BPM 10 right: the two mid-column, measured 2026-11-27) */
            char nu[4], de[4];
            for (int l = 0; l < 5; l++)
                cv_linef(mx - 13.0f, mt + (float)l * 7.0f, mx + 13.0f, mt + (float)l * 7.0f, c565_mix(K_BG, KNOB_C[0], 90), 1.2f);
            num_s(METER_NUM[mi], nu), num_s(METER_DEN[mi], de);
            {                                    /* (its numbers apart by a slash: up left, down right) */
                const float nw = (float)text_w(&FONT_23, nu) * 0.5f;   /* (M, 2026-11-27) */
                text_c((int32_t)(mx - 5.0f - nw * 0.4f), (int32_t)mt - 6, &FONT_23, nu, KNOB_C[0]);
                cv_linef(mx + 7.0f, mt + 1.0f, mx - 5.0f, mt + 28.0f, KNOB_C[0], 2.2f);
                text_c((int32_t)mx + 9, (int32_t)mt + 10, &FONT_23, de, KNOB_C[0]);
            }
        }
        if (seq.ext)                                 /* (the large face has no small letters) */
            text_scaled((int32_t)lx + 26, (int32_t)ty - 10, &FONT_15, bt, KNOB_C[1], 1.3f);
        else
            text_c((int32_t)lx + 26, (int32_t)ty - 16, &FONT_31, bt, KNOB_C[1]);   /* (4 down: level with the meter, measured 2026-11-27) */   /* (L, 2026-11-27) */   /* (the large face, sharp; KNOB 2's
                                                      * colour, 2026-11-18) */
        {                                        /* a dot each beat of the bar; the one on the beat hops up and back */
            const float sp = nb > 1 ? fm_minf(24.0f, 100.0f / (float)(nb - 1)) : 0.0f, r0 = sp < 14.0f ? 5.0f : 7.0f,
                        r1 = sp < 14.0f ? 3.2f : 5.0f;
            for (int i = 0; i < nb; i++) {
                float x = lx - sp * (float)(nb - 1) * 0.5f + (float)i * sp, up = 0.0f, r = i ? r1 : r0;
                if ((int)beat == i)
                    up = 18.0f * fm_sin_turns((float)ph16 / 32.0f);
                cv_dotf(x, dy - up, r, (int)beat == i ? KNOB_C[1] : K_DIM);
            }
        }
        sk_kf = &FONT_21, sk_wf = &FONT_23;          /* (TAP as large as the meter, the key's EDIT a face less: it fits,
                                                      * 2026-12-02; the group
                                                      * in the column's middle) */
        {
            const int32_t bw = 50, tw = bw + 6 + 6 + 2 * (text_w(&FONT_23, "TAP") / 2 + 5 + 8);
            sel_key((int32_t)lx + 7 - tw / 2, sy, down, "TAP");   /* (measured: mid-column, 2026-12-02) */
        }
        sk_kf = sk_wf = 0;
    }
    {                                                /* right, above: the metronome, KNOB 2's colour: when it clicks (the
                                                      * word under it); its pendulum swings while it clicks; off: faint,
                                                      * struck through in the full colour */
        static const char *const WHEN_W[3] = {"off", "recording", "always"};
        uint16_t c = wh ? KNOB_C[2] : c565_mix(K_BG, KNOB_C[2], 90);   /* (KNOB 3's, 2026-11-18) */
        float top = my - 68.0f, bot = my - 30.0f,   /* (10 up for M's word, 2026-11-27) */
              u = (float)((beat & 1u) * 16u + ph16) / 32.0f;
        float a = sw ? 0.38f * fm_sin_turns(u) : 0.0f, px = rx + 24.0f * a, py = bot - 6.0f - 24.0f;
        cv_linef(rx - 14.0f, bot, rx + 14.0f, bot, c, 2.0f);   /* (its body: a trapezoid) */
        cv_linef(rx - 14.0f, bot, rx - 5.0f, top, c, 2.0f);
        cv_linef(rx + 14.0f, bot, rx + 5.0f, top, c, 2.0f);
        cv_linef(rx - 5.0f, top, rx + 5.0f, top, c, 2.0f);
        cv_linef(rx - 10.0f, bot - 6.0f, rx + 10.0f, bot - 6.0f, c, 1.4f);   /* (its foot's shelf) */
        if (wh == 1) {                               /* recording: a record dot for the pendulum, pulsing with the beat */
            float pu = 1.0f - (float)ph16 / 16.0f;
            cv_dotf(rx, bot - 6.0f - 13.0f, 4.2f + 2.2f * pu * pu, c);
        } else {
            cv_linef(rx, bot - 6.0f, px, py, c, 1.6f);   /* (the pendulum, its weight) */
            cv_dotf(rx + 15.0f * a, bot - 6.0f - 15.0f, 2.8f, c);
        }
        if (!wh)                                     /* (off: a slant through it, KNOB 2's own colour) */
            cv_linef(rx - 18.0f, bot + 2.0f, rx + 18.0f, top - 2.0f, KNOB_C[2], 2.2f);
        text_c((int32_t)rx, (int32_t)bot + 3, &FONT_23, WHEN_W[wh], c);   /* (M, 2026-11-27) */
    }
    {                                                /* right, below: the click's sound, KNOB 3's colour, its name under it */
        const char *nm = METRO_SOUND[snd % NMETRO_SOUND];
        speech_bubble(rx, my);                       /* (round it, its tip to the metronome, 2026-11-18) */
        metro_pic(snd, rx - 2.0f, my + 24.0f, KNOB_C[3]);   /* (the name at the bubble's widest, 2026-12-13) */   /* (4 lower: clear of the flatter bubble, 2026-12-13) */   /* (KNOB 4's, 2026-11-18; close under the metronome) */
        text_c((int32_t)rx - 2, (int32_t)my + 46, &FONT_23, nm, KNOB_C[3]);   /* (M, 2026-11-27) */   /* (close under its picture, 2026-11-18) */
    }
    big_pass_end();
    }
    big_split = 0;
}
/* the speech bubble round the metronome's sound (2026-11-18): open (the paper through it), drawn by hand: a wobbling
 * oval, bolder down right; its tail curving up from it and in level to the metronome's side */
static void bub_curve(float x0, float y0, float mx, float my2, float tx, float ty, uint16_t c, float w0)
{
    float qx = x0, qy = y0;
    for (int k = 1; k <= 12; k++) {
        float u = (float)k / 12.0f, v = 1.0f - u;
        float x = v * v * x0 + 2.0f * u * v * mx + u * u * tx, y = v * v * y0 + 2.0f * u * v * my2 + u * u * ty;
        cv_linef(qx, qy, x, y, c, w0 * (1.0f - 0.45f * u));
        qx = x, qy = y;
    }
}
static void speech_bubble(float rx, float my)
{
    /* (2026-12-13: the tail narrow and swung as a comic's: a small gap, both its sides bowed the same way to the tip;
     * round joints, no break in the line) */
    const uint16_t BC = KNOB_C[3];                   /* (the sound's: KNOB 4's) */
    const float cx = rx - 2.0f, cy = my + 45.0f, ax = 48.0f, ay = 40.0f;   /* (wider: "soft kick" clear of it, 2026-12-13) */   /* (a little flatter: room for the tail above) */
    const float g0 = 0.876f, g1 = 0.900f, tx = rx + 28.0f, ty = my - 5.0f;   /* (its tip under the word) */
    float px = 0.0f, py = 0.0f;
    for (int i = 0; i <= 125; i++) {                 /* (the oval, a gap where the tail leaves it) */
        float t = (float)i / 125.0f, wob = 1.0f + 0.012f * fm_sin_turns(t * 5.0f + 0.1f);
        float x = cx + ax * wob * fm_sin_turns(t + 0.25f), y = cy + ay * wob * fm_sin_turns(t);
        float w = 1.4f + 1.0f * fm_maxf(0.0f, fm_sin_turns(t + 0.125f));
        if (i && !(t > g0 && t < g1 + 1.0f / 125.0f)) {
            cv_linef(px, py, x, y, BC, w);
            cv_dotf(x, y, w * 0.5f, BC);
        }
        px = x, py = y;
    }
    for (int side = 0; side < 2; side++) {           /* (the tail: each gap end bowed out right, then in to the tip) */
        float t = side ? g1 : g0, wob = 1.0f + 0.012f * fm_sin_turns(t * 5.0f + 0.1f);
        float x0 = cx + ax * wob * fm_sin_turns(t + 0.25f), y0 = cy + ay * wob * fm_sin_turns(t);
        bub_curve(x0, y0, (x0 + tx) * 0.5f + 6.0f, (y0 + ty) * 0.5f + 2.0f, tx, ty, BC, side ? 2.0f : 1.5f);
    }
}
/* a comic's speech bubble (2026-12-13): a round body, a little wobbly, its line thicker below; the tail a pointed
 * wedge out of its left side to (tx, ty) */
static void comic_bubble(float cx, float cy, float ax, float ay, float tx, float ty, uint16_t BC)
{
    enum { NB = 120, G0 = 54, G1 = 66 };             /* (the gap the tail leaves from: the left side, a little low; its
                                                      * ends the oval's own points, no gap where they meet, 2026-12-13) */
    float px = 0.0f, py = 0.0f, ex[2] = {0}, ey[2] = {0};
    for (int i = 0; i <= NB; i++) {
        float t = (float)i / (float)NB, wob = 1.0f + 0.012f * fm_sin_turns(t * 5.0f + 0.2f);
        float x = cx + ax * wob * fm_sin_turns(t + 0.25f), y = cy + ay * wob * fm_sin_turns(t);
        float w = 1.6f + 1.2f * fm_maxf(0.0f, fm_sin_turns(t));
        if (i == G0)
            ex[0] = x, ey[0] = y;
        if (i == G1)
            ex[1] = x, ey[1] = y;
        if (i && !(i > G0 && i <= G1)) {
            cv_linef(px, py, x, y, BC, w);
            cv_dotf(x, y, w * 0.5f, BC);             /* (round joints) */
        }
        px = x, py = y;
    }
    for (int side = 0; side < 2; side++)             /* (the wedge: each gap end bent to the one tip) */
        bub_curve(ex[side], ey[side], (ex[side] + tx) * 0.5f + 2.0f, (ey[side] + ty) * 0.5f + (side ? 4.0f : -2.0f), tx, ty,
                  BC, side ? 2.4f : 1.6f);
}
/* GLO's Metronome (2026-12-13, Tempo's right side till then): left the metronome (KNOB 1: when it clicks, the word
 * under it; its pendulum swings while it clicks; off: faint, struck through), right a speech bubble out of it with
 * the click's sound (KNOB 2), its picture and name */
static void draw_metronome(void)
{
    uint32_t bpm10 = proj.tempo_x10 ? proj.tempo_x10 : 1200u;
    const int mi = meter_i(), nb = METER_NUM[mi];
    uint32_t beat_ms = 600000u / bpm10 * METER_BEAT[mi] / 4u, now = plat_ms(), beat, ph16;
    static float ph;
    static uint32_t ph_ms;
    {
        uint32_t dt = now - ph_ms;
        float fp;
        int sb = seq_meter_now(&seq, &fp);
        ph_ms = now;
        if (dt > 1000u)
            dt = 0u;
        if (sb >= 0)
            ph = (float)sb + fp;
        else
            ph += (float)dt / (float)beat_ms;
        while (ph >= (float)nb)
            ph -= (float)nb;
        beat = (uint32_t)ph;
        ph16 = (uint32_t)((ph - (float)beat) * 16.0f);
        if (ph16 > 15u)
            ph16 = 15u;
    }
    const int snd = metro_sound(), wh = proj.metronome % 3u, sw = wh == 2 || (wh == 1 && recording());
    uint32_t h = hash_u(hash_u(2166136261u, 0x3E7Cu), (beat & 15u) | ph16 << 4 | (uint32_t)snd << 8 | (uint32_t)wh << 12 |
                                                          (uint32_t)sw << 14 | (uint32_t)MAIN_H << 16);
    const float my = (float)MAIN_H * 0.5f, lx = 56.0f, rx = 168.0f;
    if (!big_begin(h))
        return;
    big_split = 110;
    for (int pass = 0; pass < 2; pass++) {
    big_pass_begin(pass);
    {                                                /* left: the metronome, KNOB 1's colour */
        static const char *const WHEN_W[3] = {"off", "recording", "always"};
        const float S = 1.6f;                        /* (larger than Tempo's was) */
        uint16_t c = wh ? KNOB_C[0] : c565_mix(K_BG, KNOB_C[0], 90);
        float top = my - 46.0f, bot = top + 38.0f * S,   /* (its middle with its word: the band's, 2026-12-13) */
              u = (float)((beat & 1u) * 16u + ph16) / 32.0f;
        float a = sw ? 0.38f * fm_sin_turns(u) : 0.0f, px = lx + 24.0f * S * a, py = bot - 6.0f * S - 24.0f * S;
        cv_linef(lx - 14.0f * S, bot, lx + 14.0f * S, bot, c, 2.6f);
        cv_linef(lx - 14.0f * S, bot, lx - 5.0f * S, top, c, 2.6f);
        cv_linef(lx + 14.0f * S, bot, lx + 5.0f * S, top, c, 2.6f);
        cv_linef(lx - 5.0f * S, top, lx + 5.0f * S, top, c, 2.6f);
        cv_linef(lx - 10.0f * S, bot - 6.0f * S, lx + 10.0f * S, bot - 6.0f * S, c, 1.8f);
        if (wh == 1) {
            float pu = 1.0f - (float)ph16 / 16.0f;
            cv_dotf(lx, bot - 6.0f * S - 13.0f * S, (4.2f + 2.2f * pu * pu) * S, c);
        } else {
            cv_linef(lx, bot - 6.0f * S, px, py, c, 2.0f);
            cv_dotf(lx + 15.0f * S * a, bot - 6.0f * S - 15.0f * S, 2.8f * S, c);
        }
        if (!wh)
            cv_linef(lx - 18.0f * S, bot + 2.0f, lx + 18.0f * S, top - 2.0f, KNOB_C[0], 2.6f);
        text_c((int32_t)lx, (int32_t)bot + 8, &FONT_23, WHEN_W[wh], c);
    }
    {                                                /* right: the bubble, KNOB 2's colour, the sound in it */
        const char *nm = METRO_SOUND[snd % NMETRO_SOUND];
        const float cy = my + 10.0f;                 /* (as much lower as the metronome, 2026-12-13) */
        comic_bubble(rx, cy, 56.0f, 50.0f, lx + 32.0f, my - 34.0f, KNOB_C[1]);
        metro_pic(snd, rx, cy - 12.0f, KNOB_C[1]);
        text_c((int32_t)rx, (int32_t)cy + 14, &FONT_23, nm, KNOB_C[1]);
    }
    big_pass_end();
    }
}
/* ARP's Chords: the key and mode large, then the seven degrees, each with the chord a key there plays */
/* a comic treble clef (the musical key's sign), in INK (KNOB 2's colour; its shadow first, in the shadow's colour): a
 * spline through its strokes, its G line's middle at (x, y), sc its size (1: about 46 px high) */
static void comic_clef_in(float x, float y, float sc, uint16_t INK, int gleam);
static void comic_clef(float x, float y, float sc)
{
    loom_no_shadow = 1;                              /* (its shadow whole, even: not each stroke's over the others) */
    comic_clef_in(x + 1.0f, y + 1.0f, sc, c565_mix(K_BG, RGB(48, 44, 32), 90), 0);
    comic_clef_in(x, y, sc, KNOB_C[1], 1);
    loom_no_shadow = 0;
}
static void comic_clef_in(float x, float y, float sc, uint16_t INK, int gleam)
{
    static const int8_t P[][2] = {{2, 2}, {-1, 2}, {-3, 0}, {-2, -3}, {1, -5}, {5, -4}, {8, 0}, {7, 5}, {2, 8}, {-4, 8},
                                  {-9, 4}, {-10, -2}, {-7, -8}, {-1, -14}, {4, -19}, {5, -24}, {3, -28}, {0, -27},
                                  {-2, -23}, {-2, -17}, {0, -6}, {2, 6}, {3, 14}, {1, 19}, {-3, 20}, {-6, 17}};
    const int n = (int)(sizeof P / sizeof P[0]);
    float px = x + P[0][0] * sc, py = y + P[0][1] * sc;
    for (int i = 0; i < n - 1; i++) {                /* (Catmull-Rom through the points) */
        const int8_t *p0 = P[i ? i - 1 : 0], *p1 = P[i], *p2 = P[i + 1], *p3 = P[i + 2 < n ? i + 2 : n - 1];
        for (int k = 1; k <= 6; k++) {
            float u = (float)k / 6.0f, u2 = u * u, u3 = u2 * u;
            float qx = 0.5f * (2.0f * p1[0] + (-p0[0] + p2[0]) * u + (2.0f * p0[0] - 5.0f * p1[0] + 4.0f * p2[0] - p3[0]) * u2 +
                               (-p0[0] + 3.0f * p1[0] - 3.0f * p2[0] + p3[0]) * u3);
            float qy = 0.5f * (2.0f * p1[1] + (-p0[1] + p2[1]) * u + (2.0f * p0[1] - 5.0f * p1[1] + 4.0f * p2[1] - p3[1]) * u2 +
                               (-p0[1] + 3.0f * p1[1] - 3.0f * p2[1] + p3[1]) * u3);
            float w = (i >= 6 && i <= 11) || (i >= 20 && i <= 22) ? 4.0f : 2.7f;   /* (the bowl's belly, the spine: bolder) */
            qx = x + qx * sc, qy = y + qy * sc;
            cv_linef(px, py, qx, qy, INK, w * sc);
            px = qx, py = qy;
        }
    }
    cv_dotf(x - 4.0f * sc, y + 17.0f * sc, 3.4f * sc, INK);   /* the tail's drop */
    for (int k = 0; gleam && k < 3; k++) {           /* (comic strokes: it gleams) */
        float a = 0.03f + (float)k * 0.09f;
        cv_linef(x + 4.0f * sc + 8.0f * fm_sin_turns(a + 0.25f), y - 22.0f * sc - 8.0f * fm_sin_turns(a),
                 x + 4.0f * sc + 13.0f * fm_sin_turns(a + 0.25f), y - 22.0f * sc - 13.0f * fm_sin_turns(a), K_DIM, 1.4f);
    }
}
/* the chord picked, as a picture: a stave, the kind on the key's first degree (its own chord there), moved to C, in c;
 * (x, y) the stave's top left, w its width, s the lines' spacing; st its notes' steps, iv their semitones up */
static void chord_stave(float x, float y, float w, float s, const int8_t *st0, const uint8_t *iv0, int n, uint16_t c)
{
    static const int8_t MAJ[9] = {0, 2, 4, 5, 7, 9, 11, 12, 14};   /* (C major's steps: a step's sign its shift from them) */
    const float bot = y + 4.0f * s, cx = x + w * 0.5f;   /* (E4 the bottom line; C4 a ledger line under it;
                                                      * the notes in the lines' middle, 2026-12-14: 0.58 till then) */
    int prev = -9, shift = 0, acc = 0;
    for (int i = 0; i < 5; i++)
        cv_linef(x, y + (float)i * s, x + w, y + (float)i * s, c, 1.2f);
    cv_linef(cx - s * 1.2f, bot + s, cx + s * 1.2f, bot + s, c, 1.2f);   /* C's ledger line */
    for (int i = 0; i < n; i++) {
        int st = st0[i], sg = st < 9 ? (int)iv0[i] - MAJ[st] : 0;
        float ny, nx, e[16];
        shift = st - prev == 1 && !shift;            /* (a second: the note beside the one under it) */
        prev = st;
        ny = bot + s - (float)st * s * 0.5f, nx = cx + (shift ? s * 1.3f : 0.0f);
        for (int k = 0; k < 8; k++) {                /* its head: a tilted oval, filled */
            float a = (float)k / 8.0f, ca = fm_sin_turns(a + 0.25f), sa = fm_sin_turns(a);
            e[2 * k] = nx + 0.68f * s * ca - 0.22f * s * sa, e[2 * k + 1] = ny + 0.44f * s * sa + 0.22f * s * ca * 0.6f;
        }
        cv_poly(e, 8, c);
        if (sg) {                                    /* its sign, left of the column (stepped out when they crowd) */
            float ax = cx - s * (1.6f + (float)(acc & 1) * 1.5f);
            acc++;
            for (int f = 0; sg < 0 && f < -sg; f++, ax -= 0.9f * s) {   /* a flat (two: a double flat): a stem, a belly */
                cv_linef(ax - 0.3f * s, ny - 1.4f * s, ax - 0.3f * s, ny + 0.4f * s, c, 1.5f);
                cv_linef(ax - 0.3f * s, ny + 0.4f * s, ax + 0.35f * s, ny - 0.1f * s, c, 1.5f);
                cv_linef(ax + 0.35f * s, ny - 0.1f * s, ax - 0.3f * s, ny - 0.35f * s, c, 1.5f);
            }
            if (sg > 0) {
                cv_linef(ax - 0.25f * s, ny - 0.9f * s, ax - 0.25f * s, ny + 0.9f * s, c, 1.4f);
                cv_linef(ax + 0.25f * s, ny - 1.0f * s, ax + 0.25f * s, ny + 0.8f * s, c, 1.4f);
                cv_linef(ax - 0.55f * s, ny - 0.2f * s, ax + 0.55f * s, ny - 0.4f * s, c, 1.3f);
                cv_linef(ax - 0.55f * s, ny + 0.4f * s, ax + 0.55f * s, ny + 0.2f * s, c, 1.3f);
            }
        }
    }
}
/* ARP's Chords (2026-11-17: one card, no knobs' row): KNOB 1 the switch (as Tuning's: a frame round the card, a stroke
 * across it); at the top a comic treble clef, by it the key's root (KNOB 2's colour) and its mode (KNOB 3's), apart
 * from them on the right the chord picked as a stave with it on, its name under (KNOB 4's); under them an octave of plain keys, the
 * key's own each named by the chord a key there plays */
/* the largest face a word fits in w pixels (2026-11-20: the ARP cards' type as large as it goes) */
static const felucca_font_t *fit_big(const char *t, int32_t w)   /* the largest face it fits in w (2026-12-13) */
{
    const felucca_font_t *const F[8] = {&FONT_31, &FONT_23, &FONT_21, &FONT_20, &FONT_19, &FONT_18, &FONT_15,
                                               &FONT_12};
    for (int i = 0; i < 7; i++)
        if (text_w(F[i], t) <= w)
            return F[i];
    return F[7];
}
static const felucca_font_t *fit_face(const char *t, int32_t w)
{
    return text_w(&FONT_20, t) <= w ? &FONT_20 : text_w(&FONT_18, t) <= w ? &FONT_18 : text_w(&FONT_15, t) <= w ? &FONT_15
                                                                                                             : &FONT_12;
}
/* ARP's pages' keys held, grey (2026-11-20: not the track's ink), the one the arp plays a little darker */
#define KEY_HELD_W c565_mix(K_PANEL, K_TEXT, 60)
#define KEY_SND_W c565_mix(K_PANEL, K_TEXT, 110)
#define KEY_HELD_B c565_mix(DARK, K_PANEL, 90)
#define KEY_SND_B c565_mix(DARK, K_PANEL, 150)
static float sc_morph = -1.0f, ar_morph = -1.0f;
static int sc_morph_t = -1, ar_morph_t = -1;
static float card_morph(float *m, int *mt, int t, int on)   /* a card's switch: eased to on or off */
{
    if (*m < 0.0f || *mt != t)
        *m = on ? 1.0f : 0.0f, *mt = t;
    return morph_step(m, on);                        /* (the clock's 300 ms as every switch's, 2026-12-13) */
}
/* ARP's Scale (2026-11-20, as Chords): the key and the mode on top, large; an octave's keys, the scale's lit with
 * their names, the others dark with the note they play instead; KNOB 1 the switch over it all */
/* the notes tape t's player has in now (2026-11-21): the keys, the tape playing, the sequencer; their pitch classes,
 * the lowest (999 none) */
static uint32_t trk_in_pcs(int t, int *low)
{
    uint32_t m = 0;
    *low = 999;
    if (t < 0 || t >= NTRK_RUN)
        return 0;
    for (int w = 0; w < 4; w++)
        for (int i = 0; i < 32; i++)
            if (seq.player[t].phys[w] >> i & 1u) {
                m |= 1u << ((w * 32 + i) % 12);
                if (w * 32 + i < *low)
                    *low = w * 32 + i;
            }
    return m;
}
static void draw_scale(void)
{
    static const uint8_t WHITE[7] = {0, 2, 4, 5, 7, 9, 11}, BLACK[5] = {1, 3, 6, 8, 10}, BAT[5] = {0, 1, 3, 4, 5};
    int t = sel_trk(), key = ch_key(t), mode = ch_mode(t), on = sc_on(t);
    float mo = card_morph(&sc_morph, &sc_morph_t, t, on);
    uint32_t h = hash_u(hash_u(2166136261u, 0x5CA1Eu), (uint32_t)key | (uint32_t)mode << 4 | (uint32_t)(mo * 64.0f) << 12);
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)t << 16 | (uint32_t)is_drum(t) << 24);
    uint32_t hp = 0;                                 /* (the keys held now: their notes lit, as a kit's hits, 2026-11-20) */
    int lo;
    const uint32_t pp = trk_in_pcs(t, &lo);         /* (the notes playing: the tape's too, 2026-11-21) */
    for (int k = 0; k < 32; k++)
        if (ui.keys >> k & 1u)
            hp |= 1u << ((KEY_BASE + k) % 12);
    for (int n = 0; n < 12; n++)                     /* (a white key lit when the note it plays sounds) */
        if (!(n == 1 || n == 3 || n == 6 || n == 8 || n == 10) && pp >> ((on ? sc_map(t, 60 + n) : n) % 12) & 1u)
            hp |= 1u << n;
        else if (!on && (n == 1 || n == 3 || n == 6 || n == 8 || n == 10) && pp >> n & 1u)
            hp |= 1u << n;
    h = hash_u(h, hp);
    if (!big_begin(h))
        return;
    if (is_drum(t)) {                                /* a kit (2026-11-20): a large drum; its tape's pill, an arrow, the
                                                      * clef struck through; no scale for it */
        for (int pass = 0; pass < 2; pass++) {
            const float cx = 120.0f, ty = 37.0f, by = 81.0f, rx = 46.0f, ry = 12.0f;   /* (7 lower: off the top, 2026-12-13) */
            const uint16_t c = trk_ink(t);
            big_pass_begin(pass);
            for (float y = ty; y <= by + ry; y += 1.0f) {   /* (its shell, down to its foot's curve) */
                float hw = y <= by ? rx : rx * fm_sqrtf(fm_maxf(1.0f - (y - by) * (y - by) / (ry * ry), 0.0f));
                cv_linef(cx - hw, y, cx + hw, y, c565_mix(K_BG, c, 70), 1.0f);
            }
            for (int i = 0; i <= 8; i++) {           /* (the cords between the hoops) */
                float x = cx - rx + 2.0f * rx * (float)i / 8.0f;
                cv_linef(x, ty + ry * 0.6f, x + (i & 1 ? -5.0f : 5.0f) * 0.0f + (float)(i < 8 ? rx / 8.0f : 0.0f), by + ry * 0.6f, c, 1.4f);
            }
            pic_ring(cx, by, rx, ry, c);             /* (its foot's hoop, then the head over all) */
            cv_linef(cx - rx, ty, cx - rx, by, c, 2.4f);
            cv_linef(cx + rx, ty, cx + rx, by, c, 2.4f);
            for (float a = 0.0f; a < 1.0f; a += 0.01f) {   /* (the head: filled pale, its hoop) */
                float x = rx * fm_sin_turns(a + 0.25f), y = ry * fm_sin_turns(a);
                cv_linef(cx, ty, cx + x, ty + y, RGB(246, 240, 226), 2.0f);
            }
            pic_ring(cx, ty, rx, ry, c);
            cv_linef(cx - 40.0f, ty - 26.0f, cx - 8.0f, ty + 2.0f, K_DIM, 3.0f);   /* (two sticks, their tips on the head) */
            cv_linef(cx + 40.0f, ty - 26.0f, cx + 8.0f, ty + 2.0f, K_DIM, 3.0f);
            cv_dotf(cx - 8.0f, ty + 2.0f, 2.6f, K_DIM);
            cv_dotf(cx + 8.0f, ty + 2.0f, 2.6f, K_DIM);
            {
                const int32_t py = 104, ph = 32, pw = tpill_w(&FONT_31, ph), px = 48 - pw / 2;
                tape_pill(px, py, pw, ph, &FONT_31, TRK_LABEL(t), PILL_DARK, K_BG);   /* (colourless, pump by's) */
                cv_linef(98.0f, (float)py + 16.0f, 126.0f, (float)py + 16.0f, K_DIM, 3.0f);   /* (an arrow, right: between
                                                      * the pill and the clef) */
                {
                    const float hd[6] = {134.0f, (float)py + 16.0f, 124.0f, (float)py + 9.0f, 124.0f, (float)py + 23.0f};
                    cv_poly(hd, 3, K_DIM);
                }
                comic_clef_in(175.0f, (float)py + 16.0f, 1.25f, K_DIM, 0);   /* (grey, 2026-11-20) */
                cv_linef(150.0f, (float)py + 38.0f, 200.0f, (float)py - 6.0f, K_DIM, 4.0f);   /* (struck through) */
            }
            {
                const char *m = "No scale for drum kits!";
                text_c(120, MAIN_H - 34, fit_face(m, 228), m, K_TEXT);
            }
            big_pass_end();
        }
        return;
    }
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        comic_clef(22.0f, 36.0f, 0.95f);
        {                                            /* the key and the scale as rolls (2026-11-20): the one now large in
                                                      * a frame, level with the clef's middle; the one before over it,
                                                      * the next under it, smaller and faint */
            const int32_t fy = 19, fh = 38;
            const int m = on ? mode + 1 : 0;
            for (int col = on ? 0 : 1; col < 2; col++) {   /* (chromatic: no key column, 2026-12-05) */
                const int32_t x = col ? 98 : 44, w = col ? 136 : 48, cx = x + w / 2;
                const uint16_t c = KNOB_C[col], cf = c565_mix(K_BG, c, 120);   /* (KNOB 1 the key, 2 the scale,
                                                      * 2026-12-13) */
                const char *now = col ? SC_NAME[m] : NOTE_NAME[key];
                const char *pv = col ? (m > 0 ? SC_NAME[m - 1] : 0) : key > 0 ? NOTE_NAME[key - 1] : 0;   /* (no way round) */
                const char *nx = col ? (m < NCMODE ? SC_NAME[m + 1] : 0) : key < 11 ? NOTE_NAME[key + 1] : 0;
                const felucca_font_t *f = fit_big(now, w - 8);   /* (harm. minor: as large as the frame lets it,
                                                      * 2026-12-13) */
                cv_frame(x, fy, w, fh, 6, c, K_BG);  /* (the key never grey: chromatic too, 2026-11-20) */
                text_c(cx, cap_y(fy, fh, f), f, now, c);
                if (pv)
                    text_c(cx, 0, fit_face(pv, w) == &FONT_20 ? &FONT_18 : fit_face(pv, w), pv, cf);
                if (nx)
                    text_c(cx, fy + fh + 2, fit_face(nx, w) == &FONT_20 ? &FONT_18 : fit_face(nx, w), nx, cf);
            }
        }
        {
            const int32_t x0 = 8, ww = 32, top = 78, wh = MAIN_H - top - 12, bw = 20, bh = wh * 3 / 5;
            const uint16_t DARK = SKEUO ? RGB(84, 64, 46) : K_LINE;
            for (int i = 0; i < 7; i++) {            /* the white keys: the scale's notes in a row (the first its root) */
                int n = WHITE[i];
                const char *nm = NOTE_NAME[(on ? sc_map(t, 60 + n) : 60 + n) % 12];
                int32_t x = x0 + i * ww;
                bent_key(x, top, ww, wh, 0.0f, K_BG);
                bent_key(x + 1, top, ww - 2, wh, 0.0f, hp >> n & 1u ? KEY_HELD_W : K_PANEL);   /* (held: grey, 2026-11-20) */
                text_c(x + ww / 2, top + wh - 24, fit_face(nm, ww - 4), nm, K_DIM);   /* (as the Arpeggiator's) */
            }
            for (int i = 0; i < 5; i++) {            /* the black keys: as they are (a note off the scale) */
                int32_t x = x0 + (BAT[i] + 1) * ww - bw / 2;
                bent_key(x - 1, top, bw + 2, bh + 1, 0.0f, K_BG);
                bent_key(x, top, bw, bh, 0.0f, hp >> BLACK[i] & 1u ? KEY_HELD_B : DARK);
                if (on) {                            /* (the scale's note it plays) */
                    const char *bn = NOTE_NAME[sc_map(t, 60 + BLACK[i]) % 12];
                    text_c(x + bw / 2, top + bh - 18, text_w(&FONT_15, bn) <= bw ? &FONT_15 : &FONT_12, bn,
                           c565_mix(DARK, K_PANEL, 150));
                }
            }
        }
        (void)mo;
        big_pass_end();
    }
}
/* ARP's Arpeggiator (2026-11-20, as Chords): the pattern, the range, the speed large in their knobs' colours, each over
 * a little picture; an octave's keys under them, the notes held in the track's ink, the one playing bright; KNOB 1
 * the switch over it all */
static void draw_arp_card(void)
{
    static const uint8_t WHITE[7] = {0, 2, 4, 5, 7, 9, 11}, BLACK[5] = {1, 3, 6, 8, 10}, BAT[5] = {0, 1, 3, 4, 5};
    int t = sel_trk(), on = pl_type(t) == PL_ARP;
    const player_t *pr = &seq.player[t < NTRK_RUN ? t : 0];
    float mo = card_morph(&ar_morph, &ar_morph_t, t, on);
    knob_t k[4];
    uint32_t held = 0, snd = 0;
    page_knobs(k);
    for (int i = 0; i < pr->nheld && i < 16; i++)
        held |= 1u << (pr->held[i] % 12);
    for (int i = 0; i < 4; i++)
        for (int n = 0; n < 32; n++)
            if (pr->phys[i] >> n & 1u)
                held |= 1u << ((i * 32 + n) % 12);
    if (pr->arp_note > 0)
        snd = 1u << (pr->arp_note % 12);
    uint32_t h = hash_u(hash_u(2166136261u, 0xA4Bu), held | snd << 12 | (uint32_t)(mo * 64.0f) << 24);
    for (int i = 1; i < 4; i++)
        h = hash_s(h, k[i].val);
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)t << 16);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        for (int i = 1; i < 4; i++) {                /* pattern, range, speed: a column each, a picture over its value
                                                      * (2026-11-20: no names) */
            static const float CX[4] = {0.0f, 64.0f, 142.0f, 196.0f};   /* (the range right, the pattern with it:
                                                      * room for "bounce+" in 31, the user 2026-12-14) */
            const float cx = CX[i], cy = 26.0f;
            const uint16_t c = KNOB_C[i];
            const uint8_t *par = proj.trk[t].par;
            char v[24], num[16], unit[8];
            {                                        /* (its value as the arp has it, off too: never "-", 2026-11-20) */
                static const uint8_t AP[4] = {0, TP_P2, TP_P3, TP_P1};
                uint8_t tmp[NTP];
                for (int q = 0; q < NTP; q++)
                    tmp[q] = proj.trk[t].par[q];
                tmp[TP_PLAYER] = PL_ARP;
                num[0] = unit[0] = 0;
                {                                    /* (out of range as it plays: range 0 of old presets is 1) */
                    const tp_info_t *in = tp_info_par(AP[i], tmp);
                    tmp[AP[i]] = (uint8_t)(tmp[AP[i]] < in->lo ? in->lo : tmp[AP[i]] > in->hi ? in->hi : tmp[AP[i]]);
                }
                tp_text_par(AP[i], tmp[AP[i]], tmp, num, unit);
                v[0] = 0;
                s_cat(s_cat(v, num), unit);
            }
            if (i == 1) {                            /* the pattern: five notes, their order's shape */
                static const int8_t SH[6][5] = {{4, 2, 0, -2, -4}, {-4, -2, 0, 2, 4}, {4, 0, -4, 0, 4},
                                                {4, 0, -4, -4, 0}, {0, -4, 2, -2, 4}, {2, -4, 4, -1, -3}};
                const int8_t *q = SH[par[TP_P2] % 6];
                for (int j = 0; j < 5; j++) {
                    float x = cx - 20.0f + 10.0f * (float)j, y = cy + 2.0f * (float)q[j];
                    if (j)
                        cv_linef(x - 10.0f, cy + 2.0f * (float)q[j - 1], x, y, c565_mix(K_BG, c, 120), 1.6f);
                    cv_dotf(x, y, 3.2f, c);
                }
            } else if (i == 2) {                     /* the range: its octaves, a keyboard's strip each, stacked */
                int r = par[TP_P3] < 1 ? 1 : par[TP_P3] > 4 ? 4 : par[TP_P3];
                for (int j = 0; j < r; j++) {
                    int32_t y = (int32_t)cy + 10 - j * 7;
                    cv_round((int32_t)cx - 16, y, 32, 5, 1, c);
                    for (int b = 0; b < 4; b++)
                        cv_rect((int32_t)cx - 13 + b * 8, y, 2, 3, K_BG);
                }
            } else {                                 /* the speed: a note, its flags (a 3 over it: a triplet) */
                int sp = par[TP_P1] % 9, fl = sp / 2;
                pic_ring(cx - 4.0f, cy + 9.0f, 5.0f, 3.6f, c);
                cv_dotf(cx - 4.0f, cy + 9.0f, 3.4f, c);
                cv_linef(cx + 0.5f, cy + 9.0f, cx + 0.5f, cy - 12.0f, c, 1.8f);
                for (int f = 0; f < fl; f++)
                    cv_linef(cx + 0.5f, cy - 12.0f + 4.0f * (float)f, cx + 8.0f, cy - 6.0f + 4.0f * (float)f, c, 1.8f);
                if (sp & 1)
                    text_c((int32_t)cx + 16, (int32_t)cy - 14, &FONT_12, "3", c);
            }
            {                                        /* (as large as it fits, 2026-12-13) */
                const felucca_font_t *f = fit_big(v, i == 2 ? 40 : 112);   /* (the outer ones as large as the room
                                                      * lets them, moved in, clear of the card's frame, 2026-12-14) */
                const int32_t w = text_w(f, v);
                int32_t x = (int32_t)cx;
                if (x - w / 2 < 10)
                    x = 10 + w / 2;
                if (x + w / 2 > 230)
                    x = 230 - w / 2;
                text_c(x, cap_y(42, 34, f), f, v, c);
            }
        }
        {
            const int32_t x0 = 8, ww = 32, top = 78, wh = MAIN_H - top - 12, bw = 20, bh = wh * 3 / 5;
            const uint16_t DARK = SKEUO ? RGB(84, 64, 46) : K_LINE;
            for (int i = 0; i < 7; i++) {
                int n = WHITE[i];
                int32_t x = x0 + i * ww;
                bent_key(x, top, ww, wh, 0.0f, K_BG);
                bent_key(x + 1, top, ww - 2, wh, 0.0f, snd >> n & 1u ? KEY_SND_W : held >> n & 1u ? KEY_HELD_W : K_PANEL);
                text_c(x + ww / 2, top + wh - 24, fit_face(NOTE_NAME[n], ww - 2), NOTE_NAME[n],
                       K_DIM);
            }
            for (int i = 0; i < 5; i++) {
                int n = BLACK[i];
                int32_t x = x0 + (BAT[i] + 1) * ww - bw / 2;
                bent_key(x - 1, top, bw + 2, bh + 1, 0.0f, K_BG);
                bent_key(x, top, bw, bh, 0.0f, snd >> n & 1u ? KEY_SND_B : held >> n & 1u ? KEY_HELD_B : DARK);
            }
        }
        knob1_switch(mo, KNOB_C[0]);
        big_pass_end();
    }
}
/* SEQ's step sequencer (2026-11-20): a roll, a row a note (a kit's: a row a sound), a column a step (a bar's
 * sixteenths, the beats' lines darker), the step playing lit; under it, below the step the keys write next, KNOB 4's
 * arrows and its number (moving with it); under them KNOB 2's slide switch (stop, play: the sampler's look) and KNOB
 * 3's bin. KNOB 1: on, the card framed; off, struck through */
/* KNOB 4's erase | stop | play: the sampler's switch (its look, one place a turn), at the card's foot; kx where its
 * knob sits (-1 erase .. 1 play) */
static void play_switch(float kx)
{
    const uint16_t C = KNOB_C[3];
    const float cx = 120.0f, cy = (float)MAIN_H - 30.0f, sp = 44.0f, w = 140.0f, x0s = cx - w * 0.5f,
                px = cx + kx * sp, sc = 1.3f;   /* (in the middle, larger: 2026-11-20) */
    const int near = (int)(kx < -0.5f ? 0 : kx > 0.5f ? 2 : 1);
    cv_round((int32_t)x0s, (int32_t)(cy - 18.0f), (int32_t)w, 36, 18, C);
    cv_round((int32_t)x0s + 2, (int32_t)(cy - 16.0f), (int32_t)w - 4, 32, 16, K_BG);
    cv_round((int32_t)(px - 21.0f), (int32_t)(cy - 14.0f), 42, 28, 14, C);
    for (int i = 0; i < 3; i++) {
        const float x = cx + (float)(i - 1) * sp;
        const uint16_t ic = i == near ? K_BG : C;
        if (i == 0) {                        /* (a bin: the sampler's) */
            const int32_t bw = 13, bx = (int32_t)(x + 0.5f) - bw / 2, by = (int32_t)(cy - 3.0f * sc + 0.5f);
            cv_round(bx, by, bw, 13, 2, ic);
            cv_rect((int32_t)(x + 0.5f) - 9, by - 4, 18, 3, ic);
            cv_rect((int32_t)(x + 0.5f) - 3, by - 7, 7, 3, ic);
        } else if (i == 1)
            cv_round((int32_t)(x - 6.5f + 0.5f), (int32_t)(cy - 6.5f + 0.5f), 13, 13, 2, ic);
        else {
            const float tri[6] = {x - 4.5f * sc, cy - 6.5f * sc, x + 6.5f * sc, cy, x - 4.5f * sc, cy + 6.5f * sc};
            cv_poly(tri, 3, ic);
        }
    }
}
static float stp_morph = -1.0f, stp_kx;
static uint32_t stp_bin_t;                           /* (erased: when; the knob to the bin and back) */
static int stp_morph_t = -1;
static int stp_has(int t, int i, int v)           /* (1 the note starts there, 2 held on there: NOTE LENGTH) */
{
    for (int k = 0; k < SQ_NN; k++)
        if ((stp_steps(t)[i][k] & 127) == v)
            return stp_melodic(t) && stp_steps(t)[i][k] >> 7 ? 2 : 1;
    return 0;
}
/* SEQ's SCENE CHAIN (2026-12-14), a page of its own: its 20 places in two rows (the number over the letter; the one the
 * keys fill ringed, SELECT moves it; the one playing dark), under them the FM-1's keys with their letters (A the
 * leftmost, B the black by it ...), the keys with a scene full, the rest pale; KNOB 4 erase | stop | play */
static float chain_kx;
static uint32_t chain_bin_t;
static void draw_chain(void)
{
    const uint8_t *R = &pats.tape.patch[TAPE_N][0][0];
    const int run = chain_running(), play = run ? chain_slot[seq.tp->ch_i < 20 ? seq.tp->ch_i : 0] : -1;
    const uint16_t INK = RGB(58, 42, 30), KW = RGB(252, 249, 242), KF = RGB(112, 86, 62), KB = RGB(70, 52, 38);
    uint32_t h;
    {
        float to = chain_bin_t && plat_ms() - chain_bin_t < 220u ? -1.0f : run ? 1.0f : 0.0f;
        chain_kx += (to - chain_kx) * 0.35f;
        if (chain_kx - to < 0.02f && chain_kx - to > -0.02f)
            chain_kx = to;
    }
    h = hash_u(hash_u(2166136261u, 0xC4A1u), (uint32_t)sc_cur | (uint32_t)(play + 1) << 8 | (uint32_t)MAIN_H << 16);
    h = hash_u(h, (uint32_t)(int32_t)(chain_kx * 64.0f + 128.0f));
    for (int i = 0; i < SC_CHN; i++)
        h = hash_u(h, R[SC_CHAIN + i] | (uint32_t)i << 8);
    for (int i = 0; i < sc_n; i++)
        h = hash_u(h, sc_l[i] | (uint32_t)i << 8);
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        const felucca_font_t *nf = &FONT_31;         /* (the numbers as large as the places let them, all one face, the
                                                      * user 2026-12-14) */
        for (int i = 0; i < SC_CHN; i++) {
            char nm[4];
            const felucca_font_t *f;
            num_s((uint32_t)i + 1u, nm);
            f = fit_big(nm, 21);                     /* (the place's whole width, 2026-12-14) */
            if (f->h < nf->h)
                nf = f;
        }
        const int32_t ncap = nf == &FONT_31 ? 21 : nf == &FONT_23 ? 16 : nf == &FONT_21 ? 15 : nf == &FONT_20 ? 14
                           : nf == &FONT_19 ? 13 : nf == &FONT_18 ? 12 : 11;
        big_pass_begin(pass);
        for (int i = 0; i < SC_CHN; i++)
            if (i == play && i != sc_cur) {   /* (the playing one first, the ring over it: a ring right
                                                      * by it no more left a light seam between, the user 2026-12-14) */
                const int32_t cw = 22, x = 10 + (i % 10) * cw, y = 6 + (i / 10) * 46, rh = 44;
                cv_round(x - 1, y - 1, cw + 2, rh + 2, 11, c565_mix(K_BG, K_TEXT, 150));
            }
        for (int i = 0; i < SC_CHN; i++) {           /* (the ring and the playing one's fill first, the words after: a
                                                      * neighbour's ring no more cutting into the fill, 2026-12-14) */
            const int32_t cw = 22, x = 10 + (i % 10) * cw, y = 6 + (i / 10) * 46, rh = 44;
            const uint16_t fill = c565_mix(K_BG, K_TEXT, 150);
            if (i == sc_cur)                         /* (ringed: the place the next key fills) */
            {                                /* (two plain rounds, the ring's dark one, the inside over it: no
                                                      * light seam right, no gap under, the user 2026-12-14) */
                cv_round(x - 1, y - 1, cw + 2, rh + 2, 11, K_TEXT);
                cv_round(x + 1, y + 1, cw - 2, rh - 2, 9, i == play ? fill : K_BG);
            }
        }
        for (int i = 0; i < SC_CHN; i++) {
            const int32_t cw = 22, x = 10 + (i % 10) * cw, y = 6 + (i / 10) * 46, rh = 44, L = R[SC_CHAIN + i];
            const int has = L && scene_of_letter(L - 1) >= 0;
            char nm[4], lt[2] = {L ? (char)('A' + L - 1) : '-', 0};
            const uint16_t fill = c565_mix(K_BG, K_TEXT, 150);
            num_s((uint32_t)i + 1u, nm);
            (void)fill;
            text_c(x + cw / 2, cap_y(y + 5, ncap, nf), nf, nm, i == play ? K_BG : K_DIM);
            text_c(x + cw / 2, cap_y(y + rh - 6 - 16, 16, &FONT_23), &FONT_23, lt,
                   i == play ? K_BG : has ? K_TEXT : c565_mix(K_BG, K_TEXT, 90));   /* (its foot 6 px over the place's
                                                      * edge, 2026-12-14) */
        }
        {                                            /* the keys: only as far as the scenes' letters go, as wide as that
                                                      * lets them, their letters as large (the user 2026-12-14) */
            const felucca_font_t *const F[8] = {&FONT_31, &FONT_23, &FONT_21, &FONT_20, &FONT_19, &FONT_18, &FONT_15,
                                                &FONT_12};
            static const int8_t CAP[8] = {21, 16, 15, 14, 13, 12, 11, 9};
            int top = 0, nw = 0;
            for (int q = 0; q < sc_n; q++)
                if (sc_l[q] < SC_MAXN && sc_l[q] + 1 > top)
                    top = sc_l[q] + 1;
            if (top < 1)
                top = 1;
            for (int w = 0; w < 16; w++)             /* (the whites up to the last key; a black last: the white after it) */
                if (WHITE_K[w] < top || (w > 0 && WHITE_K[w - 1] < top - 1))
                    nw = w + 1;
            if (nw < 4)
                nw = 4;                              /* (at least C to F, scene A alone too, the user 2026-12-15) */
            {
                const int32_t ky = 100, kh = 34, wk = 224 / nw > 56 ? 56 : 224 / nw, kx0 = 120 - nw * wk / 2,
                              bw = wk * 6 / 10, bh = kh * 60 / 100;
                const felucca_font_t *wf = F[7], *bf = F[7];
                int32_t wcap = 9, bcap = 9;
                const int wide = wk - bw >= 18;      /* (wide keys: the whites' letters between the blacks, the keys'
                                                      * whole height) */
                for (int i = 7; i >= 0; i--) {       /* (one face for the whites, one for the blacks: the widest letter's) */
                    if (CAP[i] <= (wide ? kh - 10 : kh - bh - 6) && text_w(F[i], "W") <= (wide ? wk - bw - 2 : wk - 6))
                        wf = F[i], wcap = CAP[i];
                    if (CAP[i] <= bh - 6 && text_w(F[i], "W") <= bw - 3)
                        bf = F[i], bcap = CAP[i];
                }
                for (int w = 0; w < nw; w++) {       /* the white keys */
                    const int k = WHITE_K[w], on = k < SC_MAXN && scene_of_letter(k) >= 0;
                    const int32_t x = kx0 + w * wk;
                    char lt[2] = {(char)('A' + k), 0};
                    cv_frame(x, ky, wk - 1, kh, 3, on ? KF : c565_mix(K_BG, KF, 90), on ? KW : c565_mix(K_BG, KW, 110));
                    if (on)                          /* (a faint key, no scene: no letter, the user 2026-12-14) */
                        text_c(x + (wk - 1) / 2, cap_y(wide ? ky + (kh - wcap) / 2 : ky + kh - 4 - wcap, wcap, wf), wf, lt,
                               on ? INK : c565_mix(K_BG, INK, 70));
                }
                for (int b = 0; b < 11; b++) {       /* the black keys, between them */
                    const int k = BLACK_K[b], on = k < SC_MAXN && scene_of_letter(k) >= 0;
                    int wl = 0;
                    char lt[2] = {(char)('A' + k), 0};
                    while (wl < 16 && WHITE_K[wl] < k)
                        wl++;
                    if (wl >= nw)                    /* (the blacks between the whites shown: scene A alone too,
                                                      * 2026-12-15; was: up to the last letter) */
                        break;
                    {
                        const int32_t x = kx0 + wl * wk - 1 - bw / 2;
                        cv_frame(x, ky, bw, bh, 2, on ? KB : c565_mix(K_BG, KB, 80), on ? KB : c565_mix(K_BG, KB, 80));
                        if (on) {                    /* (over the whites' frames: the black key covers them; not
                                                      * audited as a label crossing them, 2026-12-18) */
                            ga_pic = 1;
                            text_c(x + bw / 2, cap_y(ky + 3, bcap, bf), bf, lt, KW);
                            ga_pic = 0;
                        }
                    }
                }
            }
        }
        play_switch(chain_kx);
        big_pass_end();
    }
}
static void draw_step(void)
{
    const int t = stp_trk(), n = stp_len_ui();
    const tape_t *T = &pats.tape;
    int rows[SQ_MAX * SQ_NN], nr = 0, drum = t >= 0 && is_drum(t), on = t >= 0 && (T->sq_on >> t & 1u);
    int run = t >= 0 && seq.player[t].stp_run, pos = t >= 0 ? seq.player[t].stp_pos : 0, cur = t >= 0 ? stp_cur[t] % n : 0;
    float mo = card_morph(&stp_morph, &stp_morph_t, t, on);
    {                                                /* (KNOB 2's switch: sliding to its place) */
        float to = stp_bin_t && plat_ms() - stp_bin_t < 220u ? -1.0f : run ? 1.0f : 0.0f;
        stp_kx += (to - stp_kx) * 0.35f;
        if (stp_kx - to < 0.02f && stp_kx - to > -0.02f)
            stp_kx = to;
    }
    uint32_t h = hash_u(hash_u(2166136261u, 0x57E9u), (uint32_t)(t + 1) | (uint32_t)n << 4 | (uint32_t)cur << 10 |
                                                       (uint32_t)run << 16 | (uint32_t)pos << 17 | (uint32_t)(mo * 64.0f) << 24);
    if (t >= 0)
        for (int i = 0; i < n; i++)
            for (int k = 0; k < SQ_NN; k++)
                h = hash_u(h, stp_steps(t)[i][k] | (uint32_t)(i * SQ_NN + k) << 8);
    h = hash_u(h, t >= 0 ? T->sq_mode[t] : 0u);
    h = hash_u(h, stp_hold_len);
    for (int p = 0; t >= 0 && p < SQ_FING; p++)      /* (Fingers' patterns: which have notes) */
        h = hash_u(h, (uint32_t)stp_any_in(T->sq_fing[t][p]) << p);
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)drum << 12 | (uint32_t)(int32_t)(stp_kx * 64.0f + 128.0f) << 16);
    if (!big_begin(h))
        return;
    if (t >= 0)                                      /* the rows: the notes the steps have, high to low (a kit's sounds:
                                                      * its first key at the top) */
        for (int i = 0; i < n; i++)
            for (int q = 0; q < SQ_NN; q++) {
                int v = stp_steps(t)[i][q] & 127, j, k;   /* (bit 7: held on, a ratchet) */
                if (!v)
                    continue;
                for (j = 0; j < nr && rows[j] != v; j++)
                    ;
                if (j < nr)
                    continue;
                for (k = nr++; k > 0 && (drum ? rows[k - 1] > v : rows[k - 1] < v); k--)
                    rows[k] = rows[k - 1];
                rows[k] = v;
            }
    for (int pass = 0; pass < 2; pass++) {
        const int32_t x0 = 16, x1 = 224, y0 = T->sq_mode[t >= 0 ? t : 0] ? 75 : 42, y1 = MAIN_H - 92, cw = (x1 - x0) / n,
                      gx1 = x0 + cw * n;   /* (taller,
                                                      * room over and under it, 2026-11-20) */
        big_pass_begin(pass);
        if (t < 0) {
            knob1_switch(0.0f, KNOB_C[0]);
            big_pass_end();
            continue;
        }
        {                                            /* KNOB 2 on top: NORMAL | FINGERS, and Fingers' eight patterns
                                                      * (white keys 1..8): the one edited full, one with notes light,
                                                      * an empty one framed (2026-11-20) */
            const uint16_t C = KNOB_C[1];
            const int m = T->sq_mode[t] % (SQ_FING + 1);
            const int32_t sy = 10, sh = 26, sx = 8, sw = 224, tw = text_w(&FONT_20, "PATTERN-MIX"), rw = tw + 24,
                          hw = sw - rw, tx = sx + hw + (rw - tw) / 2;   /* (the larger face, 2026-11-21; BASIC the
                                                      * narrower part, PATTERN-MIX's as its name needs) */
            cv_round(sx, sy, sw, sh, 9, C);
            cv_round(sx + 1, sy + 1, sw - 2, sh - 2, 8, K_BG);
            cv_round(m ? sx + hw : sx + 1, sy + 1, m ? rw - 1 : hw - 1, sh - 2, 8, C);
            text_c(sx + hw / 2, cap_y(sy, sh, &FONT_20), &FONT_20, "MELODIC", m ? C : K_BG);   /* (Basic renamed,
                                                      * 2026-12-02) */
            cv_text(tx, cap_y(sy, sh, &FONT_20), &FONT_20, "PATTERN-MIX", m ? K_BG : C);
            if (m)                                   /* (its patterns under it, from where its name begins: pills, as
                                                      * the tape tools' keys) */
                for (int p = 0; p < SQ_FING; p++) {
                    const int32_t kw = 17, kx = sx + sw - SQ_FING * (kw + 1) + 1 + p * (kw + 1), ky = sy + sh + 3, kh = 31;   /* (30 %
                                                      * larger, the user 2026-12-14) */   /* (+2:
                                                      * the name's ink begins there, measured) */
                    char d[2] = {(char)('1' + p), 0};
                    int full = stp_any_in(T->sq_fing[t][p]);
                    uint16_t fill = p == m - 1 ? C : full ? c565_mix(K_BG, C, 80) : RGB(252, 249, 242);
                    cv_frame(kx, ky, kw, kh, kw / 2, p == m - 1 ? C : RGB(112, 86, 62), fill);
                    const felucca_font_t *df = fit_big("8", kw - 4);   /* (as large as the pill lets it, one face
                                                      * for all, 2026-12-14) */
                    text_c(kx + kw / 2, cap_y(ky, kh, df), df, d, p == m - 1 ? K_BG : RGB(58, 42, 30));
                }
        }
        cv_round(x0 - 2, y0 - 2, gx1 - x0 + 4, y1 - y0 + 4, 4, c565_mix(K_BG, K_LINE, 60));
        cv_rect(x0 + cur * cw + 1, y0, cw - 1, y1 - y0, c565_mix(K_BG, K_TEXT, 70));   /* (the step the keys write;
                                                      * neutral, not KNOB 4's lilac, 2026-12-13) */
        /* (the step playing: no darker column, its notes not white; the cursor, grey, follows it, the user
         * 2026-12-14) */
        for (int i = 0; i <= n; i++)                 /* the steps' lines, the beats' darker (stronger, 2026-12-13) */
            cv_rect(x0 + i * cw, y0, 1, y1 - y0, i % 4 ? c565_mix(K_BG, K_TEXT, 90) : c565_mix(K_BG, K_TEXT, 190));
        if (nr) {
            int32_t rh = (y1 - y0) / nr, ry = y0 + (y1 - y0 - rh * nr) / 2;   /* (the rows the grid's whole height,
                                                      * shrinking only as more notes come in, as the piano roll's; at
                                                      * most 16 till 2026-12-14) */
            for (int r = 0; r < nr; r++) {
                int32_t y = ry + r * rh;   /* (no names left of it: the steps the whole width, 2026-11-21) */
                for (int i = 0; i < n; i++) {
                    const int hs = stp_has(t, i, rows[r]), bh = rh - 2 > 2 ? rh - 2 : 2;
                    const uint16_t c = RGB(58, 44, 32);   /* (neutral, not the tape's
                                                      * colour, 2026-12-02; darker, 2026-12-13) */
                    if (!hs)
                        continue;
                    cv_round(x0 + i * cw + 1, y + 1, cw - 1, bh, 2, c);
                    if (hs == 2 && i > 0)            /* (held on: one with the step before, no gap) */
                        cv_rect(x0 + i * cw - 2, y + 1, 5, bh, c);
                    if (hs == 1 && !stp_melodic(t)) {   /* (a ratchet: its hits, the box split) */
                        const int rr = stp_ratchet(t, i);
                        for (int q = 1; q < rr; q++)
                            cv_rect(x0 + i * cw + 1 + (cw - 1) * q / rr, y + 2, 1, bh - 2, K_BG);
                    }
                }
            }
        }
        {                                            /* KNOB 3 over the step (2026-12-02): Melodic's NOTE LENGTH ("4
                                                      * steps"), Pattern-Mix's RATCHET ("4x"), no pictures */
            const float cx = (float)(x0 + cur * cw) + (float)cw * 0.5f, ay = (float)MAIN_H - 68.0f;
            const int mel = stp_melodic(t), v = mel ? (stp_hold_len ? stp_hold_len : stp_step_len(t, cur)) : stp_ratchet(t, cur);
            char sn[8];
            const char *unit = mel ? "length" : "";   /* (before the number, the user 2026-12-14; was "steps" after) */
            sn[0] = 0;
            if (v > 0)
                s_cat(num_s((uint32_t)v, sn), mel ? "" : "x");   /* (s_cat writes at its pointer) */
            {
                const int32_t nw = text_w(&FONT_31, v > 0 ? sn : "-"), uw = mel ? 5 + text_w(&FONT_20, unit) : 0, gw = nw + uw;
                int32_t lx = (int32_t)cx - gw / 2;
                const uint16_t c = mel && (v < 1 || drum) ? c565_mix(K_BG, KNOB_C[2], 110) : KNOB_C[2];
                const int32_t ty = cap_y((int32_t)ay - 16, 32, &FONT_31);
                lx = lx < 14 ? 14 : lx + gw > 226 ? 226 - gw : lx;
                if (uw)                              /* ("length", smaller, on the number's line, left of it) */
                    cv_text(lx, ty + 9, &FONT_20, unit, c);
                if (v > 0)
                    cv_text(lx + uw, ty, &FONT_31, sn, c);
                else if (uw)
                    cv_text(lx + uw, ty, &FONT_31, "-", c);
                else
                    text_c((int32_t)cx, ty, &FONT_31, "-", c);
            }
            cv_rect((int32_t)cx, y1 + 3, 1, 4, KNOB_C[2]);   /* (a tick from it to its column) */
        }
        play_switch(stp_kx);                         /* KNOB 4: erase | stop | play */
        knob1_switch(mo, KNOB_C[0]);                 /* (KNOB 1: on, framed; off, struck through) */
        big_pass_end();
    }
}
/* the chord that sounds, by its usual name (2026-11-21): its pitch classes (pcs) and its lowest note (bass); a root
 * among them whose shape is a known one, the bass's first ("Bm", "Cmaj7", "D/F#"); one note: its name; else "~" */
static int chord_heard(uint32_t pcs, int bass, char *out)   /* (its root: -1 none) */
{
    static const char *const SUF[NCTYPE] = {"", "m", "dim", "aug", "sus2", "sus4", "6", "m6", "7", "maj7", "m7",
                                            "m7b5", "dim7", "mMaj7", "7sus4", "add9", "madd9", "+maj7", "5"};
    int nb = 0;
    out[0] = 0;
    for (int i = 0; i < 12; i++)
        nb += (int)(pcs >> i & 1u);
    if (!nb)
        return -1;
    if (nb == 1) {
        s_cat(out, NOTE_NAME[bass % 12]);
        return bass % 12;
    }
    for (int r0 = 0; r0 < 12; r0++) {
        int r = (bass + r0) % 12;
        if (!(pcs >> r & 1u))
            continue;
        for (int ty = 0; ty < NCTYPE; ty++) {
            uint32_t m = 0;
            for (int i = 0; i < 4; i++)
                if (!i || CTYPE_IV[ty][i])
                    m |= 1u << ((r + CTYPE_IV[ty][i]) % 12);
            if (m == pcs) {
                char *e = s_cat(s_cat(out, NOTE_NAME[r]), SUF[ty]);
                if (r != bass % 12)
                    s_cat(s_cat(e, "/"), NOTE_NAME[bass % 12]);
                return r;
            }
        }
    }
    s_cat(out, "~");
    return -1;
}
static float ch_morph = -1.0f;
static int ch_morph_t = -1;
static const felucca_font_t *ch_lf;                  /* (the face of the kind and "strum", 2026-12-14) */
#define STR_X 120.0f                                 /* (KNOB 3 STRUM's picture: its middle, between the kind and the
                                                      * heard chord) */
#define CH_SX 36.0f                                  /* (KNOB 2's picture: left, the heard chord right of it) */
static void draw_chords(void)
{
    static const uint8_t WHITE[7] = {0, 2, 4, 5, 7, 9, 11}, BLACK[5] = {1, 3, 6, 8, 10}, BAT[5] = {0, 1, 3, 4, 5};
    int t = sel_trk(), key = ch_key(t), mode = ch_mode(t), on = ch_on(t);
    int deg[12];
    uint32_t h;
    if (ch_morph < 0.0f || ch_morph_t != t)
        ch_morph = on ? 1.0f : 0.0f, ch_morph_t = t;
    morph_step(&ch_morph, on);
    ch_morph = ch_morph < 0.0f ? 0.0f : ch_morph > 1.0f ? 1.0f : ch_morph;
    h = hash_u(hash_u(2166136261u, 0xC5u), (uint32_t)proj.trk[t].rsv[1] | (uint32_t)proj.trk[t].rsv[2] << 8 |
                                          (uint32_t)proj.trk[t].rsv[3] << 16 | (uint32_t)(ch_morph * 64.0f) << 24);
    h = hash_u(h, (uint32_t)MAIN_H | (uint32_t)t << 16);
    uint32_t hp = 0;                                 /* (the notes played now: the keys held, their chords; grey, as
                                                      * the Arpeggiator's, 2026-11-20) */
    int bass = 999;                                  /* (the lowest of them: the heard chord's name) */
    for (int k = 0; k < 32; k++)
        if (ui.keys >> k & 1u) {
            int n = KEY_BASE + k;
            uint8_t nt[4];
            if (sc_on(t) || on)                      /* (Chords: a white key its degree, 2026-11-21) */
                n = sc_map(t, n);
            if (on && ch_type(t) == CT_RANDOM)     /* (random: the kind each key drew is not known here; the notes
                                                      * sounding say it, below: a power chord no "Am", 2026-12-02) */
                continue;
            if (on)
                for (int c = 0, nn = ch_notes(t, n, nt); c < nn; c++) {
                    hp |= 1u << (nt[c] % 12);
                    bass = nt[c] < bass ? nt[c] : bass;
                }
            else {
                hp |= 1u << (n % 12);
                bass = n < bass ? n : bass;
            }
        }
    {                                                /* (and the tape's, the sequencer's: what the player has in,
                                                      * 2026-11-21) */
        int lo;
        hp |= trk_in_pcs(t, &lo);
        bass = lo < bass ? lo : bass;
    }
    h = hash_u(h, hp | (uint32_t)(bass & 0x3FF) << 12 | (uint32_t)ch_strum_ms() << 22);
    if (!big_begin(h))
        return;
    for (int r = 0, d = 0; r < 12; r++)              /* each pitch class: its degree (-1 none) */
        deg[(key + r) % 12] = CMODE_SET[mode] >> r & 1u ? d++ : -1;
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        {                                            /* the top: the key, its root, its mode */
            uint8_t nt[4], iv[4];                    /* (the key and the mode: Scale's page, 2026-11-20) */
            (void)key, (void)mode;
            int ty = ch_type(t), nn = ch_notes(t, 60 + ch_key(t), nt);   /* (the kind on the first degree) */
            static const int8_t POW[3] = {0, 4, 7};
            for (int i = 0; i < nn; i++)
                iv[i] = (uint8_t)(nt[i] - nt[0]);
            if (ty == NCT - 1)
                nn = 2;                              /* (power: root and fifth, as written) */
            {                                        /* (the kind and "strum" as large as they fit side by side, one
                                                      * face, clear of the card's edge and of the heard chord; every kind
                                                      * centred on one place, the stave over it, the user 2026-12-14) */
                const felucca_font_t *const F[8] = {&FONT_31, &FONT_23, &FONT_21, &FONT_20, &FONT_19, &FONT_18,
                                                           &FONT_15, &FONT_12};
                const char *kn = CT_NAME[ch_type(t)];
                const int32_t kx = (int32_t)CH_SX + 34, sx = (int32_t)STR_X;
                int32_t mw = 0, c0;
                ch_lf = F[7];
                for (int i = 0; i < 8; i++) {        /* (one face for every kind: "7th"'s, the user 2026-12-14) */
                    const int32_t kw = text_w(F[i], "7th"), sw = text_w(F[i], "strum");
                    if (kx - kw / 2 >= 6 && kx + kw / 2 + 6 <= sx - sw / 2 && sx + sw / 2 <= 230) {
                        ch_lf = F[i];
                        break;
                    }
                }
                for (int i = 0; i <= NCT; i++)       /* (the widest kind fixes the place, random too) */
                    if (text_w(ch_lf, CT_NAME[i]) > mw)
                        mw = text_w(ch_lf, CT_NAME[i]);
                c0 = sx - text_w(ch_lf, "strum") / 2 - 8 - mw / 2;
                if (c0 > kx)
                    c0 = kx;
                if (c0 < 6 + mw / 2)
                    c0 = 6 + mw / 2;
                if (c0 < 34)                         /* (the stave's 58 px and its clef inside the card) */
                    c0 = 34;
                text_c(c0, 46, ch_lf, kn, KNOB_C[1]);
                loom_no_shadow = 1;                  /* (its shadow whole first, even: not each note's over the others) */
                chord_stave((float)c0 - 29.0f + 1.0f, 13.0f, 58.0f, 6.5f, ty == NCT - 1 ? POW : CT_STEP[ty], iv, nn,
                            c565_mix(K_BG, RGB(48, 44, 32), 90));
                chord_stave((float)c0 - 29.0f, 12.0f, 58.0f, 6.5f, ty == NCT - 1 ? POW : CT_STEP[ty], iv, nn,
                            KNOB_C[1]);              /* (KNOB 2's: the chord) */
                loom_no_shadow = 0;
            }
            {                                    /* KNOB 3 STRUM between the chord's stave and the heard chord
                                                  * (2026-11-26: as large as the stave, its five lines and heads, "strum"
                                                  * in the kind's face under it): three notes, one after another the
                                                  * more the longer */
                const float s6 = 6.5f, x0 = STR_X - 17.0f, x1 = STR_X + 17.0f, sx = (float)ch_strum_ms() / 200.0f;
                const uint16_t lc = c565_mix(K_BG, KNOB_C[2], 60);
                for (int i = 0; i < 5; i++)
                    cv_linef(x0, 12.0f + (float)i * s6, x1, 12.0f + (float)i * s6, lc, 1.2f);
                for (int i = 0; i < 3; i++) {
                    const float nx = STR_X - 11.0f * sx + 11.0f * sx * (float)i, ny = 12.0f + 4.0f * s6 - (float)i * s6;
                    float e[16];
                    for (int k = 0; k < 8; k++) {        /* (the stave's head: a tilted oval) */
                        float a = (float)k / 8.0f, ca = fm_sin_turns(a + 0.25f), sa = fm_sin_turns(a);
                        e[2 * k] = nx + 0.68f * s6 * ca - 0.22f * s6 * sa;
                        e[2 * k + 1] = ny + 0.44f * s6 * sa + 0.22f * s6 * ca * 0.6f;
                    }
                    cv_poly(e, 8, KNOB_C[2]);
                }
                text_c((int32_t)STR_X, 46, ch_lf, "strum", KNOB_C[2]);
            }
            {                                    /* (right of it: the chord that sounds now, by its name, 2026-11-21) */
                static const char *const RN[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
                char hn[16];
                int rt = chord_heard(hp, bass < 999 ? bass : 0, hn);
                const int32_t l = (int32_t)STR_X + text_w(ch_lf, "strum") / 2 + 8, r = 232, hx = (l + r) / 2;
                if (hn[0]) {                     /* (on "strum"'s line, its face; smaller only if it must, the user
                                                  * 2026-12-14) */
                    const felucca_font_t *f = text_w(ch_lf, hn) <= r - l ? ch_lf : fit_big(hn, r - l);
                    text_c(hx, 46 + ch_lf->h - f->h, f, hn, K_TEXT);
                }
                if (rt >= 0 && deg[rt] >= 0)     /* (over it: its root's degree in the scale; off it: none) */
                    text_c(hx, 14, &FONT_23, RN[deg[rt] % 7], K_DIM);
            }   /* (off: the card struck through, not
                                                      * "off", 2026-11-20) */   /* (its name under it) */
        }
        {                                            /* the octave */
            const int32_t x0 = 8, ww = 32, top = 78, wh = MAIN_H - top - 12, bw = 20, bh = wh * 3 / 5;
            const uint16_t DARK = SKEUO ? RGB(84, 64, 46) : K_LINE;   /* (Tuning's) */
#ifdef GFX_AUDIT
            uint32_t gk = ga_nrnd;
#endif
            for (int i = 0; i < 7; i++) {
                int n = WHITE[i], dg = deg[n];
                int32_t x = x0 + i * ww;
                bent_key(x, top, ww, wh, 0.0f, K_BG);   /* (Tuning's keys, 2026-11-18) */
                bent_key(x + 1, top, ww - 2, wh, 0.0f, hp >> n & 1u ? KEY_HELD_W : K_PANEL);
                if (dg >= 0) {
                    uint8_t nt[4];
                    const char *cn = ch_name(nt, ch_notes(t, 60 + n, nt));
                    cn = cn ? cn : "~";                  /* (a chord of no common name) */
                    text_c(x + ww / 2, top + wh - 40, fit_face(NOTE_NAME[n], ww - 6), NOTE_NAME[n], K_DIM);
                    text_c(x + ww / 2, top + wh - 21, fit_face(cn, ww - 6), cn, K_TEXT);   /* (the largest that fits) */
                }
            }
#ifdef GFX_AUDIT
            ga_nrnd = gk;                            /* (the white keys under the black ones: those labels checked
                                                      * against the black keys alone) */
#endif
            for (int i = 0; i < 5; i++) {
                int n = BLACK[i], dg = deg[n];
                int32_t x = x0 + (BAT[i] + 1) * ww - bw / 2;
                bent_key(x - 1, top, bw + 2, bh + 1, 0.0f, K_BG);
                bent_key(x, top, bw, bh, 0.0f, hp >> n & 1u ? KEY_HELD_B : DARK);
                if (dg >= 0) {                       /* (its chord over it: the key too narrow) */
                    uint8_t nt[4];
                    const char *cn = ch_name(nt, ch_notes(t, 60 + n, nt));
                    text_c(x + bw / 2, top - 15, text_w(&FONT_18, cn ? cn : "~") <= 28 ? &FONT_18 : &FONT_12, cn ? cn : "~",
                           K_TEXT);
                    text_c(x + bw / 2, top + bh - 20, fit_face(NOTE_NAME[n], bw), NOTE_NAME[n], SKEUO ? K_BG : K_DIM);
                }
            }
        }
        knob1_switch(ch_morph, KNOB_C[0]);           /* (KNOB 1 on / off: off, struck through, as Tuning's; on, framed) */
        big_pass_end();
    }
}
/* GLO's Global FX: the two, large, and how much of each */
/* a global effect as a picture: vinyl a record, tape wobble a cassette under a wavering line, rain a cloud and its
 * drops, wind three gusts curling; off a struck-through ring */
static void gfx_pic(int ty, float cx, float cy, float s, uint16_t c, float t)   /* (t: seconds while the tape plays; 0
                                                      * still; s: its size, drawn so: pic_zoom finds no room in the
                                                      * double-buffered card's upper half, 2026-12-02) */
{
    pen_t pn = {0};
#define GX(d) (cx + (d) * s)
#define GY(d) (cy + (d) * s)
    switch (ty) {
    case GX_VINYL:
        cv_dotf(cx, cy, 24.0f * s, c);
        for (int r = 0; r < 3; r++)
            pic_ring(cx, cy, (10.0f + (float)r * 4.5f) * s, (10.0f + (float)r * 4.5f) * s, c565_mix(c, K_BG, 90));
        {                                            /* (the light on it, turning at 33 a minute) */
            float a = t * 0.55f;
            cv_linef(GX(9.0f * fm_sin_turns(a + 0.25f)), GY(9.0f * fm_sin_turns(a)), GX(22.0f * fm_sin_turns(a + 0.25f)),
                     GY(22.0f * fm_sin_turns(a)), c565_mix(c, RGB(255, 255, 255), 110), 2.0f * s);
        }
        cv_dotf(cx, cy, 6.5f * s, c565_mix(K_BG, c, 90));   /* (the label: lighter) */
        cv_dotf(cx, cy, 1.6f * s, K_BG);
        break;
    case GX_WOBBLE:
        cv_frame((int32_t)GX(-28.0f), (int32_t)GY(-10.0f), (int32_t)(56.0f * s), (int32_t)(32.0f * s), (int32_t)(5.0f * s), c, K_BG);
        for (int r = -1; r <= 1; r += 2) {           /* (its reels, turning) */
            float rx = GX((float)r * 13.0f), ry = GY(4.0f);
            pic_ring(rx, ry, 6.0f * s, 6.0f * s, c);
            for (int k = 0; k < 3; k++) {
                float a = t * 0.7f + (float)k / 3.0f;
                cv_linef(rx, ry, rx + 4.0f * s * fm_sin_turns(a + 0.25f), ry + 4.0f * s * fm_sin_turns(a), c, 1.3f * s);
            }
        }
        cv_rect((int32_t)GX(-7.0f), (int32_t)GY(1.0f), (int32_t)(14.0f * s), (int32_t)(6.0f * s), c565_mix(c, K_BG, 120));
        for (int i = 0; i <= 28; i++)                /* (the pitch wavering, over it) */
            pen_to(&pn, GX(-28.0f + (float)i * 2.0f), GY(-20.0f + 4.0f * fm_sin_turns((float)i / 14.0f - t * 0.4f)), c);
        break;
    case GX_WIND:
        for (int g = 0; g < 3; g++) {                /* each gust: a line, curling up at its end, drifting */
            float y = -14.0f + (float)g * 13.0f, l = g == 1 ? 46.0f : 34.0f;
            float x0 = -26.0f + (float)(g == 2) * 8.0f + 3.0f * fm_sin_turns(t * 0.5f + (float)g * 0.3f);
            pen_t q = {0};
            for (int i = 0; i <= 20; i++)
                pen_to(&q, GX(x0 + l * (float)i / 20.0f), GY(y + 1.5f * fm_sin_turns((float)i / 20.0f - t * 0.6f)), c);
            for (int i = 0; i <= 14; i++) {
                float a = (float)i / 14.0f * 0.8f;
                pen_to(&q, GX(x0 + l + 5.0f * fm_sin_turns(a)), GY(y - 5.0f + 5.0f * fm_sin_turns(a + 0.25f)), c);
            }
        }
        break;
    default:                                         /* (off: in its knob's colour, 2026-11-16) */
        pic_ring(cx, cy, 18.0f * s, 18.0f * s, c);
        cv_linef(GX(-13.0f), GY(13.0f), GX(13.0f), GY(-13.0f), c, 2.0f * s);
        break;
    }
#undef GX
#undef GY
}
/* a picture drawn at its size, then grown by sc about (cx, cy) (2026-11-19: Global FX's, half as large again): its box
 * (x0, y0, w, h) read back from the canvas, then each pixel of the larger box from the four nearest of it, written only
 * where it is the picture's (far from the paper's colour: the grain stays the paper's); no room in the canvas: as it is */
static void pic_zoom(int32_t x0, int32_t y0, int32_t w, int32_t h, float cx, float cy, float sc)
{
    uint16_t *tmp = cv_px + cv_w * cv_h;
    const uint16_t bg = K_BG;
    int32_t r0 = y0 + cv_oy, X0, Y0, X1, Y1;
    if (cv_w * cv_h + (uint32_t)(w * h) > CV_MAX || x0 < 0 || x0 + w > (int32_t)cv_w || r0 < cv_y0 || r0 + h > cv_y1)
        return;
    for (int32_t r = 0; r < h; r++)
        for (int32_t k = 0; k < w; k++)
            tmp[r * w + k] = swap16(cv_px[(uint32_t)(r0 + r) * cv_w + (uint32_t)(x0 + k)]);
    X0 = (int32_t)(cx - (cx - (float)x0) * sc), X1 = (int32_t)(cx + ((float)(x0 + w) - cx) * sc + 1.0f);
    Y0 = (int32_t)(cy - (cy - (float)y0) * sc), Y1 = (int32_t)(cy + ((float)(y0 + h) - cy) * sc + 1.0f);
    X0 = X0 < 0 ? 0 : X0, X1 = X1 > (int32_t)cv_w ? (int32_t)cv_w : X1;
    if (Y0 + cv_oy < cv_y0)
        Y0 = cv_y0 - cv_oy;
    if (Y1 + cv_oy > cv_y1)
        Y1 = cv_y1 - cv_oy;
    for (int32_t Y = Y0; Y < Y1; Y++)
        for (int32_t X = X0; X < X1; X++) {
            float u = cx + ((float)X + 0.5f - cx) / sc - 0.5f - (float)x0, v = cy + ((float)Y + 0.5f - cy) / sc - 0.5f - (float)y0;
            int32_t iu = (int32_t)(u + 1.0f) - 1, iv = (int32_t)(v + 1.0f) - 1;
            float fu = u - (float)iu, fv = v - (float)iv, ch[3] = {0.0f, 0.0f, 0.0f};
            for (int q = 0; q < 4; q++) {
                int32_t xx = iu + (q & 1), yy = iv + (q >> 1);
                float wg = ((q & 1) ? fu : 1.0f - fu) * ((q >> 1) ? fv : 1.0f - fv);
                uint16_t p = xx >= 0 && xx < w && yy >= 0 && yy < h ? tmp[yy * w + xx] : bg;
                ch[0] += wg * (float)(p >> 11), ch[1] += wg * (float)(p >> 5 & 63u), ch[2] += wg * (float)(p & 31u);
            }
            {
                int dr = (int)(ch[0] + 0.5f) - (int)(bg >> 11), dg = (int)(ch[1] + 0.5f) - (int)(bg >> 5 & 63u),
                    db = (int)(ch[2] + 0.5f) - (int)(bg & 31u);
                int d = (dr < 0 ? -dr : dr) * 2 + (dg < 0 ? -dg : dg) + (db < 0 ? -db : db) * 2;
                if (d > 6)
                    cv_px[(uint32_t)(Y + cv_oy) * cv_w + (uint32_t)X] =
                        swap16((uint16_t)((uint32_t)(ch[0] + 0.5f) << 11 | (uint32_t)(ch[1] + 0.5f) << 5 | (uint32_t)(ch[2] + 0.5f)));
            }
        }
}
static void draw_gfx(void)                           /* Global FX (2026-11-16, the knobs' colours): FX 1 left (KNOB 1 its
                                                      * kind, 2 how much), FX 2 right (3, 4); they sound while the tape
                                                      * plays: only then they move; how much: ten dots */
{
    char tx[16];
    int on = seq.playing != 0;
    uint32_t fr, h;
    float t = kc_time(&fr);
    static float gmorph = -1.0f;                     /* (off: the last one shown under the stroke, as Tuning's switch; no
                                                      * "no entry" sign, the user 2026-12-14) */
    const float mo = morph_step(&gmorph, gfx_type(0) != 0);
    uint8_t last;
    if (gfx_type(0))
        gfx_last = (uint8_t)gfx_type(0);
    last = gfx_last;
    h = hash_u(hash_u(2166136261u, 0x6FAu), (uint32_t)gfx_type(0) | (uint32_t)gfx_amt(0) << 4 | (uint32_t)gfx_type(1) << 12 |
                                          (uint32_t)gfx_amt(1) << 16 | (uint32_t)on << 24 | (uint32_t)(mo * 64.0f) << 25);
    h = hash_u(h, last);
    h = hash_u(h, (on ? fr : 0u) | (uint32_t)MAIN_H << 24);
    if (!big_begin(h))
        return;
    big_split = 100;                                 /* (the pictures in the upper half, room under it for their zoom) */
    for (int pass = 0; pass < 2; pass++) {
        big_pass_begin(pass);
        for (int i = 0; i < 1; i++) {                /* (one, in the middle, its words a face larger: 2026-12-02) */
            const int off = !gfx_type(i);
            int32_t cx = 120, ty = off ? last : gfx_type(i), a = gfx_amt(i), n = (a + 5) / 10;
            uint16_t c = KNOB_C[1], ca = KNOB_C[2];   /* (KNOB 2 the noise, KNOB 3 how much; KNOB 1 the switch,
                                                      * 2026-12-14) */
            for (int side = 0; side < 2; side++) {   /* (its neighbours, faint, still, without words: as Character's,
                                                  * 2026-12-02) */
                int q = ty + (side ? 1 : -1);
                if (q == GX_RAIN)                /* (rain gone, 2026-12-04) */
                    q += side ? 1 : -1;
                if (q > 0 && q < NGX)            /* (smaller than the middle one, 2026-12-02; off no neighbour: the
                                                  * switch says it, 2026-12-14) */
                    gfx_pic(q, side ? 204.0f : 36.0f, 54.0f, 0.8f, c565_mix(K_BG, c, 90), 0.0f);
            }
            gfx_pic(ty, (float)cx, 54.0f, 1.4f, c, on && !off ? t : 0.0f);   /* (half as large again, 2026-11-19) */
            if (ty)
            {                                    /* (Master EQ's face, 2026-11-26; a long name in two lines at
                                                  * its space, the face kept) */
                const char *nm = GFX_NAME[ty], *sp = nm;
                while (*sp && *sp != ' ')
                    sp++;
                if (text_w(&FONT_31, nm) <= 220 || !*sp)
                    text_c(cx, 86, &FONT_31, nm, c);
                else {
                    char l1[16];
                    int n = (int)(sp - nm) < 15 ? (int)(sp - nm) : 15;
                    for (int q = 0; q < n; q++)
                        l1[q] = nm[q];
                    l1[n] = 0;
                    text_c(cx, 72, &FONT_31, l1, c);
                    text_c(cx, 100, &FONT_31, sp + 1, c);
                }
            }
            for (int d = 0; d < 10; d++)             /* how much: ten dots */
                cv_dotf((float)(cx - 45 + d * 10), 128.0f, d < n && ty ? 4.0f : 2.8f,
                        d < n && ty ? ca : c565_mix(K_BG, ca, 70));
            s_cat(num_i(a, tx), "%");
            text_c(cx, 138, &FONT_31, tx, ca);
        }
        knob1_switch(mo, KNOB_C[0]);                 /* (KNOB 1: on, framed; off, struck through, as Tuning) */
        big_pass_end();
    }
    big_split = 0;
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
        cv_text(8, 6 + i * 28, &FONT_12, ROW[i][0], K_DIM);
        cv_text(8, 18 + i * 28, &FONT_12, ROW[i][1], i == 3 ? K_REC : K_TEXT);
    }
    cv_blit(0, MAIN_Y);
}
static void draw_page(void)
{
    int trk = sel_trk();
    if (lst.open) {
        draw_list();
        return;
    }
    const theme_t *keep_th = theme;                  /* (teyp: the main band drawn in the paper palette) */
    uint16_t keep_now = k_now, keep_tint = k_tint, keep_mid = k_mid;
    if (SKEUO) {
        theme = &PAPER_TH;
        k_now = trk_ink(trk);
        k_tint = trk_tint(trk);
        k_mid = ink_mix(k_now, theme->mid);
    }
    if (ask_gauge_on() && ui.page != P_SAVE)         /* (the sample's erase: the gauge alone, Projects' card) */
        draw_songs();
    else switch (ui.page) {
    case P_ARRANGE: draw_tape(); break;
    case P_CHARACTER: draw_character(); break;
    case P_SENDS: draw_sends(); break;
    case P_FX1: draw_fxtrack(AUX_FX1); break;
    case P_FX2: draw_fxtrack(AUX_FX2); break;
    case P_SAVE: draw_songs(); break;
    case P_QUANT: draw_quant(); break;             /* (Quant, 2026-12-13) */
    case P_CLICK: draw_metronome(); break;         /* (Metronome, 2026-12-13) */
    case P_METRO: draw_tempo(); break;             /* (Tempo: the BPM and the metronome) */
    case P_FLOW: draw_flow(); break;
    case P_GFX: draw_gfx(); break;
    case P_CHORDS: draw_chords(); break;
    case P_SCALE: draw_scale(); break;
    case P_STEP: draw_step(); break;
    case P_CHAIN: draw_chain(); break;
    case P_TEMPO: draw_bend(); break;              /* (Pitch Bend) */
    case P_SOUND:
    case P_ENGINE: case P_PLAY: case P_PLAY2: case P_SUB: case P_ENV: case P_ENV2: case P_KITF: case P_FILTER: case P_LFO:
    case P_LFO2: case P_PLAYERS: case P_PLAYERS2: case P_PLAYERS3: case P_REFINE: case P_SREC:
        if (is_aux(trk))
            draw_fxtrack(trk);
        else if (ui.page == P_SREC && sampler_on())
            draw_sampler();
        else if (ui.page == P_SOUND)
            draw_inst();                             /* (the rework's, 2026-11-27) */
        else if (ui.page == P_REFINE)
            draw_refine();
        else if (ui.page == P_SREC)
            draw_engine();
        else if (is_drum(trk) && ui.page == P_PLAY)
            draw_kit_adjust_card(trk);               /* (2026-12-02) */
        else if (ukit_card(ui.page))
            draw_ukit_card(trk);                     /* (a sample kit's Kit, Sample Parameters: cards, 2026-12-18) */
        else if (ui.page == P_ENGINE || ui.page == P_SOUND || (is_drum(trk) && (ui.page == P_PLAY || ui.page == P_SUB)) ||
                 (ui.page == P_SUB && ukit_of(trk) >= 0))   /* (a user kit's Kit page: its keys) */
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
            draw_kit_env_card(trk);   /* (the card, 2026-11-21) */
        else if (ui.page == P_ENV && ukit_of(trk) >= 0)
            draw_ukit_env_card(trk);  /* (a sample kit's, its keys', 2026-11-27) */
        else if (ui.page == P_ENV || ui.page == P_ENV2)
            draw_env(ui.page == P_ENV2);
        else if (ui.page == P_FILTER || ui.page == P_KITF)
            draw_filter();
        else if (ui.page == P_LFO || ui.page == P_LFO2)
            draw_lfo();
        else
            !is_aux(trk) && !is_drum(trk) ? draw_arp_card() : draw_players();
        break;
    case P_MIX: draw_mix(); break;
    case P_MASTER: draw_eq(); break;
    case P_MASTER3: draw_master(); break;
    case P_GLFO: draw_glfo(); break;
    case P_TUNE: draw_tune(); break;
    case P_SETUP: draw_setup(); break;
    case P_DEBUG: draw_debug(); break;
    case P_MIDIDBG: case P_MIDIDIAG: draw_mididbg(); break;
    default: draw_status(); break;
    }
    theme = keep_th;
    k_now = keep_now;
    k_tint = keep_tint;
    k_mid = keep_mid;
}
