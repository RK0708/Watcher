@echo off
rem Builds and starts the PC simulator of the adventure (tools\sim.ps1).
rem Double-click it, or the desktop shortcut made by tools\make_sim_shortcut.ps1.
title Watcher simulator
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0sim.ps1" %*
if errorlevel 1 pause
