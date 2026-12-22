@echo off
rem Starts BotwCraft: Savage Wind with the bridge, and Minecraft.
cd /d "%~dp0"
if exist "python\python.exe" ("python\python.exe" -B start.py) else (python -B start.py)
if errorlevel 1 pause
