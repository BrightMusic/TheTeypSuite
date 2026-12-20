@echo off
rem Startet den The Teyp Suite-Emulator (app\build\emu) ueber einen kleinen lokalen Webserver und oeffnet ihn im Browser.
rem Ein Doppelklick auf index.html reicht nicht: Browser laden die Firmware (app.wasm) und den Audio-Teil
rem nicht von file://, nur von einem Server. Fenster schliessen beendet den Server.
cd /d "%~dp0..\app\build\emu" || (echo Kein app\build\emu - erst "build.sh --web" ausfuehren. & pause & exit /b 1)
set PORT=8770
set PY=
where py >nul 2>nul && set PY=py -3
if not defined PY where python >nul 2>nul && set PY=python
if not defined PY (echo Python nicht gefunden. & pause & exit /b 1)
echo The Teyp Suite laeuft auf http://localhost:%PORT%/  (dieses Fenster offen lassen)
start "" "http://localhost:%PORT%/"
%PY% -m http.server %PORT% --bind 127.0.0.1
