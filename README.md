# TwinShockXInput

Use a cheap **PS1/PS2-controller-to-USB adapter** ("XPAd Twin Shock", USB `04D9:0002`) on Windows as a normal
**Xbox 360 controller, with rumble**, in Steam, SDL games and emulators.

The adapter itself reports its inputs through a confusing HID descriptor (including a floating "junk" byte), and
its vendor drivers did not work on Windows 11 for the author. This small program reads the adapter's raw HID
reports, ignores the junk, and presents each controller port as a virtual Xbox 360 pad. Rumble sent to that pad is
written back to the adapter. The raw adapter is hidden so games see only the virtual pad.

```
PS pad -> adapter -> raw HID reports -> TwinShockXInput -> ViGEmBus virtual Xbox 360 pad -> Steam / games
                          ^                                          |
                          +------------ rumble (8-byte report) <-----+      HidHide hides the raw adapter
```

## Status
Developed and tested by one person on **one adapter, one PC (Windows 11)**: works in Steam, joy.cpl and an SDL3 game
(CTR RetroFueled), with rumble; both controller ports were seen working. Treat it as a hobby tool. Reports from
other adapters are very welcome (see `docs/HARDWARE.md`).

## Install (Windows 10/11, 64-bit)
1. Download a zip from **Releases** and check it against `SHA256SUMS.txt`. Unzip it somewhere permanent
   (HidHide works by full path; moving the folder later means one more set-up prompt).
   - `..._windows_with_drivers.zip` (recommended) also contains the official **ViGEmBus** and **HidHide**
     installers, so it works offline.
   - `..._windows.zip` contains only this program; `Install_Requirements.bat` then uses winget.
2. Run `Install_Requirements.bat`. It installs **ViGEmBus** and **HidHide** if they are missing and silently
   uses the bundled installers when they are present. Restart Windows if it asks.
3. Run `TwinShockXInput.exe` and plug the adapter in. The first time, it asks for administrator permission **once**
   and sets HidHide up for you (no HidHide client needed). Then exit Steam completely, re-plug the adapter and start Steam.
4. Optional: `Install_Autostart.bat` starts the silent `TwinShockXInputBG.exe` at login.

The executables are **not code-signed**; SmartScreen or an antivirus may warn. See `docs/TROUBLESHOOTING.md`.

## Settings
`TwinShockXInput.ini` next to the exe (see `TwinShockXInput.ini.example`); command-line options override it.

| Setting | Default | Meaning |
|---|---|---|
| `ports` | 2 | 1 or 2 controller ports. The pad of port 2 appears on its first activity. |
| `deadzone` | 0.15 | stick deadzone (the measured pad rests ~10 % off-centre) |
| `min_large`, `min_small` | 0 | weakest value at which each motor is felt; `Calibrate_Rumble.bat` measures `min_large` |
| `small_on` | 1 | the small motor is on/off: a game value `>= small_on` drives it at full strength (0 = variable, old behaviour) |
| `swap_motors` | 0 | swap the two motors |
| `auto_hidhide` | 1 | 0 = never touch HidHide |

Useful options: `--list` (show the adapter's HID collections), `--rumble-test`, `--exit`, `--hidhide-status`.

## Rumble
The large motor is variable. The **small motor is on/off and only odd values switch it on**, so it cannot be
weaker or stronger. Details and the report layouts are in [`docs/HARDWARE.md`](docs/HARDWARE.md).

## Limitations
- Windows only. Needs the ViGEmBus driver, which is **archived upstream** (it still installs and works).
- Old DirectInput-only games get input but **no rumble** (a Windows limit for virtual Xbox pads).
- The adapter is matched only by `04D9:0002`; another device with that VID/PID would be matched too.
- Unsigned executables.
- Steam Deck / Linux: not part of this repository yet.

## Build
Cross-compiled on Linux/WSL with MinGW-w64 (the only tested build route):
```
sudo apt-get install g++-mingw-w64-x86-64-posix zip
make test        # unit test of the mapping logic
make dist        # dist/TwinShockXInput_<version>_windows.zip + SHA256SUMS.txt (programs only)
make dist-full   # also ..._windows_with_drivers.zip (downloads and verifies the ViGEmBus/HidHide installers)
make exclusive   # experimental variant without HidHide (see docs/TROUBLESHOOTING.md)
```
ViGEmClient (MIT) is vendored in `third_party/`. The Windows-specific code (HID I/O, ViGEm, HidHide, UAC
elevation) can only be tested on a real Windows PC; CI builds and runs the unit test only.

## Project files
`src/` program, `tests/` unit test, `package/` scripts shipped in the release zip, `docs/` hardware notes and
troubleshooting, `CHANGELOG.md`.

## Credits, sources and licenses
TwinShockXInput is MIT licensed (`LICENSE`). It builds on work by Nefarius Software Solutions:

| Component | What it is | Source | License |
|---|---|---|---|
| ViGEmClient | library compiled into the program (vendored in `third_party/`) | https://github.com/nefarius/ViGEmClient | MIT |
| ViGEmBus 1.22.0 | driver that creates the virtual Xbox 360 pad (separate program) | https://github.com/nefarius/ViGEmBus | BSD 3-Clause |
| HidHide 1.5.230 | driver that hides the raw adapter (separate program) | https://github.com/nefarius/HidHide | MIT |

The `..._with_drivers` release zip bundles the **unmodified official installers** of ViGEmBus and HidHide, with
their license texts, so it works offline. `make dist-full` downloads them from the projects' GitHub releases and
refuses to continue if the SHA-256 does not match the pinned value in `third_party/drivers.lock` (the same hashes
appear in Microsoft's winget manifests). Versions, hashes and links: `third_party/drivers/SOURCES.txt`.
Details and trademark notes: `THIRD_PARTY_NOTICES.md`. Not affiliated with Microsoft, Sony, Nefarius or the adapter's makers.
