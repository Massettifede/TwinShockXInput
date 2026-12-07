@echo off
cd /d "%~dp0"
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Startup')+'\TwinShockXInput.lnk'); $s.TargetPath='%~dp0TwinShockXInputBG.exe'; $s.WorkingDirectory='%~dp0'; $s.Save()"
start "" "%~dp0TwinShockXInputBG.exe"
echo.
echo Done. TwinShockXInput now runs silently in the background (also started now) and at every login.
echo It only creates the virtual Xbox pad while the adapter is plugged in.
echo Log file: %LOCALAPPDATA%\TwinShockXInput\TwinShockXInput.log
pause
