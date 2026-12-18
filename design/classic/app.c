/* SPDX-License-Identifier: MPL-2.0 */
/* Allegro Suite on fm1-base: the app's unity build (compiled into fm1-base's device/unity.c after the platform, and into its
 * simulator host/plat_host.c) and the glue between fm1-base's contract (app.h) and Allegro Suite's parts: its drawing
 * (gfx_thetapesuite.c), the engine (engine.c; the DSP and the sequencer in dsp/ and seq/, their own -O2 units), the project
 * (project.c), the pages (pages.c), the input (ui.c), the user sample bank over USB (samples.c), and on the FM-1 its
 * platform extras (plat_thetapesuite.c: the second core, the profiler's clock, the supplies). */
#include "res.c"                                    /* the resource region's sections (fm1-base plat_res) */
#include "gfx_thetapesuite.c"
#include "engine.c"
#include "project.c"
#include "pages.c"
#include "ui.c"
#include "midicc.c"
#include "samples.c"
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

_Static_assert(OBJ_NOBJ == 24 && OBJ_PROJ0 == 2, "the store map lists every object (APP_STORE_MAP)");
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

/* the lights: Allegro Suite's (the unlit buttons glowing, keys dim, PLAY green or red) on fm1-base's plat_lights */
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
}

void app_render(int32_t *lr, uint32_t n, uint32_t gain_q12)
{
    uint32_t t0 = render_t0(), pct;
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    int wl;
    work_begin();                                   /* (the simulator's count of the block's work: host.c) */
#endif
    engine_render(lr, n, gain_q12);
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
void app_ui_init(void) { ui_init(); }               /* boot; again after an update that did not happen, a restore */
/* the USB MIDI host (Setup's USB PORT): what changed, said; a session's end releases the notes its keys held */
static void usb_host_poll(void)
{
    static const char *const MSG[][2] = {{0, 0}, {"USB MIDI HOST", "plug in a powered hub"}, {"USB", "to a computer"},
                                         {"USB MIDI", "connected"}, {"NO USB MIDI", "on that device"},
                                         {"NOT SUPPORTED", "a low-speed device"}, {"USB MIDI", "lost"}};
    int m = plat_usb_host_msg();
    if (plat_usb_lost())
        for (int t = 0; t < NTRK; t++)
            engine_keys_off(t);
    if (m > USBH_MSG_NONE && m <= USBH_MSG_LOST) {
        if (m == USBH_MSG_NOMIDI || m == USBH_MSG_LOW || m == USBH_MSG_LOST)
            say_no(MSG[m][0], MSG[m][1]);
        else
            say(MSG[m][0], MSG[m][1]);
    }
}
void app_frame(void)
{
    plat_usb_audio_full(proj.usb_full);             /* Setup's USB AUDIO: follows the knob, or full */
    usb_host_poll();
    ui_frame();
}
void app_input_only(void) { ui_input_only(); }
void app_say(const char *a, const char *b) { ui_say(a, b); }
void app_redraw(void) { ui_redraw(); }
int app_sysex(const uint8_t *p, uint32_t n) { return smp_frame(p, n); }

/* the name over a five-line staff: a treble clef (one line through points, half pixels about the G line's middle)
 * and four notes climbing, "SUITE" under it, in the default theme (pages.c THEMES[0]) */
void app_splash(void)
{
    static const int8_t CLEF[] = {4, 1, 5, 1, 5, 0, 5, -1, 4, -2, 3, -3, 2, -4, 1, -5, -1, -5, -2, -4, -4, -4, -5, -3, -7, -1, -7, 1, -8, 3, -8, 5, -7, 7, -6, 9, -4, 10, -2, 11, 1, 12, 3, 12, 6, 12, 9, 11, 11, 9, 13, 7, 14, 4, 15, 1, 15, -2, 14, -5, 12, -8, 10, -10, 7, -12, 4, -14, 0, -14, -4, -14, -8, -12, -5, -15, -3, -18, -1, -21, 1, -24, 3, -27, 5, -30, 7, -34, 8, -37, 8, -41, 9, -44, 9, -48, 8, -52, 6, -54, 4, -56, 2, -57, 0, -56, -2, -55, -3, -53, -4, -50, -4, -47, -4, -43, -3, -38, -3, -33, -2, -28, -2, -22, -1, -16, 0, -10, 1, -4, 1, 2, 2, 8, 3, 14, 3, 19, 4, 24, 4, 29, 3, 33, 2, 35, 0, 36, -3, 36, -5, 36, -7, 34, -7, 31};
    const theme_t *t = &THEMES[0];
    const uint16_t gold = t->ink[0];
    int32_t w;
    lcd_fill(0, 0, 240, 240, t->bg);
    cv_begin(240, 120, t->bg);
    w = text_w(&FONT_L, "Allegro");
    cv_text((240 - w) / 2, 0, &FONT_L, "Allegro", t->text);
    for (int i = 0; i < 5; i++)                      /* the staff, the G line second from the foot (y 70) */
        cv_rect(26, 52 + i * 6, 188, 1, t->dim);
    for (uint32_t i = 2; i + 1u < sizeof CLEF; i += 2)
        cv_linef(44.0f + (float)CLEF[i - 2] * 0.5f, 70.0f + (float)CLEF[i - 1] * 0.5f, 44.0f + (float)CLEF[i] * 0.5f,
                 70.0f + (float)CLEF[i + 1] * 0.5f, gold, 1.7f);
    cv_dotf(44.0f + (float)CLEF[sizeof CLEF - 2] * 0.5f, 70.0f + (float)CLEF[sizeof CLEF - 1] * 0.5f, 2.4f, gold);
    for (int i = 0; i < 4; i++) {                    /* G, B, D, F: on the lines, climbing */
        int32_t x = 90 + i * 30, y = 70 - i * 6;
        cv_round(x - 4, y - 3, 9, 7, 3, t->text);
        cv_rect(x + 4, y - 18, 1, 18, t->text);
    }
    w = text_w(&FONT_B, "S U I T E");
    cv_text((240 - w) / 2, 98, &FONT_B, "S U I T E", gold);
    cv_blit(0, 52);
    cv_begin(240, 20, t->bg);
    w = text_w(&FONT_S, "for composed music");
    cv_text((240 - w) / 2, 0, &FONT_S, "for composed music", t->dim);
    cv_blit(0, 186);
}

/* backup and restore over USB (fm1-base's backup.c): the slots and the presets as saved (Allegro Suite saves when asked:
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
#include "host.c"                                   /* the host simulator's part: Allegro Suite's checks and commands */
#endif

/* the platform's own code after this (fm1-base's main_fm1.c) draws with its own fonts again */
#undef felucca_font_t
#undef FONT_XS
#undef FONT_S
#undef FONT_B
#undef FONT_M
#undef FONT_L
#undef cv_begin
#undef cv_line
#undef cv_text
#undef text_w
#undef draw_text_box
