@echo off
cd /d "%~dp0"
py -3 ais_cal_read.py COM6 --out ais-crc-scan.csv
pause
