// SPDX-License-Identifier: GPL-2.0-or-later
// The fonts of a test runner that starts USER or makes a DC itself, before
// any program. Built as the hosts are (NEO98_RUNTIME_CONTENT,
// tools/runner_windows_data.h), GDI takes the default font of a DC and USER
// its system font, MS Sans Serif, out of the catalogue of installed fonts,
// which an application reads out of C:\WINDOWS\FONTS when it starts; the
// runner reads it the same way first. tools/runner_windows_fonts.cpp, which
// tools/runner_windows.py links into each runner it builds.
#pragma once

namespace RunnerWindowsData
{
// The tables and drive C: (Load), then the installed fonts; false, with the
// reason on stderr, without a drive.
bool LoadWithFonts();
}
