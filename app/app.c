/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite on fm1-base: the app's unity build (compiled into fm1-base's device/unity.c after the platform, and into its
 * simulator host/plat_host.c) and the glue between fm1-base's contract (app.h) and The Teyp Suite's parts: its drawing
 * (gfx_thetapesuite.c), the engine (engine.c; the DSP and the sequencer in dsp/ and seq/, their own -O2 units), the project
 * (project.c), the pages (pages.c), the input (ui.c), the user sample bank over USB (samples.c), and on the FM-1 its
 * platform extras (plat_thetapesuite.c: the second core, the profiler's clock, the supplies). */
#ifdef PLAT_HOST
static uint8_t splash_done = 1;                      /* (the simulator: no splash in the scenarios) */
#else
static uint8_t splash_done;                          /* (ui_init: no clearing under it, 2026-11-26: the flash after 1 s) */
#endif
#include "res.c"                                    /* the resource region's sections (fm1-base plat_res) */
#include "gfx_thetapesuite.c"
#include "engine.c"
#include "project.c"
#include "demo.c"                                   /* (the example songs: an empty slot's) */
#include "pages.c"
#include "ui.c"
#include "midicc.c"
#include "samples.c"
#include "sampler.c"
#ifndef PLAT_HOST
#include "plat_thetapesuite.c"
#else
static uint32_t render_t0(void);
static uint32_t render_pct(uint32_t t0, uint32_t n);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
static void work_begin(void);
static int work_end(uint32_t n);
#endif
static int load_force = -1;             /* the script's "load N": the guard sees N %, -1 measured (host.c) */
#endif

_Static_assert(OBJ_NOBJ == 25 && OBJ_PROJ0 == 2, "the store map lists every object (APP_STORE_MAP)");
_Static_assert(SMP_REG0 >= 0xC1000u && SMP_REG0 + SMP_REG0_SIZE <= 0xDC000u && SMP_REG0 >= PLAT_DATA_LO,
               "the user sample bank's first window between the project slots and the panel calibration");
_Static_assert(SMP_REG1 == PLAT_XDATA1_LO && SMP_REG1 + SMP_REG1_SIZE == PLAT_XDATA1_HI &&
               SMP_REG2 == PLAT_XDATA0_LO && SMP_REG2 + SMP_REG2_SIZE == PLAT_XDATA0_HI,
               "the user sample bank's other windows: fm1-base's two extra windows, whole (plat.h)");
_Static_assert(SMP_HDR_USED <= SMP_BANK_HDR, "the bank's entries fit its header");

/* no store object (the calibration, the presets, the projects: APP_STORE_MAP, two sectors each) in a window of the
 * sample bank: nothing else writes there (checked at every start; the store's own checks are fm1-base's) */
static int store_clear_of_bank(void)
{
    static const uint32_t map[OBJ_NOBJ] = APP_STORE_MAP;
    for (int o = 0; o < OBJ_NOBJ; o++)
        for (int r = 0; r < SMP_NREG; r++)
            if (map[o] + 0x2000u > smp_reg_off(r) && map[o] < smp_reg_off(r) + smp_reg_size(r))
                return 0;
    return 1;
}

/* the lights: The Teyp Suite's (the unlit buttons glowing, keys dim, PLAY green or red) on fm1-base's plat_lights */
void loom_lights(uint32_t buttons, uint32_t keys, int glow, uint32_t dim_keys, int red)
{
    uint32_t play = 1u << B_PLAY, b = buttons, dim = glow ? ((1u << NB) - 1u) & ~buttons : 0u;
    if (!red) {                                     /* PLAY's green LED, unless recording */
        b = (b & ~play) | (buttons & play ? LED_PLAY_GREEN : 0u);
        dim = (dim & ~play) | (dim & play ? LED_PLAY_GREEN : 0u);
    }
    plat_lights(b, keys, dim, dim_keys & ~keys, glow || dim_keys ? 2 : 0);
}

/* ---- the contract */
void app_init(void)
{
#ifndef PLAT_HOST
    plat_loom_init();
#endif
    {   /* the user bank, read in place through its windows (none without the flash, or over a store object) */
        const uint8_t *reg[SMP_NREG];
        int ok = store_clear_of_bank();
        for (int r = 0; r < SMP_NREG; r++)
            reg[r] = ok ? plat_data(smp_reg_off(r)) : 0;
        smp_user_attach(reg);
#ifdef PLAT_HOST
        if (!ok) {
            printf("the sample bank's windows overlap a store object (APP_STORE_MAP)\n");
            exit(2);
        }
#endif
    }
    smp_user_scan();                                /* (an empty or torn bank: no user samples) */
    d909_res_get = res_samples;                     /* the 909 cymbals' samples: the resource region (fm1.toml) */
    loom_large_load();                              /* the large type faces, from there too */
    project_load(project_last_slot());              /* the slot used last; defaults when nothing (or another format) is saved */
    presets_load();
    engine_init(&pats, proj_par);
    project_apply();
#ifndef PLAT_HOST
    if (!DEBUG_BUILD)                               /* a release: two cores, unless the second was given up */
        proj.one_core = (uint8_t)(plat_cpu2_barred() != 0);
    else if (plat_cpu2_barred() && !proj.one_core) {     /* it crashed (or was given up) with two cores: one from now on */
        proj.one_core = 1;
        project_save(proj_slot);                    /* written now, on one core, the project as it loaded;
                                                     * Setup > 2nd core turns it back on */
    }
    if (!proj.one_core && plat_cpu2_set(1) == 0)  /* the second core: at power-on, before the audio and the timers */
        engine_set_core2(plat_cpu2_run, plat_cpu2_wait);   /* (fm1-base's: a failure of it restarts the FM-1) */
#else
    engine_set_core2(plat_cpu2_run, plat_cpu2_wait);
#endif
#if FM1B_USB_HOST
    plat_usb_host(1), usb_want = 1, usb_quiet = 1;              /* (every start MIDI, the keyboard's port; System Settings turns it
                                                  * to the computer, for an update too: the user 2026-12-13) */
#endif
}

void app_render(int32_t *lr, uint32_t n, uint32_t gain_q12)
{
    uint32_t t0 = render_t0(), pct;
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    int wl;
    work_begin();                                   /* (the simulator's count of the block's work: host.c) */
#endif
#ifndef PLAT_HOST
    {                                               /* the boot: the volume from 0 to the knob's, smoothly, as long as
                                                     * the splash stands (its hold and fade, ~2.5 s), so the speaker does
                                                     * not crack at power-on (2026-11-28); on a little after it if need be */
        static uint32_t ramp;                       /* samples since the first block */
        const uint32_t len = 110250u;               /* (2.5 s at 44.1 kHz) */
        if (ramp < len) {
            ramp += n;
            gain_q12 = (uint32_t)((uint64_t)gain_q12 * (ramp < len ? ramp : len) / len);
        }
    }
#endif
    engine_render(lr, n, gain_q12);
    sampler_isr(lr, n);                             /* (the sampler's take: its input read here, every block; its fade,
                                                     * 2026-11-19) */
#ifndef PLAT_HOST                                   /* (the simulator: stereo always, its tests' levels) */
    if (plat_headphones() == 0)                     /* the speaker (nothing plugged): one cone on one channel, so the
                                                     * mix mono (a pan hard right stays as loud, 2026-11-18) */
        for (uint32_t i = 0; i < n; i++) {
            int32_t m = (lr[2u * i] >> 1) + (lr[2u * i + 1u] >> 1);
            lr[2u * i] = lr[2u * i + 1u] = m;
        }
#endif
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    wl = work_end(n);
#endif
    pct = render_pct(t0, n);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (wl >= 0)
        pct = (uint32_t)wl;
#endif
#ifdef PLAT_HOST
#ifdef PLAT_WEB
    pct = load_force >= 0 ? (uint32_t)load_force : 0u;   /* a browser's timing is not the FM-1's */
#else
    pct = load_force >= 0 ? (uint32_t)load_force : pct;
#endif
#endif
    engine_load(pct);                               /* the overload guard's input */
}

void app_panic(void)
{
    engine_transport(0);
    engine_panic();
}
void app_ui_init(void)                              /* boot; again after an update that did not happen, a restore */
{
    ui_init();                                       /* (the start tutorial: gone, 2026-11-27) */
}
/* the USB MIDI host (Setup's USB PORT): what changed, said; a session's end releases the notes its keys held */
static void usb_host_poll(void)
{
    static const char *const MSG[][2] = {{0, 0}, {"USB MIDI IN", "plug in a keyboard"}, {"USB", "to a computer"},
                                         {"USB MIDI", "connected"}, {"NO USB MIDI", "on that device"},
                                         {"NOT SUPPORTED", "a low-speed device"}, {"USB MIDI", "lost"}};
    int m = plat_usb_host_msg();
    if (plat_usb_lost())
        for (int t = 0; t < NTRK; t++)
            engine_keys_off(t);
    if (m > USBH_MSG_NONE && usb_quiet) {          /* (the start's own switch to MIDI: nothing to say, 2026-12-13) */
        usb_quiet = 0;
        if (m == USBH_MSG_ON || m == USBH_MSG_OFF)   /* (and Sample Recorder's own switches, 2026-12-18) */
            m = USBH_MSG_NONE;
    }
    if (m > USBH_MSG_NONE && m <= USBH_MSG_LOST) {
        if (m == USBH_MSG_NOMIDI || m == USBH_MSG_LOW || m == USBH_MSG_LOST)
            say_no(MSG[m][0], MSG[m][1]);
        else
            say(MSG[m][0], MSG[m][1]);
    }
}
#define SPLASH_HOLD 1500u                            /* ms the splash stands, then fades (ms; 2026-12-13: 0.5 s less) */
#define SPLASH_FADE 500u
static int splash_frame(void);
void app_frame(void)
{
    seq.send_notes = midi_out_on;                    /* MIDI OUT (System, 2026-12-18): set where it is read, each frame */
    seq.clock = midi_out_on ? SEQ_CLK_SEND : SEQ_CLK_INTERNAL;
    plat_usb_audio_full(1);                         /* USB AUDIO: always full (2026-11-21: no knob; proj.usb_full not
                                                      * read): the computer gets the whole level, MASTER the speaker */
    if (splash_frame()) {                            /* (the splash's two seconds and its fade: no page yet) */
        usb_host_poll();
        return;
    }
    if (!dbl_now && !plat_emulated()) {              /* the screen always double-buffered (2026-11-25: no BUFFER knob,
                                                      * proj.rsv[3] LCD_DBL not read); everything drawn again. Not in an
                                                      * emulator: fm1-emu shows 240 rows and does not scroll, the
                                                      * hidden half stayed unseen (the user 2026-12-15) */
        dbl_now = 1;
        lcd_dbl(dbl_now);
        ui_redraw_all();
    }
    usb_host_poll();
#if FM1B_USB_HOST
    eng_midi_omni = (uint8_t)(plat_usb_host_state() != 0);   /* (MIDI In: a keyboard plays the tape picked, 2026-11-21) */
#endif
    ui_frame();
}
void app_input_only(void)
{
    if (splash_done)                                 /* (under the splash: nothing taken yet) */
        ui_input_only();
}
void app_say(const char *a, const char *b) { ui_say(a, b); }
void app_redraw(void) { ui_redraw(); }
int app_sysex(const uint8_t *p, uint32_t n) { return smp_frame(p, n); }

/* The Teyp Suite's splash (2026-11-25): "Teyp" and "Suite" among six tapes lying loose as a tailor's measuring tape
 * (a band, its marks), one cut by scissors, one glued with a tube; five looks (splash_look), shown two seconds, then
 * faded to black. f: 0..256, the fade (256 all there) */
#define NSPLASH 6
static uint8_t splash_look = 5;                       /* (the one the boot shows; host: "splash N" shoots the others) */
static uint16_t sp_c(uint16_t c, int f) { return c565_mix(RGB(0, 0, 0), c, (uint32_t)f); }
/* a tape along a curve: points p (n), a band w wide, a mark every 7 px across it, a longer one every fifth */
#define SPC_TURN 0.0611f                              /* (3.5 degrees: its column shift at the edge, 7.3 rows, within 8) */
static void sp_shear_rows(int32_t r0, int32_t r1, float k, float yc, uint16_t bg)   /* x moved by k (y - yc) */
{
    uint16_t t[240];
    for (int32_t r = r0; r < r1; r++) {
        uint16_t *p = cv_px + (uint32_t)r * cv_w;
        const float s = k * ((float)(r - cv_oy) - yc);   /* (its global row) */
        const int32_t i = (int32_t)(s < 0.0f ? s - 1.0f : s);
        const uint32_t fr = (uint32_t)((s - (float)i) * 256.0f);
        for (int32_t x = 0; x < 240; x++)
            t[x] = p[x];
        for (int32_t x = 0; x < 240; x++) {
            const int32_t a = x - i, b = a - 1;     /* (new x from old x - s: between old a and a - 1) */
            const uint16_t ca = a >= 0 && a < 240 ? swap16(t[a]) : bg, cb = b >= 0 && b < 240 ? swap16(t[b]) : bg;
            p[x] = swap16(c565_mix(ca, cb, fr));
        }
    }
}
static void sp_shear_cols(float m, uint16_t bg)       /* y moved by m (x - 120), all canvas rows */
{
    uint16_t t[136];
    const int32_t h = (int32_t)cv_h;
    for (int32_t x = 0; x < 240; x++) {
        const float s = m * ((float)x - 119.5f);
        const int32_t i = (int32_t)(s < 0.0f ? s - 1.0f : s);
        const uint32_t fr = (uint32_t)((s - (float)i) * 256.0f);
        for (int32_t r = 0; r < h; r++)
            t[r] = cv_px[(uint32_t)r * cv_w + (uint32_t)x];
        for (int32_t r = 0; r < h; r++) {
            const int32_t a = r - i, b = a - 1;
            const uint16_t ca = a >= 0 && a < h ? swap16(t[a]) : bg, cb = b >= 0 && b < h ? swap16(t[b]) : bg;
            cv_px[(uint32_t)r * cv_w + (uint32_t)x] = swap16(c565_mix(ca, cb, fr));
        }
    }
}
static void splash_cassette(int f)
{
    /* (2026-12-13: drawn at full light, then the light on the glass and the fade together, per pixel, with an ordered
     * dither: the glass's light without steps, the dark tones fading evenly; the cassette 16 lower, the middle) */
    const uint16_t DARK = RGB(28, 22, 18), SHADOW = RGB(18, 14, 12), SHELL = RGB(52, 46, 40), RIM = RGB(90, 80, 70),
                   LBL = RGB(230, 218, 197), INK = RGB(60, 44, 30), WIN = RGB(30, 26, 22), HUB = RGB(70, 50, 34);
    static const uint16_t STRIPE[5] = {RGB(84, 170, 92), RGB(86, 168, 224), RGB(160, 196, 72), RGB(236, 200, 48),
                                       RGB(240, 128, 184)};   /* (the five tapes' inks) */
    static const uint8_t BAY[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const float th = -SPC_TURN, kx = -fm_sin_turns(th / (2.0f * 6.2831853f)) / fm_sin_turns(th / (2.0f * 6.2831853f) + 0.25f);
    const int32_t OY = 20;
    const float lf = (float)f / 256.0f, lit = lf * lf;   /* (the fade even to the eye: its light squared) */
    for (int band = 0; band < 2; band++) {
        const int32_t base = 8 - band * 120;         /* (canvas row r: the screen's row r - base) */
        cv_begin(240, 136, DARK);
        cv_oy = base + OY;
        cv_y0 = 0, cv_y1 = 136;
        cv_round(20, 34, 206, 136, 12, SHADOW);      /* its shadow */
        cv_round(14, 24, 206, 136, 11, RIM);         /* the shell, its rim */
        cv_round(16, 26, 202, 132, 9, SHELL);
        for (int sx = 0; sx < 2; sx++)               /* its screws */
            for (int sy = 0; sy < 2; sy++)
                cv_dotf(sx ? 211.6f : 22.4f, sy ? 151.6f : 32.4f, 2.3f, RIM);
        cv_round(27, 35, 181, 74, 5, LBL);           /* the label */
        for (int i = 0; i < 5; i++)                  /* the five tapes' stripes across its top */
            cv_rect(29, 36 + i * 3, 177, 2, STRIPE[i]);
        text_c(117, 52, &FONT_20, "The", INK);       /* ("The" over "Teyp Suite", larger, 2026-12-13) */
        text_c(117, 68, &FONT_31, "Teyp Suite", INK);
        cv_round(66, 117, 103, 31, 15, WIN);         /* the window, its two reels */
        for (int k = 0; k < 2; k++) {
            const float x = k ? 145.8f : 88.2f, y = 132.1f, rr = 11.3f;
            cv_dotf(x, y, k ? 16.7f : 21.2f, HUB);   /* (the tape wound on it) */
            cv_dotf(x, y, rr, LBL);
            for (int j = 0; j < 6; j++)
                cv_linef(x, y, x + rr * 0.7f * fm_sin_turns((float)j / 6.0f + 0.25f), y + rr * 0.7f * fm_sin_turns((float)j / 6.0f),
                         WIN, 2.0f);
        }
        {                                            /* the tape out of the window, in loops, down and off to the right */
            float qx = 0.0f, qy = 0.0f;
            for (int i = 0; i < 200; i++) {
                const float u = (float)i / 199.0f, t = u * 2.6f;   /* (t in turns: 5.2 pi) */
                const float x = 104.0f + 52.0f * t - 13.0f * fm_sin_turns(t),
                            y = 129.0f + 54.0f * u + 11.0f * fm_sin_turns(t + 0.25f) + 8.0f * fm_sin_turns(u * 3.0f / 6.2831853f);
                if (i)
                    cv_linef(qx, qy, x, y, HUB, 3.0f);
                qx = x, qy = y;
            }
        }
        cv_oy = base;                                /* (the shears and the light by the screen's rows) */
        sp_shear_rows(0, 136, kx, 120.0f, DARK);     /* (turned a little, counter-clockwise, as the photo) */
        sp_shear_cols(fm_sin_turns(th / 6.2831853f), DARK);
        sp_shear_rows(8, 128, kx, 120.0f, DARK);
        for (int32_t r = 8; r < 128; r++) {          /* the sun on the glass (a soft light over the upper left, its edge
                                                      * from the top at 150 to the bottom at 30, 24 px soft), the fade */
            uint16_t *p = cv_px + (uint32_t)r * cv_w;
            const int32_t y = r - base;
            for (int32_t x = 0; x < 240; x++) {
                const uint16_t c = swap16(p[x]);
                const float d = ((150.0f - (float)x) * 240.0f - (float)y * 120.0f) * (1.0f / 268.3f);
                float a = (d + 24.0f) * (1.0f / 48.0f), cr = (float)(c >> 11) * (255.0f / 31.0f),
                      cg = (float)(c >> 5 & 63u) * (255.0f / 63.0f), cb = (float)(c & 31u) * (255.0f / 31.0f);
                const int32_t bt = (int32_t)BAY[(y & 3) * 4 + (x & 3)] * 16 + 8;
                int32_t r5, g6, b5;
                if (a > 0.0f) {
                    a = (a > 1.0f ? 1.0f : a * a * (3.0f - 2.0f * a)) * 0.16f;
                    cr += (255.0f - cr) * a, cg += (250.0f - cg) * a, cb += (236.0f - cb) * a;
                }
                r5 = ((int32_t)(cr * lit) * 31 + bt) / 255, g6 = ((int32_t)(cg * lit) * 63 + bt) / 255,
                b5 = ((int32_t)(cb * lit) * 31 + bt) / 255;
                p[x] = swap16((uint16_t)((r5 > 31 ? 31 : r5) << 11 | (g6 > 63 ? 63 : g6) << 5 | (b5 > 31 ? 31 : b5)));
            }
        }
        cv_oy = 0;
        lcd_blit(0, (uint32_t)(band * 120), 240, 120, cv_px + 8u * cv_w);
    }
}
static void splash_draw(int look, int f)           /* (the cassette alone: the five older looks gone, 2026-12-18) */
{
    (void)look;
    splash_cassette(f);
}
/* app_splash runs early in the boot, before app_init, while the millisecond clock does not run yet (2026-11-25: the
 * waits there hung the boot): it only draws. The two seconds and the fade are the main loop's first frames
 * (splash_frame, app_frame), the clock running then */
void app_splash(void) { splash_draw(splash_look, 256); }
static int splash_frame(void)                        /* 1: the splash still has the screen */
{
    /* (the main loop's frames, timed by plat_ms; any key or button ends it at once. 2026-11-27: the first frame draws
     * the splash again (the boot's start may have drawn over it: it stood less than two seconds), the hold's two
     * seconds counted from then; the fade by the clock, SPLASH_FADE long (2026-12-13; 2026-11-27: every level drawn: timed by
     * the clock, a slow drawing skipped all but one or two and the fade was a jump) */
    static uint32_t t0;
    static uint8_t held0 = 1;
    uint32_t now = plat_ms();
    if (splash_done)
        return 0;
    if (!t0) {
        splash_draw(splash_look, 256);
        t0 = plat_ms() | 1u;
        return 1;
    }
    if (held0 && !plat_buttons() && !plat_keys())    /* (a key held from power-on does not skip: let go first) */
        held0 = 0;
    if (!held0 && (plat_buttons() || plat_keys()) && now - t0 < SPLASH_HOLD)
        t0 = now - SPLASH_HOLD;                      /* (a key: the fade at once, not the splash gone, 2026-12-13) */
    if (now - t0 >= SPLASH_HOLD) {                   /* (the fade: the rows go black, 60 steps of four, spread over the
                                                      * screen (97 is prime to 240: every row once); a row a cheap fill,
                                                      * not the cassette drawn again (~170 ms a level), 2026-12-14. Its own
                                                      * clock, at most 40 ms a frame: a slow frame (the boot's work) jumped
                                                      * past its end and the screen went black at once, the user
                                                      * 2026-12-14) */
        static uint32_t last, fp;
        static int done;
        int want;
        if (last)
            fp += now - last > 40u ? 40u : now - last;
        last = now | 1u;
        want = (int)(fp * 60u / SPLASH_FADE) * 4;
        for (; done < want && done < 240; done++)
            lcd_fill(0, (done * 97) % 240, 240, 1, 0);
        if (fp < SPLASH_FADE)
            return 1;
    } else
        return 1;
    lcd_fill(0, 0, 240, 240, 0);
    splash_done = 1;
    ui_redraw_all();
    return 0;
}

/* backup and restore over USB (fm1-base's backup.c): the slots and the presets as saved (The Teyp Suite saves when asked:
 * what is not saved stays so); no saving while a backup streams; a restore: everything from the flash again */
int app_backup_playing(void) { return seq.playing != 0; }
void app_backup_flush(void) {}
void app_backup_hold(int on) { store_held = (uint8_t)(on != 0); }
void app_backup_restored(void)
{
    memset(stored_known, 0, sizeof stored_known);  /* (what project.c knew of the flash is stale) */
    if (project_load(proj_slot) != 0)
        proj_slot = 0;
    presets_load();
    after_load();
    ui.dirty = 0;
}

#ifdef PLAT_HOST
#include "host.c"                                   /* the host simulator's part: The Teyp Suite's checks and commands */
#endif

/* the platform's own code after this (fm1-base's main_fm1.c) draws with its own fonts again */
#undef felucca_font_t
#undef FONT_12
#undef FONT_15
#undef FONT_15B
#undef FONT_23
#undef FONT_31
#undef cv_begin
#undef cv_line
#undef cv_text
#undef text_w
#undef draw_text_box
