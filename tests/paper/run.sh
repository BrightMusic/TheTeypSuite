#!/bin/sh
# Papier-Tests (tests/paper, 2026-12-13): sh tests/paper/run.sh (aus fm1-loom-main/)
N=${NODE:-node}
H=app/build/host/theteypsuite_host.js
D=$(cd "$(dirname "$0")" && pwd)
O=/c/tmp/paper_out; mkdir -p $O
f=0; n=0
for t in "$D"/p*.xy; do
  n=$((n+1))
  if ! $N $H "$(cygpath -m "$t")" C:/tmp/paper_out > $O/log.txt 2>&1 || grep -q FAIL $O/log.txt; then
    f=$((f+1)); echo "FAIL $(basename $t)"; grep FAIL $O/log.txt
  fi
done
echo "PAPER TESTS: $n  FAILED: $f"
