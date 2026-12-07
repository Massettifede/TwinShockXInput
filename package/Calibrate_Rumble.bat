@echo off
cd /d "%~dp0"
TwinShockXInput.exe --exit >nul 2>&1
timeout /t 2 >nul
TwinShockXInput.exe --rumble-test
echo.
echo Starting the background program again...
start "" "%~dp0TwinShockXInputBG.exe"
pause
