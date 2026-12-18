# The Teyp Suite: the tape

The Teyp Suite is the original firmware rebuilt to work like a teenage engineering OP-1: there are no patterns, scenes or song any more. You
play into **one long tape with six tracks**, and you edit it by cutting it: **lift** a piece off, **drop** it
somewhere else, **split** a track, **join** it again, **erase** a piece. The playhead, the loop and every cut sit on
**bar lines**, so whatever you move keeps the bar's rhythm.

The Teyp Suite is not affiliated with teenage engineering.

## What is on the tape

An audio tape does not fit the FM-1: one second of four tracks takes about 350 KB, and the chip has 512 KB of RAM
that is nearly all in use. So the tape holds **what you played**: each note or drum hit as an event (when, how
long, which key, how hard). The track's sound plays it back live. That has upsides: change a track's sound or
preset afterwards and the whole take follows; the arp, strum and hold players play recorded keys as they would
live ones.

| | |
|---|---|
| Tracks | 6 (T1 to T6, each with its own sound and engine: any of them can be the sample or slice engine) |
| Length | 256 bars (8.5 minutes at 120 BPM) |
| Events | 4096 on the tape (notes and knob moves, all tracks); about 2800 fit in a song slot when saving (the save says MEMORY FULL past that) |
| Resolution | 24 ticks a sixteenth (96 per beat), recorded without quantising |
| Clipboard | 1024 events |

## The Tape page (HOME)

The power-on page. Four lanes, one per track, over a window of bars: notes as short lines (height = pitch, length =
length), cuts as marks at bar lines, the loop as a lighter span, the playhead as a line (red while recording).
Each lane spans its own notes: the lowest note on screen sits on the lane's bottom edge, the highest on its top
edge (one pitch alone: the middle). Above, the bar numbers and the bookmark (MEMO, a small flag); below, the
clipboard and how full the tape is. The header shows the bar the tape is in
(B12) where the scene used to be.

| Control | |
|---|---|
| Keys | play the selected track (and record onto it) |
| ALGORITHM | the track: T1 to T6 (on Mix also FX I and FX II); it stops at the first and the last (no way round) |
| PRESETS | the track's sound |
| KNOB 1 | HEAD: the playhead, in bars. While playing the jump happens at the next bar line (the knob shows `>12` until then) |
| KNOB 2 / 3 | the loop's IN and OUT bar |
| KNOB 4 | ZOOM: 4, 8, 16, 32 or 64 bars on screen |
| HOME + SELECT | tempo (HOME + PRESETS: a tenth of a BPM) |
| SEL | the tape's actions (below) and the songs |

## Transport and recording

| | |
|---|---|
| PLAY | plays from the head at once; PLAY again stops, and the head stays at the bar it stopped in |
| PLAY twice quickly | from the start (the loop's start when the loop is on), whether it was playing or stopped |
| REC + PLAY | records onto the selected track, always after the count-in (1 bar, or 2) |
| REC tapped while stopped | arms; PLAY then counts in and records |
| REC tapped while playing | punches in; the next tap punches out |
| REC held while playing | records while held |
| REC held while stopped | KNOB 1 the click, KNOB 2 the count-in (1 bar, 2 bars) |
| HOME + REC | UNDO TAKE: takes the last recording away |

Recording always **overdubs**: what is already on the track stays. With the loop on, every pass adds to the same
bars; a key held over the loop's end is closed there and continues from the loop's start.

### Knob moves

While recording, a knob turned on the selected track's sound pages (EDIT, ENV, FX's Character and Sends, LFO,
ARP: the cutoff, an envelope, a send ...) goes onto the tape with the notes, each step of the knob at the time it was
heard. Played back, the tape holds the knob there (its dot on the strip shows the value; the knob's own setting comes
back at the stop). Turning a knob again in a later take records over its old moves on the way, from the take's first
turn of it to its last; the moves past that stay. They are lifted, dropped, erased and moved by INSERT with the notes,
and UNDO TAKE takes a take's moves away (what they recorded over stays gone). On the lanes, a knob's moves are faint
dots, their height the value.

## The tools: SEQ, then the white keys

Tap SEQ: the Tape page with the tools on (SEQ lit, TOOLS under the lanes); the white keys are the tools until SEQ
is tapped again (another page turns them off too). Holding SEQ while pressing a key works as well, and leaves them
off.

| White key | Tool | |
|---|---|---|
| 1 | LIFT | the piece the playhead is in (or the loop, when on) off the selected track, into the clipboard |
| 2 | DROP | the clipboard onto the selected track at the head's bar, over what is there. The clipboard stays: drop it as often as you like, on any track |
| 3 | SPLIT | a cut on the selected track at the bar line nearest the playhead |
| 4 | JOIN | the cut under the playhead; if there is none, the piece's right cut (however far), and JOIN again its left one |
| 5 | ERASE | the piece (or the loop) cleared, without the clipboard |
| 6 | LOOP | the loop on or off |
| 7 | TO START | the head to the start (the loop's, when on); while playing, at the next bar line |
| 8 | INSERT | an empty bar at the head's bar, on every track: what follows moves a bar later, with its cuts. Notes in the tape's last bar (256) fall off the end: asked first |
| 9 | MEMO | the bookmark: the first press sets it at the head's bar, then it takes the head back there |

**HOME held** with a tool: **every track at once**. SPLIT and JOIN cut or join every track; LIFT takes the
piece they share (from the latest cut at or before the head on any track to the earliest after it; the loop,
when on) off all of them, and DROP puts such a clipboard back, each part onto its own track. HOME + MEMO sets the
bookmark here (here already: clears it).

**The black keys 1 to 6** (tools on): a tap mutes that track (again: unmutes), a double tap solos it, a tap ends the
solo; held, it solos while held. The lanes show `m` and `s`.

A **piece** runs from the cut at or before the playhead to the next cut on that track. A track without cuts is one
piece, from bar 1 to its last note. A note that runs into a cut-out piece ends at the cut.

The same tools are in the Tape page's SEL list, with UNDO TAKE and CLEAR TRACK.

Typical moves:

- **Copy four bars**: loop bars 1 to 4 (KNOB 2, 3), LOOP on, LIFT, DROP (it is back), move the head to bar 5, DROP.
- **Copy a section of the whole song**: LOOP it, HOME + LIFT, HOME + DROP (it is back), the head further, DROP.
- **Make room**: the head where the gap goes, INSERT (once a bar).
- **Move a part to another track**: LIFT on T1, ALGORITHM to T3, DROP.
- **Cut out a bar**: SPLIT at its start and its end, head into it, ERASE.

## What changed from the original firmware

- Gone: the Steps and Bar pages, patterns, step tricks and locks, scenes, the song, Weave, Throws, the conductor
  track. HOME's second page (Song), ARP's Weave page and FX's Throws page are gone with them, and so is their UI code
  (`app/ui.c`, `app/pages.c`: the pages, the step and lock editors, chord mode, the scene keys, the pattern and
  scene actions). The step sequencer's engine is still in `app/seq/seq.c` but never runs (`seq.tape_mode`); a song
  no longer saves patterns, scenes or a song list, and what is left of them in RAM is cut down (see below). The
  pattern tests: `tools/remove_pattern_files.ps1`.
- Kept: every sound engine and preset, the players (arp, strum, hold, random), the two FX tracks, the mixer, the
  master, MIDI (notes, CC map, clock), Bluetooth, USB audio, backup.
- Tracks 7 and 8 still exist inside but are not on the tape (ALGORITHM skips them).
- Songs (the three project slots, "Song 1" to "Song 3") are format 22 (format 21's load: their tape kept). A song saves itself into its slot, always,
  a few seconds after a change once the transport is stopped and quiet (a flash write would cut the sound); power-on
  opens the song saved or loaded last. NEW SONG takes the first empty slot, or (none empty) replaces the song open,
  asked first. A project saved by an older the original firmware loads its sounds, tempo and mixer settings; its patterns are left
  out, and the slot is saved again in the new format. **Back up first** (Backup page) if you want to keep the old
  patterns.
- Program Changes and scene notes over MIDI do nothing now.

## For developers

- `app/seq/tape.h`, `tape.c`: the data (one array of 8-byte events, sorted by time, all tracks) and the edits.
- `app/seq/seq.c`, section "the tape": playback and recording in the audio interrupt, clocked by the sequencer's
  sixteenth (`six_tick`), so the metronome, the count-in and an external MIDI clock carry over. Recording is
  compensated for the engine's look-ahead (`tp_rec_now`): the same take with it on and off
  (`tests/host/lookahead_test.sh`).
- `app/ui.c`, section "the tape"; `app/pages.c` `draw_tape`.
- Tests: `tests/host/tape_test.sh` (the data and the sequencer), `tests/scenarios/tape.xy` (the whole app). Host
  commands for scripts: `tapenote`, `tapehits`, `tapeloop`; checks `tape_n`, `tape_tN`, `tape_head`, `tape_loop`,
  `tape_clip`, `tape_cutT.B`, `tape_barT.B`, `tape_take`, `tape_memo`, `tape_tools`, `tape_ccN`, `liveT.P`
  (`app/host.c`).
- Knob moves: tape events with `TEV_CC` (`len` the parameter, `vel` the value), played as the engine's lock overlay
  (`seq.c` `tp_cc`, let go at the stop), recorded from the main loop (`seq_rec_knob` -> `tp_rec_cc`, locked).
  `tests/scenarios/tapetools.xy`: the tools (SEQ on, HOME for every track, JOIN's order, INSERT, MEMO, mute and
  solo, six tracks); `tests/scenarios/tapeknobs.xy`: knob moves recorded and played.
- Songs are format 22: the stream holds the tape alone (`app/project.c` `RAW_LEN`). A format-21 song (the whole
  pattern store, the tape last, four tracks' cuts) is unpacked into the screen's canvas and its tape taken
  (`load_stream`; `tests/fixtures/store_v21.bin`, `make_v21.xy`). The pattern store left in RAM is cut to what the
  dormant step code still indexes (`app/seq/pattern.h`: a bar of steps, one scene, eight lanes): 15 KB freed.
- Not done yet: tape speed and reverse, removing the dormant step-sequencer code, the
  demo songs (`tools/demos/*.xy` still write patterns).
