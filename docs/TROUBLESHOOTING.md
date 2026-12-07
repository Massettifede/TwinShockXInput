# Troubleshooting

Log file of the background version: `%LOCALAPPDATA%\TwinShockXInput\TwinShockXInput.log`.
The window version (`TwinShockXInput.exe`) prints the same lines.

## The window only shows "Close DirectXInput first..." and nothing else
That line is a standing reminder, not an error. The program prints nothing until it sees the adapter. Plug the
adapter in (or re-plug it) and wait a few seconds. If it stays silent, check that no other copy of the program is
running, then run `TwinShockXInput.exe --list` with the adapter plugged in and look at the output.

## "cannot open the adapter (error 5)"
Access denied. HidHide is hiding the adapter from this program: this folder's exes are not on HidHide's
application list (for example after moving or re-unzipping the folder). Run `Setup_HidHide.bat`.

## Steam / the game shows two controllers
- HidHide's application list must contain **only** `TwinShockXInput.exe` and `TwinShockXInputBG.exe`.
  If `steam.exe` or `steamwebhelper.exe` is on it, Steam still sees the raw adapter. Remove them.
- Exit Steam completely (tray icon -> Exit), re-plug the adapter, start Steam again.
- Run `HidHide_Status.bat` to see HidHide's own application list, hidden devices and cloak state.

## HidHide set-up fails or does nothing
`HidHide_Status.bat` shows whether `HidHideCLI.exe` is found and what HidHide reports. If the command-line route
does not work on your PC, set HidHide up by hand in the **HidHide Configuration Client**:
Applications tab: add the two exes. Devices tab: tick both Twin Shock entries. Tick **Enable device hiding**.

## "ViGEmBus driver not available"
Run `Install_Requirements.bat` (it uses the installer in the `drivers` folder when present, winget otherwise) and
restart Windows if it asks. ViGEmBus is archived upstream but still installs. If the silent install reports an
error code, double-click the installer in the `drivers` folder to see its own messages.

## Xbox Game Bar pops up when the controller is plugged in
Some Windows 11 PCs open Xbox Game Bar whenever a controller connects, and Game Bar may open the raw adapter
before this program. With HidHide hiding the raw adapter it should not be able to. If the popup itself bothers you,
community-documented ways to stop it are: turn off the controller option in Settings -> Gaming -> Game Bar, set
`HKCU\SOFTWARE\Microsoft\GameBar\UseNexusForGameBarEnabled` to `0`, or remove the app with
`Get-AppxPackage Microsoft.XboxGamingOverlay | Remove-AppxPackage` in an administrator PowerShell
(Windows may then nag about the missing app).

## No rumble in an old game
Old DirectInput-only games get input but no rumble: Windows does not offer force feedback for virtual Xbox pads
to DirectInput. XInput and SDL games rumble.

## Rumble too weak or not felt
Run `Calibrate_Rumble.bat` (finds the weakest large-motor strength you can feel) or set `min_large` in
`TwinShockXInput.ini`. The small motor is on/off; see `docs/HARDWARE.md`.

## Windows SmartScreen or antivirus warns about the exes
The executables are not code-signed. Download only from this repository's Releases, compare the zip with
`SHA256SUMS.txt`, or build it yourself (`make dist`).

## Experimental variant without HidHide (`make exclusive`)
It opens the adapter exclusively so other programs cannot read it. This only works if it opens the adapter
before anything else does. On the author's PC, Windows' Xbox Game Bar opened the adapter first on every plug-in,
so the program fell back to shared mode and the raw adapter stayed visible. Other controller tools that used
exclusive mode reported the same limits. It is kept for experiments; use the normal variant.

## Reporting a problem
Please include: the log (or the window text), the output of `TwinShockXInput.exe --list` with the adapter
plugged in, the output of `HidHide_Status.bat`, your Windows version, and whether DirectXInput, Steam Input or
other controller tools are installed.
