#!/usr/bin/env python3
"""The Teyp Suite-Handbuch: eine HTML-Seite mit Strichzeichnungen des Bedienfelds.

Die Zeichnungen nutzen die Maße des Web-Emulators (base/web/fm1panel.js, viewBox 1000 x 640). Jede Abbildung hebt die
Bedienelemente hervor, um die es im Abschnitt geht, und nummeriert sie.

  python docs/handbuch/make_handbuch.py      ->  docs/The Teyp Suite-Handbuch.html
"""
import html
import os

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "The Teyp Suite-Handbuch.html")

# ------------------------------------------------------------------ das bedienfeld (fm1panel.js) ---
KNOBS = {"MASTER": (105, 100, 24), "SELECT": (215, 100, 24), "PRESETS": (105, 205, 24), "ALGORITHM": (215, 205, 24),
         "KNOB1": (610, 100, 22), "KNOB2": (714, 100, 22), "KNOB3": (818, 100, 22), "KNOB4": (922, 100, 22)}
ROW1 = ["FX", "SEL", "ENV", "LFO", "EDIT", "GLO"]
ROW2 = ["HOME", "SAVE", "ARP", "SEQ", "PLAY", "REC"]
BUTTONS = {"OCT-": (72, 268, 82, 38), "OCT+": (170, 268, 82, 38)}
for i, n in enumerate(ROW1):
    BUTTONS[n] = (582 + i * 63, 174, 54, 48)
for i, n in enumerate(ROW2):
    BUTTONS[n] = (582 + i * 63, 236, 54, 48)
KB = (36, 340, 928, 270)
BLACK_AFTER = [0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]


def key_rects():
    x0, y0, w, h = KB
    pitch = (w - 24) / 16
    kw = pitch * 0.78
    white = [(x0 + 12 + i * pitch + (pitch - kw) / 2, y0 + h * 0.43, kw, h * 0.52) for i in range(16)]
    black = [(x0 + 12 + (a + 1) * pitch - kw / 2, y0 + h * 0.06, kw, h * 0.33) for a in BLACK_AFTER]
    return white, black


WHITE, BLACK = key_rects()
INK, HI, PAPER, SOFT = "#1d1d1f", "#ff5a1f", "#ffffff", "#e7e7ea"


def center(name):
    if name in KNOBS:
        x, y, r = KNOBS[name]
        return x, y
    if name in BUTTONS:
        x, y, w, h = BUTTONS[name]
        return x + w / 2, y + h / 2
    if name[0] in "wb":
        x, y, w, h = (WHITE if name[0] == "w" else BLACK)[int(name[1:]) - 1]
        return x + w / 2, y + h / 2
    if name == "SCREEN":
        return 418, 162
    raise KeyError(name)


def panel(hi=(), marks=None, crop=None, names=True, screen=None, width=None, title=""):
    """hi: die hervorgehobenen Elemente ("KNOB1", "SEQ", "w3", "b2", "SCREEN"); marks: {element: nummer};
    crop: (x, y, w, h) der Ausschnitt; screen: ein kurzer Text auf dem Display"""
    hi = set(hi)
    marks = marks or {}
    vb = crop or (0, 0, 1000, 640)
    o = [f'<svg viewBox="{vb[0]} {vb[1]} {vb[2]} {vb[3]}" role="img" aria-label="{html.escape(title)}" '
         f'class="fig"{" style=" + chr(34) + "max-width:" + str(width) + "px" + chr(34) if width else ""}>']
    o.append(f'<rect x="4" y="4" width="992" height="632" rx="44" fill="{PAPER}" stroke="{INK}" stroke-width="3"/>')
    # das display
    sh = "SCREEN" in hi
    o.append(f'<rect x="300" y="44" width="236" height="236" rx="26" fill="{HI if sh else PAPER}" fill-opacity="{0.12 if sh else 1}" '
             f'stroke="{HI if sh else INK}" stroke-width="{4 if sh else 2.5}"/>')
    o.append(f'<rect x="322" y="66" width="192" height="192" rx="8" fill="none" stroke="{INK}" stroke-width="1.5" stroke-dasharray="4 5"/>')
    if screen:
        for i, line in enumerate(screen.split("\n")):
            o.append(f'<text x="418" y="{150 + i * 28 - (len(screen.split(chr(10))) - 1) * 14}" text-anchor="middle" '
                     f'class="scr">{html.escape(line)}</text>')
    # die regler
    for n, (x, y, r) in KNOBS.items():
        h = n in hi
        o.append(f'<circle cx="{x}" cy="{y}" r="{r + 5}" fill="none" stroke="{INK}" stroke-width="1.5"/>')
        o.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{HI if h else PAPER}" stroke="{INK}" stroke-width="2.5"/>')
        o.append(f'<line x1="{x}" y1="{y - r + 5}" x2="{x}" y2="{y - r + 14}" stroke="{PAPER if h else INK}" stroke-width="3" stroke-linecap="round"/>')
        if names:
            lab = "KNOB " + n[-1] if n.startswith("KNOB") else n
            o.append(f'<text x="{x}" y="{y - r - 14}" text-anchor="middle" class="lab{" on" if h else ""}">{lab}</text>')
    # die tasten-felder
    o.append(f'<rect x="58" y="258" width="210" height="58" rx="14" fill="none" stroke="{INK}" stroke-width="1.5"/>')
    o.append(f'<rect x="568" y="160" width="400" height="140" rx="18" fill="none" stroke="{INK}" stroke-width="1.5"/>')
    for n, (x, y, w, h) in BUTTONS.items():
        on = n in hi
        o.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="9" fill="{HI if on else PAPER}" stroke="{INK}" stroke-width="2.2"/>')
        if names:
            o.append(f'<text x="{x + w / 2}" y="{y + h / 2 + 5}" text-anchor="middle" class="btn{" on" if on else ""}">{n}</text>')
    # die tastatur
    x0, y0, w, h = KB
    o.append(f'<rect x="{x0}" y="{y0}" width="{w}" height="{h}" rx="18" fill="none" stroke="{INK}" stroke-width="1.5"/>')
    for i, (x, y, kw, kh) in enumerate(BLACK):
        on = f"b{i + 1}" in hi
        o.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{kw:.1f}" height="{kh:.1f}" rx="{kw / 2:.1f}" fill="{HI if on else INK}" '
                 f'stroke="{INK}" stroke-width="2"/>')
    for i, (x, y, kw, kh) in enumerate(WHITE):
        on = f"w{i + 1}" in hi
        o.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{kw:.1f}" height="{kh:.1f}" rx="{kw / 2:.1f}" fill="{HI if on else PAPER}" '
                 f'stroke="{INK}" stroke-width="2"/>')
    # die nummern: eine plakette an jedem element
    for n, num in marks.items():
        if n in KNOBS:
            x, y, r = KNOBS[n]
            bx, by = x + r + 8, y + r + 2
        elif n in BUTTONS:
            x, y, w, h = BUTTONS[n]
            bx, by = x + w - 4, y + 4
        elif n == "SCREEN":
            bx, by = 528, 52
        else:
            x, y, w, h = (WHITE if n[0] == "w" else BLACK)[int(n[1:]) - 1]
            bx, by = x + w / 2, y + (h - 26 if n[0] == "w" else h - 20)
        o.append(f'<circle cx="{bx:.1f}" cy="{by:.1f}" r="15" fill="{INK}" stroke="{PAPER}" stroke-width="3"/>')
        o.append(f'<text x="{bx:.1f}" y="{by + 6:.1f}" text-anchor="middle" class="num">{num}</text>')
    o.append("</svg>")
    return "".join(o)


TOP = (0, 0, 1000, 330)        # der obere teil: regler, display, tasten
KEYS = (20, 300, 960, 330)     # die tastatur
LEFT = (0, 0, 560, 330)
RIGHT = (540, 0, 460, 330)


# ------------------------------------------------------------------------------------ die seite ---
def fig(svg, cap):
    return f'<figure>{svg}<figcaption>{cap}</figcaption></figure>'


def steps(items):
    return '<ol class="steps">' + "".join(f"<li>{i}</li>" for i in items) + "</ol>"


def table(rows, head=None):
    o = ['<table>']
    if head:
        o.append("<tr>" + "".join(f"<th>{h}</th>" for h in head) + "</tr>")
    for r in rows:
        o.append("<tr>" + "".join(f"<td>{c}</td>" for c in r) + "</tr>")
    o.append("</table>")
    return "".join(o)


def k(s):
    return f'<span class="k">{s}</span>'


SECTIONS = []


def section(num, title, *body):
    SECTIONS.append((num, title, "".join(body)))


# 1 übersicht ----------------------------------------------------------------------------------
section("01", "übersicht",
    "<p class='lead'>The Teyp Suite ist ein Synthesizer mit Tonband. Sechs Spuren, 256 Takte, zwölf Klangerzeuger. "
    "Du spielst ein, schneidest wie auf einem Band und mischst. Mehr gibt es nicht und mehr braucht es nicht.</p>",
    fig(panel(marks={"MASTER": 1, "SELECT": 2, "PRESETS": 3, "ALGORITHM": 4, "SCREEN": 5, "KNOB1": 6,
                     "OCT-": 7, "FX": 8, "HOME": 9, "w1": 10, "b1": 11},
              title="Das Bedienfeld"), "das bedienfeld"),
    table([
        ["1", "MASTER", "Lautstärke."],
        ["2", "SELECT", "Seiten eines Menüs wechseln (auf dem Display „SEL“, runder Chip)."],
        ["3", "PRESETS", "Auf HOME: der nächste Sound der Spur. Auf FX I/II: der Effekt. Bei Kits: die Taste."],
        ["4", "ALGORITHM", "Das Tape (die Spur) wählen: T1–T6. In Listen: den Wert ändern."],
        ["5", "Display", "Oben das Menü, die Seite, das Tape, CPU und Tempo. Unten die vier Regler und Hinweise."],
        ["6", "KNOB 1–4", "Die vier Werte der Seite."],
        ["7", "OCT− / OCT+", "Zweimal tippen: Oktave. Halten: Pitch Bend."],
        ["8", "Menütasten", "FX, SEL, ENV, LFO, EDIT, GLO · HOME, SAVE, ARP, SEQ, PLAY, REC."],
        ["9", "HOME", "Das Tape. Gehalten: Umschalttaste (Undo, Redo, alle Spuren)."],
        ["10", "weiße Tasten", "Spielen. Mit SEQ: die neun Tape-Werkzeuge."],
        ["11", "schwarze Tasten", "Spielen. Im Mixer: Spuren stumm und solo. Bei Kits: die Taste wählen."],
    ], ["", "element", "was es tut"]),
)

# 2 erste schritte -------------------------------------------------------------------------------
section("02", "los geht's",
    fig(panel(hi={"MASTER", "ALGORITHM", "w1", "w2", "w3", "w4", "w5"}, marks={"MASTER": 1, "ALGORITHM": 2, "w3": 3},
              title="Spielen"), "spielen"),
    steps([f"{k('MASTER')} aufdrehen.",
           f"Mit {k('ALGORITHM')} ein Tape wählen. T1 ist ein Kit, T2–T6 sind Instrumente.",
           "Auf den Tasten spielen."]),
    fig(panel(hi={"OCT-", "OCT+"}, marks={"OCT-": 1, "OCT+": 2}, crop=(40, 230, 260, 110), names=True,
              title="Oktave und Pitch Bend", width=420), "oktave und pitch bend"),
    "<p>Zweimal schnell auf OCT− oder OCT+ tippen: eine Oktave tiefer oder höher (bis ±4). Jedes Tape merkt sich "
    "seine eigene Oktave. Einmal <b>halten</b>: Die Tonhöhe biegt sich, beim Loslassen kehrt sie zurück. Wie weit "
    "(bis 100 Cent) und wie schnell, stellst du unter GLO › Setup ein (BEND DEPTH, BEND SPEED). Während einer "
    "Aufnahme landet der Bend mit auf dem Tape.</p>",
)

# 3 das tape -----------------------------------------------------------------------------------
section("03", "das tape",
    fig(panel(hi={"HOME", "KNOB1", "KNOB2", "KNOB3", "KNOB4", "SCREEN"},
              marks={"HOME": 1, "KNOB1": 2, "KNOB2": 3, "KNOB3": 4, "KNOB4": 5},
              screen="T1 ▬▬  ▬\nT2 ▬▬▬▬\nT3   ▬▬ ▬", crop=TOP, title="Das Tape"), "das tape (HOME)"),
    table([
        ["1", "HOME", "Das Tape: sechs Spuren übereinander, die Noten als Striche, der Playhead als Linie."],
        ["2", "KNOB 1 · HEAD", "Den Playhead taktweise bewegen. Während der Wiedergabe: zum nächsten Takt springen."],
        ["3", "KNOB 2 · IN", "Der Anfang des Loops."],
        ["4", "KNOB 3 · OUT", "Das Ende des Loops."],
        ["5", "KNOB 4 · ZOOM", "Ganz aufgedreht: 4 Takte im Bild. Ganz zugedreht: 64 Takte. Nur der Balken zeigt es."],
    ]),
    "<p>Beim Abspielen läuft der Playhead bis zur Bildmitte, danach wandert das Band. Nach STOP springt der Playhead "
    "dorthin zurück, wo du gestartet hast. Lange Noten, die vor dem Startpunkt beginnen, klingen sofort mit.</p>",
    fig(panel(hi={"PLAY", "REC"}, marks={"PLAY": 1, "REC": 2}, crop=RIGHT, title="Transport"), "transport"),
    table([
        [k("PLAY"), "Start und Stopp. Zweimal schnell: von vorn (vom Loop-Anfang, wenn der Loop an ist)."],
        [k("REC"), "Einmal tippen: Aufnahme scharf. Danach PLAY: einzählen, dann aufnehmen."],
        [k("HOME") + " + " + k("REC"), "Undo, also die letzte Aufnahme oder Änderung zurück."],
        [k("HOME") + " + " + k("PLAY"), "Redo."],
    ]),
)

# 4 aufnehmen -----------------------------------------------------------------------------------
section("04", "aufnehmen",
    steps(["Mit ALGORITHM das Tape wählen.",
           f"{k('REC')} tippen (die Taste leuchtet rot).",
           f"{k('PLAY')}: The Teyp Suite zählt ein (1 oder 2 Takte) und nimmt dann auf.",
           "Spielen. Was du schon beim Einzählen hältst, landet ab dem ersten Schlag auf dem Band.",
           f"{k('PLAY')} oder {k('REC')} beendet die Aufnahme."]),
    "<p>Noten erscheinen schon beim Drücken auf dem Band und wachsen mit. Jede Aufnahme ist ein Overdub. Nimmst du "
    "mit einem <b>anderen Instrument</b> auf derselben Spur auf, ersetzen die neuen Noten dort, wo sie liegen, die "
    "alten des anderen Instruments. So bleibt jede Stelle einstimmig im Klang. Bis zu sieben Instrumente teilen sich "
    "ein Tape, im Piano Roll in Farbabstufungen.</p>",
    fig(panel(hi={"REC", "KNOB1", "KNOB2", "KNOB3", "KNOB4"}, marks={"REC": 1, "KNOB2": 2}, crop=RIGHT,
              title="Aufnahme-Einstellungen"), "rec halten: aufnahme-einstellungen"),
    "<p>Hältst du REC, zeigen die Regler die Aufnahme-Einstellungen, zum Beispiel KNOB 2: Einzählen 1 oder 2 Takte. "
    "Drehst du während der Aufnahme an einem Regler einer Klangseite, wird die Bewegung mit aufgenommen.</p>",
)

# 5 tape-werkzeuge ------------------------------------------------------------------------------
TOOLS = [("1", "LIFT", "Das Stück am Playhead (oder den Loop) der Spur ins Clipboard."),
         ("2", "DROP", "Das Clipboard am Takt des Playheads ablegen. Beliebig oft, auf jeder Spur."),
         ("3", "SPLIT", "Ein Schnitt am Taktstrich, der dem Playhead am nächsten ist."),
         ("4", "JOIN", "Den Schnitt unter dem Playhead entfernen."),
         ("5", "ERASE", "Das Stück (oder den Loop) löschen."),
         ("6", "LOOP", "Loop an oder aus."),
         ("7", "TO START", "Playhead an den Anfang (des Loops, wenn an)."),
         ("8", "INSERT", "Ein leerer Takt am Playhead, auf allen Spuren. Alles danach rückt nach hinten."),
         ("9", "MEMO", "Lesezeichen: Der erste Druck setzt es, danach springt der Playhead dorthin.")]
section("05", "schneiden",
    fig(panel(hi={"SEQ"} | {f"w{i}" for i in range(1, 10)}, marks={"SEQ": "S", **{f"w{i}": i for i in range(1, 10)}},
              title="Tape-Werkzeuge"), "SEQ + weiße tasten 1–9"),
    f"<p>{k('SEQ')} tippen: Die weißen Tasten 1–9 werden zu Werkzeugen, und die Fußzeile zeigt alle neun. Noch einmal "
    "SEQ tippen, und die Tasten spielen wieder. Mit gehaltenem <b>HOME</b> wirkt ein Werkzeug auf alle Spuren "
    "zugleich.</p>",
    table([[k(a), b, c] for a, b, c in TOOLS], ["taste", "werkzeug", "was es tut"]),
    "<p class='tip'>vier takte verdoppeln: Loop auf die Takte 1–4 (KNOB 2, 3), LIFT, HEAD auf Takt 5, DROP.</p>",
)

# 6 sound ---------------------------------------------------------------------------------------
section("06", "sound",
    fig(panel(hi={"EDIT", "KNOB1", "KNOB2", "KNOB4", "SCREEN"}, marks={"EDIT": 1, "KNOB1": 2, "KNOB2": 3, "KNOB4": 4},
              screen="Sound\nknit\nround sub", crop=TOP, title="EDIT Sound"), "EDIT › Sound"),
    table([
        ["1", k("EDIT"), "Öffnet die Seite <b>Sound</b>. SELECT blättert weiter: Engine, Play, Play 2 (die Oktave des "
                        "Sounds) und bei manchen Engines Sub."],
        ["2", "KNOB 1 · ENGINE", "Der Klangerzeuger: knit, rayon, jacquard, bellows, cane, voile, sample, slice, kit, "
                                 "midi, acid, fm6. Ein Versehen: HOME + REC."],
        ["3", "KNOB 2 · PRESET", "Die Presets der Engine. Am ersten und letzten bleibt er stehen."],
        ["4", "KNOB 4 · RANDOM", "Jede Raste ein neuer Zufallssound."],
    ]),
    "<p>Auf EDIT, ENV, LFO und ARP ändert der PRESETS-Regler den Sound <b>nicht</b>, damit nichts aus Versehen "
    "kippt. Auf HOME blättert PRESETS weiter durch die Sounds der gewählten Spur.</p>",
    fig(panel(hi={"b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8", "b9", "b10", "b11", "PRESETS"}, marks={"PRESETS": 1, "b3": 2},
              title="Kit"), "ein kit: schwarze tasten oder PRESETS wählen die taste"),
    "<p>Ein Kit (T1) hat elf Klänge auf den Tasten. Auf den Kit-Seiten wählst du den Klang, den die Regler "
    "bearbeiten, mit einer schwarzen Taste oder mit PRESETS. Die SEL-Liste lädt Kits und speichert eigene "
    "(KIT, SAVE KIT).</p>",
)

# 7 formen --------------------------------------------------------------------------------------
section("07", "formen",
    fig(panel(hi={"ENV", "LFO", "FX", "ARP"}, marks={"FX": 1, "ENV": 2, "LFO": 3, "ARP": 4}, crop=RIGHT,
              title="Formen"), "die klang-menüs"),
    table([
        ["1", k("FX"), "Character (Typ mit KNOB 1), <b>FX Sends</b> (Wege zu FX I und FX II), FX I, FX II (PRESETS: "
                       "der Effekt, SEL: sein Filter)."],
        ["2", k("ENV"), "Hüllkurve, Filter (PRESETS: Filtertyp), Filter-Hüllkurve."],
        ["3", k("LFO"), "Typ und drei Regler, Seite 2 die übrigen zwei."],
        ["4", k("ARP"), "Spieler: Arp, Strum, Hold oder Random. Halte Tasten, und der Spieler spielt sie."],
    ]),
    "<p>Alle Menüs bleiben an ihrer ersten und letzten Seite stehen, und kein Wert springt von hinten nach vorn. "
    "Hältst du eine Menütaste eine Sekunde, erklärt eine Karte, was sie hier tut.</p>",
)

# 8 glo -----------------------------------------------------------------------------------------
section("08", "mischen und mehr",
    fig(panel(hi={"GLO", "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8"}, marks={"GLO": 1, "b1": 2, "b7": 3},
              title="Mixer"), "GLO › Mix"),
    table([
        ["1", k("GLO"), "Der Mixer: T1–T6, FX1, FX2 mit Pegel, Pan und Sends."],
        ["2", "schwarz 1–6", "Tippen: stumm. Halten: solo, solange du hältst. Zweimal tippen: solo bleibt."],
        ["3", "schwarz 7–8", "FX1 und FX2 wählen (ohne Stummschaltung)."],
    ]),
    "<p>SELECT blättert durch die GLO-Seiten:</p>",
    table([
        ["Mix", "Pegel, Pan, Sends je Spur."],
        ["Master EQ · color · out", "Klang des ganzen Mixes, „out“: Pump (die Mischung duckt sich zur Kick)."],
        ["Master LFO", "Ein gemeinsamer LFO. Schwarze Tasten 1–6: die Spuren, die er bewegt."],
        ["Tuning", "Jede Note der Oktave um ±50 Cent verstimmen."],
        ["Metronome", "10 Klänge (auch ein leiser Kick), Klick aus / bei Aufnahme / immer, Einzählen."],
        ["Tempo", "KNOB 1: BPM in ganzen Schritten, 40–220."],
        ["Setup", "SEL-Liste: Helligkeit, Bend-Tiefe und -Tempo, MIDI, Bluetooth, Licht, Thema."],
    ]),
)

# 9 songs ---------------------------------------------------------------------------------------
section("09", "songs",
    fig(panel(hi={"SAVE", "KNOB1", "KNOB2", "SEL"}, marks={"SAVE": 1, "KNOB1": 2, "KNOB2": 3, "SEL": 4}, crop=RIGHT,
              title="Songs"), "SAVE › songs"),
    table([
        ["1", k("SAVE"), "Speichert den offenen Song und öffnet <b>Songs</b>."],
        ["2", "KNOB 1 · DO", "Die Aktion: laden, speichern unter, neuer Song, Zufalls-Presets, alle Noten aus."],
        ["3", "KNOB 2 · SONG", "Der Song-Platz (drei Plätze)."],
        ["4", k("SEL"), "Ausführen."],
    ]),
    "<p>The Teyp Suite speichert von selbst, 1,5 Sekunden nach der letzten Änderung. Beim Einschalten öffnet sich der zuletzt "
    "gespeicherte oder geladene Song. Halte SAVE auf einer Klangseite und drücke eine weiße Taste: Der Sound wird "
    "zum eigenen Preset.</p>",
)

# 10 lichter ------------------------------------------------------------------------------------
section("10", "lichter",
    fig(panel(hi={"EDIT", "HOME", "SEL"}, crop=RIGHT, title="Lichter"), "nur, was gerade zählt, leuchtet"),
    "<p>Es leuchtet die Taste des offenen Menüs, dazu HOME und SEL, wenn SEL hier etwas tut. PLAY, REC und SEQ "
    "zeigen ihren Zustand. Die Helligkeit des Displays stellst du unter GLO › Setup › BRIGHTNESS ein (10–100 %).</p>",
)

# 11 kurzreferenz -------------------------------------------------------------------------------
section("11", "auf einen blick",
    table([
        [k("ALGORITHM"), "Tape T1–T6 wählen"],
        [k("SELECT"), "Seite wechseln"],
        [k("OCT±") + " ×2", "Oktave"],
        [k("OCT±") + " halten", "Pitch Bend"],
        [k("REC") + ", " + k("PLAY"), "Einzählen, Aufnahme"],
        [k("PLAY") + " ×2", "Von vorn"],
        [k("HOME") + " + " + k("REC") + " / " + k("PLAY"), "Undo / Redo"],
        [k("SEQ") + ", weiß 1–9", "Tape-Werkzeuge"],
        [k("HOME") + " + Werkzeug", "Auf allen Spuren"],
        [k("SAVE"), "Speichern, Songs"],
        [k("GLO") + " › Tempo", "BPM"],
        ["Menütaste halten", "Hilfekarte"],
    ], ["drücken", "ergebnis"]),
    "<h3>technische daten</h3>",
    table([
        ["Tapes", "6 Spuren, 256 Takte, bis zu 4096 Noten- und Reglerereignisse"],
        ["Klangerzeuger", "12: knit, rayon, jacquard, bellows, cane, voile, sample, slice, kit, midi, acid, fm6"],
        ["Stimmen", "16 Synth-Stimmen, dazu die Kits"],
        ["Effekte", "Character je Spur, FX I (Delay u. a.), FX II (Hall u. a.), Master EQ, Color, Pump"],
        ["Speicher", "3 Songs, 16 eigene Presets, 8 eigene Kits"],
        ["Gerät", "464 KB RAM, 1 MB Flash"],
    ]),
)


CSS = """
:root{--ink:#1d1d1f;--hi:#ff5a1f;--soft:#f3f3f5;--line:#d9d9de;--paper:#fff}
@media (prefers-color-scheme: dark){:root:not([data-theme=light]){--paper:#fff}}
*{box-sizing:border-box}
html{background:var(--paper)}
body{margin:0;color:var(--ink);background:var(--paper);font:16px/1.55 "Helvetica Neue",Helvetica,Arial,sans-serif;
     -webkit-font-smoothing:antialiased}
header.cover{min-height:92vh;display:flex;flex-direction:column;justify-content:space-between;padding:48px 6vw}
.cover h1{font-size:clamp(64px,13vw,168px);font-weight:700;letter-spacing:-.04em;line-height:.9;margin:0}
.cover .sub{font-size:20px;max-width:560px}
.cover .ver{font-size:13px;letter-spacing:.12em;text-transform:uppercase}
nav{border-top:2px solid var(--ink);border-bottom:2px solid var(--ink);padding:14px 6vw;display:flex;flex-wrap:wrap;
    gap:6px 22px;position:sticky;top:0;background:var(--paper);z-index:2;font-size:14px}
nav a{color:var(--ink);text-decoration:none}nav a:hover{color:var(--hi)}
nav b{font-weight:700;margin-right:4px}
main{max-width:1080px;margin:0 auto;padding:0 6vw 120px}
section{scroll-margin-top:110px;display:grid;grid-template-columns:120px 1fr;gap:0 32px;padding:72px 0 24px;border-bottom:1px solid var(--line)}
section .no{font-size:15px;font-weight:700;padding-top:10px}
section h2{font-size:44px;line-height:1;letter-spacing:-.02em;margin:0 0 28px;font-weight:700}
section h3{font-size:15px;text-transform:uppercase;letter-spacing:.1em;margin:36px 0 10px}
.lead{font-size:22px;line-height:1.4;max-width:720px}
figure{margin:28px 0 22px}
figure svg.fig{width:100%;height:auto;display:block}
figcaption{font-size:13px;letter-spacing:.08em;text-transform:uppercase;margin-top:8px;color:#6b6b72}
svg .lab{font:600 17px "Helvetica Neue",Arial,sans-serif;fill:var(--ink);letter-spacing:.04em}
svg .btn{font:700 14px "Helvetica Neue",Arial,sans-serif;fill:var(--ink)}
svg .on{fill:var(--hi)} svg .btn.on{fill:#fff}
svg .num{font:700 17px "Helvetica Neue",Arial,sans-serif;fill:#fff}
svg .scr{font:600 22px "Courier New",monospace;fill:var(--ink)}
table{border-collapse:collapse;width:100%;margin:12px 0 18px;font-size:15px}
th{text-align:left;font-size:12px;letter-spacing:.1em;text-transform:uppercase;border-bottom:2px solid var(--ink);padding:8px 10px 6px 0}
td{border-bottom:1px solid var(--line);padding:9px 12px 9px 0;vertical-align:top}
td:first-child{white-space:nowrap;font-weight:700}
.k{display:inline-block;border:1.5px solid var(--ink);border-radius:6px;padding:0 6px;font-size:12px;font-weight:700;
   letter-spacing:.06em;line-height:20px;white-space:nowrap}
ol.steps{counter-reset:s;list-style:none;padding:0;margin:18px 0}
ol.steps li{counter-increment:s;position:relative;padding:6px 0 10px 46px;border-bottom:1px solid var(--line)}
ol.steps li::before{content:counter(s);position:absolute;left:0;top:4px;width:28px;height:28px;border-radius:50%;
   background:var(--ink);color:#fff;font-weight:700;font-size:14px;display:flex;align-items:center;justify-content:center}
.tip{border-left:4px solid var(--hi);padding:10px 16px;background:var(--soft)}
footer{max-width:1080px;margin:0 auto;padding:40px 6vw 80px;font-size:13px;color:#6b6b72}
@media (max-width:720px){section{grid-template-columns:1fr}section h2{font-size:34px}td:first-child{white-space:normal}}
@media print{nav{position:static}section{break-inside:avoid-page}header.cover{min-height:auto;padding-bottom:80px}}
"""


def build():
    nav = "".join(f'<a href="#s{n}"><b>{n}</b>{t}</a>' for n, t, _ in SECTIONS)
    body = "".join(f'<section id="s{n}"><div class="no">{n}</div><div><h2>{t}</h2>{b}</div></section>'
                   for n, t, b in SECTIONS)
    cover = panel(hi={"HOME", "PLAY", "REC", "SEQ"}, title="The Teyp Suite")
    page = f"""<!doctype html>
<html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>The Teyp Suite Handbuch</title><style>{CSS}</style></head><body>
<header class="cover"><div class="ver">handbuch · firmware 2026-11</div>
<h1>teyp</h1>
<div style="max-width:880px">{cover}</div>
<p class="sub">Ein Synthesizer mit Tonband: sechs Spuren, 256 Takte, zwölf Klangerzeuger.</p></header>
<nav>{nav}</nav>
<main>{body}</main>
<footer>The Teyp Suite läuft auf dem FM-1. Die Zeichnungen zeigen das Bedienfeld schematisch, Orange markiert die Elemente des
Abschnitts.</footer>
</body></html>"""
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(page)
    print("geschrieben:", OUT, len(page), "Byte")


if __name__ == "__main__":
    build()
