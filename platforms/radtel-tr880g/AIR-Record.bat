@echo off
setlocal
cd /d "%~dp0" 2>nul
pushd "%~dp0" || goto fail
if not exist "air_record_read.py" (
    echo Put this BAT beside air_record_read.py from the firmware ZIP.
    goto done
)
set "PORT=%~1"
if not defined PORT set /p "PORT=COM port (e.g. COM3): "
if not defined PORT goto done
rem Use Python launcher if installed, otherwise Python on PATH.
where py >nul 2>nul
if errorlevel 1 goto python
py -3 -c "import sys" >nul 2>nul
if errorlevel 1 goto python
py -3 "air_record_read.py" "%PORT%" --out "air.bin"
goto result
:python
python "air_record_read.py" "%PORT%" --out "air.bin"
:result
if errorlevel 1 echo Recording stopped or failed. Check the message above.
echo Output folder: %CD%
:done
popd
pause
exit /b
:fail
echo Cannot open BAT folder.
pause
exit /b 1
