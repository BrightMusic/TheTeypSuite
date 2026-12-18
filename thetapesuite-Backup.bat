@echo off
rem The Teyp Suite: den aktuellen Stand als Version sichern (Ordner ..\backups). Weitere Befehle:
rem   python tools\thetapesuite_backup.py list | diff <version> | restore <version>
cd /d "%~dp0"
set /p LABEL=Name der Version (z. B. vor-zoom-umbau):
python tools\thetapesuite_backup.py save "%LABEL%"
pause
