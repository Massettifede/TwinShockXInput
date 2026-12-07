TwinShockXInput - XPAd Twin Shock PS1/PS2-to-USB adapter (USB 04D9:0002) as a virtual Xbox 360 controller, with rumble
=====================================================================================================================
Full documentation: see the project page (README.md in the repository). Quick start:

REQUIREMENTS
  Windows 10/11 64-bit, plus two drivers made by Nefarius Software Solutions. They are separate programs, not
  part of TwinShockXInput:
    - ViGEmBus  (creates the virtual Xbox 360 pad)    source: https://github.com/nefarius/ViGEmBus  (BSD 3-Clause)
    - HidHide   (hides the raw adapter so Steam/games see only the virtual pad)
                                                      source: https://github.com/nefarius/HidHide   (MIT)
  Install_Requirements.bat installs whichever is missing. In the "with drivers" package it uses the unmodified
  official installers in the "drivers" folder (exact versions, hashes, links and license texts: drivers\SOURCES.txt).
  In the programs-only package it uses winget instead. Restart Windows if it asks.

FIRST START
  1. Do not run DirectXInput or another tool for the same adapter at the same time.
  2. Run TwinShockXInput.exe (the window version) and plug the adapter in.
  3. The first time it sees the adapter it asks for administrator permission ONCE and sets HidHide up by itself:
       HidHide: this adapter/folder is not set up yet - asking for administrator permission once ...
       HidHide: done.
       port 1: adapter found, virtual Xbox 360 pad created
     It asks again only if you move this folder or use a different USB port.
  4. If Steam was already running: exit Steam completely (tray icon -> Exit), re-plug the adapter, start Steam.
     Only the Xbox 360 pad should be listed (Win+R, joy.cpl shows it too).
  5. Install_Autostart.bat runs the silent TwinShockXInputBG.exe at every login. It idles until the adapter is plugged in.

IMPORTANT: HidHide's application list must contain ONLY the two TwinShockXInput exes. If steam.exe or
  steamwebhelper.exe are on the list, Steam still sees the raw adapter (the set-up warns about it in the log).

FILES
  TwinShockXInputBG.exe       silent background version. Log: %LOCALAPPDATA%\TwinShockXInput\TwinShockXInput.log
  TwinShockXInput.exe         same program with a visible log window
  Install_Requirements.bat    installs ViGEmBus and HidHide if missing
  Setup_HidHide.bat / Undo_HidHide.bat   run the HidHide set-up / undo by hand (they ask for administrator rights)
  HidHide_Status.bat          shows HidHide's own application list, hidden devices and cloak state
  Install_Autostart.bat, Remove_Autostart.bat, Stop_TwinShockXInput.bat
  Calibrate_Rumble.bat        finds the weakest large-motor strength you can feel and saves it
  Only one copy of the program runs at a time.

SETTINGS  (TwinShockXInput.ini next to the exe; see TwinShockXInput.ini.example; command-line options win)
  auto_hidhide=1 (default)   0 = never touch HidHide   (--no-auto-hidhide)
  ports, deadzone, min_large, min_small, small_on, swap_motors
  --ports 1  --deadzone 0.15  --min-rumble N  --small-on N  --swap-motors  --quiet  --list  --exit  --rumble-test

RUMBLE
  Large motor: variable. Small motor: on/off, only odd values switch it on, so any game value >= small_on
  (default 1) drives it at full strength. Old DirectInput-only games get input but no rumble.

UNDO: Remove_Autostart.bat, Undo_HidHide.bat, delete the folder.
The executables are unsigned, so Windows SmartScreen or an antivirus may warn on first run. The release includes
SHA256SUMS.txt; the source and build instructions are in the repository.
Licenses: LICENSE (this project, MIT), ViGEmClient_LICENSE.txt (library built into the program, MIT),
THIRD_PARTY_NOTICES.md; drivers\ViGEmBus_LICENSE.txt and drivers\HidHide_LICENSE.txt in the "with drivers" package.
Project page and source: see README.md in the repository.
