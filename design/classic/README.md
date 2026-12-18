# The classic design (before the Allegro redesign, 2026-11-13)

These are the drawing sources as they were before the skeuomorphic "allegro" theme: `pages.c` (pages, themes,
tape view), `gfx_thetapesuite.c`, `app.c` (splash) and fm1-base's `gfx.c` (canvas).

The quick way back needs no files: the old looks are still themes. GLO > Setup > SEL list > THEME: "b/w" (the old
default), "tape deck" or "blueprint". The new design is the theme "allegro" (the default for projects that never
picked one).

The full way back: copy these four files over `app/pages.c`, `app/gfx_thetapesuite.c`, `app/app.c` and
`base/device/gfx.c`, or restore the backup made just before the redesign (`tools/thetapesuite_backup.py`).
