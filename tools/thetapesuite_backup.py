#!/usr/bin/env python3
"""The Teyp Suite's version control by backup folders (no git needed).

Each version is a full copy of the sources (without app/build) plus the built firmware, in
  ../backups/<YYYY-MM-DD_HHMMSS>_<label>/
next to the project folder, with an entry in ../backups/VERSIONS.md.

  python tools/thetapesuite_backup.py save "label"     a new version of the current state
  python tools/thetapesuite_backup.py list             the versions, newest last
  python tools/thetapesuite_backup.py diff <version>   the files changed since that version
  python tools/thetapesuite_backup.py restore <version>
        the project back to that version (the current state is saved first as "vor-restore")

<version> is a folder name or the start of one (for example "2026-11-12_14").
"""
import datetime
import filecmp
import hashlib
import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BACKUPS = os.path.join(os.path.dirname(ROOT), "backups")
LOG = os.path.join(BACKUPS, "VERSIONS.md")
SKIP_DIRS = {os.path.join("app", "build"), ".git", "__pycache__", "node_modules"}
FIRMWARE = [os.path.join("app", "build", f) for f in ("thetapesuite.fwsc", "thetapesuite-res.bin", "firmware.json")]


def skipped(rel):
    rel = os.path.normpath(rel)
    return any(rel == d or rel.startswith(d + os.sep) or os.path.basename(rel) == d for d in SKIP_DIRS)


def files(base):
    out = []
    for d, dirs, fs in os.walk(base):
        rd = os.path.relpath(d, base)
        dirs[:] = [x for x in dirs if not skipped(os.path.normpath(os.path.join(rd, x)))]
        for f in fs:
            out.append(os.path.normpath(os.path.join(rd, f)))
    return sorted(out)


def versions():
    if not os.path.isdir(BACKUPS):
        return []
    return sorted(v for v in os.listdir(BACKUPS) if os.path.isdir(os.path.join(BACKUPS, v)))


def find(prefix):
    hits = [v for v in versions() if v.startswith(prefix)]
    if not hits:
        sys.exit("keine Version beginnt mit %r (python tools/thetapesuite_backup.py list)" % prefix)
    if len(hits) > 1 and prefix not in hits:
        sys.exit("mehrdeutig: " + ", ".join(hits))
    return os.path.join(BACKUPS, prefix if prefix in hits else hits[0])


def save(label):
    os.makedirs(BACKUPS, exist_ok=True)
    safe = "".join(c if c.isalnum() or c in "-_" else "-" for c in label.strip())[:60] or "stand"
    name = datetime.datetime.now().strftime("%Y-%m-%d_%H%M%S") + "_" + safe
    dst = os.path.join(BACKUPS, name)
    src_files = files(ROOT)
    for rel in src_files:
        os.makedirs(os.path.dirname(os.path.join(dst, rel)), exist_ok=True)
        shutil.copy2(os.path.join(ROOT, rel), os.path.join(dst, rel))
    fw = []
    for rel in FIRMWARE:                              # the firmware built from it (to flash it again)
        if os.path.isfile(os.path.join(ROOT, rel)):
            os.makedirs(os.path.join(dst, "_firmware"), exist_ok=True)
            shutil.copy2(os.path.join(ROOT, rel), os.path.join(dst, "_firmware", os.path.basename(rel)))
            fw.append(os.path.basename(rel))
            if rel.endswith(".fwsc"):                 # (the .fwsc in the backup's root too, to flash at a glance)
                shutil.copy2(os.path.join(ROOT, rel), os.path.join(dst, os.path.basename(rel)))
    h = hashlib.sha1()
    for rel in src_files:
        with open(os.path.join(dst, rel), "rb") as f:
            h.update(rel.encode() + f.read())
    new = not os.path.exists(LOG)
    with open(LOG, "a", encoding="utf-8") as f:
        if new:
            f.write("# The Teyp Suite – Versionen\n\n| Version | Dateien | Firmware | Prüfsumme |\n|---|---|---|---|\n")
        f.write("| %s | %d | %s | %s |\n" % (name, len(src_files), ", ".join(fw) or "–", h.hexdigest()[:10]))
    print("gesichert:", dst, "(%d Dateien)" % len(src_files))


def diff(prefix):
    old = find(prefix)
    a, b = set(files(old)) - {f for f in files(old) if f.startswith("_firmware") or f == "thetapesuite.fwsc"}, set(files(ROOT))
    changed = [f for f in sorted(a & b) if not filecmp.cmp(os.path.join(old, f), os.path.join(ROOT, f), shallow=False)]
    for f in sorted(b - a):
        print("neu      ", f)
    for f in sorted(a - b):
        print("gelöscht ", f)
    for f in changed:
        print("geändert ", f)
    print("seit %s: %d neu, %d gelöscht, %d geändert" % (os.path.basename(old), len(b - a), len(a - b), len(changed)))


def restore(prefix):
    old = find(prefix)
    save("vor-restore")
    keep = set(f for f in files(old) if not f.startswith("_firmware") and f != "thetapesuite.fwsc")   # (the root's .fwsc: a copy)
    for rel in files(ROOT):                           # files the version did not have: removed
        if rel not in keep:
            os.remove(os.path.join(ROOT, rel))
    for rel in keep:
        os.makedirs(os.path.dirname(os.path.join(ROOT, rel)), exist_ok=True)
        shutil.copy2(os.path.join(old, rel), os.path.join(ROOT, rel))
    print("zurückgesetzt auf", os.path.basename(old), "- neu bauen, bevor du flashst (die Firmware der Version: _firmware/)")


if __name__ == "__main__":
    a = sys.argv[1:]
    if not a or a[0] not in ("save", "list", "diff", "restore"):
        sys.exit(__doc__)
    if a[0] == "save":
        save(" ".join(a[1:]) or "stand")
    elif a[0] == "list":
        for v in versions():
            print(v)
    elif len(a) < 2:
        sys.exit(__doc__)
    elif a[0] == "diff":
        diff(a[1])
    else:
        restore(a[1])
