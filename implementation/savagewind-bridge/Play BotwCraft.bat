@echo off
rem Starts BotwCraft: Savage Wind with the bridge, and Minecraft. In a release the bridge has a folder of its own.
cd /d "%~dp0"
if exist "bridge\start.py" cd bridge
if exist "python\python.exe" ("python\python.exe" -B start.py) else (python -B start.py)
if errorlevel 1 pause
