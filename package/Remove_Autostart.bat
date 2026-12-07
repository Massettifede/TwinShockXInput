@echo off
cd /d "%~dp0"
del "%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\TwinShockXInput.lnk" 2>nul
TwinShockXInput.exe --exit
echo Autostart removed and the background program stopped.
pause
