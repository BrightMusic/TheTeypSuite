# Ausgemusterte Tests

Diese Szenarien testen Funktionen aus der LOOM-8-Zeit, die das Tape am 9. November 2026 ersetzt hat. Dazu gehören:

- Steps-, Bar-, Arrange- und Song-Seiten
- Muster und Szenen
- Schrittaufnahme
- Tracks 7 bis 13, also Conductor, Throws und Weave

Seit dem 9. November schlugen sie fehl. Am 12. November 2026 wurden sie hierher verschoben, damit der normale Testlauf (`tests/scenarios/*.xy`) wieder sauber ist.

Sie bleiben als Nachschlagewerk erhalten. Kommt eine dieser Funktionen auf dem Tape zurück, das passende Szenario anpassen und wieder nach `tests/scenarios/` legen.

Noch lebende Teile alter Tests wurden in `tests/scenarios/` behalten und angepasst: `copypaste`, `undo`, `demo_cmds` und `edits`.
- reader.xy: the screen reader is gone (2026-11-13, Allegro Suite has none any more)
