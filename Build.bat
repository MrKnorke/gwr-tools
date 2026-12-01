@echo off
rem Doppelklick: GWR Tools bauen (Release), testen und dist\GWR-Tools.zip erstellen.
rem Optionen werden an scripts\build.ps1 weitergereicht, z.B.:  Build.bat -Config Debug -NoTests
title GWR Tools - Build
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\build.ps1" %*
set "RC=%ERRORLEVEL%"
echo.
if "%RC%"=="0" (
    echo === Build erfolgreich ===
    echo Ausgabe: %~dp0dist\GWR-Tools\
) else (
    echo === Build FEHLGESCHLAGEN (Code %RC%^) ===
)
echo.
pause
exit /b %RC%
