/*
 * TwinShockXInput - presents the XPAd Twin Shock PS1/PS2-to-USB adapter (VID_04D9 PID_0002)
 * as a virtual Xbox 360 controller (through ViGEmBus), with rumble.
 *
 * - reads the adapter's raw HID reports and ignores the junk byte 5 (see map.h)
 * - rumble from games/Steam (XInput) is written back as the adapter's 8-byte output report
 *   [id][0][small motor][0][large motor][0][0][0]
 *
 * Two variants are built from this one file (define exactly one):
 *   -DTS_VARIANT_EXCLUSIVE   no HidHide. The adapter is opened exclusively (share mode 0) so other
 *                            programs cannot read it. Works only if this program opens it first.
 *   -DTS_VARIANT_HIDHIDE     automatic HidHide. On first use the program asks for administrator
 *                            permission once (UAC) and configures HidHide itself.
 * Add -DTS_BACKGROUND -mwindows for the silent background build.
 */
#include <windows.h>
#include <setupapi.h>
#include <shellapi.h>
extern "C" {
#include <hidsdi.h>
#include <hidpi.h>
}
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ViGEm/Client.h>
#include "map.h"

#define TS_VERSION "1.5.1"
#if defined(TS_VARIANT_EXCLUSIVE) && defined(TS_VARIANT_HIDHIDE)
#error define only one of TS_VARIANT_EXCLUSIVE / TS_VARIANT_HIDHIDE
#elif !defined(TS_VARIANT_EXCLUSIVE) && !defined(TS_VARIANT_HIDHIDE)
#error define TS_VARIANT_EXCLUSIVE or TS_VARIANT_HIDHIDE
#endif
#ifdef TS_VARIANT_EXCLUSIVE
#define TS_VARIANT_NAME "no HidHide, exclusive open"
#else
#define TS_VARIANT_NAME "automatic HidHide"
#endif

#define NPORT 2
#define MAXHID 8

static double g_dz = 0.15;
static int g_smallOn = 1;   /* small motor is on/off: game value >= this switches it on at 255; 0 = analog */
static int g_minL = 0, g_minS = 0, g_swap = 0, g_ports = 2, g_quiet = 0;
static int g_exclusive = 1;   /* EXCLUSIVE variant: open the adapter with share mode 0 */
static int g_autoHH = 1;      /* HIDHIDE variant: configure HidHide automatically */
static char g_hhTried[4096] = "";
#ifdef TS_BACKGROUND
static int g_logFile = 1;
#else
static int g_logFile = 0;     /* --log-file: write the log to the file even in the window build */
#endif
static HANDLE g_stop, g_rumbleEvt;
static PVIGEM_CLIENT g_client = NULL;

static FILE *g_log = NULL;

static void open_log(void)
{
    char dir[MAX_PATH], path[MAX_PATH]; DWORD n; WIN32_FILE_ATTRIBUTE_DATA fa; bool trunc = false;
    if (g_log || !g_logFile) return;
    n = GetEnvironmentVariableA("LOCALAPPDATA", dir, sizeof dir);
    if (!n || n >= sizeof dir - 20) return;
    strcat(dir, "\\TwinShockXInput");
    CreateDirectoryA(dir, NULL);
    snprintf(path, sizeof path, "%s\\TwinShockXInput.log", dir);
    if (GetFileAttributesExA(path, GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 262144) trunc = true;   /* keep it small */
    g_log = fopen(path, trunc ? "wb" : "ab");
}

static void logf_(const char *fmt, ...)
{
    SYSTEMTIME t; va_list a; char msg[512];
    if (g_quiet) return;
    GetLocalTime(&t);
    va_start(a, fmt); vsnprintf(msg, sizeof msg, fmt, a); va_end(a);
    if (g_log) { fprintf(g_log, "%04d-%02d-%02d %02d:%02d:%02d  %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, msg); fflush(g_log); }
    else { printf("%02d:%02d:%02d  %s\n", t.wHour, t.wMinute, t.wSecond, msg); fflush(stdout); }
}

/* ---------------------------------------------------------------- HID discovery */
struct HidInfo { char path[MAX_PATH]; char instance[256]; int collection; };

static int enum_adapter(HidInfo *out, int max)
{
    GUID g; HDEVINFO hi; DWORD i; int n = 0;
    HidD_GetHidGuid(&g);
    hi = SetupDiGetClassDevsA(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hi == INVALID_HANDLE_VALUE) return 0;
    for (i = 0; n < max; i++) {
        SP_DEVICE_INTERFACE_DATA ifd; SP_DEVINFO_DATA dd; DWORD need = 0;
        PSP_DEVICE_INTERFACE_DETAIL_DATA_A det;
        ifd.cbSize = sizeof ifd;
        if (!SetupDiEnumDeviceInterfaces(hi, NULL, &g, i, &ifd)) break;
        SetupDiGetDeviceInterfaceDetailA(hi, &ifd, NULL, 0, &need, NULL);
        det = (PSP_DEVICE_INTERFACE_DETAIL_DATA_A)malloc(need);
        if (!det) continue;
        det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
        dd.cbSize = sizeof dd;
        if (SetupDiGetDeviceInterfaceDetailA(hi, &ifd, det, need, NULL, &dd)) {
            char low[MAX_PATH]; size_t k; char *c;
            snprintf(low, sizeof low, "%s", det->DevicePath);
            for (k = 0; low[k]; k++) if (low[k] >= 'A' && low[k] <= 'Z') low[k] = (char)(low[k] + 32);
            if (strstr(low, "vid_04d9") && strstr(low, "pid_0002")) {
                HidInfo *h = &out[n++];
                snprintf(h->path, sizeof h->path, "%s", det->DevicePath);
                h->instance[0] = 0;
                SetupDiGetDeviceInstanceIdA(hi, &dd, h->instance, sizeof h->instance, NULL);
                c = strstr(low, "&col0");
                h->collection = c ? (c[5] - '0') : 0;
            }
        }
        free(det);
    }
    SetupDiDestroyDeviceInfoList(hi);
    return n;
}

/* ------------------------------------------------------------------- port state */
struct Port {
    int idx, rid;                       /* rid = report id = idx + 1 */
    bool connected, reading;
    HANDLE h; OVERLAPPED rov, wov; unsigned char rbuf[64]; DWORD rlen;
    PVIGEM_TARGET pad;
    volatile LONG rLarge, rSmall;       /* set by the rumble callback */
    int sentLarge, sentSmall, zerosLeft; DWORD lastWrite;
    Xr last; bool haveLast;
    bool lazy, haveFirst; unsigned char first[8]; DWORD nextTry;   /* lazy: pad is created when the controller first moves */
};
static Port port[NPORT];

static VOID CALLBACK on_rumble(PVIGEM_CLIENT, PVIGEM_TARGET, UCHAR large, UCHAR small, UCHAR, LPVOID user)
{
    Port *p = (Port *)user;
    InterlockedExchange(&p->rLarge, large);
    InterlockedExchange(&p->rSmall, small);
    SetEvent(g_rumbleEvt);
}

static bool write_motors(Port *p, int large, int small)
{
    unsigned char b[8]; DWORD n = 0;
    memset(b, 0, sizeof b);
    b[0] = (unsigned char)p->rid; b[2] = (unsigned char)small; b[4] = (unsigned char)large;
    ResetEvent(p->wov.hEvent);
    if (!WriteFile(p->h, b, sizeof b, &n, &p->wov)) {
        if (GetLastError() != ERROR_IO_PENDING) return false;
        if (WaitForSingleObject(p->wov.hEvent, 200) != WAIT_OBJECT_0) {
            CancelIoEx(p->h, &p->wov);
            GetOverlappedResult(p->h, &p->wov, &n, TRUE);
            return false;
        }
        if (!GetOverlappedResult(p->h, &p->wov, &n, FALSE)) return false;
    }
    return true;
}

static void send_pad(Port *p, const Xr &x)
{
    XUSB_REPORT r;
    r.wButtons = x.buttons; r.bLeftTrigger = x.lt; r.bRightTrigger = x.rt;
    r.sThumbLX = x.lx; r.sThumbLY = x.ly; r.sThumbRX = x.rx; r.sThumbRY = x.ry;
    vigem_target_x360_update(g_client, p->pad, r);
}

static bool ensure_pad(Port *p)
{
    VIGEM_ERROR e;
    if (p->pad) return true;
    p->pad = vigem_target_x360_alloc();
    e = vigem_target_add(g_client, p->pad);
    if (!VIGEM_SUCCESS(e)) {
        logf_("port %d: could not create the virtual Xbox 360 pad (ViGEm error 0x%X)", p->rid, (unsigned)e);
        vigem_target_free(p->pad); p->pad = NULL;
        return false;
    }
    vigem_target_x360_register_notification(g_client, p->pad, on_rumble, p);
    p->haveLast = false;
    return true;
}

static void process_frame(Port *p, const unsigned char *b, DWORD n)
{
    Xr x;
    if (n < 8 || b[0] != p->rid) return;
    if (!p->pad) {                                   /* second port: wait until a controller really is there */
        if (!p->haveFirst) { memcpy(p->first, b, 8); p->haveFirst = true; return; }
        if (!ts_active(p->first, b)) return;
        if ((int)(GetTickCount() - p->nextTry) < 0) return;
        if (!ensure_pad(p)) { p->nextTry = GetTickCount() + 5000; return; }
        logf_("port %d: controller detected, virtual Xbox 360 pad created", p->rid);
    }
    ts_map(b, g_dz, &x);
    if (!p->haveLast || memcmp(&x, &p->last, sizeof x)) {
        send_pad(p, x);
        p->last = x; p->haveLast = true;
    }
}

static void disconnect(Port *p, const char *why)
{
    if (!p->connected) return;
    if (p->h != INVALID_HANDLE_VALUE) {
        write_motors(p, 0, 0);
        CancelIoEx(p->h, NULL);
        CloseHandle(p->h);
        p->h = INVALID_HANDLE_VALUE;
    }
    if (p->pad) {
        vigem_target_x360_unregister_notification(p->pad);
        vigem_target_remove(g_client, p->pad);
        vigem_target_free(p->pad);
        p->pad = NULL;
    }
    p->connected = p->reading = false; p->haveLast = false; p->haveFirst = false;
    p->sentLarge = p->sentSmall = p->zerosLeft = 0;
    InterlockedExchange(&p->rLarge, 0); InterlockedExchange(&p->rSmall, 0);
    logf_("port %d: virtual pad removed (%s)", p->rid, why);
}

/* issue (or complete) reads until one is pending; false = device error */
static bool start_read(Port *p)
{
    for (int guard = 0; guard < 1000; guard++) {
        DWORD n = 0;
        ResetEvent(p->rov.hEvent);
        if (ReadFile(p->h, p->rbuf, p->rlen, &n, &p->rov)) { process_frame(p, p->rbuf, n); continue; }
        if (GetLastError() == ERROR_IO_PENDING) { p->reading = true; return true; }
        return false;
    }
    SetEvent(p->rov.hEvent); p->reading = true;      /* very busy device: come back next round */
    return true;
}

static HANDLE open_adapter(const char *path, bool exclusive)
{
    return CreateFileA(path, GENERIC_READ | GENERIC_WRITE, exclusive ? 0 : (FILE_SHARE_READ | FILE_SHARE_WRITE),
                       NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
}

#ifdef TS_VARIANT_EXCLUSIVE
/* While we hold the adapter exclusively, a second normal open must be refused. If it is not, Windows does
   not enforce exclusivity for this device and the raw adapter is NOT hidden. Tell the user either way. */
static void exclusive_selftest(const HidInfo *hi, int rid)
{
    HANDLE t = CreateFileA(hi->path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (t == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        if (e == ERROR_SHARING_VIOLATION) logf_("port %d: exclusive mode is active - other programs cannot read the raw adapter.", rid);
        else logf_("port %d: exclusive mode test inconclusive (a second open failed with error %lu).", rid, e);
    } else {
        CloseHandle(t);
        logf_("port %d: WARNING - Windows still lets other programs open the raw adapter while it is held exclusively.", rid);
        logf_("         Exclusive mode does not hide it on this PC. Use the automatic-HidHide version instead.");
    }
}
#endif

static bool try_connect(Port *p, const HidInfo *list, int nlist, bool *warned)
{
    const HidInfo *hi = NULL;
    HANDLE h; PHIDP_PREPARSED_DATA pp; HIDP_CAPS caps;
    for (int i = 0; i < nlist; i++)
        if (list[i].collection == p->rid || (list[i].collection == 0 && p->rid == 1)) { hi = &list[i]; break; }
    if (!hi) return false;
    bool excl = false;
#ifdef TS_VARIANT_EXCLUSIVE
    h = INVALID_HANDLE_VALUE;
    if (g_exclusive) {
        h = open_adapter(hi->path, true);
        if (h != INVALID_HANDLE_VALUE) excl = true;
        else if (GetLastError() == ERROR_SHARING_VIOLATION) {
            logf_("port %d: another program already has the adapter open, so exclusive mode is not possible.", p->rid);
            logf_("         Using shared mode: the raw adapter stays visible (double input). Close Steam / Xbox Game Bar,");
            logf_("         then unplug and re-plug the adapter to try again.");
        }
    }
    if (!excl) h = open_adapter(hi->path, false);
#else
    (void)excl;
    h = open_adapter(hi->path, false);
#endif
    if (h == INVALID_HANDLE_VALUE) {
        if (!*warned) {
            logf_("port %d: cannot open the adapter (error %lu). Close DirectXInput/Steam controller tools.", p->rid, GetLastError());
#ifdef TS_VARIANT_EXCLUSIVE
            logf_("         If HidHide from an earlier version still hides the adapter, run Undo_HidHide.bat.");
#else
            logf_("         HidHide may be hiding it from this program: run Setup_HidHide.bat (or restart this program to set it up).");
#endif
            *warned = true;
        }
        return false;
    }
    p->rlen = 8;
    if (HidD_GetPreparsedData(h, &pp)) {
        if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && caps.InputReportByteLength >= 8 && caps.InputReportByteLength <= sizeof p->rbuf)
            p->rlen = caps.InputReportByteLength;
        HidD_FreePreparsedData(pp);
    }
    p->h = h;
    p->lazy = (p->idx >= 1); p->haveFirst = false; p->nextTry = 0;
    if (!p->lazy && !ensure_pad(p)) { CloseHandle(h); p->h = INVALID_HANDLE_VALUE; return false; }
    p->connected = true; p->haveLast = false;
    p->sentLarge = p->sentSmall = p->zerosLeft = 0; p->lastWrite = GetTickCount();
    InterlockedExchange(&p->rLarge, 0); InterlockedExchange(&p->rSmall, 0);
    write_motors(p, 0, 0);
    if (p->lazy) logf_("port %d: adapter port opened, waiting for a controller to be used", p->rid);
    else logf_("port %d: adapter found, virtual Xbox 360 pad created", p->rid);
#ifdef TS_VARIANT_EXCLUSIVE
    if (excl) exclusive_selftest(hi, p->rid);
#endif
    if (!start_read(p)) { disconnect(p, "read failed"); return false; }
    return true;
}

static void port_tick(Port *p, DWORD now)
{
    int large, small;
    if (!p->connected) return;
    ts_motors((int)p->rLarge, (int)p->rSmall, g_swap, g_minL, g_minS, g_smallOn, &large, &small);
    if (large != p->sentLarge || small != p->sentSmall) {
        if (write_motors(p, large, small)) {
            p->sentLarge = large; p->sentSmall = small; p->lastWrite = now;
            p->zerosLeft = (large || small) ? 0 : 2;
            logf_("port %d: rumble from game large=%d small=%d -> adapter large=%d small=%d", p->rid, (int)p->rLarge, (int)p->rSmall, large, small);
        }
    } else if ((large || small) && now - p->lastWrite >= 250) {
        if (write_motors(p, large, small)) p->lastWrite = now;
    } else if (p->zerosLeft > 0 && now - p->lastWrite >= 40) {
        write_motors(p, 0, 0); p->zerosLeft--; p->lastWrite = now;
    }
}

/* ---------------------------------------------------------------- settings file */
static void ini_path(char *out, size_t n)
{
    char *sl;
    GetModuleFileNameA(NULL, out, (DWORD)n);
    sl = strrchr(out, '\\');
    if (sl) sl[1] = 0; else out[0] = 0;
    strncat(out, "TwinShockXInput.ini", n - strlen(out) - 1);
}

static int clamp255(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

static void load_ini(void)
{
    char path[MAX_PATH], line[256]; FILE *f;
    ini_path(path, sizeof path);
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *eq, *k = line, *v;
        while (*k == ' ' || *k == '\t') k++;
        if (*k == ';' || *k == '#' || *k == '\r' || *k == '\n' || !*k) continue;
        eq = strchr(k, '=');
        if (!eq) continue;
        *eq = 0; v = eq + 1;
        for (char *e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--) *e = 0;
        if (!_stricmp(k, "ports")) g_ports = atoi(v);
        else if (!_stricmp(k, "deadzone")) g_dz = atof(v);
        else if (!_stricmp(k, "min_rumble")) g_minL = g_minS = clamp255(atoi(v));
        else if (!_stricmp(k, "min_large")) g_minL = clamp255(atoi(v));
        else if (!_stricmp(k, "min_small")) g_minS = clamp255(atoi(v));
        else if (!_stricmp(k, "small_on")) g_smallOn = clamp255(atoi(v));
        else if (!_stricmp(k, "swap_motors")) g_swap = atoi(v) ? 1 : 0;
        else if (!_stricmp(k, "exclusive")) g_exclusive = atoi(v) ? 1 : 0;
        else if (!_stricmp(k, "auto_hidhide")) g_autoHH = atoi(v) ? 1 : 0;
    }
    fclose(f);
}

static bool save_ini(void)
{
    char path[MAX_PATH]; FILE *f;
    ini_path(path, sizeof path);
    f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "; TwinShockXInput settings - restart the program after editing (Stop_TwinShockXInput.bat, then start it again)\n");
    fprintf(f, "ports=%d\n", g_ports);
    fprintf(f, "deadzone=%.2f\n", g_dz);
    fprintf(f, "; weakest drive value (0-255) at which each motor visibly turns; game effects are rescaled to start there\n");
    fprintf(f, "min_large=%d\nmin_small=%d\n", g_minL, g_minS);
    fprintf(f, "; small motor is on/off: a game value >= small_on switches it on (full strength). 0 = variable (old behaviour)\n");
    fprintf(f, "small_on=%d\n", g_smallOn);
    fprintf(f, "swap_motors=%d\n", g_swap);
#ifdef TS_VARIANT_EXCLUSIVE
    fprintf(f, "; 1 = open the adapter exclusively so other programs cannot see it; 0 = shared (raw adapter visible)\n");
    fprintf(f, "exclusive=%d\n", g_exclusive);
#else
    fprintf(f, "; 1 = set HidHide up automatically (one administrator prompt per adapter/folder); 0 = never touch HidHide\n");
    fprintf(f, "auto_hidhide=%d\n", g_autoHH);
#endif
    fclose(f);
    return true;
}

#ifndef TS_BACKGROUND
#include <conio.h>
/* Finds the weakest value at which each motor is felt, so weak game effects are not lost. */
static int rumble_test(void)
{
    HidInfo hi[MAXHID]; int n = enum_adapter(hi, MAXHID); const HidInfo *h1 = NULL;
    Port p; int found[2] = { 0, 0 };
    HANDLE m = CreateMutexA(NULL, TRUE, "Local\\TwinShockXInput");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { printf("TwinShockXInput is running. Run Stop_TwinShockXInput.bat first, then try again.\n"); return 1; }
    for (int i = 0; i < n; i++) if (hi[i].collection == 1 || hi[i].collection == 0) { h1 = &hi[i]; break; }
    if (!h1) { printf("Adapter not found. Is it plugged in? If HidHide hides it, add TwinShockXInput.exe to HidHide's application list.\n"); return 1; }
    memset(&p, 0, sizeof p);
    p.rid = 1;
    p.h = CreateFileA(h1->path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (p.h == INVALID_HANDLE_VALUE) { printf("Cannot open the adapter (error %lu). Close DirectXInput and other controller tools.\n", GetLastError()); return 1; }
    p.wov.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    printf("RUMBLE CALIBRATION - controller in port 1, analog mode on. Hold the controller loosely.\n");
    printf("Each motor starts very weak and gets stronger every second.\n");
    printf("Press SPACE the moment you FIRST feel it vibrate (Esc = skip this motor).\n");
    for (int motor = 0; motor < 1; motor++) {
        int key = 0;
        printf("\nLARGE (strong, low-frequency) motor: starting in 3 seconds...\n");
        Sleep(3000);
        while (_kbhit()) _getch();
        for (int v = 8; v <= 263 && !key; v += 8) {
            int vv = v > 255 ? 255 : v;           /* the ramp must end exactly at 255 */
            DWORD t0 = GetTickCount();
            write_motors(&p, vv, 0);
            printf("\r  strength %3d / 255   ", vv);
            while (GetTickCount() - t0 < 1100) {
                if (_kbhit()) { key = _getch(); if (key == 0 || key == 224) { _getch(); key = 0; } else { found[0] = (key == 27) ? 0 : vv; break; } }
                Sleep(15);
            }
        }
        write_motors(&p, 0, 0);
        if (found[0]) printf("\n  felt at %d\n", found[0]); else printf("\n  no value recorded\n");
        Sleep(1000);
    }
    /* The small motor is on/off and seems to look only at bit 0, so a ramp in steps of 8 never turns it on.
       Probe specific values instead and report which ones are felt. */
    {
        static const int probe[] = { 255, 1, 127, 64, 2, 128, 3, 200 };
        int felt[8] = { 0 }, any = 0;
        printf("\nSMALL (weak, high-frequency) motor: it is probably on/off. Each value is held for 2 seconds.\n");
        printf("Press SPACE if you feel it vibrate during that value, or just wait if you do not.\n");
        printf("Starting in 3 seconds...\n");
        Sleep(3000);
        while (_kbhit()) _getch();
        for (int i = 0; i < 8; i++) {
            DWORD t0 = GetTickCount();
            write_motors(&p, 0, probe[i]);
            printf("  small = %3d ... ", probe[i]);
            fflush(stdout);
            while (GetTickCount() - t0 < 2000) {
                if (_kbhit()) { int k = _getch(); if (k == 0 || k == 224) _getch(); else { felt[i] = 1; any = 1; } }
                Sleep(15);
            }
            printf("%s\n", felt[i] ? "FELT" : "not felt");
            write_motors(&p, 0, 0);
            Sleep(800);
        }
        printf("\nSmall motor summary: ");
        for (int i = 0; i < 8; i++) printf("%d=%s ", probe[i], felt[i] ? "felt" : "no");
        printf("\n");
        if (!any) printf("  The small motor never vibrated. Please send me this window's text.\n");
        else if (felt[0]) printf("  Full strength (255) works, so the program will drive the small motor on/off at 255.\n");
        found[1] = felt[0];
    }
    write_motors(&p, 0, 0);
    printf("\nResult: large motor minimum %d, small motor %s\n", found[0], found[1] ? "works (on/off)" : "not felt");
    if (found[0]) {
        int c;
        printf("Save the large motor minimum in TwinShockXInput.ini? (y/n) ");
        c = _getch();
        printf("%c\n", c);
        if (c == 'y' || c == 'Y') {
            g_minL = found[0];
            if (save_ini()) printf("Saved. Restart the background program: Stop_TwinShockXInput.bat, then start it again (or re-login).\n");
            else printf("Could not write the settings file (folder not writable?).\n");
        }
    }
    CloseHandle(p.h); ReleaseMutex(m);
    return 0;
}
#endif

static BOOL WINAPI on_ctrl(DWORD) { SetEvent(g_stop); return TRUE; }

/* ----------------------------------------------------------------- HidHide helpers */
static void exe_dir(char *out, size_t n)
{
    char *sl;
    GetModuleFileNameA(NULL, out, (DWORD)n);
    sl = strrchr(out, '\\');
    if (sl) sl[1] = 0; else out[0] = 0;
}

static bool find_hidhide_cli(char *cli, size_t n)
{
    const char *rel[2] = { "\\Nefarius Software Solutions\\HidHide\\HidHideCLI.exe", "\\Nefarius Software Solutions\\HidHide\\x64\\HidHideCLI.exe" };
    const char *env[2] = { "ProgramFiles", "ProgramW6432" };
    char pf[MAX_PATH];
    for (int e = 0; e < 2; e++) {
        DWORD len = GetEnvironmentVariableA(env[e], pf, sizeof pf);
        if (!len || len >= sizeof pf) continue;
        for (int r = 0; r < 2; r++) {
            char t[MAX_PATH];
            snprintf(t, sizeof t, "%s%s", pf, rel[r]);
            if (GetFileAttributesA(t) != INVALID_FILE_ATTRIBUTES) { snprintf(cli, n, "%s", t); return true; }
        }
    }
    return false;
}

static bool is_elevated(void)
{
    HANDLE t; TOKEN_ELEVATION e; DWORD n; bool r = false;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
        if (GetTokenInformation(t, TokenElevation, &e, sizeof e, &n)) r = e.TokenIsElevated != 0;
        CloseHandle(t);
    }
    return r;
}

/* run a console program without a window and capture its output */
static bool run_capture(const char *cmdline, char *out, size_t outn, DWORD *code, DWORD timeoutMs)
{
    SECURITY_ATTRIBUTES sa; HANDLE rd = NULL, wr = NULL; STARTUPINFOA si; PROCESS_INFORMATION pi;
    char cmd[4096]; DWORD n, avail; size_t used = 0;
    sa.nLength = sizeof sa; sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    if (out && outn) out[0] = 0;
    if (!CreatePipe(&rd, &wr, &sa, 65536)) return false;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = NULL;
    snprintf(cmd, sizeof cmd, "%s", cmdline);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { CloseHandle(rd); CloseHandle(wr); return false; }
    CloseHandle(wr);
    if (WaitForSingleObject(pi.hProcess, timeoutMs) != WAIT_OBJECT_0) { TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, 2000); }
    GetExitCodeProcess(pi.hProcess, code);
    while (out && outn > 1 && PeekNamedPipe(rd, NULL, 0, NULL, &avail, NULL) && avail) {
        char buf[1024];
        if (!ReadFile(rd, buf, sizeof buf, &n, NULL) || !n) break;
        for (DWORD i = 0; i < n && used < outn - 1; i++) out[used++] = buf[i];
        out[used] = 0;
    }
    CloseHandle(rd); CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return true;
}

static void log_lines(const char *prefix, const char *text)
{
    char line[512]; size_t k = 0;
    for (const char *c = text; ; c++) {
        if (*c == '\n' || *c == 0) {
            while (k && (line[k - 1] == '\r' || line[k - 1] == ' ')) k--;
            line[k] = 0;
            if (k) logf_("%s%s", prefix, line);
            k = 0;
            if (!*c) break;
        } else if (k < sizeof line - 1) line[k++] = *c;
    }
}

/* Runs this same exe with administrator rights (UAC prompt) and waits for it.
   returns the exit code, -2 = user declined, -1 = could not start, -3 = timed out */
static int run_elevated_self(const char *args, DWORD timeoutMs)
{
    SHELLEXECUTEINFOA sei; char self[MAX_PATH]; DWORD code = 1;
    GetModuleFileNameA(NULL, self, sizeof self);
    memset(&sei, 0, sizeof sei);
    sei.cbSize = sizeof sei; sei.fMask = SEE_MASK_NOCLOSEPROCESS; sei.lpVerb = "runas";
    sei.lpFile = self; sei.lpParameters = args; sei.nShow = SW_HIDE;
    if (!ShellExecuteExA(&sei)) return GetLastError() == ERROR_CANCELLED ? -2 : -1;
    if (!sei.hProcess) return -1;
    if (WaitForSingleObject(sei.hProcess, timeoutMs) != WAIT_OBJECT_0) { CloseHandle(sei.hProcess); return -3; }
    GetExitCodeProcess(sei.hProcess, &code);
    CloseHandle(sei.hProcess);
    return (int)code;
}

/* ------------------------------------------------------- "already configured" marker */
/* HidHide hides one device instance at a time, so the marker records this folder plus the adapter's
   instance ids. A different USB port or a moved folder changes the key and triggers one new set-up. */
static void make_key(const HidInfo *hi, int n, char *key, size_t kn)
{
    const char *inst[MAXHID]; char dir[MAX_PATH];
    exe_dir(dir, sizeof dir);
    for (char *c = dir; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
    for (int i = 0; i < n; i++) inst[i] = hi[i].instance;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (_stricmp(inst[i], inst[j]) > 0) { const char *t = inst[i]; inst[i] = inst[j]; inst[j] = t; }
    snprintf(key, kn, "%s", dir);
    for (int i = 0; i < n; i++) {
        size_t l = strlen(key); char *c;
        snprintf(key + l, kn - l, "|%s", inst[i]);
        for (c = key + l; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
    }
}

static bool marker_path(char *out, size_t n)
{
    char dir[MAX_PATH]; DWORD len = GetEnvironmentVariableA("LOCALAPPDATA", dir, sizeof dir);
    if (!len || len >= sizeof dir - 40) return false;
    strcat(dir, "\\TwinShockXInput");
    CreateDirectoryA(dir, NULL);
    snprintf(out, n, "%s\\hidhide_done.txt", dir);
    return true;
}

static bool marker_matches(const char *key)
{
    char path[MAX_PATH], buf[4096]; FILE *f; size_t n;
    if (!marker_path(path, sizeof path)) return false;
    f = fopen(path, "rb");
    if (!f) return false;
    n = fread(buf, 1, sizeof buf - 1, f); fclose(f);
    buf[n] = 0;
    while (n && (buf[n - 1] == '\r' || buf[n - 1] == '\n')) buf[--n] = 0;
    return strcmp(buf, key) == 0;
}

static void marker_write(const char *key)
{
    char path[MAX_PATH]; FILE *f;
    if (!marker_path(path, sizeof path)) return;
    f = fopen(path, "wb");
    if (f) { fputs(key, f); fclose(f); }
}

static void marker_delete(void)
{
    char path[MAX_PATH];
    if (marker_path(path, sizeof path)) DeleteFileA(path);
}

/* ------------------------------------------------------------------ HidHide set-up / undo */
static int hidhide_setup(bool undo)
{
    HidInfo hi[MAXHID]; int n = enum_adapter(hi, MAXHID);
    char cli[MAX_PATH], dir[MAX_PATH], cmd[4096], out[8192]; DWORD code = 1;
    const char *names[2] = { "TwinShockXInput.exe", "TwinShockXInputBG.exe" };
    const char *aopt = undo ? "--app-unreg" : "--app-reg", *dopt = undo ? "--dev-unhide" : "--dev-hide";
    if (!n && !undo) { logf_("HidHide: adapter not found (is it plugged in?)."); return 1; }
    if (!find_hidhide_cli(cli, sizeof cli)) {
        logf_("HidHide: HidHideCLI.exe not found - HidHide is not installed. Run Install_Requirements.bat.");
        return 1;
    }
    exe_dir(dir, sizeof dir);
    snprintf(cmd, sizeof cmd, "\"%s\"", cli);
    for (int i = 0; i < 2; i++) {      /* both programs must be allowed through the cloak (and ONLY these) */
        char f[MAX_PATH]; size_t l = strlen(cmd);
        snprintf(f, sizeof f, "%s%s", dir, names[i]);
        if (GetFileAttributesA(f) == INVALID_FILE_ATTRIBUTES) continue;
        snprintf(cmd + l, sizeof cmd - l, " %s \"%s\"", aopt, f);
        logf_("HidHide: %s %s", undo ? "remove from the application list:" : "allow:", f);
    }
    for (int i = 0; i < n; i++) {
        size_t l = strlen(cmd);
        snprintf(cmd + l, sizeof cmd - l, " %s \"%s\"", dopt, hi[i].instance);
        logf_("HidHide: %s %s", undo ? "unhide:" : "hide:", hi[i].instance);
    }
    if (!undo) strncat(cmd, " --cloak-on", sizeof cmd - strlen(cmd) - 1);
    if (!run_capture(cmd, out, sizeof out, &code, 30000)) {
        logf_("HidHide: could not start HidHideCLI (error %lu). Run this as Administrator.", GetLastError());
        return 1;
    }
    log_lines("HidHideCLI: ", out);
    if (code != 0) { logf_("HidHide: HidHideCLI returned %lu - if it complained about access, run this as Administrator.", code); return (int)code; }
    if (!undo) {
        char key[4096];
        make_key(hi, n, key, sizeof key);
        marker_write(key);
    } else marker_delete();
    if (!undo) logf_("HidHide: done.");
    else if (n == 0) logf_("HidHide: removed this folder's programs from the application list. The adapter was not found, so no device was unhidden - plug it in and run this again.");
    else logf_("HidHide: undone. Unplug and re-plug the adapter.");
    return 0;
}

static void hidhide_warn_steam(void)
{
    char cli[MAX_PATH], cmd[MAX_PATH + 32], out[8192]; DWORD code = 1;
    if (!find_hidhide_cli(cli, sizeof cli)) return;
    snprintf(cmd, sizeof cmd, "\"%s\" --app-list", cli);
    if (!run_capture(cmd, out, sizeof out, &code, 15000)) return;
    for (char *c = out; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
    if (strstr(out, "steam")) {
        logf_("HidHide: WARNING - a Steam program is on HidHide's application list, so Steam can still see the raw adapter.");
        logf_("         Open the HidHide Configuration Client, Applications tab, and remove steam.exe / steamwebhelper.exe.");
    }
}

static int hidhide_cmd(bool undo)
{
    int rc;
    open_log();
    if (!is_elevated()) {
        logf_("HidHide: this needs administrator rights. Use %s.bat (it asks for them).", undo ? "Undo_HidHide" : "Setup_HidHide");
        return 1;
    }
    rc = hidhide_setup(undo);
    if (rc == 0 && !undo) hidhide_warn_steam();
    return rc;
}

#ifdef TS_VARIANT_HIDHIDE
/* Called while the adapter is present but no port is open yet. */
static void hidhide_auto(const HidInfo *hi, int n)
{
    static bool warnedNoCli = false;
    char key[4096], cli[MAX_PATH]; int code;
    if (!g_autoHH || n <= 0) return;
    make_key(hi, n, key, sizeof key);
    if (!strcmp(key, g_hhTried) || marker_matches(key)) return;
    if (!find_hidhide_cli(cli, sizeof cli)) {
        if (!warnedNoCli) {
            logf_("HidHide is not installed, so the raw adapter stays visible to Steam and games (double controller).");
            logf_("         Run Install_Requirements.bat. Set auto_hidhide=0 in TwinShockXInput.ini to stop this message.");
            warnedNoCli = true;
        }
        return;
    }
    snprintf(g_hhTried, sizeof g_hhTried, "%s", key);          /* never ask twice for the same situation in one run */
    logf_("HidHide: this adapter/folder is not set up yet - asking for administrator permission once (UAC prompt)...");
    code = is_elevated() ? hidhide_setup(false) : run_elevated_self("--log-file --setup-hidhide", 120000);
    if (code == 0) {
        marker_write(key);
        logf_("HidHide: set up. If Steam was already running, exit Steam completely (tray icon -> Exit) and re-plug the adapter once.");
    } else if (code == -2) logf_("HidHide: administrator permission was declined - the raw adapter stays visible. Run Setup_HidHide.bat later to retry.");
    else if (code == -3) logf_("HidHide: timed out waiting for the administrator prompt. Run Setup_HidHide.bat to retry.");
    else logf_("HidHide: automatic set-up failed (code %d). See the lines above, or run Setup_HidHide.bat for details.", code);
}

static int hidhide_status(void)
{
    char cli[MAX_PATH], cmd[MAX_PATH + 40], out[8192]; DWORD code = 1;
    const char *opt[3] = { "--app-list", "--dev-list", "--cloak-state" };
    if (!find_hidhide_cli(cli, sizeof cli)) { printf("HidHideCLI.exe not found - HidHide is not installed.\n"); return 1; }
    for (int i = 0; i < 3; i++) {
        snprintf(cmd, sizeof cmd, "\"%s\" %s", cli, opt[i]);
        printf("\n> HidHideCLI %s\n", opt[i]);
        if (run_capture(cmd, out, sizeof out, &code, 15000)) printf("%s(exit code %lu)\n", out, code);
        else printf("could not run it\n");
    }
    return 0;
}
#endif

int main(int argc, char **argv)
{
    HANDLE mutex; bool warned = false, warnedBus = false; DWORD lastScan = 0;
#ifdef TS_VARIANT_EXCLUSIVE
    const DWORD scanMs = 500;    /* be quick: exclusive access only works if we open the adapter before anyone else */
#else
    const DWORD scanMs = 2000;
#endif
    load_ini();
    for (int a = 1; a < argc; a++) {
        if (!strcmp(argv[a], "--ports") && a + 1 < argc) g_ports = atoi(argv[++a]);
        else if (!strcmp(argv[a], "--deadzone") && a + 1 < argc) g_dz = atof(argv[++a]);
        else if (!strcmp(argv[a], "--min-rumble") && a + 1 < argc) g_minL = g_minS = clamp255(atoi(argv[++a]));
        else if (!strcmp(argv[a], "--min-large") && a + 1 < argc) g_minL = clamp255(atoi(argv[++a]));
        else if (!strcmp(argv[a], "--min-small") && a + 1 < argc) g_minS = clamp255(atoi(argv[++a]));
#ifndef TS_BACKGROUND
        else if (!strcmp(argv[a], "--rumble-test")) return rumble_test();
#endif
        else if (!strcmp(argv[a], "--small-on") && a + 1 < argc) g_smallOn = clamp255(atoi(argv[++a]));
        else if (!strcmp(argv[a], "--swap-motors")) g_swap = 1;
        else if (!strcmp(argv[a], "--quiet")) g_quiet = 1;
        else if (!strcmp(argv[a], "--exit")) {
            HANDLE q = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\TwinShockXInput.Quit");
            if (!q) { printf("TwinShockXInput is not running.\n"); return 1; }
            SetEvent(q); CloseHandle(q); printf("Stop signal sent.\n"); return 0;
        }
        else if (!strcmp(argv[a], "--log-file")) g_logFile = 1;
        else if (!strcmp(argv[a], "--undo-hidhide")) return hidhide_cmd(true);
#ifdef TS_VARIANT_HIDHIDE
        else if (!strcmp(argv[a], "--setup-hidhide")) return hidhide_cmd(false);
        else if (!strcmp(argv[a], "--hidhide-status")) return hidhide_status();
        else if (!strcmp(argv[a], "--no-auto-hidhide")) g_autoHH = 0;
#else
        else if (!strcmp(argv[a], "--exclusive")) g_exclusive = 1;
        else if (!strcmp(argv[a], "--shared")) g_exclusive = 0;
#endif
        else if (!strcmp(argv[a], "--list")) {
            HidInfo hi[MAXHID]; int n = enum_adapter(hi, MAXHID);
            printf("%d HID collection(s) for VID_04D9 PID_0002\n", n);
            for (int i = 0; i < n; i++) printf("  port %d  %s\n          %s\n", hi[i].collection, hi[i].instance, hi[i].path);
            return 0;
        } else {
#ifdef TS_VARIANT_HIDHIDE
            printf("usage: %s [--ports 1|2] [--deadzone 0.15] [--small-on N] [--min-rumble N | --min-large N --min-small N] [--rumble-test] [--swap-motors] [--no-auto-hidhide] [--quiet] | --list | --setup-hidhide | --undo-hidhide | --hidhide-status | --exit\n", argv[0]);
#else
            printf("usage: %s [--ports 1|2] [--deadzone 0.15] [--small-on N] [--min-rumble N | --min-large N --min-small N] [--rumble-test] [--swap-motors] [--exclusive | --shared] [--quiet] | --list | --undo-hidhide | --exit\n", argv[0]);
#endif
            return 2; }
    }
    if (g_ports < 1) g_ports = 1;
    if (g_ports > NPORT) g_ports = NPORT;
    if (g_dz < 0) g_dz = 0;
    if (g_dz > 0.6) g_dz = 0.6;

    mutex = CreateMutexA(NULL, TRUE, "Local\\TwinShockXInput");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { printf("TwinShockXInput is already running.\n"); return 1; }
    setvbuf(stdout, NULL, _IONBF, 0);
    open_log();
    g_stop = CreateEventA(NULL, TRUE, FALSE, "Local\\TwinShockXInput.Quit");
    g_rumbleEvt = CreateEventA(NULL, FALSE, FALSE, NULL);
    SetConsoleCtrlHandler(on_ctrl, TRUE);

    logf_("TwinShockXInput %s (%s) - Twin Shock adapter to virtual Xbox 360 pad (%d port%s)", TS_VERSION, TS_VARIANT_NAME, g_ports, g_ports > 1 ? "s" : "");
    logf_("settings: ports=%d deadzone=%.2f min_large=%d min_small=%d small_on=%d swap_motors=%d", g_ports, g_dz, g_minL, g_minS, g_smallOn, g_swap);
#ifdef TS_VARIANT_EXCLUSIVE
    logf_("exclusive=%d (the adapter is hidden from other programs only if this program opens it FIRST)", g_exclusive);
#else
    logf_("auto_hidhide=%d", g_autoHH);
#endif
    logf_("Close DirectXInput first: two programs must not drive the same adapter.");
    g_client = vigem_alloc();
    if (!g_client) { printf("out of memory\n"); return 1; }
    for (;;) {
        VIGEM_ERROR e = vigem_connect(g_client);
        if (VIGEM_SUCCESS(e)) break;
        if (!warnedBus) { logf_("ViGEmBus driver not available (error 0x%X). Run Install_Requirements.bat (installs Nefarius ViGEmBus). Retrying...", (unsigned)e); warnedBus = true; }
        if (WaitForSingleObject(g_stop, 3000) == WAIT_OBJECT_0) return 1;
    }
    for (int i = 0; i < NPORT; i++) {
        memset(&port[i], 0, sizeof port[i]);
        port[i].idx = i; port[i].rid = i + 1; port[i].h = INVALID_HANDLE_VALUE;
        port[i].rov.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
        port[i].wov.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    }

    while (WaitForSingleObject(g_stop, 0) != WAIT_OBJECT_0) {
        HANDLE ev[NPORT + 2]; int n = 0; DWORD now = GetTickCount(), timeout = 250, w;
        if (now - lastScan >= scanMs) {
            bool need = false;
            for (int i = 0; i < g_ports; i++) if (!port[i].connected) need = true;
            if (need) {
                HidInfo hi[MAXHID]; int nh = enum_adapter(hi, MAXHID);
#ifdef TS_VARIANT_HIDHIDE
                if (nh && !port[0].connected && !port[1].connected) { hidhide_auto(hi, nh); now = GetTickCount(); }
#endif
                if (nh) for (int i = 0; i < g_ports; i++) if (!port[i].connected) try_connect(&port[i], hi, nh, &warned);
            }
            lastScan = now;
        }
        for (int i = 0; i < NPORT; i++) {
            if (!port[i].connected) continue;
            if (port[i].reading) { ev[n] = port[i].rov.hEvent; n++; }
            if (port[i].sentLarge || port[i].sentSmall || port[i].zerosLeft || port[i].rLarge || port[i].rSmall) timeout = 20;
        }
        ev[n] = g_stop; n++;
        ev[n] = g_rumbleEvt; n++;
        w = WaitForMultipleObjects((DWORD)n, ev, FALSE, timeout);
        (void)w;
        for (int i = 0; i < NPORT; i++) {
            Port *p = &port[i]; DWORD got = 0;
            if (!p->connected || !p->reading) continue;
            if (WaitForSingleObject(p->rov.hEvent, 0) != WAIT_OBJECT_0) continue;
            p->reading = false;
            if (!GetOverlappedResult(p->h, &p->rov, &got, FALSE)) { disconnect(p, "adapter unplugged"); continue; }
            process_frame(p, p->rbuf, got);
            if (!start_read(p)) disconnect(p, "adapter unplugged");
        }
        now = GetTickCount();
        for (int i = 0; i < NPORT; i++) port_tick(&port[i], now);
    }
    for (int i = 0; i < NPORT; i++) disconnect(&port[i], "exiting");
    vigem_disconnect(g_client);
    vigem_free(g_client);
    ReleaseMutex(mutex);
    return 0;
}
