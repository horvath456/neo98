// SPDX-License-Identifier: GPL-2.0-or-later
// HKCU\Keyboard Layout as tools/host_keymap_machine.h reads and writes it: a
// second layout of a language is a key of Substitutes with the number as its
// default value, as MULTILNG.INF of the Dutch CD writes it and USER reads it.
// Run by tools/test_host_keymap_registry.py, without a machine.
#include "host_keymap_machine.h"

using namespace HostKeymap;

static unsigned failed = 0;
static void Check(bool good, const char *what)
{
    if (!good) { printf("FAIL %s\n", what); ++failed; }
}
// What a program, or Setup, writes: not through the functions under test.
static void Set(const char *path, const char *name, const char *text)
{
    auto &store = Registry::System();
    unsigned key = 0;
    bool created = false;
    Check(!store.Open(store.roots[1], path, true, key, created) && !store.Set(key, name, 1, text, unsigned(strlen(text)) + 1), path);
}
static std::string Default(const char *path) { return WindowsText(path, ""); }

int main()
{
    Check(!Registry::SystemInitializationError(), "the registry");
    Check(WindowsLayout().empty() && WindowsLayoutList().empty(), "no layout before Setup");

    Set("Keyboard Layout\\Preload\\1", "", "00000413");
    Check(WindowsLayout() == "00000413", "a layout without a substitute");
    Set("Keyboard Layout\\Substitutes\\00000413", "", "00010409");
    Check(WindowsLayout() == "00000413=00010409", "the substitute of the Dutch Setup");
    Check(Publish("00000413=00010409") && Default("\\Preload\\1") == "00000413" && Default("\\Substitutes\\00000413") == "00010409",
          "what Windows says already stays");

    // Dutch itself, as a person with a Dutch keyboard has it.
    Check(Publish("00000413") && WindowsLayout() == "00000413" && Default("\\Substitutes\\00000413") == "00000413", "the Dutch layout itself");

    // A drive from before the host wrote keys: a value of Substitutes counts
    // until there is a key.
    Set("Keyboard Layout\\Preload\\2", "", "00000409");
    Set("Keyboard Layout\\Substitutes", "00000409", "00020409");
    Check(WindowsLayout(2) == "00000409=00020409", "the value of an earlier version");
    Check(Publish("US", 2) && WindowsLayout(2) == "00000409" && Default("\\Substitutes\\00000409") == "00000409", "US in its place");
    Check(Publish("00000409=00020409", 2) && Default("\\Substitutes\\00000409") == "00020409", "the host writes a key");
    const auto list = WindowsLayoutList();
    Check(list.size() == 2 && list[0] == "00000413" && list[1] == "00000409=00020409", "the list of Windows");

    printf("HOST KEYMAP REGISTRY %s\n", failed ? "FAIL" : "PASS");
    return failed ? 1 : 0;
}
