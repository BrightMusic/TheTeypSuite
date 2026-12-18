/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Small-canvas renderer (no full framebuffer). Draw text/lines into
 * an off-screen strip, then blit it in one DMA transfer. Pixels are stored
 * byte-swapped (the panel takes RGB565 big-endian). */
typedef struct {               /* proportional, see tools/gen_font.py */
    uint8_t h;
    uint8_t pad;               /* bitmap starts this many pixels left of the pen */
    uint8_t first, last;
    const uint8_t *adv;        /* advance per glyph */
    const uint8_t *bw;         /* bitmap width per glyph (starts FONT_PAD left of the pen) */
    const uint16_t *off;       /* byte offset of each glyph */
    const uint8_t *data;
} felucca_font_t;
#include "felucca_font.h"

#ifndef APP_CANVAS_PX
#define APP_CANVAS_PX (240u * 144u)   /* X0X: the main area, both bands, is 240 x 144 */
#endif
#define CV_MAX APP_CANVAS_PX      /* (app.h may give less: a WiFi build needs the pool; cv_begin keeps to it) */
static uint16_t cv_px[CV_MAX] __attribute__((section(".pool")));
static uint32_t cv_w, cv_h;
static int32_t cv_oy;            /* y offset for graph drawing */
static int32_t cv_y0, cv_y1;     /* X0X: the rows drawing may touch (cv_band) */

#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define C_BLACK 0x0000u
#define C_WHITE 0xFFFFu              /* accent only: what is being touched / where we are */
/* The screen's five steps, darkest to brightest, plus white; picked as THEME in GLOBAL. */
typedef struct {
    const char *name;
    uint16_t c[5];
} palette_t;
/* X0X: the first three steps are neutral greys in every theme (structure: rules, empty cells,
 * labels); only the two brightest carry the theme's hue (values, highlights). Colour on the
 * screen then means something: a part, a value, an alarm. */
#define NEUTRALS RGB(34, 34, 40), RGB(74, 74, 82), RGB(150, 150, 158)
static const palette_t PALETTES[] = {
    {"GREEN", {NEUTRALS, RGB(80, 220, 120), RGB(150, 255, 175)}},
    {"AMBER", {NEUTRALS, RGB(232, 136, 30), RGB(255, 184, 70)}},
    {"CYAN", {NEUTRALS, RGB(60, 180, 235), RGB(150, 225, 255)}},
    {"RED", {NEUTRALS, RGB(232, 76, 60), RGB(255, 132, 112)}},
    {"MONO", {NEUTRALS, RGB(196, 196, 202), RGB(236, 236, 240)}},
};
#define NPALETTES (sizeof(PALETTES) / sizeof(PALETTES[0]))
static uint16_t pal[5];
#define C_LINE pal[0]                /* 1 rules, separators */
#define C_DIM pal[1]                 /* 2 inactive, empty steps, units */
#define C_GRAY pal[2]                /* 3 labels */
#define C_AMB pal[3]                 /* 4 secondary text */
#define C_HI pal[4]                  /* 5 values, curves */

static void palette_set(uint32_t i)
{
    uint32_t k;
    for (k = 0; k < 5u; k++)
        pal[k] = PALETTES[i % NPALETTES].c[k];
}

static inline uint16_t swap16(uint32_t c) { return (uint16_t)(((c >> 8) & 0xFFu) | ((c & 0xFFu) << 8)); }

static uint16_t cv_grain_bg, cv_grain_c[4];   /* a background colour with a grain (0: none), its tones (swapped) */
static uint16_t cv_tone(uint16_t c, int num)     /* c (RGB565) scaled by num/16 */
{
    uint32_t r = (c >> 11) * (uint32_t)num / 16u, g = (c >> 5 & 63u) * (uint32_t)num / 16u, b = (c & 31u) * (uint32_t)num / 16u;
    return (uint16_t)((r > 31u ? 31u : r) << 11 | (g > 63u ? 63u : g) << 5 | (b > 31u ? 31u : b));
}
static void cv_grain(uint16_t bg)                /* the grain on canvases begun in bg (0: off) */
{
    static const uint8_t S[4] = {13, 15, 16, 18};
    cv_grain_bg = bg;
    for (int i = 0; i < 4; i++)
        cv_grain_c[i] = swap16(cv_tone(bg, S[i]));
}
/* the paper's wood: a few light colours (the beige cards, the tapes' paper) get a faint grain as the canvas goes out,
 * fainter than the walnut's (2026-11-16); set after cv_begin, which clears them */
#define CV_WOOD_N 6
static uint16_t cv_wood_c[CV_WOOD_N], cv_wood_t[CV_WOOD_N][4];
static int cv_wood_n;
static uint16_t cv_tone256(uint16_t c, uint32_t num)   /* c (RGB565) scaled by num/256 */
{
    uint32_t r = (c >> 11) * num / 256u, g = (c >> 5 & 63u) * num / 256u, b = (c & 31u) * num / 256u;
    return (uint16_t)((r > 31u ? 31u : r) << 11 | (g > 63u ? 63u : g) << 5 | (b > 31u ? 31u : b));
}
static void cv_wood(uint16_t c)
{
    static const uint16_t S[4] = {245, 250, 256, 260};
    for (int i = 0; i < cv_wood_n; i++)
        if (cv_wood_c[i] == swap16(c))
            return;
    if (cv_wood_n >= CV_WOOD_N)
        return;
    cv_wood_c[cv_wood_n] = swap16(c);
    for (int i = 0; i < 4; i++)
        cv_wood_t[cv_wood_n][i] = swap16(cv_tone256(c, S[i]));
    cv_wood_n++;
}
static void cv_wood_apply(uint32_t y0, uint32_t r0)   /* (rows r0..: the screen's y0 + r, the streaks fixed on it) */
{
    static const uint8_t T[8] = {2, 2, 1, 2, 3, 2, 0, 2};
    for (uint32_t r = r0; r < cv_h; r++) {
        uint32_t y = y0 + r, h = (y * 2654435761u) >> 29;
        uint16_t *p = cv_px + r * cv_w;
        for (uint32_t x = 0; x < cv_w; x++) {
            uint32_t k = T[(h + ((x >> 4) * 5u + y) / 9u) & 7u];
            if (k == 2u)
                continue;
            for (int i = 0; i < cv_wood_n; i++)
                if (p[x] == cv_wood_c[i]) {
                    p[x] = cv_wood_t[i][k];
                    break;
                }
        }
    }
    cv_wood_n = 0;                    /* (once: a canvas sent again is not grained twice) */
}
static void cv_begin(uint32_t w, uint32_t h, uint16_t bg)
{
    uint32_t i, n;
    cv_wood_n = 0;
    if (w * h > CV_MAX)
        h = CV_MAX / w;
    lcd_sync();                     /* the last blit may still read cv_px */
    cv_w = w;
    cv_h = h;
    cv_oy = cv_y0 = 0;
    cv_y1 = (int32_t)h;
    n = w * h;
    for (i = 0; i < n; i++)
        cv_px[i] = swap16(bg);
    if (cv_grain_bg && bg == cv_grain_bg) {   /* the app's grain: four tones of the background, in streaks */
        static const uint8_t T[8] = {2, 2, 1, 2, 3, 2, 0, 2};
        for (uint32_t y = 0; y < h; y++) {
            uint32_t r = (y * 2654435761u) >> 29;
            for (uint32_t x = 0; x < w; x++) {
                uint32_t k = T[(r + ((x >> 4) * 5u + y) / 9u) & 7u];
                if (k != 2u)
                    cv_px[y * w + x] = cv_grain_c[k];
            }
        }
    }
}

/* X0X: draw the next things as if the canvas were rows y0 .. y0+h-1 alone (one band of a
 * canvas that holds several, sent in one transfer so the bands change on screen together) */
static void cv_band(int32_t y0, int32_t h)
{
    cv_oy = cv_y0 = y0;
    cv_y1 = y0 + h;
}

static void cv_blit(uint32_t x, uint32_t y)
{
    if (cv_wood_n)
        cv_wood_apply(y, 0);
    lcd_blit(x, y, cv_w, cv_h, cv_px);
}

/* canvas rows r0 .. cv_h-1 only, to screen row y + r0 */
static void cv_blit_from(uint32_t x, uint32_t y, uint32_t r0)
{
    if (cv_wood_n)
        cv_wood_apply(y, 0);
    if (r0 < cv_h)
        lcd_blit(x, y + r0, cv_w, cv_h - r0, cv_px + r0 * cv_w);
}

static inline void cv_pset(int32_t x, int32_t y, uint16_t c)
{
    y += cv_oy;
    if ((uint32_t)x < cv_w && y >= cv_y0 && y < cv_y1)
        cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16(c);
}

static void cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t x1 = x + w, y1 = y + h + cv_oy, i;
    uint16_t sc = swap16(c);
    y += cv_oy;                             /* clipped once, then filled row by row */
    if (x < 0)
        x = 0;
    if (y < cv_y0)
        y = cv_y0;
    if (x1 > (int32_t)cv_w)
        x1 = (int32_t)cv_w;
    if (y1 > cv_y1)
        y1 = cv_y1;
    for (; y < y1; y++)
        for (i = x; i < x1; i++)
            cv_px[(uint32_t)y * cv_w + (uint32_t)i] = sc;
}

static void cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy, guard = 2000;
    while (guard--) {                       /* bounded: a line is never longer than 480 px */
        int32_t e2 = 2 * err;               /* both tests use the same error value */
        cv_pset(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* glyph index of a character: lower case folds to upper case when the font
 * has none, anything missing (and C1 controls) draws as '?' */
static uint32_t glyph(const felucca_font_t *f, uint32_t ch)
{
    if (ch >= 'a' && ch <= 'z' && f->last < 'a')
        ch -= 32u;
    if (ch < f->first || ch > f->last || (ch >= 127u && ch < 160u))
        ch = '?';
    return ch - f->first;
}

#ifdef FONT_PACK
/* the next alpha of a packed glyph (tools/gen_font.py FM1_FONT_PACK): t its code (the counts of each length, then the
 * alphas in code order), d the glyph's bits, *bit the next one's index */
static uint32_t font_alpha(const uint8_t *t, const uint8_t *d, uint32_t *bit)
{
    uint32_t len, code = 0, first = 0, at = 0;
    for (len = 0; len < FONT_HUF_LEN; len++) {
        uint32_t n = t[len];
        code |= (uint32_t)(d[*bit >> 3] >> (7u - (*bit & 7u))) & 1u;
        ++*bit;
        if (code - first < n)
            return t[FONT_HUF_LEN + at + code - first];
        at += n;
        first = (first + n) << 1;
        code <<= 1;
    }
    return 0;                                        /* (no code that long: not from gen_font.py) */
}

#if defined(APP_FONT_CACHE) && APP_FONT_CACHE
/* APP_FONT_CACHE bytes (app.h): the packed glyphs drawn lately kept decoded, an alpha a byte, so a glyph drawn again
 * (every frame's labels and digits) costs a read, not its Huffman decode again (about 3.5x fewer instructions a
 * glyph). Slots by the glyph's data address (2^APP_FONT_CACHE_BITS, a glyph each: one taking another's slot decodes
 * again); the bytes taken in turn, all forgotten when the next glyph does not fit. The same alphas, the same pixels */
#define FONT_CACHED 1
#ifndef APP_FONT_CACHE_BITS
#define APP_FONT_CACHE_BITS 7                        /* 2^7 slots (app.h may give more) */
#endif
#define FONT_CACHE_SLOTS (1u << APP_FONT_CACHE_BITS)
_Static_assert(APP_FONT_CACHE >= FONT_BOX_MAX, "APP_FONT_CACHE: at least the largest glyph's box (FONT_BOX_MAX)");
static const uint8_t *fc_gd[FONT_CACHE_SLOTS];      /* a slot's glyph: its coded rows (0: none) */
static uint16_t fc_at[FONT_CACHE_SLOTS];             /* its alphas in fc_px */
static uint8_t fc_px[APP_FONT_CACHE];
static uint32_t fc_used;

/* the n alphas of the glyph whose coded rows are gd (face f), decoded */
static const uint8_t *font_cached(const felucca_font_t *f, const uint8_t *gd, uint32_t n)
{
    uint32_t s = ((uint32_t)(uintptr_t)gd * 2654435761u) >> (32 - APP_FONT_CACHE_BITS), i, bit = 0, prev = 0;
    uint8_t *p;
    _Static_assert(APP_FONT_CACHE <= 65535u, "font_cached: 16 bits an offset");
    if (fc_gd[s] == gd)
        return fc_px + fc_at[s];
    if (fc_used + n > APP_FONT_CACHE) {              /* full: all forgotten */
        for (i = 0; i < FONT_CACHE_SLOTS; i++)
            fc_gd[i] = 0;
        fc_used = 0;
    }
    p = fc_px + fc_used;
    for (i = 0; i < n; i++)
        p[i] = (uint8_t)(prev = font_alpha(f->data + FONT_HUF_SZ * (prev == 0u ? 0u : prev == 15u ? 1u : 2u), gd, &bit));
    fc_gd[s] = gd;
    fc_at[s] = (uint16_t)fc_used;
    fc_used += n;
    return p;
}
#endif
#endif

/* text in colour c, each pixel's coverage blended over what is already on the canvas (an
 * anti-aliased face on a coloured box gets no dark fringe); returns the end x */
static int32_t cv_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s), gx, gy, w, bpr;
        const uint8_t *gd;
        w = f->bw[gi];
        bpr = (w + 1u) / 2u;
        gd = f->data + f->off[gi];
#ifdef FONT_TRIM                     /* (tools/gen_font.py FM1_FONT_TRIM: the glyph's lit box, after its left, top, rows) */
        int32_t bx = x - f->pad + gd[0], by = y + gd[1] + cv_oy;
        uint32_t rows = gd[2];
        gd += 3;
#ifdef FONT_CACHED                   /* (APP_FONT_CACHE: the alphas decoded once, then read; the box clipped once) */
        {
            int32_t x0 = bx < 0 ? -bx : 0, x1 = bx + (int32_t)w > (int32_t)cv_w ? (int32_t)cv_w - bx : (int32_t)w;
            int32_t y0 = by < cv_y0 ? cv_y0 - by : 0, y1 = by + (int32_t)rows > cv_y1 ? cv_y1 - by : (int32_t)rows, i, j;
            const uint8_t *ca = x0 < x1 && y0 < y1 ? font_cached(f, gd, w * rows) : 0;   /* (nothing shown: not decoded) */
            (void)bpr;
            for (j = y0; ca && j < y1; j++) {
                const uint8_t *ar = ca + (uint32_t)j * w;
                uint16_t *row = &cv_px[(uint32_t)(by + j) * cv_w];
                for (i = x0; i < x1; i++) {
                    uint32_t a = ar[i];
                    uint16_t *p = &row[(uint32_t)(bx + i)];
                    if (!a)
                        continue;
                    if (a == 15u) {
                        *p = swap16(c);
                    } else {
                        uint32_t bg = swap16(*p);
                        uint32_t br = bg >> 11, bgg = (bg >> 5) & 63u, bb = bg & 31u;
                        uint32_t nr = (r * a + br * (15u - a)) / 15u, ng = (g * a + bgg * (15u - a)) / 15u,
                                 nb = (b * a + bb * (15u - a)) / 15u;
                        *p = swap16((nr << 11) | (ng << 5) | nb);
                    }
                }
            }
            x += f->adv[gi];
            continue;
        }
#endif
#ifdef FONT_PACK                     /* (FM1_FONT_PACK: the alphas in turn, each by the code for the one before) */
        uint32_t bit = 0, prev = 0;
        (void)bpr;
#endif
        for (gy = 0; gy < rows; gy++)
            for (gx = 0; gx < w; gx++) {
#ifdef FONT_PACK
                uint32_t a = font_alpha(f->data + FONT_HUF_SZ * (prev == 0u ? 0u : prev == 15u ? 1u : 2u), gd, &bit);
                prev = a;
#else
                uint32_t a = gd[gy * bpr + gx / 2u];
#endif
                int32_t px = bx + (int32_t)gx, py = by + (int32_t)gy;
#else
        for (gy = 0; gy < f->h; gy++)
            for (gx = 0; gx < w; gx++) {
                uint32_t a = gd[gy * bpr + gx / 2u];
                int32_t px = x - f->pad + (int32_t)gx, py = y + (int32_t)gy + cv_oy;
#endif
#ifndef FONT_PACK
                a = (gx & 1u) ? (a & 15u) : (a >> 4);
#endif
                if (!a || (uint32_t)px >= cv_w || py < cv_y0 || py >= cv_y1)
                    continue;
                if (a == 15u) {
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16(c);
                } else {
                    uint32_t bg = swap16(cv_px[(uint32_t)py * cv_w + (uint32_t)px]);
                    uint32_t br = bg >> 11, bgg = (bg >> 5) & 63u, bb = bg & 31u;
                    uint32_t nr = (r * a + br * (15u - a)) / 15u, ng = (g * a + bgg * (15u - a)) / 15u,
                             nb = (b * a + bb * (15u - a)) / 15u;
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16((nr << 11) | (ng << 5) | nb);
                }
            }
        x += f->adv[gi];
    }
    return x;
}

static int32_t text_w(const felucca_font_t *f, const char *s)
{
    int32_t w = 0;
    for (; *s; s++)
        w += f->adv[glyph(f, (uint8_t)*s)];
    return w;
}

/* one-shot: text in a box, cleared to black, blitted */
static void draw_text_box(uint32_t x, uint32_t y, uint32_t w, const felucca_font_t *f, const char *s,
                          uint16_t c, int align)
{
    int32_t tw = text_w(f, s), tx = 0;
    cv_begin(w, f->h, C_BLACK);
    if (align == 1)
        tx = ((int32_t)w - tw) / 2;
    else if (align == 2)
        tx = (int32_t)w - tw;
    cv_text(tx, 0, f, s, c);
    cv_blit(x, y);
    lcd_sync();                     /* one-shots (boot, crash, UBOOT, update) finish here */
}
