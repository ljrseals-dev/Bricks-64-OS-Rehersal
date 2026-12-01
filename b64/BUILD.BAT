@echo off
rem Needs Open Watcom (WATCOM\BINW or BINNT on PATH, WATCOM env var set).
wcl -bt=dos -ms -os -zq -wx B64.C
if errorlevel 1 goto fail
echo Built B64.EXE
goto end
:fail
echo Build failed
:end
