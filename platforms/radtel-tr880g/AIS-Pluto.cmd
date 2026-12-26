@echo off
cd /d "%~dp0"
py -3 ais_pluto_gui.py
if errorlevel 1 pause
