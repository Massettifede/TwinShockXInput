# Twin Shock adapter (USB 04D9:0002) - what was measured

Measured on **one adapter and one controller** (an "XPAd Twin Shock" style PS1/PS2-to-USB adapter with two
controller ports) by capturing raw HID reports on Windows 11. Other adapters sharing this VID/PID, or other
pads, may behave differently. Corrections and captures from other units are welcome.

`04D9` is Holtek's vendor ID and `0002` is a generic product ID. TwinShockXInput matches **only** on
`vid_04d9` + `pid_0002` in the HID device path, so any other device with that VID/PID would be matched too.

## Layout
Windows exposes **two HID collections**, one per controller port: `...&COL01` uses report ID 1,
`...&COL02` uses report ID 2.

## Input report (7 bytes after the report ID)
| Byte | Meaning |
|------|---------|
| 1 | left stick X (0 = left, 255 = right) |
| 2 | left stick Y (0 = up, 255 = down) |
| 3 | right stick **Y** |
| 4 | right stick **X** (the two right-stick axes are swapped) |
| 5 | **junk / floating field** ("Axis 6", usage 1/0). It changes by itself and must be ignored. Its origin is unknown. |
| 6 | buttons, bit 0..7: Triangle, Circle, Cross, Square, L2, R2, L1, R1 |
| 7 | low nibble: Select, Start, L3, R3 (bit 0..3). High nibble: D-pad, `0x0` = up, clockwise in `0x1` steps, `0xF` = neutral |

- L2/R2 are digital (buttons, not triggers).
- Idle looks like `01 7F 72 7A 82 .. 00 F0` (report ID, then bytes 1-7; byte 5 varies).
- The left stick rests about 10 % off-centre on the measured pad, so a deadzone is needed (default 0.15).
- Generic HID/DirectInput views show byte 5 as an extra axis. A profile that treats it as buttons gets phantom presses.

## Output report (8 bytes) - rumble
`[report id][0][SMALL motor][0][LARGE motor][0][0][0]`

- A single write **latches** the motors until the next write.
- **Large motor**: variable, 0-255. First felt at about 40 on the measured pad (it differs per pad).
- **Small motor**: **on/off, and only odd values switch it on.** Even values do nothing. Any odd value gives the
  same full strength, so it cannot be made variable by value. (An early version scaled the value and produced even
  numbers, which made the small motor look dead.)

## Why not a DirectInput force-feedback driver?
A DirectInput FFB driver for this adapter was written and passed its own tests. SDL's DirectInput rumble path
sends the same axis twice and DirectInput rejects that, so SDL-based games and Steam could not rumble through it.
Presenting the adapter as an XInput (Xbox 360) pad works with SDL, Steam and most modern games.
