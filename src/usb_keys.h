// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// New USB boot-keyboard adapter: USB usages to Win32 virtual keys and PC set-1
// scan codes. This table is native host code. The layout is the handle of a
// Windows layout or its language alone: 0407, 0409, 040A, 040C, 0414, 0419
// and 080A have their virtual keys here, any other one in its file.
#include "win98_keyboard_layouts.h"
namespace UsbKeys
{
struct Key
{
    unsigned vk = 0, scan = 0;
    bool extended = false;
};
// The scan code of a key whose character is the layout's business, 0 for the
// others. A Brazilian keyboard has one more left of the right SHIFT and one
// on the numeric pad.
inline unsigned CharacterScan(unsigned usage)
{
    static const unsigned char letters[] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                            0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
    static const unsigned char signs[] = {0x0c, 0x0d, 0x1a, 0x1b, 0x2b, 0x2b, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35};
    if (usage >= 4 && usage <= 0x1d) return letters[usage - 4];
    if (usage >= 0x1e && usage <= 0x27) return 2 + usage - 0x1e;
    if (usage >= 0x2d && usage <= 0x38) return signs[usage - 0x2d];
    return usage == 0x64 ? 0x56 : usage == 0x85 ? 0x7e : usage == 0x87 ? 0x73 : 0;
}
inline Key Map(unsigned usage, unsigned language, bool numlock)
{
    if (const auto *layout = Win98KeyboardTranslate::FindLayout(language))
    {
        if (layout->scans)
            if (const unsigned scan = CharacterScan(usage); scan && layout->scans[scan]) return {layout->scans[scan], scan, false};
        language = layout->scans ? 0x409 : layout->language;
    }
    if (usage >= 4 && usage <= 0x1d)
    {
        unsigned vk = 'A' + usage - 4;
        if (language == 0x407)
        {
            if (vk == 'Y')
                vk = 'Z';
            else if (vk == 'Z')
                vk = 'Y';
        }
        else if (language == 0x40c)
        {
            switch (vk)
            {
            case 'A': vk = 'Q'; break;
            case 'Q': vk = 'A'; break;
            case 'W': vk = 'Z'; break;
            case 'Z': vk = 'W'; break;
            case 'M': vk = 0xbc; break; // comma; M is right of L
            default: break;
            }
        }
        return {vk, CharacterScan(usage), false};
    }
    if (usage >= 0x1e && usage <= 0x27)
        return {usage == 0x27 ? '0' : '1' + usage - 0x1e, 2 + usage - 0x1e, false};
    if (usage >= 0x3a && usage <= 0x45)
        return {0x70 + usage - 0x3a, usage < 0x44 ? 0x3b + usage - 0x3a : 0x57 + usage - 0x44, false};
    if (usage >= 0x59 && usage <= 0x63)
    {
        static const unsigned char scan[] = {0x4f, 0x50, 0x51, 0x4b, 0x4c, 0x4d,
                                             0x47, 0x48, 0x49, 0x52, 0x53};
        static const unsigned char nav[] = {0x23, 0x28, 0x22, 0x25, 0x0c, 0x27, 0x24, 0x26, 0x21, 0x2d, 0x2e};
        return {numlock ? (usage <= 0x61   ? 0x61 + usage - 0x59
                           : usage == 0x62 ? 0x60
                                           : 0x6e)
                        : nav[usage - 0x59],
                scan[usage - 0x59], false};
    }
    if (usage >= 0x2d && usage <= 0x38)
    {
        static const unsigned char us[] = {0xbd, 0xbb, 0xdb, 0xdd, 0xdc, 0xdc,
                                           0xba, 0xde, 0xc0, 0xbc, 0xbe, 0xbf};
        // KBDGR, KBDSP and KBDLA put the same virtual keys here.
        static const unsigned char de[] = {0xdb, 0xdd, 0xba, 0xbb, 0xbf, 0xbf,
                                           0xc0, 0xde, 0xdc, 0xbc, 0xbe, 0xbd};
        static const unsigned char no[] = {0xbb, 0xdb, 0xdd, 0xba, 0xbf, 0xbf,
                                           0xc0, 0xde, 0xdc, 0xbc, 0xbe, 0xbd};
        static const unsigned char fr[] = {0xdb, 0xbb, 0xdd, 0xba, 0xdc, 0xdc,
                                           'M', 0xc0, 0xde, 0xbe, 0xbf, 0xdf};
        const auto *keys = language == 0x40c ? fr : language == 0x414 ? no : language == 0x407 || language == 0x40a || language == 0x80a ? de : us;
        return {keys[usage - 0x2d], CharacterScan(usage), false};
    }
    switch (usage)
    {
    case 0x28:
        return {13, 0x1c, false};
    case 0x29:
        return {27, 1, false};
    case 0x2a:
        return {8, 0xe, false};
    case 0x2b:
        return {9, 0xf, false};
    case 0x2c:
        return {32, 0x39, false};
    case 0x39:
        return {0x14, 0x3a, false};
    case 0x46:
        return {0x2c, 0x37, true};
    case 0x47:
        return {0x91, 0x46, false};
    case 0x48:
        return {0x13, 0x45, false};
    case 0x49:
        return {0x2d, 0x52, true};
    case 0x4a:
        return {0x24, 0x47, true};
    case 0x4b:
        return {0x21, 0x49, true};
    case 0x4c:
        return {0x2e, 0x53, true};
    case 0x4d:
        return {0x23, 0x4f, true};
    case 0x4e:
        return {0x22, 0x51, true};
    case 0x4f:
        return {0x27, 0x4d, true};
    case 0x50:
        return {0x25, 0x4b, true};
    case 0x51:
        return {0x28, 0x50, true};
    case 0x52:
        return {0x26, 0x48, true};
    case 0x53:
        return {0x90, 0x45, false};
    case 0x54:
        return {0x6f, 0x35, true};
    case 0x55:
        return {0x6a, 0x37, false};
    case 0x56:
        return {0x6d, 0x4a, false};
    case 0x57:
        return {0x6b, 0x4e, false};
    case 0x58:
        return {13, 0x1c, true};
    case 0x64:
        return {0xe2, 0x56, false};
    case 0x65:
        return {0x5d, 0x5d, true};
    // HID modifiers. Host RawKey wants the generic VK; the scan code and the
    // extended bit tell the left key from the right one.
    case 0xe0:
        return {0x11, 0x1d, false}; // left Ctrl
    case 0xe1:
        return {0x10, 0x2a, false}; // left Shift
    case 0xe2:
        return {0x12, 0x38, false}; // left Alt
    case 0xe3:
        return {0x5b, 0x5b, true}; // left Windows
    case 0xe4:
        return {0x11, 0x1d, true}; // right Ctrl
    case 0xe5:
        return {0x10, 0x36, false}; // right Shift
    case 0xe6:
        return {0x12, 0x38, true}; // right Alt
    case 0xe7:
        return {0x5c, 0x5c, true}; // right Windows
    default:
        return {};
    }
}
} // namespace UsbKeys
