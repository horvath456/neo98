// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "gdi.h"
// New resource adapter. Icon AND/XOR masks retain monochrome inversion.
namespace WinImage {
class Image {
public:
  unsigned width = 0, height = 0, failure = 0;
  bool monochrome = false;
  static void*operator new(__SIZE_TYPE__) noexcept;
  static void operator delete(void*) noexcept;
  unsigned *color = nullptr, *mask = nullptr;
  Image() = default;
  Image(const Image &) = delete;
  Image &operator=(const Image &) = delete;
  ~Image();
  bool DecodeIcon(const unsigned char *, unsigned bytes, unsigned cx = 0,
                  unsigned cy = 0);
  bool Copy(const Image &, unsigned cx = 0, unsigned cy = 0);
  bool Draw(Gdi::HDC, int x, int y, unsigned flags = 3) const;
};
// The frames and steps of an animated cursor (src/win98_animated_cursor.h).
// Every frame is an image of its own with its own hot spot; a step shows
// one frame for its rate, in jiffies of 1/60 s.
struct Animation {
  unsigned frames = 0, steps = 0;
  Image **images = nullptr;       // one per frame, owned
  unsigned *hot = nullptr;        // the hot spot of each frame, x | y << 16
  unsigned *sequence = nullptr;   // the frame of each step
  unsigned *rates = nullptr;      // the time of each step
  static void*operator new(__SIZE_TYPE__) noexcept;
  static void operator delete(void*) noexcept;
  Animation() = default;
  Animation(const Animation &) = delete;
  Animation &operator=(const Animation &) = delete;
  ~Animation();
  bool Allocate(unsigned frame_count, unsigned step_count);
  // A copy with images of their own; null when memory runs out.
  Animation *Clone() const;
  // The step shown `elapsed` microseconds after the animation began.
  unsigned StepAt(unsigned long long elapsed) const;
  // The frame of a step, null for a step that is not there.
  const Image *Frame(unsigned step, unsigned &hot_x, unsigned &hot_y) const;
};
} // namespace WinImage
