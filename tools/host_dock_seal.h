// SPDX-License-Identifier: GPL-2.0-or-later
// The signature of a bundle this host writes for the Dock icon of a guest
// program (tools/host_dock.mm).
//
// The helper's own signature is that of a single program. In a bundle macOS
// wants more of it: the Info.plist and a list of the bundle's files, both
// sealed. Without them its check ends in "code has no resources but signature
// indicates they must be present", and Gatekeeper, which looks at a program's
// first start even when nothing is under quarantine, reports the bundle as
// damaged. So the copy gets an ad hoc signature that seals the bundle, the one
// `codesign --force --sign -` would write. codesign itself needs
// codesign_allocate of the Xcode tools, which a user's Mac need not have.
#pragma once
#import <Foundation/Foundation.h>
#include <CommonCrypto/CommonDigest.h>
#include <mach-o/loader.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace HostDockSeal
{
using Bytes = std::vector<unsigned char>;

inline void Big(Bytes &out, uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back((unsigned char)(value >> shift));
}
inline void Big64(Bytes &out, uint64_t value)
{
    Big(out, uint32_t(value >> 32));
    Big(out, uint32_t(value));
}
inline void Append(Bytes &out, const Bytes &more) { out.insert(out.end(), more.begin(), more.end()); }
inline Bytes Sha256(const void *data, size_t size)
{
    Bytes hash(CC_SHA256_DIGEST_LENGTH);
    CC_SHA256(data, CC_LONG(size), hash.data());
    return hash;
}
inline Bytes Sha256(NSData *data) { return Sha256(data.bytes, data.length); }

// Contents/_CodeSignature/CodeResources for the files given by their path in
// Contents: the hashes, and the rules of codesign that say which files count.
// The program and Info.plist are not in it, the signature holds those itself.
inline NSData *Resources(NSDictionary<NSString *, NSData *> *files)
{
    NSMutableDictionary *first = [NSMutableDictionary dictionary], *second = [NSMutableDictionary dictionary];
    for (NSString *path in files)
    {
        NSData *data = files[path];
        NSMutableData *sha1 = [NSMutableData dataWithLength:CC_SHA1_DIGEST_LENGTH];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        CC_SHA1(data.bytes, CC_LONG(data.length), (unsigned char *)sha1.mutableBytes);
#pragma clang diagnostic pop
        const Bytes sha256 = Sha256(data);
        first[path] = sha1;
        second[path] = @{@"hash2" : [NSData dataWithBytes:sha256.data() length:sha256.size()]};
    }
    NSDictionary *rules = @{
        @"^Resources/" : @YES,
        @"^Resources/.*\\.lproj/" : @{@"optional" : @YES, @"weight" : @1000.0},
        @"^Resources/.*\\.lproj/locversion.plist$" : @{@"omit" : @YES, @"weight" : @1100.0},
        @"^Resources/Base\\.lproj/" : @{@"weight" : @1010.0},
        @"^version.plist$" : @YES,
    };
    NSDictionary *rules2 = @{
        @".*\\.dSYM($|/)" : @{@"weight" : @11.0},
        @"^(.*/)?\\.DS_Store$" : @{@"omit" : @YES, @"weight" : @2000.0},
        @"^.*" : @YES,
        @"^Info\\.plist$" : @{@"omit" : @YES, @"weight" : @20.0},
        @"^PkgInfo$" : @{@"omit" : @YES, @"weight" : @20.0},
        @"^Resources/" : @{@"weight" : @20.0},
        @"^Resources/.*\\.lproj/" : @{@"optional" : @YES, @"weight" : @1000.0},
        @"^Resources/.*\\.lproj/locversion.plist$" : @{@"omit" : @YES, @"weight" : @1100.0},
        @"^Resources/Base\\.lproj/" : @{@"weight" : @1010.0},
        @"^embedded\\.provisionprofile$" : @{@"weight" : @20.0},
        @"^version\\.plist$" : @{@"weight" : @20.0},
    };
    return [NSPropertyListSerialization
        dataWithPropertyList:@{@"files" : first, @"files2" : second, @"rules" : rules, @"rules2" : rules2}
                      format:NSPropertyListXMLFormat_v1_0
                     options:0
                       error:nil];
}

// The program with its signature replaced by one that names `identifier` and
// seals the two files. nil for anything but a signed 64-bit program of one
// architecture whose signature is the end of the file, as every linker and
// codesign leave it.
inline NSData *Sign(NSData *program, const std::string &identifier, NSData *info, NSData *resources)
{
    constexpr uint32_t Page = 4096, SpecialSlots = 3, HeaderBytes = 88;
    NSMutableData *image = [program mutableCopy];
    unsigned char *base = (unsigned char *)image.mutableBytes;
    mach_header_64 header;
    if (!info || !resources || image.length < sizeof header) return nil;
    memcpy(&header, base, sizeof header);
    if (header.magic != MH_MAGIC_64 || header.sizeofcmds > image.length - sizeof header) return nil;
    size_t signature_at = 0, linkedit_at = 0;
    uint64_t text_at = 0, text_bytes = 0;
    for (size_t at = sizeof header, end = at + header.sizeofcmds, i = 0; i < header.ncmds; ++i)
    {
        load_command command;
        if (end - at < sizeof command) return nil;
        memcpy(&command, base + at, sizeof command);
        if (command.cmdsize < sizeof command || command.cmdsize > end - at) return nil;
        if (command.cmd == LC_CODE_SIGNATURE && command.cmdsize >= sizeof(linkedit_data_command)) signature_at = at;
        if (command.cmd == LC_SEGMENT_64 && command.cmdsize >= sizeof(segment_command_64))
        {
            segment_command_64 segment;
            memcpy(&segment, base + at, sizeof segment);
            if (!strncmp(segment.segname, SEG_LINKEDIT, sizeof segment.segname)) linkedit_at = at;
            if (!strncmp(segment.segname, SEG_TEXT, sizeof segment.segname))
            {
                text_at = segment.fileoff;
                text_bytes = segment.filesize;
            }
        }
        at += command.cmdsize;
    }
    if (!signature_at || !linkedit_at || !text_bytes) return nil;
    linkedit_data_command place;
    segment_command_64 linkedit;
    memcpy(&place, base + signature_at, sizeof place);
    memcpy(&linkedit, base + linkedit_at, sizeof linkedit);
    if (uint64_t(place.dataoff) + place.datasize != image.length || place.dataoff < linkedit.fileoff ||
        linkedit.fileoff + linkedit.filesize != image.length)
        return nil;

    // The hashes: the three sealed files from the back to the front, then
    // the pages of the program up to its signature.
    const uint32_t pages = (place.dataoff + Page - 1) / Page;
    const uint32_t hashes_at = HeaderBytes + uint32_t(identifier.size()) + 1 + SpecialSlots * CC_SHA256_DIGEST_LENGTH;
    const uint32_t directory_bytes = hashes_at + pages * CC_SHA256_DIGEST_LENGTH;
    Bytes requirements; // None, as every ad hoc signature.
    Big(requirements, 0xfade0c01);
    Big(requirements, 12);
    Big(requirements, 0);
    Bytes certificate; // An empty wrapper: signed by nobody.
    Big(certificate, 0xfade0b01);
    Big(certificate, 8);
    const uint32_t directory_at = 12 + 3 * 8, requirements_at = directory_at + directory_bytes,
                   certificate_at = requirements_at + uint32_t(requirements.size()),
                   total = certificate_at + uint32_t(certificate.size());

    // The place of the signature first: its command and the segment around it
    // are part of the first page.
    place.datasize = (total + 15) & ~15u;
    linkedit.filesize = place.dataoff + place.datasize - linkedit.fileoff;
    linkedit.vmsize = std::max<uint64_t>(linkedit.vmsize, (linkedit.filesize + 0x3fff) & ~0x3fffull);
    memcpy(base + signature_at, &place, sizeof place);
    memcpy(base + linkedit_at, &linkedit, sizeof linkedit);

    Bytes out;
    Big(out, 0xfade0cc0); // The super blob: what it holds, and where.
    Big(out, total);
    Big(out, 3);
    Big(out, 0);
    Big(out, directory_at);
    Big(out, 2);
    Big(out, requirements_at);
    Big(out, 0x10000);
    Big(out, certificate_at);
    Big(out, 0xfade0c02); // The code directory.
    Big(out, directory_bytes);
    Big(out, 0x20400);
    Big(out, 2); // Ad hoc.
    Big(out, hashes_at);
    Big(out, HeaderBytes); // The identifier follows the header.
    Big(out, SpecialSlots);
    Big(out, pages);
    Big(out, place.dataoff);
    out.insert(out.end(), {CC_SHA256_DIGEST_LENGTH, 2, 0, 12}); // SHA-256, no platform, 2^12 bytes per page.
    Big(out, 0);
    Big(out, 0); // No scattered pages,
    Big(out, 0); // no team,
    Big(out, 0);
    Big64(out, 0); // and a length that fits 32 bits.
    Big64(out, text_at);
    Big64(out, text_bytes);
    Big64(out, 1); // A main program.
    out.insert(out.end(), identifier.begin(), identifier.end());
    out.push_back(0);
    Append(out, Sha256(resources));
    Append(out, Sha256(requirements.data(), requirements.size()));
    Append(out, Sha256(info));
    for (uint32_t at = 0; at < place.dataoff; at += Page)
        Append(out, Sha256(base + at, std::min(Page, place.dataoff - at)));
    Append(out, requirements);
    Append(out, certificate);
    if (out.size() != total) return nil;
    out.resize(place.datasize);
    image.length = place.dataoff;
    [image appendBytes:out.data() length:out.size()];
    return image;
}
} // namespace HostDockSeal
