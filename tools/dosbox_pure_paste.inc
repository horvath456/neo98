// SPDX-License-Identifier: GPL-2.0-or-later
// Included by the patched libretro adapter: Paste of the MS-DOS window.
//
// The host queues OEM text in DBP_Neo98.paste_text, CR LF already made one
// CR (tools/host_dos_vm.cpp); CR is Enter, a lone LF Ctrl+Enter. Two ways of typing it, as
// Windows' keyboard driver has them (docs/DOS-WINDOW-PASTE.md):
//
// - fast pasting, the default of a PIF: the characters go straight into the
//   BIOS keyboard buffer, the character with the scan code of its key, 0 for
//   a character without a key, whenever the program asks INT 16h for a key
//   and at every frame. No keyboard interrupt, no shift key: what the
//   program reads does not depend on the keys held down, and a program
//   reads the text as fast as it asks for it;
// - without fast pasting: make and break events through IRQ1, the shift
//   keys included, a character a frame, for programs that take the keyboard
//   from the port in their own interrupt handler.
extern unsigned KEYBOARD_Neo98Free();
extern unsigned BIOS_Neo98PasteRoom(bool frame);
extern bool BIOS_Neo98AddKey(Bit16u code, bool frame);
extern bool BIOS_Neo98BufferEmpty(bool frame);
extern bool KEYBOARD_Neo98Empty();
extern bool BIOS_Neo98CapsLock();
extern char DBP_DOS_KeyboardLayout_MapChar(char, bool &, bool &);

static bool DBP_Neo98PasteNext(unsigned char &character)
{
    const unsigned head = __atomic_load_n(&DBP_Neo98.paste_head, __ATOMIC_RELAXED);
    if (head == __atomic_load_n(&DBP_Neo98.paste_tail, __ATOMIC_ACQUIRE)) return false;
    character = (unsigned char)DBP_Neo98.paste_text[head % sizeof(DBP_Neo98.paste_text)];
    return true;
}
static void DBP_Neo98PasteTaken()
{
    __atomic_store_n(&DBP_Neo98.paste_head, DBP_Neo98.paste_head + 1, __ATOMIC_RELEASE);
}

// The scan code Windows gives a pasted character (OemKeyScan of the
// layout): the key that types it, the letter of a control character
// (Ctrl+U for 15h), 0 for a character without a key.
static unsigned DBP_Neo98PasteScan(unsigned char character)
{
    // The keys of the first 56 scan codes, unshifted, as MapChar names them.
    static const char keys[] = " \x1B" "1234567890-=\b\tqwertyuiop[]  asdfghjkl;'` \\zxcvbnm,./";
    switch (character)
    {
    case '\r': case '\n': return 0x1c;
    case '\t': return 0x0f;
    case '\b': return 0x0e;
    case 0x1b: return 0x01;
    case ' ': return 0x39;
    }
    if (character >= 1 && character <= 26) return DBP_Neo98PasteScan((unsigned char)('a' + character - 1));
    if (character < 0x20) return 0;
    bool shift = false, altgr = false;
    const char mapped = DBP_DOS_KeyboardLayout_MapChar((char)character, shift, altgr);
    if (mapped == ' ') return 0;
    for (unsigned i = 1; i < sizeof(keys) - 1; ++i)
        if (keys[i] == mapped && mapped != ' ') return i;
    return 0;
}

// Fast pasting: fills the BIOS buffer. Called before INT 16h looks for a key
// and at every frame (`frame`). The last key of the text in the buffer leaves
// the paste unended until the program asks INT 16h for a key once more.
static void DBP_Neo98PasteFill(bool frame)
{
    if (!DBP_Neo98.active || !DBP_Neo98.paste_fast) return;
    unsigned char character;
    if (!DBP_Neo98PasteNext(character)) return;
    for (unsigned room = BIOS_Neo98PasteRoom(frame); room && DBP_Neo98PasteNext(character); --room)
    {
        if (!BIOS_Neo98AddKey((Bit16u)(DBP_Neo98PasteScan(character) << 8 | character), frame)) break;
        DBP_Neo98PasteTaken();
        DBP_Neo98.paste_waiting = true;
        DBP_Neo98.paste_unended = !DBP_Neo98PasteNext(character);
    }
}

// INT 16h is asked for a key (AH=00h, 01h, 10h, 11h). Windows ends a paste
// when the program asks for a key after it has read the last one; a
// program that ends at that last key leaves its paste unended, and WINOLDAP
// leaves the window as it is (docs/DOS-WINDOW-PASTE.md). The same holds for
// a paste without fast pasting, whose last key went through the keyboard
// controller.
// A Close of the window while a program that takes Close (INT 2Fh
// AX=168Fh) waits for a line in INT 21h AH=0Ah: COMMAND.COM asks about it
// only before and after its line, and closes at its prompt in Windows 98
// at once. The line ends with an Enter put into the BIOS buffer, and
// whatever was typed on it is dropped (DBP_Neo98CloseLine), so nothing of
// it runs; COMMAND.COM then sees the Close, acknowledges it and ends.
static bool dbp_neo98_close_line;
void DBP_Neo98LineInput(bool on)
{
    DBP_Neo98.line_input = on;
    if (!on) dbp_neo98_close_line = false;
}
bool DBP_Neo98CloseLine()
{
    const bool closing = dbp_neo98_close_line && DBP_Neo98.close_requested && DBP_Neo98.close_aware;
    dbp_neo98_close_line = false;
    return closing;
}
static void DBP_Neo98CloseLineFill()
{
    if (dbp_neo98_close_line || !DBP_Neo98.line_input || !DBP_Neo98.close_aware || !DBP_Neo98.close_requested) return;
    if (!BIOS_Neo98BufferEmpty(false) || !BIOS_AddKeyToBuffer(0x1c0d)) return;
    dbp_neo98_close_line = true;
}

void DBP_Neo98PasteAsked()
{
    unsigned char next;
    if (DBP_Neo98.paste_unended && !DBP_Neo98PasteNext(next) && BIOS_Neo98BufferEmpty(false) && KEYBOARD_Neo98Empty())
        DBP_Neo98.paste_unended = false;
    DBP_Neo98PasteFill(false);
    DBP_Neo98CloseLineFill();
}

static bool DBP_Neo98PasteCharacter(unsigned char character)
{
    bool shift = false, altgr = false;
    unsigned char mapped = (unsigned char)DBP_DOS_KeyboardLayout_MapChar((char)character, shift, altgr);
    const bool enter = character == '\r' || character == '\n';
    const KBD_KEYS key = enter ? KBD_enter : mapped < RETROK_LAST ? (KBD_KEYS)dbp_keymap_retro2dos[mapped] : KBD_NONE;
    if (enter) shift = altgr = false;
    const bool control = character == '\n';
    if (mapped >= 'a' && mapped <= 'z' && BIOS_Neo98CapsLock()) shift = !shift;
    // Reserve the entire make/break sequence, including modifiers, so a
    // full hardware buffer cannot leave a synthetic modifier held down.
    const unsigned events = key != KBD_NONE ? 2 + (shift ? 2 : 0) + (altgr ? 4 : 0) + (control ? 2 : 0) : 8;
    if (KEYBOARD_Neo98Free() < events) return false;
    if (key != KBD_NONE) {
        if (control) KEYBOARD_AddKey(KBD_leftctrl, true);
        if (shift) KEYBOARD_AddKey(KBD_leftshift, true);
        if (altgr) KEYBOARD_AddKey(KBD_rightalt, true);
        KEYBOARD_AddKey(key, true);
        KEYBOARD_AddKey(key, false);
        if (altgr) KEYBOARD_AddKey(KBD_rightalt, false);
        if (shift) KEYBOARD_AddKey(KBD_leftshift, false);
        if (control) KEYBOARD_AddKey(KBD_leftctrl, false);
    } else {
        // OEM characters without a key in the current layout use DOS's
        // Alt+numpad entry. These events pass the program's IRQ1 handler too.
        const KBD_KEYS digits[] = {KBD_kp0,KBD_kp1,KBD_kp2,KBD_kp3,KBD_kp4,
                                  KBD_kp5,KBD_kp6,KBD_kp7,KBD_kp8,KBD_kp9};
        KEYBOARD_AddKey(KBD_leftalt, true);
        for (unsigned divisor = 100; divisor; divisor /= 10) {
            const KBD_KEYS digit = digits[(character / divisor) % 10];
            KEYBOARD_AddKey(digit, true);
            KEYBOARD_AddKey(digit, false);
        }
        KEYBOARD_AddKey(KBD_leftalt, false);
    }
    return true;
}

// At every frame: fast pasting fills the BIOS buffer, the other way types
// a character through the keyboard controller.
static void DBP_Neo98PasteFrame()
{
    // The paste ends when the program has read the last of its keys.
    unsigned char next;
    if (DBP_Neo98.paste_waiting && !DBP_Neo98PasteNext(next) && BIOS_Neo98BufferEmpty(true) && KEYBOARD_Neo98Empty())
        DBP_Neo98.paste_waiting = false;
    if (DBP_Neo98.paste_fast) { DBP_Neo98PasteFill(true); return; }
    unsigned char character;
    if (!DBP_Neo98PasteNext(character)) return;
    const unsigned room = BIOS_Neo98PasteRoom(true);
    for (unsigned n = 0; n < DBP_Neo98.paste_rate && n < room && DBP_Neo98PasteNext(character); n++)
    {
        if (!DBP_Neo98PasteCharacter(character)) break;
        DBP_Neo98PasteTaken();
        DBP_Neo98.paste_waiting = true;
        DBP_Neo98.paste_unended = !DBP_Neo98PasteNext(character);
    }
}
