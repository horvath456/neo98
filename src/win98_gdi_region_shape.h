// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Scan conversion of a closed polygon by sampling every scan line at its
// pixel centre. Only ExtCreateRegion with a transform uses it; the polygon,
// ellipse, round rectangle and path regions take GDI's own edge walk
// (EdgeRegion in src/gdi_region_api.inc), as Windows 98 does.
namespace Win98GdiRegionShape {
struct Point { int x, y; };
constexpr unsigned MaxCrossings = 1024;
// Samples every scan line at its pixel centre. ALTERNATE (1) counts parity,
// WINDING (2) the running direction sum. Emit(y, left, right) reports one
// span and answers false to stop. Returns false on a rejected argument or a
// stopped emitter.
template <class Emit>
bool Spans(const Point *p, unsigned count, unsigned mode, Emit emit) {
  if (count < 2 || (mode != 1 && mode != 2))
    return false;
  int top = p[0].y, bottom = p[0].y;
  for (unsigned i = 1; i < count; ++i) {
    if (p[i].y < top) top = p[i].y;
    if (p[i].y > bottom) bottom = p[i].y;
  }
  for (int y = top; y < bottom; ++y) {
    struct Crossing { double x; int direction; } crossings[MaxCrossings];
    unsigned n = 0;
    const double sample = y + 0.5;
    for (unsigned i = 0; i < count; ++i) {
      const Point a = p[i], b = p[(i + 1) % count];
      if (a.y == b.y) continue;
      const int lo = a.y < b.y ? a.y : b.y, hi = a.y < b.y ? b.y : a.y;
      if (sample < lo || sample >= hi) continue;
      const double x = a.x + (sample - a.y) * (double)(b.x - a.x) / (double)(b.y - a.y);
      if (n < MaxCrossings) crossings[n++] = {x, b.y > a.y ? 1 : -1};
    }
    for (unsigned i = 1; i < n; ++i)
      for (unsigned j = i; j > 0 && crossings[j - 1].x > crossings[j].x; --j) {
        const auto c = crossings[j]; crossings[j] = crossings[j - 1]; crossings[j - 1] = c;
      }
    int winding = 0;
    for (unsigned i = 0; i + 1 < n; ++i) {
      winding += mode == 2 ? crossings[i].direction : 1;
      const bool inside = mode == 2 ? winding != 0 : (winding & 1) != 0;
      if (!inside) continue;
      auto up = [](double v) { const int i = (int)v; return (double)i < v ? i + 1 : i; }; // ceil without libm
      const int left = up(crossings[i].x - 0.5), right = up(crossings[i + 1].x - 0.5);
      if (right <= left) continue;
      if (!emit(y, left, right)) return false;
    }
  }
  return true;
}
} // namespace Win98GdiRegionShape
