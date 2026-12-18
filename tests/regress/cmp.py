#!/usr/bin/env python3
"""Two runs of the regression set compared: python tests/regress/cmp.py BEFORE AFTER
Each scenario's log (its values; the host's timing lines left out) and each of its screenshots, byte for byte."""
import hashlib
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "app", "build", "regress")
SKIP = ("host:", "stats:", "look-ahead", "render ")


def norm(path):
    out = []
    for line in open(path, encoding="utf-8", errors="replace"):
        if line.startswith(SKIP) or "% of real time" in line:
            continue
        out.append(line.rstrip())
    return out


def main(a, b):
    da, db = os.path.join(ROOT, a), os.path.join(ROOT, b)
    names = sorted(n for n in os.listdir(da) if n.startswith("r"))
    bad = 0
    for n in names:
        pa, pb = os.path.join(da, n), os.path.join(db, n)
        diffs = []
        if not os.path.isdir(pb):
            diffs.append("missing in " + b)
        else:
            la, lb = norm(os.path.join(pa, "log.txt")), norm(os.path.join(pb, "log.txt"))
            if la != lb:
                for i, (x, y) in enumerate(zip(la + [""] * len(lb), lb + [""] * len(la))):
                    if x != y:
                        diffs.append("log line %d: %r -> %r" % (i + 1, x[:90], y[:90]))
                        break
            for f in sorted(os.listdir(pa)):
                if f.endswith(".png"):
                    fb = os.path.join(pb, f)
                    ha = hashlib.md5(open(os.path.join(pa, f), "rb").read()).hexdigest()
                    hb = hashlib.md5(open(fb, "rb").read()).hexdigest() if os.path.exists(fb) else "-"
                    if ha != hb:
                        diffs.append("picture " + f)
        if diffs:
            bad += 1
            print(n + ": " + "; ".join(diffs))
    print("%d of %d scenarios differ" % (bad, len(names)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))
