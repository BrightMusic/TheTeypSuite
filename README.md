# The Teyp Suite for the M-VAVE FM-1

The Teyp Suite turns the M-VAVE FM-1 into a small tape-based studio, in the spirit of the OP-1: five tapes instead of
patterns. Record onto a tape, then split, glue, lift, drop and erase pieces of it on bar lines, chain scenes, capture
what you just played, and sample through USB-C.

**The Teyp Suite is a modified version of LOOM-8 by Charles Vestal** (<https://github.com/charlesvestal/fm1-loom>):
its sounds, engines, platform glue and much of its code are LOOM-8's. It is built on
[fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp), from
[Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (Hügelton Instruments). LOOM-8's own credits are
kept below and in `LICENSING.md`.

Installing is at your own risk. The M-VAVE firmware can be put back with M-VAVE's or fm1-base's installer.

## Building and testing

The Teyp Suite is an app (`app/`) on fm1-base (`base/`, with felucca-bsp in `base/bsp`; included here as files, with this firmware's changes). See `BUILDING.md`.
`tests/run_tests.sh` runs everything on the host, silently (the audio goes to WAV files). `LICENSING.md` says
where the code comes from. The Teyp Suite, like LOOM-8, is GPL-3.0-only as a whole (`COPYING`), for its fm6 engine and 909 models; most of its files are
MPL-2.0 (`LICENSE`), each on its own.

## Credits

The Teyp Suite: a fork of LOOM-8 by Charles Vestal (MPL-2.0 / GPL-3.0-only as below). The screen's dimming by
its colours instead of the backlight: after the idea of Frodhes by leonardoMirabal (no code from it).

LOOM-8's credits, which hold for the code The Teyp Suite keeps:

The platform: fm1-base and felucca-bsp (MPL-2.0), from Felucca by Leo Kuroshita (Hügelton Instruments), with his
permission (felucca-bsp#4). cane and voile: Mutable Instruments Braids by Emilie Gillet (MIT). fm6: Melodee's FM6 by Kerem Kilic (Ellic Studio), portions by Leo Kuroshita (Hügelton Instruments), restating Dexed by Pascal Gauthier (GPL-3.0-or-later) and MSFA (Copyright 2012 Google Inc., Apache-2.0), with Felucca's and Melodee's own 24 voices. The reverb's PlayStation modes: PSXVerb (MIT). The x drums: after MACHINEDRUM by Omodaka9375 (MIT); sophie: Sophie by Matt Estela (MIT); clang: digisophie (MIT). The factory breaks: free loops by u/FCTRYBEATS,
with their permission; the plate reverb and the 909 kick, snare and clap: 9W9 by athousanddetails, under MPL-2.0 with his permission; the 909 kit models: 9W9's circuits by athousanddetails (GPL-3.0); the 909 sampler's speed-ups: Optimist (GPL-3.0); the 909 hat: ER-99's sample by Matthew Cieplak, through 9W9 (GPL-3.0, in the sound bank only); the 909 cymbals (hat, open hat, ride, crash): ER-99's samples by Matthew Cieplak, through 9W9, played by 9W9's sampler (GPL-3.0, in the resource region beside the firmware); the recorded instruments: Versilian Studios Chamber
Orchestra 2 Community Edition (CC0). The fonts: Barlow and Terminus (SIL OFL 1.1). The second core's lessons: Melodee (keremimo) and Jangada (zednaked). The USB MIDI host: Melodee's, by Adrien Tibi and Kerem Kilic (MPL-2.0, in felucca-bsp).
Bluetooth MIDI and Bluetooth audio: Optimist's own stack by Henri David (MPL-2.0, in fm1-base), with Android's SBC
encoder (Apache-2.0) and micro-ecc by Kenneth MacKay (BSD-2-Clause); the radio's start-up tables and calibration
after JieLi's AC79 SDK (Apache-2.0).
The idea of a browser emulator: Groove OS.

LOOM-8's way of working owes a great deal to teenage engineering's OP-XY, The Teyp Suite's to the OP-1; neither is affiliated with
teenage engineering.
