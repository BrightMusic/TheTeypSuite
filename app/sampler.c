/* SPDX-License-Identifier: MPL-2.0 */
/* Sampling on the FM-1 (2026-11-15): the computer plays into it over USB (usb_audio_out: the FM-1 is its speaker), the
 * sample engine's Instrument page opens the sampler (RECORD), and a take goes straight into the user sample bank in
 * flash, as tools/sampleio.py lays a sample out (dsp/sample.h): its checkpoints (the IMA decoder's state every SMP_BLK
 * samples), then its IMA ADPCM, at 22050 Hz, mono (L + R).
 * The way after zp12's sampler (github.com/zvenson/zp12, firmware/src/sp_sampler.c, GPL-3.0; the method, not its
 * code): the room erased first (the sound stutters while the flash erases), then the input read from the USB ring in
 * the main loop (plat.h plat_usb_in_*), each 256-byte page programmed just after a USB packet came in, so the next one
 * is never lost (a page holds the interrupts ~0.7 ms). The take lies past the bank's data, in one window (the
 * checkpoints there, the ADPCM after them); PLAY plays the part kept (engine.c prev_master); DONE keeps only that part
 * (start and end any sample): it encodes it anew at the take's room's start (a sector at a time, each read before it
 * is erased: the source never lies before the destination), so what was trimmed away is free again, then writes its
 * entry into the bank's header (its sector read, erased and written back) and closes the sampler; nothing taken or
 * under 10 ms: DONE just closes it. UNDO forgets the take (its room is free again).
 * In the extra windows no sector may hold an update record's mark ("AT" at 0xF06): a page that would is changed by
 * one nibble there. Part of the app's unity build, after samples.c. */
#define NSR_RATE 5
static const uint16_t SR_RATES[NSR_RATE] = {8000, 11025, 16000, 22050, 32000};   /* (8 kHz: lo-fi, the longest, 2026-11-18) */   /* RATE: lower, longer (4 bits a sample
                                                      * whatever the rate: IMA ADPCM, the bank's format) */
static const char *const SR_RATE_N[NSR_RATE] = {"8 kHz", "11 kHz", "16 kHz", "22 kHz", "32 kHz"};
#define SR_RATE ((uint32_t)SR_RATES[sr.rate_i % NSR_RATE])
#define SR_COLS 200
enum { SR_IDLE, SR_ARM, SR_READY, SR_REC, SR_DONE, SR_FLUSH };   /* (SR_RSV1: the erasing before a take, gone
                                                      * 2026-11-20: the take starts at once, its room erased after it) */   /* (SR_FLUSH: the take from RAM into the flash) */
static const int16_t SR_STEP[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55,
    60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
    4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767};
static const int8_t SR_IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
static struct {
    uint8_t on, rate_i;                   /* rate_i: RATE (SR_RATES), 22 kHz at first */
    volatile uint8_t state;
    volatile uint8_t isr;                 /* the take's input in the audio interrupt (sampler_isr); 0: none */
    volatile uint8_t full;                /* (the interrupt: the room is full) */
    uint32_t v0, vend, ckmax, adp0, erased;  /* the take's room (virtual offsets): its checkpoints at v0, ADPCM at adp0 */
    volatile uint32_t n;                     /* samples taken */
    uint32_t maxn;                           /* the most that fit */
    uint32_t r, pk_last;                     /* the ring read (the interrupt's), the packet a part last followed */
    volatile uint32_t dropped;               /* input frames lost (the ring overrun) */
    int32_t pred, idx;                       /* the encoder's state */
    float z1, z2, prev, lpa;                 /* the input's two low-passes (0.42 of the rate), the last frame */
    uint32_t ph, step;                       /* the resampling: the next output's phase, a frame's step (Q16) */
    uint8_t half, lo;                        /* the nibble waiting for its pair */
    uint8_t *seg[3];                         /* the take in RAM (2026-11-19, Groove OS's way: no flash while it
                                              * takes): the effects' lines, lent (engine.c eng_lines) */
    uint32_t segn[3], ram;                   /* their bytes, all of them */
    uint32_t ab, ck0, cb;                    /* ADPCM bytes in RAM (from 0); the checkpoints' start there, their bytes */
    uint32_t fl, bad;                        /* SR_FLUSH: the bytes written so far (the ADPCM, then the checkpoints);
                                              * bytes the flash read back wrong */
    volatile uint8_t mute, muted;            /* the output faded out (the flash erased and written after the take:
                                              * silence, not a stutter, 2026-11-19); the interrupt: faded */
    float g;                                 /* (the fade's gain) */
    volatile uint32_t clip_ms, nclip;        /* the input clipped: when last, how often */
    uint8_t clipcol[(SR_COLS + 7) / 8];      /* the waveform's columns with a clip in them */
    uint32_t t_rec, w_rec;                       /* (the take's start: the time, the input's frame count: what came in
                                                  * against what should have, 2026-11-19) */
    int8_t clo[SR_COLS], chi[SR_COLS];       /* the waveform: each column's lowest and highest (the room while it
                                              * takes, the take after) */
    smp_t ps;                                /* the take as a sample (in flash where it lies): PLAY, the waveform */
    uint32_t ts, te;                         /* the trim: start (a checkpoint's: a multiple of SMP_BLK), end (samples) */
    uint32_t t_knob[4], t_trim;              /* (each knob once a turn; START's and END's last detent) */
} sr;

/* the room after the bank's data in the window it ends in (none: 0) */
extern const smp_t *volatile eng_prev_smp;     /* (engine.c: the sample PLAY plays) */
static void sr_cols_clear(void)
{
    memset(sr.clo, 0, sizeof sr.clo);
    memset(sr.chi, 0, sizeof sr.chi);
}
static void sr_prev_stop(void) { eng_prev_smp = 0; }
static int sr_prev_on(void) { return eng_prev_smp == &sr.ps && eng_prev_pos >= 0; }
/* the flash banks (2026-12-18, the user): A the rest of the window the bank ends in, B the windows after it (a take may
 * cross one seam there); the user picks one (KNOB 3) before a take. A rest under 8 KB: no A */
static uint8_t sr_bank;                          /* 0 A, 1 B */
static void sr_banks(uint32_t *a0, uint32_t *ae, uint32_t *b0, uint32_t *be)
{
    const uint8_t *h = plat_data(SMP_BANK_BASE);
    uint32_t end = SMP_BANK_HDR, off;
    int r;
    *a0 = *ae = *b0 = *be = 0;
    if (h && sb_rd32(h) == SMP_BANK_MAGIC && SMP_BANK_VER_OK(h[4]) && h[6])
        end = SMP_BANK_HDR + sb_rd32(h + 8);
    end = (end + 0xFFFu) & ~0xFFFu;
    if (end >= SMP_BANK_SIZE || (r = smp_reg_of(end, &off)) < 0)
        return;
    *a0 = end;
    *ae = smp_reg_v(r) + smp_reg_size(r);
    if (*ae - *a0 < 0x2000u)                     /* (too small for a take's checkpoints: no A) */
        *ae = *a0;
    if (r + 1 < SMP_NREG) {
        *b0 = smp_reg_v(r + 1);
        *be = *b0 + smp_reg_size(r + 1);
        if (r + 2 < SMP_NREG)                    /* (one seam crossed: smp_t adp2) */
            *be = smp_reg_v(r + 2) + smp_reg_size(r + 2);
    }
}
static uint32_t sr_room(uint32_t *v0, uint32_t *vend)   /* the picked bank's room (none: 0) */
{
    uint32_t a0, ae, b0, be;
    sr_banks(&a0, &ae, &b0, &be);
    /* (only the user changes the bank, 2026-12-18: an empty one shows 0 s) */
    *v0 = sr_bank ? b0 : a0;
    *vend = sr_bank ? be : ae;
    return *vend - *v0;
}
static uint32_t sr_ram_bytes(void)               /* the RAM a take may use (the effects' lines) */
{
    uint32_t t = 0, b;
    for (int k = 0; k < 3; k++) {
        sr.seg[k] = eng_lines(k, &b);
        sr.segn[k] = sr.seg[k] ? b : 0u;
        t += sr.segn[k];
    }
    return sr.ram = t;
}
static uint32_t sr_room_b;                        /* the room as the sampler opened (or its take was erased), bytes:
                                                  * the time left shown, not counted down live (2026-11-20) */
static uint32_t sr_room_secs10(void)             /* the room now, tenths of a second */
{
    uint32_t v0, ve, room = sr_room(&v0, &ve);
    if (room > sr_ram_bytes())                   /* (a take: no more than RAM holds, 2026-11-19) */
        room = sr.ram;
    return room / 68u * 128u * 10u / SR_RATE;    /* (68 bytes hold 128 samples: 64 of ADPCM, 4 of checkpoint) */
}
static uint32_t sr_room_all;                     /* A + B, bytes */
static void sr_room_snap(void)                   /* (the picked bank's time left over the line; A + B beside) */
{
    uint32_t a0, ae, b0, be, v0, ve;
    sr_banks(&a0, &ae, &b0, &be);
    sr_room_all = (ae - a0) + (be - b0);
    sr_room_b = sr_room(&v0, &ve);
}
static uint32_t sr_room_shown10(void) { return sr_room_b / 68u * 128u * 10u / SR_RATE; }   /* (at the rate now) */
static uint32_t sr_play_end;                     /* (PLAY ended by itself: when; the switch still a moment, 2026-12-18) */
static int sr_live(void)                         /* (audio comes in: the packets still counting; unplugged, a config can
                                                  * linger, 2026-12-18) */
{
    static uint32_t lw, lt;                      /* (2026-12-18: the ring's write index moving, as a take reads it;
                                                  * unplugged, the config lingers on the device: the hint never came
                                                  * back. Runde 48's packet count stopped takes: not that one) */
    const uint32_t w = plat_usb_in_w(), now = plat_ms();
    if (w != lw || !lt)
        lw = w, lt = now | 1u;
    return plat_usb_in_live() && now - lt < 800u;
}
extern volatile uint8_t eng_lend_req, eng_lent;   /* (engine.c: the effects' lines lent) */
uint8_t *eng_lines(int i, uint32_t *bytes);
static int sr_erase(uint32_t v)
{
    uint32_t off;
    return smp_reg_of(v, &off) < 0 ? -1 : plat_data_erase(off);
}
static int sr_write(uint32_t v, uint8_t *p, uint32_t n)
{
    uint32_t off;
    int r = smp_reg_of(v, &off);
    if (r < 0)
        return -1;
    if (r > 0)                                   /* (an update record's mark: never at 0xF06 of an extra window's sector) */
        for (uint32_t i = 0; i + 1u < n; i++)
            if (((v + i) & 0xFFFu) == 0xF06u && p[i] == 'A' && p[i + 1] == 'T')
                p[i + 1] ^= 1u;
    return plat_data_write(off, p, n);
}
static void sr_rec_begin(void);
static void sr_start(void)                       /* RECORD: the room found, the take begun */
{
    uint32_t room = sr_room(&sr.v0, &sr.vend);
    if (!plat_usb_in_live()) {                   /* (nothing comes in yet: armed, the take begins as audio comes,
                                                  * sampler_service; 2026-11-20) */
        sr.state = SR_ARM;
        return;
    }
    if (room < 0x2000u) {
        say_no("NO ROOM", "for a sample");
        return;
    }
    sr.maxn = room / 68u * 128u;
    sr.ckmax = ((sr.maxn + SMP_BLK - 1u) / SMP_BLK * 4u + 3u) & ~3u;
    sr.adp0 = sr.v0 + sr.ckmax;
    sr.maxn = (sr.vend - sr.adp0) * 2u;
    if (sr.maxn > (sr.ckmax / 4u) * SMP_BLK)
        sr.maxn = (sr.ckmax / 4u) * SMP_BLK;
    {                                            /* (no more than RAM holds: the take there till it stops; the flash
                                                  * erased only as far as it can reach) */
        uint32_t rm = sr_ram_bytes() / 68u * 128u;
        if (sr.maxn > rm) {
            sr.maxn = rm;
            sr.ckmax = (sr.maxn / SMP_BLK * 4u + 3u) & ~3u;
            sr.adp0 = sr.v0 + sr.ckmax;
            sr.vend = (sr.adp0 + sr.maxn / 2u + 0xFFFu) & ~0xFFFu;
        }
        sr.ck0 = sr.maxn / 2u;                   /* (in RAM: the ADPCM, then the checkpoints) */
    }
    sr_prev_stop();
    sr.erased = sr.v0;
    sr_cols_clear();
    sr_rec_begin();
}
static uint8_t *sr_at(uint32_t i)                /* byte i of the take's RAM */
{
    for (int k = 0; k < 3; k++) {
        if (i < sr.segn[k])
            return sr.seg[k] + i;
        i -= sr.segn[k];
    }
    return 0;
}
static void sr_put(uint32_t i, uint8_t b)
{
    uint8_t *p = sr_at(i);
    if (p)
        *p = b;
}
static void sr_rec_begin(void)                   /* the room erased: the take from now */
{
    sr.n = 0;
    sr.pred = sr.idx = 0;
    sr.z1 = sr.z2 = sr.prev = 0.0f;
    sr.ph = 0;
    sr.step = (44100u << 16) / SR_RATE;          /* (an output every 44100 / rate input frames) */
    sr.lpa = 1.0f - fm_expf(-6.2831853f * 0.42f * (float)SR_RATE / 44100.0f);
    sr.half = 0;
    sr.ab = sr.cb = sr.fl = sr.bad = 0;
    sr.erased = sr.v0;
    sr.nclip = sr.clip_ms = 0;
    memset(sr.clipcol, 0, sizeof sr.clipcol);
    sr.dropped = 0;
    sr.full = 0;
    sr.r = plat_usb_in_w();                      /* (what came in while erasing is gone) */
    sr.t_rec = plat_ms();
    sr.w_rec = sr.r;
    sr.pk_last = plat_usb_in_pkts();
    eng_lend_req = 1;                            /* (the lines: the interrupt takes nothing till the engine let them go) */
    sr.state = SR_REC;
    sr.isr = 1;                                  /* (last: the audio interrupt takes the input from now) */
}
/* IMA ADPCM: a code decoded (the decoder's state moved on; the sample), a sample encoded (tools/sampleio.py
 * ima_encode: the decoder's own state, moved on as the decoder will; its code) */
static int32_t sr_dec(uint32_t code, int32_t *pred, int32_t *idx)
{
    int32_t step = SR_STEP[*idx], d = step >> 3;
    if (code & 4u) d += step;
    if (code & 2u) d += step >> 1;
    if (code & 1u) d += step >> 2;
    *pred = code & 8u ? *pred - d : *pred + d;
    *pred = *pred < -32768 ? -32768 : *pred > 32767 ? 32767 : *pred;
    *idx += SR_IDX[code & 7u];
    *idx = *idx < 0 ? 0 : *idx > 88 ? 88 : *idx;
    return *pred;
}
static uint32_t sr_enc(int32_t x, int32_t *pred, int32_t *idx)
{
    int32_t step = SR_STEP[*idx], left;
    uint32_t code = x < *pred ? 8u : 0u;
    left = x < *pred ? *pred - x : x - *pred;
    if (left >= step) code |= 4u, left -= step;
    if (left >= step >> 1) code |= 2u, left -= step >> 1;
    if (left >= step >> 2) code |= 1u;
    sr_dec(code, pred, idx);
    return code;
}
static void sr_sample(int32_t x)                 /* one sample of the take (22050 Hz, 16 bit) */
{
    uint32_t code;
    if (sr.n % SMP_BLK == 0u) {                  /* a checkpoint: the decoder's state before this sample */
        uint32_t c = ((uint32_t)sr.pred & 0xFFFFu) | (uint32_t)sr.idx << 16;
        for (int b = 0; b < 4; b++)
            sr_put(sr.ck0 + sr.cb++, (uint8_t)(c >> (8 * b)));
    }
    code = sr_enc(x, &sr.pred, &sr.idx);
    if (!sr.half) {
        sr.lo = (uint8_t)code;
        sr.half = 1;
    } else {
        sr_put(sr.ab++, (uint8_t)(sr.lo | code << 4));
        sr.half = 0;
    }
    {                                            /* the waveform's column (over the room while it takes) */
        uint32_t c = (uint32_t)((uint64_t)sr.n * SR_COLS / sr.maxn);
        int32_t v = x >> 8;
        if (c < SR_COLS) {
            if (v < sr.clo[c]) sr.clo[c] = (int8_t)v;
            if (v > sr.chi[c]) sr.chi[c] = (int8_t)v;
        }
    }
    sr.n++;
}
/* the audio interrupt (app.c app_render, every block, after the engine): the take's input from the USB ring,
 * low-passed, resampled, encoded into RAM (the effects' lines: once the engine let them go) */
static void sampler_isr(int32_t *lr, uint32_t n)
{
    uint32_t w, t;
    {                                            /* the fade (the flush's silence) */
        float to = sr.mute ? 0.0f : 1.0f;
        if (sr.g != to || to < 1.0f) {
            float d = (to - sr.g) / (float)(n ? n : 1u), g = sr.g;
            for (uint32_t i = 0; i < n; i++) {
                g += d;
                lr[2u * i] = (int32_t)((float)lr[2u * i] * g);
                lr[2u * i + 1u] = (int32_t)((float)lr[2u * i + 1u] * g);
            }
            sr.g = to;
        }
        sr.muted = (uint8_t)(sr.mute && sr.g == 0.0f);
    }
    if (!sr.isr || !eng_lent)
        return;
    (void)t;
    w = plat_usb_in_w();
    if (w - sr.r > PLAT_USB_IN_N - 64u) {        /* (fell behind: the oldest are gone) */
        sr.dropped += w - sr.r - PLAT_USB_IN_N / 2u;
        sr.r = w - PLAT_USB_IN_N / 2u;
    }
    while (sr.r != w) {
        uint32_t f;
        int32_t x;
        if (sr.n >= sr.maxn) {
            sr.full = 1;
            sr.r = w;
            break;
        }
        f = plat_usb_in_at(sr.r++);
        x = ((int32_t)(int16_t)(f & 0xFFFFu) + (int32_t)(int16_t)(f >> 16)) >> 1;
        {                                        /* (a side at full scale: clipped, 2026-11-19) */
            int32_t a = (int16_t)(f & 0xFFFFu), b = (int16_t)(f >> 16);
            if (a >= 32700 || a <= -32700 || b >= 32700 || b <= -32700) {
                uint32_t c = sr.maxn ? (uint32_t)((uint64_t)sr.n * SR_COLS / sr.maxn) : 0u;
                sr.nclip++;
                sr.clip_ms = plat_ms() | 1u;
                if (c < SR_COLS)
                    sr.clipcol[c >> 3] |= (uint8_t)(1u << (c & 7u));
            }
        }
        sr.z1 += ((float)x - sr.z1) * sr.lpa;    /* (44.1 kHz to the rate: two low-passes, then each output between
                                                  * this frame and the last, interpolated; zp12's way) */
        sr.z2 += (sr.z1 - sr.z2) * sr.lpa;
        while (sr.ph < 65536u && sr.n < sr.maxn) {
            float y = sr.prev + (sr.z2 - sr.prev) * (float)sr.ph * (1.0f / 65536.0f);
            sr_sample((int32_t)(y < -32768.0f ? -32768.0f : y > 32767.0f ? 32767.0f : y));
            sr.ph += sr.step;
        }
        sr.ph -= 65536u;
        sr.prev = sr.z2;
    }
}
/* the take as a sample, read where it lies (one window: no split) */
/* the bank's bytes by virtual offset over one window and the next (a take across their seam): sv_init(v), sv_at(v) */
static const uint8_t *sv_a, *sv_b;
static uint32_t sv_s;
static int sv_init(uint32_t v)
{
    uint32_t o;
    const uint8_t *p;
    int r = smp_reg_of(v, &o);
    if (r < 0 || !(p = plat_data(o)))
        return -1;
    sv_a = p - v;
    sv_s = smp_reg_v(r) + smp_reg_size(r);
    sv_b = 0;
    if (r + 1 < SMP_NREG && smp_reg_of(sv_s, &o) >= 0 && (p = plat_data(o)) != 0)
        sv_b = p - sv_s;
    return 0;
}
static inline uint8_t sv_at(uint32_t v) { return v < sv_s ? sv_a[v] : sv_b ? sv_b[v] : 0xFFu; }
static int sr_ps_build(void)
{
    uint32_t oa, oc, we;
    const uint8_t *a, *c;
    int r;
    memset(&sr.ps, 0, sizeof sr.ps);
    if ((r = smp_reg_of(sr.adp0, &oa)) < 0 || smp_reg_of(sr.v0, &oc) < 0 || !(a = plat_data(oa)) || !(c = plat_data(oc)))
        return -1;
    sr.ps.adp = a;
    sr.ps.ck = (const uint32_t *)(const void *)c;
    sr.ps.n = sr.ps.split = sr.n;
    we = smp_reg_v(r) + smp_reg_size(r);
    if (sr.adp0 + (sr.n + 1u) / 2u > we) {       /* (on in the next window: from sample split) */
        uint32_t o2;
        if (smp_reg_of(we, &o2) < 0 || !(sr.ps.adp2 = plat_data(o2)))
            return -1;
        sr.ps.split = (we - sr.adp0) * 2u;
    }
    sr.ps.rate = (uint16_t)SR_RATE;
    sr.ps.root = 60;
    return 0;
}
/* the waveform over the take (as the sample engine's: each column the lowest and highest, decoded from flash) */
static void sr_cols_take(void)
{
    smp_cache_t c;
    sr_cols_clear();
    if (!sr.ps.n)
        return;
    smp_cache_reset(&c);
    for (uint32_t x = 0; x < SR_COLS; x++) {
        int32_t i0 = (int32_t)((uint64_t)x * sr.ps.n / SR_COLS), i1 = (int32_t)((uint64_t)(x + 1u) * sr.ps.n / SR_COLS);
        float lo = 0.0f, hi = 0.0f;
        for (int32_t i = i0; i < i1 || i == i0; i++) {
            float v = smp_one(&c, &sr.ps, i);
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
        sr.clo[x] = (int8_t)(lo * 127.0f);
        sr.chi[x] = (int8_t)(hi * 127.0f);
    }
}
static void sr_stop(void)                        /* STOP: the take from RAM into the flash (SR_FLUSH), then kept */
{
    if (sr.state != SR_REC)
        return;
    {
        uint32_t f = plat_lock();                /* (the interrupt's input off: the rest is the main loop's) */
        sr.isr = 0;
        plat_unlock(f);
    }
    if (sr.half) {                               /* (an odd take: its last pair padded) */
        sr_put(sr.ab++, sr.lo);
        sr.half = 0;
    }
    sr.fl = 0;
    sr.state = SR_FLUSH;
}
static void sr_flush_end(void)
{
    eng_lend_req = 0;                            /* (the lines back to the effects) */
    sr.mute = 0;
    sr.ts = 0;
    sr.te = sr.n;
    sr.state = sr.n >= 64u && !sr_ps_build() ? SR_DONE : SR_READY;
    if (sr.state == SR_READY)
        say_no("NOTHING TAKEN", 0);
    else {
        sr_cols_take();
        if (sr.bad) {
            char t[24];
            s_cat(num_s(sr.bad, t), " bytes wrong");
            say_no("FLASH VERIFY", t);
        } else if (sr.dropped) {                 /* (input lost: the interrupt fell behind the USB) */
            char t[24];
            s_cat(num_s(sr.dropped * 1000u / 44100u + 1u, t), " ms lost");
            say_no("TAKE HAS GAPS", t);
        }
    }
}
static int sr_flush_step(uint32_t budget_ms)     /* a part of the flush (0: all of it); 1 when it is done */
{
    static uint8_t b[256];
    uint32_t t0 = plat_ms(), na = sr.ab, nc = sr.cb;
    sr.mute = 1;
#ifndef PLAT_HOST
    if (budget_ms && !sr.muted)                  /* (faded out first: the erasing holds the audio) */
        return 0;
#endif
    {
        uint32_t need = (sr.adp0 + na + 0xFFFu) & ~0xFFFu;
        while (sr.erased < need) {               /* the room the take needs, a sector a pass */
            if (sr_erase(sr.erased)) {
                say_no("ERASE ERROR", 0);
                eng_lend_req = 0;
                sr.mute = 0;
                sr.state = SR_READY;
                return 1;
            }
            sr.erased += 0x1000u;
            if (budget_ms)
                return 0;
        }
    }
    while (sr.fl < na + nc) {
        uint32_t base = sr.fl < na ? 0u : na, n = (sr.fl < na ? na : na + nc) - sr.fl, v, src, i;
        if (n > 256u)
            n = 256u;
        src = sr.fl < na ? sr.fl : sr.ck0 + (sr.fl - na);
        v = sr.fl < na ? sr.adp0 + sr.fl : sr.v0 + (sr.fl - base);
        {                                        /* (a flash page at a time: up to its end) */
            uint32_t pg = 256u - (v & 0xFFu);
            if (n > pg)
                n = pg;
        }
        for (i = 0; i < n; i++)
            b[i] = *sr_at(src + i);
        if (sr_write(v, b, n)) {
            say_no("WRITE ERROR", 0);
            eng_lend_req = 0;
            sr.mute = 0;
            sr.state = SR_READY;
            return 1;
        }
        {                                        /* (read back: what the flash holds is what was taken) */
            uint32_t off;
            const uint8_t *fp = smp_reg_of(v, &off) < 0 ? 0 : plat_data(off);
            for (i = 0; fp && i < n; i++)
                if (fp[i] != b[i])
                    sr.bad++;
        }
        sr.fl += n;
        if (budget_ms && plat_ms() - t0 >= budget_ms)
            return 0;
    }
    sr_flush_end();
    return 1;
}
static void sr_flush_all(void)
{
    if (sr.state == SR_FLUSH)
        while (!sr_flush_step(0))
            ;
}
/* main loop: the erasing a sector at a time, the take (up to ~12 ms of input and pages a frame) */
static uint32_t sr_mute_t;                      /* (after SAVE: the computer's audio still muted a while, the bank's
                                                  * writes done first; it stuttered, the user 2026-12-18) */
static void sampler_service(void)
{
    uint32_t t0 = plat_ms();
    if (sr_mute_t && t0 - sr_mute_t >= 1500u) {
        sr_mute_t = 0;
        if (!sr.on)
            plat_usb_play_gain(4096u);
    }
    if (!sr.on)
        return;
    {
        static int was;
        const int on = sr_prev_on();
        if (was && !on)
            sr_play_end = plat_ms() | 1u;
        was = on;
    }
    plat_usb_play_gain(sr.state == SR_DONE || sr.state == SR_FLUSH || sr_mute_t ? 0u : 4096u);   /* (the take there: the computer's
                                                  * audio muted, 2026-11-19) */
    if (sr.state == SR_FLUSH) {
        sr_flush_step(8u);                       /* (a part a pass: the card stays alive) */
        return;
    }
    if (sr.state == SR_ARM && plat_usb_in_live())   /* (armed: the audio came, the take begins) */
        sr_start();
    if (sr.state != SR_REC)
        return;
    if (!sr_live() || sr.full)                   /* the computer stopped playing (or unplugged), the room is full: the
                                                  * take ends */
        sr_stop();
    (void)t0;
}
/* the bank's header sector (4 KB: the header, then the data's first 2 KB) into the canvas, changed by fn, written
 * back; the user samples gone meanwhile (smp_user_drop), read again after (smp_user_scan) */
static int sr_header(int (*fn)(uint8_t *h, void *a), void *a)
{
    uint8_t *b = (uint8_t *)(void *)cv_px;       /* (the screen's canvas: free between frames, drawn again after) */
    const uint8_t *f = plat_data(SMP_BANK_BASE);
    int rc;
    if (!f)
        return -1;
    lcd_sync();
    for (uint32_t i = 0; i < 4096u; i++)
        b[i] = f[i];
    if ((rc = fn(b, a)) != 0)
        return rc;
    smp_user_drop();
    rc = plat_data_erase(SMP_BANK_BASE);
    for (uint32_t i = 0; !rc && i < 4096u; i += 256u)
        rc = plat_data_write(SMP_BANK_BASE + i, b + i, 256u);
    smp_user_scan();
    for (int i = 0; i < 6; i++)
        ui.sig[i] = 0x5A5A5A5Au;                 /* (every band drawn again: the canvas held the sector) */
    return rc;
}
static void sr_put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
typedef struct { char name[SMP_NAME]; uint32_t adp, ck, n, end; } sr_ent_t;
static int sr_add_entry(uint8_t *h, void *arg)   /* the take's entry appended, the length and CRC its */
{
    sr_ent_t *e = arg;
    uint32_t cnt, len, crc, own = 0;
    uint8_t *p;
    if (sb_rd32(h) != SMP_BANK_MAGIC || !SMP_BANK_VER_OK(h[4]) || !h[6]) {   /* no bank yet: a new header */
        memset(h, 0, SMP_BANK_HDR);
        sr_put32(h, SMP_BANK_MAGIC);
        h[4] = SMP_BANK_VER;
        sr_put32(h + 16, SMP_BANK_SIZE);
    }
    cnt = h[6];
    for (uint32_t i = 0; i < cnt; i++)
        own += !(h[SMP_ENT0 + i * SMP_ENT + 33] & SMP_E_FACTORY);
    if (cnt >= SMP_NENT || own >= SMP_NUSER)
        return 2;
    p = h + SMP_ENT0 + cnt * SMP_ENT;
    memset(p, 0, SMP_ENT);
    for (int i = 0; i < SMP_NAME && e->name[i]; i++)
        p[i] = (uint8_t)e->name[i];
    sr_put32(p + 12, e->adp);
    sr_put32(p + 16, e->ck);
    sr_put32(p + 20, e->n);
    p[32] = 60;                                  /* (its root: C4) */
    p[36] = (uint8_t)SR_RATE, p[37] = (uint8_t)(SR_RATE >> 8);
    h[6] = (uint8_t)(cnt + 1u);
    len = sb_rd32(h + 8);
    if (e->end - SMP_BANK_HDR > len)
        len = e->end - SMP_BANK_HDR;
    sr_put32(h + 8, len);
    if (smp_bank_crc(len, &crc))                 /* (the data as in flash: the header sector's data part unchanged) */
        return 3;
    sr_put32(h + 12, crc);
    return 0;
}
/* the kept part (from ts, n samples, ts any sample) written anew at the room's start: decoded where it lies, encoded
 * again from its first sample (its checkpoints new: the start exact), its ADPCM at v0, its checkpoints right after
 * (gathered in the canvas meanwhile). A sector at a time, its bytes gathered in the canvas before it is erased: what
 * is read lies always past what was written (the ADPCM read from adp0 + ts/2 on, written from v0 on, at the same
 * pace) */
static struct { uint8_t *b; uint32_t bi, w; int err; } so;
static void sr_out_flush(void)                  /* the sector gathered: erased, written */
{
    for (uint32_t k = so.bi; k < 4096u; k++)
        so.b[k] = 0xFFu;
    if (!so.err && sr_erase(so.w))
        so.err = 1;
    for (uint32_t k = 0; !so.err && k < so.bi; k += 256u)
        if (sr_write(so.w + k, so.b + k, so.bi - k < 256u ? so.bi - k : 256u))
            so.err = 1;
    so.w += 4096u;
    so.bi = 0;
}
static void sr_out(uint8_t v)
{
    so.b[so.bi++] = v;
    if (so.bi == 4096u)
        sr_out_flush();
}
static int sr_compact(uint32_t ts, uint32_t n, uint32_t *ckp, uint32_t *end)
{
    uint32_t *ckt, nck = 0, off, c0, ckb = (n + SMP_BLK - 1u) / SMP_BLK * 4u;
    uint32_t a_end = sr.v0 + (n + 1u) / 2u, ck0 = (a_end + 3u) & ~3u, e = ck0 + ckb;
    int32_t dp, di, ep, ei;
    uint8_t lo = 0;
    int r1, r2;
    if (sv_init(sr.v0))                          /* (the take's bytes, across the windows' seam: sv_at) */
        return -1;
    if (4096u + (n / SMP_BLK + 1u) * 4u > CV_MAX * sizeof cv_px[0])
        return -1;
    r1 = smp_reg_of(ck0, &off), r2 = smp_reg_of(e - 1u, &off);
    if (r1 < 0 || r2 < 0)
        return -1;
    if (r1 != r2)                                /* (the checkpoints in one window: the next one's start) */
        ck0 = smp_reg_v(r2), e = ck0 + ckb;
#define SRC(m) sv_at(sr.adp0 + ((m) >> 1))       /* (the take's sample m: this byte's nibble) */
    lcd_sync();
    so.b = (uint8_t *)(void *)cv_px;             /* (the screen's canvas, as sr_header: a sector, then the checkpoints) */
    ckt = (uint32_t *)(void *)(so.b + 4096);
    so.bi = 0, so.w = sr.v0, so.err = 0;
    {                                            /* the decoder from the checkpoint before ts */
        uint32_t cv = sr.v0 + ts / SMP_BLK * 4u;
        c0 = (uint32_t)sv_at(cv) | (uint32_t)sv_at(cv + 1u) << 8 | (uint32_t)sv_at(cv + 2u) << 16 |
             (uint32_t)sv_at(cv + 3u) << 24;
    }
    dp = (int16_t)(c0 & 0xFFFFu), di = (int32_t)(c0 >> 16);
    for (uint32_t m = ts / SMP_BLK * SMP_BLK; m < ts; m++)
        sr_dec((uint32_t)(SRC(m) >> ((m & 1u) * 4u)) & 15u, &dp, &di);
    ep = dp, ei = di;                            /* the encoder from the decoder's state: no step at the start */
    for (uint32_t i = 0; i < n && !so.err; i++) {
        uint32_t m = ts + i, code;
        int32_t x = sr_dec((uint32_t)(SRC(m) >> ((m & 1u) * 4u)) & 15u, &dp, &di);
        if (i % SMP_BLK == 0u)
            ckt[nck++] = ((uint32_t)ep & 0xFFFFu) | (uint32_t)ei << 16;
        code = sr_enc(x, &ep, &ei);
        if (!(i & 1u))
            lo = (uint8_t)code;
        else
            sr_out((uint8_t)(lo | code << 4));
    }
    if (n & 1u)
        sr_out(lo);
    while (so.w + so.bi < ck0)                   /* the checkpoints at 4 */
        sr_out(0xFFu);
    for (uint32_t k = 0; k < nck * 4u; k++)
        sr_out((uint8_t)(ckt[k >> 2] >> ((k & 3u) * 8u)));
    if (so.bi)
        sr_out_flush();
    for (int k = 0; k < 6; k++)
        ui.sig[k] = 0x5A5A5A5Au;
#undef SRC
    *ckp = ck0;
    *end = e;
    return so.err ? -1 : 0;
}
static int sr_own_full(void)                     /* no slot for one more: as sr_add_entry counts */
{
    const uint8_t *h = plat_data(SMP_BANK_BASE);
    uint32_t cnt, own = 0;
    if (!h || sb_rd32(h) != SMP_BANK_MAGIC || !SMP_BANK_VER_OK(h[4]))
        return 0;
    cnt = h[6];
    for (uint32_t i = 0; i < cnt; i++)
        own += !(h[SMP_ENT0 + i * SMP_ENT + 33] & SMP_E_FACTORY);
    return cnt >= SMP_NENT || own >= SMP_NUSER;
}
static void sr_save(void)                        /* SAVE: the trimmed take into the next free user slot */
{
    sr_ent_t e;
    uint32_t ts = sr.ts, n = sr.te > ts ? sr.te - ts : 0, ck, end;
    int rc, slot = -1;
    if (sr.state != SR_DONE || n < 64u)
        return;
    if (sr_own_full()) {                         /* (before the take is moved: full, it stays as it is) */
        say_no("SAMPLES FULL", "32 own samples");
        return;
    }
    sr_prev_stop();
    memset(&e, 0, sizeof e);
    {                                            /* its name: "rec 1" .. the first not in the bank */
        for (int k = 1; k < 100; k++) {
            char nm[SMP_NAME] = "rec ";
            int used = 0;
            num_s((uint32_t)k, nm + 4);
            for (int i = 0; i < SMP_NUSER && !used; i++)
                used = s_eq(smp_name(smp_factory() + i), nm);
            if (!used) {
                memcpy(e.name, nm, SMP_NAME);
                break;
            }
        }
    }
    if (sr_compact(ts, n, &ck, &end)) {          /* (what was trimmed away: free again) */
        say_no("NOT SAVED", "flash error");
        sr.state = SR_READY;
        sr_cols_clear();
        return;
    }
    e.ck = ck;
    e.adp = sr.v0;
    e.n = n;
    e.end = end;
    rc = sr_header(sr_add_entry, &e);
    if (rc == 2) {
        say_no("SAMPLES FULL", "32 own samples");
        return;
    }
    if (rc) {
        say_no("NOT SAVED", "flash error");
        return;
    }
    for (int i = 0; i < SMP_NUSER; i++)          /* the track plays it now */
        if (s_eq(smp_name(smp_factory() + i), e.name)) {
            slot = smp_factory() + i;
            break;
        }
    if (slot >= smp_factory()) {                 /* (a new take: the slot's own settings begin again, R22) */
        memset(smp_uset[slot], 0, SMP_USET);
        uset_touch();
    }
    if (slot >= 0 && sel_trk() < NTRK && proj.trk[sel_trk()].par[TP_ENGINE] == EG_SAMPLE && ukit_of(sel_trk()) < 0) {   /* (a
                                                  * sample kit stays one, 2026-12-04) */
        set_tp(sel_trk(), TP_E1, slot);
        set_tp(sel_trk(), TP_E2, 0);
        set_tp(sel_trk(), TP_E3, 127);
        set_tp(sel_trk(), TP_E4, SM_STEADY);     /* (a take keeps its speed on every note, 2026-11-20) */
    }
    say("SAMPLE SAVED", e.name);
    sr.state = SR_IDLE;
    sr.on = 0;
    sr_mute_t = plat_ms() | 1u;                  /* (the computer's audio back 1.5 s after the save, sampler_service:
                                                  * it stayed muted after a take saved, 2026-11-20; heard while saving
                                                  * it stuttered, 2026-12-18) */
}
static uint8_t sr_drop_fact;                     /* (sr_drop_entry: a factory sample's entry, not a user one) */
static int sr_drop_entry(uint8_t *h, void *arg)  /* a sample's entry taken out (its data stays: a full upload tidies
                                                  * the bank); a factory one's: its row empty, the samples page
                                                  * installs it again */
{
    const char *nm = arg;
    uint32_t cnt = h[6];
    for (uint32_t i = 0; i < 2u * cnt; i++) {    /* (then, a user slot's, a factory set's entry no factory row
                                                  * plays: smp_user_scan shows it as one, 2026-12-05) */
        uint8_t *p = h + SMP_ENT0 + (i % cnt) * SMP_ENT;
        char e[SMP_NAME + 1];
        for (int k = 0; k < SMP_NAME; k++)
            e[k] = (char)p[k];
        e[SMP_NAME] = 0;
        if ((i >= cnt ? !sr_drop_fact : !(p[33] & SMP_E_FACTORY) == !sr_drop_fact) && s_eq(e, nm)) {
            i %= cnt;
            for (uint32_t b = 0; b < (cnt - 1u - i) * SMP_ENT; b++)   /* (the later entries down one: no memmove on
                                                                      * the FM-1) */
                p[b] = p[b + SMP_ENT];
            memset(h + SMP_ENT0 + (cnt - 1u) * SMP_ENT, 0, SMP_ENT);
            h[6] = (uint8_t)(cnt - 1u);
            return 0;
        }
    }
    return 1;
}
/* the bank tidied (2026-11-20): an erased sample's entry went, its data stayed, and the room is only what lies past
 * the bank's end (the factory set after the user's samples: an erased one's room never came back). Every sample's
 * ADPCM and checkpoints moved down over the gaps, in the order they lie, a sector gathered in the canvas at a time
 * (what is erased has always been read: each piece goes to where it was or lower); the checkpoints kept in one
 * window, as the scan wants them; then the header's places, length and CRC. 1 moved, 0 nothing worth it, -1 an error */
static uint32_t sr_td_src[2 * SMP_NENT], sr_td_dst[2 * SMP_NENT], sr_td_len[2 * SMP_NENT], sr_td_end;
static uint8_t sr_td_ord[2 * SMP_NENT];
static int sr_tidy_fix(uint8_t *h, void *arg)    /* (sr_header: the entries' new places) */
{
    uint32_t cnt = h[6], crc;
    (void)arg;
    for (uint32_t k = 0; k < 2u * cnt; k++)
        sr_put32(h + SMP_ENT0 + (k >> 1) * SMP_ENT + ((k & 1u) ? 16u : 12u), sr_td_dst[k]);
    sr_put32(h + 8, sr_td_end - SMP_BANK_HDR);
    if (smp_bank_crc(sr_td_end - SMP_BANK_HDR, &crc))
        return 3;
    sr_put32(h + 12, crc);
    return 0;
}
static int sr_tidy(void)
{
    const uint8_t *h = plat_data(SMP_BANK_BASE);
    uint32_t cnt, blk, np, w, old_end, off;
    if (!h || sb_rd32(h) != SMP_BANK_MAGIC || !SMP_BANK_VER_OK(h[4]) || !h[6] || h[6] > SMP_NENT)
        return 0;
    cnt = h[6];
    blk = h[4] == 2u ? SMP_BLK_V2 : SMP_BLK;
    old_end = SMP_BANK_HDR + sb_rd32(h + 8);
    np = 2u * cnt;
    for (uint32_t i = 0; i < cnt; i++) {          /* the pieces: each entry's ADPCM (2i), its checkpoints (2i + 1) */
        const uint8_t *e = h + SMP_ENT0 + i * SMP_ENT;
        uint32_t n = sb_rd32(e + 20);
        sr_td_src[2 * i] = sb_rd32(e + 12), sr_td_len[2 * i] = (n + 1u) / 2u;
        sr_td_src[2 * i + 1] = sb_rd32(e + 16), sr_td_len[2 * i + 1] = (n + blk - 1u) / blk * 4u;
    }
    for (uint32_t k = 0; k < np; k++) {           /* in the order they lie */
        uint32_t j = k;
        while (j > 0 && sr_td_src[sr_td_ord[j - 1]] > sr_td_src[k]) {
            sr_td_ord[j] = sr_td_ord[j - 1];
            j--;
        }
        sr_td_ord[j] = (uint8_t)k;
    }
    w = SMP_BANK_HDR;
    for (uint32_t q = 0; q < np; q++) {           /* their new places, packed */
        uint32_t k = sr_td_ord[q], len = sr_td_len[k];
        int r;
        if (k & 1u) {
            w = (w + 3u) & ~3u;
            r = smp_reg_of(w, &off);
            if (r < 0)
                return 0;
            if (len && w + len > smp_reg_v(r) + smp_reg_size(r))   /* (the checkpoints in one window) */
                w = smp_reg_v(r) + smp_reg_size(r);
        }
        if (w > sr_td_src[k] || sr_td_src[k] + len > old_end)   /* (a piece would move up, or lies past the end:
                                                  * left as it is) */
            return 0;
        sr_td_dst[k] = w;
        w += len;
    }
    sr_td_end = w;
    if (old_end < w + 4096u)                      /* (less than a sector to win) */
        return 0;
    sr_prev_stop();
    lcd_sync();
    smp_user_drop();                              /* (nothing plays the bank while it moves) */
    so.b = (uint8_t *)(void *)cv_px;
    for (uint32_t i = 0; i < SMP_BANK_HDR; i++)   /* (the header sector: its header as it is, for now) */
        so.b[i] = h[i];
    so.bi = SMP_BANK_HDR, so.w = 0, so.err = 0;
    for (uint32_t q = 0; q < np && !so.err; q++) {
        uint32_t k = sr_td_ord[q];
        while (!so.err && so.w + so.bi < sr_td_dst[k])
            sr_out(0xFFu);
        for (uint32_t b = 0; b < sr_td_len[k] && !so.err; b++) {
            const uint8_t *f;
            if (smp_reg_of(sr_td_src[k] + b, &off) < 0 || !(f = plat_data(off)))
                so.err = 1;
            else
                sr_out(*f);
        }
    }
    if (so.bi && !so.err)
        sr_out_flush();
    for (int i = 0; i < 6; i++)
        ui.sig[i] = 0x5A5A5A5Au;
    if (so.err || sr_header(sr_tidy_fix, 0)) {
        smp_user_scan();
        return -1;
    }
    return 1;
}
static void erase_sample_ix(int i);
static void do_erase_sample(void) { erase_sample_ix(proj.trk[sel_trk()].par[TP_E1]); }   /* (the track's own) */
static void erase_sample_ix(int i)               /* sample i erased (a factory one too), its room free (Preset's bin,
                                                  * 2026-11-27) */
{
    char nm[SMP_NAME + 1];
    const char *s = smp_name(i);
    int k;
    for (k = 0; k < SMP_NAME && s[k]; k++)
        nm[k] = s[k];
    nm[k] = 0;
    sr_drop_fact = i < smp_factory();
    if (sr_header(sr_drop_entry, nm))
        say_no("NOT ERASED", sr_drop_fact ? "built in" : 0);
    else if (sr_tidy() < 0)                      /* (its room free again, 2026-11-20) */
        say_no("ERASED", "tidy failed");
    else {
        if (i >= smp_factory() && i < smp_factory() + SMP_NUSER) {   /* (its own settings gone with it, R22) */
            memset(smp_uset[i], 0, SMP_USET);
            uset_touch();
        }
        say("SAMPLE ERASED", nm);
    }
}
static void sampler_erase_ask(void)
{
    int i = proj.trk[sel_trk()].par[TP_E1];
    if (!smp_get(i)) {
        say_no("NO SAMPLE", "nothing to erase");
        return;
    }
    {                                            /* (used by another song: said so, 2026-11-25; there it is silence
                                                  * then) */
        static char q[48];
        int used[NPROJ], nu = 0;
        for (int s = 0; s < NPROJ; s++)
            if (project_slot_uses_sample(s, i, (uint8_t *)cv_px, (uint32_t)sizeof cv_px))
                used[nu++] = s;
        if (nu) {
            char *e = num_s((uint32_t)used[0] + 1u, s_cat(q, "USED IN PROJECT "));
            for (int u = 1; u < nu; u++)
                e = num_s((uint32_t)used[u] + 1u, s_cat(e, " & "));
            s_cat(e, ". STILL DELETE?");
            ask_gauge(q, do_erase_sample);   /* (the needle, as Projects' erase) */
            return;
        }
    }
    ask(i < smp_factory() ? "ERASE FACTORY SAMPLE?" : "ERASE THIS SAMPLE?", do_erase_sample);   /* (a factory one too,
                                                  * 2026-11-16: the samples page installs it again) */
}
static int sr_once(int k)                        /* a knob's turn acts once: again only after 400 ms without one */
{
    uint32_t now = plat_ms();
    int f = now - sr.t_knob[k & 3] > 400u;
    sr.t_knob[k & 3] = now;
    return f;
}
/* the slice engine's four breaks gone (2026-11-20): an installed pack's entries taken out of the bank (92 KB of room
 * for the user's own samples); the song's sample tracks after them moved down a slot, one on a break: the first
 * sample. How many went */
static int sr_drop_breaks(void)
{
    static const char *const BRK[4] = {"classic", "heat", "choke", "ecstasy"};
    int gone = 0;
    for (int b = 0; b < 4; b++) {
        int slot = -1;
        for (int i = 0; i < SMP_NUSER && slot < 0; i++)
            if (smp_get(smp_factory() + i) && s_eq(smp_name(smp_factory() + i), BRK[b]))
                slot = smp_factory() + i;
        if (slot < 0)
            continue;
        sr_drop_fact = 0;
        if (sr_header(sr_drop_entry, (void *)BRK[b]))
            break;
        gone++;
        for (int t = 0; t < NTRK; t++) {
            uint8_t *p = proj.trk[t].par;
            if (p[TP_ENGINE] != EG_SAMPLE)
                continue;
            if (p[TP_E1] == slot)
                p[TP_E1] = 0;
            else if (p[TP_E1] > slot)
                p[TP_E1]--;
        }
    }
    if (gone)
        mark_dirty();
    return gone;
}
static void sampler_open(void)
{
    static uint8_t init;
    if (!init) {
        init = 1;
        sr.rate_i = 3;                           /* (22 kHz the first time; then as left) */
    }
    sr.on = 1;
    sr.state = SR_READY;
    sr.n = 0;
    sr_cols_clear();
    {
        int br = sr_drop_breaks();
        if (sr_tidy() > 0 || br)                 /* (room left by samples erased before 2026-11-20: free again) */
            say(br ? "BREAKS REMOVED" : "BANK TIDIED", "room freed");
    }
    sr_room_snap();
}
static void sampler_close(void)
{
    if (sr.state == SR_REC)
        sr_stop();
    sr_flush_all();
    sr_prev_stop();
    sr.on = 0;
    sr.state = SR_IDLE;
    plat_usb_play_gain(4096u);                   /* (the computer's audio back) */
}
/* the sampler (2026-11-18: one card, the knobs' colours): KNOB 1 a slide switch, RECORD (left), STOP (its rest, the
 * middle), PLAY (right): a turn moves it one place (a pause between turns for the next), so from PLAY to RECORD goes
 * by STOP; to RECORD again after a take forgets it at once (its room free again, the time left counted anew). KNOB 2
 * the RATE (before a take), KNOB 3 the take's START, KNOB 4 its END (as the tape's loop ends); SEL DONE */
static void sr_done(void)
{
    if (sr.state == SR_REC)
        sr_stop();
    sr_flush_all();
    if (sr.state == SR_DONE && sr.te > sr.ts && (sr.te - sr.ts) * 100u >= SR_RATE) {
        sr_save();                               /* (closes it; full or a flash error: it stays, says why) */
        return;
    }
    sampler_close();
    say("NO SAMPLE KEPT", 0);
}
static uint32_t sr_bin_t;                        /* (the take erased: when; the knob to the bin and back, 2026-11-20) */
static int sr_bin_anim(void) { return sr_bin_t && plat_ms() - sr_bin_t < 450u; }
static int sr_pos(void)                          /* the switch: -1 RECORD, 0 STOP, 1 PLAY */
{
    return sr.state == SR_REC || sr.state == SR_ARM ? -1 : sr_prev_on() ? 1 : 0;
}
static void sr_forget(void)                      /* the take forgotten: its room free again */
{
    sr_prev_stop();
    sr.state = SR_READY;
    sr.n = sr.ts = sr.te = 0;
    sr_cols_clear();
    sr_room_snap();                              /* (the take erased: the room counted anew) */
}
static void sr_play(void)                        /* PLAY: the part kept, once */
{
    sr_prev_stop();
    eng_prev_lo = (int32_t)sr.ts;
    eng_prev_hi = (int32_t)sr.te;
    eng_prev_pos = (int32_t)sr.ts;
    eng_prev_smp = &sr.ps;
    eng_prev_go = 1;
}
static void sampler_sel(void) { sr_done(); }    /* SEL: DONE */
static void sampler_knob(int k, int32_t e)
{
    int d = e > 0 ? 1 : -1;
    if (sr.state == SR_FLUSH)                    /* (the take going into the flash: a moment) */
        return;
    k = (k + 1) & 3;                             /* (KNOB 1 the RATE, KNOB 2 the bank before a take and START after,
                                                  * KNOB 3 END, KNOB 4 the switch, 2026-12-18; inside: 0 the switch,
                                                  * 1 the RATE, 2 bank/START, 3 END) */
    if (k == 0) {                                /* the switch: one place a turn */
        int pos = sr_pos();
        if (sr_play_end && plat_ms() - sr_play_end < 500u)   /* (PLAY just ended: a turn meant to stop it does not
                                                  * erase the take, 2026-12-18) */
            return;
        if (!sr_once(0))
            return;
        if (pos == 0 && d < 0) {                 /* to RECORD; a take there: ERASE (2026-11-19: the take forgotten, the
                                                  * sampler as it opened; RECORD again from there) */
            if (sr.state == SR_DONE) {
                sr_forget();
                sr_bin_t = plat_ms();            /* (the knob to the bin, then back to the middle; no popup) */
                return;
            }
            sr_start();
        } else if (pos == 0 && d > 0) {          /* to PLAY */
            if (sr.state == SR_DONE)
                sr_play();
            else
                say_no("NOTHING TAKEN", "record first");
        } else if (pos < 0 && d > 0) {           /* back to STOP: the take kept (erasing: given up) */
            if (sr.state == SR_REC)
                sr_stop();
            else
                sr.state = SR_READY;
        } else if (pos > 0 && d < 0)
            sr_prev_stop();
        return;
    }
    if (k == 1) {                                /* RATE: before a take (a take's rate is its own) */
        if (sr.state == SR_READY)
            sr.rate_i = (uint8_t)clampi(sr.rate_i + d, 0, NSR_RATE - 1);
        return;
    }
    if (k == 2 && sr.state == SR_READY) {        /* KNOB 2 before a take: the flash bank, A or B (2026-12-18) */
        uint32_t a0, ae, b0, be;
        sr_banks(&a0, &ae, &b0, &be);
        (void)a0, (void)ae, (void)b0, (void)be;
        sr_bank = (uint8_t)(d > 0);
        sr_room_snap();
        return;
    }
    if (sr.state != SR_DONE)
        return;
    {
        uint32_t now = plat_ms();
        int32_t stp = (int32_t)(sr.n / SR_COLS);   /* (a detent: a column of the waveform, quick or slow; 2026-11-20:
                                                  * a slow one was a millisecond, not to be seen) */
        if (stp < 1)
            stp = 1;
        sr.t_trim = now;
        if (k == 2) {                            /* START: any sample (DONE encodes the kept part anew) */
            sr.ts = (uint32_t)clampi((int)sr.ts + (int)e * stp, 0, (int)sr.te - 64);
            eng_prev_lo = (int32_t)sr.ts;
        } else if (k == 3) {
            sr.te = (uint32_t)clampi((int)sr.te + (int)e * stp, (int)sr.ts + 64, (int)sr.n);
            eng_prev_hi = (int32_t)sr.te;
        }
    }
}
static int sampler_on(void) { return sr.on; }
static int sampler_busy(void) { return sb_open || sr.on; }   /* (ui.c uset_service: io_buf may hold an upload) */
static void sr_secs(uint32_t tenths, char *t) { s_cat(num_s(tenths % 10u, s_cat(num_s(tenths / 10u, t), ".")), " s"); }
static void sampler_knobs(knob_t *k)
{
    static const char *const POS_N[3] = {"record", "stop", "play"};
    static char st[12], en[12];
    memset(k, 0, 4 * sizeof k[0]);
    for (int i = 0; i < 4; i++)
        k[i].live = -1;
    kv(&k[3], "REC/PLAY", POS_N[sr_pos() + 1], sr_pos() + 1, 2);   /* (KNOB 4 the switch, KNOB 1 the RATE, 2026-12-18) */
    kv(&k[0], "RATE", SR_RATE_N[sr.rate_i % NSR_RATE], sr.rate_i % NSR_RATE, NSR_RATE - 1);
    st[0] = en[0] = 0;
    sr_secs((uint32_t)((uint64_t)sr.ts * 10u / SR_RATE), st);
    sr_secs((uint32_t)((uint64_t)sr.te * 10u / SR_RATE), en);
    kv(&k[1], "START", sr.state == SR_DONE ? st : "-", (int32_t)sr.ts, (int32_t)(sr.n ? sr.n : 1u));
    if (sr.state == SR_READY)                    /* (before a take: the flash bank; after: START, 2026-12-18) */
        kv(&k[1], "BANK", sr_bank ? "B" : "A", sr_bank, 1);
    kv(&k[2], "END", sr.state == SR_DONE ? en : "-", (int32_t)sr.te, (int32_t)(sr.n ? sr.n : 1u));
    k[0].off = sr.state != SR_READY;
    k[1].off = sr.state != SR_DONE && sr.state != SR_READY;
    k[2].off = sr.state != SR_DONE;
}
/* the slide switch (KNOB 1's colour), its knob at kx (-1 RECORD .. 1 PLAY, moving: animated), its three pictures
 * (the one under the knob in the paper's colour); recording, the dot red, blinking. Its look being tried (the host's
 * "samp N M": sr_sw_style 0 .. 5, sr_rate_style 0 .. 5) */
static int sr_sw_style, sr_rate_style;
static void sr_icon(int i, float x, float cy, float sc, uint16_t ic, int rec_on)
{
    if (i == 0 && (sr.state == SR_DONE || sr_bin_anim())) {   /* a take there: ERASE, a bin (2026-11-19) */
        const int32_t bw = (int32_t)(10.0f * sc + 0.5f), bh = (int32_t)(10.0f * sc + 0.5f), lw = (int32_t)(14.0f * sc + 0.5f);
        const int32_t bx = (int32_t)(x + 0.5f) - bw / 2, by = (int32_t)(cy - 3.0f * sc + 0.5f);
        cv_round(bx, by, bw, bh, 2, ic);                                  /* (its body) */
        cv_rect((int32_t)(x + 0.5f) - lw / 2, by - (int32_t)(3.0f * sc + 0.5f), lw, (int32_t)(2.0f * sc + 0.5f) < 2 ? 2 : (int32_t)(2.0f * sc + 0.5f), ic);   /* (its lid) */
        cv_rect((int32_t)(x + 0.5f) - (int32_t)(2.5f * sc), by - (int32_t)(5.0f * sc + 0.5f), (int32_t)(5.0f * sc + 0.5f), (int32_t)(2.0f * sc + 0.5f) < 1 ? 1 : (int32_t)(2.0f * sc + 0.5f), ic);   /* (its handle) */
    } else if (i == 0)                           /* RECORD: a dot */
        cv_dotf(x, cy, 5.5f * sc, rec_on ? K_REC : ic);
    else if (i == 1)                             /* STOP: a square */
        cv_round((int32_t)(x - 5.0f * sc + 0.5f), (int32_t)(cy - 5.0f * sc + 0.5f), (int32_t)(10.0f * sc), (int32_t)(10.0f * sc), 2, ic);
    else {                                       /* PLAY: a triangle */
        const float tri[6] = {x - 4.5f * sc, cy - 6.5f * sc, x + 6.5f * sc, cy, x - 4.5f * sc, cy + 6.5f * sc};
        cv_poly(tri, 3, ic);
    }
}
static void sr_swoop(float x0, float y0, float x1, float y1, uint16_t c)   /* FLASH BANK's arrow: out to the left,
                                                  * a smooth bend down onto the letter; solid, its head straight down
                                                  * (2026-12-18) */
{
    const float c1x = x0 + (x1 - x0) * 0.6f - (x1 > x0 - 8.0f ? 10.0f : 0.0f), c1y = y0, c2x = x1, c2y = y1 - (y1 - y0) * 0.5f;
    float px = x0, py = y0;
    for (int i = 1; i <= 40; i++) {
        float t = (float)i / 40.0f, u = 1.0f - t;
        float x = u * u * u * x0 + 3.0f * u * u * t * c1x + 3.0f * u * t * t * c2x + t * t * t * x1;
        float y = u * u * u * y0 + 3.0f * u * u * t * c1y + 3.0f * u * t * t * c2y + t * t * t * y1;
        if (i == 40)                             /* (the line into the head: no gap) */
            y -= 3.0f;
        cv_linef(px, py, x, y, c, 2.2f);
        cv_dotf(x, y, 1.1f, c);                  /* (round joints: no kinks) */
        px = x, py = y;
    }
    tool_solid_head(x1, y1, 0.0f, 1.0f, c);      /* (straight down) */
}
static void sr_switch(float cx, float cy, float kx, int rec_on)
{
    const uint16_t C = KNOB_C[3], CL = c565_mix(K_BG, KNOB_C[3], 70);   /* (KNOB 4's, 2026-12-18) */
    const int st = sr_sw_style;
    const float sp = 34.0f, w = 108.0f, x0 = cx - w * 0.5f, px = cx + kx * sp;   /* (the knob's place) */
    const int near = (int)(kx < -0.5f ? 0 : kx > 0.5f ? 2 : 1);
    if (st == 0) {                               /* a pill: the slot, a rounded knob in it */
        cv_round((int32_t)x0, (int32_t)(cy - 15.0f), (int32_t)w, 30, 15, C);
        cv_round((int32_t)x0 + 2, (int32_t)(cy - 13.0f), (int32_t)w - 4, 26, 13, K_BG);
        cv_round((int32_t)(px - 16.0f), (int32_t)(cy - 11.0f), 32, 22, 11, C);
        for (int i = 0; i < 3; i++)
            sr_icon(i, cx + (float)(i - 1) * sp, cy, 1.0f, i == near ? K_BG : C, rec_on);
    } else if (st == 1) {                        /* a metal slot: the pictures over it, a grip tab in it */
        cv_round((int32_t)(cx - 46.0f), (int32_t)(cy + 2.0f), 92, 8, 4, RGB(70, 54, 40));
        cv_round((int32_t)(cx - 45.0f), (int32_t)(cy + 3.0f), 90, 6, 3, RGB(40, 30, 22));
        for (int i = 0; i < 3; i++)
            sr_icon(i, cx + (float)(i - 1) * sp, cy - 12.0f, 0.85f, i == near ? C : CL, rec_on);
        cv_round((int32_t)(px - 9.0f), (int32_t)(cy - 2.0f), 18, 16, 3, C);
        for (int g = -1; g <= 1; g++)
            cv_rect((int32_t)(px + (float)g * 4.0f), (int32_t)cy + 1, 1, 10, K_BG);
    } else if (st == 2) {                        /* a fader's rail: a ring knob, the pictures under the stops */
        cv_linef(cx - sp, cy - 4.0f, cx + sp, cy - 4.0f, CL, 3.0f);
        for (int i = 0; i < 3; i++) {
            cv_linef(cx + (float)(i - 1) * sp, cy - 9.0f, cx + (float)(i - 1) * sp, cy + 1.0f, CL, 1.5f);
            sr_icon(i, cx + (float)(i - 1) * sp, cy + 13.0f, 0.75f, i == near ? C : CL, rec_on);
        }
        cv_dotf(px, cy - 4.0f, 8.5f, C);
        cv_dotf(px, cy - 4.0f, 4.0f, K_BG);
    } else if (st == 3) {                        /* a segmented bar: three cells, a highlight gliding */
        cv_round((int32_t)x0, (int32_t)(cy - 13.0f), (int32_t)w, 26, 6, C);
        cv_round((int32_t)x0 + 2, (int32_t)(cy - 11.0f), (int32_t)w - 4, 22, 5, K_BG);
        for (int i = 1; i < 3; i++)
            cv_rect((int32_t)(x0 + (float)i * w / 3.0f), (int32_t)(cy - 9.0f), 1, 18, CL);
        cv_round((int32_t)(px - w / 6.0f + 2.0f), (int32_t)(cy - 9.0f), (int32_t)(w / 3.0f - 4.0f), 18, 4, C);
        for (int i = 0; i < 3; i++)
            sr_icon(i, cx + (float)(i - 1) * sp, cy, 0.9f, i == near ? K_BG : C, rec_on);
    } else if (st == 4) {                        /* a comic slider: a chunky knob, speed lines while it moves */
        float mv = kx - (float)(near - 1);
        cv_round((int32_t)x0, (int32_t)(cy - 7.0f), (int32_t)w, 14, 7, CL);
        for (int i = 0; i < 3; i++)
            sr_icon(i, cx + (float)(i - 1) * sp, cy, 0.6f, C, rec_on);   /* (in the track; the knob over one) */
        if (mv > 0.05f || mv < -0.05f)
            for (int k = 0; k < 3; k++) {
                float sx = px - (mv > 0.0f ? 1.0f : -1.0f) * (20.0f + (float)k * 2.0f), yy = cy - 6.0f + (float)k * 6.0f;
                cv_linef(sx, yy, sx - (mv > 0.0f ? 10.0f : -10.0f), yy, C, 1.4f);
            }
        cv_round((int32_t)(px - 14.0f), (int32_t)(cy - 13.0f), 28, 26, 8, C);
        cv_round((int32_t)(px - 10.0f), (int32_t)(cy - 10.0f), 20, 4, 2, c565_mix(C, RGB(255, 255, 255), 90));
        sr_icon(near, px, cy + 2.0f, 0.75f, K_BG, rec_on);
    } else {                                     /* a brass knob on a wooden slot */
        cv_round((int32_t)x0, (int32_t)(cy - 9.0f), (int32_t)w, 18, 9, RGB(110, 80, 52));
        cv_round((int32_t)x0 + 2, (int32_t)(cy - 7.0f), (int32_t)w - 4, 14, 7, RGB(60, 42, 28));
        for (int i = 0; i < 3; i++)
            sr_icon(i, cx + (float)(i - 1) * sp, cy, 0.6f, RGB(214, 196, 160), rec_on);   /* (in the slot) */
        cv_dotf(px, cy, 11.0f, RGB(150, 116, 52));
        cv_dotf(px - 1.0f, cy - 1.0f, 9.5f, RGB(204, 166, 84));
        cv_dotf(px - 3.0f, cy - 3.0f, 3.5f, RGB(236, 210, 140));
        sr_icon(near, px, cy, 0.55f, C, rec_on);
    }
}
/* the rate (KNOB 2's colour), its look: 0 a wave sampled (stems), 1 its steps (sample and hold), 2 its samples as
 * dots, 3 a comb of ticks under a wave, 4 bars, 5 blocks (a pixel wave); finer the higher the rate; fixed: faint */
static void sr_rate_pic(float x0, float cy, int ri, uint16_t c)
{
    static const uint8_t NST[NSR_RATE] = {3, 4, 6, 8, 10};
    const float w = 56.0f, a = 13.0f;           /* (larger, 2026-12-18) */
    const int n = NST[ri % NSR_RATE], st = sr_rate_style;
    const uint16_t cl = c565_mix(K_BG, c, 120);
    float px = x0, py = cy;
    if (st == 0 || st == 3 || st == 2)
        for (int i = 1; i <= (int)w; i++) {      /* (the wave, thin) */
            float x = x0 + (float)i, y = cy - a * fm_sin_turns((float)i / w);
            cv_linef(px, py, x, y, st == 2 ? cl : c565_mix(K_BG, c, 150), 1.2f);
            px = x, py = y;
        }
    if (st == 0) {
        cv_linef(x0, cy, x0 + w, cy, c565_mix(K_BG, c, 90), 1.0f);
        for (int i = 0; i < n; i++) {
            float f = ((float)i + 0.5f) / (float)n, x = x0 + f * w, y = cy - a * fm_sin_turns(f);
            cv_linef(x, cy, x, y, c, 1.3f);
            cv_dotf(x, y, 1.8f, c);
        }
    } else if (st == 1) {                        /* steps */
        float lx = x0, ly = cy - a * fm_sin_turns(0.5f / (float)n);
        for (int i = 0; i < n; i++) {
            float f = ((float)i + 0.5f) / (float)n, y = cy - a * fm_sin_turns(f), x1 = x0 + (float)(i + 1) * w / (float)n;
            cv_linef(lx, ly, lx, y, c, 1.6f);
            cv_linef(lx, y, x1, y, c, 1.6f);
            lx = x1, ly = y;
        }
    } else if (st == 2) {                        /* dots */
        for (int i = 0; i < n + 2; i++) {
            float f = ((float)i + 0.5f) / (float)(n + 2), x = x0 + f * w, y = cy - a * fm_sin_turns(f);
            cv_dotf(x, y, 2.4f, c);
        }
    } else if (st == 3) {                        /* a comb */
        for (int i = 0; i <= n; i++) {
            float x = x0 + (float)i * w / (float)n;
            cv_linef(x, cy + a + 3.0f, x, cy + a + (i % 2 ? 6.0f : 8.0f), c, 1.4f);
        }
        cv_linef(x0, cy + a + 3.0f, x0 + w, cy + a + 3.0f, c, 1.4f);
    } else if (st == 4) {                        /* bars */
        for (int i = 0; i < n; i++) {
            float f = ((float)i + 0.5f) / (float)n, y = cy - a * fm_sin_turns(f), bw = w / (float)n - 1.5f;
            float xb = x0 + (float)i * w / (float)n, top = y < cy ? y : cy, hgt = y < cy ? cy - y : y - cy;
            cv_round((int32_t)xb, (int32_t)top, (int32_t)(bw + 0.5f) < 1 ? 1 : (int32_t)(bw + 0.5f), (int32_t)hgt + 1, 1, c);
        }
        cv_linef(x0, cy, x0 + w, cy, cl, 1.0f);
    } else {                                     /* blocks */
        int bs = 14 - 2 * (ri % NSR_RATE);
        for (int x = 0; x < (int)w; x += bs) {
            float f = ((float)x + (float)bs * 0.5f) / w, y = cy - a * fm_sin_turns(f);
            int yb = (int)((y - cy) / (float)bs + (y < cy ? -0.5f : 0.5f));
            cv_round((int32_t)(x0 + (float)x), (int32_t)(cy + (float)(yb * bs) - (float)bs * 0.5f), bs - 1, bs - 1, 1, c);
        }
    }
}
/* the clip warning (2026-11-19): taking, a clip in the last half second; playing, one where it plays */
static int sr_clip_on(int32_t ph)
{
    if (sr.state == SR_REC)
        return sr.clip_ms && plat_ms() - sr.clip_ms < 500u;
    if (sr.state == SR_DONE && ph >= 0 && ph < SR_COLS)
        for (int32_t c = ph - 1; c <= ph + 1; c++)
            if (c >= 0 && c < SR_COLS && sr.clipcol[c >> 3] >> (c & 7) & 1u)
                return 1;
    return 0;
}
static void sr_clip_draw(float x, float y)       /* a red warning triangle, "clip" beside it (blinking) */
{
    const uint16_t red = RGB(214, 40, 32);
    const float t[6] = {x + 11.0f, y, x, y + 19.0f, x + 22.0f, y + 19.0f};
    if (plat_ms() / 250u & 1u)
        return;
    cv_poly(t, 3, red);
    cv_rect((int32_t)x + 10, (int32_t)y + 6, 2, 7, RGB(255, 255, 255));
    cv_rect((int32_t)x + 10, (int32_t)y + 15, 2, 2, RGB(255, 255, 255));
    cv_text((int32_t)x + 26, (int32_t)y, &FONT_20, "clip", red);
}
/* the sampler's card: top left the rate, top right the take's length over the time left (a fraction), the waveform
 * (the part kept tinted, its start and end marked as the tape's loop ends), the switch, SEL DONE */
static void draw_sampler(void)
{
    const int pos = sr_pos(), down = (int)(ui.btn >> B_SEL & 1u), rec_on = 0;   /* (recording: nothing blinks, 2026-11-18) */
    const int hint = sr.state != SR_REC && sr.state != SR_FLUSH && !(sr.state == SR_DONE && sr.n) && !sr_live();
    const int blink = hint && (plat_ms() / 400u & 1u);   /* (the hint blinks till audio comes in, again 2026-12-18) */
    static float kx;                             /* (the switch's knob, sliding to its place) */
    const int tgt = sr_bin_anim() && plat_ms() - sr_bin_t < 220u ? -1 : pos;   /* (erased: to the bin a moment) */
    kx += ((float)tgt - kx) * 0.35f;
    if (kx - (float)tgt < 0.02f && kx - (float)tgt > -0.02f)
        kx = (float)tgt;
    int done = sr.state == SR_DONE && sr.n;
    int32_t ph = -1;
    uint32_t cs = done ? (uint32_t)((uint64_t)sr.ts * SR_COLS / sr.n) : 0u, ce = done ? (uint32_t)((uint64_t)sr.te * SR_COLS / sr.n) : 0u;
    uint32_t h = hash_u(hash_u(2166136261u, 0x5A3Du), (uint32_t)sr.state | (uint32_t)sr_live() << 4 |
                                                          (uint32_t)sr.rate_i << 5 | (uint32_t)(pos + 1) << 8 | (uint32_t)down << 10 |
                                                          (uint32_t)rec_on << 11 | (uint32_t)blink << 31 |
                                                          (sr.state == SR_REC || sr.state == SR_FLUSH ? plat_ms() / 100u : sr.n / 2205u) << 12);
    h = hash_u(h, sr.fl ^ sr.erased);
    h = hash_u(h, (uint32_t)sr_clip_on(ph) << 1 | (plat_ms() / 250u & 1u));   /* (recording:
                                                      * drawn once as it starts, then not till it stops: every frame
                                                      * drawn held the main loop, the USB ring overran, the take
                                                      * stuttered with it, 2026-11-18) */
    if (done && sr_prev_on())
        ph = (int32_t)((uint64_t)(uint32_t)eng_prev_pos * SR_COLS / sr.n);
    h = hash_u(hash_u(hash_u(h, sr.ts ^ sr.te << 12), (uint32_t)ph), (uint32_t)MAIN_H | sr_room_shown10() << 8 | (uint32_t)sr_bank << 30);
    h = hash_u(h, sr_room_all + sr_bank);
    h = hash_u(h, (uint32_t)sr_bin_anim());
    h = hash_u(h, (uint32_t)(int32_t)(kx * 64.0f) + 1000u + (uint32_t)(sr_sw_style << 12 | sr_rate_style << 16));
    if (!big_begin(h))
        return;
    for (int pass = 0; pass < 2; pass++) {
        const int32_t x0 = 20, cy = 118, hh = 22;
        char t[24];
        big_pass_begin(pass);
        if (sr.state == SR_FLUSH) {              /* (the take going into the flash: how far; the diagnosis gone,
                                                  * 2026-11-20) */
            char d[24];
            s_cat(num_s(sr.ab + sr.cb ? sr.fl * 100u / (sr.ab + sr.cb) : 0u, s_cat(d, "saving ")), "%");
            text_c(120, cy - hh - 18, &FONT_18, d, K_DIM);   /* (twice as large, 2026-11-20; over the waveform since
                                                  * the switch went down left, 2026-12-18) */
        }
        {                                        /* (2026-12-18: the take's length over the picked bank's time left, its
                                                  * letter beside; the rate and an arrow left of it; top right the
                                                  * banks together, not while a take runs) */
            const int rate = sr.state != SR_DONE && sr.state != SR_FLUSH && sr.state != SR_REC;   /* (not while a
                                                  * take runs, nor the bank's letters: the user 2026-12-18) */
            const felucca_font_t *F = &FONT_31, *RF = &FONT_21, *BF = &FONT_23;
            const uint16_t rc = sr.state == SR_READY ? KNOB_C[0] : c565_mix(K_BG, K_DIM, 120);   /* (KNOB 1's; while
                                                  * it cannot change: grey) */
            const uint16_t bc = sr.state == SR_READY ? KNOB_C[1] : K_DIM;   /* (the bank: KNOB 2's while it can) */
            const char *rn = SR_RATE_N[sr.rate_i % NSR_RATE];
            char dn[16];
            t[0] = dn[0] = 0;
            sr_secs(sr.state == SR_DONE ? (sr.te > sr.ts ? sr.te - sr.ts : 0u) * 10u / SR_RATE   /* (the part kept:
                                                  * as it is trimmed, 2026-11-20) */
                    : sr.state == SR_REC || sr.state == SR_FLUSH ? sr.n * 10u / SR_RATE : 0u, t);
            sr_secs(sr_room_shown10(), dn);   /* (the room as the sampler opened: not counted down live) */
            const felucca_font_t *NF = F;        /* (the times: smaller when B would come under FLASH BANK, 2026-12-18) */
            {
                const int32_t w0 = (text_w(F, t) > text_w(F, dn) ? text_w(F, t) : text_w(F, dn)) + 10;
                if (82 + w0 + 6 + text_w(BF, "A") + 8 + text_w(F, "B") > 234 - text_w(&FONT_12B, "FLASH") + 2)
                    NF = &FONT_23;
            }
            const int32_t fw = (text_w(NF, t) > text_w(NF, dn) ? text_w(NF, t) : text_w(NF, dn)) + 10,
                          rx0 = 4, rw = text_w(RF, rn), fx0 = rx0 + 60 + 22, fx = fx0 + fw / 2,
                          ly = 4 + F->h + 3, ry = ly + 4;
            const float dm = (float)ry + 14.0f;  /* (the denominator's capitals' middle: cap_y's c2 / 2) */
            text_c(fx, NF == F ? 4 : cap_y(4, F->h, NF), NF, t, K_TEXT);
            cv_linef((float)fx0, (float)ly + 0.5f, (float)(fx0 + fw), (float)ly + 0.5f, K_TEXT, 1.5f);
            text_c(fx, NF == F ? ry : cap_y(ry, F->h, NF), NF, dn, bc);   /* (the bank's time: KNOB 2's while the bank can change,
                                                  * before a take; grey while and after, 2026-12-18) */
            {                                    /* A and B side by side (no brackets), KNOB 2's; over them, top right,
                                                  * FLASH / BANK justified, a swinging dashed arrow from it to the
                                                  * picked one (as FX Sends'), 2026-12-18 */
                const felucca_font_t *FA = sr_bank ? BF : F, *FB = sr_bank ? F : BF;   /* (the picked one larger) */
                const int32_t ax = fx0 + fw + 6, aw = text_w(FA, "A"), bx = ax + aw + 8, bw = text_w(FB, "B");
                if (sr.state != SR_REC) {
                    cv_text(ax, cap_y(ry, 30, FA) - 1, FA, "A", bc);
                    cv_text(bx, cap_y(ry, 30, FB) - 1, FB, "B", bc);
                }
                if (sr.state != SR_REC && sr.state != SR_FLUSH) {
                    const felucca_font_t *LF = &FONT_12B;
                    static const char W1[] = "FLASH", W2[] = "BANK";
                    const int32_t w1 = text_w(LF, W1), x1 = 234 - w1;
                    int32_t lw = 0, gap;
                    char ch[2] = {0, 0};
                    cv_text(x1, 4, LF, W1, bc);
                    for (int i = 0; i < 4; i++)
                        ch[0] = W2[i], lw += text_w(LF, ch);
                    gap = (w1 - lw) / 3;
                    for (int i = 0, x = x1; i < 4; i++) {   /* (justified: as wide as FLASH) */
                        ch[0] = W2[i];
                        cv_text(i == 3 ? 234 - text_w(LF, ch) : x, 18, LF, ch, bc);
                        x += text_w(LF, ch) + gap;
                    }
                    {
                        const float tx = (float)(sr_bank ? bx + bw / 2 : ax + aw / 2), ty = (float)ry - 7.0f,
                                    sx = (float)x1 - 4.0f, sy = 24.0f;   /* (B never under the words: the
                                                  * times smaller then, NF; the arrow ran over BANK, 2026-12-18) */   /* (from left of the words, down onto
                                                  * the letter's top) */
                        sr_swoop(sx, sy, tx, ty, bc);
                    }
                }
            }
            if (rate) {                          /* the rate under its picture, an arrow from it to the time left */
                const float tip = (float)fx0 - 3.0f, tail = (float)(rx0 + rw) + 4.0f;
                sr_rate_pic((float)rx0 + (float)rw * 0.5f - 28.0f, (float)ry - 18.0f, sr.rate_i, rc);
                cv_text(rx0, cap_y((int32_t)dm - 15, 30, RF), RF, rn, rc);
                if (tip - tail > 12.0f) {
                    cv_linef(tail, dm, tip - 8.0f, dm, K_DIM, 2.4f);
                    {
                        const float hd[6] = {tip, dm, tip - 10.0f, dm - 6.0f, tip - 10.0f, dm + 6.0f};
                        cv_poly(hd, 3, K_DIM);
                    }
                }
            }
        }
        if (done && ce > cs)                     /* the part kept: tinted */
            cv_rect(x0 + (int32_t)cs, cy - hh, (int32_t)(ce - cs), 2 * hh + 1, c565_mix(K_BG, RGB(120, 114, 106), 46));   /* (grey,
                                                      * 2026-11-18) */
        if (done || sr.state == SR_REC || plat_usb_in_live())
            cv_rect(x0, cy, SR_COLS, 1, K_LINE); /* (the axis: not through the hint's two lines) */
        int32_t pk = 127;                        /* (stopped: the loudest the full height, 2026-12-18, the user:
                                                  * a quiet take's waveform was flat) */
        if (sr.state == SR_DONE) {
            pk = 1;
            for (uint32_t c = 0; c < SR_COLS; c++) {
                if (sr.chi[c] > pk) pk = sr.chi[c];
                if (-sr.clo[c] > pk) pk = -sr.clo[c];
            }
        }
        for (uint32_t c = 0; c < SR_COLS; c++) { /* each column from its lowest to its highest */
            int32_t yl = cy - sr.chi[c] * hh / pk, yh = cy - sr.clo[c] * hh / pk;
            uint16_t col = done && (c < cs || c >= ce) ? K_FAINT : K_TEXT;
            if (sr.chi[c] || sr.clo[c])
                cv_rect(x0 + (int32_t)c, yl, 1, yh - yl + 1, col);
        }
        if (!done && sr.state != SR_REC && sr.state != SR_FLUSH && !sr_live())   /* (nothing yet, or unplugged: why) */
        {
            {                               /* (the user's words, as large as they fit, in two lines or three,
                                                  * in the middle between the times and the switch, 2026-12-18) */
                static const char *const L2[2] = {"Connect phone/PC via USB-C", "and set its Audio Out to FM-1."};
                static const char *const L3[3] = {"Connect phone/PC", "via USB-C and set", "its Audio Out to FM-1."};
                const felucca_font_t *const FS[8] = {&FONT_31, &FONT_23, &FONT_21, &FONT_20, &FONT_19, &FONT_18,
                                                            &FONT_15, &FONT_12};
                const int32_t top = 4 + 2 * (31 + 3) + 6, bot = (int32_t)MAIN_H - 22 - 16, gap = 1;
                const char *const *L = L2;
                const felucca_font_t *f = &FONT_12;
                int n = 2;
                for (int i = 0; i < 8; i++) {
                    int ok2 = 2 * FS[i]->h + gap <= bot - top, ok3 = 3 * FS[i]->h + 2 * gap <= bot - top;
                    for (int j = 0; j < 2; j++)
                        ok2 = ok2 && text_w(FS[i], L2[j]) <= 228;
                    for (int j = 0; j < 3; j++)
                        ok3 = ok3 && text_w(FS[i], L3[j]) <= 228;
                    if (ok2 || ok3) {
                        f = FS[i], n = ok2 ? 2 : 3, L = ok2 ? L2 : L3;
                        break;
                    }
                }
                if (!blink) {
                    const int32_t bh = n * f->h + (n - 1) * gap, y0 = top + (bot - top - bh) / 2;
                    for (int j = 0; j < n; j++)
                        text_c(120, y0 + j * (f->h + gap), f, L[j], K_DIM);
                }
            }
        }
        if (ph >= 0 && ph < SR_COLS)             /* where PLAY is (3 px, dark, clear of the waveform, 2026-12-18) */
            cv_round(x0 + ph - 1, cy - hh - 3, 3, 2 * hh + 7, 1, K_TEXT);
        if (done)                                /* START, END: as the tape's loop ends, a line and a ring on it */
            for (int e = 0; e < 2; e++) {
                float x = (float)(x0 + (int32_t)(e ? ce : cs)) + 0.5f;
                uint16_t mc = KNOB_C[1 + e];   /* (START KNOB 2, END KNOB 3, 2026-12-18) */
                cv_linef(x, (float)(cy - hh - 2), x, (float)(cy + hh + 2), mc, 2.0f);
                cv_dotf(x, (float)(cy - hh - 7), 5.5f, mc);
                cv_dotf(x, (float)(cy - hh - 7), 2.6f, K_BG);
            }
        sr_switch(62.0f, (float)MAIN_H - 22.0f, kx, rec_on);   /* (down left, by SEL, 2026-12-18) */
        if (sr_clip_on(ph))
            sr_clip_draw(79.0f, (float)(cy - hh - 24));   /* (over the waveform: the time left took its place, 2026-12-18) */
        if (sr.state == SR_DONE || sr.state == SR_REC)   /* (only with a take to keep, 2026-12-18) */
            sel_key(128, (float)MAIN_H - 22.0f, down, "SAVE");   /* (SAVE, the user 2026-12-18) */   /* (the corner, down right) */
        big_pass_end();
    }
}
