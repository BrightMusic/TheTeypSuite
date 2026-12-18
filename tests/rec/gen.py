# Aufnahme-Tests (2026-12-04): Live-Aufnahme aufs Tape, vor allem in einer Loop. Nicht Routine.
# 120 BPM: ein Takt 2000 ms = 384 Ticks. Die Aufnahme beginnt mit der ersten Taste (Zeit 0).
import os
HERE = os.path.dirname(os.path.abspath(__file__))
def pre(tape=1, loop='1 1'):
    s = ['wait 300', 'projnew', 'wait 100']
    if tape:
        s += ['turn PRESET %d' % tape, 'wait 50']
    if loop:
        s += ['tapeloop ' + loop]
    s += ['tap HOME', 'press REC', 'tap PLAY', 'release REC', 'wait 2000']
    return s
def stop():
    return ['tap PLAY', 'wait 300']
T = {}
# 01 der Fall des Nutzers: ganzer erster Durchgang gehalten, im zweiten in der Mitte losgelassen
T['r01_halten_mitte_los'] = pre() + ['key w0 down', 'wait 3000', 'key w0 up', 'wait 500'] + stop() + [
    'expect tnotes2 1', 'expect tev0 53', 'expect tlen0 384']
# 02 ... und im dritten Durchgang klingt sie bei 3/4 noch
T['r02_klingt_weiter'] = pre() + ['key w0 down', 'wait 3000', 'key w0 up', 'wait 2400', 'expect voices >0'] + stop()
# 03 kurze Note, kein Umbruch
T['r03_kurz'] = pre() + ['key w0 down', 'wait 250', 'key w0 up', 'wait 2500'] + stop() + [
    'expect tnotes2 1', 'expect tlen0 >40', 'expect tlen0 <56']
# 04 zwei Tasten über den Umbruch gehalten
T['r04_zwei_tasten'] = pre() + ['key w0 down', 'key w2 down', 'wait 3000', 'key w0 up', 'key w2 up', 'wait 500'] + stop() + [
    'expect tnotes2 2', 'expect tlen0 384', 'expect tlen1 384']
# 05 halber Takt, ohne Umbruch
T['r05_halber_takt'] = pre() + ['key w0 down', 'wait 1000', 'key w0 up', 'wait 1500'] + stop() + [
    'expect tnotes2 1', 'expect tlen0 >180', 'expect tlen0 <204']
# 06 ohne Loop: 1,5 Takte gehalten
T['r06_ohne_loop'] = pre(loop=None) + ['key w0 down', 'wait 3000', 'key w0 up', 'wait 300'] + stop() + [
    'expect tnotes2 1', 'expect tlen0 >564', 'expect tlen0 <588']
# 07 gleiche Taste, im zweiten Durchgang später neu angeschlagen: zwei Noten
T['r07_neu_angeschlagen'] = pre() + ['key w0 down', 'wait 500', 'key w0 up', 'wait 2500', 'key w0 down', 'wait 500',
    'key w0 up', 'wait 1500'] + stop() + ['expect tnotes2 2', 'expect tev0 16053', 'expect tlen0 >90', 'expect tlen0 <102',
    'expect tev1 >200000', 'expect tev1 <216000']
# 08 gleiche Taste, gleicher Anschlag in beiden Durchgängen: eine Note, das längere Ende
T['r08_gleicher_anschlag'] = pre() + ['key w0 down', 'wait 1000', 'key w0 up', 'wait 1000', 'key w0 down', 'wait 300',
    'key w0 up', 'wait 1500'] + stop() + ['expect tnotes2 1', 'expect tlen0 >180', 'expect tlen0 <204']
# 09 Akkord über den Umbruch, Mitte des zweiten Durchgangs los
T['r09_akkord'] = pre() + ['key w0 down', 'key w2 down', 'key w4 down', 'wait 3000', 'key w0 up', 'key w2 up', 'key w4 up',
    'wait 500'] + stop() + ['expect tnotes2 3', 'expect tlen0 384', 'expect tlen1 384', 'expect tlen2 384']
# 10 gehalten, im zweiten Durchgang in der Mitte neu angeschlagen: zwei Noten, die zweite bis zum Ende
T['r10_neu_in_gehaltener'] = pre() + ['key w0 down', 'wait 3000', 'key w0 up', 'key w0 down', 'wait 500', 'key w0 up',
    'wait 1000'] + stop() + ['expect tnotes2 2', 'expect tev0 53', 'expect tlen0 >200', 'expect tlen0 <216',
    'expect tev1 >200000', 'expect tev1 <216000', 'expect tlen1 >168', 'expect tlen1 <184']
# 11 Loop über zwei Takte, im zweiten Durchgang in Takt 2 los
T['r11_zwei_takte'] = pre(loop='1 2') + ['key w0 down', 'wait 7000', 'key w0 up', 'wait 1500'] + stop() + [
    'expect tnotes2 1', 'expect tlen0 768']
# 12 drei Durchgänge gehalten, im dritten los
T['r12_drei_durchgaenge'] = pre() + ['key w0 down', 'wait 5000', 'key w0 up', 'wait 500'] + stop() + [
    'expect tnotes2 1', 'expect tlen0 384']
# 13 ein anderes Tape bleibt unberührt
T['r13_anderes_tape'] = ['wait 300', 'projnew', 'wait 100', 'tapenote 3 1 1 C4 100 16'] + pre()[3:] + [
    'key w0 down', 'wait 3000', 'key w0 up', 'wait 500'] + stop() + ['expect tnotes2 1', 'expect tnotes3 1']
# 14 vorhandene Note derselben Taste (erste Aufnahme), darin neu angeschlagen: die alte endet dort, die neue bis zum
#    alten Ende
T['r14_vorhandene_note'] = pre() + ['key w0 down', 'wait 1800', 'key w0 up', 'wait 500'] + stop() + [
    'tap HOME', 'press REC', 'tap PLAY', 'release REC', 'wait 2000', 'key w2 down', 'wait 40', 'key w2 up', 'wait 960',
    'key w0 down', 'wait 200', 'key w0 up', 'wait 1500'] + stop() + ['expect tnotes2 3', 'expect tev0 16053',
    'expect tlen0 >150', 'expect tlen0 <300', 'expect tlen2 >40']
# 15 vorhandene Note anderer Taste bleibt ganz (zwei Aufnahmen)
T['r15_andere_taste'] = pre() + ['key w2 down', 'wait 3000', 'key w2 up', 'wait 500'] + stop() + [
    'tap HOME', 'press REC', 'tap PLAY', 'release REC', 'wait 2000', 'key w0 down', 'wait 3000', 'key w0 up', 'wait 500'] +     stop() + ['expect tnotes2 2', 'expect tlen0 384', 'expect tlen1 384']
# 16 Loop auf Takt 2
T['r16_loop_takt2'] = ['wait 300', 'projnew', 'wait 100', 'turn PRESET 1', 'wait 50', 'tapeloop 2 2', 'tap HOME',
    'turn ALGO 1', 'wait 100', 'press REC', 'tap PLAY', 'release REC', 'wait 2000', 'key w0 down', 'wait 3000',
    'key w0 up', 'wait 500'] + stop() + ['expect tnotes2 1', 'expect tlen0 384', 'expect tev0 384053']
# 17 zweite Taste erst im zweiten Durchgang dazu
T['r17_dazu_im_zweiten'] = pre() + ['key w0 down', 'wait 2500', 'key w2 down', 'wait 500', 'key w0 up', 'key w2 up',
    'wait 1500'] + stop() + ['expect tnotes2 2', 'expect tlen0 384']
# 18 Stopp mit gehaltener Taste
T['r18_stopp_gehalten'] = pre() + ['key w0 down', 'wait 1000'] + stop() + ['key w0 up', 'wait 100', 'expect tnotes2 1',
    'expect tlen0 >180', 'expect tlen0 <204']
# 19 schnelle Wiederholungen derselben Taste
T['r19_wiederholungen'] = pre() + ['key w0 down', 'wait 100', 'key w0 up', 'wait 150', 'key w0 down', 'wait 100',
    'key w0 up', 'wait 150', 'key w0 down', 'wait 100', 'key w0 up', 'wait 150', 'key w0 down', 'wait 100', 'key w0 up',
    'wait 1500'] + stop() + ['expect tnotes2 4']
# 20 Drumkit: zwei Schläge derselben Taste im ersten Durchgang
T['r20_kit'] = pre(tape=0) + ['key w0 down', 'wait 100', 'key w0 up', 'wait 900', 'key w0 down', 'wait 100', 'key w0 up',
    'wait 1500'] + stop() + ['expect trk 1', 'expect tnotes1 2']
for k, v in T.items():
    open(os.path.join(HERE, k + '.xy'), 'w').write('\n'.join(v) + '\n')
print(len(T), 'Tests')
