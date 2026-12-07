@echo off
cd /d "%~dp0"
echo Raw output of HidHideCLI (application list, hidden devices, cloak state):
TwinShockXInput.exe --hidhide-status
echo.
pause
