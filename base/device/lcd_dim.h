/* SPDX-License-Identifier: MPL-2.0 */
/* The screen dimmed by its colours (2026-11-26, after Frodhes' DISPLAY BRIGHTNESS): the FM-1's backlight line PA2 is
 * also the rail of the key matrix's two 595s and of the LEDs (measured by Melodee, ChoralRoot, Felucca #98), so it
 * stays on for good: a PWM there loses keys and knobs in its dark phases (X0X 0.10's "brightness freeze"). Instead
 * every pixel's red, green and blue are scaled to lcd_dim_pct % as they go out (lcd_fill, lcd_blit): black stays
 * black, the contrast falls at the low steps. Shared by device/lcd.c and host/plat_host.c */
#pragma once
#include <stdint.h>
static uint8_t lcd_dim_pct = 100u, lcd_dim5[32], lcd_dim6[64];
static void lcd_dim_set(uint32_t pct)              /* 1..100 % (the caller draws everything again) */
{
    pct = pct < 1u ? 1u : pct > 100u ? 100u : pct;
    lcd_dim_pct = (uint8_t)pct;
    for (uint32_t i = 0; i < 64u; i++) {
        if (i < 32u)
            lcd_dim5[i] = (uint8_t)((i * pct + 50u) / 100u);
        lcd_dim6[i] = (uint8_t)((i * pct + 50u) / 100u);
    }
}
static inline uint16_t lcd_dim_c(uint16_t v)       /* an RGB565 colour */
{
    return (uint16_t)((uint32_t)lcd_dim5[v >> 11] << 11 | (uint32_t)lcd_dim6[(v >> 5) & 63u] << 5 | lcd_dim5[v & 31u]);
}
static inline uint16_t lcd_dim_sw(uint16_t s)      /* the same, a pixel in the panel's byte order */
{
    uint16_t v = lcd_dim_c((uint16_t)(s >> 8 | s << 8));
    return (uint16_t)(v >> 8 | v << 8);
}
