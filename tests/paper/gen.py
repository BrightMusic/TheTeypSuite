# Papier-Tests (2026-12-13): CUT, GLUE, LIFT, DROP, UNDO mit leerem Papier. Die Werkzeuge nach ihrer alten Nummer
# (2 Cut, 3 Glue, 4 Lift, 5 Drop, 0 Undo, 11 Chain); seit 2026-12-14 ohne REDO, Tasten neu geordnet (key(): Loop ganz rechts, Erase Bar links von New Bar).
# Nicht Routine. Spur 2 (Tape II), Takte ab 1. Leeres Papier: tapekeep T A B (wie eine Aufnahme ohne Noten).
import os
HERE = os.path.dirname(os.path.abspath(__file__))
class S:
    def __init__(s):
        s.l = ['wait 300', 'projnew', 'wait 100', 'turn PRESET 1', 'wait 50', 'expect trk 2']
        s.h = 1
    def a(s, *x): s.l += list(x); return s
    def tools(s): return s.a('tap SEL', 'wait 50', 'expect tape_tools 1')
    def go(s, b):
        if b != s.h:
            s.a('turn ALGO %d' % (b - s.h), 'wait 300')
            s.h = b
        return s.a('expect tape_head %d' % b)
    def key(s, w): return s.a('tapkey w%d' % {0: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 8: 6, 9: 7, 10: 8, 11: 9, 7: 10}[w], 'wait 100')
    def cut(s, b): return s.go(b).key(2)
    def glue(s, b): return s.go(b).key(3)
    def lift(s, b): return s.go(b).key(4)
    def drop(s, b): return s.go(b).key(5)
    def paper(s, t, bars, v): return s.a(*['expect paper%d.%d %d' % (t, b, v) for b in bars])
    def cuts(s, t, bars, v): return s.a(*['expect tape_cut%d.%d %d' % (t, b, v) for b in bars])
T = {}
def t(name, s): T[name] = s.l
# 01 leeres Papier 3-6, Cut bei 5: Schnitt, Papier bleibt
t('p01_cut_leer', S().a('tapekeep 2 3 6').tools().cut(5).cuts(2, [5], 1).paper(2, [3, 4, 5, 6], 1).paper(2, [2, 7], 0))
# 02 ... und wieder kleben
t('p02_glue_leer', S().a('tapekeep 2 3 6').tools().cut(5).glue(5).cuts(2, [5], 0).paper(2, [3, 4, 5, 6], 1))
# 03 zwei Schnitte, zweimal kleben (rechts zuerst)
t('p03_zwei_schnitte', S().a('tapekeep 2 3 8').tools().cut(4).cut(7).glue(5).cuts(2, [7], 0).cuts(2, [4], 1)
  .glue(5).cuts(2, [4], 0).paper(2, range(3, 9), 1))
# 04 Cut neben dem Papier: kein Schnitt
t('p04_cut_daneben', S().a('tapekeep 2 3 6').tools().cut(9).cuts(2, [9], 0))
# 05 Cut am Papieranfang: kein Schnitt
t('p05_cut_anfang', S().a('tapekeep 2 3 6').tools().cut(3).cuts(2, [3], 0).paper(2, [3], 1))
# 06 leeres Papier direkt vor Notenpapier: ein Papier, Cut an der Grenze, kleben
t('p06_leer_an_noten', S().a('tapekeep 2 3 4', 'tapenote 2 5 1 C4 100 1', 'tapenote 2 6 1 C4 100 1').paper(2, [3, 4, 5, 6], 1)
  .tools().cut(5).cuts(2, [5], 1).glue(5).cuts(2, [5], 0).paper(2, [3, 4, 5, 6], 1))
# 07 Cut am Anfang eines leeren Papiers hinter einer Lücke: kein Schnitt
t('p07_luecke_anfang', S().a('tapenote 2 1 1 C4 100 1', 'tapekeep 2 5 6').tools().cut(5).cuts(2, [5], 0).paper(2, [3, 4], 0))
# 08 Noten in Takt 1 und 7, Cuts bei 3 und 5: Mitte bleibt Papier, zweimal kleben
t('p08_noten_cuts', S().a('tapenote 2 1 1 C4 100 1', 'tapenote 2 7 1 C4 100 1').tools().cut(3).cut(5).paper(2, [3, 4], 1)
  .glue(4).glue(4).cuts(2, [3, 5], 0).paper(2, range(1, 8), 1))
# 09 mittleres leeres Stück liften: Lücke; kleben schließt sie wieder (Papier läuft durch)
t('p09_lift_mitte_glue', S().a('tapekeep 2 3 6').tools().cut(4).cut(6).lift(5).paper(2, [4, 5], 0).paper(2, [3, 6], 1)
  .cuts(2, [4, 6], 1).glue(5).cuts(2, [4, 6], 0).paper(2, [3, 4, 5, 6], 1))
# 10 leeres Papier liften und woanders ablegen
t('p10_lift_drop', S().a('tapekeep 2 3 4').tools().lift(3).paper(2, [3, 4], 0).drop(8).paper(2, [8, 9], 1).paper(2, [7, 10], 0))
# 11 Cut rückgängig
t('p11_undo_cut', S().a('tapekeep 2 3 6').tools().cut(5).key(0).cuts(2, [5], 0).paper(2, [3, 4, 5, 6], 1))
# 12 Glue rückgängig
t('p12_undo_glue', S().a('tapekeep 2 3 6').tools().cut(5).glue(5).key(0).cuts(2, [5], 1).paper(2, [3, 6], 1))
# 13 Leeres Papier 1-8 mit Cut bei 5 ergibt Scenes A (1-4) und B (5-8); CHAIN macht aus A ein C (2026-12-14)
t('p13_scene_chain', S().a('tapekeep 2 1 8').tools().cut(5).a('wait 300', 'expect scenes 2', 'expect scene_at1 1', 'expect scene_at5 2')
  .go(2).key(11).a('expect scene_at1 3'))
# 14 ALL: zwei Tapes mit leerem Papier, ein Cut
t('p14_all_cut', S().a('tapekeep 2 3 6', 'tapekeep 3 3 6').tools().a('turn K2 1', 'wait 50').cut(5).cuts(2, [5], 1).cuts(3, [5], 1))
# 15 ALL: kleben
t('p15_all_glue', S().a('tapekeep 2 3 6', 'tapekeep 3 3 6').tools().a('turn K2 1', 'wait 50').cut(5).glue(5)
  .cuts(2, [5], 0).cuts(3, [5], 0).paper(3, [3, 6], 1))
# 16 ALL: nur das Tape mit Papier an der Stelle bekommt den Schnitt
t('p16_all_nur_papier', S().a('tapekeep 2 3 6', 'tapekeep 3 8 9').tools().a('turn K2 1', 'wait 50').cut(5).cuts(2, [5], 1).cuts(3, [5], 0))
# 17 zweimal an derselben Stelle schneiden, einmal kleben
t('p17_doppelt', S().a('tapekeep 2 3 6').tools().cut(5).cut(5).cuts(2, [5], 1).glue(5).cuts(2, [5], 0))
# 18 kleben ohne Schnitt: nichts ändert sich
t('p18_nichts', S().a('tapekeep 2 3 6').tools().glue(5).cuts(2, [3, 4, 5, 6, 7], 0).paper(2, [3, 4, 5, 6], 1))
# 19 leeres Papier am Tape-Anfang
t('p19_anfang', S().a('tapekeep 2 1 3').tools().cut(2).cuts(2, [2], 1).glue(2).cuts(2, [2], 0).paper(2, [1, 2, 3], 1))
# 20 Cut am Tape-Anfang: nichts
t('p20_takt1', S().a('tapekeep 2 1 3').tools().cut(1).cuts(2, [1], 0))
# 21 leeres Papier, Lücke, Notenpapier: kleben läuft nicht über die Lücke
t('p21_leer_luecke_noten', S().a('tapekeep 2 3 6', 'tapenote 2 8 1 C4 100 1').paper(2, [7], 0).tools().cut(5).glue(5)
  .cuts(2, [5], 0).paper(2, [7], 0).paper(2, [3, 6, 8], 1))
# 22 Cut, linkes Stück liften: der Schnitt verschwindet, rechts bleibt Papier
t('p22_lift_links', S().a('tapekeep 2 3 6').tools().cut(5).lift(3).cuts(2, [5], 0).paper(2, [3, 4], 0).paper(2, [5, 6], 1))
# 23 Aufnahme ohne Noten: Papier, Cut, Glue
t('p23_aufnahme', S().a('tap HOME', 'tap REC', 'tap PLAY', 'wait 7000', 'tap PLAY', 'wait 300', 'tap REC', 'wait 300',
  'turn ALGO -20', 'wait 300').paper(2, [1, 2, 3], 1).paper(2, [5], 0).tools().cut(2).cuts(2, [2], 1).glue(2).cuts(2, [2], 0)
  .paper(2, [1, 2, 3], 1))
# 24 Schnitt unter dem Kopf zuerst
t('p24_unter_kopf', S().a('tapekeep 2 3 8').tools().cut(4).cut(6).glue(4).cuts(2, [4], 0).cuts(2, [6], 1))
# 25 weit entfernte Fugen: die nähere rechte zuerst
t('p25_weit', S().a('tapekeep 2 3 5', 'tapekeep 2 10 12').tools().cut(4).cut(11).glue(7).cuts(2, [11], 0).cuts(2, [4], 1))
# 26 zwei leere Papiere mit geliftetem Stück dazwischen: kleben, Papier läuft durch
t('p26_luecke_kleben', S().a('tapekeep 2 3 8').tools().cut(5).cut(7).lift(5).paper(2, [5, 6], 0).glue(6)
  .cuts(2, [5, 7], 0).paper(2, range(3, 9), 1))
# 27 ... und rückgängig
t('p27_luecke_undo', S().a('tapekeep 2 3 8').tools().cut(5).cut(7).lift(5).glue(6).key(0).cuts(2, [5, 7], 1).paper(2, [5, 6], 0))
# 28 ein Cut auf Tape II lässt Tape III unberührt
t('p28_anderes_tape', S().a('tapekeep 2 3 6', 'tapekeep 3 3 6').tools().cut(5).cuts(3, [5], 0).paper(3, [3, 4, 5, 6], 1))
# 29 liften, an das Restpapier ablegen, die Fuge kleben
t('p29_drop_kleben', S().a('tapekeep 2 3 6').tools().cut(5).lift(3).drop(7).paper(2, [5, 6, 7, 8], 1).cuts(2, [7], 1)
  .glue(7).cuts(2, [7], 0).paper(2, [5, 6, 7, 8], 1))
# 30 dreimal geschnitten, alles zurückgeklebt, Papier unverändert
t('p30_drei', S().a('tapekeep 2 2 9').tools().cut(4).cut(6).cut(8).glue(6).glue(6).glue(6).cuts(2, [4, 6, 8], 0)
  .paper(2, range(2, 10), 1).paper(2, [1, 10], 0))
# 31 ALL: leeres Papier liften und ablegen (das gemeinsame Stück reicht bis zum letzten leeren Papier)
t('p31_all_lift_drop', S().a('tapekeep 2 3 4', 'tapekeep 3 3 4').tools().a('turn K2 1', 'wait 50').lift(3).paper(2, [3, 4], 0)
  .paper(3, [3, 4], 0).drop(8).paper(2, [8, 9], 1).paper(3, [8, 9], 1))
# 32 ALL (2026-12-18, Schritte des Nutzers): Tape I leeres Papier 2-5, Tape II Noten 2-5, Cut bei 3 nur auf Tape I; LIFT ALL in
# Takt 2 hebt die ganze Scene (bis Takt 5), kein Papier bleibt
t('p32_all_lift_scene', S().a('tapekeep 1 2 5', 'tapenote 2 2 1 C4 100 1', 'tapenote 2 3 1 C4 100 1', 'tapenote 2 4 1 C4 100 1',
  'tapenote 2 5 1 C4 100 1', 'turn PRESET -1', 'wait 50', 'expect trk 1').tools().cut(3).cuts(1, [3], 1).cuts(2, [3], 0)
  .a('turn K2 1', 'wait 50').lift(2).paper(1, [2, 3, 4, 5], 0).paper(2, [2, 3, 4, 5], 0))
# 33 ONE: ein Stück aus der Mitte eines Notenpapiers liften: dort kein Papier mehr
t('p33_lift_loch', S().a('tapenote 2 1 1 C4 100 1', 'tapenote 2 6 1 C4 100 1').tools().cut(3).cut(5).lift(3).paper(2, [3, 4], 0)
  .paper(2, [1, 2, 5, 6], 1))
for k, v in T.items():
    open(os.path.join(HERE, k + '.xy'), 'w').write('\n'.join(v) + '\n')
print(len(T))
