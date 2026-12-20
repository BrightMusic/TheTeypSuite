#!/bin/sh
# Aufnahme-Tests (tests/rec, 2026-12-04): sh tests/rec/run.sh (aus fm1-loom-main/)
N=${NODE:-node}
H=app/build/host/theteypsuite_host.js
D=$(cd "$(dirname "$0")" && pwd)
O=/c/tmp/rec_out; mkdir -p $O
f=0; n=0
for t in "$D"/r*.xy; do
  n=$((n+1))
  if ! $N $H "$(cygpath -m "$t")" C:/tmp/rec_out > $O/log.txt 2>&1 || grep -q FAIL $O/log.txt; then
    f=$((f+1)); echo "FAIL $(basename $t)"; grep FAIL $O/log.txt
  fi
done
echo "REC TESTS: $n  FAILED: $f"
