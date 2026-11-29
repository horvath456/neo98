// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Portable equivalent of DIBENG's generated SHRD/SAR pixel conversions.
// Original DIB_DIBBLT -> setup3:30EC -> generator5:0000 emits these
// for direct-color pixels. They differ from the ColorInfo lookup tables.
namespace Win98DibRaster {
using U = unsigned;
inline U Expand(U value, unsigned bits) {
  const U mask = (1u << bits) - 1;
  value &= mask;
  return (value << (8 - bits)) | ((value & 1) ? ((1u << (8 - bits)) - 1) : 0);
}
inline U To32(U value, U depth, bool rgb565) {
  if (depth == 24)
    return value & 0xffffff;
  if (depth != 16)
    return value;
  const U b = Expand(value, 5), g = Expand(value >> 5, rgb565 ? 6 : 5),
          r = Expand(value >> (rgb565 ? 11 : 10), 5);
  return b | (g << 8) | (r << 16) | (rgb565 ? 0 : (value & 0x8000) << 9);
}
// The alternating 24-bit loads retain one byte from the previous EAX.
inline U Load24(U previous, U value, U pixel) {
  return (value & 0xffffff) |
         (((previous >> ((pixel & 1) ? 16 : 8)) & 255) << 24);
}
// The generated monochrome path averages red/blue first, then green.
// For RGB565 the first word of each DWORD keeps six green bits; the
// second generated word conversion masks to five. Both use threshold15.
inline U Monochrome(U value, U depth, bool rgb565, U pixel) {
  const U blue = depth == 16 ? value & 31 : value & 255;
  const U red =
      depth == 16 ? (value >> (rgb565 ? 11 : 10)) & 31 : (value >> 16) & 255;
  const U green = depth == 16
                      ? (value >> 5) & (rgb565 && !(pixel & 1) ? 63 : 31)
                      : (value >> 8) & 255;
  return (((blue + red) / 2 + green) / 2) >= (depth == 16 ? 15u : 127u);
}
inline U Convert(U value, U sourceDepth, bool source565, U targetDepth,
                 bool target565) {
  if (sourceDepth == targetDepth && source565 == target565)
    return value;
  value = To32(value, sourceDepth, source565);
  if (targetDepth == 16) {
    if (target565)
      return ((value >> 3) & 31) | ((value >> 5) & 0x7e0) |
             ((value >> 8) & 0xf800);
    return ((value >> 3) & 31) | ((value >> 6) & 0x3e0) |
           ((value >> 9) & 0xfc00);
  }
  return targetDepth == 24 ? value & 0xffffff : value;
}
// GetDIBits into 8 or 4 bits from a bitmap of more than eight bits (value as
// To32 gives it, red in bits 16..23). Windows 98 makes up the colour table of
// the depth. 8 bits: a cube of eight reds and eight greens (0, 32, 64 .. 192,
// 255) and four blues (0, 64, 128, 255), the entry r/32*32 + g/32*4 + b/64,
// and a pixel goes into the cube cell its colour falls into. 4 bits: the
// sixteen colours of the VGA in the order of the default palette, and a
// pixel is the nearest of them (squared distance) to its colour cut to five
// bits per channel, the later entry when two are as near. Measured under
// QEMU with tools/dib_depth_fixture.c, 256 colours spread over the cube.
inline U CubeIndex(U value) {
  return (((value >> 16) & 255) >> 5) << 5 | (((value >> 8) & 255) >> 5) << 2 | ((value & 255) >> 6);
}
inline U CubeColor(U index) {
  static const unsigned char eight[] = {0, 32, 64, 96, 128, 160, 192, 255}, four[] = {0, 64, 128, 255};
  return U(eight[(index >> 5) & 7]) << 16 | U(eight[(index >> 2) & 7]) << 8 | four[index & 3];
}
inline U VgaColor(U index) {
  static const U colors[16] = {0x000000, 0x800000, 0x008000, 0x808000, 0x000080, 0x800080, 0x008080, 0xc0c0c0,
                               0x808080, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xffffff};
  return colors[index & 15];
}
inline U VgaIndex(U value) {
  const int r = int((value >> 16) & 0xf8), g = int((value >> 8) & 0xf8), b = int(value & 0xf8);
  U best = 0, nearest = ~0u;
  for (U i = 0; i < 16; ++i) {
    const U c = VgaColor(i);
    const int dr = r - int(c >> 16), dg = g - int((c >> 8) & 255), db = b - int(c & 255);
    const U distance = U(dr * dr + dg * dg + db * db);
    if (distance <= nearest) { nearest = distance; best = i; }
  }
  return best;
}
// A pixel of a palette DIB going into 4 bits of fewer colours takes the colour
// of its entry and the nearest VGA colour at full precision, the earlier
// entry on a tie (8 to 4 bits, measured with tools/dib_depth_fixture.c).
inline U VgaNearest(U value) {
  const int r = int((value >> 16) & 255), g = int((value >> 8) & 255), b = int(value & 255);
  U best = 0, nearest = ~0u;
  for (U i = 0; i < 16; ++i) {
    const U c = VgaColor(i);
    const int dr = r - int(c >> 16), dg = g - int((c >> 8) & 255), db = b - int(c & 255);
    const U distance = U(dr * dr + dg * dg + db * db);
    if (distance < nearest) { nearest = distance; best = i; }
  }
  return best;
}
} // namespace Win98DibRaster
