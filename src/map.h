// Pure mapping logic for the XPAd Twin Shock adapter (04D9:0002) -> Xbox 360 report.
// No Windows types here so it can be unit-tested anywhere.
#pragma once
#include <math.h>
#include <string.h>

struct Xr { unsigned short buttons; unsigned char lt, rt; short lx, ly, rx, ry; };

// same values as XUSB_BUTTON in ViGEm/Common.h
enum {
    XB_UP = 0x0001, XB_DOWN = 0x0002, XB_LEFT = 0x0004, XB_RIGHT = 0x0008,
    XB_START = 0x0010, XB_BACK = 0x0020, XB_LTHUMB = 0x0040, XB_RTHUMB = 0x0080,
    XB_LSHOULDER = 0x0100, XB_RSHOULDER = 0x0200, XB_A = 0x1000, XB_B = 0x2000, XB_X = 0x4000, XB_Y = 0x8000
};

// raw 0..255 (127.5 = centre) -> -32767..32767 with deadzone, 0 inside it
static inline int ts_stick(int raw, double dz)
{
    double v = (raw - 127.5) / 127.5, a = fabs(v);
    if (a < dz) return 0;
    a = (a - dz) / (1.0 - dz);
    if (a > 1.0) a = 1.0;
    return (int)((v < 0 ? -a : a) * 32767.0);
}

/* Raw input report, 8 bytes, byte 0 = report id (1/2). Layout measured with TwinShockHidMap:
   1 left X, 2 left Y, 3 right Y, 4 right X (0 = left/up, 255 = right/down)
   5 JUNK (never read)
   6: bit0 Triangle, 1 Circle, 2 Cross, 3 Square, 4 L2, 5 R2, 6 L1, 7 R1
   7: low nibble bit0 Select, 1 Start, 2 L3, 3 R3; high nibble hat 0=N..7=NW, 15=none */
static inline void ts_map(const unsigned char *r, double dz, Xr *x)
{
    unsigned b6 = r[6], b7 = r[7];
    memset(x, 0, sizeof *x);
    x->lx = (short)ts_stick(r[1], dz);
    x->ly = (short)-ts_stick(r[2], dz);      // XInput: up is positive
    x->ry = (short)-ts_stick(r[3], dz);
    x->rx = (short)ts_stick(r[4], dz);
    if (b6 & 0x01) x->buttons |= XB_Y;       // Triangle
    if (b6 & 0x02) x->buttons |= XB_B;       // Circle
    if (b6 & 0x04) x->buttons |= XB_A;       // Cross
    if (b6 & 0x08) x->buttons |= XB_X;       // Square
    x->lt = (b6 & 0x10) ? 255 : 0;           // L2
    x->rt = (b6 & 0x20) ? 255 : 0;           // R2
    if (b6 & 0x40) x->buttons |= XB_LSHOULDER;
    if (b6 & 0x80) x->buttons |= XB_RSHOULDER;
    if (b7 & 0x01) x->buttons |= XB_BACK;
    if (b7 & 0x02) x->buttons |= XB_START;
    if (b7 & 0x04) x->buttons |= XB_LTHUMB;
    if (b7 & 0x08) x->buttons |= XB_RTHUMB;
    switch (b7 >> 4) {
    case 0: x->buttons |= XB_UP; break;
    case 1: x->buttons |= XB_UP | XB_RIGHT; break;
    case 2: x->buttons |= XB_RIGHT; break;
    case 3: x->buttons |= XB_DOWN | XB_RIGHT; break;
    case 4: x->buttons |= XB_DOWN; break;
    case 5: x->buttons |= XB_DOWN | XB_LEFT; break;
    case 6: x->buttons |= XB_LEFT; break;
    case 7: x->buttons |= XB_UP | XB_LEFT; break;
    default: break;
    }
}

// A motor needs a minimum drive value before it visibly turns. Game value 0 stays 0; 1..255 is rescaled
// to mn..255 so even the weakest game effect is strong enough to feel, and the order of strengths is kept.
static inline int ts_floor(int v, int mn)
{
    if (v <= 0) return 0;
    if (v > 255) v = 255;
    if (mn <= 0) return v;
    if (mn > 255) mn = 255;
    return mn + ((v - 1) * (255 - mn) + 127) / 254;
}

// XInput motor values (0..255) -> adapter motor bytes. Xbox "large" = heavy = adapter byte 4, "small" = byte 2.
// The small motor of a PlayStation pad is on/off, not variable: the adapter appears to look only at bit 0 of
// its byte, so even values (8, 16, 64 ...) never switch it on. smallOn > 0 selects that mode: any game value
// >= smallOn drives the motor at 255 (odd, and full strength); anything lower switches it off.
// smallOn == 0 keeps the old analog behaviour (rescaled to minSmall).
static inline void ts_motors(int large, int small, int swap, int minLarge, int minSmall, int smallOn, int *outLarge, int *outSmall)
{
    if (swap) { int t = large; large = small; small = t; }
    *outLarge = ts_floor(large, minLarge);
    *outSmall = smallOn > 0 ? (small >= smallOn ? 255 : 0) : ts_floor(small, minSmall);
}

// true when a report differs from the first one seen on this port in any control byte
// (sticks 1-4, buttons 6, buttons+hat 7). Byte 5 is the junk byte and is ignored.
// A controller that is actually plugged in always jitters by a count or two; an empty port should not.
static inline bool ts_active(const unsigned char *first, const unsigned char *cur)
{
    static const int idx[6] = { 1, 2, 3, 4, 6, 7 };
    for (int i = 0; i < 6; i++) if (first[idx[i]] != cur[idx[i]]) return true;
    return false;
}
