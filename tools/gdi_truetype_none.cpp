// SPDX-License-Identifier: GPL-2.0-or-later
// GdiTrueType for the bridges that link gdi.cpp to compare USER's drawing
// (tools/native_build.py, build_user_draw_bridge). They make no outline font,
// so there is nothing to keep, release or smooth; the rasterizer itself
// (gdi_truetype.cpp) would bring the processor along.
#include "../src/gdi_truetype.h"

namespace GdiTrueType
{
void SetSmoothTarget(bool, unsigned) {}
void Retain(const Font *) {}
void Release(const Font *) {}
} // namespace GdiTrueType
