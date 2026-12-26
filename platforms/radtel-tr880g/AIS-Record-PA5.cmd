@echo off
cd /d "%~dp0"
py -3 ais_record_read.py COM6
pause
