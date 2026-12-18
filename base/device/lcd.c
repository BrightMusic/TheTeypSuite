/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* ST7789-class 240x240 panel on SPI1: PC9 CLK, PC10 DO, PC7 CS, PC8 D/C,
 * backlight PA2 active low. Polled DMA transfers; every source buffer must be
 * in RAM. A pixel transfer is left running (lcd_busy): the next LCD access, or
 * a write to its source buffer (lcd_sync), waits for it, so the main loop works
 * while the last strip of a frame goes out. */
/* pins and SPI1: hal/fm1_lcd_hw.h */
#ifndef LCD_BAUD
#define LCD_BAUD 0u                /* lsb/(BAUD+1): 0 = 60 MHz (~44 MHz effective, measured). Felucca's
                                    * 4 (12 MHz) took 23 ms for a 240x72 strip, longer than the panel's
                                    * 16.7 ms refresh: tearing. ST7789: <= ~62 MHz. The FM-1 has no TE
                                    * line; the panel's scanline can be read (RDSCL on the data wire), but
                                    * timing writes to it did not stop the tearing on hardware. */
#endif

static uint8_t lcd_small[64];
static uint8_t lcd_busy;           /* a lcd_data DMA may still run; CS is low */
#if FM1B_MIRROR
/* screen mirroring over USB (mirror.c): every blit and fill copied while a host watches */
static uint8_t mirror_on;
static void mirror_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px);
static void mirror_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c);
#endif

static void lcd_spin(uint32_t n)
{
    for (volatile uint32_t i = 0; i < n; i++)
        ;
}

static void lcd_sync(void)          /* finish the running transfer (before touching its buffer) */
{
    if (!lcd_busy)
        return;
    fm1_lcd_wait();
    fm1_lcd_deselect();
    lcd_busy = 0;
}

static void lcd_cmd(uint8_t c)
{
    lcd_sync();
    fm1_lcd_send_cmd(c);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}

static void lcd_data(const void *p, uint32_t n)
{
    if (!n)
        return;                    /* SPI_CNT = 0 never completes */
    lcd_sync();
    fm1_lcd_send_data(p, n);
    lcd_busy = 1;                  /* completed by lcd_sync */
}

static void lcd_window(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
    lcd_sync();
    lcd_small[0] = (uint8_t)(x0 >> 8);
    lcd_small[1] = (uint8_t)x0;
    lcd_small[2] = (uint8_t)(x1 >> 8);
    lcd_small[3] = (uint8_t)x1;
    lcd_cmd(0x2A);
    lcd_data(lcd_small, 4);
    lcd_small[4] = (uint8_t)(y0 >> 8);       /* own bytes: the x transfer may still read [0..3] */
    lcd_small[5] = (uint8_t)y0;
    lcd_small[6] = (uint8_t)(y1 >> 8);
    lcd_small[7] = (uint8_t)y1;
    lcd_cmd(0x2B);
    lcd_data(lcd_small + 4, 4);
    lcd_cmd(0x2C);
}

static uint16_t lcd_fillbuf[240];
#include "lcd_dim.h"                 /* the screen dimmed by its colours (2026-11-26) */
static uint16_t lcd_dimbuf[240];     /* (a dimmed blit: a row out of the source into it and lcd_fillbuf in turn) */

/* the strip double-buffered (2026-11-21, an app's choice: lcd_dbl): the panel shows 240 of the controller's 320 rows;
 * the rows from LCD_DBL_Y down are a scroll area of two buffers, rows LCD_DBL_Y.. (A) and LCD_DBL_Y + 80.. (B), the
 * scroll start (VSCSAD) picking the one shown. Every write there goes to both (they stay alike), but lcd_back(1)'s to
 * the hidden one alone; lcd_flip shows it, at once */
#define LCD_DBL_Y 160u
static uint8_t lcd_dbl_on, lcd_dbl_front, lcd_dbl_back;
static void lcd_fill_raw(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c);
static void lcd_blit_raw(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px);
static void lcd_scroll_set(uint32_t tfa, uint32_t vsa, uint32_t ssa)
{
    lcd_cmd(0x33);                                   /* VSCRDEF */
    lcd_small[16] = (uint8_t)(tfa >> 8), lcd_small[17] = (uint8_t)tfa;
    lcd_small[18] = (uint8_t)(vsa >> 8), lcd_small[19] = (uint8_t)vsa;
    lcd_small[20] = (uint8_t)((320u - tfa - vsa) >> 8), lcd_small[21] = (uint8_t)(320u - tfa - vsa);
    lcd_data(lcd_small + 16, 6);
    lcd_cmd(0x37);                                   /* VSCSAD */
    lcd_small[24] = (uint8_t)(ssa >> 8), lcd_small[25] = (uint8_t)ssa;
    lcd_data(lcd_small + 24, 2);
    lcd_sync();
}
static void lcd_dbl(int on)                          /* (the app draws everything again after) */
{
    if (!on == !lcd_dbl_on)
        return;
    lcd_dbl_on = (uint8_t)(on != 0);
    lcd_dbl_front = lcd_dbl_back = 0;
    if (on)
        lcd_scroll_set(LCD_DBL_Y, 320u - LCD_DBL_Y, LCD_DBL_Y);
    else
        lcd_scroll_set(0, 320, 0);
}
static void lcd_back(int on) { lcd_dbl_back = (uint8_t)(lcd_dbl_on && on); }
static void lcd_flip(void)
{
    if (!lcd_dbl_on)
        return;
    lcd_dbl_front ^= 1u;
    lcd_cmd(0x37);                                   /* (waits for the last transfer: then shown whole) */
    lcd_small[24] = 0, lcd_small[25] = (uint8_t)(lcd_dbl_front ? LCD_DBL_Y + 80u : LCD_DBL_Y);
    lcd_data(lcd_small + 24, 2);
    lcd_sync();
}
/* rows y .. y+h-1 as the screen has them: those over the strip as they are, the strip's into its buffers */
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    if (!w || !h || x >= 240u || y >= 240u)
        return;
    if (x + w > 240u)
        w = 240u - x;
    if (y + h > 240u)
        h = 240u - y;
#if FM1B_MIRROR
    if (mirror_on)
        mirror_fill(x, y, w, h, c);
#endif
    if (lcd_dim_pct < 100u)
        c = lcd_dim_c(c);
    if (!lcd_dbl_on || y + h <= LCD_DBL_Y) {
        lcd_fill_raw(x, y, w, h, c);
        return;
    }
    if (y < LCD_DBL_Y) {
        lcd_fill_raw(x, y, w, LCD_DBL_Y - y, c);
        h -= LCD_DBL_Y - y, y = LCD_DBL_Y;
    }
    if (lcd_dbl_back)
        lcd_fill_raw(x, y + (lcd_dbl_front ? 0u : 80u), w, h, c);
    else {
        lcd_fill_raw(x, y, w, h, c);
        lcd_fill_raw(x, y + 80u, w, h, c);
    }
}
static void lcd_fill_raw(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, n, k, sw = (uint16_t)((c >> 8) | (c << 8));
    if (!w || !h || x >= 240u || y >= 320u)
        return;
    lcd_sync();
    k = 240u / w * w;                       /* whole rows per transfer (narrow fills: one DMA) */
    for (i = 0; i < k; i++)
        lcd_fillbuf[i] = (uint16_t)sw;
    lcd_window(x, y, x + w - 1u, y + h - 1u);
    for (n = w * h; n; n -= k) {
        if (k > n)
            k = n;
        lcd_data(lcd_fillbuf, k * 2u);
    }
}

static void lcd_blit_raw(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    lcd_window(x, y, x + w - 1u, y + h - 1u);
    if (lcd_dim_pct >= 100u) {
        lcd_data(px, w * h * 2u);
        return;
    }
    {                                         /* dimmed: 240 pixels at a time into two buffers in turn, one filled
                                               * while the other goes out (lcd_data waits for the one before) */
        uint16_t *b = lcd_dimbuf;
        for (uint32_t n = w * h, k; n; n -= k, px += k) {
            k = n > 240u ? 240u : n;
            for (uint32_t i = 0; i < k; i++)
                b[i] = lcd_dim_sw(px[i]);
            lcd_data(b, k * 2u);
            b = b == lcd_dimbuf ? lcd_fillbuf : lcd_dimbuf;
        }
    }
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    if (!w || !h)
        return;
    if (!lcd_dbl_on || y + h <= LCD_DBL_Y)
        lcd_blit_raw(x, y, w, h, px);
    else {
        uint32_t y0 = y, h0 = h;
        const uint16_t *p = px;
        if (y < LCD_DBL_Y) {
            lcd_blit_raw(x, y, w, LCD_DBL_Y - y, p);
            p += (LCD_DBL_Y - y) * w, h -= LCD_DBL_Y - y, y = LCD_DBL_Y;
        }
        if (lcd_dbl_back)
            lcd_blit_raw(x, y + (lcd_dbl_front ? 0u : 80u), w, h, p);
        else {
            lcd_blit_raw(x, y, w, h, p);
            lcd_blit_raw(x, y + 80u, w, h, p);
        }
        y = y0, h = h0;
    }
#if FM1B_MIRROR
    if (mirror_on)
        mirror_blit(x, y, w, h, px);              /* (while the DMA sends it: both only read px) */
#endif
}

/* ST7789V init: reset, then 16-bit colour, scan direction and IPS inversion;
 * voltage and gamma stay at the defaults. Format: cmd, n, n data bytes;
 * cmd 0x00 = wait (data byte: ~ms). */
static const uint8_t LCD_SEQ[] = {
    0x01, 0,                     /* SWRESET */
    0x00, 1, 150,
    0x11, 0,                     /* SLPOUT */
    0x00, 1, 120,
    0x3A, 1, 0x55,               /* COLMOD: RGB565 */
    0x36, 1, 0x00,               /* MADCTL: top-left origin, RGB order */
    0x21, 0,                     /* INVON: IPS panel */
    0x13, 0,                     /* NORON */
#if FM1B_LCD_PANEL
    /* The M-VAVE FM-1 panel's own setup (fm1.toml lcd_panel = true), the ST7789V datasheet's registers at the values the
     * panel is driven with: without them VCOMS stays at the reset value 0x20 (the panel wants 0x18), GCTRL 0x35 (0x56),
     * VRHS 0x0B (0x1F) and the gamma at its default (a VCOM off the panel's value shows as flicker). */
    0xB2, 5, 0x0C, 0x0C, 0x0C, 0x00, 0x33,   /* PORCTRL: porch */
    0xB7, 1, 0x56,                           /* GCTRL: VGH / VGL */
    0xBB, 1, 0x18,                           /* VCOMS */
    0xC0, 1, 0x2C,                           /* LCMCTRL */
    0xC2, 1, 0x01,                           /* VDVVRHEN */
    0xC3, 1, 0x1F,                           /* VRHS */
    0xC4, 1, 0x20,                           /* VDVS */
    0xC6, 1, 0x0F,                           /* FRCTRL2: 60 Hz */
    0xD0, 2, 0xA6, 0xA1,                     /* PWCTRL1 */
    0xE0, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,   /* PVGAMCTRL */
    0xE1, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,   /* NVGAMCTRL */
#endif
};

static void lcd_init(void)
{
    uint32_t r, x;
    fm1_lcd_hw_init();
    lcd_spin(2000000u);
    for (r = 0; r < sizeof LCD_SEQ; r += 2u + LCD_SEQ[r + 1u]) {
        if (LCD_SEQ[r] == 0x00u) {                       /* pseudo command: wait */
            lcd_spin(LCD_SEQ[r + 2u] * 25000u);          /* ~1 ms per unit (lcd_spin(3000000) ~ 120 ms) */
            continue;
        }
        lcd_cmd(LCD_SEQ[r]);
        for (x = 0; x < LCD_SEQ[r + 1u]; x++)
            lcd_small[x] = LCD_SEQ[r + 2u + x];
        if (LCD_SEQ[r + 1u])
            lcd_data(lcd_small, LCD_SEQ[r + 1u]);
    }
    fm1_lcd_baud(LCD_BAUD);
    lcd_fill(0, 0, 240, 240, 0);
    lcd_cmd(0x29);
}
