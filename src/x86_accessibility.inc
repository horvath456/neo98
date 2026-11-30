// SPDX-License-Identifier: GPL-2.0-or-later
// The accessibility settings of SystemParametersInfo (src/x86_user.cpp):
// FILTERKEYS, TOGGLEKEYS, MOUSEKEYS, SHOWSOUNDS, STICKYKEYS, ACCESSTIMEOUT,
// SERIALKEYS, SOUNDSENTRY, HIGHCONTRAST, KEYBOARDPREF and SCREENREADER,
// actions 32h to 47h. USER keeps them for the whole machine and Windows 98
// stores them under HKEY_CURRENT_USER\Control Panel\Accessibility, one
// string value per flag ("On", "Available", "HotKeyActive" and so on) and
// one per number, as Setup leaves them. The Accessibility Options of the
// control panel ask for each structure; without them every feature was
// greyed.
//
// What they do here: ShowSounds is the metric SM_SHOWSOUNDS that programs
// ask; High Contrast puts the colour scheme of the registry into effect when
// it is turned on and the scheme before it back when it is turned off;
// ToggleKeys
// sounds a high tone when Caps Lock, Num Lock or Scroll Lock turns on and a
// low one when it turns off. StickyKeys, MouseKeys and FilterKeys act on the
// keys in Application::RawKey (StickyKey, MouseKey, FilterKey below). The
// time-out, SoundSentry and SerialKeys keep their settings without acting.
namespace
{
struct AccessFlag
{
    unsigned bit;
    const char *name;
};
// A field of the structure after cbSize and dwFlags, kept in a number or,
// for a pointer to a string, in a text of the registry.
struct AccessField
{
    unsigned offset;
    const char *name;
    unsigned fallback;
    bool text;
    const char *fallback_text;
};
struct AccessSetting
{
    unsigned action, size;  // the get action (set is one more) and cbSize
    const char *key;        // under Control Panel\Accessibility
    const char *flags_name; // the flags as one number instead of one value each
    unsigned fallback;      // the flags of a missing key: the feature is available
    AccessFlag flags[9];
    AccessField fields[11];
};
const AccessSetting access_settings[] = {
    {0x32, 24, "KeyboardResponse", nullptr, 0x7e,
     {{1, "On"}, {2, "Available"}, {4, "HotKeyActive"}, {8, "ConfirmHotKey"}, {0x10, "OnOffFeedback"},
      {0x20, "ShowStatusIndicator"}, {0x40, "ClickOn"}},
     // The value of iWaitMSec is spelt so in the registry of Windows 98.
     {{8, "DelayBeforeAcceptancce", 1000}, {12, "AutoRepeatDelay", 1000}, {16, "AutoRepeatRate", 500},
      {20, "BounceTime", 0}}},
    {0x34, 8, "ToggleKeys", nullptr, 0x1a,
     {{1, "On"}, {2, "Available"}, {4, "HotKeyActive"}, {8, "ConfirmHotKey"}, {0x10, "OnOffFeedback"},
      {0x20, "ShowStatusIndicator"}},
     {}},
    {0x36, 28, "MouseKeys", nullptr, 0x3a,
     {{1, "On"}, {2, "Available"}, {4, "HotKeyActive"}, {8, "ConfirmHotKey"}, {0x10, "OnOffFeedback"},
      {0x20, "ShowStatusIndicator"}, {0x40, "Modifiers"}, {0x80, "ReplaceNumbers"}},
     {{8, "MaximumSpeed", 40}, {12, "TimeToMaximumSpeed", 300}, {16, "Control Speed", 80}}},
    {0x3a, 8, "Stickykeys", nullptr, 0x1fa,
     {{1, "On"}, {2, "Available"}, {4, "HotKeyActive"}, {8, "ConfirmHotKey"}, {0x10, "OnOffFeedback"},
      {0x20, "ShowStatusIndicator"}, {0x40, "AudibleFeedback"}, {0x80, "TriState"}, {0x100, "TwoKeysOff"}},
     {}},
    {0x3c, 12, "TimeOut", nullptr, 3, {{1, "On"}, {2, "OnOffFeedback"}}, {{8, "TimeToWait", 300000}}},
    {0x3e, 28, "SerialKeys", "Flags", 2, {},
     {{8, "ActivePort", 0, true, "COM1"}, {12, "Port", 0, true, ""}, {16, "BaudRate", 300},
      {20, "PortState", 1}, {24, "Active", 0}}},
    {0x40, 48, "SoundSentry", nullptr, 2, {{1, "On"}, {2, "Available"}, {4, "ShowStatusIndicator"}},
     {{8, "TextEffect", 2}, {12, "TextEffectMSec", 500}, {16, "TextEffectColorBits", 0}, {20, "GrafEffect", 3},
      {24, "GrafEffectMSec", 500}, {28, "GrafEffectColor", 0}, {32, "WindowsEffect", 1},
      {36, "WindowsEffectMSec", 500}, {40, "WindowsEffectDLL", 0, true, ""}, {44, "WindowsEffectOrdinal", 0}}},
    // lpszDefaultScheme is no text here: USER keeps the pointer the last set
    // passed and answers it to the next get, none before the first, and
    // writes no name; the scheme is the registry's (AccessibilityParameters).
    {0x42, 12, "HighContrast", nullptr, 0x5a,
     {{1, "On"}, {2, "Available"}, {4, "HotKeyActive"}, {8, "ConfirmHotKey"}, {0x10, "OnOffFeedback"},
      {0x20, "ShowStatusIndicator"}, {0x40, "HotKeyAvailable"}},
     {}},
};
constexpr unsigned AccessCount = sizeof access_settings / sizeof *access_settings;
constexpr unsigned AccessTexts = 2, AccessText = 128;
// The settings of the machine: the bytes of each structure behind cbSize,
// its texts, and the three switches. Read from the registry once.
struct AccessState
{
    bool loaded = false;
    unsigned values[AccessCount][12] = {};
    char texts[AccessCount][AccessTexts][AccessText] = {};
    bool show_sounds = false, keyboard_preference = false, screen_reader = false;
} access_state;
const char AccessKey[] = "Control Panel\\Accessibility";

unsigned AccessOpen(const char *sub, bool create)
{
    auto &registry = Registry::System();
    char path[96];
    snprintf(path, sizeof path, sub ? "%s\\%s" : "%s", AccessKey, sub);
    unsigned key = Registry::Missing;
    bool created = false;
    return registry.Open(registry.roots[1], path, create, key, created) ? Registry::Missing : key;
}
// A number of the registry: a string of decimal digits, as Windows 98 keeps
// them, or a DWORD.
bool AccessNumber(unsigned key, const char *name, unsigned &number)
{
    const Registry::Value *value = nullptr;
    if (key == Registry::Missing || Registry::System().Query(key, name, value) || !value || !value->data)
        return false;
    if (value->type == 4 && value->size >= 4)
    {
        memcpy(&number, value->data, 4);
        return true;
    }
    if (value->type != 1)
        return false;
    unsigned result = 0;
    bool digits = false;
    for (unsigned i = 0; i < value->size && value->data[i] >= '0' && value->data[i] <= '9'; ++i)
    {
        result = result * 10 + unsigned(value->data[i] - '0');
        digits = true;
    }
    if (digits)
        number = result;
    return digits;
}
bool AccessString(unsigned key, const char *name, char (&out)[AccessText])
{
    const Registry::Value *value = nullptr;
    if (key == Registry::Missing || Registry::System().Query(key, name, value) || !value || !value->data ||
        value->type != 1)
        return false;
    unsigned n = 0;
    for (; n + 1 < AccessText && n < value->size && value->data[n]; ++n)
        out[n] = char(value->data[n]);
    out[n] = 0;
    return true;
}
void AccessWrite(unsigned key, const char *name, const char *text)
{
    Registry::System().Set(key, name, 1, text, unsigned(strlen(text)) + 1);
}
void AccessWriteNumber(unsigned key, const char *name, unsigned number)
{
    char text[16];
    snprintf(text, sizeof text, "%u", number);
    AccessWrite(key, name, text);
}

AccessState &AccessLoaded()
{
    auto &s = access_state;
    if (s.loaded)
        return s;
    s.loaded = true;
    for (unsigned i = 0; i < AccessCount; ++i)
    {
        const auto &setting = access_settings[i];
        const unsigned key = AccessOpen(setting.key, false);
        unsigned flags = setting.fallback;
        if (setting.flags_name)
            AccessNumber(key, setting.flags_name, flags);
        else
            for (const auto &flag : setting.flags)
            {
                unsigned on = 0;
                if (flag.name && AccessNumber(key, flag.name, on))
                    flags = on ? flags | flag.bit : flags & ~flag.bit;
            }
        s.values[i][1] = flags;
        unsigned text = 0;
        for (const auto &field : setting.fields)
        {
            if (!field.name)
                break;
            if (field.text)
            {
                char(&out)[AccessText] = s.texts[i][text++ % AccessTexts];
                if (!AccessString(key, field.name, out))
                    snprintf(out, sizeof out, "%s", field.fallback_text);
                continue;
            }
            unsigned number = field.fallback;
            AccessNumber(key, field.name, number);
            s.values[i][field.offset / 4] = number;
        }
    }
    unsigned on = 0;
    s.show_sounds = AccessNumber(AccessOpen("ShowSounds", false), "On", on) && on;
    const unsigned top = AccessOpen(nullptr, false);
    s.keyboard_preference = AccessNumber(top, "Keyboard Preference", on) && on;
    s.screen_reader = AccessNumber(top, "Blind Access", on) && on;
    // SM_SHOWSOUNDS is ShowSounds.
    User::SystemSettings().SetWord(0x2de + 70 * 2, s.show_sounds ? 1 : 0);
    return s;
}
void AccessSave(unsigned index)
{
    const auto &setting = access_settings[index];
    const auto &s = access_state;
    const unsigned key = AccessOpen(setting.key, true);
    if (key == Registry::Missing)
        return;
    const unsigned flags = s.values[index][1];
    if (setting.flags_name)
        AccessWriteNumber(key, setting.flags_name, flags);
    for (const auto &flag : setting.flags)
        if (flag.name)
            AccessWrite(key, flag.name, (flags & flag.bit) ? "1" : "0");
    unsigned text = 0;
    for (const auto &field : setting.fields)
    {
        if (!field.name)
            break;
        if (field.text)
            AccessWrite(key, field.name, s.texts[index][text++ % AccessTexts]);
        else
            AccessWriteNumber(key, field.name, s.values[index][field.offset / 4]);
    }
}
// StickyKeys of the keyboard: the modifiers it holds for the next key,
// Shift, Ctrl and Alt by bit (1, 2, 4), the left key and scan code each was
// pressed with, the modifier pressed alone so far, and the presses of Shift
// in a row for the hot key.
struct StickyState
{
    unsigned latched = 0, locked = 0, alone = 0, shifts = 0;
    unsigned right = 0; // by bit: the modifier was latched with its right key
    unsigned vk[3] = {0xa0, 0xa2, 0xa4}, scan[3] = {0x2a, 0x1d, 0x38};
} sticky_state;
constexpr unsigned StickyIndex = 3, StickyOn = 1, StickyHotKey = 4, StickyHotKeySound = 0x10,
                   StickyAudible = 0x40, StickyTriState = 0x80, StickyTwoKeysOff = 0x100;
unsigned StickyBit(unsigned key)
{
    return key == 0x10 ? 1 : key == 0x11 ? 2 : key == 0x12 ? 4 : 0;
}
// MouseKeys: the button the keypad clicks (1 left, 2 right, 3 both), the
// buttons 0 (Ins) holds down, and the key that moves the pointer and since
// when.
struct MouseKeysState
{
    unsigned button = 1, held = 0, key = 0, since = 0;
} mouse_keys_state;
constexpr unsigned MouseKeysIndex = 2, MouseKeysOn = 1, MouseKeysModifiers = 0x40, MouseKeysNumbers = 0x80;
// FilterKeys: when each key went up last (BounceKeys) and whether its press
// was dropped; the key held now, since when, since when it counts and its
// last repeat, and the press SlowKeys holds back.
struct FilterState
{
    unsigned up[256] = {}, key = 0, since = 0, counted = 0, last = 0;
    bool bounced[256] = {}, upped[256] = {}, accepted = false;
    User::InputPacket pending{};
} filter_state;
constexpr unsigned FilterIndex = 0, FilterOn = 1, FilterClick = 0x40;
// The hot keys of MouseKeys and FilterKeys: the flag that turns the feature
// on (MKF_MOUSEKEYSON, FKF_FILTERKEYSON), the one that lets the hot key act
// and the one that sounds it; and since when Right Shift is held, and
// whether its hot key has acted in this hold.
constexpr unsigned HotKeyActive = 4, HotKeySound = 0x10, FilterHotKeyHold = 8000, ToggleHotKeyHold = 5000;
struct HotKeyState
{
    unsigned right_shift_since = 0, numlock_since = 0;
    bool right_shift_held = false, right_shift_acted = false, numlock_held = false, numlock_acted = false;
    bool numlock_taken = false; // the hot key of MouseKeys took this press of Num Lock
} hot_key_state;
// The confirmation box of the hot keys: the dialog of the accessibility
// helper ENABLE3.DLL (HELPER_DISPLAYWARNING), which the VxD asks for when a
// hot key would turn on a feature whose CONFIRMHOTKEY flag is set; the
// feature goes on only when the box is answered with OK. The helper takes
// the feature as a bit, and its strings for the feature start at a number:
// the title, then the lines of the text until one is missing; the page of
// Accessibility Options its Settings button opens is 4 for MouseKeys, 3 for
// High Contrast and 1 for the others.
constexpr unsigned ToggleIndex = 1, ContrastIndex = 7, ConfirmHotKey = 8;
struct ConfirmFeature
{
    unsigned index, strings;
    char page;
};
constexpr ConfirmFeature confirm_features[] = {{StickyIndex, 100, '1'}, {FilterIndex, 200, '1'},
                                               {MouseKeysIndex, 300, '4'}, {ContrastIndex, 400, '3'},
                                               {ToggleIndex, 500, '1'}};
const ConfirmFeature *ConfirmFor(unsigned index)
{
    for (const auto &feature : confirm_features)
        if (feature.index == index)
            return &feature;
    return nullptr;
}
struct ConfirmState
{
    // The feature (index + 1) whose box is to come, and the one whose box is
    // open; `direct` asks the thread of the box to turn the feature on or
    // off without a box (High Contrast, whose scheme needs the thread).
    unsigned pending = 0, open = 0;
    bool direct = false;
    bool checked = false; // "Turn off keyboard shortcut ..." ticked
    bool settings = false; // the box was left by its Settings button
    char title[64] = {}, text[1024] = {};
} confirm_state;
void StickyTone(unsigned frequency)
{
    if (access_state.values[StickyIndex][1] & StickyAudible)
        Sound::Speaker::Tone(frequency, 60);
}

// \\.\enable, the device of the accessibility VxD (ENABLE, with ENABLE2.VXD
// of Windows 98), which the status indicators ACCSTAT.EXE live on. Measured
// in Windows 98 SE under QEMU with tools/enable_vxd_fixture.c, and read out
// of ENABLE2.VXD and ACCSTAT.EXE (docs/ACCESSIBILITY.md). A program
// registers a window and a message with control code 104h ({1, window,
// message}; {0, ...} lets go) and gets, posted:
//   wParam 0  the features, at every SPI_SET of StickyKeys, MouseKeys and
//             FilterKeys: the dword of control code 103h (EnableFeatures)
//   wParam 1  the modifiers StickyKeys holds, when they change (EnableSticky)
//   wParam 2  the button MouseKeys clicks and the buttons it holds
//             (EnableMouse), when they change, at each Num Lock and when the
//             first feature goes on
// Control code 103h answers both dwords {modifiers, features}. When a
// feature goes on with its ShowStatusIndicator flag, Windows starts
// ACCSTAT.EXE once; ACCSTAT ends itself when wParam 0 says no feature with
// the flag is left.
constexpr unsigned EnableSticky = 1, EnableMouse = 0x40, EnableFilter = 0x100, EnableContrast = 0x800, EnableAny = 0x4000,
                   EnableTold = 0x8000, EnableStarted = 0x10000, EnableIndicator = 0x20,
                   EnableInactive = 0x10, EnableListeners = 8;
struct EnableDevice
{
    unsigned features = 0, sticky = 0, mouse = 0;
    // What the indicator of MouseKeys shows of Num Lock (EnableNumLock), and
    // Num Lock as the keys turned it since the first feature went on.
    bool mouse_active = true, numlock = false;
    // ACCSTAT.EXE is to start at the next message request of a program
    // (Application::ServeAccessibilityStart).
    bool start = false;
    unsigned listeners[EnableListeners][2] = {};
} enable_device;
void EnablePost(unsigned wparam, unsigned lparam)
{
    for (const auto &listener : enable_device.listeners)
        if (listener[0] && User::IsWindow(listener[0]))
            User::PostMessage(listener[0], listener[1], wparam, lparam);
}
// The modifiers as ENABLE2.VXD counts them: Shift 1, Ctrl 2 and Alt 4, and
// beside each where it came from: Shift 8 from the left key and 40h from the
// right one, Ctrl 10h and 80h, Alt 20h and 100h, the side six bits higher
// when the modifier is locked. A Ctrl or an Alt of the right side stands six
// bits higher latched too (2002h, 4004h), as the VxD has it.
unsigned EnableStickyBits()
{
    const auto &k = sticky_state;
    unsigned bits = 0;
    for (unsigned i = 0; i < 3; ++i)
    {
        const unsigned bit = 1u << i;
        if (!((k.latched | k.locked) & bit))
            continue;
        const bool right = (k.right & bit) != 0;
        unsigned side = (8u << i) << (right ? 3 : 0);
        if ((k.locked & bit) || (i && right))
            side <<= 6;
        bits |= bit | side;
    }
    return bits;
}
// MouseKeys moves the pointer with the digits of the keypad while Num Lock
// is on with MKF_REPLACENUMBERS, else while it is off (Application::MouseKey).
bool MouseKeysActive(bool numlock)
{
    return ((access_state.values[MouseKeysIndex][1] & MouseKeysNumbers) != 0) == numlock;
}
// The button MouseKeys clicks (1 left, 2 right, 3 both), the buttons it
// holds that it would click (8 left, 4 right), 10h while Num Lock makes the
// keypad digits.
unsigned EnableMouseBits()
{
    const auto &m = mouse_keys_state;
    unsigned bits = m.button & 3;
    if ((m.held & 1) && bits != 2) bits |= 8;
    if ((m.held & 2) && bits != 1) bits |= 4;
    return bits | (enable_device.mouse_active ? 0 : EnableInactive);
}
// Posts what changed of the modifiers and of MouseKeys.
void EnableNotify()
{
    auto &d = enable_device;
    const unsigned sticky = EnableStickyBits();
    if (sticky != d.sticky)
    {
        d.sticky = sticky;
        EnablePost(1, sticky);
    }
    if (!(access_state.values[MouseKeysIndex][1] & MouseKeysOn))
        return;
    const unsigned mouse = EnableMouseBits();
    if (mouse != d.mouse)
    {
        d.mouse = mouse;
        EnablePost(2, mouse);
    }
}
// StickyKeys, MouseKeys or FilterKeys were set, by SystemParametersInfo or
// by a hot key. The message carries the new features with the other bits as
// they were; then the features are on (4000h), the VxD has heard of them
// since it started (8000h), and ACCSTAT.EXE was asked to start (10000h)
// until none is on any more.
void EnableFeaturesChanged()
{
    auto &d = enable_device;
    const auto &s = access_state;
    const unsigned sticky = s.values[StickyIndex][1], mouse = s.values[MouseKeysIndex][1],
                   filter = s.values[FilterIndex][1];
    const unsigned features = (sticky & StickyOn ? EnableSticky : 0) | (mouse & MouseKeysOn ? EnableMouse : 0) |
                              (filter & FilterOn ? EnableFilter : 0);
    EnablePost(0, features | (d.features & (EnableAny | EnableTold | EnableStarted)));
    const bool first = features && !(d.features & EnableAny);
    // 8000h once a feature was on (measured: a set with all of them off
    // before leaves it out).
    d.features = features | (features ? EnableTold | EnableAny | (d.features & EnableStarted) : d.features & EnableTold);
    if (first)
    {
        d.numlock = (User::GetKeyState(0x90) & 1) != 0;
        d.mouse_active = MouseKeysActive(d.numlock);
        d.mouse = EnableMouseBits();
        EnablePost(2, d.mouse);
    }
    const bool indicator = ((sticky & StickyOn) && (sticky & EnableIndicator)) ||
                           ((mouse & MouseKeysOn) && (mouse & EnableIndicator)) ||
                           ((filter & FilterOn) && (filter & EnableIndicator));
    if (indicator && !(d.features & EnableStarted))
    {
        d.features |= EnableStarted;
        d.start = true;
    }
}
// Num Lock: it turns at the press; when it goes up the VxD posts the state
// of MouseKeys each time, and its indicator shows MouseKeys as it was before
// this press (measured: on, on, off over two presses from Num Lock off).
void EnableNumLock(bool down)
{
    auto &d = enable_device;
    if (down)
    {
        d.numlock = !d.numlock;
        return;
    }
    if (!(access_state.values[MouseKeysIndex][1] & MouseKeysOn))
        return;
    d.mouse_active = MouseKeysActive(!d.numlock);
    d.mouse = EnableMouseBits();
    EnablePost(2, d.mouse);
}
} // namespace

// StickyKeys (SKF_STICKYKEYSON): Shift, Ctrl or Alt pressed and released
// alone stays down for the next key and goes up after it (latched); with
// SKF_TRISTATE a second press keeps it down until a third one (locked), else
// the second press lets it go. The modifier is up for the keyboard, so the
// host's modifiers agree, and down in the key state each key carries, which
// makes Ctrl and Alt the keys the program sees (Alt makes a system key). A
// key pressed while a modifier is held turns StickyKeys off with
// SKF_TWOKEYSOFF, and Shift pressed five times in a row turns it on or off
// with SKF_HOTKEYACTIVE (the confirmation of SKF_CONFIRMHOTKEY is not
// shown), a rising or a falling tone with SKF_HOTKEYSOUND. SKF_AUDIBLEFEEDBACK
// sounds a tone when a modifier latches, locks or goes. Answers whether the
// key goes no further; `release` asks for the latched modifiers to go up
// after it (StickyRelease).
bool Application::StickyKey(User::InputPacket &packet, bool down, bool repeat, bool &release)
{
    auto &s = AccessLoaded();
    auto &k = sticky_state;
    unsigned &flags = s.values[StickyIndex][1];
    const unsigned bit = packet.kind == 1 ? StickyBit(packet.key) : 0;
    // \\.\enable hears of the modifiers once the key is through.
    struct Notify { ~Notify() { EnableNotify(); } } notify;
    if (packet.kind == 1 && down && !repeat)
        k.shifts = packet.key == 0x10 ? k.shifts + 1 : 0;
    // The hot key acts when the fifth Shift goes up, after that release has
    // done what it does: with StickyKeys on it latches or locks Shift, which
    // turning StickyKeys off lets go again (measured: 1/201, then 1/0).
    struct HotKey
    {
        Application &app;
        bool acts;
        ~HotKey()
        {
            if (!acts)
                return;
            EnableNotify(); // the lock of this release first
            app.AccessHotKey(StickyIndex);
        }
    } hot_key{*this, packet.kind == 1 && !down && packet.key == 0x10 && k.shifts == 5};
    if (hot_key.acts)
        k.shifts = 0;
    if (!(flags & StickyOn))
    {
        if (k.latched | k.locked)
            StickyRelease(true);
        return false;
    }
    if (bit)
    {
        if (down)
        {
            if (!repeat)
                k.alone = bit;
            return false;
        }
        if (k.alone != bit)
        {
            k.alone = 0;
            return false;
        }
        k.alone = 0;
        if (k.locked & bit)
        {
            k.locked &= ~bit;
            StickyTone(500);
            return false;
        }
        if (k.latched & bit)
        {
            k.latched &= ~bit;
            if (flags & StickyTriState)
            {
                k.locked |= bit;
                StickyTone(1400);
                return true;
            }
            StickyTone(500);
            return false;
        }
        k.latched |= bit;
        // Right Shift by its scan code, right Ctrl and Alt by the extended flag.
        const bool right = bit == 1 ? ((packet.parameter >> 16) & 0xff) == 0x36 : (packet.parameter & 0x01000000) != 0;
        k.right = (k.right & ~bit) | (right ? bit : 0);
        const unsigned index = bit == 1 ? 0 : bit == 2 ? 1 : 2;
        k.vk[index] = 0xa0 + 2 * index;
        k.scan[index] = (packet.parameter >> 16) & 255;
        StickyTone(1000);
        return true;
    }
    if (packet.kind == 1 && down && !repeat)
    {
        k.alone = 0;
        if ((flags & StickyTwoKeysOff) &&
            (User::PhysicalKeyDown(0x10) || User::PhysicalKeyDown(0x11) || User::PhysicalKeyDown(0x12)))
        {
            flags &= ~StickyOn;
            if (flags & StickyHotKeySound)
                Sound::Speaker::Tone(400, 150);
            StickyRelease(true);
            EnableFeaturesChanged();
            return false;
        }
    }
    const unsigned held = k.latched | k.locked;
    if (!held || packet.kind != 1)
        return false;
    for (unsigned i = 0; i < 3; ++i)
        if (held & (1u << i))
        {
            packet.state[0x10 + i] |= 0x80;
            packet.state[0xa0 + 2 * i] |= 0x80;
        }
    if (held & 4)
    {
        packet.parameter |= 0x20000000;
        if (!(held & 2) && !User::PhysicalKeyDown(0x11))
            packet.message = 0x104 + (down ? 0 : 1);
    }
    if (!down && k.latched)
        release = true;
    return false;
}
// MouseKeys (MKF_MOUSEKEYSON): the numeric keypad is the mouse, with
// MKF_REPLACENUMBERS while Num Lock is on (its digits), else while it is off
// (the keys of the keypad that are not extended). 1 to 9 but 5 move the
// pointer in their direction, one pixel at the first press and faster while
// the key repeats, up to an eighth of iMaxSpeed a step after
// iTimeToMaxSpeed milliseconds; with MKF_MODIFIERS Ctrl makes the steps four
// times as long and Shift one pixel. 5 clicks the chosen button, + double
// clicks it, / chooses the left button, * both, - the right one; 0 (Ins)
// holds the button down and the decimal point (Del) lets it go. Answers
// whether the key was MouseKeys', which then goes no further.
bool Application::MouseKey(unsigned key, bool extended, bool down, bool repeat)
{
    auto &s = AccessLoaded();
    auto &m = mouse_keys_state;
    const unsigned flags = s.values[MouseKeysIndex][1];
    if (!(flags & MouseKeysOn))
        return false;
    // The keypad by its digit: 0 to 9, 10 the decimal point, 11 to 14 for
    // / * - +; -1 for another key.
    int digit = -1;
    if (key == 0x6f) digit = 11;
    else if (key == 0x6a) digit = 12;
    else if (key == 0x6d) digit = 13;
    else if (key == 0x6b) digit = 14;
    else if (flags & MouseKeysNumbers)
    {
        if (key >= 0x60 && key <= 0x69) digit = int(key - 0x60);
        else if (key == 0x6e) digit = 10;
    }
    else if (!extended)
    {
        static const unsigned keys[11] = {0x2d, 0x23, 0x28, 0x22, 0x25, 0x0c, 0x27, 0x24, 0x26, 0x21, 0x2e};
        for (int i = 0; i < 11; ++i)
            if (keys[i] == key) digit = i;
    }
    if (digit < 0)
        return false;
    if (!down)
        return true;
    struct Notify { ~Notify() { EnableNotify(); } } notify; // \\.\enable
    Gdi::POINT p{};
    User::CursorPosition(&p);
    const unsigned buttons = User::PhysicalMouseButtons();
    const unsigned chosen = m.button == 3 ? 3u : m.button == 2 ? 2u : 1u;
    static const int dx[10] = {0, -1, 0, 1, -1, 0, 1, -1, 0, 1}, dy[10] = {0, 1, 1, 1, 0, 0, 0, -1, -1, -1};
    if (digit >= 1 && digit <= 9 && digit != 5)
    {
        const unsigned now = unsigned(Now() / 1000);
        if (!repeat || m.key != key)
        {
            m.key = key;
            m.since = now;
        }
        const unsigned top = s.values[MouseKeysIndex][2] / 8 ? s.values[MouseKeysIndex][2] / 8 : 1;
        const unsigned time = s.values[MouseKeysIndex][3] ? s.values[MouseKeysIndex][3] : 1;
        const unsigned elapsed = now - m.since < time ? now - m.since : time;
        int step = repeat ? int(1 + (top - 1) * elapsed / time) : 1;
        if (flags & MouseKeysModifiers)
        {
            if (User::PhysicalKeyDown(0x11)) step *= 4;
            if (User::PhysicalKeyDown(0x10)) step = 1;
        }
        MouseButtons(p.x + dx[digit] * step, p.y + dy[digit] * step, buttons);
        return true;
    }
    if (repeat)
        return true;
    if (digit == 11 || digit == 12 || digit == 13)
        m.button = digit == 11 ? 1 : digit == 12 ? 3 : 2;
    else if (digit == 0)
    {
        m.held |= chosen;
        MouseButtons(p.x, p.y, buttons | chosen);
    }
    else if (digit == 10)
    {
        m.held &= ~chosen;
        MouseButtons(p.x, p.y, buttons & ~chosen);
    }
    else
        for (int i = digit == 14 ? 2 : 1; i > 0; --i)
        {
            MouseButtons(p.x, p.y, buttons | chosen);
            MouseButtons(p.x, p.y, buttons & ~chosen);
        }
    return true;
}
// FilterKeys (FKF_FILTERKEYSON). BounceKeys, with iBounceMSec: a press of a
// key within that time after it went up is dropped with its release.
// Otherwise SlowKeys, with iWaitMSec: a key counts once it is held that
// long, its press goes on at its first repeat or its release after that
// time, and a shorter press is dropped; and RepeatKeys: a held key repeats
// after iDelayMSec, every iRepeatMSec at most, and not at all when that is
// zero. FKF_CLICKON clicks when a key counts. The modifiers and the lock keys
// pass as they are; the hot key is AccessibilityHotKey's. Answers whether
// the packet goes no further.
bool Application::FilterKey(User::InputPacket &packet, bool down, bool repeat)
{
    auto &s = AccessLoaded();
    const unsigned flags = s.values[FilterIndex][1];
    const unsigned vk = packet.key & 255;
    if (!(flags & FilterOn) || packet.kind != 1 || (vk >= 0x10 && vk <= 0x14) || vk == 0x90 || vk == 0x91 ||
        (vk >= 0xa0 && vk <= 0xa5) || vk == 0x5b || vk == 0x5c)
        return false;
    auto &f = filter_state;
    const unsigned wait = s.values[FilterIndex][2], delay = s.values[FilterIndex][3],
                   rate = s.values[FilterIndex][4], bounce = s.values[FilterIndex][5];
    const unsigned now = unsigned(Now() / 1000);
    auto click = [&] {
        if (flags & FilterClick)
            Sound::Speaker::Tone(2000, 5);
    };
    if (bounce)
    {
        if (down && !repeat)
            f.bounced[vk] = f.upped[vk] && now - f.up[vk] < bounce;
        if (down)
            return f.bounced[vk];
        const bool dropped = f.bounced[vk];
        f.bounced[vk] = false;
        if (!dropped)
        {
            f.up[vk] = now;
            f.upped[vk] = true;
        }
        return dropped;
    }
    if (down && !repeat)
    {
        f.key = vk;
        f.since = f.counted = f.last = now;
        f.accepted = !wait;
        if (wait)
        {
            f.pending = packet;
            return true;
        }
        click();
        return false;
    }
    if (vk != f.key)
        return false;
    if (down)
    {
        if (!f.accepted)
        {
            if (now - f.since >= wait)
            {
                f.accepted = true;
                f.counted = f.last = now;
                EnqueueInput(f.pending);
                click();
            }
            return true;
        }
        if (!rate || now - f.counted < delay || now - f.last < rate)
            return true;
        f.last = now;
        return false;
    }
    f.key = 0;
    if (f.accepted)
        return false;
    if (now - f.since < wait)
        return true;
    EnqueueInput(f.pending);
    click();
    return false;
}
// The hot keys the shortcuts of ACCESS.CPL name and ENABLE3.DLL confirms:
// Left Alt+Left Shift+Num Lock turns MouseKeys on or off, Right Shift held
// for eight seconds FilterKeys, each with MKF_HOTKEYACTIVE or
// FKF_HOTKEYACTIVE, and with the HOTKEYSOUND flag a rising tone when it goes
// on and a falling one when it goes off, as the hot key of StickyKeys. The
// hold is seen at a repeat of the key, as the keyboard repeats it; the keys
// themselves go on as they are. The confirmation of the CONFIRMHOTKEY flags
// is not shown.
void Application::AccessibilityHotKey(const User::InputPacket &packet, bool down, bool repeat)
{
    if (packet.kind != 1)
        return;
    if (packet.key == 0x2c && down && !repeat && User::PhysicalKeyDown(0xa4) && User::PhysicalKeyDown(0xa0))
        AccessHotKey(ContrastIndex);
    auto &h = hot_key_state;
    const unsigned now = unsigned(Now() / 1000);
    // ToggleKeys: Num Lock held five seconds, seen at a repeat as FilterKeys.
    if (packet.key == 0x90)
    {
        if (!down)
            h.numlock_held = false;
        else if (!repeat || !h.numlock_held)
        {
            h.numlock_held = true;
            h.numlock_acted = false;
            h.numlock_since = now;
        }
        else if (!h.numlock_acted && now - h.numlock_since >= ToggleHotKeyHold)
        {
            h.numlock_acted = true;
            AccessHotKey(ToggleIndex);
        }
    }
    const bool right_shift = packet.key == 0x10 && ((packet.parameter >> 16) & 0xff) == 0x36;
    if (!right_shift)
        return;
    if (!down)
    {
        h.right_shift_held = false;
        return;
    }
    if (!repeat || !h.right_shift_held)
    {
        h.right_shift_held = true;
        h.right_shift_acted = false;
        h.right_shift_since = now;
        return;
    }
    if (!h.right_shift_acted && now - h.right_shift_since >= FilterHotKeyHold)
    {
        h.right_shift_acted = true;
        AccessHotKey(FilterIndex);
    }
}
// The hot key of MouseKeys, Left Alt+Left Shift+Num Lock, before the key is
// taken: when it turns MouseKeys on, or asks for the box, its Num Lock goes
// no further, press and release, and Num Lock stays as it was, so that the
// keypad moves the pointer at once; when it turns MouseKeys off, Num Lock
// goes on as a key (measured both). Answers whether the key goes no further.
bool Application::MouseKeysHotKey(unsigned key, bool down)
{
    auto &h = hot_key_state;
    if (key != 0x90)
        return false;
    if (!down)
    {
        const bool taken = h.numlock_taken;
        h.numlock_taken = false;
        return taken;
    }
    if (User::PhysicalKeyDown(0x90) || !User::PhysicalKeyDown(0xa4) || !User::PhysicalKeyDown(0xa0))
        return false;
    const unsigned flags = AccessLoaded().values[MouseKeysIndex][1];
    if (!(flags & HotKeyActive))
        return false;
    AccessHotKey(MouseKeysIndex);
    h.numlock_taken = !(flags & MouseKeysOn);
    return h.numlock_taken;
}
// The hot key of a feature acted: with its HOTKEYACTIVE flag it turns the
// feature off, or on; on asks first with CONFIRMHOTKEY, in the box of the
// helper (AccessConfirmDialog), and the feature goes on when the box is
// answered with OK. While a box is to come or open the hot keys do nothing.
void Application::AccessHotKey(unsigned index)
{
    auto &c = confirm_state;
    const unsigned flags = AccessLoaded().values[index][1];
    if (!(flags & HotKeyActive) || c.pending || c.open)
        return;
    const bool on = (flags & 1) != 0;
    if (!on && (flags & ConfirmHotKey))
    {
        c.pending = index + 1;
        c.direct = false;
        return;
    }
    if (index == ContrastIndex)
    {
        c.pending = index + 1;
        c.direct = true;
        return;
    }
    AccessFeature(index, !on);
}
// A feature turned on or off by its hot key or by the box: the tone of
// HOTKEYSOUND, rising for on and falling for off; StickyKeys lets go of the
// modifiers it holds, High Contrast changes the scheme (in the thread of the
// box), and the status indicators hear of it.
void Application::AccessFeature(unsigned index, bool on)
{
    unsigned &flags = AccessLoaded().values[index][1];
    if (((flags & 1) != 0) == on)
        return;
    flags = on ? flags | 1 : flags & ~1u;
    AccessSave(index); // into the registry, as SPIF_UPDATEINIFILE (measured)
    if (flags & HotKeySound)
        Sound::Speaker::Tone(on ? 1600 : 400, 150);
    if (index == StickyIndex && !on)
        StickyRelease(true);
    if (index == ContrastIndex)
    {
        HighContrastScheme(on);
        // \\.\enable tells of High Contrast by 800h, beside the bits it
        // keeps (measured: 0/8800 on, 0/8000 off).
        EnablePost(0, (on ? EnableContrast : 0) | (enable_device.features & (EnableAny | EnableTold | EnableStarted)));
    }
    if (index == StickyIndex || index == MouseKeysIndex || index == FilterIndex)
        EnableFeaturesChanged();
}
// The latched modifiers go up after the key they were held for, and with
// `all` the locked ones too. Alt goes up as a plain WM_KEYUP: a key went by
// under it.
void Application::StickyRelease(bool all)
{
    auto &k = sticky_state;
    const unsigned held = k.latched | (all ? k.locked : 0);
    k.latched = 0;
    if (all)
        k.locked = 0;
    for (unsigned i = 0; i < 3; ++i)
        if (held & (1u << i))
        {
            auto up = User::CaptureKey(k.vk[i], 0, false, k.scan[i], false);
            if (i == 2)
                up.message = 0x101;
            EnqueueInput(up);
        }
    EnableNotify();
}

// ToggleKeys: a high tone when a lock key turns its light on, a low one when
// it turns it off.
void Application::AccessibilityKey(unsigned key, bool down, bool repeat)
{
    if (key == 0x90 && !repeat)
        EnableNumLock(down); // the indicator of MouseKeys
    if (!down || repeat || (key != 0x14 && key != 0x90 && key != 0x91))
        return;
    const auto &s = AccessLoaded();
    if (!(s.values[1][1] & 1))
        return;
    const bool on = (User::GetKeyState(key) & 1) != 0;
    Sound::Speaker::Tone(on ? 1200 : 400, 100);
}

// High Contrast: the colours, the metrics of the frame and the icon font of
// a scheme of HKEY_CURRENT_USER\Control Panel\Appearance\Schemes, the
// structure Display Properties writes there, which then is the current
// scheme. Its version comes first and says the layout. Version 1, as
// Display Properties of Windows 95 writes it, is a word followed by
// NONCLIENTMETRICS, the font of the icon titles as a 16-bit LOGFONT (five
// words, eight bytes and the face name, 50 bytes) and 25 colours, 492 bytes
// in all. Windows 98's version 4 is a dword followed by NONCLIENTMETRICS, a
// LOGFONT of 60 bytes and 29 colours.
bool Application::ApplyAppearanceScheme(const char *name)
{
    auto &registry = Registry::System();
    unsigned key = Registry::Missing;
    bool created = false;
    const Registry::Value *value = nullptr;
    if (!name || !*name ||
        registry.Open(registry.roots[1], "Control Panel\\Appearance\\Schemes", false, key, created) ||
        registry.Query(key, name, value) || !value || !value->data || value->type != 3 || value->size < 2)
        return false;
    const unsigned char *data = value->data;
    const bool words = (data[0] | data[1] << 8) == 1;
    const unsigned metrics_at = words ? 2 : 4, colours_at = words ? 392 : 404, most = 29;
    if (value->size < colours_at + 25 * 4)
        return false;
    unsigned char frame[340], font[60] = {};
    memcpy(frame, data + metrics_at, sizeof frame);
    if (words)
    {
        const unsigned char *small = data + 342;
        for (unsigned i = 0; i < 5; ++i)
        {
            const int number = short(small[i * 2] | small[i * 2 + 1] << 8);
            memcpy(font + i * 4, &number, 4);
        }
        memcpy(font + 20, small + 10, 40);
    }
    else
        memcpy(font, data + 344, sizeof font);
    unsigned colours = (value->size - colours_at) / 4;
    if (colours > most)
        colours = most;
    const unsigned block = Allocate(340 + 60 + colours * 8);
    if (!block)
        return false;
    Store(block, frame, 340);
    Write32(block, 340);
    Store(block + 340, font, 60);
    for (unsigned i = 0; i < colours; ++i)
    {
        unsigned colour = 0;
        memcpy(&colour, data + colours_at + i * 4, 4);
        Write32(block + 400 + i * 4, i);
        Write32(block + 400 + colours * 4 + i * 4, colour & 0xffffff);
    }
    // WM_SETTINGCHANGE tells of the metrics and the work area, not of the
    // icon titles' font (measured: 2Fh, 2Fh, 2Ah as High Contrast goes on,
    // 2Fh, 2Ah as it goes off).
    const unsigned metrics[] = {0x2a, 340, block, 3}, icon_font[] = {0x22, 60, block + 340, 1};
    Api("SystemParametersInfoA", metrics);
    Api("SystemParametersInfoA", icon_font);
    const unsigned set[] = {colours, block + 400, block + 400 + colours * 4};
    Api("SetSysColors", set);
    Free(block);
    unsigned appearance = Registry::Missing;
    if (!registry.Open(registry.roots[1], "Control Panel\\Appearance", true, appearance, created))
        AccessWrite(appearance, "Current", name);
    return true;
}

// The helper of High Contrast, as ENABLE3.DLL of Windows 98 SE and 95 OSR2
// has it (the strings are its resources 384h and 385h). It works only when
// "Enabled" of the HighContrast key says it has not done so already:
//
// - on: the current scheme is "Current" of Control Panel\Appearance, or,
//   without one, what is on the screen saved as the scheme "Pre-High
//   Contrast Scheme" (a record of version 1 with 29 colours); its name is
//   kept as "Pre-HighContrast Scheme". The scheme put into effect is "High
//   Contrast Black (large)", unless "High Contrast Scheme" of the
//   HighContrast key names another, unless "Volital HC Scheme" of
//   Control Panel\Appearance names yet another. Then "Enabled" is 1.
// - off: the kept scheme comes back; when it was the saved one, that scheme
//   and "Current" are deleted again. Then "Enabled" is 0.
//
// The name in HIGHCONTRAST counts for nothing (measured in both Windows with
// tools/high_contrast_fixture.c).
void Application::HighContrastScheme(bool on)
{
    auto &registry = Registry::System();
    const unsigned contrast = AccessOpen("HighContrast", true);
    unsigned appearance = Registry::Missing, schemes = Registry::Missing;
    bool created = false;
    registry.Open(registry.roots[1], "Control Panel\\Appearance", true, appearance, created);
    char enabled[AccessText] = {};
    AccessString(contrast, "Enabled", enabled);
    if (on == (enabled[0] >= '1'))
        return;
    static const char Saved[] = "Pre-High Contrast Scheme";
    if (on)
    {
        char current[AccessText] = {};
        if (!AccessString(appearance, "Current", current) &&
            !registry.Open(registry.roots[1], "Control Panel\\Appearance\\Schemes", true, schemes, created))
        {
            // The screen's appearance as a record of version 1: a word, then
            // NONCLIENTMETRICS, the icon title font as a 16-bit LOGFONT and
            // 29 colours.
            unsigned char record[392 + 29 * 4] = {1, 0};
            const unsigned block = Allocate(340 + 60);
            if (block)
            {
                Write32(block, 340);
                const unsigned metrics[] = {0x29, 340, block, 0}, font[] = {0x1f, 60, block + 340, 0};
                Api("SystemParametersInfoA", metrics);
                Api("SystemParametersInfoA", font);
                Read(block, record + 2, 340);
                unsigned char wide[60] = {};
                Read(block + 340, wide, 60);
                for (unsigned i = 0; i < 5; ++i)
                {
                    record[342 + i * 2] = wide[i * 4];
                    record[343 + i * 2] = wide[i * 4 + 1];
                }
                memcpy(record + 352, wide + 20, 40);
                Free(block);
            }
            for (unsigned i = 0; i < 29; ++i)
            {
                const unsigned index[] = {i};
                const unsigned colour = Api("GetSysColor", index);
                memcpy(record + 392 + i * 4, &colour, 4);
            }
            registry.Set(schemes, Saved, 3, record, sizeof record);
            snprintf(current, sizeof current, "%s", Saved);
        }
        if (contrast != Registry::Missing)
            AccessWrite(contrast, "Pre-HighContrast Scheme", current);
        char scheme[AccessText] = "High Contrast Black (large)";
        AccessString(contrast, "High Contrast Scheme", scheme);
        AccessString(appearance, "Volital HC Scheme", scheme);
        if (ApplyAppearanceScheme(scheme) && contrast != Registry::Missing)
            AccessWrite(contrast, "Enabled", "1");
        return;
    }
    char kept[AccessText] = {};
    if (AccessString(contrast, "Pre-HighContrast Scheme", kept))
    {
        ApplyAppearanceScheme(kept);
        if (!strcasecmp(kept, Saved))
        {
            if (!registry.Open(registry.roots[1], "Control Panel\\Appearance\\Schemes", false, schemes, created))
                registry.DeleteValue(schemes, Saved);
            if (appearance != Registry::Missing)
                registry.DeleteValue(appearance, "Current");
        }
    }
    if (contrast != Registry::Missing)
        AccessWrite(contrast, "Enabled", "0");
}

unsigned Application::AccessibilityParameters(const unsigned *a)
{
    auto &s = AccessLoaded();
    const unsigned action = a[0];
    const bool set = action & 1;
    auto changed = [&] {
        if (a[3] & 2)
            BroadcastMessage(Win98Broadcast::Send, 0x1a, action, 0);
        return 1u;
    };
    // The three switches: a BOOL behind pvParam, set from uiParam.
    if (action == 0x38 || action == 0x39 || (action >= 0x44 && action <= 0x47))
    {
        bool &value = action <= 0x39 ? s.show_sounds : action <= 0x45 ? s.keyboard_preference : s.screen_reader;
        if (!set)
        {
            const unsigned answer = value ? 1 : 0;
            if (!a[2] || !virtual_memory.Access(a[2], 4, true))
            {
                last_error = 87;
                return 0;
            }
            return Store(a[2], &answer, 4) ? 1 : 0;
        }
        value = a[1] != 0;
        if (action == 0x39)
            User::SystemSettings().SetWord(0x2de + 70 * 2, value ? 1 : 0);
        if (a[3] & 1)
        {
            const unsigned key = AccessOpen(action == 0x39 ? "ShowSounds" : nullptr, true);
            if (key != Registry::Missing)
                AccessWrite(key, action == 0x39 ? "On" : action == 0x45 ? "Keyboard Preference" : "Blind Access",
                            value ? "1" : "0");
        }
        return changed();
    }
    unsigned index = AccessCount;
    for (unsigned i = 0; i < AccessCount; ++i)
        if (access_settings[i].action == (action & ~1u))
            index = i;
    if (index == AccessCount)
    {
        last_error = 120;
        return 0;
    }
    const auto &setting = access_settings[index];
    // The structure says its size; another one is refused.
    if (!a[2] || !virtual_memory.Access(a[2], setting.size, set ? false : true) || Read32(a[2]) != setting.size)
    {
        last_error = 87;
        return 0;
    }
    if (!set)
    {
        // A string goes into the buffer the caller's pointer names; the
        // pointer of SoundSentry's effect library is reserved.
        unsigned buffers[AccessTexts] = {}, text = 0;
        for (const auto &field : setting.fields)
            if (field.name && field.text && text < AccessTexts)
                buffers[text++] = action == 0x40 ? 0 : Read32(a[2] + field.offset);
        for (unsigned offset = 4; offset < setting.size; offset += 4)
            Write32(a[2] + offset, s.values[index][offset / 4]);
        text = 0;
        for (const auto &field : setting.fields)
        {
            if (!field.name)
                break;
            if (!field.text || text >= AccessTexts)
                continue;
            const char *value = s.texts[index][text];
            const unsigned buffer = buffers[text++];
            Write32(a[2] + field.offset, buffer);
            const unsigned length = unsigned(strlen(value)) + 1;
            if (buffer && virtual_memory.Access(buffer, length, true))
                Store(buffer, value, length);
        }
        return 1;
    }
    const unsigned before = s.values[index][1];
    unsigned text = 0;
    for (unsigned offset = 4; offset < setting.size; offset += 4)
    {
        const AccessField *field = nullptr;
        for (const auto &f : setting.fields)
            if (f.name && f.offset == offset)
                field = &f;
        if (field && field->text)
        {
            char(&out)[AccessText] = s.texts[index][text++ % AccessTexts];
            const unsigned pointer = Read32(a[2] + offset);
            if (pointer && action != 0x41)
                snprintf(out, sizeof out, "%s", ReadString(pointer));
            continue;
        }
        s.values[index][offset / 4] = Read32(a[2] + offset);
    }
    // Whether a feature is available belongs to the machine, not the caller.
    const unsigned fixed = setting.flags_name ? 0u : 2u;
    s.values[index][1] = (s.values[index][1] & ~fixed) | (before & fixed);
    if (a[3] & 1)
        AccessSave(index);
    // High Contrast turned on or off: Windows leaves the scheme to its
    // helper ENABLE3.DLL, HELPER_SETHIGHCONTRAST and HELPER_CLEARHIGHCONTRAST,
    // which the port does in HighContrastScheme. The helper does it a moment
    // after SystemParametersInfo has returned; here it is done before the
    // call returns.
    if (action == 0x43 && ((before ^ s.values[index][1]) & 1))
        HighContrastScheme((s.values[index][1] & 1) != 0);
    // StickyKeys turned off lets the modifiers it holds go at once, as the
    // VxD does: control code 103h answers none held afterwards.
    if (index == StickyIndex && (before & StickyOn) && !(s.values[index][1] & StickyOn))
        StickyRelease(true);
    // FilterKeys, MouseKeys and StickyKeys tell the status indicators.
    if (index == FilterIndex || index == MouseKeysIndex || index == StickyIndex)
        EnableFeaturesChanged();
    return changed();
}

// \\.\enable (EnableDevice above). The VxD writes no count of bytes, and
// writes the eight bytes of 103h whatever the size of the output.
unsigned Application::EnableVxdControl(const unsigned *a)
{
    // a: handle, code, in, in bytes, out, out bytes, returned, overlapped
    AccessLoaded();
    auto &d = enable_device;
    const unsigned in = a[2], out = a[4];
    switch (a[1])
    {
    case 0x100: // the version, 4.00
        if (out && virtual_memory.Access(out, 4, true)) Write32(out, 0x400);
        return 0;
    case 0x102:
        if (out && virtual_memory.Access(out, 4, true)) Write32(out, d.features);
        return 0;
    case 0x103:
        if (out && virtual_memory.Access(out, 8, true))
        {
            Write32(out, EnableStickyBits());
            Write32(out + 4, d.features);
        }
        return 0;
    case 0x104:
    {
        if (!in || !virtual_memory.Access(in, 12, false)) return 0;
        const unsigned on = Read32(in), window = Read32(in + 4), message = Read32(in + 8);
        unsigned *free = nullptr;
        for (auto &listener : d.listeners)
        {
            if (listener[0] == window)
            {
                listener[0] = listener[1] = 0;
                if (!free) free = listener;
            }
            else if (!listener[0] && !free)
                free = listener;
        }
        if (on && window && free)
        {
            free[0] = window;
            free[1] = message;
        }
        return 0;
    }
    default: // 101h answers four numbers of its own, not followed here
        return 0;
    }
}
// ACCSTAT.EXE of the Windows folder, started for a feature that went on
// with its indicator, at the next message request of any program: the VxD
// asks the shell to start it, a moment after the feature went on.
void Application::ServeAccessibilityStart()
{
    auto &d = enable_device;
    if (!d.start || state == Failed || state == Exited)
        return;
    d.start = false;
    const unsigned buffer = Allocate(300);
    if (!buffer)
        return;
    const unsigned directory[] = {buffer, 260};
    const unsigned length = Api("GetWindowsDirectoryA", directory);
    if (length && length < 260)
    {
        char command[300];
        snprintf(command, sizeof command, "%s\\ACCSTAT.EXE", ReadString(buffer));
        Store(buffer, command, unsigned(strlen(command)) + 1);
        const unsigned exec[] = {buffer, 1};
        const unsigned started = Api("WinExec", exec);
        if (log)
        {
            char text[360];
            snprintf(text, sizeof text, "ACCESSIBILITY started %s answer=%u", command, started);
            log(text);
        }
    }
    Free(buffer);
}

// While the confirmation box is open, only its thread runs: Windows 98 calls
// the helper at application time, and no other program goes on until the
// box is answered (measured: the clock of the taskbar stands still, and a
// program that waits for messages gets none).
namespace
{
unsigned access_confirm_thread = 0, access_confirm_window = 0;
}
bool AccessConfirmThreadRunnable(unsigned id)
{
    return !access_confirm_thread || id == access_confirm_thread;
}
// Where the keys go meanwhile: the focus of the box, past the capture and
// the modes of the threads that stand still (Application::RawKey); 0 when
// no box holds the others.
unsigned AccessConfirmKeyTarget()
{
    const unsigned box = access_confirm_window;
    if (!access_confirm_thread || !box || !User::IsWindow(box))
        return 0;
    const unsigned focus = User::ThreadActivation(access_confirm_thread).focus;
    for (unsigned h = focus; h && User::IsWindow(h); h = User::Parent(h))
        if (h == box)
            return focus;
    return box;
}

// The confirmation box of a hot key, at the next turn of the first process:
// a thread of the port there shows it, as the VxD has the helper show it at
// application time (AccessConfirmDialog). The thread also turns High
// Contrast on or off for a hot key without a box.
void Application::StartAccessConfirm()
{
    auto &c = confirm_state;
    if (!c.pending || c.open)
        return;
    if (!threads[current_thread].context || !Check(cpu->Restore(threads[current_thread].context)))
        return;
    c.open = c.pending;
    c.pending = 0;
    const unsigned args[] = {0, 0, AccessConfirmThread, 0, 0, 0};
    const unsigned handle = CreateThread(args);
    if (handle)
        ThreadApi("CloseHandle", &handle);
    else
        c.open = 0;
}

// HELPER_DISPLAYWARNING of ENABLE3.DLL: its dialog 1 (OK, Cancel,
// Settings..., the text 200 and the check box 201 "Turn off keyboard
// shortcut for this accessibility feature"), titled by the feature's first
// string, the text its next strings until one is missing and then string
// 800 ("Click OK to turn this feature on. ..."). The box is centred on the
// screen without the taskbar, always on top, and takes the foreground. The
// answer: OK 1, Cancel 2, each 100 more with the check box ticked; Settings
// answers as Cancel and opens Accessibility Options at the feature's page.
// OK turns the feature on; with the check box ticked, OK and Cancel only
// take HOTKEYACTIVE away (measured in Windows 98 SE under QEMU with
// tools/access_confirm_fixture.c, and read out of ENABLE3.DLL).
void Application::AccessConfirmDialog()
{
    auto &c = confirm_state;
    struct Done { ConfirmState &c; ~Done() { c.open = 0; } } done{c};
    const unsigned index = c.open - 1;
    if (c.direct)
    {
        AccessFeature(index, !(AccessLoaded().values[index][1] & 1));
        return;
    }
    const ConfirmFeature *feature = ConfirmFor(index);
    if (!feature)
        return;
    unsigned handle = 0, status = 0, size = 0, read = 0;
    if (files.Open("C:\\WINDOWS\\SYSTEM\\ENABLE3.DLL", 1, 3, 3, 0x80, handle, status))
        return;
    unsigned char *module = nullptr;
    bool ok = !files.Size(handle, size) && size >= 64 && size <= (1u << 20);
    if (ok)
    {
        module = new (std::nothrow) unsigned char[size];
        ok = module && !files.Read(handle, module, size, read) && read == size;
    }
    files.Close(handle);
    unsigned error = 0, offset = 0, bytes = 0;
    Win98Ne::Image image;
    ok = ok && image.Parse(module, size, error) && image.ResourceAt(0x8005, 0x8001, nullptr, offset, bytes) &&
         offset + bytes <= size;
    // A string of the module's table, LoadString's way: none when missing.
    auto string = [&](unsigned id, char *out, unsigned capacity) {
        unsigned at = 0, length = 0;
        out[0] = 0;
        if (!image.ResourceAt(0x8006, 0x8000 | ((id >> 4) + 1), nullptr, at, length) || at + length > size)
            return false;
        const unsigned char *p = module + at, *end = p + length;
        for (unsigned i = 0; i < (id & 15) && p < end; ++i)
            p += 1 + *p;
        if (p >= end || !*p || p + 1 + *p > end || *p >= capacity)
            return false;
        memcpy(out, p + 1, *p);
        out[*p] = 0;
        return true;
    };
    unsigned char *converted = nullptr;
    unsigned length = 0;
    if (ok)
    {
        string(feature->strings, c.title, sizeof c.title);
        c.text[0] = 0;
        char line[256];
        for (unsigned id = feature->strings + 1; string(id, line, sizeof line); ++id)
            strncat(c.text, line, sizeof c.text - strlen(c.text) - 1);
        if (string(800, line, sizeof line))
            strncat(c.text, line, sizeof c.text - strlen(c.text) - 1);
        converted = new (std::nothrow) unsigned char[4 * bytes + 64];
        ok = converted && ConvertDialogTemplate(module + offset, bytes, converted, 4 * bytes + 64, length);
    }
    delete[] module;
    if (!ok)
    {
        delete[] converted;
        return;
    }
    c.checked = false;
    const unsigned hwnd = CreateDialogTemplate(converted, length, 0, AccessConfirmProcedure, 0, true);
    delete[] converted;
    if (log)
    {
        char trace[160];
        snprintf(trace, sizeof trace, "ACCESSIBILITY confirmation box %s window=%x thread=%u", c.title, hwnd,
                 ThreadId());
        log(trace);
    }
    unsigned answer = 0;
    if (hwnd)
    {
        // No other program runs until the box is answered.
        struct Hold
        {
            Hold(unsigned id, unsigned box) { access_confirm_thread = id; access_confirm_window = box; }
            ~Hold() { access_confirm_thread = access_confirm_window = 0; }
        } hold(ThreadId(), hwnd);
        c.settings = false;
        answer = RunModal(hwnd);
    }
    if (state == Failed || state == Exited)
        return;
    // OK turns the feature on. With the check box ticked, OK and Cancel
    // alike only take HOTKEYACTIVE away and the feature stays off (measured).
    unsigned &flags = AccessLoaded().values[index][1];
    if (answer >= 100)
    {
        flags &= ~HotKeyActive;
        AccessSave(index);
    }
    else if (answer == 1)
        AccessFeature(index, true);
    if (c.settings)
    {
        // Accessibility Options at the feature's page, through RUNDLL32 as
        // the helper starts it from its dialog procedure; it runs once the
        // box is gone.
        char command[96];
        snprintf(command, sizeof command, "rundll32.exe Shell32.dll,Control_RunDLL access.cpl,,%c", feature->page);
        const unsigned guest = String(command);
        if (guest)
        {
            const unsigned exec[] = {guest, 5}; // SW_SHOW
            Api("WinExec", exec);
            Free(guest);
        }
    }
}

unsigned Application::AccessConfirmMessage(unsigned hwnd, unsigned message, unsigned wp, unsigned lp)
{
    (void)lp;
    auto &c = confirm_state;
    if (message == 0x110) // WM_INITDIALOG
    {
        const unsigned title = String(c.title), text = String(c.text);
        if (title)
            Send(hwnd, 0xc, 0, title); // WM_SETTEXT
        if (text)
            Send(User::GetDlgItem(hwnd, 200), 0xc, 0, text);
        Free(title);
        Free(text);
        // Centred on the screen without the taskbar, halves rounded to zero
        // as the helper's 16-bit arithmetic has them.
        Gdi::RECT r{};
        User::GetWindowRect(hwnd, &r);
        const unsigned cx[] = {0x10}, cy[] = {0x11};
        const int x = int(Api("GetSystemMetrics", cx)) / 2 + (r.left - r.right) / 2,
                  y = int(Api("GetSystemMetrics", cy)) / 2 + (r.top - r.bottom) / 2;
        const unsigned position[] = {hwnd, ~0u, unsigned(x), unsigned(y), 0, 0, 1}; // HWND_TOPMOST, SWP_NOSIZE
        Api("SetWindowPos", position);
        // The helper asks for the foreground, and gets it: a 16-bit caller is
        // not held by the foreground lock.
        User::GrantQueuePass(ThreadId());
        SetForegroundApi(hwnd);
        return 1;
    }
    if (message != 0x111) // WM_COMMAND
        return 0;
    const unsigned id = wp & 0xffff;
    if (id == 201) // the check box
    {
        c.checked = !c.checked;
        return c.checked;
    }
    if (id != 1 && id != 2 && id != 9)
        return 0;
    // The programs go on as the box goes: its activation goes back to the
    // window that had it, whose thread has to run for that.
    access_confirm_thread = 0;
    const unsigned arguments[] = {hwnd, (id == 9 ? 2 : id) + (c.checked ? 100 : 0)};
    Api("EndDialog", arguments);
    if (id == 9)
        c.settings = true; // Accessibility Options at the feature's page
    return 1;
}
