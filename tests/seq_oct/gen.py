import sys
H="wait 300\nturn PRESET 1\nwait 50\n"
SEQ="tap SEQ\nwait 120\n"
ON="turn K1 1\nwait 60\n"
UP="tap OCT+\nwait 60\ntap OCT+\nwait 450\n"
DN="tap OCT-\nwait 60\ntap OCT-\nwait 450\n"
ENT="key w4 down\nwait 60\nkey w4 up\nwait 60\n"
def PP(e): return "clearon\nturn K4 1\nwait 700\nexpect laston2 %d\nwait 450\nturn K4 -1\nwait 450\n"%e
ERASE="turn K4 -1\nwait 450\n"
HOME="tap HOME\nwait 120\n"
def TRIG(e): return "clearon\nkey w4 down\nwait 700\nexpect laston2 %d\nkey w4 up\nwait 200\n"%e
T={
1:H+SEQ+ON+ENT+"expect sq2.1 60\n"+PP(60),
2:H+UP+SEQ+ON+ENT+"expect sq2.1 60\n"+PP(72),
3:H+SEQ+ON+UP+ENT+"expect sq2.1 60\n"+PP(72),
4:H+SEQ+ON+ENT+UP+PP(72),
5:H+UP+SEQ+ON+ENT+HOME+TRIG(72),
6:H+SEQ+ON+ENT+HOME+UP+TRIG(72),
7:H+SEQ+ON+ENT+HOME+"clearon\nkey w4 down\nwait 400\nexpect laston2 60\n"+UP+"clearon\nwait 2200\nexpect laston2 72\nkey w4 up\nwait 200\n",
8:H+UP+SEQ+ON+ENT+ERASE+"expect sq2.1 0\n"+DN+ENT+"expect sq2.1 60\n"+PP(60),
9:H+SEQ+ON+ENT+HOME+UP+TRIG(72)+SEQ+DN+PP(60),
10:H+SEQ+ON+ENT+ERASE+HOME+UP+SEQ+ON+ENT+"expect sq2.1 60\n"+HOME+TRIG(72)+DN+TRIG(60),
}
for k,v in T.items(): open("s%02d.xy"%k,"w").write(v)
