# SPDX-License-Identifier: MPL-2.0
"""oriental's presets (2026-11-14, in acid's place): kanun, ud and ney, modal (app/dsp/synth.c or_prep). knobs: instr
(0 kanun, 1 ud, 2 ney), tone (the pluck's brightness, the ney's upper harmonics), decay (the plucked strings' ring,
0.5 .. 6.5 s on the kanun, 0.25 .. 2.85 s on the ud; the ney's breath), vibrato (about 5.5 Hz, up to ~20 cents; the
ney's breath swells with it). The engine decays the strings itself: the envelope's sustain stays up, its release is
the hand's damping. Quarter tones: the Tuning page."""
from lib import P

KANUN, UD, NEY = 0, 1, 2

# its sound in a new project: the kanun, ring-plucked, ringing into the room
P("kanun", "pluck", "oriental", knobs=dict(instr=KANUN, tone=70, decay=70, vibrato=0), volume=110,
  amp=(0, 64, 127, 84), filter=("lp12", 108, 0, 64, 64), sends=(0, 30), genres=("lofi",), octave=-1)
# an ud bass: low, round, short
P("ud bass", "bass", "oriental", knobs=dict(instr=UD, tone=30, decay=48, vibrato=0), volume=120,
  amp=(0, 64, 127, 64), filter=("lp24", 84, 0, 64, 64), octave=-1, genres=("house", "lofi"))
# the ney: a soft breath, a vibrato, held notes gliding
P("ney", "lead", "oriental", knobs=dict(instr=NEY, tone=32, decay=78, vibrato=56), mode="legato", glide=6,
  volume=110, amp=(56, 64, 127, 76), filter=("lp12", 100, 0, 64, 64), sends=(10, 35), genres=("lofi",))
