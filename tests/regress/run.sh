#!/bin/sh
# the regression set run into app/build/regress/LABEL/rNNN (log.txt, the screenshots): sh tests/regress/run.sh LABEL
# (the host simulator built first: app/build/host/theteypsuite_host.js; NODE: node)
cd "$(dirname "$0")/../.." || exit 1
L=${1:-run}
NODE=${NODE:-node}
export LOOM_CPU=5 LOOM_LOAD=0          # (the header's CPU and the guard fixed: runs compare picture by picture)
mkdir -p "app/build/regress/$L"
for f in tests/regress/r*.xy; do
    b=$(basename "$f" .xy)
    d="app/build/regress/$L/$b"
    rm -rf "$d"
    mkdir -p "$d"
    e=$(sed -n 's/^#env //p' "$f")
    if [ -n "$e" ]; then
        env $e "$NODE" app/build/host/theteypsuite_host.js "$f" "$d" > "$d/log.txt" 2>&1
    else
        "$NODE" app/build/host/theteypsuite_host.js "$f" "$d" > "$d/log.txt" 2>&1
    fi
done
echo "ran $(ls tests/regress/r*.xy | wc -l) into app/build/regress/$L"
