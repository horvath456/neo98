// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// What the Linux hosts print on SIGUSR1: every thread of every process, what it
// waits for and whether it could go on, then one line about the mouse. Include
// it after src/x86_app.h, as those hosts do.
#include "host_input_dump.h"
#include <cstdio>
namespace LinuxThreadDump
{
inline void DescribeProcess(X86::Application &app, unsigned slot)
{
    fprintf(stderr, "NEO98 Linux process=%u slot=%u name=%s state=%u calls=%u input=%u\n", app.ProcessId(),
            slot, app.program_name, app.Status(), app.ApiCalls(), app.input_count);
    if (app.Status() == X86::Application::Failed)
        fprintf(stderr, "NEO98 Linux process=%u failed: %s\n", app.ProcessId(), app.Error());
    for (unsigned i = 0; i < 16; ++i)
    {
        const auto &thread = app.threads[i];
        if (!thread.fiber)
            continue;
        const unsigned eip = app.ThreadEip(i);
        fprintf(
            stderr,
            "NEO98 Linux thread=%u block=%u wait=%08x done=%u waiting=%u pending=%08x eip=%08x runnable=%u depth=%u window=%x messages=%x-%x\n",
            thread.id, thread.block, thread.wait_handle, thread.done, thread.waiting, thread.pending, eip,
            app.Runnable(i), thread.depth, thread.message_window, thread.message_minimum, thread.message_maximum);
        if (eip >= X86::Application::GateBase && eip < X86::Application::GateBase + app.import_count * 16 &&
            !((eip - X86::Application::GateBase) & 15))
            fprintf(stderr, "NEO98 Linux gate=%s!%s\n",
                    app.imports[(eip - X86::Application::GateBase) / 16].dll,
                    app.imports[(eip - X86::Application::GateBase) / 16].name);
    }
}
inline void Print(X86::Application &first)
{
    DescribeProcess(first, 0);
    for (unsigned i = 0; i < X86::Application::ChildCapacity; ++i)
    {
        bool done = false;
        if (auto *child = first.ChildApplication(i, done); child && !done)
            DescribeProcess(*child, i + 1);
    }
    HostDumpInput();
    fflush(stdout);
}
}
