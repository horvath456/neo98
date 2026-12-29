/* SPDX-License-Identifier: GPL-2.0-or-later */
/* RunServicesOnce starts this program on the private Setup disk. Windows
   supplies the name and key from MSBATCH.INF and validates the key itself. */
#include "host_devices/guest_win32.h"

#define API(dll,ret,name,args) __declspec(dllimport) ret __stdcall name args
API(KERNEL32,void,Sleep,(U));
API(USER32,I,IsWindowEnabled,(H));
API(USER32,H,FindWindowExA,(H,H,S,S));
#undef API

/* SETUPX.DLL dialog control IDs and the standard property sheet buttons.
   These identify the pages without reading any translated text or edits. */
enum {
    PAGE_TITLE = 1070,
    NAME = 1025, COMPANY = 1011,
    LICENSE_TEXT = 617, ACCEPT = 618, DECLINE = 619,
    KEY_FIRST = 1058, KEY_LAST = 1062, REJECTED_KEY = 1066,
    WIZ_BITMAP = 145, WIZ_NEXT = 0x3024, WIZ_FINISH = 0x3025,
    DAYLIGHT_SAVING = 100, TIME_ZONE = 101, IDOK = 1,
    PSM_GETCURRENTPAGEHWND = 0x400 + 118,
    BM_CLICK = 0xf5, BM_GETCHECK = 0xf0
};

static void report(S event)
{
    /* Windows has yet to install its serial driver. Write the short
       milestone directly to QEMU's COM1 transmit register. */
    while (*event) {
        __asm__ volatile ("outb %0, %1" : : "a"(*event), "d"((unsigned short)0x3f8));
        ++event;
    }
}

static H visible(H window, I id)
{
    H control = GetDlgItem(window, id);
    return control && IsWindowVisible(control) ? control : 0;
}

/* Hardware detection reboots before TIMEDATE.CPL runs. Windows consumes
   the second RunServicesOnce entry even if the CD applies TimeZone silently. */
static void watch_next_boot(void)
{
    static const char command[] = "C:\\NEO98\\WIZARD.EXE";
    H key;
    if (RegCreateKeyExA((H)0x80000002, "Software\\Microsoft\\Windows\\CurrentVersion\\RunServicesOnce",
                        0, 0, 0, 2, 0, &key, 0) == 0) {
        RegSetValueExA(key, "NEO98Clock", 0, 1, (const unsigned char *)command, sizeof command);
        RegCloseKey(key);
    }
}

enum Page { UNKNOWN, USER_INFO, LICENSE, PRODUCT_KEY, FINISH, CLOCK };

static enum Page identify(H page, H finish, int submitted)
{
    if (!page || !IsWindowVisible(page))
        return UNKNOWN;
    if (visible(page, DAYLIGHT_SAVING) && visible(page, TIME_ZONE) &&
        FindWindowExA(page, 0, "ClockWndMain", 0) && FindWindowExA(page, 0, "CalWndMain", 0))
        return CLOCK;
    if (!visible(page, PAGE_TITLE))
        return UNKNOWN;
    if (visible(page, NAME) && visible(page, COMPANY))
        return USER_INFO;
    if (visible(page, LICENSE_TEXT) && visible(page, ACCEPT) && visible(page, DECLINE))
        return LICENSE;
    if (visible(page, KEY_FIRST) && visible(page, KEY_LAST))
        return PRODUCT_KEY;
    if (finish && submitted && visible(page, WIZ_BITMAP))
        return FINISH;
    return UNKNOWN;
}

void mainCRTStartup(void)
{
    static const char *const completed[] = {
        "", "NEO98_NAME_OK\r\n", "NEO98_LICENSE_OK\r\n",
        "NEO98_KEY_OK\r\n", "NEO98_WIZARD_OK\r\n", "NEO98_CLOCK_OK\r\n"
    };
    report("NEO98_WIZARD_STARTED\r\n");
    H previous = 0;
    enum Page pending = UNKNOWN;
    int submitted = 0;
    U attempts = 0, retry = 0, deadline = 0;
    enum { POLL_MS = 250, RETRY_TICKS = 20000 / POLL_MS, TIMEOUT_TICKS = 600000 / POLL_MS };
    /* The clock can appear late in hardware setup, or never. Only start
       the deadline once a wizard page appears. QEMU bounds the whole run. */
    for (U tick = 0; ; ++tick) {
        Sleep(POLL_MS);
        if (deadline && tick >= deadline) {
            report("NEO98_WIZARD_FAIL\r\n");
            break;
        }
        H window = GetForegroundWindow();
        if (!window || !IsWindowEnabled(window))
            continue;
        if (submitted && visible(window, REJECTED_KEY) && visible(window, IDOK)) {
            report("NEO98_KEY_REJECTED\r\n");
            break;
        }
        /* A posted click can take seconds to complete. Confirm the page
           has gone away before telling the host it succeeded. */
        if (pending && !IsWindowVisible(previous)) {
            report(completed[pending]);
            if (pending == FINISH) {
                watch_next_boot();
                break;
            }
            if (pending == CLOCK)
                break;
            pending = UNKNOWN;
            attempts = 0;
        }
        if (pending && tick < retry)
            continue;
        H finish = visible(window, WIZ_FINISH);
        H next = visible(window, WIZ_NEXT);
        H ok = visible(window, IDOK);
        if (!finish && !next && !ok)
            continue;
        H page = (H)SendMessageA(window, PSM_GETCURRENTPAGEHWND, 0, 0);
        enum Page kind = identify(page, finish, submitted);
        if (kind == UNKNOWN || (pending && page != previous))
            continue;
        if (!deadline)
            deadline = tick + TIMEOUT_TICKS;
        if (kind == LICENSE) {
            H accept = visible(page, ACCEPT);
            if (!SendMessageA(accept, BM_GETCHECK, 0, 0)) {
                PostMessageA(accept, BM_CLICK, 0, 0);
                continue;
            }
        }
        H button = next;
        if (kind == FINISH)
            button = finish;
        if (kind == CLOCK)
            button = ok;
        if (!button || !IsWindowEnabled(button))
            continue;
        if (attempts == 6) {
            report("NEO98_WIZARD_FAIL\r\n");
            break;
        }
        if (PostMessageA(button, BM_CLICK, 0, 0)) {
            if (kind == PRODUCT_KEY)
                submitted = 1;
            previous = page;
            pending = kind;
            retry = tick + RETRY_TICKS;
            ++attempts;
        }
    }
    ExitProcess(0);
}
