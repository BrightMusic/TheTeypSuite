/* SPDX-License-Identifier: MPL-2.0 */
/* The Teyp Suite's input: the panel's buttons, keys and encoders, what they do on each page (no screen reader: removed).
 * Part of the unity build, after pages.c; the host simulator includes it too. The gestures are the OP-XY
 * notebook's, with HOME as shift and a held step as "what is on it":
 *
 *   HOME   Arrange (again: Song); held: HOME + key = punch-in fx, + step + white key = a component (black
 *          key = its value), + REC undo, + PLAY redo, + SELECT tempo, + K1 fine tempo, + PRESETS scene,
 *          + white key on Arrange = the scene at the end of track 1's pattern, + black key on Mix = mute
 *   SEQ    Steps (page 2 Bar)      EDIT Engine (Play; a drum key's pages)   ENV Envelope (filter envelope)
 *   FX     Filter (Sends)          LFO  LFO (LFO 2)        ARP  Players (its page 2, hold)
 *   GLO    Mix, Master, Setup, Status
 *   PLAY   start (from the top: every track's step 1) / stop; REC + PLAY = live recording (stopped: waits for the
 *          first key; playing: keeps REC on)
 *   REC    held while playing: records while held; stopped: a tap arms step record
 *   SAVE   save (held + white key: a slot, or a user preset on the sound pages)
 *   SELECT the button's pages     ALGORITHM the track      PRESETS the page's item     K1-K4 the page's four */

static void tape_inst_keep(int trk);             /* (below: a sound chosen on Instrument goes to the tape's patch) */
static void sampler_sel(void);                   /* (sampler.c: SEL, DONE) */
static int sampler_on(void);
static int sampler_busy(void);                   /* (sampler.c: an upload or the sampler open: no presets saved) */
static void sp_msg(const char *a, const char *b, uint32_t flags);

static void say_as(const char *a, const char *b, uint32_t flags)
{
    uint32_t i;
    sp_msg(a, b, flags);
    if (ui.page == P_SOUND && !lst.open && !(flags & ANN_KEEP) && !sampler_on() &&
        !(a && (a[0] == 'A' || a[0] == 'S' || a[0] == 'O')))   /* (OCTAVE too, 2026-11-21) */   /* EDIT's Instrument: no message over its header (the engine, the
                                                  * preset, scramble: the page shows them), but what went wrong (say_no),
                                                  * the sampler's, ADDED TO FAVORITES, SAMPLE ...; spoken still */
        return;
    for (i = 0; i < sizeof ui.msg[0] - 1u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < sizeof ui.msg[1] - 1u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    upcase(ui.msg[0]);
    upcase(ui.msg[1]);
    ui.msg_until = plat_ms() + 1300u;
    ui.msg_no = 0;
    ui.msg_tool = say_tool;                      /* (a tape tool's: its picture, not the mark) */
    say_tool = 0;
    {
        static const char *const DONE[] = {"SAVED", "CLEARED", "COPIED", "PASTED", "ROTATED", "DUPLICATED", "RECORDED",
                                           "LOCKS CLEARED", "NEW SONG", "LOADED", "SCRAMBLED",
                                           "RESET", "INSERTED", "DELETED", "NEW FAVORITE", "ALL NOTES OFF", "REMOVED", "WOVEN"};
        const char *m = ui.msg[0];
        ui.msg_kind = AL_INFO;
        if (m[0] == 'U' && m[1] == 'N' && m[2] == 'D' && m[3] == 'O')
            ui.msg_kind = AL_UNDO;
        else if (m[0] == 'R' && m[1] == 'E' && m[2] == 'D' && m[3] == 'O')
            ui.msg_kind = AL_REDO;
        else
            for (uint32_t k = 0; k < sizeof DONE / sizeof DONE[0]; k++) {
                const char *p = DONE[k], *q = m;
                while (*p && *p == *q)
                    p++, q++;
                if (!*p) {
                    ui.msg_kind = AL_DONE;
                    break;
                }
            }
    }
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (!LARGE && 8 + text_w(&FONT_15B, ui.msg[0]) + 8 + text_w(&FONT_15B, ui.msg[1]) > 232) {   /* (large type: the
                                                     * header's own check, pages.c hdr_cut) */
        printf("  FAIL message too wide for the header: %s %s\n", ui.msg[0], ui.msg[1]);
        msg_too_wide++;
    }
#endif
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
static void say_no(const char *a, const char *b)
{
    say_as(a, b, ANN_NOW | ANN_KEEP);
    ui.msg_no = 1;
    ui.msg_until = plat_ms() + 2000u;
}
void ui_say(const char *a, const char *b) { say(a, b); }
const char *ui_page_name(void) { return page_name_of(ui.page, sel_trk()); }   /* (the header's: a kit's Key, Sends ...) */

#define SONG_REP_DEF 4                           /* a song's first slot: four bars */
/* the encoders as the UI takes them (2026-11-20): SELECT and PRESETS swapped everywhere: the knob marked SELECT picks
 * presets and sounds, the one marked PRESETS turns the pages, moves the head, scrolls the lists (pages.c bot_part
 * names them so in the hints) */
static int32_t ui_enc(int i)
{
    return plat_enc(i == EN_SELECT ? EN_ALGO : i == EN_ALGO ? EN_PRESET : i == EN_PRESET ? EN_SELECT : i);   /* (and
                                                  * PRESETS with ALGORITHM, 2026-11-20: the knob marked ALGO turns the
                                                  * pages, PRESETS picks the track, SELECT the presets) */
}
static void mark_dirty(void)
{
    ui.dirty = 1;
    ui.act_t = plat_ms();
}
int ui_dirty(void) { return ui.dirty; }
int ui_asking(void) { return ui.ask; }

static uint8_t accel_off;
#ifdef PLAT_HOST
#define ACCEL_OFF (accel_off || plat_host_exact)  /* the simulator's "spin": exactly the steps given */
#else
#define ACCEL_OFF accel_off
#endif
static int32_t accel(int role, int32_t s)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a || ACCEL_OFF)
        return s;
    if (a > 1)
        dt /= a;
    m = dt < 15u ? 4u : dt < 30u ? 3u : dt < 50u ? 2u : 1u;   /* (milder, 2026-11-20: 6, 4, 2 to 60 ms) */
    return s * (int32_t)m;
}
static void touch(int k)
{
    ui.touched = (int8_t)k;
    ui.touch_until = plat_ms() + 900u;
}
static int ordinal(const uint8_t *t, int n, int k)
{
    for (int i = 0; i < n; i++)
        if (t[i] == k)
            return i;
    return -1;
}
static int key_note(int k) { return KEY_BASE + k + key_oct() * 12; }
/* a drum track's keys: the 11 keys on the black keys, and on the first 11 white keys (a key is note 1..11, as the
 * steps hold it); 0: a white key past them, which plays nothing */
static int key_sound(int k)                      /* a kit's key: white 1-11 (the black ones nothing since 2026-11-28) */
{
    int b = ordinal(WHITE_K, 16, k);
    return b >= 0 && b < DL_NSOUND ? b + 1 : 0;  /* (white keys 12-16: none; no sound on two keys) */
}

/* ---------------------------------------------------- the engine glue --- */
static void apply_brain(void)
{
    const uint8_t *p = proj.trk[AUX_BRAIN].par;
    uint16_t route = 0;
    seq.brain_src = p[TP_E1] % 9u;
    seq.brain_key = p[TP_E2] % 12u;
    seq.brain_scale = p[TP_E3] % NBS;
    seq.brain_link = p[TP_E4] % 9u;
    for (int t = 0; t < NTRK; t++)
        if (proj.trk[t].par[TP_BRAIN] % NBM && t + 1 != seq.brain_src)
            route |= (uint16_t)(1u << t);
    seq.brain_route = route;
    pats.scene[cur_scene()].brain_key = seq.brain_key;
    pats.scene[cur_scene()].brain_scale = seq.brain_scale;
}
static void apply_fx(int trk)
{
    const uint8_t *p = proj.trk[trk].par;    /* the engine's layout: TP_ENGINE the effect, E1..E4 its knobs,
                                              * FENV the high-pass, CUT the low-pass, X1 the delay's PING WIDTH
                                              * (SEND2: the feed, by engine_set) */
    engine_fx(trk - AUX_FX1, p[TP_ENGINE] % NFXPICK, p + TP_E1, p[TP_FENV], p[TP_CUT], p[TP_FX_WIDTH]);
}
static void apply_aux(int trk)
{
    if (trk == AUX_BRAIN)
        apply_brain();
    else if (is_fx(trk))
        apply_fx(trk);
}
static void undo_sound(int trk);
static void undo_sounds(int first, int n);
static void undo_master(void);
static void undo_arr(void);
static void cc_in_drain(void);                    /* midicc.c: MIDI in's CCs, Program Changes, scene notes */
static void cc_out_param(int trk, int p);         /* midicc.c: a parameter changed (sent when by hand, CC OUT on) */
static void cc_out_master(int m);
static void cc_out_scene(int n);                  /* midicc.c: the scene playing changed */
static uint8_t cc_hand;                           /* (midicc.c's: knob() and list_change() running) */
static void sound_reset(uint8_t *par, int engine)   /* the engine's defaults; MIDI OUT stays (routing, not sound) */
{
    int out = par[TP_CHAN];
    sound_default(par, engine);
    par[TP_CHAN] = (uint8_t)out;
}
/* a user sample's own settings (R22) and the user kits (R25): changed here, saved by themselves 10 s (2 s until
 * 2026-11-27, the user) after the last
 * change, with the presets (project.c presets_save), whatever the song */
static uint32_t uset_t;
static uint8_t uset_dirty;
static void uset_touch(void)
{
    uset_dirty = 1;
    uset_t = plat_ms();
}
static void uset_service(void)
{
    static int grp = -1;                         /* (a menu left, EDIT to ENV say: saved at once, 2026-11-27, the user) */
    const int g = page_group(ui.page), left = grp >= 0 && g != grp;
    static uint8_t dev_was[sizeof dev], dev_ok;  /* (the device's settings: changed, saved as the samples' are, beside
                                                  * them; not the project's, 2026-11-28) */
    grp = g;
    project_device_get();
    if (dev_ok && memcmp(dev_was, &dev, sizeof dev))
        uset_touch();
    memcpy(dev_was, &dev, sizeof dev);
    dev_ok = 1;
    if (uset_dirty && (left || plat_ms() - uset_t >= 10000u) && !sampler_busy() && !eng_voices) {   /* (not while
                                                  * something sounds: the flash's write stalls it, a long sample
                                                  * broke off, the user 2026-12-18) */
        uset_dirty = 0;
        if (presets_save() != 0 || sset_save() != 0)   /* (the user kits; every sample's settings: OBJ_SSET) */
            say_no("NOT SAVED", "flash error");
    }
}
static void uset_init(int u, const smp_t *sm, const uint8_t *par)   /* a slot's settings begun: the track's, its root */
{
    if (smp_uset[u][US_ROOT])
        return;
    for (int k = 1; k < US_PT; k++)
        smp_uset[u][k] = par[USET_P[k]];
    smp_uset[u][US_ROOT] = (uint8_t)(sm && sm->root ? sm->root : 60);
    {                                            /* (a sample kit's key's filter, 2026-11-27: the track's as it is) */
        const int ft = par[TP_FTYPE] % NFT;
        smp_uset[u][US_LC] = par[TP_LOCUT];
        smp_uset[u][US_HC] = (uint8_t)(ft == FT_LP24 || ft == FT_LP12 || ft == FT_LADDER ? 127 - par[TP_CUT] : 0);
    }
}
static void uset_follow(int trk, int p)          /* (set_tp: a knob turned on a sample track) */
{
    uint8_t *par = proj.trk[trk].par;
    int u = uslot_of(trk);
    if (u < 0)
        return;
    if (p == TP_E1) {                            /* another sample picked: its own settings onto the track */
        if (uset_onto(par))
            engine_set_all(trk);
        return;
    }
    for (int k = 1; k < US_PT; k++)
        if (USET_P[k] == p) {
            uset_init(u, smp_get(par[TP_E1]), par);
            smp_uset[u][k] = par[p];
            uset_touch();
            return;
        }
}
static void set_tp(int trk, int p, int v);
static void seq_off(int t);                      /* (below: the step sequencer off) */
/* recording: a tape's knob move onto the tape (the filter card's, its type: as the generic knobs, 2026-11-26) */
static void rec_tp(int trk, int p)
{
    if (seq.rec && playing() && trk < TAPE_N && p >= 0 && p < NTP)
        seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
}
static void set_tp(int trk, int p, int v)
{
    uint8_t *par = proj.trk[trk].par;
    int was_rand;
    if (p < 0 || p >= NTP)
        return;
    if (p == TP_PORTA && !is_aux(trk) && par[TP_VMODE] % 3 == VM_POLY)
        v = 0;                                   /* (poly: no portamento, its card greyed, 2026-11-27) */
    if (p == TP_PLAYER && v == PL_ARP && par[p] != PL_ARP)   /* (the arp on: the sequencer off, 2026-11-26) */
        seq_off(trk);
    if (!is_aux(trk)) {
        const tp_info_t *in = tp_info_par(p, par);
        if (is_drum(trk) && tp_is_dkey(p) && (p - TP_DRUM0) % DP_N == DP_MODEL && v != par[p]) {   /* (the sample
                                                  * model, the 909 cymbals: passed, 2026-12-18) */
            const int dir = v > par[p] ? 1 : -1;
            while (v >= 0 && v < NDM && dm_hidden(v))
                v += dir;
            if (v < 0 || v >= NDM)
                return;
        }
        if (in->kind == PK_SAMPLE && smp_gone(v))   /* (the breaks' empty places: passed, 2026-11-20) */
            v = v > par[p] ? SMP_BREAK + 4 : SMP_BREAK - 1;
        v = clampi(v, in->lo, in->hi);
    } else
        v = clampi(v, 0, 127);
    if (par[p] == v)
        return;
    undo_sound(trk);
    if (trk < NTRK && !is_aux(trk) && (p < NTP_SOUND || (p >= TP_DRUM0 && p < TP_O2FINE) || p == TP_O2FINE ||
                                       p == TP_LOCUT))
        mark_edited(trk);      /* (any change to the sound: "edited", the heart, 2026-11-27) */
    if (p == TP_VMODE && v == VM_POLY && !is_aux(trk))
        par[TP_PORTA] = 0;                       /* (poly: the portamento to 0 ms) */
    was_rand = !is_aux(trk) && !is_drum(trk) && par[TP_PLAYER] % NPL == PL_RAND;
    if (p == TP_LTYPE && !is_aux(trk)) {         /* another LFO type: a knob that means the same there keeps its
                                                  * value (wave and drift share speed, amount, dest, param); one
                                                  * that means another thing starts from its default */
        static const uint8_t LQ[5] = {TP_LSPEED, TP_LAMT, TP_LDEST, TP_LX, TP_LX2};
        const char *was[5];
        for (int i = 0; i < 5; i++)
            was[i] = tp_info_par(LQ[i], par)->name;
        par[p] = (uint8_t)v;
        engine_set(trk, p, v);
        for (int i = 0; i < 5; i++) {
            const tp_info_t *in = tp_info_par(LQ[i], par);
            if (!s_eq(was[i], in->name) || par[LQ[i]] < in->lo || par[LQ[i]] > in->hi)
                par[LQ[i]] = in->def;
            engine_set(trk, LQ[i], par[LQ[i]]);
        }
        mark_dirty();
        return;
    }
    par[p] = (uint8_t)v;
    if (is_drum(trk) && tp_is_dkey(p) && (p - TP_DRUM0) % DP_N == DP_MODEL) {   /* another model on a key: its
                                                                                * own knobs from its defaults */
        int key = (p - TP_DRUM0) / DP_N;
        engine_set(trk, p, v);
        for (int k = 0; k < 4; k++) {
            par[TP_DRUM(key, DP_K1 + k)] = DM_DEFAULT[v % NDM][k];
            engine_set(trk, TP_DRUM(key, DP_K1 + k), par[TP_DRUM(key, DP_K1 + k)]);
            par[TP_DRUMX(key, k)] = DM_DEFAULT2[v % NDM][k];   /* (knobs 5..8: a model's with eight; else 0) */
            engine_set(trk, TP_DRUMX(key, k), par[TP_DRUMX(key, k)]);
        }
        mark_dirty();
        return;
    }
    if (p == TP_ENGINE && !is_aux(trk)) {
        sound_reset(par, v);
        memset(proj.trk[trk].name, 0, NAME_LEN);
        engine_set_all(trk);
        tape_inst_keep(trk);
        {                                        /* a kit has a page more under ENV: off it, back to the first */
            int g = page_group(ui.page);
            if (grp_index(ui.page) < 0)
                ui.page = (uint8_t)grp_page(g, 0);
        }
    } else
        engine_set(trk, p, v);
    if (p == TP_PLAYER && !is_aux(trk) && !is_drum(trk) && v == PL_RAND) {
        static const uint8_t SD[8] = {64, 32, 32, 0, 0, 16, 0, 0};   /* note, pitch, rhythm, oct down, time, length, vel, gate */
        for (int i = 0; i < 8; i++) {                                /* a new random track makes a phrase at once */
            par[TP_P1 + i] = SD[i];
            engine_set(trk, TP_P1 + i, SD[i]);
        }
        par[TP_RUP] = 0;                                             /* (oct up) */
        engine_set(trk, TP_RUP, 0);
    }
    if (was_rand && (is_drum(trk) || par[TP_PLAYER] % NPL != PL_RAND))
        lane_pool_free(pats.lane, trk);              /* (another player, or an engine without one) */
    if (is_aux(trk))
        apply_aux(trk);
    if (p == TP_BRAIN)
        apply_brain();
    if (!is_aux(trk))
        uset_follow(trk, p);
    cc_out_param(trk, p);
    mark_dirty();
}
static void set_tempo_x10(int x10)
{
    x10 = clampi(x10, 400, 2200);
    tap_over = 0;
    proj.tempo_x10 = (uint16_t)x10;
    engine_tempo(x10);
    mark_dirty();
}
static void set_groove_type(int g)
{
    proj.groove = (uint8_t)clampi(g, 0, NGROOVE - 1);
    engine_groove(proj.groove);
    mark_dirty();
}
static void kit_sound_mute(int trk, int snd)     /* kit track trk's sound muted or back in the scene playing */
{
    int k = kit_slot(trk);
    uint16_t m;
    if (k < 0) {
        say_no("NO SOUND MUTES", "the first four kits only");
        return;
    }
    m = (uint16_t)(seq.kmute[k] ^ (1u << snd));
    seq.kmute[k] = m;
    pats.scene[cur_scene()].kmute[k] = m;
    mark_dirty();
    say(m >> snd & 1u ? "MUTED" : "UNMUTED", DL_SOUND_NAME[snd]);
}
static void solo_end(void);
static void set_mute(int trk, int on)
{
    uint16_t m;
    if (ui.solo_lat) {                           /* a mute changed: a double tap's solo ends first */
        ui.solo_lat = 0;
        solo_end();
    }
    m = seq.mute;
    if (on)
        m |= (uint16_t)(1u << trk);
    else
        m &= (uint16_t)~(1u << trk);
    seq.mute = m;
    pats.scene[cur_scene()].mute = m;
    mark_dirty();
}
/* a preset is the sound (its sends too); the track's level and pan stay its own */
static void load_preset(int trk, const preset_t *pr)
{
    uint8_t *par = proj.trk[trk].par;
    undo_sound(trk);
    memcpy(par, pr->par, NTP_SOUND);
    par[TP_O2FINE] = 64;                         /* (the factory presets: no fine tune) */
    if (pr >= PRESETS && pr < PRESETS + NPRESETS)   /* (a factory preset: no FX sends, 2026-12-04; a favorite keeps
                                                  * its own) */
        par[TP_SEND1] = par[TP_SEND2] = 0;
    for (int i = 0, end = 0; i < NAME_LEN; i++) {  /* (not past the name's end: a factory name is a short literal; a
                                                  * longer one cut at NAME_LEN - 1, 2026-11-27) */
        end = end || !pr->name[i] || i == NAME_LEN - 1;
        proj.trk[trk].name[i] = end ? 0 : pr->name[i];
    }
    engine_set_all(trk);
    tape_inst_keep(trk);
    mark_dirty();
}
static int presets_all(void) { return NPRESETS + NUSER_PRESETS; }
static int preset_engine(int i)                  /* a preset's engine (a user slot never saved: -1) */
{
    if (i < NPRESETS)
        return PRESETS[i].par[TP_ENGINE];
    i -= NPRESETS;
    return user_presets[i].name[0] ? user_presets[i].engine : -1;
}
static int name_is(const char *a, const char *b) /* two preset names (NAME_LEN, maybe unterminated; b a tape's: a
                                                  * long factory name cut at NAME_LEN - 1 matches, 2026-11-27) */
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
static int preset_apply(int trk, int i);
/* PRESETS: the next sound of the track's own engine (its factory presets, then the user presets saved from it);
 * the message says what it is for and where: "PAD 3/16 MUSLIN PAD" (a user preset: "PRESET 17/18") */
static void preset_step(int trk, int d)
{
    int eng = proj.trk[trk].par[TP_ENGINE], n = 0, at = -1, i, to, all;
    char a[16], b[24];
    for (i = 0; i < presets_all(); i++)          /* where it is: the factory preset of its name first, else the one
                                                  * picked last (a user preset; the name renamed) */
        if (preset_engine(i) == eng) {
            if (at < 0 && i < NPRESETS && name_is(PRESETS[i].name, proj.trk[trk].name))
                at = n;
            n++;
        }
    if (at < 0)
        for (i = 0, n = 0; i < presets_all(); i++)
            if (preset_engine(i) == eng) {
                if (at < 0 && i == ui.preset_i)
                    at = n;
                n++;
            }
    if (!n) {
        say_no("NO PRESETS", "for this engine");
        return;
    }
    all = n;
    to = at < 0 ? (d > 0 ? 0 : n - 1) : clampi(at + d, 0, n - 1);   /* (no way round: it stops at the first, the last) */
    for (i = 0, n = 0; i < presets_all(); i++)
        if (preset_engine(i) == eng && n++ == to)
            break;
    if (!(at >= 0 && to == at)) {                /* (at the first, the last: it stays, and says which it is) */
        preset_apply(trk, i);
        ui.preset_i = (uint16_t)i;
        ui.pick_preset = (uint16_t)(i < NPRESETS ? i : 0);
    }
    (void)a, (void)b, (void)all;                 /* (no message: Instrument shows the role and the name at its top) */
}
static int preset_apply(int trk, int i)
{
    if (i < NPRESETS) {
        load_preset(trk, &PRESETS[i]);
        return 1;
    }
    {
        int u = i - NPRESETS;
        if (!user_presets[u].name[0] && !user_presets[u].par[TP_E1])
            return 0;
        undo_sound(trk);
        memcpy(proj.trk[trk].par, user_presets[u].par, NTP_SOUND);
        proj.trk[trk].par[TP_ENGINE] = user_presets[u].engine;
        proj.trk[trk].par[TP_O2FINE] = user_presets[u].o2fine;
        memcpy(proj.trk[trk].name, user_presets[u].name, NAME_LEN);
        engine_set_all(trk);
        tape_inst_keep(trk);
        mark_dirty();
        return 1;
    }
}

/* ------------------------------------------------------------- undo --- */
#define UNDO_RUN_MS 1000u
#define UNDO_REC_MS 3000u
static void swap_bytes(void *a, void *b, size_t n)
{
    uint8_t *x = a, *y = b;
    while (n--) {
        uint8_t c = *x;
        *x++ = *y;
        *y++ = c;
    }
}
static int undo_run(int kind, int trk, int n, int pt, uint32_t ms)   /* 1: the stage there goes on (kept as it is) */
{
    uint32_t now = plat_ms();
    if (undo.valid && !undo.redo && undo.kind == kind && undo.trk == trk && undo.n == n && undo.pt == pt && now - undo.t < ms) {
        undo.t = now;
        return 1;
    }
    undo.kind = (uint8_t)kind;
    undo.trk = (uint8_t)trk;
    undo.n = (uint8_t)n;
    undo.pt = (uint8_t)pt;
    undo.valid = 1;
    undo.redo = 0;
    undo.t = now;
    return 0;
}
static int lanes_get(int trk, int pt, lane_t *out, int max)   /* a pattern's lanes: how many (-1: more than max) */
{
    int n = 0;
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt) {
            if (n < max)
                out[n] = pats.lane[k];
            n++;
        }
    return n > max ? -1 : n;
}
static void lanes_set(int trk, int pt, const lane_t *src, int n)   /* a pattern's lanes become these */
{
    for (int k = 0; k < NLANE; k++)
        if (pats.lane[k].used && pats.lane[k].trk == trk && pats.lane[k].pat == pt) {
            int keep = 0;
            for (int i = 0; i < n; i++)
                keep |= src[i].param == pats.lane[k].param;
            if (!keep)
                lane_clear(pats.lane, k);
        }
    for (int i = 0; i < n; i++) {
        int k = lane_alloc(pats.lane, trk, pt, src[i].param);
        if (k >= 0)
            memcpy(pats.lane[k].val, src[i].val, NSTEP);
    }
}
static void undo_sounds(int first, int n)         /* tracks first.. (n of them) before a change to their sound */
{
    if (seq.rec || seq.rec_wait || undo_run(U_SOUND, first, n, 0, UNDO_RUN_MS))
        return;
    for (int i = 0; i < n; i++)
        undo.u.s[i] = proj.trk[first + i];
}
static void undo_sound(int trk) { undo_sounds(trk, 1); }
static void undo_master(void)
{
    if (undo_run(U_MASTER, 0, 0, 0, UNDO_RUN_MS))
        return;
    memcpy(undo.u.master, proj.master, NMS);
}
static void undo_arr(void)                        /* before a change to the song, the scenes or the weave */
{
    if (undo_run(U_ARR, 0, 0, 0, UNDO_RUN_MS))
        return;
    undo.u.a.song = pats.song;
    memcpy(undo.u.a.scene, pats.scene, sizeof pats.scene);
}
static void tape_undo_take_do(void);
static void do_undo(int redo)
{
    char t[24];
    if (!redo && tape_take) {                    /* the tape's last take first */
        tape_undo_take_do();
        return;
    }
    if (!undo.valid || (redo && !undo.redo) || (!redo && undo.redo)) {
        say_no(redo ? "NOTHING TO REDO" : "NOTHING TO UNDO", 0);
        return;
    }
    switch (undo.kind) {
    case U_PAT: {
        tpat_t tmp = pats.pat[undo.trk][undo.pt];
        pats.pat[undo.trk][undo.pt] = undo.u.p.pat;
        undo.u.p.pat = tmp;
        if (undo.nl != 0xFFu) {
            lane_t cur[UNDO_LANES];
            int cn = lanes_get(undo.trk, undo.pt, cur, UNDO_LANES);
            if (cn >= 0) {
                lanes_set(undo.trk, undo.pt, undo.u.p.lane, undo.nl);
                memcpy(undo.u.p.lane, cur, (size_t)cn * sizeof cur[0]);
                undo.nl = (uint8_t)cn;
            }
        }
        num_s((uint32_t)undo.pt + 1u, s_cat(s_cat(t, TRACK_NAME[undo.trk]), " P"));
        break;
    }
    case U_SOUND:
        for (int i = 0; i < undo.n; i++) {
            int tr = undo.trk + i;
            swap_bytes(&proj.trk[tr], &undo.u.s[i], sizeof proj.trk[0]);
            engine_set_all(tr);
            if (is_aux(tr))
                apply_aux(tr);
        }
        apply_brain();
        if (grp_index(ui.page) < 0)              /* (a kit has a page more under ENV: off it, back to the first) */
            ui.page = (uint8_t)grp_page(page_group(ui.page), 0);
        if (undo.n > 1)
            s_cat(s_cat(s_cat(t, TRACK_NAME[undo.trk]), " to "), TRACK_NAME[undo.trk + undo.n - 1]);
        else
            s_cat(s_cat(t, TRACK_NAME[undo.trk]), " sound");
        break;
    case U_MASTER:
        swap_bytes(proj.master, undo.u.master, NMS);
        for (int m = 0; m < NMS; m++)
            engine_master(m, proj.master[m]);
        s_cat(t, "master");
        break;
    default: {
        scene_t live = pats.scene[cur_scene()];
        swap_bytes(&pats.song, &undo.u.a.song, sizeof pats.song);
        swap_bytes(pats.scene, undo.u.a.scene, sizeof pats.scene);
        {                                        /* the scene playing keeps its patterns and mutes: they are live */
            scene_t *c = &pats.scene[cur_scene()];
            memcpy(c->pat, live.pat, sizeof c->pat);
            c->mute = live.mute;
            c->used = 1;
            c->brain_key = live.brain_key;
            c->brain_scale = live.brain_scale;
            c->brain_deg = live.brain_deg;
        }
        if (ui.name_slot > pats.song.len)
            ui.name_slot = pats.song.len;
        s_cat(t, "song and scenes");
        break;
    }
    }
    undo.redo = (uint8_t)!redo;
    undo.t = 0;
    mark_dirty();
    say(redo ? "REDO" : "UNDO", t);
}

/* --------------------------------------------------------------- the tape --- */
/* (seq/tape.h) The tools: SEQ tapped (it stays on until SEQ again) or held, then the white keys 1-9; also the Tape
 * page's SEL list. LIFT and ERASE take the loop when it is on, else the piece the playhead is in (between the track's
 * cuts); DROP puts the clipboard down at the playhead's bar (over what is there); SPLIT cuts the track at the bar line
 * nearest the playhead; JOIN takes away the cut under the playhead, else the piece's right one, then (again) its left
 * one, however far. HOME held with the tools: SPLIT, JOIN, LIFT and DROP on all six tracks at once. INSERT (white 8)
 * puts an empty bar in at the head on every track; MEMO (white 9) the bookmark. The black keys 1-6: a tap mutes the
 * track, a double tap solos it. All on bar lines. An edit locks the audio interrupt out (it reads the tape) for its
 * length. */
static void ask(const char *q, void (*yes)(void));
static int tape_trk(void) { int t = inst_trk(); return t >= 0 && t < TAPE_N ? t : 0; }
static int tape_bar(void) { return (int)(tape_now() / TAPE_TPB); }
static int tape_line(void) { return (int)((tape_now() + TAPE_TPB / 2u) / TAPE_TPB); }   /* the bar line nearest */
static void tape_bars_text(int trk, int a, int b, char *t)   /* "T1 bars 3-6", "T1 bar 3", "all bars 3-6" */
{
    char *e = s_cat(s_cat(t, trk < 0 ? "all" : TRACK_NAME[trk]), b - a > 1 ? " bars " : " bar ");
    e = num_s((uint32_t)a + 1u, e);
    if (b - a > 1)
        num_s((uint32_t)b, s_cat(e, "-"));
}
static int tape_range_of(int trk, int *a, int *b, int loop)   /* ERASE's: the loop (1), else the piece (0); LIFT's
                                                  * (loop 0): the piece, the loop or not (2026-11-18); trk < 0: the
                                                  * tracks' common piece */
{
    if (loop && pats.tape.loop_on) {
        *a = pats.tape.loop_in;
        *b = pats.tape.loop_out;
        return 1;
    }
    {   /* the head on a cut (its nearest bar line one): the piece to the right of it (2026-11-16) */
        int bar = tape_bar(), line = tape_line(), on = 0;
        if (line > 0 && line < TAPE_BARS)
            for (int k = 0; k < TAPE_N; k++)
                on |= (trk < 0 || k == trk) && tape_cut_has(&pats.tape, k, line);
        if (on)
            bar = line;
        if (trk < 0) {
            tape_piece_all(&pats.tape, bar, a, b);
            scene_scan();                        /* (ALL: the scene there, a cut on one tape alone not its end; the
                                                  * user 2026-12-18) */
            if (scene_at(bar) >= 0)
                *a = sc_a[scene_at(bar)], *b = sc_b[scene_at(bar)];
        } else
            tape_piece(&pats.tape, trk, bar, a, b);
    }
    return 0;
}
static int tape_range(int trk, int *a, int *b) { return tape_range_of(trk, a, b, 1); }
static void tape_edited(void)
{
    seq_tape_edited(&seq);
    mark_dirty();
}
/* ---- the tape's patches (seq/tape.h): each note keeps the sound it was recorded with, and the track's sound changes to
 * it as the note plays (a piano in bar 1, an organ in bar 2). A take's notes get the track's sound as the take began
 * (or as a preset changed it since: engine_set_all): its knob moves are the tape's own (TEV_CC). A kit's notes: none */
static void patch_of(int t, uint8_t *h)          /* track t's sound as a patch's bytes */
{
    const uint8_t *par = proj.trk[t].par;
    for (int i = 0; i < TAPE_PATCH_LEN; i++)
        h[i] = 0;
    h[0] = 1;
    for (int i = 0; i < NTP_SOUND; i++)
        h[PATCH_SND + i] = par[i];
    h[PATCH_FINE] = par[TP_O2FINE];
    for (int i = 0; i < NAME_LEN; i++)
        h[PATCH_NAME + i] = (uint8_t)proj.trk[t].name[i];
}
static int rec_on(int t) { return seq.rec && playing() && t == seq.rec_target; }
/* recording: the patch the take's notes on its track get (found as the take starts, again after a preset) */
static void tape_drain_patch(void)
{
    tape_rt_t *r = seq.tp;
    int t = seq.rec_target, p;
    uint8_t h[TAPE_PATCH_LEN];
    uint32_t f;
    if (!r || t >= TAPE_N || r->prec[t] || is_drum(t) || !(seq.rec && playing()))
        return;
    patch_of(t, h);
    f = plat_lock();
    p = tape_patch_add(&pats.tape, t, h, &tape_clip);
    r->prec[t] = (uint8_t)(p ? p : 0xFF);
    r->pcur[t] = (uint8_t)p;                     /* (the track's sound is that patch now) */
    plat_unlock(f);
    if (!p)
        say_no("7 SOUNDS ON A TRACK", "this one: the track's");
}
static int tape_drain(void)                      /* every recorded note onto the tape (an undo's, a take's end) */
{
    tape_drain_patch();
    return seq_tape_drain(&seq);
}
static int tape_drain_frame(void)                /* each frame: recording while it plays, the take's notes wait in RAM
                                                  * (they are not played in the take anyway, seq.c tp_note_on), the
                                                  * queue half full: two a frame; else all (2026-11-28, against a
                                                  * recorded chord's crackle: the lock the tape's insert takes) */
{
    const tape_rt_t *r = seq.tp;
    const int queued = r ? (int)((r->qw - r->qr + TP_Q) % TP_Q) : 0;
    tape_drain_patch();
    (void)queued;                                /* (all at once again, 2026-11-28: waiting, they were missing from the
                                                  * piano roll till the take's end; not played in the take, they
                                                  * double no voices) */
    return seq_tape_drain(&seq);
}
/* each frame: a sound the tape changed shown as the track's (its knobs, its name); a sound turned by hand (not in a
 * take on it) kept in its patch, so its notes play it as turned from now on */
static void tape_patch_frame(void)
{
    tape_rt_t *r = seq.tp;
    uint8_t h[TAPE_PATCH_LEN];
    uint32_t f;
    int t, i, p, kept = 0;
    if (!r)
        return;
    f = plat_lock();
    for (t = 0; t < TAPE_N; t++) {
        uint8_t *q;
        p = r->pcur[t];
        if (!p || p > TAPE_NPATCH || is_drum(t) || (q = pats.tape.patch[t][p - 1])[0] != 1u)
            continue;
        if (r->pnew >> t & 1u) {
            uint8_t *par = proj.trk[t].par;
            for (i = 0; i < NTP_SOUND; i++)
                par[i] = q[PATCH_SND + i];
            par[TP_O2FINE] = q[PATCH_FINE];
            for (i = 0; i < NAME_LEN; i++)
                proj.trk[t].name[i] = (char)q[PATCH_NAME + i];
            continue;
        }
        if (rec_on(t))
            continue;
        patch_of(t, h);
        for (i = 0; i < TAPE_PATCH_LEN && h[i] == q[i]; i++)
            ;
        if (i < TAPE_PATCH_LEN) {
            for (i = 0; i < TAPE_PATCH_LEN; i++)
                q[i] = h[i];
            kept = 1;
        }
    }
    r->pnew = 0;
    plat_unlock(f);
    if (kept)
        mark_dirty();
}
/* Instrument opened on a tape with paper (2026-11-19): the sound is the one of the note under the head (the last that
 * began at or before it; none: the first after), its patch kept (tape_inst_p): what is chosen there from now on is that
 * patch's sound, so every note recorded with it changes, notes of other sounds not */
static uint8_t tape_inst_p[TAPE_N];
static void tape_inst_follow(void)
{
    int t = inst_trk(), p = -1;
    uint32_t now = tape_now(), f;
    for (int k = 0; k < TAPE_N; k++)
        tape_inst_p[k] = 0;
    if (t < 0 || t >= TAPE_N || is_drum(t) || !seq.tp)
        return;
    for (uint32_t i = 0; i < pats.tape.n; i++) {
        const tev_t *e = &pats.tape.ev[i];
        if (tev_trk(e) != t || tev_cc(e))
            continue;
        if (tev_time(e) > now && p >= 0)
            break;
        p = tev_patch(e);
        if (tev_time(e) > now)
            break;
    }
    if (p < 1 || p > TAPE_NPATCH || pats.tape.patch[t][p - 1][0] != 1u)
        return;
    f = plat_lock();
    seq.tp->pcur[t] = (uint8_t)p;
    seq.tp->pnew |= (uint8_t)(1u << t);
    plat_unlock(f);
    tape_patch_frame();                          /* (the patch into the track's sound: its knobs, its name) */
    engine_set_all(t);
    seq.tp->pcur[t] = (uint8_t)p;                /* (engine_set_all forgot it: the sound is that patch) */
    tape_inst_p[t] = (uint8_t)p;
}
static void tape_inst_keep(int trk)              /* a sound chosen on Instrument: into the followed patch */
{
    if (trk >= 0 && trk < TAPE_N && tape_inst_p[trk] && seq.tp && ui.page == P_SOUND)
        seq.tp->pcur[trk] = tape_inst_p[trk];
}
static void tape_patch_forget(void)              /* the patches moved (a drop): the tracks' sounds none of them */
{
    if (seq.tp)
        for (int t = 0; t < TAPE_N; t++)
            seq.tp->pcur[t] = 0;
}
/* after a lift (2026-11-26): no cut left there that GLUE could not take, one with no notes of the track before it
 * or none after it (the empty canvas beside it); the paper the same without it. A joint between papers stays, a
 * dropped paper's start (R27) too */
static int tape_paper_sides(int k, int c)        /* paper (as drawn: notes or kept empty paper) before bar line c and
                                                  * after it, anywhere on the track (2026-12-13: was notes alone; empty
                                                  * paper's cuts could not be glued) */
{
    uint32_t ps[TP_NSEG], pe[TP_NSEG];
    const uint32_t at = (uint32_t)c * TAPE_TPB;
    int n = tape_paper_list(&pats.tape, k, ps, pe, TP_NSEG), before = 0, after = 0;
    for (int j = 0; j < n; j++) {
        if (ps[j] < at)
            before = 1;
        if (pe[j] > at)
            after = 1;
    }
    return before && after;
}
static int tape_bar_paper(int k, int bar)        /* paper (as drawn) on track k's bar (2026-12-14) */
{
    uint32_t ps[TP_NSEG], pe[TP_NSEG];
    const uint32_t a = (uint32_t)bar * TAPE_TPB;
    const int n = bar < 0 || bar >= TAPE_BARS ? 0 : tape_paper_list(&pats.tape, k, ps, pe, TP_NSEG);
    for (int j = 0; j < n; j++)
        if (ps[j] < a + TAPE_TPB && pe[j] > a)
            return 1;
    return 0;
}
static void tape_cut_tidy(int k, int a, int b)
{
    for (int c = a > 1 ? a : 1; c <= b && c < TAPE_BARS; c++)
        if (tape_cut_has(&pats.tape, k, c) && !tape_paper_sides(k, c))
            tape_cut_set(&pats.tape, k, c, 0);
}
static void tape_lift_do(int all)
{
    say_tool = 5;
    int trk = all ? -1 : tape_trk(), a, b, n;
    char t[24];
    uint32_t f;
    tape_range_of(trk, &a, &b, 0);             /* (the piece between the cuts, the loop on or not, 2026-11-18) */
    {                                            /* (only where its paper is: no empty bars before or after it,
                                                  * 2026-11-19) */
        uint32_t ps[TP_NSEG], pe[TP_NSEG];
        int lo = TAPE_BARS, hi = 0;
        for (int k = 0; k < TAPE_N; k++) {
            if (trk >= 0 && k != trk)
                continue;
            int n = tape_paper_list(&pats.tape, k, ps, pe, TP_NSEG);
            for (int j = 0; j < n; j++) {
                int pa = (int)(ps[j] / TAPE_TPB), pb = (int)((pe[j] + TAPE_TPB - 1u) / TAPE_TPB);
                if (pb <= a || pa >= b)
                    continue;
                if ((pa > a ? pa : a) < lo)
                    lo = pa > a ? pa : a;
                if ((pb < b ? pb : b) > hi)
                    hi = pb < b ? pb : b;
            }
        }
        if (lo < hi)
            a = lo, b = hi;
    }
    {                                            /* (its paper kept empty there: lifted too, dropped with it,
                                                  * 2026-12-13) */
        uint8_t pm = 0;
        for (int k = 0; k < TAPE_N; k++)
            if (all || k == trk)
                for (int q = a; q < b; q++)
                    if (tape_keep_has(&pats.tape, k, q))
                        pm |= (uint8_t)(1u << k);
        f = plat_lock();
        n = all ? tape_lift_all(&pats.tape, a, b, &tape_clip) : tape_lift(&pats.tape, trk, a, b, &tape_clip);
        if (n >= 0)
            tape_clip.rsv[0] = pm;
        if (n == 0 && pm)
            n = 1;                               /* (empty paper alone: lifted all the same) */
    }
    if (n > 0)
        for (int k = 0; k < TAPE_N; k++)
            if (all || k == trk) {
                for (int q = a; q < b; q++)          /* (lifted: no paper kept there, 2026-12-13; before the tidy,
                                                  * which asks the paper) */
                    tape_keep_set(&pats.tape, k, q, 0);
                tape_cut_tidy(k, a, b);
                if (a > 0 && b < TAPE_BARS) {        /* (paper drawn on over the hole, notes either side: cut it out,
                                                  * lifted paper is gone, 2026-12-18) */
                    uint32_t ps[TP_NSEG], pe[TP_NSEG];
                    const int np = tape_paper_list(&pats.tape, k, ps, pe, TP_NSEG);
                    for (int j = 0; j < np; j++)
                        if (ps[j] < (uint32_t)a * TAPE_TPB && pe[j] > (uint32_t)b * TAPE_TPB) {
                            tape_cut_set(&pats.tape, k, a, 1);
                            tape_cut_set(&pats.tape, k, b, 1);
                        }
                }
            }
    plat_unlock(f);
    if (n < 0) {
        say_no("TOO MUCH TO LIFT", "1024 notes max");
        return;
    }
    tape_edited();
    tape_bars_text(trk, a, b, t);
    if (n)
        say("LIFTED", 0);
    else
        say_no("NOTHING TO LIFT", 0);
}
static void tape_drop_do(void)                   /* (a clipboard lifted off all four drops onto all four) */
{
    say_tool = 6;
    int trk = tape_trk(), at = tape_line(), n;   /* (the bar line nearest the head: in a bar's second half the next
                                                  * bar, 2026-11-18) */
    uint32_t f;
    if (at >= TAPE_BARS)
        at = TAPE_BARS - 1;
    if (!tape_clip.bars) {
        say_no("NOTHING LIFTED", "tools: white 1 lifts");
        return;
    }
    int tp = -1;
    if (!tape_clip.all && !is_drum(trk)) {        /* (from another tape: only the notes, this tape's sound, 2026-11-19) */
        int from = -1;
        for (uint32_t i = 0; i < tape_clip.n && from < 0; i++)
            if (!tev_cc(&tape_clip.ev[i]))
                from = tev_trk(&tape_clip.ev[i]);
        if (from >= 0 && from != trk) {
            uint8_t h[TAPE_PATCH_LEN];
            patch_of(trk, h);
            f = plat_lock();
            tp = tape_patch_add(&pats.tape, trk, h, &tape_clip);
            plat_unlock(f);
        }
    }
    f = plat_lock();
    n = tape_drop(&pats.tape, trk, at, &tape_clip, tp);
    tape_patch_forget();
    plat_unlock(f);
    if (n < 0) {
        say_no("TAPE FULL", "erase or lift some");
        return;
    }
    for (int k = 0; k < TAPE_N; k++)               /* (dropped behind paper there: a cut between, 2026-11-25) */
        if ((tape_clip.all || k == trk) && at > 0) {
            uint32_t ps, pe;
            int before = 0;
            uint32_t le = 0;                     /* (the notes before it: where the last of them ends) */
            for (uint32_t i = 0; i < pats.tape.n; i++) {
                const tev_t *e = &pats.tape.ev[i];
                if (!tev_cc(e) && tev_trk(e) == k && tev_time(e) < (uint32_t)at * TAPE_TPB) {
                    before = 1;
                    if (tev_end(e) > le)
                        le = tev_end(e);
                }
            }
            if (before && tape_lane_span(&pats.tape, k, &ps, &pe)) {
                int eb = (int)((le + TAPE_TPB - 1u) / TAPE_TPB);
                while (eb > 0 && eb < at && tape_keep_has(&pats.tape, k, eb))
                    eb++;                        /* (its empty paper after the notes is still that paper: the cut
                                                  * behind it, none in it; up to the drop: none, 2026-12-18) */
                tape_cut_set(&pats.tape, k, at, 1);
                if (eb > 0 && eb < at)               /* (bars between: a cut where that paper ends too, so the empty
                                                      * bars stay bare, not that paper drawn on to the dropped one,
                                                      * 2026-12-02) */
                    tape_cut_set(&pats.tape, k, eb, 1);
            }
        }
    {                                            /* (its end a cut: the piece's paper as long as lifted, an empty last
                                                  * bar too, 2026-12-13) */
        const int end = at + (int)tape_clip.bars;
        if (end > 0 && end < TAPE_BARS)
            for (int k = 0; k < TAPE_N; k++)
                if (tape_clip.all || k == trk) {
                    int has = !tape_clip.all || (tape_clip.rsv[0] >> k & 1u);   /* (all: only the tapes with notes
                                                      * in it, or its empty paper) */
                    for (uint32_t i = 0; i < tape_clip.n && !has; i++)
                        has = !tev_cc(&tape_clip.ev[i]) && tev_trk(&tape_clip.ev[i]) == k;
                    if (has)
                        tape_cut_set(&pats.tape, k, end, 1);
                }
    }
    for (int k = 0; k < TAPE_N; k++)               /* (empty paper lifted: its paper here again, 2026-12-13) */
        if (tape_clip.all ? (tape_clip.rsv[0] >> k & 1u) : (k == trk && tape_clip.rsv[0])) {
            for (int q = at; q < at + (int)tape_clip.bars && q < TAPE_BARS; q++)
                tape_keep_set(&pats.tape, k, q, 1);
            if (at > 0)
                tape_cut_set(&pats.tape, k, at, 1);
        }
    tape_edited();
    say("DROPPED", 0);
}
static void tape_split_do(int all)
{
    say_tool = 3;
    int trk = tape_trk(), b = tape_line(), made = 0;
    char t[24];
    if (b <= 0 || b >= TAPE_BARS)                /* (the tape's start, its end: no cut, quietly, 2026-11-16) */
        return;
    int off = 0;
    for (int k = 0; k < TAPE_N; k++)
        if ((all || k == trk) && !tape_cut_has(&pats.tape, k, b)) {
            uint32_t ps[TP_NSEG], pe[TP_NSEG], at = (uint32_t)b * TAPE_TPB;
            int n = tape_paper_list(&pats.tape, k, ps, pe, TP_NSEG), in = 0;
            int pj = -1;
            for (int j = 0; j < n && !in; j++)   /* (where its paper is, as drawn: empty paper too; was its notes'
                                                  * span, which missed the paper after its last note, 2026-12-13) */
                if (at > ps[j] && at < pe[j])
                    in = 1, pj = j;
            if (!in) {
                off++;
                continue;
            }
            for (uint32_t q = ps[pj] / TAPE_TPB; q < (pe[pj] + TAPE_TPB - 1u) / TAPE_TPB; q++)
                tape_keep_set(&pats.tape, k, (int)q, 1);   /* (its paper stays, an empty side too, 2026-12-13) */
            tape_cut_set(&pats.tape, k, b, 1);
            made++;
        }
    if (!made && off) {
        say_no("NO TAPE HERE", 0);
        return;
    }
    (void)t;
    if (!made) {
        say("CUT", 0);                           /* (cut there already: just its name, 2026-11-18) */
        return;
    }
    mark_dirty();
    say("CUT", 0);
}
/* JOIN on a track (2026-11-21): only a joint, a cut with notes of the track on both sides of it (one at the
 * paper's end, nothing past it, is no joint: kept, its paper too); the one under the head first, else the joint
 * nearest the head (a tie: the right one). The cut taken, -1 none */
static int tape_joint(int k, int c)
{
    return c > 0 && c < TAPE_BARS && tape_cut_has(&pats.tape, k, c) && tape_paper_sides(k, c);   /* (paper, not notes:
                                                  * 2026-12-13) */
}
/* the empty piece beside joint c (2026-12-02): no note of the track starts between c and the next cut (or between
 * the cut before and c): GLUE takes those bars away, the pieces meet. Its first bar, *n its bars (0: none) */
static int tape_join_gap(int k, int c, int *n)
{
    int a = c, b = tape_cut_after(&pats.tape, k, c), i;
    *n = 0;
    for (int side = 0; side < 2; side++) {
        if (side)
            b = c, a = tape_cut_before(&pats.tape, k, c), a = a < 0 ? 0 : a;
        if (b <= a)
            continue;
        for (i = a; i < b && !tape_bar_has(&pats.tape, k, i) && !tape_keep_has(&pats.tape, k, i); i++)
            ;                                    /* (kept empty paper is paper, no gap: 2026-12-13) */
        if (i == b) {
            *n = b - a;
            return a;
        }
    }
    return c;
}
static int tape_join_pick(int k, int bar)        /* the joint GLUE takes on a track, -1 none */
{
    int line = tape_line();
    if (line > 0 && line < TAPE_BARS && tape_joint(k, line))
        return line;
    for (int d = 0; d < TAPE_BARS; d++) {
        int c = tape_joint(k, bar + 1 + d) ? bar + 1 + d : tape_joint(k, bar - d) ? bar - d : -1;
        if (c > 0)
            return c;
    }
    return -1;
}
static int tape_join_one(int k, int bar)
{
    int c = tape_join_pick(k, bar), n, g;
    if (c <= 0)
        return -1;
    g = tape_join_gap(k, c, &n);
    if (n > 0) {                                 /* (the empty piece between: its cuts gone too, the paper runs on
                                                  * through it; nothing moves, 2026-12-02) */
        tape_cut_set(&pats.tape, k, g, 0);
        tape_cut_set(&pats.tape, k, g + n, 0);
        for (int q = g; q < g + n; q++)          /* (its bars paper: between empty papers too, 2026-12-13) */
            tape_keep_set(&pats.tape, k, q, 1);
    }
    tape_cut_set(&pats.tape, k, c, 0);
    return c;
}
static void tape_join_do(int all)
{
    say_tool = 4;
    int trk = tape_trk(), bar = tape_bar(), took = -1;
    char t[24];
    for (int k = 0; k < TAPE_N; k++)
        if (all || k == trk) {
            int c = tape_join_one(k, bar);
            if (c > 0)
                took = c;
        }
    ui.join_left = 0;
    if (took < 0) {
        say_no("NOTHING TO GLUE", 0);
        return;
    }
    mark_dirty();
    num_s((uint32_t)took + 1u, s_cat(s_cat(t, all ? "all" : TRACK_NAME[trk]), " at bar "));
    say("GLUED", t);
}
static void tape_erase_bar_do(int all)           /* ERASE BAR (2026-11-18): the bar from the bar line nearest the head
                                                  * (its first half: this bar; its second: the next), the tape picked
                                                  * (ALL: every tape, 2026-12-14): its notes there gone, the ones after
                                                  * it a bar to the left */
{
    int at = tape_line(), trk = tape_trk();
    uint32_t f;
    if (at >= TAPE_BARS)
        return;
    f = plat_lock();
    for (int k = 0; k < TAPE_N; k++)
        if (all || k == trk)
            (void)tape_erase_bar_trk(&pats.tape, k, at);
    plat_unlock(f);
    tape_edited();
    say_tool = 7;
    say("BAR ERASED", 0);
}
static void tape_erase_do(void)
{
    say_tool = 7;
    int trk = tape_trk(), a, b, n;
    char t[24];
    uint32_t f;
    tape_range(trk, &a, &b);
    f = plat_lock();
    n = tape_erase(&pats.tape, trk, a, b);
    plat_unlock(f);
    tape_edited();
    tape_bars_text(trk, a, b, t);
    if (n)
        say("ERASED", t);
    else
        say_no("NOTHING TO ERASE", 0);
}
static void tape_loop_do(void)
{
    say_tool = 8;
    pats.tape.loop_on = (uint8_t)!pats.tape.loop_on;
    mark_dirty();
    say(pats.tape.loop_on ? "LOOP ON" : "LOOP OFF", 0);
}
static void tape_go(int b)                       /* the head to bar b; playing: at the next bar line */
{
    if (playing()) {
        tape_goto = (int16_t)b;
        seq_tape_jump(&seq, b);
    } else {
        pats.tape.head = (uint16_t)b;
        pats.tape.rsv0 = 0;
        mark_dirty();
    }
}
static int16_t tape_ins_at;
static uint8_t tape_ins_all;                     /* (NEW BAR on every tape: ALL, 2026-12-14) */
static uint8_t tu_in_tool;                       /* (tape_tool's edit going on: its UNDO kept around it) */
static void tape_edit_begin(void);
static void tape_edit_end(uint32_t crc0);
static void tu_region_bar(int bar, uint32_t m);
static void tape_insert_go(void)
{
    int b = tape_ins_at, trk = tape_trk();
    const int own = !tu_in_tool;                 /* (after its question: UNDO kept here, 2026-11-26) */
    uint32_t crc0 = 0;
    if (own) {
        crc0 = crc32_of((const uint8_t *)&pats.tape, (uint32_t)sizeof(tape_t));
        tu_region_bar(b, tape_ins_all ? 0x3Fu : 1u << trk);
        tape_edit_begin();
    }
    /* (2026-12-14, the user: in the example song a blank bar was sometimes a gap in the paper, sometimes a stretch of
     * empty paper before the notes. It cut the line, the cut moved on with the notes too: the new bar a piece of its
     * own, no notes, no paper; a track without paper there began its paper at the cut. Now no cut of its own: paper
     * beside it, the new bar empty paper of that piece; a cut there stays one, after it (paper on its left) or before
     * it) */
    for (int k = 0; k < TAPE_N; k++) {           /* (the tape picked; ALL: every tape, 2026-12-14) */
        if (!tape_ins_all && k != trk)
            continue;
        const int pl = tape_bar_paper(k, b - 1), pr = tape_bar_paper(k, b), cut = b > 0 && tape_cut_has(&pats.tape, k, b);
        uint32_t f = plat_lock();
        (void)tape_insert_bar_trk(&pats.tape, k, b);
        if (cut && b + 1 < TAPE_BARS)
            tape_cut_set(&pats.tape, k, pl ? b : b + 1, 0);
        if (pl || pr)
            tape_keep_set(&pats.tape, k, b, 1);
        plat_unlock(f);
    }
    if (own)
        tape_edit_end(crc0);
    tape_edited();
    say_tool = 9;
    say("NEW BAR", 0);
}
static void tape_insert_do(int all)              /* an empty bar at the head's bar (the tape picked; ALL: every tape);
                                                  * the last bar's notes fall off the tape's end: asked first */
{
    int last = 0;
    tape_ins_all = (uint8_t)(all != 0);
    tape_ins_at = (int16_t)tape_line();          /* (the bar line nearest the head: its bar's start or end; the tape
                                                  * picked alone, 2026-11-18) */
    if (tape_ins_at >= TAPE_BARS)
        return;
    for (int k = 0; k < TAPE_N; k++)
        if (all ? 1 : k == tape_trk())
            last |= tape_bar_has(&pats.tape, k, TAPE_BARS - 1);
    if (last)
        ask("LOSE BAR 256'S NOTES?", tape_insert_go);
    else
        tape_insert_go();
}
static void tape_memo_do(void)                   /* the bookmark: set here (wherever that is; one there before: moved) */
{
    say_tool = 10;
    tape_t *T = &pats.tape;
    int here = playing() && tape_goto >= 0 ? tape_goto : tape_line();   /* (the bar line nearest the head, 2026-11-18) */
    if (here >= TAPE_BARS)
        here = TAPE_BARS - 1;
    T->memo = (uint16_t)(here + 1);
    mark_dirty();
    say("MEMO SET", 0);
}
static void tape_memo_jump(void)                 /* to the bookmark (none: says so) */
{
    say_tool = 11;
    tape_t *T = &pats.tape;
    if (!T->memo) {
        say_no("NO MEMO", 0);
        return;
    }
    tape_go(T->memo - 1);
    say("JUMP TO MEMO", 0);
}
/* UNDO / REDO (white 1, 2): the tape as it was before the last take or the last tool's edit (split, join, lift, drop,
 * erase, a blank bar), and as it was before an undo, one step back and one forward.
 * A step keeps only what the edit can change (2026-11-26: a full song's tape did not fit, "TOO MANY NOTES", the edit
 * small): its region, the tracks tu_m from the time tu_tm on (tu_region: the bar the tool works at, a bar earlier; a
 * note that runs into it from its start), the notes there each with how many others stood before it; the tape's cuts,
 * patches, sequences as a save packs them (lz.c); the other notes not copied, a hash of them says they are as they
 * were. A region too full for TU_CAP: the whole tape packed (as before); that too big: not undoable */
#define TU_CAP 11008u                          /* (11 KB a step: 2 KB of RAM freed for the user kits, 2026-11-25; 256 B
                                                * less each for the keys' envelopes and filters, 2026-11-27) */
static uint8_t tu_undo[TU_CAP] PLAT_POOL, tu_redo[TU_CAP] PLAT_POOL;
static uint32_t tu_undo_n, tu_redo_n;            /* (0: none) */
static uint8_t tu_big;                           /* the last edit's tape was too big to keep */
static uint32_t tu_tm;                           /* the region: from this time on */
static uint8_t tu_m, tu_regok;                   /* its tracks (bits); 0: the edit went outside it (whole tape only) */
static uint32_t tu_c0, tu_h0;                    /* the notes outside it before the edit: how many, their hash */
#define TU_HEAD ((uint32_t)offsetof(tape_t, ev))
#define TU_TAIL ((uint32_t)offsetof(tape_t, patch))
typedef struct { uint8_t *b; uint32_t n; } tu_out_t;
static int tu_put(void *c, const uint8_t *p, uint32_t n)
{
    tu_out_t *o = c;
    if (n > TU_CAP - o->n)
        return -1;
    while (n--)
        o->b[o->n++] = *p++;
    return 0;
}
static int tu_mid(const tev_t *e, uint32_t tm, uint32_t m)   /* in the region */
{
    return (m >> tev_trk(e) & 1u) && tev_time(e) >= tm;
}
static void tu_outside(uint32_t tm, uint32_t m, uint32_t *c, uint32_t *h)   /* the notes outside: count, hash */
{
    uint32_t k = 0, x = 2166136261u;
    for (uint32_t i = 0; i < pats.tape.n; i++) {
        const uint8_t *p = (const uint8_t *)&pats.tape.ev[i];
        if (tu_mid(&pats.tape.ev[i], tm, m))
            continue;
        k++;
        for (int j = 0; j < (int)sizeof(tev_t); j++)
            x = (x ^ p[j]) * 16777619u;
    }
    *c = k;
    *h = x;
}
static void tu_region(uint32_t t0, uint32_t m)   /* before an edit: what it can change */
{
    uint32_t tm = t0;
    for (uint32_t i = 0; i < pats.tape.n; i++) {     /* (a note running into it: from its start) */
        const tev_t *e = &pats.tape.ev[i];
        if ((m >> tev_trk(e) & 1u) && tev_end(e) > t0 && tev_time(e) < tm)
            tm = tev_time(e);
    }
    tu_tm = tm;
    tu_m = (uint8_t)m;
    tu_regok = 1;
    tu_outside(tm, m, &tu_c0, &tu_h0);
}
static void tu_region_bar(int bar, uint32_t m)   /* (a bar earlier: the head may cross a bar line meanwhile) */
{
    tu_region(bar > 1 ? (uint32_t)(bar - 1) * TAPE_TPB : 0u, m);
}
static uint32_t tu_pack_full(uint8_t *buf)       /* 'F': the whole tape packed into buf: its length, 0 = no fit */
{
    tu_out_t o = {buf, 1};
    lz_sink_t sink = {tu_put, &o};
    buf[0] = 'F';
    if (lz_compress((const uint8_t *)&pats.tape, (uint32_t)sizeof(tape_t), &sink))
        return 0;
    return o.n;
}
static void tu_w32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24);
}
static uint32_t tu_r32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t tu_r16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
/* 'R': tm 3, m 1, n 2, outside count 2, hash 4, notes there 2, (3 free), where they start 4 (22 bytes); the head and
 * the tail of the tape packed; then the region's notes, each: how many outside notes stand before it since the last
 * (1 byte, or 255 and 2), its 8 bytes */
#define TU_RHDR 22u
static uint32_t tu_pack_region(uint8_t *buf)
{
    tu_out_t o = {buf, TU_RHDR};
    lz_sink_t sink = {tu_put, &o};
    uint32_t c, h, nm = 0, gap = 0;
    tu_outside(tu_tm, tu_m, &c, &h);
    if (lz_compress((const uint8_t *)&pats.tape, TU_HEAD, &sink) ||
        lz_compress((const uint8_t *)&pats.tape + TU_TAIL, (uint32_t)sizeof(tape_t) - TU_TAIL, &sink))
        return 0;
    tu_w32(buf + 18, o.n);
    for (uint32_t i = 0; i < pats.tape.n; i++) {
        const tev_t *e = &pats.tape.ev[i];
        uint8_t g[3];
        if (!tu_mid(e, tu_tm, tu_m)) {
            gap++;
            continue;
        }
        if (gap < 255)
            g[0] = (uint8_t)gap;
        else
            g[0] = 255, g[1] = (uint8_t)gap, g[2] = (uint8_t)(gap >> 8);
        if (tu_put(&o, g, gap < 255 ? 1u : 3u) || tu_put(&o, (const uint8_t *)e, (uint32_t)sizeof(tev_t)))
            return 0;
        gap = 0;
        nm++;
    }
    buf[0] = 'R';
    buf[1] = (uint8_t)tu_tm, buf[2] = (uint8_t)(tu_tm >> 8), buf[3] = (uint8_t)(tu_tm >> 16);
    buf[4] = tu_m;
    buf[5] = (uint8_t)pats.tape.n, buf[6] = (uint8_t)(pats.tape.n >> 8);
    buf[7] = (uint8_t)c, buf[8] = (uint8_t)(c >> 8);
    tu_w32(buf + 9, h);
    buf[13] = (uint8_t)nm, buf[14] = (uint8_t)(nm >> 8);
    buf[15] = buf[16] = buf[17] = 0;
    return o.n;
}
static uint32_t tu_pack(uint8_t *buf)            /* the tape kept into buf: its length, 0 = it did not fit */
{
    uint32_t n = 0;
    tape_drain();
    if (tu_regok)
        n = tu_pack_region(buf);
    return n ? n : tu_pack_full(buf);
}
static uint32_t tu_gap(const uint8_t *p) { return p[0] < 255 ? p[0] : tu_r16(p + 1); }
static int tu_apply_region(const uint8_t *buf, uint32_t n)   /* -2: the tape outside the region not as it was */
{
    const uint32_t tm = buf[1] | (uint32_t)buf[2] << 8 | (uint32_t)buf[3] << 16, m = buf[4];
    const uint32_t nt = tu_r16(buf + 5), c = tu_r16(buf + 7), nm = tu_r16(buf + 13);
    const uint32_t h = tu_r32(buf + 9), at = tu_r32(buf + 18);
    uint32_t c1, h1;
    tu_outside(tm, m, &c1, &h1);
    if (c1 != c || h1 != h)
        return -2;
    if (nt != c + nm || nt > TAPE_NEV || at > n || at < TU_RHDR)
        return -1;
    {                                            /* (the stream checked before anything changes) */
        uint32_t p = at, s = 0;
        for (uint32_t k = 0; k < nm; k++) {
            if (p + 3u > n)
                return -1;
            s += tu_gap(buf + p);
            p += (buf[p] < 255 ? 1u : 3u) + (uint32_t)sizeof(tev_t);
        }
        if (p != n || s > c)
            return -1;
    }
    tev_t *ev = pats.tape.ev;
    uint32_t j = TAPE_NEV, r, k = 0, p = at;
    for (uint32_t i = pats.tape.n; i-- > 0;)     /* the outside notes to the array's end, in order */
        if (!tu_mid(&ev[i], tm, m))
            ev[--j] = ev[i];
    r = j;
    for (uint32_t q = 0; q < nm; q++) {          /* the region's notes back between them */
        uint32_t g = tu_gap(buf + p);
        p += buf[p] < 255 ? 1u : 3u;
        while (g--)
            ev[k++] = ev[r++];
        memcpy(&ev[k++], buf + p, sizeof(tev_t));
        p += (uint32_t)sizeof(tev_t);
    }
    while (r < TAPE_NEV)
        ev[k++] = ev[r++];
    {
        set_in_t in = {buf + TU_RHDR, at - TU_RHDR};
        lz_src_t src = {set_get, &in};
        if (lz_decompress(&src, (uint8_t *)&pats.tape, TU_HEAD) ||
            lz_decompress(&src, (uint8_t *)&pats.tape + TU_TAIL, (uint32_t)sizeof(tape_t) - TU_TAIL))
            return -1;
    }
    pats.tape.n = (uint16_t)nt;
    return 0;
}
static int tu_unpack(const uint8_t *buf, uint32_t n)
{
    uint32_t f = plat_lock();
    const uint16_t lin = pats.tape.loop_in, lout = pats.tape.loop_out;
    const uint8_t lon = pats.tape.loop_on;       /* (the loop is no edit: undo leaves it as it is, 2026-11-18) */
    int r;
    if (buf[0] == 'R')
        r = tu_apply_region(buf, n);
    else {
        set_in_t in = {buf + 1, n - 1};
        lz_src_t src = {set_get, &in};
        r = lz_decompress(&src, (uint8_t *)&pats.tape, (uint32_t)sizeof(tape_t));
    }
    if (r != -2)
        pats.tape.loop_in = lin, pats.tape.loop_out = lout, pats.tape.loop_on = lon;
    plat_unlock(f);
    if (r == -2)                                 /* (the tape untouched) */
        return -2;
    if (r) {                                     /* (never seen: the tape as a broken unpack left it, checked) */
        tape_check(&pats.tape);
        return -1;
    }
    tape_edited();
    mark_dirty();
    return 0;
}
static void tape_snap(void)                      /* before a take: the tape as it is, to undo to */
{
    int bar = tape_bar();                        /* (from where it records: CAPTURE's eight bars before it, a loop's
                                                  * start; every track) */
    if (pats.tape.head < bar)
        bar = pats.tape.head;
    if (pats.tape.loop_on && pats.tape.loop_in < bar)
        bar = pats.tape.loop_in;
    tu_region_bar(bar - 8, 0x3Fu);
    tu_undo_n = tu_pack(tu_undo);
    tu_big = !tu_undo_n;
    tu_redo_n = 0;
}
static void tape_edit_begin(void)                /* before a tool's edit (its region set): the tape kept aside (in
                                                  * REDO's place) */
{
    tu_redo_n = tu_pack(tu_redo);
}
static void tape_edit_end(uint32_t crc0)         /* after it: changed, that copy is UNDO's now */
{
    uint32_t c, h;
    if (crc32_of((const uint8_t *)&pats.tape, (uint32_t)sizeof(tape_t)) == crc0)
        return;                                  /* (nothing changed: what UNDO had stays; REDO's place lost) */
    tu_outside(tu_tm, tu_m, &c, &h);
    if (c != tu_c0 || h != tu_h0) {              /* (the edit went outside its region: never seen; a region's copy
                                                  * worthless then, the whole tape's from now on) */
        tu_regok = 0;
        if (tu_redo_n && tu_redo[0] == 'R')
            tu_redo_n = 0;
    }
    for (uint32_t i = 0; i < tu_redo_n; i++)
        tu_undo[i] = tu_redo[i];
    tu_undo_n = tu_redo_n;
    tu_big = !tu_redo_n;
    tu_redo_n = 0;
    tape_take = 0;
}
static int tape_can_undo(void) { return tu_undo_n || tape_take; }
static int tape_can_redo(void) { return tu_redo_n != 0; }
static void tape_undo_take_do(void)              /* UNDO: the tape before the last take or edit */
{
    if (!tu_undo_n && tape_take) {               /* (a take too big to keep the tape for: its notes taken out, as
                                                  * before; no redo then) */
        uint32_t f;
        tape_drain();
        f = plat_lock();
        tape_take_undo(&pats.tape);
        plat_unlock(f);
        tape_take = 0;
        tu_redo_n = 0;
        tape_edited();
        say("UNDO", 0);
        return;
    }
    if (!tu_undo_n) {
        say_no(tu_big ? "UNDO CANCELLED" : "NOTHING TO UNDO", tu_big ? "TOO MANY NOTES" : 0);
        return;
    }
    tu_redo_n = tu_pack(tu_redo);
    int r = tu_unpack(tu_undo, tu_undo_n);
    if (r == -2) {
        tu_redo_n = 0;
        say_no("UNDO CANCELLED", "TAPE CHANGED");
    } else if (r == 0)
        say("UNDO", 0);
    tu_undo_n = 0;
    tape_take = 0;
}
static void tape_redo_take_do(void)              /* REDO: the tape before the last undo */
{
    if (!tu_redo_n) {
        say_no("NOTHING TO REDO", 0);
        return;
    }
    tu_undo_n = tu_pack(tu_undo);
    int r = tu_unpack(tu_redo, tu_redo_n);
    if (r == -2) {
        tu_undo_n = 0;
        say_no("REDO CANCELLED", "TAPE CHANGED");
    } else if (r == 0)
        say("REDO", 0);
    tu_redo_n = 0;
}
/* CHAIN (2026-12-14): the scene the head is in takes the next letter free (A to B; B taken: C), round from Z */
static void tape_chain_do(void)
{
    int i, L, M = -1;
    uint32_t mask;
    scene_scan();
    i = scene_at((int)(tape_now() / TAPE_TPB));
    if (i < 0) {
        say_no("NO SCENE HERE", 0);
        return;
    }
    mask = sc_mask_get();
    L = sc_l[i] < SC_MAXN ? sc_l[i] : SC_MAXN - 1;
    for (int d = 1; d <= SC_MAXN; d++)
        if (!(mask >> ((L + d) % SC_MAXN) & 1u)) {
            M = (L + d) % SC_MAXN;
            break;
        }
    if (M < 0)
        return;
    if (sc_l[i] < SC_MAXN) {
        uint8_t *R = sc_room();
        mask &= ~(1u << sc_l[i]);
        for (int c = 0; c < SC_CHN; c++)         /* (the chain follows: its places with the old letter get the new
                                                  * one, the user 2026-12-14) */
            if (R[SC_CHAIN + c] == sc_l[i] + 1)
                R[SC_CHAIN + c] = (uint8_t)(M + 1);
    }
    sc_mask_put(mask | 1u << M);
    sc_room()[SC_BAR + M] = sc_a[i];
    sc_l[i] = (uint8_t)M;
    sc_pulse_bar = sc_a[i], sc_pulse_t = plat_ms() | 1u, sc_pulse_new = 1;   /* (its letter pulses, as the heart, 2026-12-14) */
    mark_dirty();                                /* (no popup: the letter on the roll says it, the user 2026-12-14) */
}
static void tape_tool(int w, int all)            /* a tool's white key w (0-based); all: HOME held, every track */
{
    if (w != 3)
        ui.join_left = 0;                        /* (another tool between: JOIN starts on the right again) */
    say_tool = (uint8_t)(w + 1);                 /* (the tool's picture in what it says) */
    switch (w) {                                 /* (white 1, 2: the last take undone, redone; then the tools: split,
                                                  * join before lift, drop) */
    case 0:
        if (!(proj.rsv[3] & HARDCORE))           /* (HARDCORE: no undo, no redo, 2026-11-21) */
            tape_undo_take_do();
        break;
    case 1:
        if (!(proj.rsv[3] & HARDCORE))
            tape_redo_take_do();
        break;
    case 2: case 3: case 4: case 5: case 6: case 8: {   /* the edits: UNDO can take each back */
        uint32_t crc0 = crc32_of((const uint8_t *)&pats.tape, (uint32_t)sizeof(tape_t));
        const int trk = tape_trk();
        if (w == 2 || w == 3)               /* (what each can change: UNDO keeps that, 2026-11-26) */
            tu_region(TAPE_END, 0);              /* (the cuts alone) */
        else if (w == 4) {
            int a, b;
            tape_range_of(all ? -1 : trk, &a, &b, 0);
            tu_region_bar(a, all ? 0x3Fu : 1u << trk);
        } else if (w == 5)
            tu_region_bar(tape_line(), tape_clip.all ? 0x3Fu : 1u << trk);
        else                                     /* (ERASE BAR, NEW BAR: ALL every tape, 2026-12-14) */
            tu_region_bar(tape_line(), all ? 0x3Fu : 1u << trk);
        tu_in_tool = 1;
        tape_edit_begin();
        if (w == 2)
            tape_split_do(all);
        else if (w == 3)
            tape_join_do(all);
        else if (w == 4)
            tape_lift_do(all);
        else if (w == 5)
            tape_drop_do();
        else if (w == 6)
            tape_erase_bar_do(all);              /* (white 7: ERASE BAR, 2026-11-18) */
        else
            tape_insert_do(all);                 /* (white 9: a blank bar; start: gone, its code unreached) */
        tu_in_tool = 0;
        tape_edit_end(crc0);
        break;
    }
    case 7: tape_loop_do(); break;
    case 11: tape_chain_do(); break;            /* (CHAIN: the scene's letter on, 2026-12-14) */
    case 9: tape_memo_do(); break;              /* (white 10: set the memo; white 11: to it) */
    case 10: tape_memo_jump(); break;
    default: break;
    }
    say_tool = 0;
}
/* the Tape page's knobs: the head, the loop's in and out, the zoom; bars only. Playing, the head goes at the next bar
 * line (where it was turned to: the knob shows "> 12" until then) */
/* the loop's IN / OUT (2026-11-21): turned onto the playhead's bar, it stops there; turned on without a pause it
 * stays, a fresh turn (a pause of LOOP_PARK_MS) takes it on: a quick way to the playhead */
#define LOOP_PARK_MS 200u
static int loop_park(int e, int old, int nw, int stop)
{
    static uint8_t parked[3];
    static uint32_t last[3];
    uint32_t now = plat_ms();
    if (parked[e] && now - last[e] < LOOP_PARK_MS) {
        last[e] = now;
        return old;
    }
    parked[e] = 0;
    if (old != stop && ((old < stop && nw >= stop) || (old > stop && nw <= stop))) {
        parked[e] = 1;
        last[e] = now;
        return stop;
    }
    return nw;
}
static int loop_head_line(void)                  /* (the bar line nearest the playhead, 2026-11-21) */
{
    return playing() ? (int)((tape_now() + TAPE_TPB / 2u) / TAPE_TPB) : pats.tape.head;
}
static void tape_knob(int k, int32_t e)
{
    tape_t *T = &pats.tape;
    char t[24];
    int d = (int)e;
    if (k == 0) {                                /* ONE / ALL (2026-12-13; QUANT on Tempo now) */
        tools_all = d > 0;
    } else if (k == -1) {                        /* (SELECT: the head) */
        int b;
        {                                        /* (turned on and on: faster, up to 16 bars a detent; 256 bars back
                                                  * in a few turns, 2026-11-18) */
            static uint32_t ht;
            uint32_t now = plat_ms(), dt = now - ht, a = (uint32_t)(d < 0 ? -d : d);
            ht = now;
            if (a > 1)
                dt /= a;
            if (!ACCEL_OFF)
                d *= dt < 15u ? 8 : dt < 30u ? 4 : dt < 60u ? 2 : 1;   /* (milder, 2026-11-20: 16, 8, 3) */
        }
        if (d < 0 && (playing() ? tape_goto < 0 && tape_now() % TAPE_TPB >= TAPE_TPS : T->rsv0 != 0))
            d++;                                 /* (between two bar lines: left goes to its own bar's start first,
                                                  * 2026-11-18) */
        if (T->loop_on) {                        /* (the head stops at the loop's ends too, as they at it, 2026-11-25) */
            int o = playing() ? (tape_goto >= 0 ? tape_goto : tape_bar()) : T->head, nw = o + d;
            int s1 = d > 0 ? (T->loop_in < T->loop_out ? T->loop_in : T->loop_out) : (T->loop_in > T->loop_out ? T->loop_in : T->loop_out);
            int s2 = d > 0 ? (T->loop_in < T->loop_out ? T->loop_out : T->loop_in) : (T->loop_in > T->loop_out ? T->loop_out : T->loop_in);
            int p1 = loop_park(2, o, nw, s1);
            int hit = o != s1 && ((o < s1 && nw >= s1) || (o > s1 && nw <= s1));   /* (landed on the first end
                                                  * exactly: there, not the second's look, which saw it parked and
                                                  * kept the head a bar short, 2026-11-26) */
            nw = hit || p1 != nw ? p1 : loop_park(2, o, nw, s2);
            d = nw - o;
        }
        if (playing()) {
            b = clampi((tape_goto >= 0 ? tape_goto : tape_bar()) + d, 0, TAPE_BARS - 1);
            tape_goto = (int16_t)b;
            tape_goto_wait = 1;                  /* (the jump as the popup goes: tape_frame, 2026-11-18) */
            {                                    /* "bar 30  0:58": the bar, and its time at the tempo */
                uint32_t bpm10 = proj.tempo_x10 ? proj.tempo_x10 : 1200u;
                uint32_t sec = (uint32_t)b * TAPE_TPB * 600u / (TAPE_TPS * 4u * bpm10);
                char *e = s_cat(num_s((uint32_t)b + 1u, s_cat(t, "bar ")), "  ");
                e = num_s(sec / 60u, e);
                *e++ = ':';
                *e++ = (char)('0' + sec % 60u / 10u);
                *e++ = (char)('0' + sec % 10u);
                *e = 0;
            }
            say("JUMP TO", t);
        } else {
            T->head = (uint16_t)clampi(T->head + d, 0, TAPE_BARS - 1);
            T->rsv0 = 0;                         /* (the head: no change to save, 2026-11-18) */
        }
    } else if (k == 1) {
        if (!T->loop_on)                         /* (IN, OUT: with the loop on only, 2026-11-16) */
            return;
        T->loop_in = (uint16_t)clampi(loop_park(0, T->loop_in, T->loop_in + d, loop_head_line()), 0, T->loop_out - 1);
        tape_focus = (int16_t)T->loop_in;        /* (the tape follows it out of sight) */
        tape_focus_until = plat_ms() + 1500u;
        mark_dirty();
    } else if (k == 2) {
        if (!T->loop_on)
            return;
        T->loop_out = (uint16_t)clampi(loop_park(1, T->loop_out, T->loop_out + d, loop_head_line()), T->loop_in + 1,
                                       TAPE_BARS);
        tape_focus = (int16_t)T->loop_out;
        tape_focus_until = plat_ms() + 1500u;
        mark_dirty();
    } else if (k == -2)                          /* (PRESETS: the zoom) */
        tape_zoom = (uint8_t)clampi(tape_zoom - d, 0, NTZOOM - 1);   /* (right: closer, to 4 bars) */
}
/* the frame's tape work: the recorded notes onto the tape; the head where the tape stopped */
static void play_go(int from);
/* the chords on (2026-11-18): the track plays poly (its play mode before kept, given back when they go off); the
 * arpeggiator off; the two never on together */
static void seq_off(int t)                       /* the tape's step sequencer off (the arp, the chords on: one of
                                                  * them only, 2026-11-26) */
{
    if (t < 0 || t >= TAPE_N || !(pats.tape.sq_on >> t & 1u))
        return;
    pats.tape.sq_on &= (uint8_t)~(1u << t);
    seq.stp_want &= (uint8_t)~(1u << t);
    seq.stp_click &= (uint8_t)~(1u << t);
    mark_dirty();
}
static void chords_set(int trk, int on)
{
    uint8_t *r = proj.trk[trk].rsv;
    if (trk >= NTRK || is_drum(trk) || ch_on(trk) == on)
        return;
    if (on)
        seq_off(trk);
    if (on) {
        int vm = proj.trk[trk].par[TP_VMODE] % 3;
        r[2] = (uint8_t)((r[2] & 0x3Fu) | (uint32_t)(vm + 1) << 6);
        if (vm != VM_POLY)
            set_tp(trk, TP_VMODE, VM_POLY);
        if (proj.trk[trk].par[TP_PLAYER] == PL_ARP)
            set_tp(trk, TP_PLAYER, PL_OFF);
        r[1] |= 0x80u;
    } else {
        int was = r[2] >> 6;
        if (was)
            set_tp(trk, TP_VMODE, was - 1);
        r[2] &= 0x3Fu;
        r[1] &= 0x7Fu;
    }
    mark_dirty();
}
/* recording (2026-11-20): the knobs on the screen whose parameter the tape moves record over those moves as the take
 * passes, at the value shown, turned or not (a held level is "this level"; seq_rec_hold) */
static void rec_hold_frame(void)
{
    int trk = ui.page == P_SENDS || ui.page == P_CHARACTER ? inst_trk() : sel_trk();
    if (!seq.rec || !playing() || trk < 0 || trk >= TAPE_N || is_aux(trk) || ui.page < P_ENGINE || ui.page > P_MIX ||
        fx_page(ui.page) || (ui.page == P_ENGINE && TWO_ROWS && ACT_ROW == 0))
        return;
    for (int k = 0; k < 4; k++) {
        int p = tp_page_param(ui.page, k, trk), has = 0;
        if (p < 0 || p >= NTP)
            continue;
        for (uint32_t i = 0; i < pats.tape.n && !has; i++) {
            const tev_t *e = &pats.tape.ev[i];
            has = tev_cc(e) && tev_trk(e) == trk && e->len == (uint16_t)p;
        }
        if (has)
            seq_rec_hold(&seq, trk, p, proj.trk[trk].par[p]);
    }
}
static void tape_frame(void)
{
    if (seq.rec && playing() && !seq.count_in && seq.rec_target < TAPE_N) {   /* (recording: its paper drawn on to where
                                                  * it stops, notes or none, 2026-12-13: kept as SPLIT's empty paper) */
        const int b = tape_bar();
        if (b >= 0 && b < TAPE_BARS && !tape_keep_has(&pats.tape, seq.rec_target, b)) {
            tape_keep_set(&pats.tape, seq.rec_target, b, 1);
            mark_dirty();
        }
    }
    {                                            /* (SEQ's page left: a sequencer with no notes at all is off again,
                                                  * 2026-11-20) */
        static uint8_t was;
        if (was == P_STEP && ui.page != P_STEP)
            for (int t = 0; t < TAPE_N; t++) {
                int any = stp_any_in(pats.tape.sq[t]);
                for (int p = 0; p < SQ_FING && !any; p++)
                    any = stp_any_in(pats.tape.sq_fing[t][p]);
                if ((pats.tape.sq_on >> t & 1u) && !any) {
                    pats.tape.sq_on &= (uint8_t)~(1u << t);
                    mark_dirty();
                }
            }
        was = ui.page;
    }
    if (ui.page == P_STEP && stp_trk() >= 0 && stp_trk() < 6) {   /* (SEQ's page: basic plays as written, at the octave
                                                  * OCT has now; before, the last key's move and octave stayed on it,
                                                  * 2026-11-27) */
        const int t = stp_trk();
        seq.stp_tr[t] = 0;
        seq.stp_osh[t] = (int8_t)(is_drum(t) ? 0 : 12 * key_oct());
        if (seq.player[t].stp_run && !ui.keys && !stp_hold_n)   /* (running: the step picked goes with its head, a
                                                  * key played lands where it plays: live, 2026-12-04) */
            stp_cur[t] = (uint8_t)(seq.player[t].stp_pos % stp_len_ui());
    }
    if (ui.page != P_STEP && seq.stp_want) {     /* (SEQ's PLAY: its page left, stopped; a key held on the tape plays
                                                  * it on) */
        uint8_t held = 0;
        for (int i = 0; i < NKEYS; i++)
            if (ui.kmode[i] == KM_STEP)
                held |= (uint8_t)(1u << (ui.knote[i] & 7));
        seq.stp_want &= held;
        seq.stp_click = 0;
        for (int t = 0; t < TAPE_N; t++) {       /* (Fingers: the patterns of the keys held, no other) */
            uint8_t fm = 0;
            for (int i = 0; i < NKEYS; i++)
                if (ui.kmode[i] == KM_STEP && (ui.knote[i] & 7) == t && ui.knote[i] >> 3)
                    fm |= (uint8_t)(1u << ((ui.knote[i] >> 3) - 1));
            seq.stp_fmask[t] = fm;
        }
    }
    {                                            /* (ARP's Chords on: the step sequencer plays each note's chord; each
                                                  * pitch class's, from ch_notes) */
        uint8_t m = 0;
        for (int t = 0; t < TAPE_N; t++)
            if (t < NTRK && !is_drum(t) && ch_on(t)) {
                m |= (uint8_t)(1u << t);
                for (int pc = 0; pc < 12; pc++) {
                    uint8_t nt[4];
                    int nn = ch_notes(t, 60 + pc, nt);
                    for (int c = 0; c < 4; c++)
                        seq.stp_civ[t][pc][c] = (int8_t)(c < nn ? (int)nt[c] - (60 + pc) : -128);
                }
            }
        seq.stp_chord = m;
    }
    rec_hold_frame();
    {                                            /* PLAY held half a second after it started the playing: from the
                                                  * very start (it started on the press, no delay; 2026-11-18) */
        static uint8_t done;
        if (!(ui.btn >> B_PLAY & 1u))
            done = 0;
        else if (!done && !home_held() && ui.page != P_CHAIN && plat_ms() - ui.btn_t[B_PLAY] >= 500u) {
            if (playing() && ui.play_fresh && !seq.count_in) {   /* (it started the playing: to the start) */
                done = 1;
                seq_tape_jump_now(&seq, 0);
                say("FROM THE START", 0);
            } else if (!playing() && !ui.play_fresh && !ui.restart) {   /* (it stopped a playing: again, from the start,
                                                  * 2026-11-18) */
                done = 1;
                pats.tape.head = 0;
                pats.tape.rsv0 = 0;
                play_go(0);
                say("FROM THE START", 0);
            }
        }
    }
    int c = tape_drain_frame();
    tape_patch_frame();
    if (c > 0)
        mark_dirty();
    else if (c < 0)
        say_no("TAPE FULL", "notes not recorded");
    if (playing())
        tape_pos = seq_tape_now(&seq);
    if (tape_goto >= 0 && tape_goto_wait && playing() && (int32_t)(plat_ms() - ui.msg_until) >= 0) {
        seq_tape_jump_now(&seq, tape_goto);      /* (the popup gone: the jump, at once) */
        tape_goto_wait = 0;
    }
    if (tape_goto >= 0 && (!playing() || (!tape_goto_wait && !seq.tp->jump)))
        tape_goto = -1, tape_goto_wait = 0;
    seq.rec_target = (uint8_t)tape_trk();
    if (!playing())
        eng_pfx_tape = 0;                        /* (the tape's punch-in FX: only while it plays) */
    if (seq.tp)                                  /* (the tracks' playing quantise, seq.c tp_qtime) */
        for (int t = 0; t < TAPE_N; t++)
            seq.tp->quant[t] = (uint8_t)tape_quant(t);
}
static void tape_stopped(void)                   /* the transport stopped: the head back where PLAY started it (it
                                                 * stays; tape_pos, where it stopped, is not kept) */
{
}

/* -------------------------------------------------------- transport --- */
#define PLAY_TWICE_MS 400u
/* the count-in: REC's knobs; 1 or 2 bars (a recording always counts in; playing alone starts at once) */
static void rec_begin(void)                      /* a take: HOME + REC takes it away (UNDO TAKE) */
{
    uint32_t f;
    tape_drain();
    f = plat_lock();
    tape_take_forget(&pats.tape);                /* (the take before is no longer the last) */
    plat_unlock(f);
    tape_snap();                                 /* (UNDO: the tape before this take) */
    seq_tape_take(&seq);                         /* (its knob moves start afresh) */
    tape_take = 1;
    seq_rec(&seq, 1);
}
static void rec_end(void)
{
    undo.t = plat_ms();
    seq_rec(&seq, 0);
}
static void rec_off(void)
{
    ui.rec_latched = 0;
    ui.rec_held = 0;
    if (seq.rec || seq.rec_wait)
        rec_end();
}
/* PLAY: the transport from the head (where it stopped). Recording (REC + PLAY, or armed), after the count-in (at
 * least a bar); else at once. Twice quickly: from the start (the loop's when on), stopped or playing alike */
static uint32_t play_from_cur, play_from_prev;    /* where this playing started, where the one before it did (ticks) */
static void play_go(int from_start)              /* from_start: PLAY twice: 1 the first tap started a playing (from
                                                  * where the one before it started), 2 it stopped one (from where that
                                                  * one started: the last start, 2026-11-16) */
{
    int rec_down = ui.btn >> B_REC & 1u;
    if (from_start) {
        uint32_t at = from_start == 2 ? play_from_cur : play_from_prev;
        tape_stopped();
        play_from_cur = at;
        pats.tape.head = (uint16_t)(at / TAPE_TPB);
        pats.tape.rsv0 = (uint8_t)(at % TAPE_TPB / TAPE_TPS);
    } else {
        play_from_prev = play_from_cur;
        play_from_cur = tape_now();
    }
    ui.play_rec = 0;
    if (rec_down || ui.rec_armed) {              /* REC + PLAY, or armed: recording onto the track selected */
        if (rec_down)
            ui.btn_used |= 1u << B_REC;
        ui.rec_armed = 0;
        ui.rec_latched = 1;
        ui.play_rec = 1;
        seq.count_in = 1;                      /* (a bar always: no choice since 2026-11-16) */
        rec_begin();
    } else
        seq.count_in = 0;
    ui.play_fresh = 1;
    engine_transport(3);
}
static void play_press(void)
{
    uint32_t now = plat_ms();
    int twice = now - ui.play_t < PLAY_TWICE_MS, rec_down = ui.btn >> B_REC & 1u;
    if (ui.page == P_CHAIN)                      /* (Scene Chain: PLAY does nothing there, KNOB 4 plays, the user
                                                  * 2026-12-14) */
        return;
    ui.play_t = now;
    if (chain_running()) {                       /* (Scene Chain's playing is not PLAY's: PLAY takes it over as the tape
                                                  * playing on, no more jumps, the user 2026-12-14) */
        uint32_t f = plat_lock();
        seq.tp->ch_n = 0;
        plat_unlock(f);
        return;
    }
    if (playing()) {
        if (rec_down) {                          /* REC + PLAY while playing: recording stays on */
            ui.rec_latched = 1;
            ui.btn_used |= 1u << B_REC;
            rec_begin();
            return;
        }
        if (twice && ui.play_fresh) {            /* the first tap started it: again from where the playing before it
                                                  * started, once stopped */
            ui.restart = (uint8_t)(1 + ui.play_rec);
        }
        {                                        /* a pause: the head stays where it is (to the sixteenth) */
            uint32_t p = tape_now();
            pats.tape.head = (uint16_t)(p / TAPE_TPB < TAPE_BARS ? p / TAPE_TPB : TAPE_BARS - 1);
            pats.tape.rsv0 = (uint8_t)(p % TAPE_TPB / TAPE_TPS);
        }
        ui.play_fresh = 0;
        engine_transport(0);
        rec_off();
        return;
    }
    if (ui.restart)                              /* (stopping for a restart: that is the start) */
        return;
    play_go(!twice ? 0 : ui.play_fresh ? 1 : 2); /* (twice: the first tap stopped a playing: from where it started;
                                                  * it started one not running yet: from where the one before started) */
}
static void play_restart(void)                   /* ui_frame: a restart asked, the transport stopped */
{
    int rec = ui.restart == 2;
    ui.restart = 0;
    if (rec)
        ui.rec_armed = 1;
    play_go(1);
}
/* SEQ's SCENE CHAIN (2026-12-14): its places' scenes played once through, in order (one whose letter has no scene
 * any more left out), then the transport stops (seq.c tp_six jumps from one's end to the next's start) */
static uint8_t chain_pending;                    /* (a start waiting for the stop) */
static int chain_running(void) { return playing() && seq.tp && seq.tp->ch_n; }
static void chain_go(void)
{
    uint8_t a[SC_CHN], b[SC_CHN];
    const uint8_t *R = sc_room();
    int n = 0;
    uint32_t f;
    scene_scan();
    for (int i = 0; i < SC_CHN; i++) {
        int q = R[SC_CHAIN + i] ? scene_of_letter(R[SC_CHAIN + i] - 1) : -1;
        if (q >= 0)
            a[n] = sc_a[q], b[n] = sc_b[q], chain_slot[n] = (uint8_t)i, n++;
    }
    if (!n || !seq.tp)
        return;
    if (playing()) {                             /* (playing: stopped first, started once it has) */
        rec_off();
        engine_transport(0);
        chain_pending = 1;
        return;
    }
    ui.rec_armed = 0;
    f = plat_lock();
    for (int i = 0; i < n; i++)
        seq.tp->ch_a[i] = a[i], seq.tp->ch_b[i] = b[i];
    seq.tp->ch_i = 0;
    seq.tp->ch_n = (uint8_t)n;
    plat_unlock(f);
    pats.tape.head = a[0];
    pats.tape.rsv0 = 0;
    play_go(0);
}
static void chain_live(void)                     /* the chain changed while it plays: what comes after the scene
                                                  * playing now follows it (the user 2026-12-14) */
{
    const uint8_t *R = sc_room();
    int n, cur;
    uint32_t f;
    if (!chain_running())
        return;
    scene_scan();
    f = plat_lock();
    cur = seq.tp->ch_i < seq.tp->ch_n ? chain_slot[seq.tp->ch_i] : SC_CHN;
    seq.tp->ch_a[0] = seq.tp->ch_a[seq.tp->ch_i], seq.tp->ch_b[0] = seq.tp->ch_b[seq.tp->ch_i];   /* (the one playing
                                                  * kept as it is: its end the jump's) */
    chain_slot[0] = (uint8_t)cur;
    n = 1;
    for (int i = cur + 1; i < SC_CHN; i++) {
        int q = R[SC_CHAIN + i] ? scene_of_letter(R[SC_CHAIN + i] - 1) : -1;
        if (q >= 0)
            seq.tp->ch_a[n] = sc_a[q], seq.tp->ch_b[n] = sc_b[q], chain_slot[n] = (uint8_t)i, n++;
    }
    seq.tp->ch_i = 0;
    seq.tp->ch_n = (uint8_t)n;
    plat_unlock(f);
}
static void chain_stop(void)                     /* (as PLAY's pause: the head where it is) */
{
    uint32_t p = tape_now();
    pats.tape.head = (uint16_t)(p / TAPE_TPB < TAPE_BARS ? p / TAPE_TPB : TAPE_BARS - 1);
    pats.tape.rsv0 = (uint8_t)(p % TAPE_TPB / TAPE_TPS);
    ui.play_fresh = 0;
    engine_transport(0);
    rec_off();
}
static void chain_key(int k)                     /* (a key on SEQ's chain: its letter, a scene's, into the place) */
{
    uint8_t *R = sc_room();
    if (k < 0 || k >= SC_MAXN || scene_of_letter(k) < 0)
        return;                                  /* (a key without a scene: nothing) */
    R[SC_CHAIN + sc_cur] = (uint8_t)(k + 1);
    if (sc_cur < SC_CHN - 1)
        sc_cur++;
    chain_live();
    mark_dirty();
}
#define REC_TAP_MS 400u                          /* REC held longer (to see its knobs): not a tap */
static void rec_tap(void)                        /* REC released, unused, while stopped */
{
    if (plat_ms() - ui.btn_t[B_REC] >= REC_TAP_MS)
        return;
    if (playing())
        return;
    ui.rec_armed = (uint8_t)!ui.rec_armed;       /* armed: PLAY records onto the track selected */
}
static void rec_down(void)                       /* REC pressed while playing: momentary recording */
{
    if (!playing())
        return;
    if (ui.rec_latched) {                        /* latched: a press turns it off */
        rec_off();
        ui.btn_used |= 1u << B_REC;
        return;
    }
    ui.rec_held = 1;
    rec_begin();
    ui.btn_used |= 1u << B_REC;
}
static void rec_up(void)
{
    if (ui.rec_held && !ui.rec_latched) {
        if (plat_ms() - ui.btn_t[B_REC] < REC_TAP_MS) {   /* a tap while playing: recording stays on (a punch-in;
                                                         * the next tap punches out) */
            ui.rec_latched = 1;
        } else
            rec_end();                           /* held: recording while held */
    }
    ui.rec_held = 0;
}
static void step_rec_move(int d)                  /* the cursor a step on (a rest, or the chord written) or back */
{
    int trk = sel_trk(), len;
    char t[16];
    if (!is_seqt(trk))
        return;
    len = tpat(trk)->len ? tpat(trk)->len : 1;
    ui.cursor = (uint8_t)((ui.cursor + d + len) % len);
    ui.bar = (uint8_t)(ui.cursor / 16);
    (void)t;
}
static void step_rec_key_up(void)
{
    if (ui.srec_down && !--ui.srec_down)
        step_rec_move(1);
}


/* ------------------------------------------------------------- keys --- */
static void chord_add(int note)
{
    for (int i = 0; i < ui.nchord; i++)
        if (ui.chord[i] == note)
            return;
    if (ui.nchord < 8)
        ui.chord[ui.nchord++] = (uint8_t)note;
}
static void chord_del(int note)
{
    for (int i = 0; i < ui.nchord; i++)
        if (ui.chord[i] == note) {
            for (int j = i; j + 1 < ui.nchord; j++)
                ui.chord[j] = ui.chord[j + 1];
            ui.nchord--;
            return;
        }
}
/* a scene: stopped, at once; playing, cued (SCENE_BAR / SCENE_END; the scene playing while another waits:
 * the cue is off) */
static void scene_go(int n, int when)
{
    int cur = cur_scene();
    char t[16];
    if (!pats.scene[n].used) {
        undo_arr();
        pats.scene[n] = pats.scene[cur];
        pats.scene[n].used = 1;
        mark_dirty();
        num_s((uint32_t)n + 1u, s_cat(t, "S"));
        say("NEW", t);
    }
    engine_scene(n, playing() ? when : SCENE_NOW);
    proj.scene = (uint8_t)n;
}
static uint8_t edit_pg[NTRK];                    /* each tape's EDIT page last open (0: none yet) */
static void track_select(int t)
{
    t = (t % NALLTRK + NALLTRK) % NALLTRK;
    if (t == sel_trk())
        return;
    engine_keys_off(sel_trk());
    ui.nchord = 0;
    if (sel_trk() < NTRK && PAGE_BTN[page_group(ui.page)].btn == B_EDIT)
        edit_pg[sel_trk()] = ui.page;            /* (EDIT: each tape's page kept, 2026-11-28) */
    proj.trk_sel = (uint8_t)t;
    if (t < NTRK && PAGE_BTN[page_group(ui.page)].btn == B_EDIT && edit_pg[t]) {
        uint8_t o[8];
        const int n = edit_pages(t, o);
        for (int i = 0; i < n; i++)
            if (o[i] == edit_pg[t])
                ui.page = edit_pg[t];
    }
    if (!is_aux(t))
        ui.last_inst = (uint8_t)t;
    {                                            /* a track with fewer pages: back to the button's first */
        int g = page_group(ui.page);
        if (grp_index(ui.page) < 0)
            ui.page = (uint8_t)grp_page(g, 0);
    }
    ui.touched = -1;
    if (ui.dsound >= DL_NSOUND)
        ui.dsound = 0;
}
/* ALGORITHM (and PRESETS on Mix) through the tracks the page has: the tape's (T1-T6), on Mix FX I and FX II after
 * them; it stops at the first and the last */
static void track_step(int e)
{
    static const uint8_t MIXT[TAPE_N + 2] = {0, 1, 2, 3, 4, AUX_FX1, AUX_FX2};   /* (the tape's tracks, the
                                                                                        * effects) */
    const uint8_t *L = MIXT;
    int N = ui.page == P_MIX ? TAPE_N + 2 : TAPE_N, cur = sel_trk(), i, d = e > 0 ? 1 : -1, n = e > 0 ? e : -e;
    for (i = 0; i < N && L[i] != cur; i++)
        ;
    if (i == N) {                                /* (not in the list: from where it would sit) */
        for (i = 0; i < N && L[i] < cur; i++)
            ;
        if (d > 0)
            n--;
    }
    i = clampi(i + d * n, 0, N - 1);             /* (it stops at the first and the last: no way round) */
    track_select(L[i]);
}
static void solo_begin(int trk)                  /* a track joins the solo (the first: the mutes kept to go back to) */
{
    if (!ui.solo)
        ui.solo_mute = seq.mute;
    ui.solo |= (uint16_t)(1u << trk);
    seq.mute = (uint16_t)(((1u << NSEQT) - 1u) & ~ui.solo);
}
static void solo_end(void)
{
    ui.solo_lat = 0;
    if (!ui.solo)
        return;
    seq.mute = ui.solo_mute;
    ui.solo = 0;
}
#define SOLO_TWICE_MS 350u                       /* Mix: a track's key pressed again this soon after a tap: a double tap */
/* the keys as a keyboard for the selected track (the play pages; Steps with SEQ held or while recording): they
 * play it and set what a step press writes; step record writes the cursor step */
/* a sound page's own button held on its pages (EDIT on Engine...): the keys play, and ALGORITHM turns EDIT's engine */
static int page_btn_held(int b)
{
    return (ui.btn >> b & 1u) && PAGE_BTN[page_group(ui.page)].btn == b;
}
#define NKEYCH 32
static uint8_t kchord[NKEYCH][4], kchord_n[NKEYCH];   /* each key's chord while held (ARP's Chords) */
static uint8_t tools_pfx_last;                   /* (SEL on the tape: the punch-in FX were open last, not the tools) */
static int kb_last = -1;                         /* (the note the last key played: the host's checks) */
static uint8_t stp_added;                        /* (SEQ's page: a note put on the step while its keys are down) */
/* STRUM's notes to come (2026-11-25; timed in the engine since 2026-11-26: engine_key_after) */
static void strum_service(void) {}
static void strum_cancel(int k) { engine_strum_cancel(k); }
static void keyboard_down(int k)
{
    int trk = sel_trk();
    if (is_aux(trk))
        trk = inst_trk();                        /* FX tracks: the keys audition the instrument selected last */
    if (ui.page == P_ARRANGE && trk >= 0 && trk < TAPE_N && (pats.tape.sq_on >> trk & 1u) && !seq_tools() &&
        !pfx_mode()) {                           /* (HOME only, SEQ's page its own; elsewhere the keys play: 2026-12-13) */                           /* (2026-11-21: on every page, not only the tape's) */                           /* the step sequencer on (2026-11-20): a key held plays the sequence
                                                  * round (recording: from the tape's first sixteenth, onto it); Fingers:
                                                  * white keys 1..8 each their pattern, held together, together */
        int m = pats.tape.sq_mode[trk], w = ordinal(WHITE_K, 16, k);
        if (m == 0 ? stp_any_in(pats.tape.sq[trk]) : w >= 0 && w < SQ_FING && stp_any_in(pats.tape.sq_fing[trk][w])) {
            ui.kmode[k] = KM_STEP;
            ui.knote[k] = (uint8_t)(trk | (m ? (w + 1) << 3 : 0));
            if (m)                               /* (the first key: its pattern alone; more: joined) */
                seq.stp_fmask[trk] = (uint8_t)((seq.stp_want >> trk & 1u ? seq.stp_fmask[trk] : 0u) | 1u << w);
            else {                               /* (basic: moved by the key, C4 as written, like a
                                                  * sample; a kit not, 2026-11-21) */
                seq.stp_fmask[trk] = 0;
                if (trk < 6)
                {                        /* (by the key's degree in the Scale's key and mode, C4 as written:
                                                  * white keys a degree each, a black key as the white left of it;
                                                  * 2026-11-25) */
                    int w = ordinal(WHITE_K, 16, k), kk = k;
                    while (w < 0 && kk > 0)
                        w = ordinal(WHITE_K, 16, --kk);
                    seq.stp_tr[trk] = (int8_t)(is_drum(trk) ? 0 : clampi(w - 4, -40, 40));
                    seq.stp_osh[trk] = (int8_t)(is_drum(trk) ? 0 : 12 * key_oct());   /* (OCT: the sequence an
                                                  * octave a step; its notes kept without the octave they were put on
                                                  * at, 2026-11-26) */
                    seq.stp_key[trk] = (uint8_t)ch_key(trk);
                    seq.stp_set[trk] = CMODE_SET[ch_mode(trk)];
                }
            }
            seq.stp_want = (uint8_t)(1u << trk);     /* (one at a time, 2026-12-14) */
            return;
        }
        if (m) {                                 /* (pattern-mix: any other key, or one with no pattern on it,
                                                  * plays nothing, 2026-11-21) */
            ui.kmode[k] = KM_IDLE;
            return;
        }
    }
    if (ui.page == P_CHAIN) {                    /* (SEQ's Scene Chain: the key's letter, no sound, 2026-12-14) */
        ui.kmode[k] = KM_IDLE;
        chain_key(k);
        return;
    }
    /* (a kit's key on its pages while playing: heard too, as it picks the key; it only picked it till 2026-12-05) */
    {
        int note = is_drum(trk) ? key_sound(k) : key_note(k);
        if (note < 1)                            /* (a kit: white keys 12-16 play nothing) */
            return;
        if (!is_drum(trk) && trk < NTRK && (sc_on(trk) || ch_on(trk)))   /* ARP's Scale on: a key off it plays the
                                                  * nearest note on it; Chords on: a white key its degree, even in
                                                  * "chromatic" (2026-11-21) */
            note = sc_map(trk, note);
        if (ui.page == P_STEP && trk >= 0 && trk < TAPE_N && (pats.tape.sq_on >> trk & 1u)) {   /* SEQ's page (on:
                                                  * off, the keys only play): the key's note on the step (there
                                                  * already: off it again); keys held together one step; the next
                                                  * step's turn as the last is let go, a note put on (2026-11-20) */
            uint8_t *q = stp_steps(trk)[stp_cur[trk] % stp_len_ui()];
            int at = -1, fr = -1, note0 = note, mel = stp_melodic(trk) && !is_drum(trk);
            if (stp_steps(trk) == pats.tape.sq[trk] && !is_drum(trk))   /* (basic: kept without OCT's octave, played
                                                  * with the octave OCT has then, 2026-11-26) */
                note = clampi(note - 12 * key_oct(), 1, 127);
            for (int i = 0; i < SQ_NN; i++) {
                if ((stp_melodic(trk) ? q[i] : q[i] & 127) == note && at < 0)
                    at = i;
                if (!(q[i] & 127) && (stp_melodic(trk) || !q[i] || i < 2) && fr < 0)
                    fr = i;
            }
            if (at >= 0) {
                if (mel)                         /* (its held steps go with it) */
                    stp_untie(trk, stp_cur[trk] % stp_len_ui(), note);
                q[at] &= stp_melodic(trk) ? 0 : 0x80;
            } else if (fr >= 0) {
                q[fr] = (uint8_t)((stp_melodic(trk) ? 0 : q[fr] & 0x80) | note);   /* (a pattern's ratchet bit kept) */
                stp_added = 1;
                if (mel && stp_hold_n < SQ_NN) { /* (held: KNOB 3 its length; a chord's keys the same) */
                    if (!stp_hold_n)
                        stp_hold_len = (uint8_t)1;
                    stp_hold_note[stp_hold_n++] = (uint8_t)note;
                    stp_tie(trk, stp_cur[trk] % stp_len_ui(), note, stp_hold_len);
                }
            }
            mark_dirty();
            note = note0;
        }
        if (!is_drum(trk) && trk < NTRK && ch_on(trk)) {   /* ARP's Chords on: the key's chord */
            int n;
            if (ch_type(trk) == CT_RANDOM)       /* (random: a kind drawn for this key, 2026-12-02) */
            {                                    /* (a real draw: every kind as likely; the old one went negative
                                                  * half the time and gave the last kinds seldom, 2026-12-02) */
                static uint32_t rng = 0x9E3779B9u;
                rng ^= plat_ms() + (uint32_t)note * 0x85EBCA6Bu;
                rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
                ch_force = (int8_t)(rng % (uint32_t)NCT);
            }
            n = ch_notes(trk, note, kchord[k % NKEYCH]);
            ch_force = -1;
            ui.kmode[k] = KM_CHORD;
            ui.knote[k] = (uint8_t)trk;
            kchord_n[k % NKEYCH] = (uint8_t)n;
            strum_cancel(k);
            for (int i = 0; i < n; i++) {        /* (STRUM: the first now, the last after its time) */
                int dt = n > 1 ? ch_strum_ms() * i / (n - 1) : 0;
                if (dt >= 10)
                    engine_key_after(trk, kchord[k % NKEYCH][i], k, dt);
                else
                    engine_key(trk, kchord[k % NKEYCH][i], 1, 127);
            }
            return;
        }
        ui.kmode[k] = KM_PLAY;
        ui.knote[k] = (uint8_t)note;
        kb_last = note;
        engine_key(trk, note, 1, 127);
        chord_add(note);
        if (is_drum(trk)) {                      /* a drum key: its sound is the one shown (Steps with SEQ held; a
                                                  * black key on the sound pages picks the key the knobs edit) */
            ui.dsound = (uint8_t)(note - 1);     /* (black or white: either picks it; no popup, 2026-11-16) */
        } else if (!is_aux(sel_trk())) {
            for (int i = 0; i < SN && i < ui.nchord; i++)
                ui.rem[i] = ui.chord[i];
            ui.nrem = (uint8_t)(ui.nchord > SN ? SN : ui.nchord);
        }
    }
}
static void ask_end(int yes);
static void act_clear_scene(void);
static void act_save_slot(int slot);
static void key_down(int k)
{
    int w = ordinal(WHITE_K, 16, k), b = ordinal(BLACK_K, 11, k), p = ui.page;
    ui.kmode[k] = KM_NONE;
    ui.key_t[k] = plat_ms();
    if (ui.ask) {
        if (ui.ask_yes == act_clear_scene && w >= 0)   /* CLEAR SCENE?: a scene's key (that one again too) is no */
            ask_end(0);
        return;
    }
    if (p == P_STATUS && (ui.keys & 1u) && (ui.keys >> (NKEYS - 1) & 1u))   /* (DEBUG's keys: ui_frame opens it) */
        return;
    if (ui.btn >> B_SAVE & 1u) {
        ui.kmode[k] = KM_SAVE;
        ui.knote[k] = (uint8_t)(w < 0 ? 255 : w);
        return;
    }
    if ((ukit_page(p) || (p == P_ENGINE && ukit_of(sel_trk()) >= 0 && ukit_key(w) >= 0 &&   /* (Kit 2: a key with its own
                                                  * sample alone, 2026-12-04) */
                          smp_ukit[ukit_of(sel_trk())][ukit_key(w)])) &&
        w >= 0 && ukit_of(sel_trk()) >= 0 && ukit_key(w) >= 0)   /* a user kit's Kit page: the white
                                                  * key picked (and played), KNOB 1 its sample (R25) */
        ui.ukey = (uint8_t)ukit_key(w);          /* (the kit's key it plays: the octave moved, 2026-11-26) */
    if (p == P_ENGINE && ukit_of(sel_trk()) >= 0 && !seq.rec && w >= 0) {   /* (Sample Parameters, the user
                                                  * 2026-12-18/19: a key while a one-shot rings out, no key held, only
                                                  * stops it; otherwise it stops what sounds and plays its own) */
        const int ring = !(ui.keys & ~(1u << k)) && engine_smp_pos(sel_trk(), -2) >= 0;
        engine_choke(sel_trk());
        if (ring) {
            ui.kmode[k] = KM_NONE;
            return;
        }
    }
    if (lst.open) {                              /* (the keys play under a list: a preset auditioned as it is picked) */
        keyboard_down(k);
        return;
    }
    if (pfx_mode() && w >= 0 && w < NPF) {       /* HOME's punch-in FX: a white key held, its effect on every track */
        int f = PF_KEY[w];                       /* (the key's effect: pages.c PF_KEY) */
        ui.kmode[k] = KM_PFX;
        ui.knote[k] = (uint8_t)f;
        ui.pfx_keys |= (uint16_t)(1u << f);
        eng_pfx = ui.pfx_keys;
        if (seq.rec && playing())                /* recording: onto the tape too (TP_PFX: lifted, dropped, undone with
                                                  * the notes) */
            seq_rec_knob(&seq, tape_trk(), TP_PFX + f, 127);
        return;
    }
    if (pfx_mode() && b >= 0 && b < TAPE_N) {  /* the punch-in FX: black keys 1-6 mute (a double tap: solo), as the
                                                  * tape's tools' */
        ui.kmode[k] = KM_SOLO;
        ui.knote[k] = (uint8_t)b;
        return;
    }
    if (seq_tools()) {                           /* SEQ on (or held): white keys 1-9 the tape's tools (HOME held:
                                                  * on every track); the black keys nothing (muting, soloing: the
                                                  * punch-in FX', 2026-11-16) */
        ui.kmode[k] = KM_IDLE;
        if (w >= 0)
            tape_tool(key_tool(w), tools_all);   /* (the key's tool, REDO gone 2026-12-14; ALL: every tape) */
        return;
    }
    if (home_held())                             /* (HOME shifts the knobs and buttons, not the keys) */
        return;
    if (p == P_ARRANGE) {                        /* the Tape page: the keys play (and record) */
        keyboard_down(k);
        return;
    }
    if (p == P_MIX) {
        if (b >= 0)                              /* (the black keys: no job here, no mute, 2026-11-27) */
            return;
        if (0) {
            static const uint8_t T[11] = {0, 1, 2, 3, 4, 5, AUX_FX1, AUX_FX2, 0xFF, 0xFF, 0xFF};   /* (as drawn:
                                                  * the tape's six, FX1, FX2) */
            if (T[b] == 0xFF)
                return;
            ui.kmode[k] = KM_SOLO;               /* a tap mutes it, a hold solos it (holds()) */
            ui.knote[k] = T[b];
            track_select(T[b]);
            return;
        }
        keyboard_down(k);                        /* (the white keys play: the keys play wherever a page gives them no
                                                  * job of their own) */
        return;
    }
    if (p == P_TUNE) {                           /* Tuning: a key picks its note name, and plays */
        ui.tune_k = (uint8_t)(key_note(k) % 12);
        keyboard_down(k);
        return;
    }
    if (p >= P_MASTER) {                         /* (the master pages, Setup: the keys play) */
        keyboard_down(k);
        return;
    }
    keyboard_down(k);
}
#define STEP_TAP_MS 700u                         /* a step's key let go sooner: a tap (toggles the step) */
static void key_up(int k)
{
    int trk = sel_trk(), m = ui.kmode[k];
    ui.kmode[k] = KM_NONE;
    if (ui.page == P_STEP && !(ui.keys & ~(1u << k)) && stp_trk() >= 0) {   /* (SEQ's page: the last key of the step let
                                                  * go, a note put on: the next step's turn, after the last the first;
                                                  * a chord's key too, 2026-11-20) */
        /* (the cursor stays on the step: no more on to the next after a note, 2026-12-18) */
        stp_added = 0;
        stp_hold_n = 0, stp_hold_len = 0;
    }
    switch (m) {
    case KM_PLAY:
        engine_key(is_aux(trk) ? inst_trk() : trk, ui.knote[k], 0, 0);
        chord_del(ui.knote[k]);

        if (ui.rec_armed && !playing())
            step_rec_key_up();
        break;
    case KM_STEP: {                              /* (the sequence stops with its last key let go; a Fingers key: its
                                                  * pattern out) */
        int t = ui.knote[k] & 7, w = (ui.knote[k] >> 3) - 1, other = 0;
        if (w >= 0 && t < 6)
            seq.stp_fmask[t] &= (uint8_t)~(1u << w);
        for (int i = 0; i < NKEYS; i++)
            other |= ui.kmode[i] == KM_STEP && (ui.knote[i] & 7) == t;
        if (!other)
            seq.stp_want &= (uint8_t)~(1u << t);
        break;
    }
    case KM_CHORD:                               /* (STRUM's notes not played yet: none) */
        strum_cancel(k);
                                                 /* (the chord's notes off, on the track that played them; a note
                                                  * another held chord has too sounds on, 2026-11-25) */
        for (int i = 0; i < kchord_n[k % NKEYCH]; i++) {
            int n = kchord[k % NKEYCH][i], other = 0;
            for (int j = 0; j < NKEYS && !other; j++)
                if (j != k && ui.kmode[j] == KM_CHORD && ui.knote[j] == ui.knote[k])
                    for (int c = 0; c < kchord_n[j % NKEYCH] && !other; c++)
                        other = kchord[j % NKEYCH][c] == n;
            if (!other)
                engine_key(ui.knote[k], n, 0, 0);
        }
        break;
    case KM_PFX:                                 /* (let go: it plays on as it was) */
        ui.pfx_keys &= (uint16_t)~(1u << ui.knote[k]);
        eng_pfx = ui.pfx_keys;
        if (seq.rec && playing())
            seq_rec_knob(&seq, tape_trk(), TP_PFX + ui.knote[k], 0);
        break;
    case KM_SOLO: {
        int b = ui.knote[k];
        uint32_t now = plat_ms();
        if (b >= NSEQT)
            break;
        if (now - ui.key_t[k] < STEP_TAP_MS && (!ui.solo || ui.solo_lat)) {   /* a tap (not while others are held) */
            int twice = ui.solo_tap_trk == b && ui.key_t[k] - ui.solo_tap_t < SOLO_TWICE_MS, muted = ui.solo_tap_mut;
            ui.solo_tap_trk = twice ? 0xFF : (uint8_t)b;
            ui.solo_tap_t = now;
            ui.solo_tap_mut = (uint8_t)(!twice && !ui.solo_lat);   /* (this tap mutes: a second undoes it) */
            if (twice) {                         /* a double tap: this track soloed, and it stays (the first tap's
                                                  * mute undone; a solo it ended is not brought back) */
                if (muted)
                    set_mute(b, !(seq.mute >> b & 1u));
                solo_end();
                solo_begin(b);
                ui.solo_lat = (uint16_t)(1u << b);
                say("SOLO", TRACK_NAME[b]);
            } else if (ui.solo_lat) {            /* a tap while a solo stays: the solo ends, the mutes back */
                solo_end();
                say("SOLO OFF", 0);
            } else {                             /* a tap: mute */
                set_mute(b, !(seq.mute >> b & 1u));
                say(seq.mute >> b & 1u ? "MUTED" : "UNMUTED", TRACK_NAME[b]);
            }
        } else if (ui.solo) {                    /* let go after a hold: the solo stays (latched) until the key is
                                                  * pressed again (a tap: the branch above ends it; held again: here) */
            if (ui.solo_lat >> b & 1u) {
                solo_end();
                say("SOLO OFF", 0);
            } else {
                ui.solo_lat |= (uint16_t)(1u << b);
                say("SOLO", TRACK_NAME[b]);
            }
        }
        break;
    }
    default:
        break;
    }
}

/* --------------------------------------------------------- buttons --- */
static void list_open(void);
static void list_sel(void);
static int save_project(int slot);
static void save_user_preset(int slot);
static int sel_has_list(void)                    /* SEL opens a list here (not on EDIT's, ENV's, FX's, LFO's pages, GLO's
                                                  * Mix, Master EQ: their knobs do it all) */
{
    int b = PAGE_BTN[page_group(ui.page)].btn;
    return ui.page != P_ARRANGE && ui.page != P_SAVE && b != B_ENV && b != B_FX && b != B_EDIT && ui.page != P_LFO &&
           b != B_ARP &&                         /* (ARP, Chords: no list, 2026-11-17) */
           ui.page != P_SETUP && ui.page != P_FX1 && ui.page != P_FX2 &&   /* (FX I, II: none, 2026-12-04) */
           ui.page != P_MIX &&
           ui.page != P_TUNE && ui.page != P_METRO && ui.page != P_CLICK && ui.page != P_TEMPO && ui.page != P_FLOW && ui.page != P_GFX &&
           ui.page != P_MASTER && ui.page != P_MASTER3 && ui.page != P_GLFO && ui.page != P_STATUS &&
           ui.page != P_STEP && ui.page != P_SCALE && ui.page != P_CHORDS && ui.page != P_CHAIN && ui.page != P_QUANT;   /* (SEQ: no list, 2026-11-25; a new page:
                                                  * none either, add it here) */   /* (Debug: no list, 2026-11-18; Master out, 2026-11-21) */
}
static void song_page_open(void)                 /* SAVE's page: LOAD first, on the song open (LOAD, SAVE TO start
                                                 * there) */
{
    ui.song_act = 0;
    ui.song_slot = (uint8_t)(proj_slot < NPROJ ? proj_slot : 0);
}
static void action_run(int a);
static void after_load(void);
static uint32_t proj_seed;
static void kit_factory(int k, uint8_t *img);
static void keys_fix(uint8_t *par, int dev);
/* an erased song's tape 1 (2026-11-27): a random factory kit, Loom too, quietly (no undo) */
static void erase_kit(uint32_t r)
{
    uint8_t img[KIT_LEN], *par = proj.trk[0].par;
    r ^= r << 13, r ^= r >> 17, r ^= r << 5;
    int k = (int)(r % (uint32_t)NFKITS);        /* (Loom too, 2026-11-27) */
    kit_factory(k, img);
    memcpy(par, img + NAME_LEN, NTP_SOUND);
    par[TP_ENGINE] = EG_DRUMLINE;
    memcpy(par + TP_DRUM0, img + NAME_LEN + NTP_SOUND, KIT_KEYS);
    keys_fix(par, 0);
    memcpy(proj.trk[0].name, img, NAME_LEN);
    proj.trk[0].name[NAME_LEN - 1] = 0;
}
static void do_erase_song(void)
{
    char t[16];
    int slot = ui.song_slot % NPROJ, open = slot == proj_slot, ok;
    num_s((uint32_t)slot + 1u, s_cat(t, "Song "));
    ok = project_erase(slot) == 0;
    if (ok && open) {                            /* the song open: emptied too (its tapes, its cuts), the slot free */
        engine_transport(0);
        engine_panic();
        project_device_get();
        project_defaults();
        project_device_put();
        memset(two_row, 0, sizeof two_row);
        project_random_any(plat_ms() * 2654435761u ^ proj_seed++);
        erase_kit(plat_ms() * 2246822519u ^ proj_seed++);   /* (tape 1: a random factory kit, 2026-11-27) */
        after_load();
        proj_slot = (uint8_t)slot;
        ui.dirty = 0;
        ((uint8_t *)proj.name)[7] = DM_NONE;     /* (no example song in it at the next load, 2026-11-26) */
        (void)save_project(slot);                /* (the empty song saved at once, quietly, 2026-11-25) */
    }
    say(ok ? "ERASED" : "ERASE FAILED", t);
}
static void do_save_song(void)                   /* SAVE on the projects' page: the song into the slot picked */
{
    char t[16];
    if (save_project(ui.ask_arg % NPROJ) == 0) {
        num_s((uint32_t)(ui.ask_arg % NPROJ) + 1u, s_cat(t, "Song "));
        say_tool = SAY_FLOPPY;                   /* (the popup: a floppy for its mark) */
        say("SAVED", t);
    }
}
static void song_run(void)                       /* SEL on SAVE's page: the action picked, on the song picked */
{
    ui.pick_slot = ui.pick_save = (uint8_t)(ui.song_slot % NPROJ);
    switch (ui.song_act % NSONG_ACT) {
    case 0: {                                    /* save: into another song's slot asked first */
        static char q[24];
        ui.ask_arg = (uint8_t)(ui.song_slot % NPROJ);
        if (ui.ask_arg != proj_slot && project_exists(ui.ask_arg)) {
            num_s((uint32_t)ui.ask_arg + 1u, s_cat(q, "OVERWRITE SONG "));
            s_cat(q + s_len(q), "?");
            ask(q, do_save_song);
        } else
            do_save_song();
        break;
    }
    case 1: action_run(A_LOAD_PROJ); break;
    default: {                                   /* erase: asked first */
        static char q[24];
        num_s((uint32_t)(ui.song_slot % NPROJ) + 1u, s_cat(q, "ERASE SONG "));
        s_cat(q + s_len(q), "?");
        ask(q, do_erase_song);
        break;
    }
    }
}
static uint8_t ui_last_pg[NPAGE_BTN];            /* each menu's page when it was left (0 the first: never yet) */
static void page_button(int b)
{
    if (b != B_GLO && b != B_LFO && is_fx(sel_trk()))   /* (FX I and FX II are Mix's strips: elsewhere the instrument
                                                  * again; Mix: Global: Sound's, 2026-12-02) */
        track_select(ui.last_inst);
    if (is_aux(sel_trk()) && (b == B_ENV || b == B_ARP))   /* (LFO: Global: Sound's, every tape's, 2026-12-02) */
        track_select(ui.last_inst);              /* (the conductor, the throws, WEAVE have no such page: the track
                                                  * played last, as Mix's FX strips do; each track's weave is its ARP's) */
    if ((b == B_ENV || b == B_LFO) && 0)
        say_no(b == B_ENV ? "NO ENVELOPE" : "NO LFO", "on a MIDI track");
    {                                            /* (the menu left: the page it was on, opened there next time) */
        int g = page_group(ui.page);
        if (g >= 0 && g < (int)NPAGE_BTN)
            ui_last_pg[g] = (uint8_t)(grp_index(ui.page) < 0 ? 0 : grp_index(ui.page));
    }
    for (uint32_t i = 0; i < NPAGE_BTN; i++)
        if (PAGE_BTN[i].btn == b) {
            int li = ui_last_pg[i] < group_n((int)i) ? ui_last_pg[i] : 0;
            ui.page = (uint8_t)(b == B_HOME ? P_ARRANGE : grp_page((int)i, li));   /* (the page left
                                                  * last in this menu) */
            ui.touched = -1;
            if (ui.page != P_ARRANGE)
                ui.seq_lat = 0;                  /* (the tape's tools live on the Tape page) */
            return;
        }
}
static void page_turn(int d)
{
    int g = page_group(ui.page), n = group_n(g), i = grp_index(ui.page);
    ui.page = (uint8_t)grp_page(g, clampi(i < 0 ? 0 : i + d, 0, n - 1));   /* (the ends stop it: no carousel) */
    ui.touched = -1;
}
/* GLO's Tempo: SEL tapped, the tempo from the taps (2026-11-16). The taps of the last 3 seconds (a pause over 2 s
 * starts afresh), their tempo the line through them (least squares: every tap counts, a late or early one little);
 * a tap far off the beat (under 0.6 or over 1.6 of it: a missed or doubled tap) starts again from the last two */
#define TAP_N 16
static uint32_t tap_t[TAP_N];
static int tap_n;
static void tap_tempo(void)
{
    uint32_t now = plat_ms();
    if (tap_n && now - tap_t[tap_n - 1] > 2000u)
        tap_n = 0;
    if (tap_n >= 2) {
        uint32_t beat = (tap_t[tap_n - 1] - tap_t[0]) / (uint32_t)(tap_n - 1), d = now - tap_t[tap_n - 1];
        if (d * 10u < beat * 6u || d * 10u > beat * 16u) {
            tap_t[0] = tap_t[tap_n - 1];
            tap_n = 1;
        }
    }
    while (tap_n && now - tap_t[0] > 3000u) {      /* (the last 3 seconds) */
        for (int i = 1; i < tap_n; i++)
            tap_t[i - 1] = tap_t[i];
        tap_n--;
    }
    if (tap_n == TAP_N) {
        for (int i = 1; i < tap_n; i++)
            tap_t[i - 1] = tap_t[i];
        tap_n--;
    }
    tap_t[tap_n++] = now;
    tap_last = now;
    seq.free_sync = 1;                           /* (stopped: the click on the tap, not where the old tempo had it) */
    if (tap_n >= 2) {                              /* the slope of time over the tap's number: ms a beat */
        float mi = (float)(tap_n - 1) * 0.5f, mt = 0.0f, num = 0.0f, den = 0.0f;
        for (int i = 0; i < tap_n; i++)
            mt += (float)(tap_t[i] - tap_t[0]);
        mt /= (float)tap_n;
        for (int i = 0; i < tap_n; i++) {
            float di = (float)i - mi;
            num += di * ((float)(tap_t[i] - tap_t[0]) - mt);
            den += di * di;
        }
        if (den > 0.0f && num > 0.0f) {
            int x10 = (int)(600000.0f / (num / den) + 0.5f);
            set_tempo_x10(x10);                  /* (no popup: the page's BPM shows it, 2026-11-16) */
            tap_over = x10 > 2200;               /* (faster than it goes: ">220") */
        }
    }
}
static void button_down(int b)
{
    if (b == B_PLAY)
        play_press();
    if (b == B_SEL && ui.page == P_METRO && !ui.ask && !lst.open && !seq.ext)
        tap_tempo();                             /* (on the press: the tap's time exact) */
}
static void button_up(int b)
{
    if (lst.open && b == PAGE_BTN[page_group(ui.page)].btn && b != B_HOME) {
        ui.ask = 0;
        lst.open = 0;
        return;
    }
    if (b != B_HOME && b != B_SEL && b != B_SAVE && b != B_REC && b != B_PLAY && b != B_OCTDN && b != B_OCTUP) {
        ui.ask = 0;
        lst.open = 0;
        page_button(b);
        return;
    }
    switch (b) {
    case B_REC:
        rec_tap();
        break;
    case B_SEL:
        if (ui.ask) {
            if (!ask_gauge_on())                 /* (the gauge: only the needle answers) */
                ask_end(1);
        }
        else if (lst.open)
            list_sel();
        else if (ui.page == P_SAVE)
            song_run();
        else if (ui.page == P_SREC && sampler_on())   /* (the sampler: SEL is DONE, 2026-11-18) */
            sampler_sel();
        else if (ui.page == P_ARRANGE) {          /* HOME: the tape's tools (KNOB 1 to the punch-in FX), or both off
                                                  * again (2026-11-20: SEQ is the step sequencer's) */
            int open = seq_tools() || pfx_mode();
            ui.seq_lat = (uint8_t)(!open && !tools_pfx_last);   /* (as left last: the tools or the punch-in FX) */
            ui.pfx = (uint8_t)(!open && tools_pfx_last);
            ink_follow();
        } else if (sel_has_list())
            list_open();
        break;
    case B_HOME:
        if (ui.ask) {
            if (ui.page != P_SAVE)
                ask_end(0);
        }
        else if (lst.open)
            lst.open = 0;
        else {
            if (chain_running())                 /* (HOME ends the Scene Chain playing, as the sequencer's, the user
                                                  * 2026-12-14) */
                chain_stop();
            page_button(B_HOME);
            ui.seq_lat = 0;                      /* (HOME tapped: the tape's tools and the punch-in FX close; held
                                                  * as a shift it closes nothing) */
            ui.pfx = 0;
            ink_follow();
        }
        break;
    case B_SAVE:
        if (ui.page == P_SREC && sampler_on())  /* (the sampler: SAVE pressed by mistake there, ignored, 2026-11-20) */
            break;
        ui.ask = 0;                              /* the songs' page (saved only by its SAVE, 2026-11-18) */
        lst.open = 0;
        song_page_open();
        page_button(B_SAVE);
        break;
    default:
        break;
    }
}
/* OCT+ / OCT-: tapped twice, the keys' octave; held, the keys' track bent (GLO's BEND DEPTH and BEND SPEED) */
#define OCT_DBL_MS 350u                          /* a tap: let go within this; a second press within this of it */
static void oct_shift(int d)
{
    char t[8];
    int o = clampi(key_oct() + d, -4, 4);
    key_oct_set(o);                              /* (the track's own: each tape keeps its octave) */
    for (int i = 0; i < NKEYS; i++)              /* (a basic sequence held: on at the new octave, 2026-11-27) */
        if (ui.kmode[i] == KM_STEP && !(ui.knote[i] >> 3) && (ui.knote[i] & 7) < 6 && !is_drum(ui.knote[i] & 7))
            seq.stp_osh[ui.knote[i] & 7] = (int8_t)(12 * key_oct());
    mark_dirty();
    t[0] = o < 0 ? '-' : '+';
    t[1] = (char)('0' + (o < 0 ? -o : o));
    t[2] = 0;
    say("OCTAVE", t);
}
static void oct_bend_send(int trk, int cents)    /* heard, and recorded (a take on: onto the tape, as a knob's move) */
{
    engine_key_bend(trk, cents, BEND_MS[bend_speed()]);
    if (seq.rec && playing() && seq.tape_mode)
        seq_rec_knob(&seq, trk, TP_KBEND + bend_speed() + (cents > 127 || cents < -127 ? NBEND_MS : 0),
                     BEND_ZERO + (cents > 127 || cents < -127 ? cents / 2 : cents));   /* (past 127: two cents a step) */
}
static void oct_bend_to(int up)                  /* up 1, down 0; -1 back */
{
    int trk = sel_trk();
    if (up < 0) {
        if (ui.oct_bend)
            oct_bend_send(ui.oct_btrk, 0);
        ui.oct_bend = 0;
        return;
    }
    if (is_aux(trk))
        trk = inst_trk();
    if (trk < 0 || trk >= NTRK || is_drum(trk))
        return;
    if (ui.oct_bend && ui.oct_btrk != trk)
        oct_bend_send(ui.oct_btrk, 0);
    ui.oct_btrk = (uint8_t)trk;
    ui.oct_bend = (uint8_t)(up + 1);
    oct_bend_send(trk, up ? bend_depth() : -bend_depth());
}
static void oct_down(int b)
{
    int u = b == B_OCTUP;
    uint32_t now = plat_ms();
    if (ui.oct_tap_t[u] && now - ui.oct_tap_t[u] < OCT_DBL_MS) {   /* the second tap: the octave, no bend */
        ui.oct_tap_t[u] = 0;
        ui.oct_dbl |= (uint8_t)(1u << u);
        oct_shift(u ? 1 : -1);
        return;
    }
    oct_bend_to(u);
}
static void oct_up(int b)
{
    int u = b == B_OCTUP, o = b == B_OCTUP ? B_OCTDN : B_OCTUP;
    uint32_t now = plat_ms();
    if (ui.oct_dbl >> u & 1u) {
        ui.oct_dbl &= (uint8_t)~(1u << u);
        ui.oct_tap_t[u] = 0;
        return;
    }
    ui.oct_tap_t[u] = now - ui.btn_t[b] < OCT_DBL_MS ? (now ? now : 1u) : 0u;
    if (ui.oct_bend == u + 1) {                  /* (the other still held: its bend) */
        if (ui.btn >> o & 1u && !(ui.oct_dbl >> (1 - u) & 1u))
            oct_bend_to(1 - u);
        else
            oct_bend_to(-1);
    }
}
#define CARD_MS 900u
#define KEY_LONG_MS 900u
static void holds(void)
{
    uint32_t now = plat_ms();
    for (int b = 0; b < NB; b++)
        if (ui.btn == 1u << b && !ui.keys && b != B_HOME && b != B_OCTDN && b != B_OCTUP && !(ui.btn_used >> b & 1u) &&
            !(b == B_SEL && (ui.page == P_SAVE || (ui.page == P_SREC && sampler_on()))) &&   /* (Projects: SEL is GO,
                                                  * the sampler's DONE, however long it is held) */
            now - ui.btn_t[b] >= CARD_MS) {
            ui.btn_used |= 1u << b;              /* (held long: its tap does nothing; the help cards: gone) */
        }
    if (home_held() && now - ui.btn_t[B_HOME] >= CARD_MS)
        ui.btn_used |= 1u << B_HOME;
    if (ui.solo && seq.mute != (uint16_t)(((1u << NSEQT) - 1u) & ~ui.solo)) {   /* a scene changed the mutes under a
                                                                              * solo: its mutes to go back to, the solo kept */
        ui.solo_mute = seq.mute;
        seq.mute = (uint16_t)(((1u << NSEQT) - 1u) & ~ui.solo);
    }
    for (int k = 0; k < NKEYS; k++)               /* Mix: a track's key held: solo while held */
        if ((ui.keys >> k & 1u) && ui.kmode[k] == KM_SOLO && ui.knote[k] < NSEQT && !(ui.solo >> ui.knote[k] & 1u) &&
            now - ui.key_t[k] >= STEP_TAP_MS)        /* (more held: more soloed) */
            solo_begin(ui.knote[k]);
}

/* -------------------------------------------------------------- knobs --- */
static void glfo_knob(int k, int32_t e)          /* the master LFO: KNOB 1 its kind, 2 its rate, 3 its depth (every tape) */
{
    const uint8_t *g = proj.trk[AUX_BRAIN].par;
    if (k == 0 || (k == 1 && glfo_kind())) {     /* (2026-12-13: KNOB 1 on / off, 2 the kind; 3 rate, 4 depth) */
        int kd = k == 0 ? (e > 0 ? (glfo_kind() ? glfo_kind() : glfo_last) : (glfo_kind(), 0))
                        : GLFO_ORD[clampi(glfo_pos(glfo_kind()) + (e > 0 ? 1 : -1), 0, NGLFO_KIND - 2)];   /* (in GLFO_ORD's order) */
        set_tp(AUX_BRAIN, TP_LTYPE, GLFO_KSHAPE[kd]);
        set_tp(AUX_BRAIN, TP_LDEST, GLFO_KDEST[kd]);
        set_tp(AUX_BRAIN, TP_LX, 15);            /* (all six tapes) */
        set_tp(AUX_BRAIN, TP_LX2, 3);
        set_tp(AUX_BRAIN, TP_P1, 0);             /* (a kit: every sound) */
        if (kd && g[TP_LAMT] <= 64)
            set_tp(AUX_BRAIN, TP_LAMT, 64 + 24);
    } else if (k == 3 && glfo_kind())            /* (2026-12-13: 4 the rate, 3 the depth) */
        set_tp(AUX_BRAIN, TP_LSPEED, clampi(g[TP_LSPEED] + (int)e, 0, 127));
    else if (k == 2 && glfo_kind())
        set_tp(AUX_BRAIN, TP_LAMT, 64 + clampi((g[TP_LAMT] > 64 ? g[TP_LAMT] - 64 : 0) + (int)e, 0, 63));
}
static void gfx_apply(void)                      /* Global FX into the engine */
{
    for (int i = 0; i < 2; i++) {                /* (one since 2026-12-02: the second off) */
        eng_gfx[2 * i] = (uint8_t)(i ? 0 : gfx_type(i));
        eng_gfx[2 * i + 1] = (uint8_t)(i ? 0 : gfx_amt(i));
    }
}
static void gfx_knob(int k, int32_t e)           /* Background Noise (2026-12-14): KNOB 1 on/off (as Tuning), KNOB 2
                                                  * the noise, KNOB 3 how much */
{
    uint8_t *p = &proj.trk[AUX_WEAVE].par[TP_E1];
    if (k == 0) {
        const int on = e > 0;
        if (on == (gfx_type(0) != 0))
            return;
        if (on) {
            p[0] = gfx_last;
            if (!p[1])
                p[1] = 50;
        } else {
            gfx_last = (uint8_t)gfx_type(0);
            p[0] = GX_OFF;
        }
    } else if (k == 1) {
        int t = (gfx_type(0) ? gfx_type(0) : gfx_last) + (e > 0 ? 1 : -1);
        if (t == GX_RAIN)                        /* (rain gone, 2026-12-04: stepped over) */
            t += e > 0 ? 1 : -1;
        if (t < 1 || t >= NGX)
            return;                              /* (no carousel, no "off": KNOB 1 is the switch) */
        gfx_last = (uint8_t)t;
        if (gfx_type(0))
            p[0] = (uint8_t)t;
    } else if (k == 2)
        p[1] = (uint8_t)clampi(gfx_amt(0) + (int)e, 0, 100);
    else
        return;
    gfx_apply();
    mark_dirty();
}
static void master_knob(int k, int32_t e)
{
    int m = mst_knob(ui.page, k), v;
    if (m == MS_RSV3)
        return;                                  /* (EQ: three knobs) */
    if (m == MS_PUMP_BY)
        e = e > 0 ? 1 : -1;                      /* (a name: one a detent) */
    v = clampi(proj.master[m] + e, 0, master_max(m));
    if (v == proj.master[m])
        return;                                  /* (a knob past its end: no undo step, no CC) */
    undo_master();
    proj.master[m] = (uint8_t)v;
    engine_master(m, v);
    cc_out_master(m);
    mark_dirty();
}
static void setup_knob(int k, int32_t e)         /* Setup's two rows (pages.c two_rows_knobs) */
{
    if (ACT_ROW == 0) {
        if (k == 0) {                            /* HARDCORE (LIGHTS' place: always on, 2026-11-21) */
            int on = e > 0;
            if (on == !!(proj.rsv[3] & HARDCORE))
                return;
            proj.rsv[3] = (uint8_t)(on ? proj.rsv[3] | HARDCORE : proj.rsv[3] & ~HARDCORE);
            if (on)
                say("LIKE REAL TAPE", "NO UNDO");
        }
        else if (k == 1) {
            proj.tune_rsv[2] = (uint8_t)clampi(bright_level() + (int)e, 1, 10);   /* (a step a detent: knob_do
                                                  * leaves it unaccelerated, 2026-11-18) */
            bright_apply();                      /* (the colours dimmed: everything drawn again, 2026-11-26) */
            ui_redraw_all();
        } else if (k == 2)
            theme_step(e > 0 ? 1 : -1);
        else                                     /* (the tutorial gone, 2026-11-27) */
            return;
    } else if (k == 0) {
        return;                                  /* (USB AUDIO: always full, 2026-11-21) */
    } else if (k == 1) {
#if FM1B_USB_HOST
        plat_usb_host(e > 0), usb_want = (int8_t)(e > 0);                    /* (not saved: every start is the computer's, as the update needs) */
#endif
        return;
    } else
        return;
    mark_dirty();
}
static void stp_preview(int t, int s);
static void status_knob(int k, int32_t e)        /* System Settings (2026-12-02): HARDCORE, BRIGHT, the USB port */
{
    if (k == 0) {                                /* (as the heart, 2026-12-13: turned up it fills, full it is on and
                                                  * pulses; down: off at once, or less full) */
        const int hc = (proj.rsv[3] & HARDCORE) != 0;
        if (hc) {
            if (e < 0)
                proj.rsv[3] = (uint8_t)(proj.rsv[3] & ~HARDCORE), hc_fill = 0;
            return;
        }
        if (hc_t && plat_ms() - hc_t < 900u)
            return;
        hc_fill = (uint8_t)clampi(hc_fill + (e > 0 ? 1 : -1), 0, HEART_N);
        if (hc_fill < HEART_N)
            return;
        proj.rsv[3] = (uint8_t)(proj.rsv[3] | HARDCORE);
        hc_fill = 0, hc_t = plat_ms() | 1u;
        say("LIKE REAL TAPE", "NO UNDO");
    } else if (k == 1) {
        proj.tune_rsv[2] = (uint8_t)clampi(bright_level() + (int)e, 1, 10);
        bright_apply();
        ui_redraw_all();
    } else                                       /* (USB PORT, MIDI OUT: the page MIDI, 2026-12-18) */
        return;
    mark_dirty();
}
/* GLO's Tempo: KNOB 1 the BPM, 2 when it clicks, 3 its sound (heard as it turns) */
static void metro_knob(int k, int32_t e)
{
    int d = (int)e;                              /* (every detent counts: a fast turn moves as far) */
    if (k == 0) {                                /* (GLO's Tempo: KNOB 1 the meter, 2026-11-18) */
        int p = 0;
        while (p < NMETER - 1 && METER_ORD[p] != meter_i())
            p++;
        proj.rsv[8] = METER_ORD[clampi(p + (d > 0 ? 1 : -1), 0, NMETER - 1)];
        meter_apply();
    } else if (k == 1) {                         /* (KNOB 2 the BPM, whole steps) */
        set_tempo_x10(((int)proj.tempo_x10 + 5) / 10 * 10 + d * 10);   /* (e: accelerated already) */
        return;
    } else if (k == 3) {   /* (the sound: Metronome's KNOB 2, 2026-12-13) */
        int p = 0;
        while (p < NMETRO_PICK - 1 && METRO_PICK[p] != metro_sound())
            p++;
        {
            int sv = METRO_PICK[clampi(p + d, 0, NMETRO_PICK - 1)];
            sv = sv == 0 ? 1 : sv == 1 ? 0 : sv;     /* (stored swapped: metro_sound) */
            proj.rsv[3] = (uint8_t)((proj.rsv[3] & ~0x1Eu) | (uint32_t)sv << 1);
        }
        engine_metro_sound(metro_sound(), 1);
    } else if (k == 2) {
        proj.metronome = (uint8_t)clampi(proj.metronome + d, 0, 2);
        engine_metronome(proj.metronome);
    } else
        return;                                  /* (the count-in a bar always) */
    mark_dirty();
}
/* SAVE's knobs: one turn is one act (GO, YES, NO): a knob's detents count again only after 400 ms without one; and a
 * knob that just answered a question moves nothing until it has rested so */
static uint32_t save_kt[4];
static uint32_t gauge_rest_t;                    /* (a gauge's answer elsewhere than Projects: when) */
static uint8_t save_hold;                        /* the knob (1 + k) that answered: its turn goes on */
static int save_fresh(int k)
{
    uint32_t now = plat_ms();
    int f = now - save_kt[k] > 400u;
    save_kt[k] = now;
    return f;
}
/* SAVE's songs: KNOB 1 what SEL does, 2 the song (load, save to) */
static void song_knob(int k, int32_t e)
{
    int d = (int)e;                              /* (every detent counts) */
    int fresh = save_fresh(k);
    if (save_hold == k + 1) {
        if (!fresh)
            return;
        save_hold = 0;
    }
    if (k == 1)                                  /* (KNOB 1 the song, KNOB 2 what SEL does: GO is SEL, 2026-11-17) */
        ui.song_act = (uint8_t)clampi(ui.song_act + d, 0, NSONG_ACT - 1);
    else if (k == 0 && song_act_slot())
        ui.song_slot = (uint8_t)clampi(ui.song_slot + d, 0, NPROJ - 1);
}
static void act_scramble(void);
/* EDIT's Sound: KNOB 1 the engine, 2 the preset, 4 scramble (each detent a new sound) */
static void act_kit(int k);
static void act_save_kit(int slot);
static void sampler_sel(void);
static void sampler_open(void);                  /* (sampler.c) */
static void erase_sample_ix(int i);              /* (sampler.c) */
static void sampler_close(void);
static void sampler_knob(int k, int32_t e);
static void sampler_service(void);
static void sampler_erase_ask(void);
static void act_save_preset(int slot);
/* the song's favorites (seq/tape.h T->fav, saved with the song, gone with it): Instrument's FAVORITE keeps the
 * track's sound (its preset as turned: every knob) in the first free one (all taken: the next in turn, asked first);
 * the ENGINE knob's last place, "favorites", gives them to PRESET */
static uint8_t fav_slot;
static void fav_store(void)
{
    int trk = sel_trk(), s = fav_slot % TAPE_NFAV;
    char t[8];
    patch_of(trk, pats.tape.fav[s]);
    mark_dirty();
    (void)t;
    say("ADDED TO FAVORITES", 0);
}
static void fav_save(int trk)
{
    static uint8_t fav_next;
    int s, free_s = -1;
    for (s = 0; s < TAPE_NFAV && free_s < 0; s++)
        if (pats.tape.fav[s][0] != 1u)
            free_s = s;
    (void)trk;
    if (free_s >= 0) {
        fav_slot = (uint8_t)free_s;
        fav_store();
        return;
    }
    fav_slot = (uint8_t)(fav_next++ % TAPE_NFAV);
    {
        static char q[32];
        q[0] = 0;
        num_s((uint32_t)fav_slot + 1u, s_cat(q, "REPLACE FAVORITE F"));
        s_cat(q + s_len(q), "?");
        ask(q, fav_store);
    }
}
static void fav_apply(int trk, int f)            /* favorite f onto the track: every knob of its sound, its name */
{
    const uint8_t *q = pats.tape.fav[f];
    uint8_t *par = proj.trk[trk].par;
    if (q[0] != 1u)
        return;
    undo_sound(trk);
    for (int i = 0; i < NTP_SOUND; i++)
        par[i] = q[PATCH_SND + i];
    par[TP_O2FINE] = q[PATCH_FINE];
    for (int i = 0; i < NAME_LEN; i++)
        proj.trk[trk].name[i] = (char)q[PATCH_NAME + i];
    engine_set_all(trk);
    tape_inst_keep(trk);                         /* (as a preset: the tape's notes under the head take it, else they
                                                  * played their recorded sound again, 2026-11-25) */
    mark_dirty();
}
/* Instrument's sounds (2026-11-27): the i-th of category c onto the tape (a kit, a sample kit or sample, a factory or a
 * user preset); its engine as the sound needs */
static void cat_apply(int trk, int c, int i)
{
    if (trk >= NTRK || i < 0 || i >= cat_n(c))
        return;
    cat_last[trk] = (int8_t)(i + 1);
    if (c == CAT_DRUMS) {
        if (!is_drum(trk))
            set_tp(trk, TP_ENGINE, EG_DRUMLINE);
        ui.pick_kit = (uint8_t)i;
        act_kit(i);
    } else if (c == CAT_SAMPLER) {               /* (a sample: its own settings of the last time, uset_onto) */
        uint8_t *par = proj.trk[trk].par;
        const int v = i < SMP_NUKIT ? smp_slots() + i : cat_smp(i - SMP_NUKIT);
        const char *nm = cat_label(c, i);
        int q;
        if (v < 0)
            return;
        if (par[TP_ENGINE] != EG_SAMPLE)
            set_tp(trk, TP_ENGINE, EG_SAMPLE);
        undo_sound(trk);
        par[TP_E1] = (uint8_t)v;
        uset_onto(par);
        par[TP_SEND1] = par[TP_SEND2] = 0;       /* (no FX sends, 2026-12-04) */
        for (q = 0; q < NAME_LEN - 1 && nm[q]; q++)
            proj.trk[trk].name[q] = nm[q];
        proj.trk[trk].name[q] = 0;
        engine_set_all(trk);
        tape_inst_keep(trk);
        mark_dirty();
    } else if (c == CAT_FAV && cat_fav(i) >= NUSER_PRESETS) {   /* a user kit (2026-11-27) */
        if (!is_drum(trk))
            set_tp(trk, TP_ENGINE, EG_DRUMLINE);
        act_kit(NFKITS + cat_fav(i) - NUSER_PRESETS);
    } else if (c == CAT_FAV) {
        const int u = cat_fav(i);
        if (u >= 0 && preset_apply(trk, NPRESETS + u))
            ui.preset_i = (uint16_t)(NPRESETS + u);
    } else {
        const int k = pre_ix(CAT_PRE[CAT_FIRST[c] + i]);
        if (k >= 0) {
            preset_apply(trk, k);
            ui.preset_i = (uint16_t)k;
        }
    }
    snd_edited &= (uint8_t)~(1u << trk);
    snd_fav = (uint8_t)(c == CAT_FAV ? snd_fav | 1u << trk : snd_fav & ~(1u << trk));
}
static void ask_gauge(const char *q, void (*yes)(void));
static void do_save_preset(void);
static void do_save_kit(void);
static void act_kit(int k);
static uint32_t save_ask_t;                      /* SAVE PRESET turned: when (a pause after it asks) */
static void save_ask_service(void)
{
    if (!save_ask_t || plat_ms() - save_ask_t < 900u || ui.ask)
        return;
    save_ask_t = 0;
    if (ui.page != P_ENGINE || is_aux(sel_trk()))
        return;
    if (is_drum(sel_trk())) {                    /* a kit: the user kits K1..K8 (2026-11-27) */
        const int sl = ui.pick_kslot % NUSER_KITS;
        char q[40], *e;
        ui.ask_arg = (uint8_t)sl;
        if (user_kit_name[sl][0]) {
            int j = 0;
            e = num_s((uint32_t)sl + 1u, s_cat(q, "REPLACE K"));
            *e++ = ' ';
            while (j < NAME_LEN - 1 && user_kit_name[sl][j]) {
                const char ch = user_kit_name[sl][j++];
                *e++ = (char)(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
            }
            *e++ = '?';
            *e = 0;
        } else
            s_cat(num_s((uint32_t)sl + 1u, s_cat(q, "SAVE AS K")), "?");
        ask_gauge(q, do_save_kit);
        return;
    }
    {
        const int sl = ui.pick_slot % NUSER_PRESETS;
        char q[40], *e;
        ui.ask_arg = (uint8_t)sl;
        if (user_presets[sl].name[0]) {
            int j = 0;
            e = num_s((uint32_t)sl + 1u, s_cat(q, "REPLACE U"));
            *e++ = ' ';
            while (j < NAME_LEN - 1 && user_presets[sl].name[j]) {   /* (the name in capitals, as the questions) */
                const char ch = user_presets[sl].name[j++];
                *e++ = (char)(ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
            }
            *e++ = '?';
            *e = 0;
        } else
            s_cat(num_s((uint32_t)sl + 1u, s_cat(q, "SAVE AS U")), "?");
        ask_gauge(q, do_save_preset);
    }
}
static void sound_knob(int k, int32_t e)
{
    int trk = sel_trk(), d = e > 0 ? 1 : -1;
    if (is_aux(trk) || trk >= NTRK)
        return;
    if (k == 0) {                                /* CATEGORY: the next kind, its first sound at once */
        int it, c = cat_now(trk, &it), nc = clampi(c + d, 0, NCAT - 1);
        if (nc == c)
            return;
        cat_pick[trk] = (uint8_t)(nc + 1);
        if (cat_n(nc) > 0) {
            cat_apply(trk, nc, 0);
            cat_pick[trk] = (uint8_t)(nc + 1);
        }
    } else if (k == 1) {                         /* PRESET: the category's next sound (every detent counts) */
        int it, c = cat_now(trk, &it), n = cat_n(c);
        int to = it < 0 ? (d > 0 ? 0 : n - 1) : clampi(it + (int)e, 0, n - 1);
        if (n > 0 && to != it) {
            cat_apply(trk, c, to);
            cat_pick[trk] = (uint8_t)(c + 1);
        }
    } else if (k == 2 && ui.page == P_SOUND) {   /* Favorites: the bin, filled turning; full: the one picked gone
                                                  * (no question, 2026-11-27) */
        static uint32_t rest;                    /* (deleted: turns ignored a while, the detents queued meanwhile too,
                                                  * 2026-11-27: the bin stayed half full) */
        int it, c = cat_now(trk, &it);
        if ((c != CAT_FAV && c != CAT_SAMPLER) || cat_n(c) <= 0 || it < 0)
            return;
        if (rest && plat_ms() - rest < 900u)
            return;
        rest = 0;
        bin_fill = (uint8_t)clampi(bin_fill + d, 0, HEART_N);
        if (bin_fill < HEART_N)
            return;
        bin_fill = 0;
        bin_t = plat_ms() | 1u;
        if (c == CAT_SAMPLER) {                  /* a sample kit emptied; a sample erased, its room free (2026-11-27) */
            if (it < SMP_NUKIT) {
                memset(smp_ukit[it], 0, sizeof smp_ukit[it]);
                memset(smp_kkey[it], 0, sizeof smp_kkey[it]);
                uset_touch();
            } else if (cat_smp(it - SMP_NUKIT) >= 0)
                erase_sample_ix(cat_smp(it - SMP_NUKIT));
            cat_last[trk] = 0;
            if (it >= SMP_NUKIT && cat_n(c) > 0)     /* (the one now in its place on the tape: the list stays put) */
                cat_apply(trk, c, it < cat_n(c) ? it : cat_n(c) - 1);
            rest = plat_ms() | 1u;
            return;
        }
        {
            const int u = cat_fav(it);
            if (u >= NUSER_PRESETS) {            /* a user kit: its slot empty */
                uint8_t img[KIT_LEN];
                for (int q = 0; q < KIT_LEN; q++)
                    img[q] = 0;
                kit_save(u - NUSER_PRESETS, img);
            } else if (u >= 0) {
                user_presets[u].name[0] = 0;
                presets_save();
            }
            snd_fav &= (uint8_t)~(1u << trk);
            cat_last[trk] = 0;
            if (cat_n(c) > 0) {                  /* (the one now in its place on the tape: the list stays put, the top
                                                  * or the bottom one gone too, 2026-11-27) */
                cat_apply(trk, c, it < cat_n(c) ? it : cat_n(c) - 1);
                cat_pick[trk] = (uint8_t)(c + 1);
            }
            rest = plat_ms() | 1u;
        }
    } else if (k == 2) {                         /* SAVE PRESET (Adjust's upper row, FAVORITE until 2026-11-27): the
                                                  * place; a pause asks */
        if (is_drum(trk))                        /* (a kit: the user kits' place, 2026-11-27) */
            ui.pick_kslot = (uint8_t)clampi(ui.pick_kslot % NUSER_KITS + d, 0, NUSER_KITS - 1);
        else
            ui.pick_slot = (uint8_t)clampi(ui.pick_slot % NUSER_PRESETS + d, 0, NUSER_PRESETS - 1);
        save_ask_t = plat_ms() | 1u;
    } else if (k == 3) {
        act_scramble();
        say("SCRAMBLED", 0);
    }
}
/* EDIT's Engine (2026-11-27): another synth engine, the rest of the sound kept (its envelopes, filter, effects); the
 * engine's own knobs from its defaults */
static void eng_swap(int trk, int eg)
{
    uint8_t def[NTP], *par = proj.trk[trk].par;
    undo_sound(trk);
    sound_default(def, eg);
    par[TP_ENGINE] = (uint8_t)eg;
    for (int i = 0; i < 4; i++)
        par[TP_E1 + i] = def[TP_E1 + i], par[TP_X1 + i] = def[TP_X1 + i];
    engine_set_all(trk);
    tape_inst_keep(trk);
    mark_dirty();
    mark_edited(trk);
}
static void heart_turn(int trk, int d)          /* Combination's heart (KNOB 3, 2026-11-27): filled, the sound a
                                                  * favorite in the first free place (a kit: K1..K8) */
{
    static int8_t last = -1;
    if (last != trk)
        heart_fill = 0, last = (int8_t)trk;
    if (!(snd_edited >> trk & 1u) || (heart_t && plat_ms() - heart_t < 900u))
        return;
    heart_fill = (uint8_t)clampi(heart_fill + d, 0, HEART_N);
    if (heart_fill < HEART_N)
        return;
    {
        int sl = -1;
        if (is_drum(trk)) {
            for (int u = NUSER_KITS - 1; u >= 0; u--)
                if (!user_kit_name[u][0])
                    sl = u;
        } else
            for (int u = NUSER_PRESETS - 1; u >= 0; u--)
                if (!user_presets[u].name[0])
                    sl = u;
        if (sl < 0) {
            heart_fill = HEART_N - 1;
            say_no("FAVORITES FULL", "");
            return;
        }
        if (is_drum(trk)) {
            ui.ask_arg = (uint8_t)sl;
            do_save_kit();
        } else {
            save_user_preset(sl);                /* (it says NEW FAVORITE) */
        }
        snd_edited &= (uint8_t)~(1u << trk);
        snd_fav |= (uint8_t)(1u << trk);         /* ("favorite" under the name; the heart pulses, 2026-11-27) */
        heart_t = plat_ms() | 1u, heart_trk = (int8_t)trk, heart_new = 1;
        heart_fill = 0;
    }
}
static void refine_knob(int k, int32_t e)
{
    const int trk = sel_trk(), d = e > 0 ? 1 : -1;
    const int eg = trk < NTRK ? proj.trk[trk].par[TP_ENGINE] % NENGINE : -1;
    if (trk >= NTRK || is_aux(trk))
        return;
    if (k == 1) {                                /* (the heart on KNOB 2, 2026-12-18) */
        heart_turn(trk, d);
        return;
    }
    if (is_drum(trk)) {                          /* a kit: RANDOM, the key played last; the die filled first as the
                                                  * heart, full: rolled, it pulses, no popup (2026-12-15) */
        if (k == 3 && !(dice_t && plat_ms() - dice_t < 900u)) {
            dice_fill = (uint8_t)clampi(dice_fill + d, 0, HEART_N);
            if (dice_fill >= HEART_N) {
                act_scramble();
                dice_fill = 0;
                dice_t = plat_ms() | 1u, dice_new = 1;
            }
        }
        return;
    }
    if (k == 0 && model_param(eg) >= 0) {        /* (KNOB 1 the model; the engine no longer turned, 2026-12-18) */
        const int mp = model_param(eg), was = proj.trk[trk].par[mp];
        set_tp(trk, mp, was + d);
        if (proj.trk[trk].par[mp] != was)
            mark_edited(trk);
    }
}
/* Tuning: KNOB 1 the note name, KNOB 2 its cents (every octave's: -50..+50), KNOB 4 on or off; a key picks its note
 * name (and plays) */
static void tune_set(int n, int c)
{
    c = clampi(c, -TUNE_CENTS, TUNE_CENTS);
    if (proj.tune[n] == c)
        return;
    proj.tune[n] = (int8_t)c;
    if (c && !proj.tune_on)                       /* (a key detuned: the tuning on, to hear it) */
        proj.tune_on = 1;
    tune_apply();
    mark_dirty();
}
static void tune_knob(int k, int32_t e)
{
    if (k > 0 && !proj.tune_on)                  /* (off: nothing changes, 2026-11-20) */
        return;
    if (k == 1) {                                /* (KNOB 1 the switch, then the note, its cents) */
        ui.tune_k = (uint8_t)clampi(ui.tune_k % 12 + (e > 0 ? 1 : -1), 0, 11);   /* (no carousel, 2026-11-27) */   /* (no popup: the key lit says it,
                                                  * 2026-11-17) */
    } else if (k == 2) {
        tune_set(ui.tune_k % 12, proj.tune[ui.tune_k % 12] + (int)e);
    } else if (k == 0) {
        proj.tune_on = (uint8_t)(e > 0);
        tune_apply();
        mark_dirty();                            /* (no popup: the frame says it, 2026-11-16) */
    }
}
static void debug_knob(int k, int32_t e)         /* Debug (2026-11-18: two cores always; one only as app.c falls back to it
                                                  * after the second crashed): KNOB 1 the screen's buffer (2026-11-21) */
{
    if (k != 0)
        return;
    if (e > 0 && (proj.rsv[3] & LCD_DBL)) {      /* (past "double": the panel's test, 2026-11-21) */
        dbl_test();
        return;
    }
    proj.rsv[3] = (uint8_t)(e > 0 ? proj.rsv[3] | LCD_DBL : proj.rsv[3] & ~LCD_DBL);
    mark_dirty();
}
static void fx_pick(int trk, int d)              /* the effect (the reverb's modes among them): only those the slot can do */
{
    int t = proj.trk[trk].par[TP_ENGINE] % NFXPICK;
    for (int tries = 0; tries < NFXPICK; tries++) {
        t = clampi(t + d, 0, NFXPICK - 1);
        if (fx_pick_ok(trk, t))
            break;
    }
    if (fx_pick_ok(trk, t))
        set_tp(trk, TP_ENGINE, t);               /* (no message: the knob says it) */
}
static void aux_knob(int trk, int k, int32_t e)
{
    const uint8_t *par = proj.trk[trk].par;
    int p = tp_page_param(ui.page, k, trk), hi = 127;
    if (p < 0)
        return;
    if (p == TP_E3 && fx_pick_type(par[TP_ENGINE] % NFXPICK) == FXT_DELAY) {   /* a delay's repeats: one a detent
                                                  * (1 .. 16 on 0 .. 127: eight detents each before, 2026-12-02) */
        const int n = clampi(1 + par[p] * 15 / 127 + (int)e, 1, 16);
        set_tp(trk, p, ((n - 1) * 127 + 14) / 15);
        return;
    }
    set_tp(trk, p, clampi(par[p] + e, 0, hi));
}
static void knob_do(int k, int32_t e)
{
    int trk = sel_trk(), p;
    if (ui.page == P_SETUP && ACT_ROW == 0 && k == 1) {   /* (the brightness: its detents as turned, no speed-up,
                                                  * 2026-11-18) */
        touch(k);
        setup_knob(k, e);
        return;
    }
    if (ui.page == P_MIX && k == 0) {            /* Mix: KNOB 1 the tape, a detent a tape, no speed-up (the user
                                                  * 2026-12-15; PRESETS before) */
        touch(k);
        track_step((int)e);
        return;
    }
    e = accel(EN_K1 + k, e);
    touch(k);
    if (kit_filter_card(ui.page) && k < 3 &&
        proj.trk[trk].par[TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE)] % NDF != DF_LH) {   /* (a kit's key's filter not
                                                  * the cuts yet: the cuts, from neutral, at its first turn; its drive
                                                  * kept, 2026-11-27) */
        const int key = ui.dsound % DL_NSOUND;
        set_tp(trk, TP_DRUM(key, DP_FTYPE), DF_LH);
        set_tp(trk, TP_DRUM(key, DP_RES), 0);
        set_tp(trk, TP_DRUM(key, DP_CUT), 127);
    }
    if (ukit_of(trk) >= 0 && (ui.page == P_ENV || ui.page == P_FILTER)) {   /* a sample kit's Envelope, Filter
                                                  * (2026-11-27): the picked key's sample's own (begun from the kit's) */
        const int u = ukit_idx(trk), de = (int)e;
        const smp_t *sm = u >= 0 ? smp_get(u) : 0;
        if (!sm)
            return;
        uset_init(u, sm, proj.trk[trk].par);
        if (ui.page == P_ENV && k < 4) {
            uint8_t *v = &smp_uset[u][US_A + k];
            *v = (uint8_t)clampi(*v + de, 0, 127);
        } else if (ui.page == P_FILTER && k < 2) {
            int lo = smp_uset[u][US_LC], hi = 127 - smp_uset[u][US_HC];
            if (k == 0) {                        /* (never over the high cut, as a synth's card) */
                lo = clampi(lo + de, 0, 127);
                while (lo > 0 && hi < 127 && lc_hz(lo) > hc_hz(hi))
                    lo--;
            } else {
                hi = clampi(hi + de, 0, 127);
                while (hi < 126 && lo && lc_hz(lo) > hc_hz(hi))
                    hi++;
            }
            smp_uset[u][US_LC] = (uint8_t)lo;
            smp_uset[u][US_HC] = (uint8_t)(127 - hi);
        }
        uset_touch();
        return;
    }
    if (home_held())                             /* (HOME as shift: its release opens no page) */
        ui.btn_used |= 1u << B_HOME;
    if (filter_card(ui.page)) {                  /* ENV's Filter on a synth (2026-11-18): KNOB 1 the low cut, 2 the high
                                                  * cut (its right end: the filter off; turned back, a low-pass) */
        const uint8_t *par = proj.trk[trk].par;
        int d = e > 0 ? 1 : e < 0 ? -1 : 0, de = (int)e;
        int ft = par[TP_FTYPE] % NFT, lp = ft == FT_LP24 || ft == FT_LP12 || ft == FT_LADDER;
        if (k == 0) {                            /* (never over the high cut: the band stays open) */
            int v = clampi(par[TP_LOCUT] + de, 0, 127);
            while (v > 0 && lp && lc_hz(v) > hc_hz(par[TP_CUT]))
                v--;
            set_tp(trk, TP_LOCUT, v);
            rec_tp(trk, TP_LOCUT);
        } else if (k == 1 && d) {
            int v = clampi((lp ? par[TP_CUT] : 127) + de, 0, 127);
            while (v < 126 && par[TP_LOCUT] && lc_hz(par[TP_LOCUT]) > hc_hz(v))
                v++;                             /* (never under the low cut) */
            if (!lp) {                           /* (no "off" at the right end, 2026-11-18: 20 kHz, a low-pass) */
                set_tp(trk, TP_FTYPE, FT_LP24);
                rec_tp(trk, TP_FTYPE);
            }
            set_tp(trk, TP_CUT, v);
            rec_tp(trk, TP_CUT);
        }
        return;
    }
    if (ui.page == P_FILTER && TWO_ROWS && ACT_ROW == 0) {   /* ENV's Filter, the upper row: KNOB 1 the type */
        int trk = sel_trk();
        if (k == 0 && !is_aux(trk)) {
            const uint8_t *par = proj.trk[trk].par;
            int q = ftype_param(trk, P_FILTER), n = tp_info_par(q, par)->hi + 1;
            if (q == TP_FTYPE) {                 /* (a synth's: "off" at the knob's left end, then lp24 .. bp12) */
                int pos = clampi((par[q] + 1) % n + (e > 0 ? 1 : -1), 0, n - 1);
                set_tp(trk, q, (pos + n - 1) % n);
            } else
                set_tp(trk, q, clampi(par[q] + (e > 0 ? 1 : -1), 0, n - 1));   /* (a name a detent; no way round) */
            rec_tp(trk, q);
        }
        return;
    }
    switch (ui.page) {
    case P_ARRANGE:                              /* (QUANT: the tools' row only; IN, OUT whenever the loop is on, the
                                                  * tools shown or not, punch-in too: 2026-11-19) */
        if (k == 0 && (seq_tools() || pfx_mode())) {   /* KNOB 1: the tape's tools, the punch-in FX (2026-11-20) */
            if (e > 0 && seq_tools())
                ui.seq_lat = 0, ui.pfx = 1, tools_pfx_last = 1;
            else if (e < 0 && pfx_mode())
                ui.pfx = 0, ui.seq_lat = 1, tools_pfx_last = 0;
            return;
        }
        if (k == tape_k_quant())                 /* (the knobs: pages.c tape_k_quant, tape_k_in) */
            tape_knob(0, e);
        else if (pats.tape.loop_on && (k == tape_k_in() || k == tape_k_in() + 1))
            tape_knob(1 + k - tape_k_in(), e);
        return;
    case P_MASTER: case P_MASTER3: master_knob(k, e); return;
    case P_SETUP: setup_knob(k, e); return;
    case P_TUNE: tune_knob(k, e); return;
    case P_METRO: metro_knob(k, e); return;
    case P_CLICK: metro_knob(k == 0 ? 2 : k == 1 ? 3 : -1, e); return;
    case P_QUANT:                                /* SEL's Quant: the tape's QUANT, off .. 1/4 (2026-12-13) */
        if (k == 0 || (k == 1 && tape_quant(tape_trk()))) {   /* (KNOB 1 on / off, 2 the grid, 2026-12-13) */
            int t = tape_trk(), q = tape_quant(t);
            if (q)
                quant_last[t] = (uint8_t)q;
            q = k == 0 ? (e > 0 ? (q ? q : quant_last[t]) : 0) : clampi(q - (e > 0 ? 1 : -1), 1, 3);   /* (1/4 first, then 1/8, 1/16, 2026-12-13) */
            proj.trk[t].rsv[0] = (uint8_t)((proj.trk[t].rsv[0] & 0x80u) | (uint32_t)q);   /* (bit 7: ARP's Scale) */
            mark_dirty();
        }
        return;   /* (Metronome: when, its sound, 2026-12-13) */
    case P_TEMPO:                                /* GLO's Pitch Bend: KNOB 1 its depth (cents), 2 its speed */
        if (k == 0)
            proj.tune_rsv[0] = (uint8_t)(clampi((bend_depth() + 5 * (int)e) / 5 * 5, 5, BEND_MAX) + 1);   /* (5 cents
                                                  * a detent) */
        else if (k == 1)
            proj.tune_rsv[1] = (uint8_t)(clampi(bend_speed() + (e > 0 ? 1 : -1), 0, NBEND_MS - 1) + 1);
        else
            return;
        mark_dirty();
        return;
    case P_SAVE: song_knob(k, e); return;
    case P_SOUND:
        if (k < 3)                               /* (CATEGORY, PRESET; Favorites' bin: 2026-11-27) */
            sound_knob(k, e);
        return;
    case P_REFINE: refine_knob(k, e); return;
    case P_SREC:                                 /* Sample Record: the sampler's knobs (2026-11-27) */
        if (sampler_on())
            sampler_knob(k, e);
        return;
    case P_STATUS: (void)debug_knob; status_knob(k, e); return;   /* (System Settings: one row, 2026-12-02) */
    case P_DEBUG: if (k == 0 && e) dbg_reset(); return;   /* (DEBUG: KNOB 1 clears its counts, 2026-12-18) */
    case P_MIDIDBG:                              /* (MIDI: KNOB 1 the USB port, up HOST, down DEVICE, 2026-12-18) */
        if (k == 0 && e) {
#if FM1B_USB_HOST
            plat_usb_host(e > 0), usb_want = (int8_t)(e > 0);
#endif
        } else if (k == 1 && e) {                /* MIDI OUT (from System, 2026-12-18): saved with the device's settings */
            const int was = midi_out_on;
            midi_out_on = (uint8_t)(e > 0);
            if (was && !midi_out_on)             /* (no note left hanging out there) */
                for (int t = 0; t < NTRK; t++)
                    engine_keys_off(t);
        }
        return;
    case P_PLAYERS:                              /* the Arpeggiator: KNOB 1 on/off, 2 pattern, 3 range, 4 speed */
        if (is_aux(trk) || is_drum(trk))
            return;
        if (k == 0) {
            int on = e > 0;
            if (on)
                chords_set(trk, 0);              /* (the arp on: the chords off, 2026-11-18) */
            set_tp(trk, TP_PLAYER, on ? PL_ARP : PL_OFF);
            if (on) {                            /* (its extras as they always are now: no hold, a medium gate, no
                                                  * style, no glide, mono) */
                set_tp(trk, TP_P4, 0);
                set_tp(trk, TP_AP1, 1);
                set_tp(trk, TP_AP2, 0);
                set_tp(trk, TP_AP3, 0);
                set_tp(trk, TP_AP4, 0);
            }
        } else {
            static const int8_t AP[4] = {-1, TP_P2, TP_P3, TP_P1};
            const tp_info_t *in = tp_info_par(AP[k], proj.trk[trk].par);   /* (from the value as shown: range 0
                                                  * of old presets is 1) */
            set_tp(trk, AP[k], clampi(proj.trk[trk].par[AP[k]], in->lo, in->hi) + (e > 0 ? 1 : -1));
        }
        return;
    case P_FLOW: return;                         /* (Signal Flow: no knobs) */
    case P_GFX: gfx_knob(k, e); return;
    case P_STEP: {                               /* SEQ's step sequencer: KNOB 1 on/off, 2 the step, 3 erase / stop /
                                                  * play (2026-11-20) */
        static uint32_t t3;
        int t = stp_trk(), d = e > 0 ? 1 : -1, n = stp_len_ui();
        if (t < 0)
            return;
        if (k == 0) {
            if (d > 0) {
                pats.tape.sq_on |= (uint8_t)(1u << t);
                if (t < NTRK && !is_drum(t)) {   /* (the sequencer on: the arp, the chords off, 2026-11-25) */
                    chords_set(t, 0);
                    if (proj.trk[t].par[TP_PLAYER] == PL_ARP)
                        set_tp(t, TP_PLAYER, PL_OFF);
                }
            } else {
                pats.tape.sq_on &= (uint8_t)~(1u << t);
                seq.stp_want &= (uint8_t)~(1u << t);
                seq.stp_click &= (uint8_t)~(1u << t);
            }
            mark_dirty();
        } else if (k == 1) {                     /* (KNOB 2: normal, Fingers' patterns 1..8; 2026-11-20) */
            int m = clampi(pats.tape.sq_mode[t] + d, 0, SQ_FING);
            pats.tape.sq_mode[t] = (uint8_t)m;
            seq.stp_fmask[t] = (uint8_t)(m ? 1u << (m - 1) : 0u);   /* (playing on the page: the one shown) */
            mark_dirty();
        } else if (k == 2) {                     /* (KNOB 3: Melodic's NOTE LENGTH, Pattern-Mix's RATCHET; the step
                                                  * on ALGORITHM, 2026-12-02) */
            const int s = stp_cur[t] % n;
            if (stp_melodic(t)) {
                if (is_drum(t))
                    return;
                if (stp_hold_n) {                /* (keys down: the notes they put on) */
                    stp_hold_len = (uint8_t)clampi(stp_hold_len + d, 1, n);
                    for (int j = 0; j < stp_hold_n; j++)
                        stp_tie(t, s, stp_hold_note[j], stp_hold_len);
                } else {                         /* (none: the step's notes) */
                    const int L = clampi(stp_step_len(t, s) + d, 1, n);
                    if (!stp_step_len(t, s))
                        return;
                    for (int q = 0; q < SQ_NN; q++) {
                        int v = pats.tape.sq[t][s][q];
                        if (v >= 1 && v <= 127)
                            stp_tie(t, s, v, L);
                    }
                }
            } else {
                uint8_t *q = stp_steps(t)[s];
                const int r = clampi(stp_ratchet(t, s) - 1 + d, 0, 3);
                q[0] = (uint8_t)((q[0] & 127) | (r & 1) << 7);
                q[1] = (uint8_t)((q[1] & 127) | (r >> 1) << 7);
                stp_preview(t, s);               /* (heard at once, its hits: 2026-12-02) */
            }
            mark_dirty();
        }
        else if (k == 3) {                       /* (the sampler's switch: a place a turn, a pause between; from play to
                                                  * erase by stop) */
            int run = seq.stp_want >> t & 1u;
            if (plat_ms() - t3 < 400u) {
                t3 = plat_ms();
                return;
            }
            t3 = plat_ms();
            if (d > 0 && !run && stp_any(t)) {   /* (stop -> play: round and round, the click with it) */
                int m = pats.tape.sq_mode[t];
                seq.stp_fmask[t] = (uint8_t)(m ? 1u << (m - 1) : 0u);
                seq.stp_want = (uint8_t)(1u << t);   /* (one sequencer at a time: another tape's stops, the user
                                                  * 2026-12-14) */
                seq.stp_click = (uint8_t)(1u << t);
            } else if (d < 0 && run) {           /* (play -> stop) */
                seq.stp_want &= (uint8_t)~(1u << t);
                seq.stp_click &= (uint8_t)~(1u << t);
            } else if (d < 0 && stp_any(t)) {    /* (stop -> erase: every step, the knob to the bin and back) */
                for (int i = 0; i < SQ_MAX; i++)  /* (the steps shown: the sequence, or Fingers' pattern) */
                    for (int q = 0; q < SQ_NN; q++)
                        stp_steps(t)[i][q] = 0;
                stp_cur[t] = 0;
                stp_bin_t = plat_ms();
                mark_dirty();
            }
        }
        return;
    }
    case P_CHAIN: {                              /* SEQ's Scene Chain (2026-12-14): KNOB 4 its scenes played once
                                                  * through; stop; erase it */
        static uint32_t t4;
        const int d = e > 0 ? 1 : -1;
        if (k != 3)
            return;
        if (plat_ms() - t4 < 400u) {
            t4 = plat_ms();
            return;
        }
        t4 = plat_ms();
        if (d > 0 && !chain_running())
            chain_go();
        else if (d < 0 && chain_running())
            chain_stop();
        else if (d < 0) {
            uint8_t *R = sc_room();
            for (int i = 0; i < SC_CHN; i++)
                R[SC_CHAIN + i] = 0;
            sc_cur = 0;
            chain_bin_t = plat_ms();
            mark_dirty();
        }
        return;
    }
    case P_SCALE: {                              /* ARP's Scale: on/off, the key, the mode (Chords' own) */
        uint8_t *r = proj.trk[trk].rsv;
        int d = e > 0 ? 1 : -1;
        if (trk >= NTRK || is_drum(trk))
            return;
        k++;                                     /* (KNOB 1 the key, 2 the scale: one left, 2026-12-13) */
        if (k == 1 && !sc_on(trk))               /* (chromatic: the key unseen, unchanged, 2026-12-13) */
            return;
        if (k == 1)
            r[1] = (uint8_t)((r[1] & 0x80u) | (uint32_t)clampi(ch_key(trk) + d, 0, 11));   /* (no way round, 2026-11-21) */
        else if (k == 2) {                       /* (the scale: chromatic, then the modes; 2026-11-20: no switch) */
            int v = clampi((sc_on(trk) ? ch_mode(trk) + 1 : 0) + d, 0, NCMODE);
            r[0] = (uint8_t)((r[0] & 0x7Fu) | (v ? 0x80u : 0u));
            if (v)
                r[2] = (uint8_t)((r[2] & 0xC0u) | (uint32_t)(v - 1));
        } else
            return;
        mark_dirty();
        return;
    }
    case P_CHORDS: {                             /* ARP's Chords: the key, the mode, the chord's kind, on/off */
        uint8_t *r = proj.trk[trk].rsv;
        int d = e > 0 ? 1 : -1, key = ch_key(trk), mode = ch_mode(trk), ty = ch_type(trk);
        (void)key, (void)mode;                   /* (KNOB 1 the switch, 4 the chord; the root and the mode: Scale's,
                                                  * 2026-11-20) */
        if (k == 0) {                            /* KNOB 1 on / off (poly with them, the arp off: chords_set) */
            chords_set(trk, d > 0);
            return;
        } else if (k == 1)                       /* KNOB 2 the chord (kept as the fixed chord's number it was, the
                                                  * keys' octave kept; 2026-11-20) */
            r[3] = (uint8_t)((r[3] >> 4 >= 4u && r[3] >> 4 <= 12u ? r[3] & 0xF0u : 0u) | CT_OLD[clampi(ty + d, 0, CT_RANDOM)]);   /* (random last, 2026-12-02) */
        else if (k == 2)                         /* KNOB 3 STRUM, 0..200 ms (2026-11-25) */
            pats.tape.sq_rsv[0] = (uint8_t)clampi(ch_strum_ms() / 10 + 2 * d, 0, 20);   /* (twice as quick, 2026-11-26) */
        else
            return;
        mark_dirty();
        return;
    }
    case P_GLFO: glfo_knob(k, e); return;
    default: break;
    }
    if (fx_page(ui.page)) {                      /* an effect's knobs: the effect track's own */
        int ft = ui.page == P_FX1 ? AUX_FX1 : AUX_FX2;
        if (fx_delay_page(ui.page)) {            /* a delay: KNOB 1 the time, KNOB 3 the repeats (PRESETS the
                                                  * effect; fine, tone, LP, HP, width not the player's, 2026-11-16) */
            if (k == 0)                          /* (KNOB 1 the effect, KNOB 2 the time, KNOB 3 the repeats) */
                fx_pick(ft, e > 0 ? 1 : -1);
            else if (fx_pick_type(fx_pick_of(ft)) == FXT_LOFI && k == 2) {   /* (the bits: a bit a detent, 2026-11-19) */
                int nb = clampi((proj.trk[ft].par[TP_E2] * 6 + 63) / 127 + (e > 0 ? 1 : -1), 0, 6);
                set_tp(ft, TP_E2, (nb * 127 + 3) / 6);
            } else if (fx_pick_type(fx_pick_of(ft)) == FXT_REVERB && k == 3) {   /* (a reverb's tone: fixed in the
                                                  * middle, no knob, the user 2026-12-14) */
            } else if (fx_pick_type(fx_pick_of(ft)) == FXT_REVERB && k == 2) {   /* (a reverb's decay: a percent a
                                                  * detent, as its ruler shows, 2026-12-13) */
                const int pc = clampi(proj.trk[ft].par[TP_E2] * 100 / 128 + (int)e, 0, 99);
                set_tp(ft, TP_E2, clampi((pc * 128 + 99) / 100, 0, 127));
            } else if (fx_pick_type(fx_pick_of(ft)) == FXT_CHORUS) {   /* (a chorus, 2026-12-14: KNOB 2 the depth,
                                                  * 3 the feedback, 4 the rate) */
                static const int8_t CH[4] = {-1, TP_E2, TP_E3, TP_E1};
                if (k > 0)
                    set_tp(ft, CH[k], clampi(proj.trk[ft].par[CH[k]] + (int)e, 0, 127));
            } else if (fx_pick_type(fx_pick_of(ft)) != FXT_DELAY)   /* (a lofi: KNOB 2 the rate, 3 the bits, 4 smooth;
                                                  * a phaser, reverb: its first three, 2026-11-25) */
                set_tp(ft, TP_E1 + k - 1, proj.trk[ft].par[TP_E1 + k - 1] + (int)e);
            else if (k == 1) {                   /* (KNOB 2 the repeats, 3 the time: swapped, 2026-12-14) */                   /* the repeats: one a detent (1 .. 16; eight detents each before,
                                                  * 2026-12-02) */
                const int n = clampi(1 + proj.trk[ft].par[TP_E3] * 15 / 127 + (e > 0 ? 1 : -1), 1, 16);
                set_tp(ft, TP_E3, ((n - 1) * 127 + 14) / 15);
            } else if (k == 2) {                 /* the time: a percent a detent, as shown */
                const int pc = clampi(proj.trk[ft].par[TP_E1] * 100 / 128 + (int)e, 0, 99);
                set_tp(ft, TP_E1, clampi((pc * 128 + 99) / 100, 0, 127));
            }
            return;
        }
        if (ACT_ROW == 0) {                      /* (the upper row: the effect, LP, HP) */
            static const int8_t UP[4] = {-1, TP_CUT, TP_FENV, TP_FX_WIDTH};   /* (LP KNOB 2, HP KNOB 3: 2026-11-16) */
            if (k == 0)
                fx_pick(ft, e > 0 ? 1 : -1);
            else if (k < 3 && fx_pick_type(fx_pick_of(ft)) != FXT_DELAY)   /* (a delay: LP, HP, WIDTH not the
                                                  * player's, 2026-11-16) */
                set_tp(ft, UP[k], clampi(proj.trk[ft].par[UP[k]] + (int)e, 0, 127));
            return;
        }
        if (fx_pick_type(fx_pick_of(ft)) == FXT_DELAY && (k == 1 || k == 3))
            return;                              /* (a delay: TIME and REPEATS only; fine, tone not the player's) */
        set_tp(ft, TP_E1 + k, proj.trk[ft].par[TP_E1 + k] + (int)e);
        return;
    }
    if (ui.page == P_SENDS) {
        trk = inst_trk();
        if (k == 0 && is_drum(trk)) {            /* KNOB 1: a kit's key (as Tuning's note), 2026-11-16 */
            ui.dsound = (uint8_t)clampi(ui.dsound % DL_NSOUND + (e > 0 ? 1 : -1), 0, DL_NSOUND - 1);
            return;
        }
        p = tp_page_param(P_SENDS, k, trk);
        if (p < 0)
            return;
        set_tp(trk, p, proj.trk[trk].par[p] + (int)e);
        if (seq.rec && playing() && trk == sel_trk())
            seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
        return;
    }
    if (ui.page == P_CHARACTER) {                /* the instrument's (an effect track selected: the last one played) */
        trk = inst_trk();
        if (k == 0) {                            /* KNOB 1 on / off (2026-12-13): off CT_OFF, on the kind it had */
            p = TP_CTYPE;
            set_tp(trk, p, e > 0 ? ct_kind(trk) : (ct_kind(trk), CT_OFF));
        } else if (k == 1 && ct_on(trk)) {       /* KNOB 2 drive / fold */
            p = TP_CTYPE;
            set_tp(trk, p, e > 0 ? CT_FOLD : CT_DRIVE);
        } else if (k == 2 && ct_on(trk)) {       /* KNOB 3 the amount */
            p = TP_CAMT;
            set_tp(trk, p, proj.trk[trk].par[p] + (int)e);
        } else
            return;
        if (seq.rec && playing() && trk == sel_trk())
            seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
        return;
    }
    if (is_aux(trk) && ui.page != P_MIX) {
        aux_knob(trk, k, e);
        return;
    }
    if (ui.page == P_ENGINE && TWO_ROWS && ACT_ROW == 0) {   /* Adjust's upper row: FAVORITE (KNOB 1), RANDOM (2) */
        if (k == 1 && proj.trk[trk].par[TP_ENGINE] % NENGINE != EG_SAMPLE)   /* (a sample: no RANDOM; FAVORITE:
                                                  * Combination's heart, 2026-11-27) */
            sound_knob(k + 2, e);
        else if (k == 2 && uslot_of(trk) >= 0) {     /* ROOT (a user sample, R22): the note it plays as recorded */
            const int u = uslot_of(trk);
            const smp_t *sm = smp_get(proj.trk[trk].par[TP_E1]);
            if (!sm)
                return;
            uset_init(u, sm, proj.trk[trk].par);
            smp_uset[u][US_ROOT] = (uint8_t)clampi(smp_uset[u][US_ROOT] + (int)e, 12, 120);
            engine_set_all(trk);                 /* (the notes sounding take it at once) */
            uset_touch();
        } else if (k == 3 && uslot_of(trk) >= 0) {   /* PITCH TO (2026-11-27): the note a sample kit's key plays the
                                                  * sample at, from RECORDED AS (begun there: as recorded) */
            const int u = uslot_of(trk);
            const smp_t *sm = smp_get(proj.trk[trk].par[TP_E1]);
            if (!sm)
                return;
            uset_init(u, sm, proj.trk[trk].par);
            if (!smp_uset[u][US_PT])
                smp_uset[u][US_PT] = smp_uset[u][US_ROOT];
            smp_uset[u][US_PT] = (uint8_t)clampi(smp_uset[u][US_PT] + (int)e, 12, 120);
            uset_touch();
        }
        return;
    }
    if (ui.page == P_SUB && ukit_of(trk) >= 0) {     /* a user kit's Kit page (R25): KNOB 1 the picked key's sample,
                                                  * 2..4 that sample's own start, length, mode (R22) */
        uint8_t *K = smp_ukit[ukit_of(trk)];
        const int w = ui.ukey % SMP_KITW;
        if (k == 0) {                            /* (empty, then every sample there is: the factory's, the user's;
                                                  * a key its number + 1, 2026-11-26) */
            int v = K[w];
            for (int n = (int)(e < 0 ? -e : e); n > 0; n--) {
                int t = v;
                do
                    t += e < 0 ? -1 : 1;
                while (t > 0 && t <= smp_slots() && !smp_mine(t - 1));   /* (the user's own alone, 2026-12-18) */
                if (t < 0 || t > smp_slots())
                    break;
                v = t;
            }
            if (v != K[w]) {
                K[w] = (uint8_t)v;
                memset(smp_kkey[ukit_of(trk)][w], 0, 3);   /* (another sample: its own slice again) */
                uset_touch();
            }
        } else if ((k == 1 || k == 2) && K[w] >= 1 && K[w] <= SMP_NSET) {   /* (KNOB 2, 3 since 2026-12-18) */   /* RECORDED, PITCH TO of the key's sample
                                                  * (2026-12-04, as on the sample's Adjust once) */
            const int u = K[w] - 1;
            const smp_t *sm = smp_get(u);
            uint8_t d[NTP];
            if (!sm)
                return;
            sound_default(d, EG_SAMPLE);
            uset_init(u, sm, d);
            if (k == 1) {
                if (!smp_uset[u][US_PT])         /* (PITCH TO kept where it plays: RECORDED moves the pitch at the
                                                  * first turn; before, only after PITCH TO was turned, 2026-12-18) */
                    smp_uset[u][US_PT] = smp_uset[u][US_ROOT];
                smp_uset[u][US_ROOT] = (uint8_t)clampi(smp_uset[u][US_ROOT] + (int)e, 12, 120);
            } else {
                if (!smp_uset[u][US_PT])
                    smp_uset[u][US_PT] = smp_uset[u][US_ROOT];
                smp_uset[u][US_PT] = (uint8_t)clampi(smp_uset[u][US_PT] + (int)e, 12, 120);
            }
            engine_set_all(trk);
            uset_touch();
        }
        return;
    }
    if (ui.page == P_ENGINE && ukit_of(trk) >= 0) {  /* a sample kit's Kit 2 (2026-11-28): the picked key's sample's start,
                                                  * length, mode, level */
        uint8_t *K = smp_ukit[ukit_of(trk)];
        const int w = ui.ukey % SMP_KITW;
        if (K[w] >= 1 && K[w] <= SMP_NSET) {     /* (the sample's own settings: a factory one's too, 2026-11-26) */
            const int u = K[w] - 1;
            k = (k + 2) & 3;                     /* (KNOB 1 MODE, 2 LEVEL, 3 START, 4 END, 2026-12-18) */
            uint8_t *us = smp_uset[u];
            if (!us[US_ROOT]) {                  /* (begun: the sample engine's defaults, the entry's root) */
                uint8_t d[NTP];
                sound_default(d, EG_SAMPLE);
                uset_init(u, smp_get(K[w] - 1), d);
            }
            if (k == 3)
                us[US_LV] = (uint8_t)clampi(us[US_LV] - (int)e, 0, 127);   /* (counted down: right louder) */
            else {                               /* START, END, MODE: the key's own (one recording on several keys,
                                                  * each its slice; the user 2026-12-18), begun from the sample's */
                uint8_t *kk = smp_kkey[ukit_of(trk)][w];
                if (!kk[2])
                    kk[0] = us[US_START], kk[1] = us[US_LEN], kk[2] = (uint8_t)(us[US_MODE] % NSM + 1);
                if (k == 2)
                    kk[2] = (uint8_t)(clampi(kk[2] - 1 + (int)e, 0, NSM - 1) + 1);
                else
                    kk[k] = (uint8_t)clampi(kk[k] + (int)e, 0, 127);
            }
            /* (loop, ping-pong: held at full, a short release: dsp/synth.c, not stored, 2026-12-18) */
            for (int t = 0; t < NTRK; t++)       /* (a track on that sample: the same settings) */
                if (uslot_of(t) == u && uset_onto(proj.trk[t].par))
                    engine_set_all(t);
            engine_set_all(trk);
            uset_touch();
        }
        return;
    }
    if (ui.page == P_LFO && TWO_ROWS) {          /* LFO's two rows: the type, its shape, its envelope above (KNOB 1-3;
                                                  * once LFO 2's), rate, amount, dest below */
        if (k > 2)
            return;
        if (ACT_ROW == 0 && k > 0) {
            p = k == 1 ? TP_LX : TP_LX2;
            if (proj.trk[trk].par[TP_LTYPE] % NLT == LT_OFF)
                return;
            set_tp(trk, p, proj.trk[trk].par[p] + (int)e);
            if (seq.rec && playing() && !is_aux(trk))
                seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
            return;
        }
        if (ACT_ROW == 1)
            k++;
    }
    if (adjust_card(ui.page) && (k = adj_slot(trk, k)) < 0)   /* (Adjust: the knobs closed up, 2026-12-18) */
        return;
    p = tp_page_param(ui.page, k, trk);
    if (p < 0 || (ui.page == P_ENGINE && !is_aux(trk) && proj.trk[trk].par[TP_ENGINE] % NENGINE == EG_FM6 && fm6_hidden(p)))
        return;                                  /* (fm6's patch, env, detune: hidden, 2026-11-27) */
    set_tp(trk, p, proj.trk[trk].par[p] + (int)e);   /* (a detent a step, as ever: the "until the value shown
                                                  * changes" of 2026-11-18 taken out again, it skipped entries) */
    if (seq.rec && playing() && !is_aux(trk))
        seq_rec_knob(&seq, trk, p, proj.trk[trk].par[p]);
}
static void knob(int k, int32_t e)               /* a knob turned by hand: what it changes goes out as its CC */
{
    uint8_t was = cc_hand;
    if (k > 0 && k < 4 && !lst.open && !two_rows_page(ui.page) && !(ui.page == P_SREC && sampler_on())) {
        knob_t kk[4];                            /* (a page's switch off: its other knobs change nothing, 2026-11-20) */
        page_knobs(kk);
        if (kk[k].name && kk[k].off)
            return;
    }
    cc_hand = 1;
    knob_do(k, e);
    cc_hand = was;
}
static void presets(int32_t e)
{
    int trk = sel_trk(), d = e > 0 ? 1 : -1;
    char t[24];
    if (lst.open) {
        list_sel();
        return;
    }
    if (two_rows_page(ui.page)) {                /* (two rows of knobs: PRESETS picks the row: up the upper, down the
                                                  * lower) */
        ACT_ROW = (uint8_t)(d < 0 ? 0 : 1);
        return;
    }
    switch (ui.page) {
    case P_CHAIN:                                /* (Scene Chain: SELECT moves the ring, 2026-12-14) */
        sc_cur = (uint8_t)clampi(sc_cur + (int)e, 0, SC_CHN - 1);
        break;
    case P_STEP:                                 /* (SEQ: SELECT picks the step, no way round; the step heard while it
                                                  * is picked; on ALGORITHM till 2026-12-14) */
        if (stp_trk() >= 0 && !seq.player[stp_trk()].stp_run) {   /* (running, by KNOB 4: no effect; the footer
                                                  * as it is, the user 2026-12-14) */
            const int t = stp_trk(), n = stp_len_ui(), was = stp_cur[t] % n;
            stp_cur[t] = (uint8_t)clampi(was + (int)e, 0, n - 1);
            if (stp_cur[t] != was)
                stp_preview(t, stp_cur[t]);
        }
        break;
    case P_ARRANGE:                              /* HOME: PRESETS zooms (right: closer) */
        tape_knob(-2, d);
        break;
    case P_MIX:                                  /* (PRESETS: nothing, KNOB 1 picks the tape, 2026-12-15) */
        break;
    case P_FX1: case P_FX2:                      /* (a delay: nothing; KNOB 1 picks the effect, 2026-11-16) */
        if (!fx_delay_page(ui.page))
            fx_pick(ui.page == P_FX1 ? AUX_FX1 : AUX_FX2, d);
        break;
    case P_CHARACTER:                            /* (the character's type: KNOB 1 only) */
    case P_SAVE: case P_METRO: case P_CLICK: case P_QUANT: case P_TEMPO: case P_TUNE: case P_SETUP: case P_STATUS: case P_FLOW: case P_DEBUG: case P_MIDIDBG: case P_MIDIDIAG:   /* (nothing of a track's here) */
        break;
    case P_FILTER: case P_KITF:                  /* the filter type (a kit: the key's; Kit filter: the bus on / off) */
        if (!is_aux(trk) && !filter_card(ui.page) && !kit_filter_card(ui.page)) {   /* (a kit's card: no type to pick,
                                                  * 2026-11-26) */
            const uint8_t *par = proj.trk[trk].par;
            int q = ftype_param(trk, ui.page), n = tp_info_par(q, par)->hi + 1;
            if (is_drum(trk) && q == TP_FTYPE) {
                set_tp(trk, TP_FTYPE, par[TP_FTYPE] == FT_DYNAMIC ? FT_LP24 : FT_DYNAMIC);
                say("KIT FILTER", par[TP_FTYPE] == FT_DYNAMIC ? "on" : "off");
                break;
            }
            set_tp(trk, q, clampi(par[q] + d, 0, n - 1));   /* (no way round) */
            say("FILTER", tp_info_par(q, par)->names[par[q] % n]);
        }
        break;
    default:
        if (is_fx(trk))
            fx_pick(trk, d);
                                                 /* (a kit's key: the keys pick it, not PRESETS) */
                                                 /* (the track's sound: not here. EDIT's Sound page has it on KNOB 2,
                                                  * HOME on PRESETS; on EDIT, ENV, LFO, ARP PRESETS leaves it be) */
        (void)t;
        break;
    }
}

/* ------------------------------------------------------------- lists --- */
static void ask(const char *q, void (*yes)(void))
{
    uint32_t i;
    for (i = 0; i < sizeof ui.ask_q - 1u && q[i]; i++)
        ui.ask_q[i] = q[i];
    ui.ask_q[i] = 0;
    ui.ask = 1;
    ui.ask_g = 0;
    ui.ask_dial = 0;
    ui.ask_zone_t = 0;
    ui.ask_yes = yes;
    ui.ask_no = 0;
    ui.msg_until = plat_ms();
}
static void ask_gauge(const char *q, void (*yes)(void))   /* asked with the gauge: KNOB 1's needle answers */
{
    ask(q, yes);
    ui.ask_g = 1;
}
static void ask_end(int yes)
{
    void (*f)(void) = ui.ask_yes, (*n)(void) = ui.ask_no;
    ui.ask = 0;
    ui.ask_g = 0;
    ui.ask_yes = 0;
    ui.ask_no = 0;
    if (yes) {
        lst.open = 0;
        if (f)
            f();
    } else if (n)
        n();
}
/* each button's list (GLO's Setup its own) opens on the row used last: the row itself, found again by what it is
 * (rows come and go: PASTE after a COPY), until the FM-1 is switched off */
static struct { const char *name; uint8_t kind, id, ok; } lst_mem[NPAGE_BTN + 1];
static const char *list_sec;                    /* the reader: the section it named last (said again on entering
                                                 * another) */
static int list_key(void)                         /* the list's place kept, per menu */
{
    return list_is_setup(ui.page) ? (int)NPAGE_BTN : page_group(ui.page);
}
static void list_mark(void)
{
    int k = list_key();
    if (k < 0 || !lst.n)
        return;
    lst_mem[k].name = lst.row[lst.sel].name;
    lst_mem[k].kind = lst.row[lst.sel].kind;
    lst_mem[k].id = lst.row[lst.sel].id;
    lst_mem[k].ok = 1;
}
static int list_pickable(int r) { return lst.row[r].kind != LK_NOTE && lst.row[r].kind != LK_HEAD; }
static void list_open(void)
{
    int a = -1, k;
    lst.open = 1;
    lst.sel = lst.top = 0;
    list_sec = 0;
    ui.pick_engine = proj.trk[sel_trk()].par[TP_ENGINE] % NENGINE;
    if (is_fx(sel_trk()))
        ui.pick_fx = proj.trk[sel_trk()].par[TP_ENGINE] % NFXPICK;
    if (fx_page(ui.page))
        ui.pick_fx = proj.trk[ui.page == P_FX1 ? AUX_FX1 : AUX_FX2].par[TP_ENGINE] % NFXPICK;
    if (ui.page == P_ARRANGE && proj_slot < NPROJ)   /* LOAD and SAVE TO start on the slot open */
        ui.pick_slot = ui.pick_save = proj_slot;
    list_build();
    if (!lst.n) {
        lst.open = 0;
        say_no("LIST", "nothing here");
        return;
    }
    k = list_key();
    if (k >= 0 && lst_mem[k].ok)                 /* the row used last */
        for (int r = 0; r < lst.n && a < 0; r++)
            if (lst.row[r].kind == lst_mem[k].kind && lst.row[r].id == lst_mem[k].id &&
                (lst.row[r].name == lst_mem[k].name || s_eq(lst.row[r].name, lst_mem[k].name)))
                a = r;
    for (int r = 0; r < lst.n && a < 0; r++)     /* or the first row (the actions first, the knobs after) */
        if (list_pickable(r))
            a = r;
    lst.sel = (uint8_t)(a < 0 ? 0 : a);
    list_scroll(1);
}
static void list_move(int d)
{
    int s = lst.sel, t, dir = d > 0 ? 1 : -1;
    list_build();
    if (!lst.n)
        return;
    t = clampi(s + d, 0, lst.n - 1);
    while (t > 0 && t < lst.n - 1 && !list_pickable(t))   /* (a section's name, a Bluetooth list's first line: never
                                                         * picked) */
        t += dir;
    if (!list_pickable(t))
        t = s < lst.n ? s : lst.n - 1;
    for (int r = 0; r < lst.n && !list_pickable(t); r++)
        if (list_pickable(r))
            t = r;
    lst.sel = (uint8_t)t;
    list_scroll(0);
    list_mark();
}
static int list_follow_trk(void)
{
    const char *nm = lst.row[lst.sel].name;
    if (nm[0] == 'T' && nm[1] >= '1' && nm[1] <= '8' && nm[2] == ' ')
        return nm[1] - '1';
    return sel_trk();
}
static void list_change_do(int32_t e)
{
    int d = e > 0 ? 1 : -1;
    list_build();
    if (!lst.n)
        return;
    switch (lst.row[lst.sel].kind) {
    case LK_KNOB: {
        uint8_t keep = ui.page;
        ui.page = (uint8_t)(lst.row[lst.sel].id >> 2);
        knob(lst.row[lst.sel].id & 3, e);
        ui.page = keep;
        ui.touched = -1;
        break;
    }
    case LK_PICK:
        switch (lst.row[lst.sel].id) {
        case A_ENGINE: ui.pick_engine = (uint8_t)eng_next(ui.pick_engine % NENGINE, d); break;
        case A_EFFECT: {
            int t = ui.pick_fx, trk = fx_page(ui.page) ? (ui.page == P_FX1 ? AUX_FX1 : AUX_FX2) : sel_trk();
            for (int tries = 0; tries < NFXPICK; tries++) {
                t = clampi(t + d, 0, NFXPICK - 1);
                if (engine_fx_has(trk - AUX_FX1, t))
                    break;
            }
            if (engine_fx_has(trk - AUX_FX1, t))
                ui.pick_fx = (uint8_t)t;
            break;
        }
        /* (the pickers: no way round, they stop at the first and the last) */
        case A_PRESET: ui.pick_preset = (uint16_t)clampi(ui.pick_preset + d, 0, NPRESETS ? NPRESETS - 1 : 0); break;
        case A_SAVE_PRESET: ui.pick_slot = (uint8_t)clampi(ui.pick_slot + d, 0, NUSER_PRESETS - 1); break;
        case A_KIT: ui.pick_kit = (uint8_t)clampi(ui.pick_kit + d, 0, NKITS - 1); break;
        case A_SAVE_KIT: ui.pick_kslot = (uint8_t)clampi(ui.pick_kslot + d, 0, NUSER_KITS - 1); break;
        case A_LOAD_PROJ: ui.pick_slot = (uint8_t)clampi(ui.pick_slot + d, 0, NPROJ - 1); break;
        case A_SAVE_TO: ui.pick_save = (uint8_t)clampi(ui.pick_save + d, 0, NPROJ - 1); break;
        case A_USB_AUDIO:
            break;                               /* (always full, 2026-11-21) */
        case A_USB_HOST:                         /* (not saved: every start is the computer's, as the update needs) */
            plat_usb_host(d > 0), usb_want = (int8_t)(d > 0);
            break;
        case A_BRIGHT:
            proj.tune_rsv[2] = (uint8_t)clampi(bright_level() + d, 1, 10);
            bright_apply();
            ui_redraw_all();
            mark_dirty();
            break;
        case A_LOOP_FREE:
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] | LOOP_FREE : proj.rsv[2] & ~LOOP_FREE);
            seq.loop_free = (uint8_t)((proj.rsv[2] & LOOP_FREE) != 0);
            mark_dirty();
            break;
        case A_LARGE_TYPE:                       /* (its faces from the resource region: "on: reinstall" without it) */
            large_type_set(d > 0);
            mark_dirty();
            break;
        case A_PLAYMODE: {
            int t = sel_trk(), q = TP_DRUM(ui.dsound % DL_NSOUND, DP_MODE);
            set_tp(t, q, clampi(proj.trk[t].par[q] + d, 0, NPM - 1));
            break;
        }
        case A_FTYPE: {                          /* (a kit: the key's, KEY FILTER) */
            int t = sel_trk(), q = is_drum(t) ? TP_DRUM(ui.dsound % DL_NSOUND, DP_FTYPE) : ftype_param(t, ui.page);
            set_tp(t, q, clampi(proj.trk[t].par[q] + d, 0, tp_info_par(q, proj.trk[t].par)->hi));
            break;
        }
        case A_KIT_FILTER:                       /* the kit's bus: on (dynamic) / off */
            set_tp(sel_trk(), TP_FTYPE, d > 0 ? FT_DYNAMIC : FT_LP24);
            break;
        case A_FX_HP: case A_FX_LP: case A_FX_WIDTH: {
            int ft = ui.page == P_FX2 ? AUX_FX2 : AUX_FX1, id = lst.row[lst.sel].id;
            int q = id == A_FX_HP ? TP_FENV : id == A_FX_LP ? TP_CUT : TP_FX_WIDTH;
            set_tp(ft, q, proj.trk[ft].par[q] + (int)accel(EN_ALGO, e));
            break;
        }
        case A_MIDI_OUT:
            set_tp(sel_trk(), TP_CHAN, d > 0);
            break;
        case A_MIDI_CC: {                        /* a MIDI track's knob's CC, 0..119 ("KNOB 3 CC") */
            int k = lst.row[lst.sel].name[5] - '1', p = midi_cc_par(k & 7);
            set_tp(sel_trk(), p, clampi(proj.trk[sel_trk()].par[p] + (int)accel(EN_ALGO, e), 0, NMIDI_CC - 1));
            break;
        }
        case A_FOLLOW: {
            int t = list_follow_trk();
            set_tp(t, TP_BRAIN, (proj.trk[t].par[TP_BRAIN] % NBM + d + NBM) % NBM);
            break;
        }
        case A_CC_OUT:
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] & ~CC_OUT_OFF : proj.rsv[2] | CC_OUT_OFF);
            mark_dirty();
            break;
        case A_SCENES_OUT:
            proj.rsv[2] = (uint8_t)(d > 0 ? proj.rsv[2] | SCENES_OUT : proj.rsv[2] & ~SCENES_OUT);
            mark_dirty();
            break;
        case A_CC_IN:
            proj.rsv[3] = (uint8_t)(d > 0 ? proj.rsv[3] | CC_IN_ENDLESS : proj.rsv[3] & ~CC_IN_ENDLESS);
            mark_dirty();
            break;
        default: break;
        }
        break;
    default:
        break;
    }
}
static void list_change(int32_t e)               /* a SEL list row changed by hand: its CC (if any) goes out too */
{
    uint8_t was = cc_hand;
    cc_hand = 1;
    list_change_do(e);                            /* (calls knob() for LK_KNOB rows: its own wrapper leaves cc_hand be) */
    cc_hand = was;
}
static void kit_pack(const uint8_t *par, const char *name, uint8_t *img);
static void kit_apply(int trk, const uint8_t *img, int dev);
/* PASTE SOUND: the track copied's sound onto this one, as a preset or a kit loads (the mix, players, MIDI OUT stay):
 * synth onto synth, kit onto kit */
static void act_paste_sound(void)
{
    int trk = sel_trk(), src = snd_clip - 1;
    char t[8];
    if (src < 0 || src >= NTRK || src == trk || is_drum(src) != is_drum(trk))
        return;
    if (is_drum(trk)) {
        uint8_t img[KIT_LEN];
        kit_pack(proj.trk[src].par, proj.trk[src].name, img);
        kit_apply(trk, img, 0);
    } else {
        uint8_t *par = proj.trk[trk].par;
        undo_sound(trk);
        memcpy(par, proj.trk[src].par, NTP_SOUND);
        par[TP_O2FINE] = proj.trk[src].par[TP_O2FINE];
        memcpy(proj.trk[trk].name, proj.trk[src].name, NAME_LEN);
        engine_set_all(trk);
        mark_dirty();
    }
    num_s((uint32_t)src + 1u, s_cat(t, "T"));
    say("PASTED", t);
}
/* PASTE DRUM: a kit key's sound (its model, knobs, envelope, filter, sends) onto the key shown */
static void act_paste_key(void)
{
    int trk = sel_trk(), src = key_clip - 1, k = ui.dsound % DL_NSOUND, sk = key_clip_k % DL_NSOUND;
    uint8_t *par = proj.trk[trk].par;
    if (src < 0 || src >= NTRK || !is_drum(src) || !is_drum(trk) || (src == trk && sk == k))
        return;
    undo_sound(trk);
    memcpy(par + TP_DRUM(k, 0), proj.trk[src].par + TP_DRUM(sk, 0), DP_N);
    memcpy(par + TP_DRUMX(k, 0), proj.trk[src].par + TP_DRUMX(sk, 0), DPX_N);
    engine_set_all(trk);
    mark_dirty();
    say("PASTED", DL_SOUND_NAME[sk]);
}
static int filled_sample(uint32_t r, int cur)     /* a random sample slot with a sample in it (an empty user slot
                                                  * never); none at all: cur */
{
    int n = smp_slots(), have = 0;
    for (int i = 0; i < n; i++)
        have += smp_get(i) != 0;
    if (!have)
        return cur;
    have = (int)((r >> 8) % (uint32_t)have);
    for (int i = 0; i < n; i++)
        if (smp_get(i) && !have--)
            return i;
    return cur;
}
static void act_scramble(void)                   /* a random sound: the engine stays (a drum key keeps its model) */
{
    int trk = sel_trk();
    uint8_t *par = proj.trk[trk].par;
    static const uint8_t P[] = {TP_E1, TP_E2, TP_E3, TP_E4, TP_CUT, TP_RES, TP_A, TP_D, TP_S, TP_R, TP_FENV, TP_LAMT};
    uint32_t r = plat_ms() * 2654435761u + ui.frame;
    int n = (int)sizeof P;
    undo_sound(trk);
    if (trk < NTRK)
        mark_edited(trk);      /* (2026-11-27) */
    if (is_drum(trk)) {
        int key = ui.dsound % DL_NSOUND;
        for (int k = 0; k < dm_knobs(par[TP_DRUM(key, DP_MODEL)] % NDM); k++) {   /* (a model with eight: all of them) */
            int q = k < 4 ? TP_DRUM(key, DP_K1 + k) : TP_DRUMX(key, k - 4);
            const tp_info_t *in = tp_info_par(q, par);
            r = r * 1664525u + 1013904223u;
            par[q] = (uint8_t)(in->lo + (int)((r >> 8) % (uint32_t)(in->hi - in->lo + 1)));
            if (in->kind == PK_SAMPLE)               /* (the sample model's sample: a filled slot) */
                par[q] = (uint8_t)filled_sample(r, par[q]);
        }
        engine_set_all(trk);
        mark_dirty();
        return;
    }
    for (int i = 0; i < n; i++) {
        const tp_info_t *in = tp_info_par(P[i], par);
        int span = in->hi - in->lo, v;
        r = r * 1664525u + 1013904223u;
        v = in->lo + (int)((r >> 8) % (uint32_t)(span + 1));
        if (P[i] == TP_A || P[i] == TP_S)
            v = in->lo + (v - in->lo) / 2 + (P[i] == TP_S ? span / 3 : 0);
        if (in->kind == PK_SAMPLE)                   /* (the sample engine's sample: a filled slot, an empty user
                                                      * slot never) */
            v = filled_sample(r, par[P[i]]);
        par[P[i]] = (uint8_t)clampi(v, in->lo, in->hi);
    }
    memset(proj.trk[trk].name, 0, NAME_LEN);
    engine_set_all(trk);
    mark_dirty();
}
static void do_save_preset(void) { save_user_preset(ui.ask_arg); }
static void save_user_preset(int slot)
{
    int trk = sel_trk();
    char t[16];
    if (is_aux(trk))
        return;
    user_presets[slot].engine = proj.trk[trk].par[TP_ENGINE];
    memcpy(user_presets[slot].par, proj.trk[trk].par, NTP_SOUND);
    user_presets[slot].o2fine = proj.trk[trk].par[TP_O2FINE];
    memcpy(user_presets[slot].name, proj.trk[trk].name, NAME_LEN);
    if (!user_presets[slot].name[0])
        s_cat(user_presets[slot].name, EG_NAME[proj.trk[trk].par[TP_ENGINE] % NENGINE]);
    if (presets_save() != 0) {
        say_no("NOT SAVED", "flash error");
        return;
    }
    (void)t;                                     /* (no popup: the heart pulses, 2026-11-28) */
}
static void act_save_preset(int slot)
{
    ui.ask_arg = (uint8_t)slot;
    if (user_presets[slot].name[0]) {
        char q[32];
        num_s((uint32_t)slot + 1u, s_cat(q, "REPLACE USER PRESET "));
        s_cat(q + s_len(q), "?");
        ask(q, do_save_preset);
    } else
        do_save_preset();
}
/* the kits: a kit is a name, the track's sound (par[0..NTP_SOUND)) and its keys (par[TP_DRUM0..TP_O2FINE)): app.h KIT_LEN.
 * Loading one keeps the track's mix, players and MIDI OUT */
static void kit_pack(const uint8_t *par, const char *name, uint8_t *img)
{
    memset(img, 0, NAME_LEN);
    for (int i = 0; i < NAME_LEN - 1 && name[i]; i++)
        img[i] = (uint8_t)name[i];
    memcpy(img + NAME_LEN, par, NTP_SOUND);
    memcpy(img + NAME_LEN + NTP_SOUND, par + TP_DRUM0, KIT_KEYS);
}
/* the factory kits, from the default kit (Loom): the others tools/gen_kits.py's (kits.h GKIT: each key's model, knobs 1..8,
 * volume, pan, play mode, the key's decay) */
static void kit_factory(int k, uint8_t *img)
{
    uint8_t par[NTP];
    sound_default(par, EG_DRUMLINE);
    if (k >= 1)
        for (int key = 0; key < DL_NSOUND; key++) {
            const uint8_t *g = GKIT[k - 1][key];
            par[TP_DRUM(key, DP_MODEL)] = g[0];
            for (int j = 0; j < 4; j++) {
                par[TP_DRUM(key, DP_K1 + j)] = g[1 + j];
                par[TP_DRUMX(key, j)] = g[5 + j];
            }
            par[TP_DRUM(key, DP_VOLUME)] = g[9];
            par[TP_DRUM(key, DP_PAN)] = g[10];
            par[TP_DRUM(key, DP_MODE)] = g[11];
            par[TP_DRUM(key, DP_DECAY)] = g[12];
        }
    for (int key = 0; key < DL_NSOUND; key++)    /* (every factory kit's keys: random 10 %) */
        par[TP_DRUM(key, DP_RANDOM)] = 13;
    kit_pack(par, kit_name(k), img);
}
static void kit_apply(int trk, const uint8_t *img, int dev)
{
    uint8_t *par = proj.trk[trk].par;
    undo_sound(trk);
    memcpy(par, img + NAME_LEN, NTP_SOUND);
    par[TP_ENGINE] = EG_DRUMLINE;
    memcpy(par + TP_DRUM0, img + NAME_LEN + NTP_SOUND, KIT_KEYS);
    keys_fix(par, dev);                          /* (dev: a user kit saved by a development build) */
    memcpy(proj.trk[trk].name, img, NAME_LEN);
    proj.trk[trk].name[NAME_LEN - 1] = 0;
    engine_set_all(trk);
    mark_dirty();
}
static void act_kit(int k)
{
    uint8_t img[KIT_LEN];
    char t[24];
    int trk = sel_trk();
    if (!is_drum(trk))
        return;
    int dev = 0;
    if (k < NFKITS)
        kit_factory(k, img);
    else if ((dev = kit_load(k - NFKITS, img)) < 0) {
        kit_label(k, t);
        say_no("NO KIT", t);
        return;
    }
    if (k < NFKITS) {                            /* (a factory kit: no FX sends, 2026-12-04) */
        img[NAME_LEN + TP_SEND1] = img[NAME_LEN + TP_SEND2] = 0;
        for (int d = 0; d < DL_NSOUND; d++)
            img[NAME_LEN + NTP_SOUND + (TP_DRUM(d, DP_SEND1) - TP_DRUM0)] =
                img[NAME_LEN + NTP_SOUND + (TP_DRUM(d, DP_SEND2) - TP_DRUM0)] = 0;
    }
    kit_apply(trk, img, dev);
    kit_label(k, t);
    say("KIT", t);
}
static void do_save_kit(void)
{
    uint8_t img[KIT_LEN];
    char nm[NAME_LEN], t[24];
    int trk = sel_trk(), slot = ui.ask_arg % NUSER_KITS;
    memcpy(nm, proj.trk[trk].name, NAME_LEN);
    nm[NAME_LEN - 1] = 0;
    if (!nm[0])
        num_s((uint32_t)slot + 1u, s_cat(nm, "kit "));
    kit_pack(proj.trk[trk].par, nm, img);
    if (kit_save(slot, img) != 0) {
        say_no("NOT SAVED", "flash error");
        return;
    }
    (void)t;                                     /* (no popup: the heart pulses, 2026-11-28) */
}
static void act_save_kit(int slot)
{
    if (!is_drum(sel_trk()))
        return;
    ui.ask_arg = (uint8_t)slot;
    if (user_kit_name[slot][0]) {
        char q[32];
        num_s((uint32_t)slot + 1u, s_cat(q, "REPLACE KIT K"));
        s_cat(q + s_len(q), "?");
        ask(q, do_save_kit);
    } else {
        lst.open = 0;
        do_save_kit();
    }
}
/* clear a scene; the one playing hands over to the nearest other scene (below first) at once, or, the only one,
 * starts again plain: pattern 1 on every track, nothing muted */
static void act_clear_scene(void)
{
    int n = ui.ask_arg % NSCENE, to = -1;
    char t[16];
    undo_arr();
    if (seq.cue == n)
        engine_scene(cur_scene(), SCENE_BAR);    /* (cued: the cue is off) */
    if (n == cur_scene()) {
        if (ui.scene_from < NSCENE && ui.scene_from != n && pats.scene[ui.scene_from].used)
            to = ui.scene_from;                  /* (its key pressed and held: back to the scene before it) */
        for (int d = 1; d < NSCENE && to < 0; d++)
            if (n - d >= 0 && pats.scene[n - d].used)
                to = n - d;
            else if (n + d < NSCENE && pats.scene[n + d].used)
                to = n + d;
        if (to < 0) {
            memset(pats.scene[n].pat, 0, sizeof pats.scene[n].pat);   /* (the brain's key stays) */
            pats.scene[n].mute = 0;
            pats.scene[n].weave = 0;
            to = n;
        } else
            pats.scene[n].used = 0;
        engine_scene(to, SCENE_NOW);
        proj.scene = (uint8_t)to;
    } else
        pats.scene[n].used = 0;
    mark_dirty();
    num_s((uint32_t)n + 1u, s_cat(t, "S"));
    say("CLEARED", t);
}
static int save_project(int slot)
{
    int rc;
    if (playing() && slot != proj_slot) {
        say_no("STOP FIRST", "to change slots");
        return -1;
    }
    if (seq.rec || seq.rec_wait) {    /* a recording writes the patterns while they are packed: the copy would not match its CRC */
        say_no("STOP RECORDING", "to save");
        return -1;
    }
    rc = project_save(slot);
    if (rc == -7 || rc == -8) {                  /* (the projects' room full: nothing written; it said "flash error"
                                                  * till 2026-12-05) */
        say_no("NOT SAVED", "MEMORY FULL");
        return rc;
    }
    if (rc != 0) {
        say_no("NOT SAVED", "flash error");
        return rc;
    }
    proj_slot = (uint8_t)slot;
    ui.dirty = 0;
    return 0;
}
static void do_save_slot(void)
{
    char t[16];
    if (save_project(ui.ask_arg) == 0) {
        num_s((uint32_t)ui.ask_arg + 1u, s_cat(t, "Song "));
        say("SAVED", t);
    }
}
static void act_save_slot(int slot)
{
    ui.ask_arg = (uint8_t)slot;
    if (project_exists(slot) && slot != proj_slot) {
        char q[32];
        num_s((uint32_t)slot + 1u, s_cat(q, "REPLACE SONG "));
        s_cat(q + s_len(q), "?");
        ask(q, do_save_slot);
    } else
        do_save_slot();
}
static void after_load(void)
{
    for (int t = 0; t < NTRK; t++)                /* (the MIDI engine: gone; its tracks play knit) */
        if (proj.trk[t].par[TP_ENGINE] == EG_MIDI)
            proj.trk[t].par[TP_ENGINE] = EG_KNIT;
    ui.fav_on = 0;                               /* (another song: its own favorites) */
    tape_range_reset = 1;                        /* (its lanes' note ranges its own) */
    proj.clock = SEQ_CLK_INTERNAL;               /* (no clock in or out, no notes, no CCs: 2026-11-14) */
    proj.rsv[3] &= (uint8_t)~CC_IN_ENDLESS;      /* (CC in, large type: gone from Setup, 2026-11-15) */
    if (large_type())
        large_type_set(0);
    proj.send_notes = 0;
    proj.rsv[2] |= CC_OUT_OFF;
    proj.rsv[2] &= (uint8_t)~SCENES_OUT;
    project_apply();
    gfx_apply();
    apply_brain();
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
    undo.valid = 0;
    ui.bar = 0;
}
static void do_load_proj(void)
{
    int slot = ui.ask_arg % NPROJ;
    char t[16];
    engine_transport(0);
    engine_panic();
    project_device_get();                        /* (Setup's settings and the theme are the FM-1's, not the project's:
                                                  * they stay, and the touch below keeps them in the slot that opens
                                                  * at power-on) */
    if (project_load(slot) != 0) {
        project_device_put();
        say_no(proj_slot >= NPROJ ? "OLD FORMAT" : "EMPTY SLOT", "defaults loaded");
    } else {
        project_device_put();
        num_s((uint32_t)slot + 1u, s_cat(t, "Song "));
        say("LOADED", t);
        project_touch(slot);                     /* (the slot loaded last opens at power-on) */
    }
    if (proj_slot < NPROJ)                       /* (an older format's project: project_load left no slot) */
        proj_slot = (uint8_t)slot;
    after_load();
    ui.dirty = 0;
}
static uint32_t proj_seed = 1;
static void do_random_sounds(void)               /* HOME's RANDOMIZE PRESETS: T2-T8 a new band, the patterns kept */
{
    undo_sounds(1, NTRK_RUN - 1);
    project_random_sounds(plat_ms() * 2654435761u ^ proj_seed++);
    for (int t = 1; t < NTRK_RUN; t++)
        engine_set_all(t);
    mark_dirty();
    say("RANDOMIZED", "T2 to T6");
}
static int new_song_slot(void)                   /* a new song's slot: the first free one, else the one open */
{
    for (int s = 0; s < NPROJ; s++)
        if (!project_exists(s))
            return s;
    return proj_slot < NPROJ ? proj_slot : 0;
}
static void do_new_proj(void)
{
    int slot = new_song_slot();
    char t[16];
    engine_transport(0);
    engine_panic();
    project_device_get();                        /* (Setup's settings stay the FM-1's) */
    project_defaults();
    project_device_put();
    memset(two_row, 0, sizeof two_row);          /* (a new song: two rows of knobs on their upper again) */
    project_random_sounds(plat_ms() * 2654435761u ^ proj_seed++);   /* a band of its own each time */
    after_load();
    proj_slot = (uint8_t)slot;
    ui.dirty = 1;
    if (save_project(slot) == 0)                 /* (written now: the slot is the new song's, and opens at power-on) */
        ui.dirty = 0;
    num_s((uint32_t)slot + 1u, s_cat(t, "Song "));
    say("NEW SONG", t);
}
static void new_song_ask(void)
{
    static char q[32];
    int slot = new_song_slot();
    q[0] = 0;
    if (project_exists(slot))
        num_s((uint32_t)slot + 1u, s_cat(q, "NEW SONG OVER SONG "));
    else
        s_cat(q, "NEW SONG?");
    if (project_exists(slot))
        s_cat(q + s_len(q), "?");
    ask(q, do_new_proj);
}

static void action_run(int a)
{
    switch (a) {
    case A_COPY_SOUND: snd_clip = (uint8_t)(sel_trk() + 1); say("COPIED", "sound"); break;
    case A_PASTE_SOUND: act_paste_sound(); break;
    case A_COPY_KEY:
        key_clip = (uint8_t)(sel_trk() + 1);
        key_clip_k = (uint8_t)(ui.dsound % DL_NSOUND);
        say("COPIED", DL_SOUND_NAME[key_clip_k]);
        break;
    case A_PASTE_KEY: act_paste_key(); break;
    case A_ENGINE: {                             /* another engine: its first sound */
        int f = preset_first(ui.pick_engine);
        set_tp(sel_trk(), TP_ENGINE, ui.pick_engine);
        if (f >= 0) {
            preset_apply(sel_trk(), f);
            ui.preset_i = (uint16_t)f;
        }
        say("ENGINE", EG_NAME[ui.pick_engine % NENGINE]);
        break;
    }
    case A_EFFECT: {
        int ft = fx_page(ui.page) ? (ui.page == P_FX1 ? AUX_FX1 : AUX_FX2) : sel_trk();
        set_tp(ft, TP_ENGINE, ui.pick_fx % NFXPICK);
        say("EFFECT", fx_label(ui.pick_fx % NFXPICK));
        break;
    }
    case A_PRESET:
        if (NPRESETS) {
            load_preset(sel_trk(), &PRESETS[ui.pick_preset % NPRESETS]);
            ui.preset_i = ui.pick_preset;
            say("PRESET", PRESETS[ui.pick_preset % NPRESETS].name);
        }
        break;
    case A_SCRAMBLE: act_scramble(); say("SCRAMBLED", 0); break;
    case A_SAVE_PRESET: act_save_preset(ui.pick_slot % NUSER_PRESETS); return;
    case A_KIT: act_kit(ui.pick_kit % NKITS); break;
    case A_SAVE_KIT: act_save_kit(ui.pick_kslot % NUSER_KITS); return;
    case A_INIT:
        undo_sound(sel_trk());
        sound_reset(proj.trk[sel_trk()].par, proj.trk[sel_trk()].par[TP_ENGINE]);
        memset(proj.trk[sel_trk()].name, 0, NAME_LEN);
        engine_set_all(sel_trk());
        mark_dirty();
        say("RESET", EG_NAME[proj.trk[sel_trk()].par[TP_ENGINE] % NENGINE]);
        break;
    case A_FOLLOW: case A_USB_AUDIO: case A_LARGE_TYPE: case A_PLAYMODE: case A_FTYPE: case A_FX_HP: case A_FX_LP:
    case A_FX_SEND:
    case A_MIDI_OUT: case A_LOOP_FREE: case A_CC_OUT: case A_SCENES_OUT: case A_MIDI_CC: case A_USB_HOST: case A_KIT_FILTER:
    case A_CC_IN: case A_FX_WIDTH: case A_BEND_DEPTH: case A_BEND_SPEED: case A_BRIGHT:
        return;   /* (ALGORITHM sets them; SEL
                                                                                    * leaves the list) */
    case A_LOAD_PROJ:
        ui.ask_arg = ui.pick_slot % NPROJ;
        if (ui.dirty)
            ask("LOSE UNSAVED CHANGES?", do_load_proj);
        else {
            do_load_proj();
            lst.open = 0;                        /* (the other song: back to its page, as after the question) */
        }
        return;
    case A_NEW_PROJ: new_song_ask(); return;
    case A_RANDOM_SOUNDS: ask("NEW SOUNDS ON T2 TO T6?", do_random_sounds); return;
    case A_SAVE_TO: act_save_slot(ui.pick_save % NPROJ); break;
    case A_PANIC: engine_panic(); say("ALL NOTES OFF", 0); break;
    case A_LIFT: tape_lift_do(0); break;
    case A_DROP: tape_drop_do(); break;
    case A_SPLIT: tape_split_do(0); break;
    case A_JOIN: tape_join_do(0); break;
    case A_ERASE: tape_erase_do(); break;
    case A_LOOP: tape_loop_do(); break;
    case A_UNDO_TAKE: tape_undo_take_do(); break;
    case A_INSERT_BAR: tape_insert_do(tools_all); return;
    case A_MEMO: tape_memo_jump(); break;
    default: break;
    }
    say_tool = 0;
    lst.open = 0;
}
static void list_sel(void)
{
    list_build();
    if (!lst.n)
        return;
    if (lst.row[lst.sel].kind == LK_KNOB || (lst.row[lst.sel].kind == LK_PICK && pick_sets(lst.row[lst.sel].id))) {
        lst.open = 0;                                /* (a setting or a knob: ALGORITHM changed it; SEL is back) */
        return;
    }
    if (lst.row[lst.sel].kind == LK_ACTION || lst.row[lst.sel].kind == LK_PICK)
        action_run(lst.row[lst.sel].id);
}

/* ------------------------------------------------------------- input --- */
static void save_key(int k)
{
    int w = ui.knote[k];
    if (w > 15)
        return;
    if (snd_page(ui.page) && !is_aux(sel_trk())) {
        act_save_preset(w);
        return;
    }
    if (w >= NPROJ) {
        say_no("THREE SLOTS", "white keys 1 to 3");
        return;
    }
    act_save_slot(w);
}
static void keys_take(uint32_t keys, uint32_t btn)   /* the keys pressed and let go since the last look */
{
    uint32_t ch = keys ^ ui.keys, i;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u) {
            if (keys >> i & 1u) {
                ui.card = 0;
                ui.btn_used |= btn;
                key_down((int)i);
            } else {
                if (ui.kmode[i] == KM_SAVE) {
                    ui.kmode[i] = KM_NONE;
                    save_key((int)i);
                } else
                    key_up((int)i);
            }
        }
}
/* (2026-11-21) the keys looked at between a big card's halves too: a card drawn again at every key (Scale, Chords,
 * Arp, Tuning) took long enough for a quick press and release to fall between two looks */
static uint8_t scr_off;                          /* the display asleep (2026-12-18) */
static void ui_keys_poll(void)
{
    if (scr_off)
        return;
    keys_take(plat_keys(), ui.btn);
}
/* the step picked heard (2026-12-02): its notes on while it is picked, off as another is (or the page left) */
static uint8_t stp_pv_n, stp_pv_trk, stp_pv_note[SQ_NN];
static void stp_preview(int t, int s)
{
    int r = 1;
    engine_ratchet_cancel();                     /* (a ratchet's hits still to come: none, 2026-12-05) */
    for (int i = 0; i < stp_pv_n; i++)
        engine_key(stp_pv_trk, stp_pv_note[i], 0, 0);
    stp_pv_n = 0;
    if (t < 0)
        return;
    if (!stp_melodic(t))                         /* (Pattern-Mix's RATCHET: its hits over the step, as it plays) */
        r = stp_ratchet(t, s);
    for (int k = 0; k < SQ_NN; k++) {
        int v = stp_steps(t)[s % stp_len_ui()][k] & 127;   /* (a note held on there too) */
        if (!v)
            continue;
        if (stp_melodic(t) && !is_drum(t))       /* (melodic: kept without OCT's octave) */
            v = clampi(v + 12 * key_oct(), 1, 127);
        engine_key(t, v, 1, 100);
        engine_ratchet(t, v, r, (int)(150000u / (proj.tempo_x10 ? proj.tempo_x10 : 1200u)));   /* (timed by the engine) */
        stp_pv_note[stp_pv_n++] = (uint8_t)v;
    }
    stp_pv_trk = (uint8_t)t;
}
static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), ch, i;
    int32_t e, ev[NE];
    if (scr_off) {                               /* asleep: the first key, button or knob wakes it, does nothing
                                                  * else (its release neither) */
        int any = (btn & ~ui.btn) || (keys & ~ui.keys);
        for (i = 0; i < NE; i++)
            any |= ui_enc((int)i) != 0;
        ui.btn = btn, ui.btn_used |= btn, ui.keys = keys;
        if (any) {
            scr_off = 0;
            plat_screen_on(1);
            ui.act_t = plat_ms();
            ui_redraw_all();
        }
        return;
    }
    if (plat_ms() - ui.act_t >= 600000u) {     /* (ten minutes untouched: the display off, the user 2026-12-18) */
        scr_off = 1;
        plat_screen_on(0);
        return;
    }
    if (stp_pv_n && (ui.page != P_STEP || ui.keys))   /* (the step's notes off: the page left, a key played) */
        stp_preview(-1, 0);
#ifndef PLAT_HOST                                /* (the host's buttons: the logical ones) */
    if (sel_confirm())                           /* (a choice confirmed: the button marked SEL, 2026-12-02) */
        btn = sel_swap(btn);
#endif
    ch = btn ^ ui.btn;
    ui.btn = btn;
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        int hold = i != B_PLAY && !(i == B_SEL && ui.page == P_METRO);   /* (Tempo's SEL: tap tempo on the press) */
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.any_btn = 1;
            ui.card = 0;
            ui.btn_used |= btn & ~m;
            ui.btn_used &= ~m;
            ui.btn_t[i] = plat_ms();
            if (i == B_OCTDN || i == B_OCTUP) {
                oct_down((int)i);
                continue;
            }
            if (i == B_HOME && ui.ask) {
                if (!ask_gauge_on())             /* (the gauge: only the needle answers, 2026-11-17) */
                    ask_end(0);
                ui.btn_used |= m;
                continue;
            }
            if ((i == B_REC || (i == B_PLAY && ui.page != P_CHAIN)) && home_held() && !ui.ask) {
                do_undo(i == B_PLAY);
                ui.btn_used |= m | 1u << B_HOME;
                continue;
            }

            if (i == B_REC)                      /* (REC pressed: the tape's tools left, the keys record) */
                ui.seq_lat = 0;
            if (i == B_REC && playing() && !ui.ask) {
                rec_down();
                continue;
            }
            if (!hold)
                button_down((int)i);
        } else {
            if (ui.card == i + 1u)
                ui.card = 0;
            if (i == B_OCTDN || i == B_OCTUP) {
                oct_up((int)i);
                continue;
            }
            if (i == B_REC && ui.rec_held) {
                rec_up();
                continue;
            }
            if (hold && !(ui.btn_used & m))
                button_up((int)i);
        }
    }
    if ((btn & (1u << B_OCTDN | 1u << B_OCTUP)) == (1u << B_OCTDN | 1u << B_OCTUP))
        ui.btn_used |= 1u << B_OCTDN | 1u << B_OCTUP;
    holds();
    ch = keys ^ ui.keys;
    keys_take(keys, btn);
    for (i = 0; i < NE; i++)
        if ((ev[i] = ui_enc((int)i)) != 0) {
            ui.card = 0;
            ui.btn_used |= btn;
            ui.act_t = plat_ms();               /* (a knob is a touch too: the display's sleep) */
        }
    if (btn || keys || ch)
        ui.act_t = plat_ms();
    if (ui.ask) {                                /* asked on SAVE's page: KNOB 1 turns the hand, right over: the answer */
        if (ask_gauge_on()) {                    /* (the needle: a second in a field answers, 2026-11-17) */
            if (ev[EN_K1]) {
                ui.ask_dial = (int8_t)clampi(ui.ask_dial + (int)ev[EN_K1], -ASK_DIAL, ASK_DIAL);
                save_fresh(0);
            }
            if (ui.ask_dial <= -ASK_ZONE || ui.ask_dial >= ASK_ZONE) {
                uint32_t now = plat_ms() | 1u;
                if (!ui.ask_zone_t)
                    ui.ask_zone_t = now;
                else if (now - ui.ask_zone_t >= ASK_REST) {
                    int yes = ui.ask_dial < 0;
                    ui.ask_zone_t = 0;
                    int away = ui.page != P_SAVE;
                    save_hold = 1, ask_end(yes);   /* (left YES, right NO; KNOB 1 then rests a moment) */
                    if (away)                    /* (elsewhere: KNOB 1's turn goes on into nothing; from after the
                                                  * answer's work: an erase takes a while) */
                        gauge_rest_t = plat_ms() | 1u;
                }
            } else
                ui.ask_zone_t = 0;
        }
        return;
    }
    if (gauge_rest_t && ev[EN_K1]) {             /* (the gauge answered: KNOB 1 turned on still, nothing, till it
                                                  * rests 400 ms) */
        uint32_t now = plat_ms();
        if (now - gauge_rest_t < 400u)
            ev[EN_K1] = 0, gauge_rest_t = now | 1u;
        else
            gauge_rest_t = 0;
    }
    e = ev[EN_SELECT];
    if (e) {
        if (home_held())
            ;                                    /* (the tempo moved to GLO's Tempo page) */
        else if (lst.open)
            list_move(e);
        else if (ui.page == P_ARRANGE)           /* HOME: SELECT moves the head */
            tape_knob(-1, e);
        else                                     /* (SEQ too: ALGORITHM between the Sequencer and Scene Chain, the step
                                                  * on SELECT, 2026-12-14) */                                   /* (the sampler too: Sample Record a page, 2026-11-27) */
            page_turn(e > 0 ? 1 : -1);
    }
    if ((e = ev[EN_ALGO]) != 0) {
        if (lst.open)
            list_change(e);
        else if (page_btn_held(B_EDIT) && !is_aux(sel_trk())) {   /* EDIT held: ALGORITHM picks the engine */
            ui.pick_engine = (uint8_t)eng_next(proj.trk[sel_trk()].par[TP_ENGINE] % NENGINE, e > 0 ? 1 : -1);
            if (ui.pick_engine != proj.trk[sel_trk()].par[TP_ENGINE])
                action_run(A_ENGINE);
        } else if (!(ui.page == P_SREC && sampler_on()) &&   /* (the sampler: its take's tape stays) */
                   !page_global(ui.page))    /* (GLO's pages, FX I, FX II...: every tape's, no tape's pill, so no tape
                                              * picked here either, 2026-11-26: R11 for real) */
            track_step((int)e);
    }
    if ((e = ev[EN_PRESET]) != 0) {
        if (!home_held() && !(ui.page == P_SREC && sampler_on()) &&
            ((ui.page != P_FX1 && ui.page != P_FX2 && ui.page != P_GFX) || two_rows_page(ui.page)))   /* (the effects:
                                                  * every tape's, no tape to pick, 2026-11-25; two rows: the row) */   /* (the sampler: no presets under it) */                        /* (HOME + PRESETS: nothing; the tempo is GLO's Tempo page) */
            presets(e);
    }
    for (i = 0; i < 4; i++)
        if ((e = ev[EN_K1 + i]) != 0) {
            if (lst.open && !ui.card)
                continue;
            knob((int)i, e);
        }
}

/* ------------------------------------------------------------- lights --- */
static void leds(void)
{
    uint32_t b = 0, k = 0, dim = 0, mid = 0, i;
    int trk = sel_trk(), rec = recording();
    if (playing() && !chain_running())           /* (PLAY lit while the transport runs, REC while recording is armed
                                                  * or on: 2026-11-18; not for the Scene Chain's, 2026-12-14) */
        b |= 1u << B_PLAY;
    if (rec)
        b |= 1u << B_REC;
    (void)rec;
    if (ui.page == P_ARRANGE)                    /* (HOME's page: HOME lit) */
        b |= 1u << B_HOME;
    /* the buttons that do something here: the page's own (always; HOME on HOME alone, never in another menu), SEL
     * where it opens a list with something in it (an open list or a question: SEL and HOME answer) */
    b |= 1u << PAGE_BTN[page_group(ui.page)].btn;
    if ((ui.ask && ui.page != P_SAVE) || lst.open || sel_has_list() || (ui.page == P_SAVE && !ui.ask) ||
        (ui.page == P_SREC && sampler_on()) ||   /* (SAVE's page: SEL runs its action; */
        ui.page == P_ARRANGE || ui.page == P_METRO)   /* HOME:
                                                                        * the punch-in FX; Tempo: tap tempo) */
        b |= 1u << B_SEL;
    if (1) {                                     /* (the lights always on, 2026-11-21: proj.lights not read) */
        if (pfx_mode()) {                 /* the punch-in FX: their eleven white keys lit, full while held; black 1-6
                                           * the tracks (off muted, full the selected, mid the rest) */
            for (i = 0; i < NPF; i++)
                dim |= 1u << WHITE_K[i];
            for (i = 0; i < TAPE_N; i++)
                if (!(seq.mute >> i & 1u)) {
                    if ((int)i == trk)
                        k |= 1u << BLACK_K[i];
                    else
                        mid |= 1u << BLACK_K[i];
                }
            k |= ui.keys;
        } else if (ui.page == P_ARRANGE && seq_tools()) {   /* the tape's tools: white 1-11 lit, the black keys dark */
            for (i = proj.rsv[3] & HARDCORE ? 1 : 0; i < 11; i++)   /* (white 1-11: undo, redo, the tools, 10 and
                                                  * 11 the memo; HARDCORE: no undo, redo) */
                dim |= 1u << WHITE_K[i];
            if (pats.tape.memo)
                mid |= 1u << WHITE_K[8];         /* (a memo to jump to: white 9 half lit, 2026-12-14) */
            k |= ui.keys;                        /* (the black keys dark: no job in the tools) */
        } else if (ui.page == P_CHAIN) {        /* SEQ's Scene Chain: the keys with a scene lit
                                                  * (2026-12-14) */
            uint32_t has = 0;
            for (i = 0; i < sc_n; i++)
                if (sc_l[i] < SC_MAXN)
                    has |= 1u << sc_l[i];
            dim |= has;
            k |= ui.keys & has;                  /* (only the keys with a letter: no sample kit's, 2026-12-18) */
        } else if (ui.page == P_MIX) {           /* Mix's black keys: dark, no job (2026-11-27) */
            static const uint8_t MT[8] = {0, 1, 2, 3, 4, 5, AUX_FX1, AUX_FX2};
            for (i = 0; i < 8 && 0; i++)
                if (MT[i] >= NSEQT || !(seq.mute >> MT[i] & 1u)) {
                    if (MT[i] == trk)
                        k |= 1u << BLACK_K[i];
                    else
                        mid |= 1u << BLACK_K[i];
                }
            k |= ui.keys;                         /* (white keys: play, same as every other page) */
        } else
            k |= ui.keys;
        if (ui.page == P_ARRANGE && !pfx_mode() && !seq_tools() && trk >= 0 && trk < TAPE_N &&
            (pats.tape.sq_on >> trk & 1u) && pats.tape.sq_mode[trk])   /* (the sequencer on, pattern-mix: the white
                                                  * keys with a pattern on them lit, out of its page, 2026-11-21) */
            for (i = 0; i < SQ_FING; i++)
                if (stp_any_in(pats.tape.sq_fing[trk][i]))
                    mid |= 1u << WHITE_K[i];     /* (as bright as punch-in's black keys) */
        if (!pfx_mode() && !seq_tools() && ui.page != P_CHAIN && trk >= 0 && ukit_of(trk) >= 0 &&
            !(ui.page == P_ARRANGE && trk < TAPE_N && (pats.tape.sq_on >> trk & 1u))) {   /* (HOME, its sequencer on: the
                                                  * sequencer's lights alone, 2026-12-18) a user kit: the keys with a
                                                  * sample half lit, the one picked on its Kit page full (R25) */
            for (i = 0; i < SMP_KITW; i++) {     /* (each white key as the kit's key it plays: OCT+ / OCT- move the
                                                  * lights with the sounds, 2026-11-26) */
                const int s = ukit_key((int)i);
                if (s < 0)
                    continue;
                if (smp_ukit[ukit_of(trk)][s])
                    mid |= 1u << WHITE_K[i];
                if ((ukit_page(ui.page) || ui.page == P_ENGINE) && s == ui.ukey % SMP_KITW && smp_ukit[ukit_of(trk)][s])
                    k |= 1u << WHITE_K[i];       /* (the picked key: lit with a sample alone, 2026-12-04) */
            }
        }
    }
#ifndef PLAT_HOST                                /* (the host's buttons: the logical ones) */
    if (sel_confirm())                           /* (the button marked SEL lit for it) */
        b = sel_swap(b);
#endif
    loom_lights(b, k, 1, (dim | mid) & ~k, rec);
    plat_lights_mid(0, mid & ~k);
}

/* ------------------------------------------------------ screen reader --- */
#define SP_IN_MS 400u
static struct {
    uint32_t page, trk, kh[4], lh, nh;
    int16_t tempo;
    int8_t playing;
    uint8_t started, step, scene;
} sp PLAT_POOL;
/* (the screen reader: gone. The simulator still logs what the header shows, for the tests' "said") */
static void sp_msg(const char *a, const char *b, uint32_t flags)
{
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    char t[100];
    uint32_t i, k = 0;
    for (i = 0; i < 48u && a && a[i]; i++)
        t[k++] = a[i];
    if (b && b[0] && k)
        t[k++] = ' ';
    for (i = 0; i < 48u && b && b[i]; i++)
        t[k++] = b[i];
    t[k] = 0;
    ann_say(t, 0, flags);
#else
    (void)a, (void)b, (void)flags;
#endif
}

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    memset(&lst, 0, sizeof lst);
    ui.touched = -1;
    ui.solo_tap_trk = 0xFF;
    ui.page = P_ARRANGE;                         /* the Tape page */
    if (sel_trk() >= TAPE_N)
        proj.trk_sel = 0;
    ui.rem[0] = 60;
    ui.nrem = 1;
    ui.act_t = plat_ms();
    ui.scene_seen = 0xFF;
    ui.scene_from = 0xFF;
    ui.last_inst = (uint8_t)(is_aux(sel_trk()) ? 0 : sel_trk());
    apply_brain();
    engine_tempo(proj.tempo_x10);
    engine_groove(proj.groove);
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    if (getenv("LOOM_THEME"))                        /* the host's screenshots in another theme */
        proj.rsv[1] = (uint8_t)(THEME_SET | (uint32_t)atoi(getenv("LOOM_THEME")) % NTHEMES);
    theme = THEME_OF_PROJ();
    cv_grain(SKEUO ? K_BG : 0);
#endif
    if (splash_done)                                 /* (at boot the splash stays: its frames end it, splash_frame) */
        lcd_fill(0, 0, 240, 240, K_BG);
}

/* CAPTURE (2026-11-25): REC held a second, no key played meanwhile, notes kept (seq.c seq_capture): the last eight bars
 * onto the tape; the recording REC began (playing) ended, REC's release doing nothing */
static uint8_t cap_keys, cap_done, cap_busy;
static void capture_frame(void)
{
    uint32_t f;
    int r;
    if (!(ui.btn >> B_REC & 1u))
        cap_keys = cap_done = 0;
    else if (ui.keys)
        cap_keys = 1;
    if (cap_busy) {                              /* (the rest of the notes, as the queue takes them) */
        f = plat_lock();
        r = seq_capture(&seq, 0);
        plat_unlock(f);
        if (r <= 0) {
            cap_busy = 0;
            tape_edited();
            say("CAPTURED", "the last 8 bars");
        }
        return;
    }
    if (!(ui.btn >> B_REC & 1u) || cap_keys || cap_done || plat_ms() - ui.btn_t[B_REC] < 1000u || home_held())
        return;
    cap_done = 1;
    if (ui.rec_held && !ui.rec_latched) {        /* (playing: the recording REC began, nothing in it, ended) */
        rec_end();
        ui.rec_held = 0;
    }
    f = plat_lock();
    r = seq_capture(&seq, 1);
    plat_unlock(f);
    if (r < 0)
        return;
    ui.btn_used |= 1u << B_REC;                  /* (REC's release: nothing) */
    cap_busy = 1;
}
void ui_frame(void)
{
    if (ui.page == P_STATUS && (ui.keys & 1u) && (ui.keys >> (NKEYS - 1) & 1u) && !ui.ask) {   /* (System: the lowest
                                                  * and the highest key held: DEBUG and MIDI for this boot, DEBUG
                                                  * opened; every frame: both in one scan came apart, 2026-12-18) */
        dbg_on = 1;
        ui.page = P_DEBUG;
        ui_redraw_all();
    }
    {                                            /* (the user kits on a tape with a Scale: dsp/sample.h smp_ukit_white) */
        uint8_t m = 0;
        for (int t = 0; t < TAPE_N; t++)
            if (ukit_of(t) >= 0 && sc_on(t))
                m |= (uint8_t)(1u << ukit_of(t));
        smp_ukit_white = m;
        m = 0;
        for (int t = 0; t < TAPE_N; t++)       /* (a sample kit with Chords on: a chord on one sample, 2026-11-28) */
            if (ukit_of(t) >= 0 && ch_on(t))
                m |= (uint8_t)(1u << t);
        smp_ukit_chord = m;
    }
    dbg_service();                               /* (DEBUG's counts, 2026-12-18) */
    scene_service();                             /* (the scenes: 2026-12-14) */
    store_pct_service(ui.page == P_ARRANGE && (seq_tools() || pfx_mode()));   /* (before any drawing: lz.c) */
    strum_service();
    capture_frame();
    uset_service();                              /* (a user sample's settings, the user kits: saved by themselves) */
    save_ask_service();                          /* (SAVE PRESET's question, 2026-11-27) */
    if (ui.page == P_SREC && !sampler_on() && !is_aux(sel_trk()) &&
        proj.trk[sel_trk()].par[TP_ENGINE] == EG_SAMPLE) {   /* Sample Record: the sampler itself (2026-11-27) */
        sampler_open();
        ui_redraw_all();
    }
    input();
    tape_frame();
    if (playing() != ui.playing) {
        ui.playing = (uint8_t)playing();
        if (!ui.playing) {
            rec_off();
            tape_stopped();
            ui.play_fresh = 0;
        }
    }
    if (ui.restart && !playing())                /* PLAY twice quickly while playing: stopped, now from the start */
        play_restart();
    if (chain_pending && !playing()) {           /* (Scene Chain's PLAY while playing: now from its first scene) */
        chain_pending = 0;
        chain_go();
    }
    if (ui.page != P_ARRANGE)
        ui.seq_lat = 0;                          /* (the tape's tools live on the Tape page) */
    if (cur_scene() != ui.scene_seen) {
        if (ui.scene_seen != 0xFF)               /* not boot's first catch-up: no Program Change for that */
            cc_out_scene(cur_scene());            /* (MIDI: its Program Change, midicc.c) */
        ui.scene_seen = (uint8_t)cur_scene();
        ui.scene_pg = (uint8_t)(cur_scene() / 16);   /* (the keys follow the scene playing to its page) */
        if (ui.bar * 16 >= tpat(sel_trk())->len)
            ui.bar = 0;
    }
    eng_midi_trk = (uint8_t)inst_trk();          /* channels 12-16's track, for midi_track() in the interrupt */
    cc_in_drain();                               /* MIDI in: the CC map, the scenes (midicc.c) */
    if (seq.crop_dirty) {                        /* a queued loop reached its bar line */
        seq.crop_dirty = 0;
        mark_dirty();
    }
    seq.rec_replace = 0;
    if (sampler_on() && ui.page != P_SREC)       /* (the sampler lives on Sample Record: left, it closes) */
        sampler_close();
    {                                            /* Sample Recorder: the USB port the computer's while it is open, the
                                                  * pick before given back when it is left (2026-12-15) */
        static int8_t srec_usb = -1;
        if (ui.page == P_SREC && srec_usb < 0) {
            srec_usb = (int8_t)(plat_usb_host_state() != 0);
            if (srec_usb)
                plat_usb_host(0), usb_want = 0, usb_quiet = 1;   /* (no "USB / to a computer", 2026-12-18) */
        } else if (ui.page != P_SREC && srec_usb >= 0) {
            if (srec_usb)
                plat_usb_host(1), usb_want = 1, usb_quiet = 1;
            srec_usb = -1;
        }
    }
    {                                            /* (Instrument entered: the sound of the tape's note under the head) */
        static uint8_t was_sound;
        if (ui.page == P_SOUND && !was_sound)
            tape_inst_follow();
        else if (ui.page != P_SOUND && was_sound)
            for (int k = 0; k < TAPE_N; k++)
                tape_inst_p[k] = 0;
        was_sound = ui.page == P_SOUND;
    }
    sampler_service();
    ink_follow();
    seq.metro_page = (uint8_t)((ui.page == P_METRO || ui.page == P_CLICK) && !seq.ext);   /* (Tempo: its metronome heard, stopped too) */
    draw_header();
    sampler_service();                           /* (recording: the USB ring read between the bands too, 2026-11-19) */
    draw_page();
    sampler_service();
    /* (draw_rec_strip: step record's, not on the tape) */
    if (!(lst.open && !ui.card) && !(ui.card && LARGE)) {   /* (large type: a card over them too) */
        draw_tag();
        draw_knobs();
    }
    draw_footer();
    draw_xrun_dot();
    leds();
#if defined(PLAT_HOST) && !defined(PLAT_WEB)
    ann_tick(plat_ms());
#endif
    ui.frame++;
}

void ui_input_only(void)
{
    strum_service();
    input();
}
void ui_redraw(void)                             /* every band drawn again at the next frame (their signatures forgotten) */
{
    for (uint32_t i = 0; i < sizeof ui.sig / sizeof ui.sig[0]; i++)
        ui.sig[i] = 0;
}
