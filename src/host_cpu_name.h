// SPDX-License-Identifier: GPL-2.0-or-later
// The processor name and vendor the host reports for itself. Windows 98
// shows them as the CentralProcessor Identifier and VendorIdentifier, and
// the x86 engines return the name in the CPUID brand leaves. Both strings
// are read from the host, never compiled in.
#pragma once
extern "C" bool neo98_cpu_brand(char *out, unsigned size);
extern "C" bool neo98_cpu_vendor(char *out, unsigned size);
