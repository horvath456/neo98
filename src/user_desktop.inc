// SPDX-License-Identifier: GPL-2.0-or-later
// The text of the safe mode, string 521 of USER.EXE of the drive; it is not
// part of a saved machine, whose own metric says whether it is drawn.
static char safe_mode_text[64] = "Safe mode";
bool SafeMode() { return User::SystemSettings().metrics[67] != 0; }
void SetSafeMode() { safe_mode_start = true; User::SystemSettings().metrics[67] = 1; }
void SetSafeModeText(const char *text) { snprintf(safe_mode_text, sizeof safe_mode_text, "%s", text); }
// Windows 98 writes it into every corner of the screen over the background,
// in the font a new DC has: black, and white two pixels up and to the left.
static void PaintSafeMode(unsigned dc, const Gdi::RECT &clip)
{
    const auto &s = User::SystemSettings();
    const unsigned fresh = Gdi::CreateCompatibleDC(dc);
    if (!fresh) return;
    const unsigned old = Gdi::SelectObject(dc, Gdi::GetCurrentObject(fresh, 6));
    const int length = int(strlen(safe_mode_text));
    Gdi::SIZE size = {};
    if (old && Gdi::GetTextExtentPoint32A(dc, safe_mode_text, length, &size))
    {
        const int mode = Gdi::SetBkMode(dc, 1);
        const unsigned color = Gdi::GetTextColor(dc);
        for (unsigned corner = 0; corner < 4; ++corner)
        {
            const int x = corner & 1 ? s.monitor[2] - size.cx : s.monitor[0];
            const int y = corner & 2 ? s.monitor[3] - size.cy : s.monitor[1];
            if (x - 2 >= clip.right || y - 2 >= clip.bottom || x + size.cx <= clip.left || y + size.cy <= clip.top)
                continue;
            Gdi::SetTextColor(dc, 0);
            Gdi::TextOutA(dc, x, y, safe_mode_text, length);
            Gdi::SetTextColor(dc, 0xffffff);
            Gdi::TextOutA(dc, x - 2, y - 2, safe_mode_text, length);
        }
        Gdi::SetTextColor(dc, color);
        Gdi::SetBkMode(dc, mode);
    }
    if (old) Gdi::SelectObject(dc, old);
    Gdi::DeleteDC(fresh);
}
// USER dispatches to the background brush or the bitmap painter.
// The bitmap can be tiled or centered. The target
// DC's clip remains in force for every blit.
unsigned PaintDesktop(unsigned dc)
{
    auto &s = User::SystemSettings();
    Gdi::RECT clip = {};
    if (!Gdi::GetClipBox(dc, &clip)) return 0;
    const unsigned color = Win98Frame::SystemColors()[1];
    unsigned brush = Gdi::CreateSolidBrush(Gdi::RGB(color >> 16, color >> 8, color));
    const bool filled = Gdi::FillRect(dc, &clip, brush);
    Gdi::DeleteObject(brush);
    if (!filled) return 0;
    int width = 0, height = 0;
    if (s.wallpaper_bitmap && Gdi::BitmapDimensions(s.wallpaper_bitmap, width, height))
    {
        unsigned source = Gdi::CreateCompatibleDC(dc);
        unsigned old = source ? Gdi::SelectObject(source, s.wallpaper_bitmap) : 0;
        if (old)
        {
            if (s.wallpaper_style & 1)
            {
                int x = s.monitor[0], y = s.monitor[1];
                while (x + width < clip.left) x += width;
                while (x > clip.left) x -= width;
                while (y + height < clip.top) y += height;
                while (y > clip.top) y -= height;
                for (int row = y; row < clip.bottom; row += height)
                    for (int col = x; col < clip.right; col += width)
                        Gdi::BitBlt(dc, col, row, width, height, source, 0, 0, 0x00cc0020);
            }
            else
            {
                const int x = (s.monitor[0] + s.monitor[2] - width) / 2;
                const int y = (s.monitor[1] + s.monitor[3] - height) / 2;
                Gdi::BitBlt(dc, x, y, width, height, source, 0, 0, 0x00cc0020);
            }
            Gdi::SelectObject(source, old);
        }
        if (source) Gdi::DeleteDC(source);
    }
    if (SafeMode()) PaintSafeMode(dc, clip);
    return 1;
}
