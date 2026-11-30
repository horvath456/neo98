// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// GDI.EXE's wide line: a polyline drawn directly with a pen wider than a
// pixel (Polyline, LineTo and the outlines of the shapes that GDI draws as
// polylines). Windows 98 does not widen the path for these; it sweeps a
// pen polygon of 16 vertices along the polyline and fills the one polygon
// that comes out with the pen's colour. The cap and join of the pen play
// no part.
//
// The pen: a pen of up to 5 pixels is a square, a wider one a 16-gon of
// radius w/2 (the vertices at 11.25 + 22.5k degrees, scaled from a table of
// radius 10000 by w/20000 with rounding half away from zero). Vertex 0 is
// left of the centre, slightly up; the vertices go round clockwise on the
// screen. Each segment gets one of 16 directions from the signs of its
// offsets and from whether the smaller offset is more than half the larger
// one. At each point the outline turns from the direction before to the
// one after: on the side the turn goes to (a turn of up to half a circle),
// the pen's vertices between the two directions; on the other side only
// the opposite vertices of the two directions. The start and the end of
// the polyline turn half a circle, which makes the caps.
#include <vector>

namespace Win98WideLine {
struct Point {
  int x, y;
};

// GDI's MulDiv: the magnitude rounded half up, the sign applied after.
inline int MulDiv(int a, int b, int c) {
  const bool negative = (a < 0) != (b < 0) != (c < 0);
  const unsigned long long ua = a < 0 ? -(long long)a : a, ub = b < 0 ? -(long long)b : b,
                           uc = c < 0 ? -(long long)c : c;
  const long long q = (long long)((ua * ub + uc / 2) / uc);
  return int(negative ? -q : q);
}

inline short Word(int v) { return short(v & 0xffff); }

// The 16 vertices of the pen for the device widths wx and wy (each at least 1).
inline void Pen(Point pen[16], int wx, int wy) {
  if (wx < 1) wx = 1;
  if (wy < 1) wy = 1;
  if (wx > 5) {
    static const short table[16][2] = {
        {-9808, -1951}, {-8317, -5556}, {-5556, -8317}, {-1951, -9808},
        {1951, -9808},  {5556, -8317},  {8317, -5556},  {9808, -1951},
        {9808, 1951},   {8317, 5556},   {5556, 8317},   {1951, 9808},
        {-1951, 9808},  {-5556, 8317},  {-8317, 5556},  {-9808, 1951}};
    for (int i = 0; i < 16; ++i)
      pen[i] = {MulDiv(table[i][0], wx, 20000), MulDiv(table[i][1], wy, 20000)};
    // The opposite vertices lie exactly the width apart on the axes.
    pen[15].x = pen[0].x = pen[7].x - wx;
    pen[4].y = pen[3].y = pen[12].y - wy;
    return;
  }
  // A square: four vertices at each corner, from the bottom-right corner
  // (w/2 rounded) back by the width.
  for (int i = 4; i < 16; ++i)
    pen[i] = {MulDiv(i < 12 ? 10000 : -10000, wx, 20000), MulDiv(i < 8 ? -10000 : 10000, wy, 20000)};
  const int left = pen[7].x - wx, top = pen[12].y - wy;
  for (int i : {15, 14, 13, 12, 3, 2, 1, 0})
    pen[i].x = left;
  for (int i : {7, 6, 5, 4, 3, 2, 1, 0})
    pen[i].y = top;
}

// The direction of a segment, 0..15.
inline int Direction(int dx, int dy) {
  int d = 7;
  int cx = Word(dx), ax = Word(dy);
  if (cx < 0) { d ^= 15; cx = -cx; }
  if (ax < 0) { d ^= 7; ax = -ax; }
  if (ax < cx) { d ^= 3; const int t = cx; cx = ax; ax = t; }
  if ((ax >> 1) < cx) d ^= 1;
  return d;
}

// The outline of the polyline: one closed polygon (its first point not
// repeated at the end), in device coordinates.
inline std::vector<Point> Outline(const Point *points, unsigned count, const Point pen[16]) {
  std::vector<Point> front, back;
  int dh = -1;
  for (unsigned i = 0; i < count; ++i) {
    const Point p = points[i];
    int dl = dh;
    if (i + 1 == count) {
      dh = (dl + 8) & 15;
    } else {
      dh = Direction(Word(points[i + 1].x - p.x), Word(points[i + 1].y - p.y));
      if (dl < 0)
        dl = (dh + 8) & 15;
    }
    auto at = [&](int k) { return Point{Word(p.x + pen[k & 15].x), Word(p.y + pen[k & 15].y)}; };
    const int turn = (dh - dl + 16) & 15;
    if (turn <= 8) {
      for (int k = 0; k <= turn; ++k)
        front.push_back(at(dl + k));
      back.push_back(at(dl + 8));
      if (dl != dh)
        back.push_back(at(dh + 8));
    } else {
      front.push_back(at(dl));
      front.push_back(at(dh));
      for (int k = 0; k <= 16 - turn; ++k)
        back.push_back(at(dl + 8 - k));
    }
  }
  // The back side follows backwards; GDI's count leaves out its last point
  // (the start point's, already in the cap).
  for (size_t i = back.size(); i-- > 1;)
    front.push_back(back[i]);
  return front;
}
} // namespace Win98WideLine
