// SPDX-License-Identifier: GPL-2.0-or-later
// Which language of a resource a program gets when its file has several.
// Measured in a Spanish Windows 98 SE (system 080Ah, user 080Ah and 0C0Ah)
// with files of twenty sets of languages.
#pragma once

namespace Win98ResourceLanguage
{
// GetSystemDefaultLangID and GetUserDefaultLangID of the Windows that runs.
inline unsigned system_language = 0x409, user_language = 0x409;
inline void Prefer(unsigned system, unsigned user)
{
    __atomic_store_n(&system_language, system & 65535, __ATOMIC_RELAXED);
    __atomic_store_n(&user_language, user & 65535, __ATOMIC_RELAXED);
}

// FindResource and FindResourceEx of KERNEL32, and what goes through them:
// strings, version resources, message tables, the pages of property sheets.
// The language asked for, for a real one its primary language, then the
// neutral ones. Who asked for a neutral one gets the system's language next,
// the user's (not for LANG_SYSTEM_DEFAULT, 0800h), English, and at last the
// first of the file. Answers the index in `present`, or `count` for none.
inline unsigned Find(const unsigned *present, unsigned count, unsigned language)
{
    const unsigned system = __atomic_load_n(&system_language, __ATOMIC_RELAXED);
    const unsigned user = __atomic_load_n(&user_language, __ATOMIC_RELAXED);
    const bool neutral = !(language & 0x3ff), of_system = language == 0x800;
    const unsigned asked[] = {language, neutral ? 0 : language & 0x3ff, 0, 0x400, 0x800};
    const unsigned own[] = {system, system & 0x3ff, of_system ? system : user, (of_system ? system : user) & 0x3ff, 0x409};
    for (const unsigned wanted : asked)
        for (unsigned i = 0; i < count; ++i)
            if (present[i] == wanted) return i;
    if (!neutral) return count;
    for (const unsigned wanted : own)
        for (unsigned i = 0; i < count; ++i)
            if (present[i] == wanted) return i;
    return 0;
}

// The menus and dialogs USER loads itself (LoadMenu, the menu of a window
// class, CreateDialogParam): a neutral one, the system's language, the last
// one with its primary language, English, the last of the file.
inline unsigned FindForUser(const unsigned *present, unsigned count)
{
    const unsigned system = __atomic_load_n(&system_language, __ATOMIC_RELAXED);
    const unsigned first[] = {0, 0x400, 0x800, system};
    for (const unsigned wanted : first)
        for (unsigned i = 0; i < count; ++i)
            if (present[i] == wanted) return i;
    for (unsigned i = count; i--;)
        if ((present[i] & 0x3ff) == (system & 0x3ff)) return i;
    for (unsigned i = 0; i < count; ++i)
        if (present[i] == 0x409) return i;
    return count ? count - 1 : 0;
}
} // namespace Win98ResourceLanguage
