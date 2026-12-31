// SPDX-License-Identifier: GPL-2.0-or-later
// Text between the host (UTF-8) and the guest (its ANSI code page).
#pragma once
#include "../src/win98_code_pages.h"
#include <string>
namespace HostText
{
// The bytes of the machine's ANSI code page for UTF-8 text; what the page has
// no letter for is left out.
inline std::string FromUtf8(const std::string &text)
{
    std::string out;
    for (unsigned long i = 0; i < text.size();)
    {
        unsigned c = static_cast<unsigned char>(text[i++]);
        const unsigned more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        if (more) c &= 0x3f >> more;
        for (unsigned n = 0; n < more && i < text.size(); ++n) c = c << 6 | (static_cast<unsigned char>(text[i++]) & 0x3f);
        if (const unsigned byte = Win98CodePages::Narrow(*Win98CodePages::session.ansi, c)) out += char(byte);
    }
    return out;
}
// UTF-8 for text in the machine's ANSI code page.
inline std::string ToUtf8(const char *text)
{
    std::string out;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text); *p; ++p)
    {
        const unsigned c = Win98CodePages::Wide(*Win98CodePages::session.ansi, *p);
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xc0 | (c >> 6)); out += char(0x80 | (c & 0x3f)); }
        else { out += char(0xe0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3f)); out += char(0x80 | (c & 0x3f)); }
    }
    return out;
}
} // namespace HostText
