// SPDX-License-Identifier: GPL-2.0-or-later
// RunnerWindowsData::LoadWithFonts (tools/runner_windows_fonts.h): the
// catalogue of installed fonts is filled by an application, as at the start
// of a program; the runner borrows the step from a short-lived one.
#include "runner_windows_fonts.h"
#include "runner_windows_data.h"
#include <memory>
#define private public
#include "../src/x86_app.h"
#undef private

namespace RunnerWindowsData
{
bool LoadWithFonts()
{
    if (!Load())
        return false;
    // On the heap: an application is too large for the stack of a sanitized
    // runner's main.
    std::make_unique<X86::Application>(nullptr)->LoadInstalledFonts();
    return true;
}
}
