@echo off
rem Starts BOTWCraft: Cemu with the bridge. Start Minecraft (Fabric, with the BotwCraft mod) yourself.
cd /d "%~dp0"
"bridge\python\python.exe" -B "bridge\start.py"
if errorlevel 1 pause
