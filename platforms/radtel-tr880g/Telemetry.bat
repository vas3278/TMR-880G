@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "PY=py -3"
py -3 -c "import tkinter" >nul 2>nul && goto ready
set "PY=python"
python -c "import tkinter" >nul 2>nul && goto ready
echo Python 3 with Tcl/Tk is required.
goto fail
:ready
%PY% -c "import serial.tools.list_ports" >nul 2>nul && goto run
choice /M "Install pyserial for COM access (N for offline mode)"
if errorlevel 2 goto run
%PY% -m pip install -r requirements-air-record.txt
if errorlevel 1 goto fail
:run
%PY% "telemetry_reader.py"
if errorlevel 1 goto fail
popd
exit /b 0
:fail
pause
popd
exit /b 1
