@echo off
net session >nul 2>&1
if %errorlevel% neq 0 (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)
cd /d "%~dp0"
echo Checking the two drivers TwinShockXInput needs: ViGEmBus and HidHide.
echo (Installers in the "drivers" folder are used if present, otherwise winget.)
echo.

rem ------------------------------------------------------------ ViGEmBus
sc query ViGEmBus >nul 2>&1
if %errorlevel%==0 goto vigem_ok
set "VG="
for %%F in ("%~dp0drivers\ViGEmBus_*.exe") do set "VG=%%~fF"
if defined VG goto vigem_bundled
call :winget ViGEm.ViGEmBus ViGEmBus
goto hidhide
:vigem_bundled
echo Installing ViGEmBus from the bundled installer (silent)...
start "" /wait "%VG%" /exenoui /qn /norestart
call :report ViGEmBus %errorlevel%
goto hidhide
:vigem_ok
echo ViGEmBus: already installed.

rem ------------------------------------------------------------ HidHide
:hidhide
set HAVE_HH=0
if exist "%ProgramFiles%\Nefarius Software Solutions\HidHide\x64\HidHideCLI.exe" set HAVE_HH=1
if exist "%ProgramFiles%\Nefarius Software Solutions\HidHide\HidHideCLI.exe" set HAVE_HH=1
if exist "%ProgramW6432%\Nefarius Software Solutions\HidHide\x64\HidHideCLI.exe" set HAVE_HH=1
if exist "%ProgramW6432%\Nefarius Software Solutions\HidHide\HidHideCLI.exe" set HAVE_HH=1
if %HAVE_HH%==1 goto hh_ok
set "HH="
for %%F in ("%~dp0drivers\HidHide_*.exe") do set "HH=%%~fF"
if defined HH goto hh_bundled
call :winget Nefarius.HidHide HidHide
goto finish
:hh_bundled
echo Installing HidHide from the bundled installer (silent)...
start "" /wait "%HH%" /exenoui /qn /norestart
call :report HidHide %errorlevel%
goto finish
:hh_ok
echo HidHide: already installed.

:finish
echo.
echo Done. If Windows asks for a restart, restart before using the program.
echo.
pause
exit /b

:report
if "%2"=="0" goto rep_ok
if "%2"=="3010" goto rep_reboot
echo %1: the installer returned code %2. Run the installer in the "drivers" folder by hand (double-click).
goto :eof
:rep_ok
echo %1: installed.
goto :eof
:rep_reboot
echo %1: installed. Windows needs a restart to finish.
goto :eof

:winget
where winget >nul 2>&1
if errorlevel 1 goto nowinget
echo Installing %2 with winget...
winget install --id %1 -e --silent --accept-package-agreements --accept-source-agreements
goto :eof
:nowinget
echo winget was not found. Download %2 from https://github.com/nefarius/%2/releases and install it by hand.
goto :eof
