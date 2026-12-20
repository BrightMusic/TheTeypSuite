#!/bin/sh
# The maintained tests, the release's check (2026-12-20): the 20 scenarios, 5 sampler, 20 recording and 33 paper scripts
# on the host simulator for Node (tools/build_host_node.py, emscripten: EMSDK set, emcc and node on PATH).
#   sh tests/ci.sh          (from the repository's top; NODE, PYTHON override node, python3)
set -u
cd "$(dirname "$0")/.."
N=${NODE:-node}; PY=${PYTHON:-python3}
H=app/build/host/thetapesuite_host.js
mkdir -p app/build; rm -f $H   # (a failed build must not leave the last one to test)
"$PY" tools/build_host_node.py . > app/build/host_build.log 2>&1
[ -f $H ] || { tail -30 app/build/host_build.log; echo "host build FAILED"; exit 1; }
O=app/build/ci; mkdir -p $O
n=0; f=0
for t in tests/scenarios/*.xy tests/sampler/s*.xy tests/rec/r*.xy tests/paper/p*.xy; do
  n=$((n+1)); b=$(basename "$t" .xy); mkdir -p "$O/$b"
  if ! $N $H "$t" "$O/$b" > "$O/$b.log" 2>&1 || grep -q "FAIL" "$O/$b.log"; then
    f=$((f+1)); echo "FAIL $t"; grep "FAIL" "$O/$b.log" | head -5
  fi
done
echo "CI TESTS: $n  FAILED: $f"
[ $f -eq 0 ]
