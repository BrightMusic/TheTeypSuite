import sys, os
sys.path.insert(0, os.path.expanduser("~/work"))
from tlib import *
from reportlab.platypus import BaseDocTemplate, PageTemplate, Frame, PageBreak, NextPageTemplate, Spacer, KeepTogether
from reportlab.lib.colors import HexColor

VER = "ver 1.0"
CH = []          # (num, title, [(sub, title)])
cur = {"ch": ""}

def chapter(num, title, lead, subs):
    CH.append((num, title, subs))
    out = [NextPageTemplate("body"), PageBreak(), ChapterHead(num, title)]
    if lead:
        out.append(P(lead, "lead"))
    out[2].ch = f"(({num})) {title}"
    return out

story = []
# =============================================================== cover
def cover(c, doc):
    c.saveState()
    c.setFillColor(INK); c.setFont("LK", 92); c.drawString(ML - 4, H - 150, "tapey")
    c.setFont("LL", 15); c.drawString(ML, H - 182, "event-tape groovebox")
    c.drawString(ML, H - 200, "für das m-vave fm-1")
    c.setFont("LB", 15); c.drawString(W - MR - 150, H - 182, "bedienungs-")
    c.drawString(W - MR - 150, H - 200, "anleitung")
    c.setFont("M", 8.5); c.setFillColor(GREY); c.drawString(W - MR - 150, H - 220, VER + " · 11/2026")
    c.setFillColor(ACC); c.setFont("M", 8.5); c.drawString(ML, H - 220, "((6 spuren · 256 takte · ein tape))")
    s = (W - ML - MR) / 1000.0
    draw_panel(c, ML, 205, s, screen="tape_play.png", lit=("PLAY",), lw=1.0)
    # the tape: six lanes across the foot of the page
    y = 70
    for i in range(6):
        c.setFillColor(TRK[i])
        import random
        random.seed(i * 7 + 3)
        x = ML
        while x < W - MR - 10:
            w = random.choice([8, 14, 22, 30, 46])
            if random.random() < 0.72:
                c.rect(x, y + (5 - i) * 13, min(w, W - MR - x), 7, stroke=0, fill=1)
            x += w + random.choice([2, 4, 6])
    c.setStrokeColor(INK); c.setLineWidth(1.4); c.line(ML + 300, 60, ML + 300, 70 + 6 * 13 + 4)
    c.setFillColor(INK); c.setFont("M", 6.5)
    c.drawString(ML, 44, "inoffizielle firmware · basiert auf loom-8 von charles vestal · nicht verbunden mit teenage engineering oder m-vave")
    c.restoreState()

def body_page(c, doc):
    c.saveState()
    c.setFont("M", 6.6); c.setFillColor(GREY)
    c.drawString(ML, H - 34, "tapey · bedienungsanleitung")
    c.drawRightString(W - MR, H - 34, cur["ch"])
    c.setStrokeColor(LGREY); c.setLineWidth(0.5); c.line(ML, H - 41, W - MR, H - 41)
    c.drawString(ML, 30, VER)
    c.setFillColor(INK); c.setFont("MB", 7.5); c.drawRightString(W - MR, 30, f"{doc.page:02d}")
    c.restoreState()

class Mark(Flowable):
    def __init__(self, t): super().__init__(); self.t = t
    def wrap(self, aw, ah): return 0, 0
    def draw(self): cur["ch"] = self.t

# =============================================================== notice
story += [Spacer(1, 1), NextPageTemplate("wide"), PageBreak()]
def notice():
    out = [Mark(""), P(A("((0))"), ps("n0", fontName="M", fontSize=11, spaceAfter=4)),
           P("hinweis. bitte zuerst lesen.", ps("nh", fontName="LK", fontSize=26, leading=30, spaceAfter=18))]
    items = [
        ("inoffizielle firmware", "tapey ist eine freie firmware für das m-vave fm-1. sie ersetzt die originale "
         "firmware des geräts. installieren und benutzen geschieht auf eigene gefahr. der web-installer kann die "
         "firmware von m-vave jederzeit zurückspielen, und ein fm-1, das wiederholt abstürzt, startet in einem "
         "abgesicherten modus – festfahren ist also schwer."),
        ("vorher sichern", "songs, eigene presets und samples lassen sich über die backup-seite auf einen computer "
         "sichern und zurückspielen. vor einem update immer sichern."),
        ("herkunft", "tapey ist loom-8 von charles vestal, umgebaut zu einem op-1-artigen tape-workflow. es baut auf "
         "fm1-base und felucca-bsp auf (felucca von leo kuroshita, hügelton instruments). die arbeitsweise verdankt "
         "viel dem op-1 von teenage engineering; tapey ist weder mit teenage engineering noch mit m-vave verbunden."),
        ("lizenz", "die firmware als ganzes steht unter der gpl-3.0 (wegen der acid-engine und der 909-modelle); "
         "die meisten einzelnen dateien unter der mpl-2.0. eine vollständige liste der quellen steht in kapitel 16."),
        ("lautstärke", "kopfhörer erst aufsetzen, nachdem MASTER leise gedreht ist. presets, resonante filter und "
         "die verzerrer können sehr laut werden."),
    ]
    rows = [[P(t, "cellb"), P(d, "cell")] for t, d in items]
    t = Table(rows, colWidths=[150, W - ML - MR - 150])
    t.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "TOP"), ("LEFTPADDING", (0, 0), (-1, -1), 0),
                           ("TOPPADDING", (0, 0), (-1, -1), 8), ("BOTTOMPADDING", (0, 0), (-1, -1), 10),
                           ("LINEABOVE", (0, 0), (-1, -1), 0.5, LGREY)]))
    out += [t, Spacer(1, 26),
            P("was du brauchst", ps("wb", fontName="LK", fontSize=18, leading=22, spaceAfter=4)),
            P("prüfe, ob alles da ist, bevor du loslegst.", "small"), Spacer(1, 10)]
    def kit(c, aw, h):
        items = [("m-vave fm-1", "panel"), ("usb-c-kabel", "cable"), ("chrome oder edge", "browser"),
                 ("kopfhörer oder boxen", "phones")]
        cw = aw / 4.0
        for i, (lab, kind) in enumerate(items):
            x = i * cw; cx = x + cw / 2
            c.setStrokeColor(INK); c.setLineWidth(1)
            if kind == "panel":
                draw_panel(c, x + 8, 34, (cw - 16) / 1000.0, lw=0.6, labels=False)
            elif kind == "cable":
                p = c.beginPath(); p.moveTo(cx - 40, 50); p.curveTo(cx - 10, 110, cx + 10, 20, cx + 40, 80)
                c.drawPath(p); c.roundRect(cx - 48, 44, 14, 9, 2); c.roundRect(cx + 34, 78, 14, 9, 2)
            elif kind == "browser":
                c.roundRect(cx - 45, 40, 90, 64, 5); c.line(cx - 45, 92, cx + 45, 92)
                for k in range(3): c.circle(cx - 38 + k * 7, 98, 1.8)
                c.setFillColor(ACC); c.rect(cx - 30, 60, 60, 6, stroke=0, fill=1)
            else:
                p = c.beginPath(); p.moveTo(cx - 32, 58); p.curveTo(cx - 32, 118, cx + 32, 118, cx + 32, 58)
                c.drawPath(p); c.roundRect(cx - 40, 40, 16, 28, 5); c.roundRect(cx + 24, 40, 16, 28, 5)
            c.setFillColor(INK); c.setFont("LB", 8.6); c.drawCentredString(cx, 16, lab)
    out.append(Drawing(130, kit))
    return out
story += notice()

# =============================================================== index
story += [PageBreak()]
INDEX_AT = len(story)
story.append(Spacer(1, 1))   # placeholder, replaced below

# =============================================================== 1 hardware
story += chapter(1, "hardware-überblick",
    "das fm-1 hat vier drehregler links, ein quadratisches farbdisplay, vier knobs, zwölf tasten und eine tastatur "
    "mit 27 tasten. tapey gibt jedem bedienelement eine feste aufgabe – die zwei zeilen unten im display sagen "
    "immer, was es auf der aktuellen seite tut.",
    [("1.1", "bedienelemente"), ("1.2", "anschlüsse")])
def panel_fig(c, aw, h):
    s = aw / 1160.0
    ox, oy = 80 * s, 70 * s
    X, Y, pitch, kw = draw_panel(c, ox, oy, s, screen="tape.png")
    T = lambda x, y: (X(x), Y(y))
    cs = [(1, (105, 76), (105, -46)), (2, (215, 76), (215, -46)), (5, (418, 44), (418, -46)),
          (6, (766, 78), (766, -46)), (3, (81, 205), (-50, 205)), (4, (196, 225), (-50, 262)),
          (9, (72, 287), (-50, 320)), (7, (968, 198), (1046, 198)), (8, (968, 260), (1046, 260)),
          (10, (964, 400), (1046, 400)), (11, (964, 530), (1046, 530))]
    for n, a, b in cs:
        callout(c, n, *T(*a), *T(*b))
    c.setStrokeColor(ACC); c.setLineWidth(0.7)
    c.line(X(610), Y(66), X(922), Y(66)); c.line(X(610), Y(66), X(610), Y(72)); c.line(X(922), Y(66), X(922), Y(72))
story += [Drawing(272, panel_fig)]
story += section("1.1", "bedienelemente", table([
    ["nr", "name", "funktion"],
    ["1", "MASTER", "gesamtlautstärke (kopfhörer, line, usb-audio – je nach einstellung)."],
    ["2", "SELECT", "blättert durch die seiten des gedrückten bereichs; bleibt auf der ersten und letzten seite "
                    "stehen. mit " + K("HOME") + " gehalten: tempo in ganzen bpm."],
    ["3", "PRESETS", "der nächste sound (oder das nächste element der seite: filtertyp, effekt, drum-key)."],
    ["4", "ALGORITHM", "wählt die spur: T1 bis T6. auf der mix-seite zusätzlich FX I und FX II."],
    ["5", "display", "240 × 240 pixel. oben die kopfzeile, unten die vier knob-werte und zwei hinweiszeilen."],
    ["6", "KNOB 1–4", "die vier werte am unteren displayrand. auf dem tape: HEAD, IN, OUT, ZOOM."],
    ["7", "obere reihe", K("FX") + " " + K("SEL") + " " + K("ENV") + " " + K("LFO") + " " + K("EDIT") + " " + K("GLO") + " – die seiten des sounds und die globalen seiten."],
    ["8", "untere reihe", K("HOME") + " " + K("SAVE") + " " + K("ARP") + " " + K("SEQ") + " " + K("PLAY") + " " + K("REC") + " – tape, songs, player, werkzeuge, transport."],
    ["9", "OCT− / OCT+", "zweimal tippen: oktave der tastatur. halten: pitch bend."],
    ["10", "schwarze tasten", "1 bis 11. spielen noten; auf dem tape mit werkzeugen: stumm / solo für T1–T6; "
                              "auf einer kit-spur die elf drum-sounds."],
    ["11", "weiße tasten", "1 bis 16, von F3 bis G5. spielen noten; mit " + K("SEQ") + " die tape-werkzeuge."],
], [24, 78, BW - 102]))
story += section("1.2", "anschlüsse", table([
    ["anschluss", "wofür"],
    ["usb-c", "strom, midi (gerät und host), 10-kanal-usb-audio zum computer (44,1 khz: master auf 1/2, "
              "spuren auf 3–10), backup, bildschirm-spiegelung und firmware-update."],
    ["3,5 mm audio", "kopfhörer oder line-ausgang."],
    ["trs-midi", "midi in und out über klinke."],
    ["bluetooth", "midi mit einem computer, und audio zu bluetooth-kopfhörern (GLO › Setup › SEL)."],
], [90, BW - 90], bold_first=True))

# =============================================================== 2 install / power
story += chapter(2, "installieren & einschalten", None, [("2.1", "firmware aufspielen"), ("2.2", "ohne fm-1 ausprobieren"), ("2.3", "einschalten")])
story += section("2.1", "firmware aufspielen",
    P("schließe das fm-1 per usb an einen computer an und öffne den web-installer in chrome oder edge. "
      "spiele die datei " + A("<b>thetapesuite.fwsc</b>") + " auf (sie liegt im build-ordner von tapey). "
      "nach dem schreiben der firmware legt der installer noch die ressourcen dazu: die 909-becken und die "
      "große schrift."),
    Note("der installer kann jederzeit die originale m-vave-firmware zurückspielen. songs und presets "
         "vorher über die backup-seite sichern.", "wichtig"))
story += section("2.2", "ohne fm-1 ausprobieren",
    P("tapey läuft auch im browser: " + A("<b>Allegro Suite-im-Browser.bat</b>") + " im projektordner startet den emulator. "
      "die tastatur des computers wird zum fm-1:"),
    table([["computer", "fm-1"],
           ["Q W E R T Y U I", "weiße tasten 1–8"], ["A S D F G H J K", "weiße tasten 9–16"],
           ["1 … 0, −", "schwarze tasten"], ["leertaste / enter", K("PLAY") + " / " + K("REC")],
           ["esc (halten)", K("HOME")], ["/ (halten)", K("SEQ")], ["z / x", "oktave runter / hoch"],
           ["pfeil hoch / runter", "SELECT drehen"]], [120, BW - 120]))
story += section("2.3", "einschalten",
    P("beim einschalten öffnet tapey den song, der zuletzt gespeichert oder geladen wurde, auf der tape-seite. "
      "es gibt nichts zu laden und nichts zu speichern: tapey speichert selbst (kapitel 13)."),
    P("stürzt das fm-1 mehrmals hintereinander ab, startet es im abgesicherten modus. von dort kannst du über den "
      "installer eine andere firmware aufspielen."))

# =============================================================== 3 screen
story += chapter(3, "display",
    "jede seite ist gleich aufgebaut. oben steht, wo du bist, in der mitte das bild der seite, unten was die "
    "knobs und tasten gerade tun.",
    [("3.1", "aufbau einer seite"), ("3.2", "die tape-seite"), ("3.3", "meldungen und hilfe"), ("3.4", "farben"), ("3.5", "die lichter")])
story += section("3.1", "aufbau einer seite",
    ScreenMap("filter.png", [(1, 0, 24, "kopfzeile"), (2, 24, 144, "hauptbereich"), (3, 144, 158, "tag-zeile"),
                             (4, 158, 208, "knob-leiste"), (5, 208, 240, "hinweise")], size=190),
    Spacer(1, 8),
    table([["nr", "bereich", "zeigt"],
           ["1", "kopfzeile", "die taste der seite, ihr name, der takt (B1), das tempo und die batterie. beim aufnehmen "
                              "ein roter punkt. auf der tape-seite steht hier die cpu-auslastung."],
           ["2", "hauptbereich", "das bild der seite: hüllkurve, filterkurve, effekt, tape …"],
           ["3", "tag-zeile", "spur und engine (»T3 rayon«), rechts die punkte der seiten."],
           ["4", "knob-leiste", "name, wert und balken der vier knobs, in der farbe der spur. der zuletzt "
                                "gedrehte knob leuchtet hell."],
           ["5", "hinweise", "was SELECT, ALGORITHM, PRESETS, " + K("SEL") + " und die tasten hier tun."]],
          [24, 74, BW - 98]))
story += section("3.2", "die tape-seite",
    P("die startseite. sechs bahnen, eine pro spur, über einem fenster aus takten. noten sind striche: die höhe ist die "
      "tonhöhe, die länge die dauer. jede bahn spannt sich über ihre eigenen noten – die tiefste note liegt unten, "
      "die höchste oben. schnitte erscheinen als marken auf den taktstrichen, der loop als hellere fläche, der "
      "playhead als linie (rot während der aufnahme)."),
    ScreenMap("tape_loop.png", [(1, 0, 22, "cpu, tempo, batterie"), (2, 22, 34, "taktnummern"),
                                (3, 34, 124, "bahnen T1–T6"), (4, 124, 136, "füllstand des tapes"),
                                (5, 136, 150, "spur › loop"), (6, 150, 205, "HEAD · IN · OUT · ZOOM")], size=190),
    Spacer(1, 6),
    P("beim abspielen läuft der playhead bis zur bildmitte; danach bleibt er stehen und das tape zieht unter ihm "
      "durch. knob-bewegungen auf dem tape erscheinen als blasse punkte, ihre höhe ist der wert."))
story += section("3.3", "meldungen und hilfe",
    P("kurze meldungen überdecken kurz die kopfzeile: " + A("i") + " ist eine info, " + A("✓") + " heißt erledigt, "
      "ein pfeil ist ein undo. ein " + A("?") + " auf rot ist eine frage – " + K("SEL") + " heißt ja, " + K("HOME") +
      " heißt nein. ein " + A("!") + " sagt, warum etwas nicht ging."),
    P("halte eine taste eine sekunde lang: eine karte erklärt sie. loslassen ändert nichts."),
    Screens([("card.png", "GLO eine sekunde gehalten: die karte erklärt die mix-seite"),
             ("songs.png", "eine aktion auf der songs-seite (SAVE)")]))
def swatches(c, aw, h):
    names = ["pink", "türkis", "gelb", "blau", "orange", "grün"]
    cw = aw / 6.0
    for i in range(6):
        c.setFillColor(TRK[i]); c.roundRect(i * cw, 18, cw - 8, 22, 4, stroke=0, fill=1)
        c.setFillColor(INK); c.setFont("BB", 9); c.drawString(i * cw + 2, 6, f"T{i + 1}")
        c.setFont("L", 7.5); c.setFillColor(GREY); c.drawString(i * cw + 18, 6, names[i])
story += section("3.4", "farben",
    P("jede spur hat in jedem theme ihre eigene farbe. was gerade klingt, leuchtet in voller farbe; der rest ist "
      "gedimmt. weiße (oder cremefarbene) rahmen zeigen, was du gerade anfasst. " + A("rot") +
      " gibt es nur für die aufnahme. so sieht das theme b/w aus:"),
    Drawing(46, swatches), Spacer(1, 6),
    P("es gibt drei themes – <b>b/w</b> (schwarz, weiß, rot), <b>tape deck</b> (warmes braunschwarz mit creme) und "
      "<b>blueprint</b> (tiefes blau mit weißen linien). wählen mit KNOB 4 (THEME) auf GLO › Setup. die helligkeit "
      "stellst du in GLO › Setup › " + K("SEL") + " › BRIGHTNESS ein (10–100 %)."),
    P("innerhalb einer spur bekommt jedes instrument einen eigenen ton der spurfarbe – so sieht man auf dem tape, "
      "wo der sound wechselt (kapitel 8.6)."))
story += section("3.5", "die lichter",
    P(K("PLAY") + " leuchtet grün beim abspielen und rot bei der aufnahme. " + K("REC") + " leuchtet, solange "
      "aufgenommen wird oder die aufnahme scharf ist, " + K("SEQ") + " solange die werkzeuge an sind. sonst leuchten nur die tasten, die auf der seite etwas tun: "
      "die taste der seite, " + K("HOME") + " und " + K("SEL") + ", wo es eine liste oder aktion gibt. mit "
      "LIGHTS auf GLO › Setup leuchten auch die übrigen tasten schwach."))

# =============================================================== 4 buttons & combos
story += chapter(4, "tasten & kombinationen",
    "jede taste öffnet ihren bereich; SELECT blättert darin. halten verbindet tasten zu kombinationen.",
    [("4.1", "die tasten"), ("4.2", "kombinationen")])
story += section("4.1", "die tasten", table([
    ["taste", "öffnet / tut"],
    [K("HOME"), "die tape-seite, die startseite. als umschalttaste gehalten: tempo, undo take, werkzeuge auf allen spuren. bei fragen: nein."],
    [K("SEQ"), "schaltet die tape-werkzeuge auf die weißen tasten (kapitel 9). nochmal tippen: aus."],
    [K("PLAY"), "start und stopp. zweimal schnell: vom anfang (oder loop-anfang)."],
    [K("REC"), "aufnahme: mit PLAY starten, tippen zum ein- und ausstanzen, halten für die einstellungen."],
    [K("EDIT"), "Sound (engine, preset, zufall) → Engine → Play → Play 2 → Sub."],
    [K("ENV"), "hüllkurve → filter → filterhüllkurve."],
    [K("FX"), "character (der effekt der spur) → sends → FX I → FX II."],
    [K("LFO"), "der lfo der spur, zwei seiten."],
    [K("ARP"), "player: arp, strum, hold, random."],
    [K("GLO"), "mix → master eq → master color → master out → lfo (global) → tuning → metronome → setup."],
    [K("SAVE"), "speichert sofort und öffnet die songs-seite."],
    [K("SEL"), "führt die aktion der seite aus oder öffnet ihre liste. bei fragen: ja."],
    [K("OCT−") + " " + K("OCT+"), "zweimal tippen: oktave (pro spur gespeichert). halten: pitch bend."],
], [80, BW - 80], bold_first=False))
story += section("4.2", "kombinationen", table([
    ["kombination", "ergebnis"],
    [K("REC") + " + " + K("PLAY"), "aufnahme auf der gewählten spur, nach dem einzähler."],
    [K("PLAY") + " " + K("PLAY"), "zweimal schnell: zurück zum anfang bzw. loop-anfang – ob es läuft oder nicht."],
    [K("HOME") + " + " + K("REC"), "UNDO TAKE: die letzte aufnahme ist weg."],
    [K("HOME") + " + SELECT", "tempo in ganzen bpm."],
    [K("SEQ") + " , " + W_("1–9"), "tape-werkzeug: lift, drop, split, join, erase, loop, to start, insert, memo."],
    [K("HOME") + " + werkzeug", "das werkzeug auf allen spuren zugleich."],
    [K("SEQ") + " , " + B_("1–6"), "spur stumm (tippen) oder solo (zweimal tippen, halten)."],
    [K("REC") + " halten (gestoppt)", "KNOB 1 klick, KNOB 2 einzähler."],
    [K("SAVE") + " + " + W_("1–3"), "song in diesen platz speichern."],
    [K("SAVE") + " + " + W_("1–16"), "auf einer sound-seite: den sound als user-preset ablegen."],
    [K("OCT+") + " halten", "pitch bend nach oben; loslassen federt zurück. wird mit aufgenommen."],
    ["taste 1 s halten", "eine karte erklärt die taste."],
], [130, BW - 130], bold_first=False))

# =============================================================== 5 conventions
story += chapter(5, "konventionen",
    "so liest du diese anleitung.", [])
story += [table([
    ["schreibweise", "bedeutung"],
    [K("PLAY"), "eine taste auf dem fm-1."],
    [K("HOME") + " + " + K("REC"), "die erste taste halten und die zweite drücken."],
    [K("SEQ") + " , " + W_(1), "erst die eine, dann die andere taste antippen."],
    [W_(3), "die dritte weiße taste von links. es gibt 16 weiße (F3 bis G5)."],
    [B_(2), "die zweite schwarze taste von links. es gibt 11 schwarze."],
    ["SELECT, KNOB 2", "einen drehregler drehen."],
    ["GLO › Setup", "die taste GLO drücken, mit SELECT zur seite Setup blättern."],
    ["T1 … T6", "die sechs spuren des tapes."],
    ["takt, bar", "alle positionen auf dem tape sind takte; der playhead, der loop und jeder schnitt sitzen auf taktstrichen."],
], [110, BW - 110], bold_first=False)]

# =============================================================== 6 workflow
story += chapter(6, "workflow: das tape",
    "tapey hat keine patterns. du spielst auf ein langes tape mit sechs spuren und bearbeitest es, indem du es "
    "schneidest: ein stück abheben, woanders ablegen, teilen, verbinden, löschen. wie am op-1 – nur dass jeder "
    "schnitt auf einem taktstrich sitzt und alles im takt bleibt.",
    [("6.1", "noten statt audio"), ("6.2", "stücke, schnitte, clipboard"), ("6.3", "begriffe"), ("6.4", "grenzen")])
def tape_fig(c, aw, h):
    bars = 16; lane = 15; top = h - 26; x0 = 22; bw = (aw - x0 - 4) / bars
    c.setFont("M", 6.4); c.setFillColor(GREY)
    for b in range(bars):
        c.drawString(x0 + b * bw + 2, top + 6, str(b + 1))
    # loop 5-8
    c.setFillColor(HexColor("#fde3d6")); c.rect(x0 + 4 * bw, top - 6 * lane - 4, 4 * bw, 6 * lane + 4, stroke=0, fill=1)
    c.setStrokeColor(LGREY); c.setLineWidth(0.4)
    for b in range(bars + 1):
        c.line(x0 + b * bw, top + 2, x0 + b * bw, top - 6 * lane - 4)
    import random
    random.seed(4)
    for t in range(6):
        y = top - (t + 1) * lane
        c.setFillColor(INK); c.setFont("BB", 7); c.drawString(0, y + 3, f"T{t + 1}")
        c.setFillColor(TRK[t])
        last = [12, 16, 14, 10, 6, 0][t]
        for b in range(last):
            for k in range(random.choice([1, 2, 2, 3, 4])):
                xs = x0 + b * bw + random.random() * bw * 0.7
                c.rect(xs, y + 2 + random.random() * 7, random.choice([4, 6, 10, 16]), 2.6, stroke=0, fill=1)
    # cuts on T2 at 5 and 9
    c.setStrokeColor(INK); c.setLineWidth(1.4)
    for b in (5, 9):
        x = x0 + (b - 1) * bw; y = top - 2 * lane
        c.line(x, y, x, y + lane - 1)
    # the piece bracket on T2
    y = top - 2 * lane - 6
    c.setStrokeColor(ACC); c.setLineWidth(0.8)
    c.line(x0 + 4 * bw + 1, y, x0 + 8 * bw - 1, y)
    # playhead at bar 6.4
    xp = x0 + 5.4 * bw
    c.setStrokeColor(INK); c.setLineWidth(1.2); c.line(xp, top + 2, xp, top - 6 * lane - 6)
    c.setFillColor(INK); c.circle(xp, top + 2, 2.2, stroke=0, fill=1)
    # labels
    yl = top - 6 * lane - 22
    def lab(x, txt, n):
        c.setFillColor(ACC); c.circle(x, yl, 6, stroke=0, fill=1)
        c.setFillColor(HexColor("#ffffff")); c.setFont("MB", 6.6); c.drawCentredString(x, yl - 2.3, str(n))
        c.setFillColor(INK); c.setFont("LB", 8); c.drawString(x + 9, yl - 3, txt)
    lab(x0 + 2, "taktstriche", 1); lab(x0 + 3.6 * bw, "loop (takte 5–8)", 2); lab(x0 + 7.6 * bw, "playhead", 3)
    lab(x0 + 10.2 * bw, "schnitt", 4); lab(x0 + 12.4 * bw, "stück", 5)
    c.setStrokeColor(ACC); c.setLineWidth(0.5)
    c.line(x0 + 10.2 * bw, yl + 6, x0 + 8 * bw, top - 2 * lane + 2)
    c.line(x0 + 12.4 * bw, yl + 6, x0 + 6.5 * bw, y)
story += [Drawing(150, tape_fig)]
story += section("6.1", "noten statt audio",
    P("ein audio-tape passt nicht ins fm-1: eine sekunde mit vier spuren bräuchte rund 350 kb, und der chip hat 512 kb ram. "
      "also hält das tape fest, " + A("was du gespielt hast") + ": jede note und jeden drum-schlag als ereignis – wann, "
      "wie lang, welche taste, wie fest – dazu deine knob-bewegungen und das pitch bend. der sound der spur spielt es "
      "live ab."),
    P("das hat vorteile: änderst du später sound oder preset, folgt die ganze aufnahme. arp, strum und hold spielen "
      "aufgenommene tasten so, wie sie live gespielte spielen würden."))
story += section("6.2", "stücke, schnitte, clipboard",
    P("ein " + A("stück") + " reicht vom schnitt am oder vor dem playhead bis zum nächsten schnitt dieser spur. eine "
      "spur ohne schnitte ist ein einziges stück, von takt 1 bis zu ihrer letzten note. ist der loop an, gilt der loop "
      "als stück."),
    P(A("lift") + " hebt ein stück ins clipboard, " + A("drop") + " legt das clipboard am playhead ab – so oft du willst, "
      "auf jeder spur. das clipboard bleibt erhalten, bis du wieder liftest. jede aufnahme ist ein " + A("overdub") +
      ": was schon auf der spur liegt, bleibt."))
story += section("6.3", "begriffe", table([
    ["wort", "bedeutung"],
    ["tape", "die ganze aufnahme: sechs spuren, 256 takte. jeder song hat ein tape."],
    ["spur", "T1 bis T6, jede mit eigenem sound. T1 ist ab werk ein drum-kit."],
    ["playhead / head", "die abspielposition, in takten (KNOB 1)."],
    ["loop", "takte IN bis OUT (KNOB 2, 3), an oder aus mit dem werkzeug LOOP."],
    ["schnitt", "eine marke auf einem taktstrich einer spur (SPLIT, JOIN)."],
    ["stück", "die strecke zwischen zwei schnitten."],
    ["clipboard", "das zuletzt abgehobene stück, bis zu 1024 ereignisse."],
    ["take", "eine aufnahme von start bis stopp. UNDO TAKE nimmt sie zurück."],
    ["memo", "ein lesezeichen auf einem takt."],
    ["engine", "die art, wie eine spur klang erzeugt: synth, sampler, kit, midi."],
    ["preset", "ein gespeicherter sound einer engine."],
    ["player", "was die tasten mit dem gespielten machen: arp, strum, hold, random."],
], [96, BW - 96]))
story += section("6.4", "grenzen", table([
    ["", ""],
    ["spuren", "6 (T1–T6), jede mit eigenem sound und eigener engine"],
    ["länge", "256 takte (8,5 minuten bei 120 bpm)"],
    ["ereignisse", "4096 auf dem tape (noten und knob-bewegungen, alle spuren); rund 2800 passen beim speichern "
                   "in einen song-platz, darüber meldet tapey MEMORY FULL"],
    ["auflösung", "24 ticks pro sechzehntel (96 pro viertel), ohne quantisierung aufgenommen"],
    ["clipboard", "1024 ereignisse"],
], [96, BW - 96], head=False))

# =============================================================== 7 get started
story += chapter(7, "loslegen",
    "in zehn minuten vom leeren song zu einem loop mit beat, bass und akkorden. zähle die weißen tasten von links "
    "1 bis 16, die schwarzen 1 bis 11.",
    [("7.1", "ein beat"), ("7.2", "ein loop"), ("7.3", "bass und akkorde"), ("7.4", "kopieren und arrangieren"), ("7.5", "den sound bewegen")])
def steps(items):
    out = []
    for i, t in enumerate(items):
        out.append(P(f'<font name="MB" color="#ff4f00" size="8">{i + 1:02d}</font>&#160;&#160;&#160;' + t,
                     ps("st", leftIndent=22, firstLineIndent=-22, spaceAfter=7)))
    return out
story += section("7.1", "ein beat", *steps([
    "drücke " + K("HOME") + " für die tape-seite. drehe ALGORITHM, bis die tag-zeile <b>T1 kit</b> zeigt.",
    "halte " + K("REC") + " und drücke " + K("PLAY") + ". tapey zählt einen takt ein, dann läuft die aufnahme.",
    "spiele auf den schwarzen tasten: " + B_(1) + " ist die kick, " + B_(2) + " die snare, " + B_(3) + " die hihat.",
    K("PLAY") + " stoppt. der playhead springt dorthin zurück, wo du gestartet hast.",
    "nicht gut geworden? " + K("HOME") + " + " + K("REC") + " nimmt den ganzen take zurück.",
]), Screens([("rec_settings.png", "REC gehalten (gestoppt): klick und einzähler"),
             ("recording.png", "aufnahme: der playhead ist rot, noten wachsen beim halten")]))
story += section("7.2", "ein loop", *steps([
    "drehe KNOB 2 (IN) auf 1 und KNOB 3 (OUT) auf 4: der loop umfasst die takte 1 bis 4.",
    "tippe " + K("SEQ") + " – die werkzeuge liegen jetzt auf den weißen tasten – und drücke " + W_(6) + " (LOOP). "
    "tippe " + K("SEQ") + " noch einmal, damit die tasten wieder spielen.",
    K("REC") + " + " + K("PLAY") + ": jede runde legt sich über die vorige. so baust du den beat schicht für schicht.",
]), Note("hältst du schon während des einzählers eine taste, landet die note auf dem ersten schlag des takts."))
story += section("7.3", "bass und akkorde", *steps([
    "ALGORITHM auf T2. PRESETS blättert durch die sounds, bis dir ein bass gefällt.",
    "tippe " + K("OCT−") + " zweimal schnell: die tastatur liegt eine oktave tiefer. tapey merkt sich das für diese spur.",
    K("REC") + " + " + K("PLAY") + " und spiele die basslinie in den loop.",
    "ALGORITHM auf T3, ein pad-preset, und nimm akkorde auf – mehrere tasten gleichzeitig.",
]))
story += section("7.4", "kopieren und arrangieren", *steps([
    "mit loop an: " + K("HOME") + " halten und " + K("SEQ") + " , " + W_(1) + " (LIFT): die takte 1–4 aller spuren "
    "liegen im clipboard (und sind vom tape weg).",
    K("HOME") + " + " + W_(2) + " (DROP) legt sie wieder hin.",
    "KNOB 1 (HEAD) auf takt 5, noch einmal " + K("HOME") + " + DROP: der teil steht jetzt zweimal hintereinander.",
    "auf T3 im zweiten durchgang: SPLIT, ERASE oder einen neuen take, damit die wiederholung anders klingt.",
]), Screens([("tape.png", "acht takte: kit, bass, akkorde, lead"), ("tools.png", "SEQ getippt: die werkzeuge unten im display")]))
story += section("7.5", "den sound bewegen",
    P("während der aufnahme gehen auch die knobs aufs tape. drücke " + K("ENV") + ", blättere mit SELECT zum filter, "
      "starte die aufnahme und drehe KNOB 1 (cutoff). beim abspielen bewegt das tape den knob genau so wieder. "
      "mehr dazu in kapitel 8."))

# =============================================================== 8 record & play
story += chapter(8, "aufnehmen & abspielen", None,
    [("8.1", "transport"), ("8.2", "aufnahme"), ("8.3", "metronom und einzähler"), ("8.4", "knob-bewegungen"),
     ("8.5", "oktave und pitch bend"), ("8.6", "mehrere instrumente pro spur"), ("8.7", "tempo"), ("8.8", "lange noten")])
story += section("8.1", "transport", table([
    ["aktion", "ergebnis"],
    [K("PLAY"), "spielt sofort ab dem playhead. nochmal " + K("PLAY") + " stoppt; der playhead springt an den startpunkt zurück."],
    [K("PLAY") + " 2× schnell", "vom anfang – bzw. vom loop-anfang, wenn der loop an ist."],
    ["KNOB 1 (HEAD)", "playhead in takten. beim abspielen springt er am nächsten taktstrich (der knob zeigt bis dahin »>12«)."],
    [K("SEQ") + " , " + W_(7), "TO START: playhead an den anfang (beim abspielen am nächsten taktstrich)."],
    [K("SEQ") + " , " + W_(9), "MEMO: erst setzen, danach zurück zum lesezeichen."],
], [110, BW - 110], bold_first=False))
story += section("8.2", "aufnahme", table([
    ["aktion", "ergebnis"],
    [K("REC") + " + " + K("PLAY"), "nimmt auf die gewählte spur auf – immer nach dem einzähler (1 oder 2 takte)."],
    [K("REC") + " tippen, gestoppt", "scharf schalten; " + K("PLAY") + " zählt ein und nimmt auf."],
    [K("REC") + " tippen, läuft", "einstanzen; nochmal tippen stanzt aus."],
    [K("REC") + " halten, läuft", "nimmt auf, solange du hältst."],
    [K("HOME") + " + " + K("REC"), "UNDO TAKE: die letzte aufnahme mit ihren knob-bewegungen ist weg."],
], [110, BW - 110], bold_first=False),
    P("noten erscheinen schon beim drücken auf dem tape und wachsen, solange du hältst. mit loop an fügt jede runde "
      "den gleichen takten etwas hinzu; eine taste, die über das loop-ende gehalten wird, endet dort und geht am "
      "loop-anfang weiter."))
story += section("8.3", "metronom und einzähler",
    P("halte " + K("REC") + " im stand: KNOB 1 stellt den klick (aus, bei aufnahme, immer), KNOB 2 den einzähler "
      "(1 oder 2 takte). ausführlicher auf " + A("GLO › Metronome") + ":"),
    table([["knob", "einstellung"],
           ["KNOB 1 SOUND", "zehn klänge: beep, soft kick, wood, click, rim, cowbell, hat, clave, tick, blip – man hört sie beim drehen."],
           ["KNOB 2 CLICK", "off, recording (nur bei aufnahme) oder always."],
           ["KNOB 3 COUNT", "einzähler 1 bar oder 2 bars."]], [90, BW - 90]),
    Note("»soft kick« ist ein tiefes, leises pochen – ein metronom, das im mix kaum stört."))
story += section("8.4", "knob-bewegungen",
    P("während der aufnahme landet jeder knob, den du auf den sound-seiten der gewählten spur drehst (EDIT, ENV, "
      "FX › Character und Sends, LFO, ARP), mit den noten auf dem tape. beim abspielen hält das tape den knob dort; "
      "nach dem stopp kommt der eigene wert des knobs zurück."),
    P("drehst du denselben knob in einem späteren take erneut, überschreibt das seine alten bewegungen – vom ersten "
      "bis zum letzten dreh dieses takes. bewegungen werden mit den noten gelifted, gedroppt, gelöscht und durch "
      "INSERT verschoben."))
story += section("8.5", "oktave und pitch bend", table([
    ["aktion", "ergebnis"],
    [K("OCT−") + " / " + K("OCT+") + " 2× tippen", "die tastatur eine oktave tiefer / höher. jede spur merkt sich ihre oktave."],
    [K("OCT−") + " / " + K("OCT+") + " halten", "biegt die spur nach unten / oben; loslassen biegt zurück. wird aufgenommen und abgespielt."],
    ["GLO › Setup › " + K("SEL"), "BEND DEPTH: 0 bis 100 cent. BEND SPEED: sofort bis 2 s."],
], [130, BW - 130], bold_first=False),
    P("<b>Play 2</b> (unter " + K("EDIT") + ") ist etwas anderes: die oktave des sounds selbst, im preset gespeichert – "
      "bass-presets liegen dort oft eine oder zwei oktaven tiefer."))
story += section("8.6", "mehrere instrumente pro spur",
    P("eine spur muss nicht bei einem sound bleiben. wechselst du zwischen zwei aufnahmen das preset, merkt sich "
      "jede note, mit welchem sound sie gespielt wurde. beim abspielen schaltet das tape sofort auf den damals "
      "gewählten sound – takt 1 klavier, takt 2 orgel, auf derselben spur."),
    P("nimmst du mit einem anderen instrument über bestehende noten auf, verschwinden die noten des alten "
      "instruments dort, wo neue entstehen. mehrstimmigkeit gibt es innerhalb eines instruments. auf dem tape "
      "bekommt jedes instrument einen eigenen ton der spurfarbe."))
story += section("8.7", "tempo",
    P(K("HOME") + " halten und SELECT drehen: das tempo in ganzen bpm. ein externer midi-clock kann das tempo "
      "vorgeben (GLO › Setup, CLOCK)."))
story += section("8.8", "lange noten",
    P("flächen und drones, deren anschlag vor dem startpunkt liegt, werden beim start (und nach sprüngen und am "
      "loop-anfang) mit ihrer velocity und ihrem sound neu angeschlagen und enden so, wie sie aufgenommen wurden."))

# =============================================================== 9 tools
story += chapter(9, "tape-werkzeuge",
    "tippe " + K("SEQ") + ": die weißen tasten werden zu werkzeugen, bis du " + K("SEQ") + " erneut tippst. "
    "hältst du " + K("SEQ") + " und drückst eine taste, gilt das nur für diesen griff.",
    [("9.1", "die werkzeuge"), ("9.2", "alle spuren"), ("9.3", "stumm und solo"), ("9.4", "handgriffe")])
TOOLS = ["lift", "drop", "split", "join", "erase", "loop", "to start", "insert", "memo"]
def tools_fig(c, aw, h):
    s = aw / 1000.0
    wf = {i + 1: HexColor("#ffd9c6") for i in range(9)}
    bf = {i + 1: TRK[i] for i in range(6)}
    X, Y, pitch, kw = draw_panel(c, 0, 26 - 30 * s, s, keys_only=True, white_fill=wf, black_fill=bf)
    x0 = 36 + 12
    for i, t in enumerate(TOOLS):
        cx = X(x0 + i * pitch + pitch / 2)
        c.setFillColor(INK); c.setFont("MB", 7); c.drawCentredString(cx, Y(560), str(i + 1))
        c.setFont("BB", 7.6)
        for j, part in enumerate(t.split(" ")):
            c.drawCentredString(cx, 14 - j * 8 + 0, part)
    for k in range(6):
        a = BLACK_AFTER[k]
        cx = X(x0 + (a + 1) * pitch)
        c.setFillColor(INK); c.setFont("BB", 7.6); c.drawCentredString(cx, Y(372), f"T{k + 1}")
    c.setFillColor(GREY); c.setFont("M", 6.6)
    c.drawString(X(48), Y(340) + 8, "schwarz 1–6 (T1–T6): tippen = stumm · 2× tippen = solo · halten = solo, solange gehalten")
story += [Drawing(162, tools_fig)]
story += section("9.1", "die werkzeuge", table([
    ["taste", "werkzeug", "was es tut"],
    [W_(1), "LIFT", "das stück, in dem der playhead steht (oder den loop), von der gewählten spur ins clipboard."],
    [W_(2), "DROP", "das clipboard am takt des playheads auf die gewählte spur, über das, was dort liegt. beliebig oft, auf jeder spur."],
    [W_(3), "SPLIT", "ein schnitt auf der gewählten spur am taktstrich, der dem playhead am nächsten ist."],
    [W_(4), "JOIN", "entfernt den schnitt unter dem playhead; gibt es keinen, den rechten schnitt des stücks, beim nächsten mal den linken."],
    [W_(5), "ERASE", "das stück (oder den loop) löschen, ohne clipboard."],
    [W_(6), "LOOP", "loop an oder aus."],
    [W_(7), "TO START", "playhead an den anfang (des loops, wenn an)."],
    [W_(8), "INSERT", "ein leerer takt am playhead, auf allen spuren: alles danach rückt einen takt nach hinten. "
                      "fällt dabei etwas aus takt 256, fragt tapey vorher."],
    [W_(9), "MEMO", "das lesezeichen: der erste druck setzt es, danach springt der playhead dorthin."],
], [52, 58, BW - 110], bold_first=False))
story += section("9.2", "alle spuren",
    P("hältst du " + K("HOME") + " zum werkzeug, wirkt es auf " + A("alle spuren zugleich") + ". SPLIT und JOIN "
      "schneiden oder verbinden alle spuren; LIFT nimmt das gemeinsame stück aller spuren (vom letzten schnitt am "
      "oder vor dem playhead auf irgendeiner spur bis zum nächsten danach – oder den loop) ab, DROP legt so ein "
      "clipboard wieder hin, jeden teil auf seine eigene spur. " + K("HOME") + " + MEMO setzt das lesezeichen hier "
      "(liegt es schon hier: löscht es)."))
story += section("9.3", "stumm und solo",
    P("mit eingeschalteten werkzeugen schalten " + B_("1–6") + " die spuren: tippen macht stumm (nochmal: "
      "wieder an), zweimal tippen macht solo, tippen beendet das solo; halten macht solo, solange du hältst. die "
      "bahnen zeigen <b>m</b> und <b>s</b>."))
story += section("9.4", "handgriffe", table([
    ["vorhaben", "so geht's"],
    ["vier takte kopieren", "loop takte 1–4 (KNOB 2, 3), LOOP an, LIFT, DROP (sie sind zurück), HEAD auf takt 5, DROP."],
    ["einen ganzen abschnitt kopieren", "abschnitt loopen, " + K("HOME") + " + LIFT, " + K("HOME") + " + DROP, HEAD weiter, DROP."],
    ["platz schaffen", "HEAD dahin, wo die lücke hin soll, INSERT – einmal pro takt."],
    ["eine stimme umziehen", "LIFT auf T1, ALGORITHM auf T3, DROP."],
    ["einen takt herausschneiden", "SPLIT an seinem anfang und ende, HEAD hinein, ERASE."],
    ["eine spur leeren", "CLEAR TRACK in der liste der werkzeuge."],
], [130, BW - 130]))

# =============================================================== 10 sounds
story += chapter(10, "sounds",
    "jede spur hat einen sound: eine engine, ihre einstellungen, ein filter, ein charakter-effekt, sends und ein "
    "lfo. was du am sound änderst, gilt sofort für alles, was schon auf dem tape liegt.",
    [("10.1", "EDIT"), ("10.2", "die engines"), ("10.3", "presets"), ("10.4", "echte instrumente"), ("10.5", "ENV: hüllkurve und filter"),
     ("10.6", "FX: charakter und effekte"), ("10.7", "LFO"), ("10.8", "das kit")])
story += section("10.1", "EDIT",
    P(K("EDIT") + " öffnet die seite <b>Sound</b>: KNOB 1 wählt die engine, KNOB 2 das preset, KNOB 4 würfelt einen "
      "zufälligen sound. SELECT blättert weiter zu <b>Engine</b> (die vier knobs der engine, mit bild), <b>Play</b> "
      "(poly, mono oder legato, portamento, bend-bereich, lautstärke), <b>Play 2</b> (oktave des sounds) und – bei "
      "knit, rayon, acid und fm6 – <b>Sub</b> mit den zweiten vier knobs."),
    Screens([("sound.png", "EDIT › Sound"), ("engine.png", "Engine: rayon"), ("play.png", "Play")], size=104),
    P(K("SEL") + " öffnet die liste: PRESET (nach namen), ENGINE, SCRAMBLE, SAVE AS PRESET, RESET SOUND, "
      "COPY SOUND und PASTE SOUND."))
story += section("10.2", "die engines", table([
    ["engine", "knobs", "klang"],
    ["knit", "wave · detune · voices · width", "subtraktiv: sägezahn bis schmaler puls, bis zu sieben stimmen im unisono. bässe, brass, streicher, flächen."],
    ["rayon", "bright · ratio · edge · tine", "zwei-operator-fm. e-pianos, glocken, mallets, bässe."],
    ["jacquard", "table · scan · bend · ripple", "wavetables: neun tabellen von shapes bis chirp."],
    ["bellows", "stops · pedal · rotor · rate", "orgel mit registern und rotor."],
    ["cane, voile", "model · timbre · color · …", "modelle aus mutable instruments braids."],
    ["acid", "wave · accent · slide · tune", "die tb-303 mit devilfish-erweiterungen."],
    ["fm6", "patch · bright · env · detune", "sechs-operator-fm wie der dx7, mit 24 fertigen stimmen."],
    ["sample", "sample · start · length · mode", "spielt ein sample der bank: klavier, kontrabass, streicher …"],
    ["slice", "sample · slices · pitch · gate", "zerlegt einen break in gleiche scheiben, eine pro taste."],
    ["kit", "–", "elf drum-keys, jeder mit eigenem modell (kapitel 10.8)."],
    ["midi", "cc · cc · cc · cc", "kein klang im fm-1: die spur spielt einen externen synth auf ihrem kanal."],
], [56, 120, BW - 176]))
story += section("10.3", "presets",
    P("117 werks-presets, sieben bis vierundzwanzig pro engine, dazu 16 plätze für eigene. PRESETS blättert zuerst "
      "durch die werks-sounds der engine, dann durch deine. die meldung sagt, wofür der sound gedacht ist und wo du "
      "in der liste bist, etwa »PAD 3/11«. rollen: bass, lead, keys, pluck, bell, stab, brass, strings, pad, voice, "
      "chord, fx, drum und loop."),
    P("eigenen sound behalten: auf einer sound-seite " + K("SAVE") + " halten und eine weiße taste drücken – der "
      "sound wird zu diesem user-preset."))
story += section("10.4", "echte instrumente",
    P("für akustische klänge hat tapey zwei wege. die " + A("sample") + "-engine spielt aufnahmen der versilian "
      "studios chamber orchestra 2 (cc0): klavier, kontrabass, streicher, brass und flöte, dazu ein orchester-hit. "
      "die " + A("fm6") + "-engine bringt klassische dx7-stimmen: e-pianos, nylon-gitarre, harfe, clavinet, "
      "orgeln, brass, streicher, glocken, mallets und flöte."),
    P("eigene samples lädst du mit der samples-seite (chrome oder edge, fm-1 per usb): hinzufügen, ersetzen, "
      "umbenennen, senden. sie erscheinen nach den werks-samples als user 1, user 2 …"))
story += section("10.5", "ENV: hüllkurve und filter",
    P(K("ENV") + " öffnet die amp-hüllkurve (attack, decay, sustain, release). SELECT führt zum filter (cutoff in hz, "
      "resonanz, hüllkurvenanteil, key tracking) – PRESETS wählt den typ: lp24, ladder, lp12, hp12, bp12 oder off. "
      "die dritte seite ist die filterhüllkurve."),
    Screens([("envelope.png", "ENV › Envelope"), ("filter.png", "ENV › Filter")], size=104))
story += section("10.6", "FX: charakter und effekte",
    P(K("FX") + " öffnet den <b>character</b>: ein effekt pro stimme, nach dem filter und vor den sends – ein hart "
      "gefahrener akkord klingt so immer noch wie ein akkord. KNOB 1 wählt den typ: off, drive, fold, crush, ring, tilt, "
      "tape, sampler. dazu amount, tone und mix."),
    P("<b>Sends</b> schickt die spur zu FX I und FX II, dazu pan und level. <b>FX I</b> und <b>FX II</b> sind die "
      "zwei send-effekte; PRESETS wählt den effekt: chorus, delay, lofi, phaser oder reverb. der reverb hat elf modi, "
      "darunter die reverbs der playstation: plate, room, studio s/m/l, hall, half echo, space echo, chaos echo, "
      "one echo und lush."),
    Screens([("character.png", "Character: drive"), ("sends.png", "Sends"), ("fx2.png", "FX II: reverb, lush")], size=104))
story += section("10.7", "LFO",
    P(K("LFO") + " öffnet den lfo der spur. KNOB 1 wählt den typ, der mit eigenen startwerten beginnt:"),
    table([["typ", "seite 1", "seite 2"],
           ["wave", "speed · amount · ziel", "parameter · form"],
           ["drift", "speed · amount · ziel", "parameter · hüllkurve"],
           ["wobble", "speed · vibrato · lautstärke", "hüllkurve · form"],
           ["pump", "quelle · amount · hold", "release"]], [60, 150, BW - 210]),
    P("speed nach links: synchron, von 2/1 bis 1/64; nach rechts: frei in hz. ziele sind die engine, die hüllkurve, "
      "der filter und die stimme (lautstärke, tonhöhe, pan, charakter)."))
story += section("10.8", "das kit",
    P("eine drum-spur hat elf keys auf den schwarzen tasten (die weißen spielen sie auch). jeder key hat ein modell: "
      "kick, snare, hat, clap, shaker, tamburin, string, conga, tom, fm oder sample – dazu die x-modelle, sophie, "
      "clang und die 909-modelle. auf " + K("EDIT") + " und " + K("ENV") + " wählst du mit einer schwarzen taste, "
      "welchen key du bearbeitest."))

# =============================================================== 11 players
story += chapter(11, "player", "was passiert, wenn du tasten hältst. " + K("ARP") + " öffnet die player; KNOB 1 wählt.",
    [("11.1", "die player")])
story += section("11.1", "die player", table([
    ["player", "verhalten"],
    ["off", "die tasten spielen, was du drückst."],
    ["arp", "gehaltene noten nacheinander. seite 1: tempo (1/4 bis 1/64, auch triolen), muster (up, down, up down, "
            "wie gespielt, zufall), umfang. seite 2: notenlänge, stil, glide, stereo. seite 3: hold."],
    ["strum", "ein akkord aus einer taste, passend zur tonart. hältst du mehrere tasten, wird das dein akkord und "
              "wandert danach mit der tonleiter."],
    ["hold", "hält die gespielten noten, bis du neue spielst."],
    ["random", "erfindet noten aus einem vorrat – mit wahrscheinlichkeiten für note, tonhöhe, rhythmus, timing, "
               "velocity und länge."],
], [60, BW - 60]),
    P("die player spielen auch die aufgenommenen tasten des tapes, genau wie live gespielte."),
    Screens([("players.png", "ARP: der arp auf T3"), ("lfo.png", "LFO: wave auf den filter")], size=104))

# =============================================================== 12 GLO
story += chapter(12, "mix & master",
    K("GLO") + " sammelt alles, was nicht zu einer spur gehört. SELECT blättert durch die seiten.",
    [("12.1", "Mix"), ("12.2", "master"), ("12.3", "lfo (global)"), ("12.4", "tuning und makam"), ("12.5", "setup")])
story += section("12.1", "Mix",
    P("ALGORITHM wählt den kanal (T1–T6, dann FX I und FX II). die knobs: send zu FX I, send zu FX II, pan, level. "
      "die schwarzen tasten schalten spuren stumm; halten macht solo, solange du hältst; zweimal tippen und das solo "
      "bleibt."),
    Screens([("mix.png", "Mix"), ("master_out.png", "Master out"), ("glfo.png", "LFO (global)")], size=104))
story += section("12.2", "master", table([
    ["seite", "knobs"],
    ["Master EQ", "low · mid · high (64 ist neutral)"],
    ["Master color", "color (off, tape, sampler) · amount · tone · mix – auf dem ganzen mix"],
    ["Master out", "drums · melodic · comp · pump. " + K("SEL") + ": pump by, release, accent, level. pump lässt alles "
                   "außer den drums bei jeder kick wegducken."],
], [90, BW - 90]))
story += section("12.3", "lfo (global)",
    P("ein gemeinsamer lfo für mehrere spuren. KNOB 1 shape (off, sine, triangle, saw up, saw down, square, random), "
      "KNOB 2 rate (16 takte bis 1/16 synchron, dann frei), KNOB 3 amount, KNOB 4 ziel (cutoff, reso, pitch, pan, "
      "volume, FX I, FX II, character). die schwarzen tasten wählen die spuren, die er bewegt."))
story += section("12.4", "tuning und makam",
    P("tapey kann jeden notennamen um bis zu ±50 cent verstimmen – in allen oktaven. so spielen sich vierteltöne "
      "für makam und maqam."),
    table([["knob", "funktion"],
           ["KNOB 1 NOTE", "der notenname (oder einfach die taste drücken)."],
           ["KNOB 2 CENTS", "−50 bis +50 cent. −50 ist ein viertelton tiefer."],
           ["KNOB 4 TUNING", "an / aus. aus ist gleichstufig."],
           [K("SEL"), "RESET TUNING setzt alle noten zurück."]], [90, BW - 90]),
    Note("beispiel maqam rast auf c: e und h je −50 cent. maqam bayati auf d: e −50 cent.", "makam"),
    Spacer(1, 4), Screens([("tuning.png", "GLO › Tuning"), ("metronome.png", "GLO › Metronome"), ("setup.png", "GLO › Setup")], size=104))
story += section("12.5", "setup", table([
    ["einstellung", "wo / was"],
    ["LIGHTS (KNOB 1)", "off, on, keys: welche tasten zusätzlich schwach leuchten."],
    ["CLOCK (KNOB 2)", "internal, receive, send – tempo intern, von außen oder nach außen."],
    ["NOTES (KNOB 3)", "midi-noten senden: jede spur auf ihrem kanal (T1 auf 1 …)."],
    ["THEME (KNOB 4)", "b/w, tape deck, blueprint."],
    [K("SEL") + " liste", "usb audio, usb port (midi-host), bluetooth midi und audio, cc in/out, large type, "
                          "bend depth, bend speed, brightness."],
], [100, BW - 100], bold_first=False))

# =============================================================== 13 songs
story += chapter(13, "songs & speichern",
    "tapey hat drei song-plätze, »Song 1« bis »Song 3«. jeder hält ein tape mit allen sounds, dem mix und dem tempo.",
    [("13.1", "automatisch speichern"), ("13.2", "die songs-seite"), ("13.3", "backup")])
story += section("13.1", "automatisch speichern",
    P("ein song speichert sich selbst in seinen platz – " + A("1,5 sekunden") + " nach einer änderung, sobald der "
      "transport steht und es still ist (ein schreibvorgang würde den klang unterbrechen). beim einschalten öffnet "
      "tapey den zuletzt gespeicherten oder geladenen song."))
story += section("13.2", "die songs-seite",
    P(K("SAVE") + " speichert sofort und öffnet die songs-seite. KNOB 1 wählt, was " + K("SEL") + " tut, KNOB 2 den "
      "song; " + K("HOME") + " führt zurück."),
    table([["aktion", "was passiert"],
           ["load", "einen anderen song öffnen (der offene ist ja schon gespeichert)."],
           ["save to", "den offenen song in einen anderen platz kopieren."],
           ["new song", "ein leerer song im ersten freien platz – oder, wenn keiner frei ist, statt des offenen (tapey fragt)."],
           ["random presets", "T2 bis T6 bekommen je ein zufälliges werks-preset für ihre rolle."],
           ["all notes off", "beendet hängende noten."]], [90, BW - 90]),
    P("schneller: " + K("SAVE") + " halten und " + W_("1–3") + " speichert in diesen platz."))
story += section("13.3", "backup",
    P("über die backup-seite (chrome oder edge, fm-1 per usb) sicherst du die drei songs, die user-presets und die "
      "samples als eine datei auf dem computer und spielst sie zurück. ein song aus loom-8 lädt seine sounds, das "
      "tempo und den mix; seine patterns bleiben draußen."))

# =============================================================== 14 midi
story += chapter(14, "midi, usb & bluetooth", None, [("14.1", "midi"), ("14.2", "usb"), ("14.3", "bluetooth")])
story += section("14.1", "midi",
    P("midi läuft über usb, bluetooth und die trs-klinke. mit NOTES an sendet jede spur ihre noten auf ihrem eigenen "
      "kanal: T1 auf kanal 1, T2 auf kanal 2 … die midi-engine macht aus einer spur einen reinen controller für einen "
      "externen synth. CLOCK (GLO › Setup) empfängt oder sendet den takt; metronom und einzähler laufen mit einem "
      "externen clock weiter."))
story += section("14.2", "usb",
    P("als usb-midi-host spielt tapey ein keyboard oder steuert einen synth – über einen aktiven hub (GLO › Setup › "
      "USB PORT). über usb-audio kommen zehn kanäle zum computer: der master auf 1 und 2, jede spur auf einem eigenen "
      "paar danach."))
story += section("14.3", "bluetooth",
    P("bluetooth-kopfhörer: kopfhörer in den kopplungsmodus, dann " + K("GLO") + ", SELECT bis Setup, " + K("SEL") +
      ", zu AUDIO DEVICE und " + K("SEL") + ", die kopfhörer wählen und " + K("SEL") + ". bluetooth-midi verbindet "
      "das fm-1 mit einem computer oder tablet."))

# =============================================================== 15 specs
story += chapter(15, "technische daten", None, [])
story += [table([
    ["", ""],
    ["plattform", "m-vave fm-1, zwei kerne, 512 kb ram"],
    ["display", "240 × 240 pixel, farbe, drei themes"],
    ["tastatur", "27 tasten, F3 bis G5 (16 weiß, 11 schwarz)"],
    ["tape", "6 spuren, 256 takte, 4096 ereignisse, 96 ticks pro viertel"],
    ["songs", "3 plätze, automatisch gespeichert"],
    ["engines", "knit, rayon, jacquard, bellows, cane, voile, acid, fm6, sample, slice, kit, midi"],
    ["presets", "117 werks-presets, 16 user-presets"],
    ["effekte", "character pro spur, 2 send-effekte (chorus, delay, lofi, phaser, reverb mit 11 modi), master-eq, -color, kompressor, pump"],
    ["stimmung", "frei pro notenname, ±50 cent"],
    ["midi", "usb (gerät und host), bluetooth, trs"],
    ["audio", "3,5 mm, usb-audio 10 kanäle bei 44,1 khz, bluetooth-audio"],
], [90, BW - 90], head=False)]

# =============================================================== 16 credits
story += chapter(16, "credits & lizenz", None, [])
cred = ("tapey: loom-8 von charles vestal, umgebaut zum tape. plattform: fm1-base und felucca-bsp (mpl-2.0), aus "
        "felucca von leo kuroshita (hügelton instruments). cane und voile: mutable instruments braids von emilie gillet "
        "(mit). fm6: melodees fm6 von kerem kilic (ellic studio), teile von leo kuroshita, nach dexed von pascal "
        "gauthier (gpl-3.0) und msfa (apache-2.0). acid: die 303 von x0x, aus open303 von robin schmidt (mit), mit "
        "den devilfish-bereichen von jc303 (midilab) und dem rat-drive von dm-rat (dave mollen, gpl-3.0). reverb: die "
        "plate nach 9w9 von athousanddetails, die playstation-modi psxverb (mit). 909: 9w9 von athousanddetails; hat und "
        "becken: er-99-samples von matthew cieplak. x-drums nach machinedrum von omodaka9375 (mit); sophie von matt "
        "estela (mit); clang: digisophie (mit). breaks: u/fctrybeats. instrumente: versilian studios chamber orchestra "
        "2 community edition (cc0). usb-midi-host: melodee (adrien tibi, kerem kilic). bluetooth: optimists stack von "
        "henri david (mpl-2.0), mit dem sbc-encoder von android (apache-2.0) und micro-ecc von kenneth mackay "
        "(bsd-2-clause). schriften: barlow und terminus (sil ofl 1.1).")
story += [P(cred), Spacer(1, 10),
          P("tapey ist als ganzes gpl-3.0-only (wegen der acid-engine und der 909-modelle); die meisten dateien stehen "
            "einzeln unter der mpl-2.0. die arbeitsweise von loom-8 verdankt viel dem op-xy, die von tapey dem op-1 – "
            "keines von beiden ist mit teenage engineering verbunden.", "small")]

# =============================================================== the index page
def index_block():
    out = [Mark(""), P(A("index"), ps("ix0", fontName="M", fontSize=11, spaceAfter=4)),
           P("inhalt", ps("ixh", fontName="LK", fontSize=26, leading=30, spaceAfter=4)),
           P("klicke auf einen abschnitt, um dorthin zu springen.", "small"), Spacer(1, 12)]
    col = []
    for num, title, subs in CH:
        col.append(P(f'<a href="#ch{num}" color="#141414"><font name="M" color="#ff4f00" size="8">(({num}))</font>&#160; <b>{title}</b></a>',
                     ps("ix", fontSize=10.5, leading=14, spaceAfter=1)))
        for sn, st in subs:
            col.append(P(f'<a href="#ch{num}" color="#141414"><font name="M" size="7" color="#8a8a8a">{sn}</font>&#160; {st}</a>',
                         ps("ixs", fontSize=8.6, leading=11.4, leftIndent=28, spaceAfter=0)))
        col.append(Spacer(1, 6))
    half = len(col) // 2
    # split at a chapter boundary
    while half < len(col) and not (isinstance(col[half], Paragraph) and "((" in col[half].text):
        half += 1
    t = Table([[col[:half], col[half:]]], colWidths=[(W - ML - MR) / 2] * 2)
    t.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "TOP"), ("LEFTPADDING", (0, 0), (-1, -1), 0)]))
    out.append(t)
    return out
from reportlab.platypus.flowables import KeepInFrame
story[INDEX_AT:INDEX_AT + 1] = index_block()

# chapter marks for the running head
fixed = []
for f in story:
    if isinstance(f, ChapterHead):
        fixed.append(Mark(f"(({f.num})) {f.title}"))
    fixed.append(f)
story = fixed

doc = BaseDocTemplate(sys.argv[1], pagesize=A4, title="Allegro Suite – Bedienungsanleitung", author="Allegro Suite",
                      subject="Bedienungsanleitung für Allegro Suite auf dem M-VAVE FM-1")
doc.addPageTemplates([
    PageTemplate("cover", [Frame(ML, MB_, W - ML - MR, 40, id="c", leftPadding=0, rightPadding=0, topPadding=0, bottomPadding=0)], onPage=cover),
    PageTemplate("wide", [Frame(ML, MB_, W - ML - MR, H - MT - MB_, id="w", leftPadding=0, rightPadding=0)], onPageEnd=body_page),
    PageTemplate("body", [Frame(BX, MB_, BW, H - MT - MB_, id="b", leftPadding=0, rightPadding=0)], onPageEnd=body_page),
])
doc.build(story)
print("ok")
