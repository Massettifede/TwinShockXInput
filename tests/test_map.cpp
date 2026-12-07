#include <stdio.h>
#include <stdlib.h>
#include "map.h"
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
static Xr M(const char *s) { unsigned char r[8]; Xr x; for (int i = 0; i < 8; i++) r[i] = (unsigned char)strtoul(s + i * 3, NULL, 16); ts_map(r, 0.15, &x); return x; }
int main()
{
    Xr x;
    // every line is a real capture from the user's TwinShockHidMap_report.txt
    x = M("01 7F 72 7A 82 1F 00 F0"); CHECK(x.buttons == 0 && !x.lx && !x.ly && !x.rx && !x.ry && !x.lt && !x.rt, "idle neutral");
    x = M("01 7F 72 7A 82 1F 01 F0"); CHECK(x.buttons == XB_Y, "triangle=Y");
    x = M("01 7F 72 7A 82 BC 02 F0"); CHECK(x.buttons == XB_B, "circle=B");
    x = M("01 7F 72 7A 82 9C 04 F0"); CHECK(x.buttons == XB_A, "cross=A");
    x = M("01 7F 72 7A 82 9C 08 F0"); CHECK(x.buttons == XB_X, "square=X");
    x = M("01 7F 72 7A 81 1F 40 F0"); CHECK(x.buttons == XB_LSHOULDER, "L1");
    x = M("01 7F 72 7A 82 1F 80 F0"); CHECK(x.buttons == XB_RSHOULDER, "R1");
    x = M("01 7F 72 7A 82 1F 10 F0"); CHECK(x.buttons == 0 && x.lt == 255 && x.rt == 0, "L2");
    x = M("01 7F 72 7A 82 1F 20 F0"); CHECK(x.buttons == 0 && x.rt == 255 && x.lt == 0, "R2");
    x = M("01 76 66 7A 81 94 00 F4"); CHECK(x.buttons == XB_LTHUMB, "L3");
    x = M("01 7F 6F 6C 92 1F 00 F8"); CHECK(x.buttons == XB_RTHUMB, "R3");
    x = M("01 7F 6F 7A 81 9C 00 F1"); CHECK(x.buttons == XB_BACK, "select");
    x = M("01 7F 6F 79 81 DC 00 F2"); CHECK(x.buttons == XB_START, "start");
    x = M("01 7F 6F 7A 81 9C 00 00"); CHECK(x.buttons == XB_UP, "dpad N");
    x = M("01 7F 6F 7A 81 1F 00 10"); CHECK(x.buttons == (XB_UP | XB_RIGHT), "dpad NE");
    x = M("01 7F 6F 7A 81 9C 00 20"); CHECK(x.buttons == XB_RIGHT, "dpad E");
    x = M("01 7F 6F 7A 81 1F 00 30"); CHECK(x.buttons == (XB_DOWN | XB_RIGHT), "dpad SE");
    x = M("01 7F 6F 7A 81 9C 00 40"); CHECK(x.buttons == XB_DOWN, "dpad S");
    x = M("01 7F 6F 7A 81 1F 00 50"); CHECK(x.buttons == (XB_DOWN | XB_LEFT), "dpad SW");
    x = M("01 7F 6E 79 81 1F 00 60"); CHECK(x.buttons == XB_LEFT, "dpad W");
    x = M("01 7F 6F 79 81 1F 00 70"); CHECK(x.buttons == (XB_UP | XB_LEFT), "dpad NW");
    x = M("01 00 82 7A 81 13 00 F0"); CHECK(x.lx == -32767, "left stick left");
    x = M("01 FF 72 7C 81 1F 00 F0"); CHECK(x.lx == 32767, "left stick right");
    x = M("01 91 00 7A 81 1B 00 F0"); CHECK(x.ly == 32767, "left stick up -> XInput positive, got %d", x.ly);
    x = M("01 70 FF 7A 81 1F 00 F0"); CHECK(x.ly == -32767, "left stick down -> negative, got %d", x.ly);
    x = M("01 7D 6E 81 00 9C 00 F0"); CHECK(x.rx == -32767, "right stick left (byte 4)");
    x = M("01 7D 6E 82 FF 9D 00 F0"); CHECK(x.rx == 32767, "right stick right (byte 4)");
    x = M("01 7D 6E 00 6A 9D 00 F0"); CHECK(x.ry == 32767, "right stick up (byte 3) -> positive, got %d", x.ry);
    x = M("01 7D 6E FF 8C 1F 00 F0"); CHECK(x.ry == -32767, "right stick down (byte 3)");
    // the junk byte alone must never change anything
    { unsigned char a[8] = {1,0x7F,0x72,0x7A,0x82,0,0,0xF0}, b[8]; Xr xa, xb; memcpy(b, a, 8);
      for (int v = 0; v < 256; v++) { b[5] = (unsigned char)v; ts_map(a, .15, &xa); ts_map(b, .15, &xb); CHECK(!memcmp(&xa, &xb, sizeof xa), "junk byte %02X changed output", v); } }
    { unsigned char f[8] = {2,0x80,0x80,0x80,0x80,0x1F,0,0xF0}, c[8]; memcpy(c, f, 8);
      CHECK(!ts_active(f, c), "identical frames are not activity");
      c[5] = 0x9C; CHECK(!ts_active(f, c), "junk byte alone is not activity");
      c[2] = 0x81; CHECK(ts_active(f, c), "stick jitter is activity"); c[2] = 0x80;
      c[6] = 0x04; CHECK(ts_active(f, c), "button is activity"); c[6] = 0;
      c[7] = 0x20; CHECK(ts_active(f, c), "dpad is activity"); }
    int l, s;
    ts_motors(255, 0, 0, 0, 0, 0, &l, &s); CHECK(l == 255 && s == 0, "motors passthrough");
    ts_motors(255, 0, 1, 0, 0, 0, &l, &s); CHECK(l == 0 && s == 255, "swap");
    ts_motors(1, 255, 0, 60, 0, 0, &l, &s); CHECK(l == 60 && s == 255, "weakest game value reaches the minimum, got %d", l);
    ts_motors(255, 1, 0, 60, 100, 0, &l, &s); CHECK(l == 255 && s == 100, "separate minimums, got %d/%d", l, s);
    ts_motors(0, 0, 0, 60, 60, 0, &l, &s);   CHECK(l == 0 && s == 0, "zero stays zero");
    ts_motors(0, 1, 0, 0, 0, 1, &l, &s);   CHECK(l == 0 && s == 255, "small binary: weakest game value on at 255, got %d", s);
    ts_motors(0, 200, 0, 0, 0, 1, &l, &s); CHECK(s == 255, "small binary: strong value gives 255, got %d", s);
    ts_motors(0, 0, 0, 0, 0, 1, &l, &s);   CHECK(s == 0, "small binary: zero stays off");
    ts_motors(0, 50, 0, 0, 0, 64, &l, &s); CHECK(s == 0, "small binary: below threshold stays off");
    ts_motors(0, 64, 0, 0, 0, 64, &l, &s); CHECK(s == 255, "small binary: at threshold on");
    ts_motors(255, 1, 1, 0, 0, 1, &l, &s); CHECK(l == 1 && s == 255, "binary with swap, got %d/%d", l, s);
    for (int v = 1; v <= 255; v++) { ts_motors(0, v, 0, 90, 90, 1, &l, &s); CHECK((s & 1) == 1, "small output must be odd, v=%d", v); }
    { int prev = 0; for (int v = 1; v <= 255; v++) { int o = ts_floor(v, 80); CHECK(o >= prev && o >= 80 && o <= 255, "floor not monotonic at %d", v); prev = o; } CHECK(ts_floor(255, 80) == 255, "full stays full"); }

    ts_motors(1, 255, 1, 0, 60, 0, &l, &s); CHECK(l == 255 && s == 60, "swap applies the minimum to the adapter motor, got %d/%d", l, s);
    printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
