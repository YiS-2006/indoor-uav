@echo off
chcp 65001 >nul 2>&1
cd /d "%~dp0"
title Ground Station

set "PY="

rem ---- search common install paths, verify tkinter in each ----
call :try "%LOCALAPPDATA%\Programs\Python\Python313\python.exe"
call :try "%LOCALAPPDATA%\Programs\Python\Python312\python.exe"
call :try "%LOCALAPPDATA%\Programs\Python\Python314\python.exe"
call :try "%LOCALAPPDATA%\Programs\Python\Python311\python.exe"
call :try "C:\Python314\python.exe"
call :try "C:\Python313\python.exe"
call :try "C:\Python312\python.exe"
call :try "C:\Python311\python.exe"

rem ---- then scan every python on PATH (skip Windows Store stub) ----
if not defined PY (
  for /f "delims=" %%i in ('where python 2^>nul') do call :try "%%i"
)

rem ---- then use py launcher ----
if not defined PY (
  for /f "delims=" %%i in ('py -3 -c "import sys;print(sys.executable)" 2^>nul') do call :try "%%i"
)

if not defined PY goto :notfound

echo Using: %PY%
echo tkinter: OK

rem ---- auto install pyserial (only needed for real serial port) ----
"%PY%" -c "import serial" >nul 2>&1
if errorlevel 1 (
  echo Installing pyserial ...
  "%PY%" -m pip install pyserial >nul 2>&1
)

"%PY%" ground_station.py
if errorlevel 1 (
  echo.
  echo Program exited with error. Press any key to close.
  pause >nul
)
exit /b 0


:try
if defined PY exit /b 0
if not exist %1 exit /b 0
set "CAND=%~1"
if not "%CAND%"=="%CAND:WindowsApps=%" exit /b 0
%1 -c "import tkinter" >nul 2>&1
if errorlevel 1 exit /b 0
set "PY=%~1"
exit /b 0


:notfound
echo.
echo [ERROR] No Python with tkinter found on this computer.
echo.
echo Install a full Python (tkinter included), then run this file again:
echo.
echo     winget install Python.Python.3.12
echo.
echo Do NOT use the Windows Store python placeholder - it has no tkinter.
echo.
pause
exit /b 1
