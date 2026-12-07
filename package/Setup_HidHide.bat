@echo off
net session >nul 2>&1
if %errorlevel% neq 0 (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
cd /d "%~dp0"
echo Setting HidHide up for the Twin Shock adapter (the program normally does this by itself)...
TwinShockXInput.exe --setup-hidhide
echo.
pause
