/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal. Its text drawing (loom_glyph, loom_text_w, loom_text_box, loom_text's blending)
 * is fm1-base's device/gfx.c, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments, under MPL-2.0
 * as there (felucca-bsp#4) */
/* The Teyp Suite's drawing over fm1-base's canvas (base/device/gfx.c: cv_px, cv_begin, cv_rect, cv_blit, the palette):
 * its own fonts in a compact format (each glyph its ink box only, the big faces run-length coded: tools/gen_font.py,
 * a third of fm1-base's), anti-aliased lines and dots, and on the host the layout audit (GFX_AUDIT). Included first by
 * app.c; from its end on, the app's FONT_*, cv_text, text_w, draw_text_box, cv_begin and cv_line are these (the
 * platform's own screens, compiled before the app, keep fm1-base's). */
typedef struct {               /* proportional, see tools/gen_font.py */
    uint8_t h;
    uint8_t pad;               /* bitmap starts this many pixels left of the pen */
    uint8_t first, last;
    uint8_t rle;               /* 1: the nibbles code runs of 0 and 15; 2: Huffman-coded alphas (gen_font.py) */
    const uint8_t *adv;        /* advance per glyph */
    const uint8_t (*box)[4];   /* ink box per glyph: x (from FONT_PAD left of the pen), y, w, h */
    const uint16_t *off;       /* byte offset of each glyph's nibbles */
    const uint8_t *data;
} loom_font_t;
#include "thetapesuite_font.h"

#if defined PLAT_HOST && !defined PLAT_WEB
#define GFX_AUDIT 1                                  /* the layout audit: LAYOUT lines on stdout (host.c counts them) */
#endif
static uint8_t ga_pic;                               /* (letters drawn as a picture, the scene tool's: no labels, not
                                                      * audited, 2026-12-18) */
static uint8_t ga_seam;                              /* (a big card drawn in halves: a text cut at the seam is
                                                      * whole on the glass, pages.c big_pass_begin) */
#ifdef GFX_AUDIT
/* host only: the layout audit. Within one canvas, a label's ink must stay inside the canvas (and its band),
 * must not touch another label's ink, and must not cross the edge of a rounded box (wholly in or wholly out).
 * Findings print once each as "LAYOUT ..." with where the app is (gfx_audit_where, the host's). */
static const char *gfx_audit_where(void);
typedef struct { int32_t x0, y0, x1, y1; char s[24]; } ga_box_t;
static ga_box_t ga_txt[96], ga_rnd[160];
static uint32_t ga_ntxt, ga_nrnd, ga_seen[512], ga_nseen, ga_findings;
static int32_t ga_margin;                            /* LOOM_MARGIN=N (host.c): labels N px apart, and from boxes' edges */
static void ga_reset(void) { ga_ntxt = ga_nrnd = 0; }
static void ga_report(const char *what, const char *a, const char *b, int32_t x, int32_t y)
{
    uint32_t h = 2166136261u;
    const char *w = gfx_audit_where(), *q;
    for (q = what; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (q = a; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (q = b; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (q = w; *q; q++) h = (h ^ (uint8_t)*q) * 16777619u;
    for (uint32_t i = 0; i < ga_nseen; i++)
        if (ga_seen[i] == h)
            return;
    if (ga_nseen < 512)
        ga_seen[ga_nseen++] = h;
    ga_findings++;
    printf("LAYOUT %s: \"%s\"%s%s%s at %d,%d (%s)\n", what, a, *b ? " / \"" : "", b, *b ? "\"" : "", (int)x, (int)y, w);
}
static void ga_text(const char *s, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int clipped)
{
    ga_box_t *t;
    uint32_t i;
    if (x1 < x0 || ga_pic)
        return;                                      /* no ink (spaces); a picture's letters */
    if (clipped && !ga_seam)
        ga_report("CLIPPED", s, "", x0, y0);
    else if (cv_w == 240u && (x0 < 2 || x1 > 237))   /* a full-width band: ink right at the glass's edge */
        ga_report("AT THE SCREEN EDGE", s, "", x0, y0);
    for (i = 0; i < ga_ntxt; i++) {
        ga_box_t *o = &ga_txt[i];
        if (x0 <= o->x1 && o->x0 <= x1 && y0 <= o->y1 && o->y0 <= y1)
            ga_report("OVERLAP", s, o->s, x0, y0);
        else if (ga_margin && x0 <= o->x1 + ga_margin && o->x0 <= x1 + ga_margin && y0 <= o->y1 + ga_margin &&
                 o->y0 <= y1 + ga_margin)
            ga_report("TOO CLOSE", s, o->s, x0, y0);   /* (LOOM_MARGIN=N: closer than N px to another label) */
    }
    for (i = 0; i < ga_nrnd; i++) {
        ga_box_t *r = &ga_rnd[i];
        int inside = x0 >= r->x0 && x1 <= r->x1 && y0 >= r->y0 && y1 <= r->y1;
        int apart = x1 < r->x0 || x0 > r->x1 || y1 < r->y0 || y0 > r->y1;
        if (!inside && !apart)
            ga_report("CROSSES A BOX EDGE", s, "", x0, y0);
        else if (inside && (x0 < r->x0 + 1 || x1 > r->x1 - 1 || y0 < r->y0 + 1 || y1 > r->y1 - 1)
                 && (r->x1 - r->x0 > 16 || r->y1 - r->y0 > 16))   /* (a tiny chip may hug its label) */
        {
            char bx[40];
            snprintf(bx, sizeof bx, "ink %d..%d,%d..%d box %d..%d,%d..%d", (int)x0, (int)x1, (int)y0, (int)y1, (int)r->x0,
                     (int)r->x1, (int)r->y0, (int)r->y1);
            ga_report("TOUCHES A BOX EDGE", s, bx, x0, y0);
        }
    }
    if (ga_ntxt < 96) {
        t = &ga_txt[ga_ntxt++];
        t->x0 = x0, t->y0 = y0, t->x1 = x1, t->y1 = y1;
        for (i = 0; i < sizeof t->s - 1u && s[i]; i++)
            t->s[i] = s[i];
        t->s[i] = 0;
    }
}
static void gfx_audit_box(int32_t x, int32_t y, int32_t w, int32_t h)
{
    if (y + h <= cv_y0 || y >= cv_y1)                /* (a big card's other half: not drawn in this pass, 2026-11-27: its
                                                      * box was kept with the wrong place) */
        return;
    if (ga_nrnd < 160 && w > 0 && h > 0) {
        ga_box_t *r = &ga_rnd[ga_nrnd++];
        r->x0 = x, r->y0 = y + cv_oy, r->x1 = x + w - 1, r->y1 = y + cv_oy + h - 1, r->s[0] = 0;
        for (uint32_t i = 0; i < ga_ntxt; i++) {     /* a box drawn after a label: over it, or (LOOM_MARGIN) close */
            const ga_box_t *t = &ga_txt[i];
            int inside = t->x0 >= r->x0 && t->x1 <= r->x1 && t->y0 >= r->y0 && t->y1 <= r->y1;
            int apart = t->x1 < r->x0 || t->x0 > r->x1 || t->y1 < r->y0 || t->y0 > r->y1;
            int near = t->x1 + ga_margin < r->x0 || t->x0 - ga_margin > r->x1 || t->y1 + ga_margin < r->y0 ||
                       t->y0 - ga_margin > r->y1;
            if (!inside && !apart)
                ga_report("BOX OVER A LABEL", t->s, "", t->x0, t->y0);
            else if (apart && !near && ga_margin && (r->x1 - r->x0 > 3 && r->y1 - r->y0 > 3))
                ga_report("TOO CLOSE TO A BOX", t->s, "", t->x0, t->y0);
        }
    }
}
#endif

static uint8_t loom_inked[CV_MAX / 8u + 1u];        /* the canvas' pixels a knob's colour touched: no shadow falls on
                                                      * them (a line's segments, a picture's strokes: one shadow, even) */
static void loom_begin(uint32_t w, uint32_t h, uint16_t bg)   /* fm1-base's cv_begin, and a new canvas to audit */
{
    cv_begin(w, h, bg);
    for (uint32_t i = 0; i < sizeof loom_inked; i++)
        loom_inked[i] = 0;
#ifdef GFX_AUDIT
    ga_reset();
#endif
}

/* the knobs' colours' look (2026-11-18): all drawn in them (text, pictures) casts a soft shadow a pixel down right, as
 * if lying on the paper (pages.c sets loom_ink to the knobs' colours) */
static uint16_t loom_ink[4];
static int loom_no_shadow;                           /* (a picture of many strokes casting its shadow whole, first:
                                                      * its strokes' own off) */
static int loom_ink_k(uint16_t c)
{
    for (int k = 0; k < 4; k++)
        if (c == loom_ink[k] && loom_ink[k])
            return k;
    return -1;
}
static int loom_inky(uint16_t c)                     /* a knob's colour, or a blend of two of them (a line going from one
                                                      * knob's colour to the next: its shadow goes on through) */
{
    static uint16_t last = 1u;
    static int was;
    if (c == last)
        return was;
    last = c, was = loom_ink_k(c) >= 0;
    for (int p = 0; p < 4 && !was; p++)
        for (int q = p + 1; q < 4 && !was; q++) {
            float ar = (float)(loom_ink[p] >> 11), ag = (float)(loom_ink[p] >> 5 & 63u) * 0.5f, ab = (float)(loom_ink[p] & 31u);
            float vr = (float)(loom_ink[q] >> 11) - ar, vg = (float)(loom_ink[q] >> 5 & 63u) * 0.5f - ag, vb = (float)(loom_ink[q] & 31u) - ab;
            float cr = (float)(c >> 11) - ar, cg = (float)(c >> 5 & 63u) * 0.5f - ag, cb = (float)(c & 31u) - ab;
            float vv = vr * vr + vg * vg + vb * vb, t = vv > 0.0f ? (cr * vr + cg * vg + cb * vb) / vv : 0.0f, er, eg, eb;
            if (!loom_ink[p] || !loom_ink[q] || t < 0.0f || t > 1.0f)
                continue;
            er = cr - t * vr, eg = cg - t * vg, eb = cb - t * vb;
            was = er * er + eg * eg + eb * eb < 1.5f;
        }
    return was;
}
static int loom_near(uint32_t p, uint16_t c)         /* a pixel (RGB565) near the colour c */
{
    int dr = (int)(p >> 11) - (int)(c >> 11), dg = (int)(p >> 5 & 63u) - (int)(c >> 5 & 63u), db = (int)(p & 31u) - (int)(c & 31u);
    return 2 * (dr < 0 ? -dr : dr) + (dg < 0 ? -dg : dg) + 2 * (db < 0 ? -db : db) <= 10;
}
static void loom_mix(int32_t x, int32_t y, uint16_t c, uint32_t a)   /* (y the canvas' row) */
{
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    uint16_t *px = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    uint32_t bg = swap16(*px);
    uint32_t r = ((c >> 11) * a + (bg >> 11) * (256u - a)) >> 8, g = ((c >> 5 & 63u) * a + (bg >> 5 & 63u) * (256u - a)) >> 8,
             b = ((c & 31u) * a + (bg & 31u) * (256u - a)) >> 8;
    *px = swap16((uint16_t)(r << 11 | g << 5 | b));
}
static void loom_fx(int32_t x, int32_t y, uint16_t c, uint32_t a)   /* a pixel in c at a/256 about to be drawn at (x, y,
                                                      * the canvas' row): its shadow (not over the colour itself) */
{
    uint32_t i, j;
    if ((uint32_t)x >= cv_w || y < -1 || !loom_inky(c))
        return;
    i = (uint32_t)(y < 0 ? 0 : y) * cv_w + (uint32_t)x;
    if (i < CV_MAX && a >= 150u && y >= cv_y0)       /* (only well covered: a faint edge pixel still takes a shadow) */
        loom_inked[i >> 3] |= (uint8_t)(1u << (i & 7u));
    if (loom_no_shadow)
        return;
    j = (uint32_t)(y + 1) * cv_w + (uint32_t)x + 1u;   /* (its shadow's pixel, down right) */
    if (j < CV_MAX && (loom_inked[j >> 3] >> (j & 7u) & 1u))
        return;
    if ((uint32_t)(x + 1) < cv_w && y + 1 >= cv_y0 && y + 1 < cv_y1 &&
        !loom_near(swap16(cv_px[(uint32_t)(y + 1) * cv_w + (uint32_t)(x + 1)]), c))
        loom_mix(x + 1, y + 1, 0x3164u /* RGB(48, 44, 32) */, a * 90u >> 8);
}
/* colour c over the pixel at a/256 (anti-aliased drawing) */
static void cv_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint32_t bg, r, g, b;
    y += cv_oy;
    if (a && (uint32_t)x < cv_w && y == cv_y0 - 1)   /* (just over the band: its shadow falls in it, over the seam) */
        loom_fx(x, y, c, a >= 256u ? 256u : a);
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    loom_fx(x, y, c, a >= 256u ? 256u : a);
    if (a >= 256u) {
        cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16(c);
        return;
    }
    bg = swap16(cv_px[(uint32_t)y * cv_w + (uint32_t)x]);
    r = ((c >> 11) * a + (bg >> 11) * (256u - a)) >> 8;
    g = ((c >> 5 & 63u) * a + (bg >> 5 & 63u) * (256u - a)) >> 8;
    b = ((c & 31u) * a + (bg & 31u) * (256u - a)) >> 8;
    cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16((uint16_t)(r << 11 | g << 5 | b));
}

static int32_t f_floor(float v) { int32_t i = (int32_t)v; return v < (float)i ? i - 1 : i; }
static float f_abs(float v) { return v < 0.0f ? -v : v; }
static float f_sqrt1(float v)                   /* sqrt for v >= 1 (Newton, a few steps: line slopes) */
{
    float r = v < 2.0f ? 1.2f : v * 0.5f;
    for (int i = 0; i < 6; i++)
        r = 0.5f * (r + v / r);
    return r;
}

/* an anti-aliased line w pixels wide between sub-pixel points: along its long axis, each step lights the few
 * pixels across it by their distance from the line. The long axis is half-open: the line's own end (whichever way it
 * runs) is the next segment's first, so a polyline of short segments blends each pixel once. end_only: just that end
 * column (a polyline turning from one long axis to the other draws it: the next segment, walking the other axis, would
 * leave a notch there). Returns 1 if it walked y. */
static int cv_line_ex(float x0, float y0, float x1, float y1, uint16_t c, float w, int end_only)
{
    float dx = x1 - x0, dy = y1 - y0, hw = w * 0.5f;
    int steep = f_abs(dy) > f_abs(dx), back = 0;
    float k, cs, reach;
    int32_t a, e, from, to;
    if (steep) {                                 /* walk y: swap the axes */
        float t;
        t = x0, x0 = y0, y0 = t;
        t = x1, x1 = y1, y1 = t;
        t = dx, dx = dy, dy = t;
    }
    if (dx < 0.0f) {                             /* walk it forwards (its end is then the first column) */
        float t;
        t = x0, x0 = x1, x1 = t;
        t = y0, y0 = y1, y1 = t;
        dx = -dx, dy = -dy;
        back = 1;
    }
    k = dx > 1e-4f ? dy / dx : 0.0f;
    cs = 1.0f / f_sqrt1(1.0f + k * k);           /* across the line, per pixel of the short axis */
    reach = (hw + 1.0f) / cs;
    a = f_floor(x0 + 0.5f);
    e = f_floor(x1 + 0.5f);
    if (e == a)
        e = a + 1;
    from = back ? a + 1 : a;                     /* [start, end): the end column left out */
    to = back ? e : e - 1;
    if (end_only)
        from = to = back ? a : e;
    for (int32_t i = from; i <= to; i++) {
        float yc = y0 + ((float)i - x0) * k;
        int32_t j0 = f_floor(yc - reach), j1 = f_floor(yc + reach) + 1;
        for (int32_t j = j0; j <= j1; j++) {
            float cov = hw + 0.5f - f_abs((float)j - yc) * cs;
            if (cov <= 0.0f)
                continue;
            if (cov > 1.0f)
                cov = 1.0f;
            if (steep)
                cv_blend(j, i, c, (uint32_t)(cov * 256.0f));
            else
                cv_blend(i, j, c, (uint32_t)(cov * 256.0f));
        }
    }
    return steep;
}
static void cv_linef(float x0, float y0, float x1, float y1, uint16_t c, float w)
{
    cv_line_ex(x0, y0, x1, y1, c, w, 0);
}

/* a soft round dot of radius r at a sub-pixel point */
static void cv_dotf(float x, float y, float r, uint16_t c)
{
    int32_t x0 = f_floor(x - r - 1.0f), x1 = f_floor(x + r + 1.0f), y0 = f_floor(y - r - 1.0f), y1 = f_floor(y + r + 1.0f);
    for (int32_t j = y0; j <= y1; j++)
        for (int32_t i = x0; i <= x1; i++) {
            float ddx = (float)i - x, ddy = (float)j - y, d2 = ddx * ddx + ddy * ddy, cov;
            if (d2 > (r + 1.0f) * (r + 1.0f))
                continue;
            cov = r + 0.5f - (d2 > 1.0f ? f_sqrt1(d2) : d2);
            if (cov > 0.0f)
                cv_blend(i, j, c, cov >= 1.0f ? 256u : (uint32_t)(cov * 256.0f));
        }
}

/* the integer line: anti-aliased, a little over a pixel wide */
static void loom_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    cv_linef((float)x0, (float)y0, (float)x1, (float)y1, c, 1.5f);
}

/* glyph index of a character: lower case folds to upper case when the font
 * has none, anything missing (and C1 controls) draws as '?' */
static uint32_t loom_glyph(const loom_font_t *f, uint32_t ch)
{
    if (ch >= 'a' && ch <= 'z' && f->last < 'a')
        ch -= 32u;
    if (ch < f->first || ch > f->last || (ch >= 127u && ch < 160u))
        ch = '?';
    return ch - f->first;
}

/* the next alpha of a Huffman-coded glyph (rle 2, gen_font.py huff_face): t the code for the alpha before (the counts of
 * each length 1..12, then the alphas in code order), d the face's data, *bit the next bit's index */
static uint32_t loom_alpha(const uint8_t *t, const uint8_t *d, uint32_t *bit)
{
    uint32_t len, code = 0, first = 0, at = 0;
    for (len = 0; len < 12u; len++) {
        uint32_t n = t[len];
        code |= (uint32_t)(d[*bit >> 3] >> (7u - (*bit & 7u))) & 1u;
        ++*bit;
        if (code - first < n)
            return t[12u + at + code - first];
        at += n;
        first = (first + n) << 1;
        code <<= 1;
    }
    return 0;
}

/* text in colour c, each pixel's coverage blended over what is already on the canvas (an
 * anti-aliased face on a coloured box gets no dark fringe); returns the end x */
static int32_t loom_track;                           /* letters this much closer (a label a few pixels too wide: 1) */
static int loom_fill;                                /* a name filling its key by design (the tape tools'): not
                                                      * checked against the key's edge */
static int loom_up;                                  /* text turned a quarter left (read bottom to top) about loom_o* */
static int32_t loom_ox, loom_oy;
static int32_t loom_cx0, loom_cx1 = 1 << 20;   /* (a column range text is clipped to: a carousel's strip, 2026-12-19) */
static int32_t loom_text(int32_t x, int32_t y, const loom_font_t *f, const char *s, uint16_t c)
{
#ifdef GFX_AUDIT
    const char *s0 = s;
    int32_t ix0 = 1 << 20, iy0 = 1 << 20, ix1 = -(1 << 20), iy1 = -(1 << 20), clip = 0, shown = 0;
#endif
    for (; *s; s++) {
        uint32_t gi = loom_glyph(f, (uint8_t)*s), gx, gy, w, bh, nib = 0, run = 0, a = 0;
        const uint8_t *gd = f->data + f->off[gi], *bx = f->box[gi];
        int32_t x0 = x - f->pad + bx[0], y0 = y + bx[1] + cv_oy;
        w = bx[2];
        bh = bx[3];
        for (gy = 0; gy < bh; gy++)
            for (gx = 0; gx < w; gx++) {
                int32_t px = x0 + (int32_t)gx, py = y0 + (int32_t)gy;
                if (loom_up) {                       /* (turned: along the text up, its top to the left) */
                    int32_t dx = px - loom_ox, dy = py - cv_oy - loom_oy;
                    px = loom_ox + dy;
                    py = loom_oy - dx + cv_oy;
                }
                if (f->rle == 2u) {                  /* (Huffman: the code for the alpha before; bits from the glyph's) */
                    if (!gx && !gy)
                        nib = (uint32_t)f->off[gi] * 8u, a = 0;
                    a = loom_alpha(f->data + 28u * (a == 0 ? 0u : a == 15u ? 1u : 2u), f->data, &nib);
                    run = 1;
                } else if (!run) {                   /* the next nibble: a pixel, or a run of them */
                    a = (nib & 1u) ? gd[nib >> 1] & 15u : gd[nib >> 1] >> 4;
                    nib++;
                    run = 1;
                    if (f->rle && (a == 0 || a == 15u)) {
                        run += (nib & 1u) ? gd[nib >> 1] & 15u : gd[nib >> 1] >> 4;
                        nib++;
                    }
                }
                run--;
#ifdef GFX_AUDIT
                if (a >= 4u) {                       /* ink that shows (the faintest edge pixels aside) */
                    if (px < ix0) ix0 = px;
                    if (px > ix1) ix1 = px;
                    if (py < iy0) iy0 = py;
                    if (py > iy1) iy1 = py;
                    if ((uint32_t)px >= cv_w || py < cv_y0 || py >= cv_y1)
                        clip = 1;
                    else
                        shown = 1;
                }
#endif
                if (a && (uint32_t)px < cv_w && py == cv_y0 - 1)   /* (its shadow over the seam) */
                    loom_fx(px, py, c, a * 256u / 15u);
                if (!a || (uint32_t)px >= cv_w || py < cv_y0 || py >= cv_y1 || px < loom_cx0 || px >= loom_cx1)
                    continue;
                loom_fx(px, py, c, a * 256u / 15u);
                if (a == 15u) {
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16(c);
                } else {
                    uint32_t bg = swap16(cv_px[(uint32_t)py * cv_w + (uint32_t)px]);
                    uint32_t br = bg >> 11, bgg = (bg >> 5) & 63u, bb = bg & 31u;
                    uint32_t er = c >> 11, eg = (c >> 5) & 63u, eb = c & 31u;
                    uint32_t nr = (er * a + br * (15u - a)) / 15u, ng = (eg * a + bgg * (15u - a)) / 15u,
                             nb = (eb * a + bb * (15u - a)) / 15u;
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16((nr << 11) | (ng << 5) | nb);
                }
            }
        x += f->adv[gi] - (s[1] ? loom_track : 0);
    }
#ifdef GFX_AUDIT
    if (shown && !loom_up && !loom_fill)                         /* (wholly outside: a list's hidden rows, not drawn; turned text,
                                                      * up a key: its descenders at the key's edge by design) */
        ga_text(s0, ix0, iy0, ix1, iy1, clip);
#endif
    return x;
}

static int32_t loom_text_w(const loom_font_t *f, const char *s)
{
    int32_t w = 0;
    for (; *s; s++)
        w += f->adv[loom_glyph(f, (uint8_t)*s)] - (s[1] ? loom_track : 0);
    return w;
}

/* one-shot: text in a box, cleared to black, blitted */
static void loom_text_box(uint32_t x, uint32_t y, uint32_t w, const loom_font_t *f, const char *s, uint16_t c, int align)
{
    int32_t tw = loom_text_w(f, s), tx = 0;
    loom_begin(w, f->h, C_BLACK);
    if (align == 1)
        tx = ((int32_t)w - tw) / 2;
    else if (align == 2)
        tx = (int32_t)w - tw;
    loom_text(tx, 0, f, s, c);
    cv_blit(x, y);
    lcd_sync();
}

/* fm1-base's own screens in The Teyp Suite's faces (base/device/sys_text.c, APP_SYS_TEXT): the body, a heading, the big
 * one (the panel's screens: the heading's face, as before) */
static const loom_font_t *const SYS_FACE[3] = {&LFONT_S, &LFONT_B, &LFONT_B};
static int32_t app_sys_h(int face) { return SYS_FACE[face]->h; }
static int32_t app_sys_w(int face, const char *s) { return loom_text_w(SYS_FACE[face], s); }
static void app_sys_text(int32_t x, int32_t y, int face, const char *s, uint16_t c) { loom_text(x, y, SYS_FACE[face], s, c); }

/* large type (Setup > SEL > LARGE TYPE): the roles' faces one size up or more, the larger ones from the resource region
 * (tools/gen_font.py LARGE: 18 px semibold for XS's labels, 20 px for S's and B's), the values L's 31 px; without the
 * region (not yet written after an update) the faces built in. The hints keep the small face (LFONT_XS): they are
 * hints. loom_type(1) switches every FONT_* below at once */
static loom_font_t lt_face[3];
static uint8_t lt_ok, lt_on;
static uint16_t lt_rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void loom_large_load(void)
{
    uint32_t n, i, cnt;
    const uint8_t *p = res_section(RES_TAG('L', 'F', 'T', '1'), &n);
    lt_ok = 0;
    if (!p || n < 4u || (cnt = lt_rd16(p)) < 3u || n < 4u + 4u * cnt)
        return;
    for (i = 0; i < 3; i++) {
        uint32_t o = res_rd32(p + 4 + 4 * i);
        const uint8_t *f = p + o;
        loom_font_t *t = &lt_face[i];
        if (o > n - 24u || ((uintptr_t)f & 3u))
            return;
        t->h = f[0], t->pad = f[1], t->first = f[2], t->last = f[3], t->rle = f[4];
        t->adv = f + res_rd32(f + 8);
        t->box = (const uint8_t (*)[4])(f + res_rd32(f + 12));
        t->off = (const uint16_t *)(f + res_rd32(f + 16));
        t->data = f + res_rd32(f + 20);
        if (t->last < t->first || o + res_rd32(f + 20) > n)
            return;
    }
    lt_ok = 1;
}
static const loom_font_t *lt_xs = &LFONT_XS, *lt_s = &LFONT_S, *lt_b = &LFONT_B, *lt_m = &LFONT_M;
static int loom_type(int large)                      /* -> large type on (the faces there) */
{
    if (large && !lt_ok)                             /* (written since the start: the installer after an update) */
        loom_large_load();
    lt_on = (uint8_t)(large && lt_ok);
    lt_xs = lt_on ? &lt_face[0] : &LFONT_XS;
    lt_s = lt_on ? &lt_face[1] : &LFONT_S;
    lt_b = lt_on ? &lt_face[2] : &LFONT_B;
    lt_m = lt_on ? &LFONT_L : &LFONT_M;
    return lt_on;
}

/* from here on, the app draws with these: named by their pixel size, smallest first (2026-11-27; until then XS, S, B,
 * XL, SL, MS, M, L: 12, 15, 15 bold, 18, 20, 21, 23, 31) */
#define felucca_font_t loom_font_t
#define FONT_12 (*lt_xs)
#define FONT_15 (*lt_s)
#define FONT_15B (*lt_b)
#define FONT_23 (*lt_m)
#define FONT_31 LFONT_L
#define FONT_12B LFONT_12B                           /* (12 px bold, capitals: the header's menu, 2026-12-15) */
#define FONT_18B LFONT_18B                           /* (18 px bold, digits: the roll's bar numbers, 2026-12-13) */
#define FONT_19 LFONT_19                             /* (19 px: Envelope's four names in one row, 2026-11-27) */
#define FONT_21 LFONT_MS                             /* (21 px, between 20 and 23: the user, 2026-11-27) */
/* half as large again (2026-11-19: the labels the user asked bigger): XS's 9 px capitals to 13 (large type's 18 px
 * face), S's 11 to 15 (its 20 px face); without the region, the next face up; in large type a step more */
#define FONT_18 (*(lt_ok ? &lt_face[lt_on ? 1 : 0] : &LFONT_S))
#define FONT_20 (*(lt_ok ? &lt_face[lt_on ? 2 : 1] : &LFONT_B))
#define FONT_HINT LFONT_XS                           /* (the hints: small in large type too) */
#define cv_begin loom_begin
#define cv_line loom_line
#define cv_text loom_text
#define text_w loom_text_w
#define draw_text_box loom_text_box
