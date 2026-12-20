#!/bin/sh
# Sample-Recorder-Tests (tests/sampler, 2026-12-19): sh tests/sampler/run.sh (aus fm1-loom-main/)
N=${NODE:-/c/Users/ga42gef/emsdk/node/24.19.0_64bit/node.exe}
H=app/build/host/theteypsuite_host.js
D=$(cd "$(dirname "$0")" && pwd)
O=/c/tmp/smp_out; mkdir -p $O
f=0; n=0
for t in "$D"/s*.xy; do
  n=$((n+1))
  if ! $N $H "$(cygpath -m "$t")" C:/tmp/smp_out > $O/log.txt 2>&1 || grep -q FAIL $O/log.txt; then
    f=$((f+1)); echo "FAIL $(basename $t)"; grep FAIL $O/log.txt
  fi
done
echo "SAMPLER TESTS: $n  FAILED: $f"
