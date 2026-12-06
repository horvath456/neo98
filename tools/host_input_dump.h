// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// One line about the mouse for the thread dump of SIGUSR1 (both hosts): where
// the pointer is, the buttons USER takes as held, the ClipCursor rectangle,
// a move or size loop, and the top-level window under the pointer with its
// thread. A part of the screen that takes no clicks (the taskbar's strip
// once, with every other place answering) is told apart this way: a clip
// that ends above it, a button held since a press whose release was lost,
// a loop that did not end, or a window over it that is not the one drawn.
#include <cstdio>
#include "../src/user.h"

inline void HostDumpInput()
{
    Gdi::POINT at{};
    User::CursorPosition(&at);
    Gdi::RECT clip{};
    const bool clipped = User::PointerClipActive() && User::PointerClip(&clip);
    const User::HWND under = User::ChildWindowFromPoint(User::GetDesktopWindow(), at.x, at.y);
    const User::HWND foreground = User::GetForegroundWindow();
    printf("NEO98 HOST INPUT pointer=%d,%d buttons=%u clip=%s%d,%d,%d,%d track=%u window=%x under=%x thread=%u foreground=%x thread=%u\n",
           at.x, at.y, User::PhysicalMouseButtons(), clipped ? "" : "none ", clip.left, clip.top, clip.right, clip.bottom,
           User::FrameTrackActive() ? 1u : 0u, User::SizeMoveWindow(), under, under ? User::WindowThread(under) : 0u,
           foreground, foreground ? User::WindowThread(foreground) : 0u);
}
