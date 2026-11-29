// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/x86_app.h"
#include <cassert>
#include <cstdio>
#include <vector>
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_data.h"
#endif

static std::vector<unsigned char> load(const char *path)
{
    FILE *file = fopen(path, "rb");
    assert(file);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    std::vector<unsigned char> data(size);
    assert(fread(data.data(), 1, size, file) == size_t(size));
    fclose(file);
    return data;
}

int main(int argc, char **argv)
{
#ifdef NEO98_RUNTIME_CONTENT
    // The tables of src/ out of setup's drive C:, which is mounted as well.
    if (!RunnerWindowsData::Load()) return 1;
#endif

    assert(argc == 3);
    auto executable = load(argv[1]);
    auto font = load(argv[2]);
    X86::Application app(nullptr);
    assert(app.Start(executable.data(), executable.size(), font.data(), font.size(),
                     "CONTEXT.EXE", "CONTEXT"));
    for (unsigned i = 0; i < 4000 && app.Status() != X86::Application::Exited &&
         app.Status() != X86::Application::Failed; ++i)
        app.Pump(32);
    if (app.Status() != X86::Application::Exited || app.ExitCode())
        fprintf(stderr, "WINDOW CONTEXT HELP FAIL state=%u code=%u error=%s\n",
                app.Status(), app.ExitCode(), app.Error());
    const bool passed = app.Status() == X86::Application::Exited && !app.ExitCode();
    printf("WINDOW CONTEXT HELP %s calls=%u callbacks=%u\n",
           passed ? "PASS" : "FAIL", app.ApiCalls(), app.Callbacks());
    assert(!User::LiveWindows());
    return passed ? 0 : 1;
}
