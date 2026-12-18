#!/usr/bin/env python3
"""The Teyp Suite's before/after regression set (2026-11-20): 200 host scenarios, each a seeded mix of themed blocks
(pages, knobs, notes, the tape, recording, the sampler, the mixer, the master, the metronome, chords, tuning, tools,
saving), with checkpoints that print the state (expect ... >-99999 prints the value) and screenshots. Run them before
and after a change with run.sh and compare the two runs with cmp.py: the same logs and the same pictures mean the
change kept everything as it was.

These are not the 20 checks of tests/scenarios: they assert nothing, they record.

  python tests/regress/gen.py            writes tests/regress/r001.xy .. r200.xy
"""
import os
import random

HERE = os.path.dirname(os.path.abspath(__file__))
# the encoders as the UI takes them since 2026-11-20 (ui.c ui_enc): ALGO turns the pages, PRESET picks the track,
# SELECT the presets
PAGE, TRACK, PICK = "ALGO", "PRESET", "SELECT"
NOTES = ["C3", "D3", "E3", "G3", "A3", "C4", "D4", "E4", "F4", "G4", "A4", "C5"]
PRESETS = ["dusty_pad", "round_sub", "house_stab", "tine_piano", "soft_lead", "harp", "kanun", "ud", "ney", "piano",
           "glass_bell", "saw_bass", "fm_strings", "sync_lead", "marimba", "gospel", "chip_lead", "reese"]


def checkpoint(r, k):
    """the state now: values printed, a picture"""
    out = []
    for w in ("trk", "tape_n", "tape_head", "octave", "sampler"):
        out.append("expect %s >-99999" % w)
    t = r.randint(1, 6)
    for p in r.sample(["level", "pan", "e1", "e2", "e3", "e4", "cut", "res", "a", "d", "s", "r", "vmode", "oct"], 3):
        out.append("expect par%d.%s >-99999" % (t, p))
    out.append("expect page Zz")                     # (fails on purpose: prints the page)
    out.append("wait 40")
    out.append("shot c%d.png" % k)
    return out


def peak(r, ms):
    return ["peakreset", "wait %d" % ms, "expect peak_db_min -999"]


def b_pages(r):
    btn = r.choice(["EDIT", "ENV", "FX", "LFO", "ARP", "GLO", "HOME"])
    out = ["tap %s" % btn, "wait 60"]
    for _ in range(r.randint(1, 4)):
        out += ["turn %s %d" % (PAGE, r.choice([-2, -1, 1, 1, 2, 3])), "wait 40"]
    return out


def b_track(r):
    return ["turn %s %d" % (TRACK, r.choice([-3, -2, -1, 1, 2, 3])), "wait 40"]


def b_knobs(r):
    out = []
    for _ in range(r.randint(1, 4)):
        out += ["turn K%d %d" % (r.randint(1, 4), r.choice([-6, -3, -1, 1, 2, 5, 9])), "wait 30"]
    return out


def b_preset(r):
    return ["preset %d %s" % (r.randint(2, 6), r.choice(PRESETS)), "wait 30"]


def b_pick(r):
    return ["tap EDIT", "wait 40", "turn %s %d" % (PICK, r.choice([-1, 1, 2])), "wait 80"]


def b_play(r):
    t = r.randint(1, 6)
    n = r.choice(NOTES)
    return ["play %d %s on %d" % (t, n, r.randint(60, 127))] + peak(r, r.choice([120, 250])) + \
           ["play %d %s off" % (t, n), "wait 200"]


def b_keys(r):
    out = []
    for _ in range(r.randint(2, 5)):
        k = r.randint(0, 10)
        out += ["key w%d down" % k, "wait %d" % r.choice([60, 120, 200]), "key w%d up" % k, "wait 40"]
    return out


def b_tape(r):
    t = r.randint(2, 6)
    out = []
    for _ in range(r.randint(2, 6)):
        out.append("tapenote %d %d %d %s %d %d" % (t, r.randint(1, 4), r.randint(1, 16), r.choice(NOTES),
                                                  r.randint(50, 127), r.choice([1, 2, 4, 8])))
    out.append("tapehits 1 %d %s" % (r.randint(1, 5), "".join(r.choice("x...o..") for _ in range(16))))
    return out


def b_playtape(r):
    return ["tap PLAY", "wait %d" % r.choice([800, 1500, 2600])] + peak(r, 300) + ["tap PLAY", "wait 200"]


def b_loop(r):
    a = r.randint(1, 3)
    return ["tapeloop %d %d" % (a, a + r.randint(0, 2)), "tap PLAY", "wait %d" % r.choice([2500, 4200]), "tap PLAY",
            "wait 200"]


def b_record(r):
    out = ["press REC", "tap PLAY", "release REC", "wait 2100"]
    for _ in range(r.randint(2, 5)):
        k = r.randint(0, 10)
        out += ["key w%d down" % k, "wait 150", "key w%d up" % k, "wait %d" % r.choice([60, 200, 400])]
    out += ["wait 500", "tap PLAY", "wait 300"]
    return out


def b_mix(r):
    out = ["tap GLO", "turn %s -20" % PAGE, "turn %s 3" % PAGE, "wait 60"]
    out += ["turn K1 %d" % r.choice([-20, -8, 5]), "turn K2 %d" % r.choice([-10, 4]), "wait 40"]
    if r.random() < 0.5:
        out += ["tapkey b%d 100" % r.randint(0, 5), "wait 60"]
    return out


def b_automation(r):
    out = ["tap GLO", "turn %s -20" % PAGE, "turn %s 3" % PAGE, "wait 60", "press REC", "tap PLAY", "release REC",
           "wait 2050"]
    for _ in range(r.randint(2, 4)):
        out += ["turn K1 %d" % r.choice([-9, -4, 3, 7]), "wait 250"]
    out += ["wait 600", "tap PLAY", "wait 300", "expect tape_t2 >-99999", "expect tape_t1 >-99999"]
    return out


def b_master(r):
    out = ["tap GLO", "turn %s -20" % PAGE, "turn %s 5" % PAGE, "wait 60"]
    for k in range(1, 5):
        out += ["turn K%d %d" % (k, r.choice([-30, -5, 1, 2, 12, 40])), "wait 30"]
    return out


def b_eq(r):
    return ["tap GLO", "turn %s -20" % PAGE, "turn %s 4" % PAGE, "wait 60",
            "turn K1 %d" % r.choice([-10, 10]), "turn K3 %d" % r.choice([-10, 10]), "wait 40"]


def b_metro(r):
    out = ["tap GLO", "turn %s -20" % PAGE, "wait 60"]
    for _ in range(r.randint(1, 6)):
        out += ["turn K4 %d" % r.choice([-1, 1]), "wait 120"]
    out += ["turn K3 %d" % r.choice([-2, 1, 3]), "wait 60"]
    return out


def b_tuning(r):
    return ["tap GLO", "turn %s -20" % PAGE, "turn %s 1" % PAGE, "wait 60",
            "turn K%d %d" % (r.randint(1, 4), r.choice([-5, 5, 12])), "wait 60"]


def b_bend(r):
    return ["tap GLO", "turn %s -20" % PAGE, "turn %s 2" % PAGE, "wait 60",
            "turn K1 %d" % r.choice([-40, -5, 10, 60]), "turn K2 %d" % r.choice([-3, 2, 6]), "wait 60"]


def b_gfx(r):
    return ["tap GLO", "turn %s 20" % PAGE, "turn %s -%d" % (PAGE, r.randint(1, 3)), "wait 60",
            "turn K1 %d" % r.choice([1, 2]), "turn K2 %d" % r.choice([10, 30]), "wait 60"]


def b_chords(r):
    out = ["tap ARP", "turn %s 1" % PAGE, "wait 60", "turn K1 1", "turn K2 %d" % r.choice([0, 2, 5]),
           "turn K3 %d" % r.choice([1, 3]), "turn K4 %d" % r.choice([1, 3, 6]), "wait 60"]
    out += ["key w2 down", "wait 200"] + peak(r, 120) + ["key w2 up", "wait 100"]
    return out


def b_octave(r):
    s = r.choice(["OCT+", "OCT-"])
    return ["tap %s" % s, "wait 60", "tap %s" % s, "wait 300", "expect octave >-99999"]


def b_env(r):
    return ["tap ENV", "wait 60"] + ["turn K%d %d" % (k, r.choice([-20, -5, 6, 25])) for k in range(1, 5)] + ["wait 40"]


def b_filter(r):
    return ["tap ENV", "turn %s 1" % PAGE, "wait 60", "turn K1 %d" % r.choice([-10, 15]),
            "turn K2 %d" % r.choice([-10, 15]), "wait 40"]


def b_lfo(r):
    return ["tap LFO", "wait 60", "turn K1 %d" % r.choice([1, 2]), "turn K2 %d" % r.choice([5, 20]),
            "turn K3 %d" % r.choice([5, 30]), "wait 60"]


def b_fx(r):
    return ["tap FX", "turn %s %d" % (PAGE, r.randint(0, 3)), "wait 60",
            "turn K%d %d" % (r.randint(1, 4), r.choice([-15, 8, 20])), "wait 60"]


def b_arp(r):
    return ["tap ARP", "wait 60", "turn K1 1", "turn K2 %d" % r.choice([1, 3]), "wait 40", "key w4 down",
            "wait 500", "key w4 up", "wait 100"]


def b_adjust(r):
    return ["tap EDIT", "turn %s 1" % PAGE, "wait 60", "turn K%d %d" % (r.randint(1, 4), r.choice([-5, 3, 9])),
            "wait 60"]


def b_polyphony(r):
    return ["tap EDIT", "turn %s 2" % PAGE, "wait 60", "turn K1 %d" % r.choice([-1, 1]),
            "turn K2 %d" % r.choice([5, 30]), "wait 60"]


def b_pitch(r):
    return ["tap EDIT", "turn %s 3" % PAGE, "wait 60", "turn K1 %d" % r.choice([-1, 1]), "wait 60"]


def b_sample(r):
    t = r.randint(2, 6)
    return ["preset %d piano" % t, "param %d e4 %d" % (t, r.choice([0, 1, 4])), "play %d %s on" % (t, r.choice(NOTES))] \
        + peak(r, 300) + ["play %d C4 off" % t, "wait 100"]


def b_sampler(r):
    out = ["listen", "turn %s -20" % TRACK, "turn %s 2" % TRACK, "knob 3 engine sample", "tap EDIT",
           "turn %s -20" % PAGE, "turn K3 1", "wait 700", "expect sampler_room >-99999", "usbin 1", "wait 100",
           "turn K2 -1", "wait %d" % r.choice([1200, 1800]), "expect sampler_n >-99999", "turn K2 1", "wait 300",
           "shot sampler.png"]
    if r.random() < 0.6:
        out += ["tap SEL", "wait 400", "expect smp_bytes >-99999", "expect smp_count >-99999"]
    else:
        out += ["turn K1 -1", "wait 300", "expect sampler >-99999"]
    out += ["usbin 0", "wait 100"]
    return out


def b_tools(r):
    out = ["tap HOME", "wait 60", "tap SEQ", "wait 100"]
    for _ in range(r.randint(1, 3)):
        out += ["key w%d down" % r.randint(0, 4), "wait 80", "key w0 up", "wait 80"]
    out += ["tap SEQ", "wait 100", "expect tape_n >-99999"]
    return out


def b_head(r):
    return ["tap HOME", "wait 60", "turn %s %d" % (PAGE, r.choice([-3, 1, 2, 4])), "wait 80",
            "expect tape_head >-99999"]


def b_save(r):
    return ["tap SAVE", "wait 100", "turn K2 %d" % r.choice([0, 1]), "wait 60", "shot save.png", "tap HOME",
            "wait 60"]


def b_steps(r):
    return ["tap SEQ", "wait 100", "turn %s 1" % PAGE, "wait 60", "tap SEQ", "wait 60"]


BLOCKS = [b_pages, b_track, b_knobs, b_preset, b_pick, b_play, b_keys, b_tape, b_playtape, b_loop, b_record, b_mix,
          b_automation, b_master, b_eq, b_metro, b_tuning, b_bend, b_gfx, b_chords, b_octave, b_env, b_filter, b_lfo,
          b_fx, b_arp, b_adjust, b_polyphony, b_pitch, b_sample, b_sampler, b_tools, b_head, b_save, b_steps]


def scenario(n):
    r = random.Random(1000 + n)
    lead = BLOCKS[n % len(BLOCKS)]                  # (every block leads some: each is covered at least five times)
    blocks = [lead] + [r.choice(BLOCKS) for _ in range(r.randint(3, 7))]
    lines = ["# regress %03d (tests/regress/gen.py): %s" % (n, ", ".join(b.__name__[2:] for b in blocks)), "wait 300"]
    if n % 10 == 7:
        lines.insert(1, "#env LOOM_DEMO=%d" % (n // 10 % 3 + 1))   # (an example song on the tape)
    k = 0
    for i, b in enumerate(blocks):
        lines += b(r)
        if i % 2 == 1 or i == len(blocks) - 1:
            lines += checkpoint(r, k)
            k += 1
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    for n in range(1, 201):
        with open(os.path.join(HERE, "r%03d.xy" % n), "w", newline="\n") as f:
            f.write(scenario(n))
    print("200 scenarios in", HERE)
