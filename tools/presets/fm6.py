# SPDX-License-Identifier: MPL-2.0
"""fm6's presets (2026-11-10): Melodee's FM6, six operators after the DX7 (app/dsp/fm6.c), one preset a factory voice
(patch: app/dsp/fm6.h FM6_PATCH_N; F1..F8 Felucca's, F9..F24 Melodee's). knobs: patch, bright (the modulators' level,
64 the patch's: 0.75 dB a step), env (the modulators' envelope rates, 64 the patch's: lower faster), detune (the
carriers spread, 0 none). x = (alg: 0 the patch's, 1..32; feedback, 7 the patch's; ratio: the modulators' coarse
ratio, 16 the patch's; velo: the modulators' velocity sensitivity, 7 the patch's). The patch's own envelopes are its
amplitude: amp=() is unused; the filter, its envelope, the LFO, the character and the sends are the track's."""
from lib import P

PATCH = ["tine ep", "glass bell", "round bass", "brass", "soft pad", "wood bars", "drawbars", "nylon",
         "dx tine", "brass sect", "solid bass", "bells", "marimba", "clavinet", "organ", "strings",
         "glass pad", "sync lead", "harp", "kalimba", "flute", "steel drum", "saw bass", "tubular"]
X0 = (0, 7, 16, 7)
VIB = ("wobble", 92, 70, 64, 80, 0)                   # a slow-in vibrato, about 12 cents


def F(name, role, patch, bright=64, env=64, detune=0, x=X0, **kw):
    P(name, role, "fm6", knobs=dict(patch=PATCH.index(patch), bright=bright, env=env, detune=detune), x=x, **kw)


# (2026-11-27: the EDIT rework's presets only; its first, the sound in a new project: the nylon pick)
F("nylon pick", "pluck", "nylon", volume=104, sends=(0, 16), genres=("lofi",))
F("dx brass", "brass", "brass", volume=96, sends=(0, 16), genres=("synthpop",))
F("brass sec", "brass", "brass sect", detune=24, volume=96, sends=(0, 18), genres=("synthpop",))
F("fm strings", "strings", "strings", detune=30, volume=96, sends=(0, 30), genres=("synthpop", "lofi"))
F("soft pad", "pad", "soft pad", detune=30, volume=100, sends=(20, 40), genres=("lofi",))
F("crystal pad", "pad", "glass pad", detune=24, volume=96, sends=(20, 40), genres=("synthpop",))
F("dx bell", "bell", "glass bell", volume=96, sends=(16, 30), genres=("synthpop", "lofi"))
F("fm bells", "bell", "bells", volume=96, sends=(16, 30), genres=("lofi",))
F("wood bars", "bell", "wood bars", volume=104, sends=(0, 16), genres=("lofi",))
F("steel drum", "bell", "steel drum", volume=100, sends=(0, 18), genres=("house",))
F("sync lead", "lead", "sync lead", mode="mono", glide=24, volume=112, sends=(20, 10), genres=("synthpop",))
F("round bass", "bass", "round bass", mode="mono", volume=108, genres=("synthpop", "house"))
F("saw bass", "bass", "saw bass", mode="mono", volume=120, genres=("synthpop", "dnb"))
