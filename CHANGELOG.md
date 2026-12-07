# Changelog

## 1.5.1
- Fix: `Undo_HidHide.bat` printed "undone" even when it had found no adapter and unhidden nothing. It now says so.
- New release package `..._windows_with_drivers.zip` bundling the official ViGEmBus 1.22.0 and HidHide 1.5.230 installers
  (hash-pinned, with license texts and source links). `Install_Requirements.bat` uses them silently and falls back to winget.
- Source moved into a proper repository layout; added Makefile, unit-test target and a GitHub Actions build.

## 1.5
- New: **automatic HidHide set-up**. The program asks for administrator permission once (UAC) and configures HidHide
  through `HidHideCLI.exe`, so the HidHide Configuration Client is no longer needed. It records what it did and asks
  again only when the folder or the USB port changes.
- New: `Install_Requirements.bat` (installs ViGEmBus and HidHide through winget), `HidHide_Status.bat`.
- New, experimental: build variant without HidHide that opens the adapter exclusively. On the author's PC Windows'
  Xbox Game Bar opened the adapter first, so it fell back to shared mode.
- The log now shows the real version.

## 1.4
- Fix: the small motor of this adapter is on/off and only **odd** values switch it on. Any game value
  `>= small_on` (default 1) now drives it at 255. The calibration ramps the large motor and saves only its minimum.

## 1.3
- Rumble is rescaled to start at a calibrated minimum strength. (This exposed that the small motor looked "dead",
  fixed in 1.4.)

## 1.0 - 1.2
- Standalone translator: raw HID reports to a virtual Xbox 360 pad through ViGEmBus; port 1 first, then both ports;
  silent background build with autostart; `.ini` settings; rumble calibration; clearer log.
