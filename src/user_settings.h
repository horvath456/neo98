// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "win98_metrics.h"
#include "win98_parameters.h"
namespace User
{
// New display/input environment for NEO98's current 800x600 desktop. These
// defaults are not captured live settings from the original Windows machine.
struct Settings final : Win98Parameters::Environment, Win98Metrics::Environment
{
    unsigned short metrics[82] = {};
    unsigned short expected = 0x400, border = 1;
    // Monitor records contain the display rectangle and the work-area rectangle.
    // The work area is mutable so the shell can reserve taskbar space.
    short monitor[4] = {0, 0, 800, 600}, work[4] = {0, 0, 800, 600};
    // DS:DAh, DCh and DEh: the timeouts in seconds of the screen saver, low
    // power and power off; a negative value is an inactive one (USER). Read at start from HKCU\Control Panel\Desktop.
    short saver[3] = {0, 0, 0};
    // SPI_SCREENSAVERRUNNING (61h) keeps it at DS:28Ch, inverted.
    bool saver_running = false;
    // What USER measures of the fonts it makes for the parts of a window
    // (USER): the height of the cell, the average width
    // of a character, and for the menu font the external leading, the
    // overhang and the ascent. The values here are those of MS Sans Serif 8
    // at 96 dots per inch, which stand while no font has been made.
    struct FontCell
    {
        short height = 13, average = 6, external = 0, overhang = 0, ascent = 11;
    };
    FontCell caption_cell = {13, 7, 0, 0, 11}, small_cell, menu_cell;
    unsigned mouse_speed = 10;
    unsigned mouse_trails = 0; // SPI_SETMOUSETRAILS, src/user_cursor.inc
    // DS:D8h: the typematic word of the keyboard, the speed in the low five
    // bits (31 the fastest) and the delay in bits 5 and 6. USER starts with
    // 15 and leaves the keyboard alone when no speed is stored; `typematic`
    // says that Windows has set the keyboard (src/x86_control_panel.inc).
    unsigned short keyboard = 15;
    bool typematic = false;
    // The two thresholds and the speed of SPI_GETMOUSE, the lines of one
    // notch of the wheel, the delay of a submenu in milliseconds and DS:1A4h,
    // whether MessageBeep sounds. Without stored mouse settings Windows 98 SE
    // and 95 OSR2 answer SPI_GETMOUSE with 2, 0 and 1 (measured under QEMU
    // on setup's drives, which store none).
    unsigned short mouse[3] = {2, 0, 1};
    unsigned short wheel_lines = 3, menu_show_delay = 400, beep = 1;
    // DS:234h, "show window contents while dragging" (it needs the Plus
    // module at DS:264h as well), DS:1A6h, whether minimizing is animated,
    // and DS:1B6h, the switches of "UserPreferencemask": bit n is the pair
    // of actions 1000h + 2n (get) and 1001h + 2n (set).
    unsigned short drag_full = 0, min_animate = 1;
    unsigned preferences = 0;
    // DS:1BEh, 1C6h and 1CEh, the values of the actions from 2000h (get
    // 2000h + 2n, set 2001h + 2n): the time-out of the foreground lock in
    // milliseconds, the time-out of active window tracking and how often the
    // taskbar flashes the button of a program refused the foreground. USER
    // reads them at start from HKCU\Control Panel\Desktop
    // (ForegroundLockTimeout, ActiveWndTrkTimeout, ForegroundFlashCount, four
    // bytes each).
    unsigned foreground[3] = {15000, 0, 3};
    bool gradient_captions = true;
    // DS:264h, the COOL.DLL module USER loads at start.
    unsigned short plus = 0;
    bool plus_checked = false;
    // The display mode of HKCC\Display\Settings is read once, at the first
    // process of a desktop session (src/x86_user_session.cpp).
    bool display_checked = false;
    // USER-owned wallpaper, independent of the process applying SPI.
    unsigned wallpaper_bitmap = 0, wallpaper_style = 0;
    bool wallpaper_checked = false;
    // The pointer scheme (HKCU\Control Panel\Cursors and Icons) is loaded
    // once a session, by the first process that loads its system images.
    bool cursor_scheme_checked = false, icon_scheme_checked = false;
    explicit Settings(unsigned version = 0x400) : expected(version)
    {
        metrics[0] = metrics[78] = 800;
        metrics[1] = metrics[79] = 600;
        metrics[5] = metrics[6] = metrics[19] = metrics[80] = metrics[81] = 1;
        metrics[7] = metrics[8] = metrics[43] = 3;
        metrics[11] = metrics[12] = metrics[13] = metrics[14] = 32;
        // The box of a double click is 4 pixels, that of the start of a drag
        // 2, without DoubleClickWidth and DragWidth in the registry (USER).
        metrics[36] = metrics[37] = 4;
        metrics[68] = metrics[69] = 2;
        metrics[38] = metrics[39] = 75;
        metrics[45] = metrics[46] = 2;
        metrics[47] = metrics[57] = 160;
        metrics[48] = 24;
        metrics[56] = 8;
        metrics[71] = metrics[72] = 13;
        metrics[75] = 1; // Native input delivers mouse-wheel messages.
        // SM_NETWORK: Windows 98 SE answers 2 (measured,
        // tools/shell_walk_fixture.c); Explorer shows "Log Off <user>..." in
        // the Start menu only with that bit.
        metrics[63] = 2;
        DefaultFonts();
        // The sizes of Windows 98 at 96 dots per inch, as its Setup writes
        // them under WindowMetrics (Application::LoadWindowMetrics): border
        // 1, scroll bars 16, caption buttons 18, small caption buttons 13 by
        // 15, menu bar 18.
        Win98Metrics::ApplyNonClientMetrics(*this, {1, 16, 16, 18, 18, 13, 15, 18, 18});
    }
    void SetWord(unsigned offset, unsigned short value) override
    {
        if (offset >= 0x2de && offset < 0x382 && !(offset & 1))
            metrics[(offset - 0x2de) / 2] = value;
        else if (offset == 0x1014)
            border = value;
        else if (offset >= 0x11b2 && offset < 0x11ba)
            monitor[(offset - 0x11b2) / 2] = short(value);
        else if (offset >= 0x11ba && offset < 0x11c2)
            work[(offset - 0x11ba) / 2] = short(value);
        else if (offset == 0x264)
            plus = value;
        else if (offset == 0xda || offset == 0xdc || offset == 0xde)
            saver[(offset - 0xda) / 2] = short(value);
    }
    unsigned short ExpectedVersion() const override { return expected; }
    // The display of this port can go to low power and off (a black screen
    // until the next input, src/x86_screen_saver.cpp), so VDD function 91h
    // answers both states.
    unsigned PowerStates() const override { return 0xc; }
    unsigned PenWindows() override { return 0; }
    unsigned short Word(unsigned offset) const override
    {
        if (offset >= 0x2de && offset < 0x382 && !(offset & 1))
            return metrics[(offset - 0x2de) / 2];
        if (offset >= 0x11b2 && offset < 0x11ba)
            return (unsigned short)monitor[(offset - 0x11b2) / 2];
        if (offset >= 0x11ba && offset < 0x11c2)
            return (unsigned short)work[(offset - 0x11ba) / 2];
        switch (offset)
        {
        case 0x1a4:
            return beep;
        case 0xd8:
            return keyboard;
        case 0xda:
        case 0xdc:
        case 0xde:
            return (unsigned short)saver[(offset - 0xda) / 2];
        case 0x1014:
            return border;
        case 0x24c:
            return 1;
        case 0x264:
            return plus;
        case 0x234:
            return drag_full;
        case 0x1a6:
            return min_animate;
        case 0x6e8:
        case 0x6ea:
            return 4;
        case 0xedc:
            return (unsigned short)caption_cell.average; // the average width of the caption font
        case 0x86a:
        case 0x86c:
        case 0x86e:
            return mouse[(offset - 0x86a) / 2];
        case 0x1a8:
            return 0x501; // Menu.
        case 0x1ac:
            return 0x502; // Caption.
        case 0x1ae:
            return 0x503; // Small caption.
        case 0x1b0:
            return 0x504; // Icon title.
        case 0x1b2:
            return 0x505; // Status.
        case 0x1b4:
            return 0x506; // Message.
        default:
            return 0;
        }
    }
    bool Font(unsigned handle, unsigned char (&out)[50]) const override
    {
        if (handle < 0x501 || handle > 0x506)
            return false;
        for (unsigned i = 0; i < 50; ++i)
            out[i] = fonts[handle - 0x501][i];
        return true;
    }
    // SPI_SETNONCLIENTMETRICS and SPI_SETICONTITLELOGFONT replace these records.
    // The handles stay synthetic; no GDI object is created for them.
    bool SetFont(unsigned handle, const unsigned char *logfont)
    {
        if (handle < 0x501 || handle > 0x506 || !logfont)
            return false;
        for (unsigned i = 0; i < 50; ++i)
            fonts[handle - 0x501][i] = logfont[i];
        return true;
    }
    unsigned char fonts[6][50] = {};
    void DefaultFonts()
    {
        for (unsigned handle = 0x501; handle <= 0x506; ++handle)
        {
            auto &out = fonts[handle - 0x501];
            for (auto &b : out)
                b = 0;
            const unsigned height = (unsigned short)-11, weight = handle == 0x502 ? 700 : 400;
            out[0] = (unsigned char)height;
            out[1] = height >> 8;
            out[8] = weight;
            out[9] = weight >> 8;
            const char face[] = "MS Sans Serif";
            for (unsigned i = 0; i < sizeof face; ++i)
                out[18 + i] = face[i];
        }
    }
};
Settings &SystemSettings();
// A font of NONCLIENTMETRICS as a GDI font: the LOGFONT16 with its height in
// pixels. The provider is the font mapper of the installation; without one
// the built-in MS Sans Serif stands for every font.
using MetricFontProvider = unsigned (*)(const unsigned char *logfont16);
void SetMetricFontProvider(MetricFontProvider);
// The fonts USER draws with: 0x501 menu, 0x502 caption, 0x503 small caption,
// 0x507 the menu font made bold for a default item.
unsigned MetricFont(unsigned handle);
// USER: makes the fonts of the settings anew, measures them, holds the
// sizes to them (Win98Metrics::HoldNonClient) and takes them over.
void ApplyNonClientMetrics(Win98Metrics::NonClient);
} // namespace User
