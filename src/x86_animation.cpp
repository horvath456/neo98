// SPDX-License-Identifier: GPL-2.0-or-later
// The animation of a window's caption that USER draws on the screen itself:
// DrawAnimatedRects with IDANI_CAPTION, and the same on a minimize and on a
// restore out of the minimized state when "MinAnimate" is set
// (SPI_SETANIMATION, "Animate windows, menus and lists" on the Effects
// page). Measured in Windows 98 SE under QEMU, frame by frame:
//
//   - USER draws the window's caption, active, with its icon and its text
//     and the gradient when the captions have one, into a bitmap as wide as
//     the wider of the two rectangles and one pixel lower than
//     SM_CYCAPTION, and blits it to the screen over the place it saved first;
//   - a rectangle taller than a caption stands for a window: its caption
//     begins inside the window's border;
//   - for 250 ms it waits for each new millisecond, puts back what it saved,
//     saves the new place and blits the caption there: left, top and width
//     go from the first rectangle to the second in a straight line by the
//     time gone by, the left part of the caption at the width of the moment;
//   - at the end it puts back what it saved. The window stays where it was
//     while the caption flies; a minimize hides it afterwards, a restore
//     shows it afterwards.
//
// Without "MinAnimate" DrawAnimatedRects answers FALSE and draws nothing; with
// it, IDANI_OPEN and IDANI_CLOSE answer TRUE and draw nothing either.
#include "x86_app.h"
#include "user_settings.h"
#include <string.h>
namespace X86 {
namespace {
constexpr unsigned AnimationTime = 250;
} // namespace
// The width of the border a window's caption begins inside.
int Application::CaptionInset(unsigned style, unsigned extended)
{
    if (style & 0x40000)                        // WS_THICKFRAME
        return int(SystemMetric(32));     // SM_CXFRAME
    if ((style & 0x400000) || (extended & 1))   // WS_DLGFRAME, WS_EX_DLGMODALFRAME
        return int(SystemMetric(7));      // SM_CXDLGFRAME
    if (style & 0x800000)                       // WS_BORDER
        return int(SystemMetric(5));      // SM_CXBORDER
    return 0;
}
bool Application::AnimateCaption(unsigned hwnd, const Gdi::RECT &from, const Gdi::RECT &to)
{
    const int caption = int(SystemMetric(4));   // SM_CYCAPTION
    const int height = caption - 1;
    if (height <= 0) return false;
    const int inset = CaptionInset(User::Style(hwnd), User::ExtendedStyle(hwnd));
    int x0 = from.left, y0 = from.top, w0 = from.right - from.left;
    int x1 = to.left, y1 = to.top, w1 = to.right - to.left;
    if (from.bottom - from.top > caption) { x0 += inset; y0 += inset; w0 -= 2 * inset; }
    if (to.bottom - to.top > caption) { x1 += inset; y1 += inset; w1 -= 2 * inset; }
    if (w0 < 1) w0 = 1;
    if (w1 < 1) w1 = 1;
    const int width = w0 > w1 ? w0 : w1;
    const unsigned error = last_error;
    const unsigned zero[] = {0};
    const unsigned screen = Api("GetDC", zero);
    if (!screen) return false;
    const unsigned dc_args[] = {screen};
    const unsigned picture_dc = GdiApi("CreateCompatibleDC", dc_args), saved_dc = GdiApi("CreateCompatibleDC", dc_args);
    const unsigned size[] = {screen, unsigned(width), unsigned(height)};
    const unsigned picture = GdiApi("CreateCompatibleBitmap", size), saved = GdiApi("CreateCompatibleBitmap", size);
    const unsigned rect = Allocate(16);
    bool drawn = false;
    if (picture_dc && saved_dc && picture && saved && rect)
    {
        const unsigned select_picture[] = {picture_dc, picture}, select_saved[] = {saved_dc, saved};
        const unsigned old_picture = GdiApi("SelectObject", select_picture);
        const unsigned old_saved = GdiApi("SelectObject", select_saved);
        const unsigned bounds[4] = {0, 0, unsigned(width), unsigned(height)};
        Store(rect, bounds, sizeof bounds);
        // DC_ACTIVE | DC_ICON | DC_TEXT, and DC_GRADIENT with the captions'.
        const unsigned flags = 0x0d | (User::SystemSettings().gradient_captions ? 0x20 : 0);
        const unsigned draw[] = {hwnd, picture_dc, rect, flags};
        Api("DrawCaption", draw);
        const auto blit = [&](unsigned to_dc, int x, int y, int w, unsigned from_dc, int sx, int sy) {
            const unsigned args[] = {to_dc, unsigned(x), unsigned(y), unsigned(w), unsigned(height), from_dc,
                                     unsigned(sx), unsigned(sy), 0xcc0020};
            GdiApi("BitBlt", args);
        };
        int x = x0, y = y0, w = w0;
        blit(saved_dc, 0, 0, w, screen, x, y);
        blit(screen, x, y, w, picture_dc, 0, 0);
        const unsigned long long start = Now();
        for (;;)
        {
            const unsigned elapsed = unsigned((Now() - start) / 1000);
            if (elapsed > AnimationTime || state == Failed || state == Exited) break;
            const int nx = x0 + int((long long)(x1 - x0) * elapsed / AnimationTime);
            const int ny = y0 + int((long long)(y1 - y0) * elapsed / AnimationTime);
            const int nw = w0 + int((long long)(w1 - w0) * elapsed / AnimationTime);
            if (nx != x || ny != y || nw != w)
            {
                blit(screen, x, y, w, saved_dc, 0, 0);
                x = nx;
                y = ny;
                w = nw < 1 ? 1 : nw;
                blit(saved_dc, 0, 0, w, screen, x, y);
                blit(screen, x, y, w, picture_dc, 0, 0);
            }
            // The next millisecond; the host shows the screen meanwhile.
            const unsigned one[] = {1};
            Api("Sleep", one);
        }
        blit(screen, x, y, w, saved_dc, 0, 0);
        drawn = true;
        const unsigned back_picture[] = {picture_dc, old_picture}, back_saved[] = {saved_dc, old_saved};
        GdiApi("SelectObject", back_picture);
        GdiApi("SelectObject", back_saved);
    }
    if (rect) Free(rect);
    const unsigned objects[] = {picture, saved}, dcs[] = {picture_dc, saved_dc};
    for (unsigned object : objects)
        if (object) { const unsigned args[] = {object}; GdiApi("DeleteObject", args); }
    for (unsigned dc : dcs)
        if (dc) { const unsigned args[] = {dc}; GdiApi("DeleteDC", args); }
    const unsigned release[] = {0, screen};
    Api("ReleaseDC", release);
    last_error = error;
    return drawn;
}
// "Animate windows, menus and lists" (bit 2 of the preferences mask,
// SPI_SETCOMBOBOXANIMATION): Windows 98 slides the drop-down list of a combo
// box in for 175 ms, down from the box or up when it opens above, as
// AnimateWindow with AW_SLIDE does: a growing part of the list's picture, its
// far edge first; CB_SHOWDROPDOWN returns once the list is down
// (tools/control_animation_fixture.c). The list is shown and paints as
// always; USER lays the step of each moment over it (ShowScreenOverlay), the
// list's last rows at the top of its place when it slides down, its first
// rows at the bottom when it slides up, the screen as it was under the rest.
void Application::SlideWindowIn(unsigned hwnd, const unsigned (&show)[7], bool upward, unsigned time)
{
    Gdi::RECT rect{};
    User::Render();
    const unsigned under = User::GetWindowRect(hwnd, &rect) ? User::SaveScreenPicture(rect) : 0;
    const unsigned picture = under ? User::NewScreenPicture(rect) : 0;
    if (!picture)
    {
        User::FreeScreenPicture(under);
        Api("SetWindowPos", show);
        return;
    }
    const int height = rect.bottom - rect.top;
    // Nothing of the list yet; the composition takes its picture.
    User::ShowScreenOverlay(rect, under, 0, height, 0, 0, picture);
    Api("SetWindowPos", show);
    User::UpdateControl(hwnd);
    User::Render();
    const unsigned long long start = Now();
    for (;;)
    {
        const unsigned elapsed = unsigned((Now() - start) / 1000);
        if (elapsed >= time || state == Failed || state == Exited || !User::IsWindow(hwnd)) break;
        const int shown = int((long long)height * elapsed / time);
        if (upward) User::ShowScreenOverlay(rect, under, 0, height - shown, picture, 0);
        else User::ShowScreenOverlay(rect, picture, height - shown, shown, under, shown);
        const unsigned one[] = {1};
        Api("Sleep", one);
    }
    User::EndScreenOverlay();
    User::FreeScreenPicture(picture);
    User::FreeScreenPicture(under);
}
// "Animate windows, menus and lists" (bit 3, SPI_SETLISTBOXSMOOTHSCROLLING):
// a list box scrolls a line or a page with ScrollWindowEx and SW_SMOOTHSCROLL.
// USER scrolls a tenth of the distance first, at least a pixel, and sizes the
// steps after it so that the whole scroll lasts 200 ms (measured in Windows
// 98 SE under QEMU: a page of 11 rows in about 210 ms, a line of 13 rows in
// about 150 ms). The list paints whole rows only; the steps between are made
// of its picture before and after (USER's overlay): at an offset of d pixels
// of D, down the list, the old rows from d on and then the first d of those
// the new picture adds; up, the new rows on top and the old ones below.
void Application::SmoothScroll(unsigned hwnd, unsigned before, const Gdi::RECT &rect, int distance)
{
    const int height = rect.bottom - rect.top, total = distance < 0 ? -distance : distance;
    const unsigned after = total && total < height ? User::NewScreenPicture(rect) : 0;
    if (!after) return;
    const int first = total / 10 > 0 ? total / 10 : 1;
    auto step = [&](int offset) {
        if (distance > 0) User::ShowScreenOverlay(rect, before, offset, height - offset, after, height - total);
        else User::ShowScreenOverlay(rect, after, total - offset, offset, before, 0);
    };
    // The old picture while the composition takes the new one.
    User::ShowScreenOverlay(rect, before, 0, height, 0, 0, after);
    User::UpdateControl(hwnd);
    User::Render();
    constexpr unsigned time = 200;
    const unsigned long long start = Now();
    for (;;)
    {
        const unsigned elapsed = unsigned((Now() - start) / 1000);
        if (elapsed >= time || state == Failed || state == Exited || !User::IsWindow(hwnd)) break;
        int offset = int((long long)total * elapsed / time);
        step(offset < first ? first : offset);
        const unsigned one[] = {1};
        Api("Sleep", one);
    }
    User::EndScreenOverlay();
    User::FreeScreenPicture(after);
}
// DrawAnimatedRects(hwnd, idAni, lprcFrom, lprcTo).
unsigned Application::DrawAnimatedRectsApi(const unsigned *a)
{
    // A journal playback hook set, or gone less than 2048 ms ago, answers as
    // the switch off does: USER takes the same way out for both.
    if (!User::SystemSettings().min_animate || User::JournalPlaybackQuiet()) return 0;
    if (a[1] != 3) return 1;   // IDANI_CAPTION alone draws
    Gdi::RECT from{}, to{};
    if (!a[2] || !a[3] || !Read(a[2], &from, sizeof from) || !Read(a[3], &to, sizeof to)) return 1;
    AnimateCaption(a[0], from, to);
    return 1;
}
} // namespace X86
