// SPDX-License-Identifier: GPL-2.0-or-later
// GDI paths, curves, and flood fills.
namespace {
// Frees the path object a device context still holds. GDI does this
// for DeleteDC and for SETDCSTATE, the worker behind RestoreDC.
void ReleasePath(Context &dc) {
  if (!dc.path)
    return;
  free(dc.path->points);
  free(dc.path->types);
  free(dc.path);
  dc.path = nullptr;
}
constexpr const char *PathNames[] = {
    "BeginPath",      "EndPath",     "AbortPath",   "CloseFigure",
    "FillPath",       "StrokePath",  "StrokeAndFillPath", "FlattenPath",
    "WidenPath",      "PathToRegion","SelectClipPath",    "GetPath",
    "SetArcDirection","GetArcDirection",
    "PolyBezier",     "PolyBezierTo","PolylineTo",  "PolyPolyline",
    "FloodFill",      "ExtFloodFill"};
constexpr ApiIdTable PathIds(PathNames);

// GDI takes the path object from the local heap and grows it while
// records arrive. The native store keeps the same two pieces of information
// per point that GetPath hands back: the logical point and its type byte.
bool ReservePath(Context &dc, unsigned more) {
  if (!dc.path) {
    dc.path = (GdiPath *)calloc(1, sizeof(GdiPath));
    if (!dc.path)
      return false;
  }
  auto &p = *dc.path;
  if (p.count + more <= p.capacity)
    return true;
  unsigned capacity = p.capacity ? p.capacity : 64;
  while (capacity < p.count + more) {
    if (capacity > 0x4000000u)
      return false;
    capacity *= 2;
  }
  auto *points = (Win98GdiPath::Point *)realloc(p.points, capacity * sizeof(Win98GdiPath::Point));
  if (!points)
    return false;
  p.points = points;
  auto *types = (unsigned char *)realloc(p.types, capacity);
  if (!types)
    return false;
  p.types = types;
  p.capacity = capacity;
  return true;
}
bool AddPathPoint(Context &dc, int x, int y, unsigned char type) {
  // Every figure start ends a pending MoveTo.
  if ((type & 6) == Win98GdiPath::MoveToType)
    dc.path_flags &= ~Win98GdiPath::Moved;
  if (!ReservePath(dc, 1))
    return false;
  auto &p = *dc.path;
  p.points[p.count] = {x, y};
  p.types[p.count] = type;
  ++p.count;
  return true;
}
// BEGINPATH drops whatever the DC still carries and takes a fresh
// object; ABORTPATH drops it and clears the open bit.
bool BeginPathObject(Context &dc) {
  ReleasePath(dc);
  dc.path_flags &= ~(Win98GdiPath::Open | Win98GdiPath::Curved | Win98GdiPath::Moved);
  if (!ReservePath(dc, 1))
    return false;
  dc.path_flags |= Win98GdiPath::Open;
  return true;
}
// Consumers flatten the path while the Curved bit is set. Each Bezier run
// becomes the corresponding sequence of line segments.
bool FlattenStoredPath(Context &dc) {
  if (!dc.path || !(dc.path_flags & Win98GdiPath::Curved))
    return true;
  auto &p = *dc.path;
  auto *points = (Win98GdiPath::Point *)calloc(p.count ? p.count : 1, sizeof(Win98GdiPath::Point));
  auto *types = (unsigned char *)calloc(p.count ? p.count : 1, 1);
  if (!points || !types) {
    free(points);
    free(types);
    return false;
  }
  const unsigned source_count = p.count;
  for (unsigned i = 0; i < source_count; ++i) {
    points[i] = p.points[i];
    types[i] = p.types[i];
  }
  p.count = 0;
  bool ok = true;
  Win98GdiPath::Point previous{0, 0};
  for (unsigned i = 0; ok && i < source_count;) {
    const unsigned char type = types[i] & 6;
    if (type == Win98GdiPath::BezierToType && i >= 1 && i + 2 < source_count) {
      const Win98GdiPath::Point curve[4] = {previous, points[i], points[i + 1],
                                            points[i + 2]};
      const unsigned char last = types[i + 2];
      ok = Win98GdiPath::Curve(curve, [&](Win98GdiPath::Point q) {
        return AddPathPoint(dc, q.x, q.y, Win98GdiPath::LineToType);
      });
      if (ok && p.count) {
        p.types[p.count - 1] = (unsigned char)(Win98GdiPath::LineToType |
                                               (last & Win98GdiPath::CloseFigureType));
        previous = points[i + 2];
      }
      i += 3;
      continue;
    }
    ok = AddPathPoint(dc, points[i].x, points[i].y, types[i]);
    previous = points[i];
    ++i;
  }
  free(points);
  free(types);
  if (ok)
    dc.path_flags &= ~Win98GdiPath::Curved;
  return ok;
}
// The guard every consumer runs first: (FILLPATH),
// (FLATTENPATH), (PATHTOREGION), (SELECTCLIPPATH),
// (STROKEANDFILLPATH), (STROKEPATH) and (WIDENPATH) are the
// same three tests in the same order: a path must exist, it must be closed,
// and a curved path is flattened before anything else happens.
bool UsablePath(Context &dc) {
  if (!dc.path || !dc.path->count || (dc.path_flags & Win98GdiPath::Open))
    return false;
  return FlattenStoredPath(dc);
}
// The stored path as GDI keeps it for its widener: blocks of 28.4 device
// points, one of lines or of Bezier points each, the first of a figure
// flagged 2 and the last of a closed figure 4; the Bezier points stay as
// they are, the widener flattens them in 28.4 itself.
using Output = Win98GdiWiden::Outline;
bool WidenStoredPath(Context &dc, unsigned pen_flags, int width, uint32_t limit, Output &out, bool close_all = false) {
  // StrokeAndFillPath has the path flattened by its fill (in 28.4) and
  // closed before the stroke sees it.
  const bool flatten = close_all;
  const auto &mapping = dc.current.mapping;
  Win98GdiWiden::Widener w(pen_flags, width, limit, (mapping.transform_flags & 1) != 0);
  w.window_x = mapping.window_extent.x; w.window_y = mapping.window_extent.y;
  w.viewport_x = mapping.viewport_extent.x; w.viewport_y = mapping.viewport_extent.y;
  const auto &p = *dc.path;
  for (unsigned i = 0; i < p.count; ++i) {
    const unsigned type = p.types[i] & 6;
    const auto d = DevicePoint(dc.current, p.points[i].x, p.points[i].y);
    const Win98GdiWiden::P q{int(unsigned(d.x) << 4), int(unsigned(d.y) << 4)};
    const bool bezier = type == Win98GdiPath::BezierToType && !flatten;
    if (type == Win98GdiPath::BezierToType && flatten && !w.blocks.empty() && !w.blocks.back().points.empty() &&
        i + 2 < p.count) {
      const auto start = w.blocks.back().points.back();
      int c[8] = {start.x, start.y};
      for (unsigned k = 0; k < 3; ++k) {
        const auto e = DevicePoint(dc.current, p.points[i + k].x, p.points[i + k].y);
        c[2 + k * 2] = int(unsigned(e.x) << 4);
        c[3 + k * 2] = int(unsigned(e.y) << 4);
      }
      if (w.blocks.back().flags & 1) { w.blocks.emplace_back(); }
      Win98GdiWiden::FixedBezier(c, [&](Win98GdiWiden::P f) { w.blocks.back().points.push_back(f); return true; });
      if (p.types[i + 2] & Win98GdiPath::CloseFigureType)
        w.blocks.back().flags |= 4;
      if (close_all && (i + 3 == p.count || (p.types[i + 3] & 6) == Win98GdiPath::MoveToType))
        w.blocks.back().flags |= 4;
      i += 2;
      continue;
    }
    if (type == Win98GdiPath::MoveToType || w.blocks.empty()) {
      w.blocks.emplace_back();
      w.blocks.back().flags = 2;
    } else if (bezier != ((w.blocks.back().flags & 1) != 0)) {
      w.blocks.emplace_back();
      w.blocks.back().flags = bezier ? 1 : 0;
    }
    w.blocks.back().points.push_back(q);
    if (p.types[i] & Win98GdiPath::CloseFigureType)
      w.blocks.back().flags |= 4;
    // StrokeAndFillPath closes every figure first.
    if (close_all && (i + 1 == p.count || (p.types[i + 1] & 6) == Win98GdiPath::MoveToType))
      w.blocks.back().flags |= 4;
  }
  if (!w.Run())
    return false;
  out = w.right;
  return true;
}
// Splits the stored path into its figures. A figure starts at a PT_MOVETO and
// ends before the next one; the fill and the region close every figure, the
// stroke only closes the ones that carry PT_CLOSEFIGURE.
unsigned PathFigures(const GdiPath &p, unsigned *starts, unsigned *counts,
                     unsigned capacity) {
  unsigned figures = 0;
  for (unsigned i = 0; i < p.count; ++i) {
    if ((p.types[i] & 6) == Win98GdiPath::MoveToType || !figures) {
      if (figures == capacity)
        return figures;
      starts[figures] = i;
      counts[figures] = 0;
      ++figures;
    }
    ++counts[figures - 1];
  }
  return figures;
}
// Both painting entries map the stored logical points once. fills with
// the DC's brush through the polygon scan converter, strokes with the
// DC's pen.
bool PaintPath(Context &dc, BitmapIO &io, bool fill, bool stroke, const Output *widened_outline = nullptr) {
  auto &p = *dc.path;
  const unsigned room = p.count * 2 + 2;
  auto *starts = (unsigned *)calloc(room, sizeof(unsigned));
  auto *counts = (unsigned *)calloc(room, sizeof(unsigned));
  auto *device = (Win98GdiShapes::Point *)calloc(room, sizeof(Win98GdiShapes::Point));
  auto *closed = (Win98GdiShapes::Point *)calloc(room, sizeof(Win98GdiShapes::Point));
  auto *sizes = (unsigned *)calloc(room, sizeof(unsigned));
  auto *edges = (Win98GdiShapes::Edge *)calloc(room, sizeof(Win98GdiShapes::Edge));
  bool ok = starts && counts && device && closed && sizes && edges;
  if (!ok) {
    free(starts); free(counts); free(device); free(closed); free(sizes); free(edges);
    io.Error(8);
    return false;
  }
  const unsigned figures = PathFigures(p, starts, counts, room);
  for (unsigned i = 0; i < p.count; ++i)
    device[i] = ShapePoint(dc.current, unsigned(p.points[i].x), unsigned(p.points[i].y));
  // Every figure of the path counts as closed for the fill, and the closing
  // point is appended before the scan conversion, exactly as GDI32
  // does for POLYGON.
  unsigned used = 0, contours = 0;
  auto *offsets = (unsigned *)calloc(room, sizeof(unsigned));
  if (!offsets) {
    free(starts); free(counts); free(device); free(closed); free(sizes); free(edges);
    io.Error(8);
    return false;
  }
  for (unsigned f = 0; f < figures; ++f) {
    if (counts[f] < 2)
      continue;
    offsets[contours] = used;
    for (unsigned i = 0; i < counts[f]; ++i)
      closed[used++] = device[starts[f] + i];
    unsigned n = counts[f];
    const auto &first = closed[offsets[contours]], &last = closed[used - 1];
    if (first.x != last.x || first.y != last.y) {
      closed[used++] = closed[offsets[contours]];
      ++n;
    }
    sizes[contours++] = n;
  }
  // A pen wider than a pixel strokes as GDI.EXE does: the path is widened
  // and the outline filled in WINDING mode with a brush made from the pen.
  const auto *stroke_pen = Find(dc.current.pen, PenObject);
  const int pen_width = stroke_pen ? Win98PenWidth::Device(stroke_pen->pen.width_x, dc.current.mapping.viewport_extent.x,
                                                           dc.current.mapping.window_extent.x, dc.current.mapping.shifts.x) : 0;
  const bool wide = stroke && stroke_pen && Win98PenLine::RealizedStyle(stroke_pen->pen) != 5 &&
                    (pen_width > 1 || pen_width < -1);
  ShapeSink sink{dc, io};
  if (!sink.Prepare(fill, wide, wide))
    ok = false;
  if (ok && fill && sink.fill && contours) {
    unsigned edge_count = 0;
    int bottom = -32768;
    for (unsigned i = 0; i < used; ++i)
      if (closed[i].y > bottom)
        bottom = closed[i].y;
    for (unsigned f = 0; f < contours; ++f)
      edge_count += Win98GdiShapes::BuildEdges(edges + edge_count, closed,
                                               offsets[f], sizes[f]);
    if (edge_count) {
      BitmapAccess access(Find(dc.current.bitmap, BitmapObject), true);
      ok = Win98GdiShapes::PolygonSpans(sink, edges, edge_count, closed, bottom,
                                        dc.current.poly_fill_mode);
    }
  }
  if (ok && wide && widened_outline) {
    const Output &widened = *widened_outline;
    {
      std::vector<Win98GdiShapes::Point> outline;
      std::vector<unsigned> outline_offsets, outline_sizes;
      for (const auto &f : widened.figures) {
        if (f.points.size() < 2) continue;
        outline_offsets.push_back(unsigned(outline.size()));
        for (const auto &q : f.points) outline.push_back({(q.x + 8) >> 4, (q.y + 8) >> 4});
        const auto first = outline[outline_offsets.back()], last = outline.back();
        if (first.x != last.x || first.y != last.y) outline.push_back(first);
        outline_sizes.push_back(unsigned(outline.size()) - outline_offsets.back());
      }
      std::vector<Win98GdiShapes::Edge> outline_edges(outline.size() + 2);
      const unsigned keep_brush = dc.current.brush;
      const unsigned pen_brush = CreateSolidBrush(stroke_pen->pen.color);
      if (pen_brush && !outline.empty()) {
        dc.current.brush = pen_brush;
        ShapeSink outline_sink{dc, io};
        if (outline_sink.Prepare(true, true, true) && outline_sink.fill) {
          unsigned edge_count = 0;
          int bottom = -32768;
          for (const auto &q : outline) if (q.y > bottom) bottom = q.y;
          for (size_t f = 0; f < outline_sizes.size(); ++f)
            edge_count += Win98GdiShapes::BuildEdges(outline_edges.data() + edge_count, outline.data(),
                                                     outline_offsets[f], outline_sizes[f]);
          if (edge_count) {
            BitmapAccess access(Find(dc.current.bitmap, BitmapObject), true);
            ok = Win98GdiShapes::PolygonSpans(outline_sink, outline_edges.data(), edge_count, outline.data(),
                                              bottom, 2);
          }
        }
        dc.current.brush = keep_brush;
      }
      if (pen_brush) DeleteObject(pen_brush);
    }
  }
  // strokes with the DC's pen. Only a figure that carries
  // PT_CLOSEFIGURE gets its closing segment, every figure for
  // StrokeAndFillPath, which closes them first.
  if (ok && stroke && !wide)
    for (unsigned f = 0; ok && f < figures; ++f) {
      if (counts[f] < 2)
        continue;
      auto *line = (Win98PenLine::Point *)calloc(counts[f] + 1, sizeof(Win98PenLine::Point));
      if (!line) {
        ok = false;
        break;
      }
      unsigned n = 0;
      for (unsigned i = 0; i < counts[f]; ++i)
        line[n++] = {device[starts[f] + i].x, device[starts[f] + i].y};
      if (((p.types[starts[f] + counts[f] - 1] & Win98GdiPath::CloseFigureType) || fill) &&
          (line[n - 1].x != line[0].x || line[n - 1].y != line[0].y))
        line[n++] = line[0];
      ok = DrawPenPolyline(dc, line, n, io);
      free(line);
    }
  free(starts); free(counts); free(device); free(closed); free(sizes);
  free(edges); free(offsets);
  return ok;
}
// with DX=1: the same scan conversion, but the spans go into a region
// instead of onto the surface. PATHTOREGION and SELECTCLIPPATH share it:
// every figure closed with its first point, all of them walked together by
// the edge code of the fill (EdgeRegion), in the DC's fill mode.
unsigned PathRegion(Context &dc, BitmapIO &io) {
  auto &p = *dc.path;
  const unsigned room = p.count * 2 + 2;
  auto *closed = (Win98GdiShapes::Point *)calloc(room, sizeof(Win98GdiShapes::Point));
  auto *starts = (unsigned *)calloc(room, sizeof(unsigned));
  auto *counts = (unsigned *)calloc(room, sizeof(unsigned));
  auto *sizes = (unsigned *)calloc(room, sizeof(unsigned));
  unsigned region = 0;
  if (closed && starts && counts && sizes) {
    const unsigned figures = PathFigures(p, starts, counts, room);
    unsigned used = 0, contours = 0;
    for (unsigned f = 0; f < figures; ++f) {
      if (counts[f] < 2)
        continue;
      const unsigned first = used;
      for (unsigned i = 0; i < counts[f]; ++i) {
        const auto &q = p.points[starts[f] + i];
        closed[used++] = ShapePoint(dc.current, unsigned(q.x), unsigned(q.y));
      }
      if (closed[first].x != closed[used - 1].x || closed[first].y != closed[used - 1].y)
        closed[used++] = closed[first];
      sizes[contours++] = used - first;
    }
    region = EdgeRegion(closed, sizes, contours, dc.current.poly_fill_mode);
  }
  free(closed);
  free(starts);
  free(counts);
  free(sizes);
  if (!region)
    io.Error(8);
  return region;
}
} // namespace

// Drawing entries check whether the DC has an open path before drawing.
// Line and polygon operations record their points, MOVETO records a move,
// and Bezier operations record curves. Other operations are not recordable;
// RECTANGLE returns FALSE while a path is open.
bool PathRecording(HDC handle) {
  auto *dc = DC(handle);
  return dc && (dc->path_flags & Win98GdiPath::Open);
}
// A closed path object, empty or not (EndPath ran after BeginPath).
bool PathClosed(HDC handle) {
  auto *dc = DC(handle);
  return dc && dc->path && !(dc->path_flags & Win98GdiPath::Open);
}
bool PathRecord(ApiName name, const unsigned *a, BitmapIO &io, unsigned &result) {
  auto *c = DC(a[0]);
  if (!c || !(c->path_flags & Win98GdiPath::Open))
    return false;
  auto &dc = *c;
  result = 0;
  auto moved = [&](int x, int y) {
    dc.current.position.x = x;
    dc.current.position.y = y;
  };
  // a MoveTo in a path only moves the current point. The figure it
  // starts appears when the first line arrives.
  auto start_figure = [&]() {
    dc.path_flags &= ~Win98GdiPath::Moved;
    return AddPathPoint(dc, dc.current.position.x, dc.current.position.y,
                        Win98GdiPath::MoveToType);
  };
  auto continues = [&]() {
    // A line that follows another line stays in the same figure; after a
    // MoveTo it starts the next one (MoveTo, LineTo, MoveTo, LineTo is two
    // figures, as GetPath answers on Windows 98).
    return dc.path && dc.path->count && !(dc.path_flags & Win98GdiPath::Moved) &&
           (dc.path->types[dc.path->count - 1] & Win98GdiPath::CloseFigureType) == 0;
  };
  auto read_points = [&](unsigned pointer, unsigned count,
                         Win98GdiPath::Point *out) {
    for (unsigned i = 0; i < count; ++i) {
      unsigned pair[2];
      if (!io.Read(pointer + i * 8, pair, sizeof pair))
        return false;
      out[i] = {int(pair[0]), int(pair[1])};
    }
    return true;
  };
  switch (name.id) {
  API_CASE("MoveToEx") {
    if (a[3] && (!io.Probe(a[3], true) || !io.Probe(a[3] + 7, true))) {
      io.Error(87);
      return true;
    }
    const int before[] = {dc.current.position.x, dc.current.position.y};
    moved(int(a[1]), int(a[2]));
    dc.path_flags |= Win98GdiPath::Moved;
    if (a[3] && !io.Write(a[3], before, sizeof before))
      return true;
    result = 1;
    return true;
  }
  API_CASE("LineTo") {
    if (!continues() && !start_figure())
      return true;
    if (!AddPathPoint(dc, int(a[1]), int(a[2]), Win98GdiPath::LineToType))
      return true;
    moved(int(a[1]), int(a[2]));
    result = 1;
    return true;
  }
  API_CASE("CloseFigure")
  API_CASE("BeginPath")
  API_CASE("EndPath")
  API_CASE("AbortPath")
  API_CASE("SetArcDirection")
  API_CASE("GetArcDirection")
  API_CASE("GetPath")
    return false; // the family itself is never a record
  default:
    break;
  }
  const bool polyline = API_IS(name, "Polyline"), polyline_to = API_IS(name, "PolylineTo");
  const bool bezier = API_IS(name, "PolyBezier"), bezier_to = API_IS(name, "PolyBezierTo");
  const bool polygon = API_IS(name, "Polygon"), poly_polygon = API_IS(name, "PolyPolygon");
  const bool poly_polyline = API_IS(name, "PolyPolyline");
  if (!polyline && !polyline_to && !bezier && !bezier_to && !polygon &&
      !poly_polygon && !poly_polyline) {
    // RECTANGLE and its neighbours answer FALSE without recording
    // (ELLIPSE, ARC, PIE, CHORD, ROUNDRECT: the worker Windows 98 tests the bit
    // ), on every kind of DC. RECTANGLE compares the WORD
    // coordinates first : an empty rectangle answers TRUE
    // before the test.
    if (API_IS(name, "Rectangle") && ((a[1] & 65535) == (a[3] & 65535) ||
                                      (a[2] & 65535) == (a[4] & 65535))) {
      result = 1;
      return true;
    }
    switch (name.id) {
    API_CASE("Rectangle") API_CASE("Ellipse") API_CASE("RoundRect") API_CASE("Arc")
    API_CASE("Chord") API_CASE("Pie") API_CASE("ArcTo") API_CASE("AngleArc")
    API_CASE("TextOutA") API_CASE("ExtTextOutA") API_CASE("TextOutW")
    API_CASE("ExtTextOutW")
      return true; // result stays zero
    default:
      return false;
    }
  }
  if (poly_polygon || poly_polyline) {
    const unsigned contours = a[3];
    if (!contours || contours > 0x3ffd) {
      io.Error(87);
      return true;
    }
    auto *sizes = (unsigned *)calloc(contours, sizeof(unsigned));
    if (!sizes) {
      io.Error(8);
      return true;
    }
    unsigned total = 0;
    bool ok = true;
    for (unsigned i = 0; ok && i < contours; ++i) {
      if (!io.Read(a[2] + i * 4, sizes + i, 4) || sizes[i] < 2 || sizes[i] > 0x3fff)
        ok = false;
      else
        total += sizes[i];
    }
    auto *points = ok ? (Win98GdiPath::Point *)calloc(total, sizeof(Win98GdiPath::Point)) : nullptr;
    if (ok && (!points || !read_points(a[1], total, points)))
      ok = false;
    unsigned base = 0;
    for (unsigned i = 0; ok && i < contours; ++i) {
      ok = AddPathPoint(dc, points[base].x, points[base].y, Win98GdiPath::MoveToType);
      for (unsigned j = 1; ok && j < sizes[i]; ++j)
        ok = AddPathPoint(dc, points[base + j].x, points[base + j].y,
                          Win98GdiPath::LineToType);
      if (ok && poly_polygon && dc.path->count)
        dc.path->types[dc.path->count - 1] |= Win98GdiPath::CloseFigureType;
      if (ok)
        moved(points[base + sizes[i] - 1].x, points[base + sizes[i] - 1].y);
      base += sizes[i];
    }
    free(sizes);
    free(points);
    result = ok;
    if (!ok)
      io.Error(8);
    return true;
  }
  unsigned count = a[2] & 65535;
  if (bezier || bezier_to) {
    // PolyBezier needs 3n+1 points, PolyBezierTo 3n.
    const unsigned rest = bezier ? (count ? count - 1 : 0) : count;
    if ((count & 0xc000) || !rest || rest % 3) {
      io.Error(87);
      return true;
    }
  } else if (count < 2 || (count & 0xc000)) {
    io.Error(87);
    return true;
  }
  auto *points = (Win98GdiPath::Point *)calloc(count, sizeof(Win98GdiPath::Point));
  if (!points || !read_points(a[1], count, points)) {
    free(points);
    io.Error(points ? 87 : 8);
    return true;
  }
  bool ok = true;
  const bool absolute = polyline || polygon || bezier;
  if (absolute) {
    ok = AddPathPoint(dc, points[0].x, points[0].y, Win98GdiPath::MoveToType);
  } else if (!continues()) {
    ok = start_figure();
  }
  const unsigned char type = (bezier || bezier_to) ? Win98GdiPath::BezierToType
                                                   : Win98GdiPath::LineToType;
  for (unsigned i = absolute ? 1 : 0; ok && i < count; ++i)
    ok = AddPathPoint(dc, points[i].x, points[i].y, type);
  if (ok && polygon && dc.path->count)
    dc.path->types[dc.path->count - 1] |= Win98GdiPath::CloseFigureType;
  if (ok) {
    moved(points[count - 1].x, points[count - 1].y);
    if (bezier || bezier_to)
      dc.path_flags |= Win98GdiPath::Curved;
  }
  free(points);
  result = ok;
  if (!ok)
    io.Error(8);
  return true;
}

bool IsPathApi(ApiName name) { return PathIds.Has(name.id); }
unsigned PathApi(ApiName name, const unsigned *a, BitmapIO &io) {
  RegionSerial serial;
  auto *c = DC(a[0]);
  if (!c) {
    io.Error(6);
    return API_IS(name, "GetPath") ? ~0u : 0;
  }
  auto &dc = *c;
  switch (name.id) {
  // and only read and write bit 2 of DC+7Ah.
  API_CASE("GetArcDirection") return Win98GdiPath::ArcDirection(dc.current.arc_flags);
  API_CASE("SetArcDirection") {
    unsigned previous = 0;
    if (!Win98GdiPath::SetArcDirection(dc.current.arc_flags, a[1], previous)) {
      io.Error(87);
      return 0;
    }
    return previous;
  }
  // BEGINPATH.
  API_CASE("BeginPath") {
    if (!BeginPathObject(dc)) {
      io.Error(8);
      return 0;
    }
    return 1;
  }
  // ENDPATH clears the open bit and answers FALSE when none was set.
  API_CASE("EndPath") {
    if (!(dc.path_flags & Win98GdiPath::Open))
      return 0;
    dc.path_flags &= ~Win98GdiPath::Open;
    return 1;
  }
  // ABORTPATH always answers TRUE, open path or not.
  API_CASE("AbortPath") {
    ReleasePath(dc);
    dc.path_flags &= ~(Win98GdiPath::Open | Win98GdiPath::Curved);
    return 1;
  }
  // CLOSEFIGURE needs an open path and marks the last point.
  API_CASE("CloseFigure") {
    if (!(dc.path_flags & Win98GdiPath::Open) || !dc.path || !dc.path->count)
      return 0;
    dc.path->types[dc.path->count - 1] |= Win98GdiPath::CloseFigureType;
    return 1;
  }
  // GETPATH. Without a buffer the point count, otherwise the points
  // and their types; a buffer smaller than the path answers -1.
  API_CASE("GetPath") {
    // An empty closed path has a count of 0 (GDI.EXE answers the object's
    // count); only a missing or open path answers -1.
    if (!dc.path || (dc.path_flags & Win98GdiPath::Open))
      return ~0u;
    const unsigned count = dc.path->count;
    if (!int(a[3]))
      return count;
    if (!a[1] || !a[2] || int(a[3]) < 0 || unsigned(a[3]) < count)
      return ~0u;
    for (unsigned i = 0; i < count; ++i) {
      const int pair[2] = {dc.path->points[i].x, dc.path->points[i].y};
      if (!io.Write(a[1] + i * 8, pair, sizeof pair) ||
          !io.Write(a[2] + i, dc.path->types + i, 1))
        return ~0u;
    }
    return count;
  }
  // FLATTENPATH turns the Bezier records into line records.
  API_CASE("FlattenPath") {
    if (!UsablePath(dc))
      return 0;
    return 1;
  }
  API_CASE("FillPath") API_CASE("StrokePath") API_CASE("StrokeAndFillPath") {
    // A wide pen's outline is widened from the path as it is, its curves
    // flattened in 28.4 by the widener, before the fill flattens them.
    Output widened;
    bool have_outline = false;
    if (!API_IS(name, "FillPath") && dc.path && dc.path->count && !(dc.path_flags & Win98GdiPath::Open))
      if (const auto *pen = Find(dc.current.pen, PenObject)) {
        uint32_t limit; memcpy(&limit, &dc.current.miter_limit, 4);
        const int logical_width = short(Win98PenLine::Word(pen->pen.width_x));
        have_outline = logical_width && WidenStoredPath(dc, pen->pen.flags, logical_width, limit, widened,
                                                        API_IS(name, "StrokeAndFillPath"));
      }
    if (!UsablePath(dc))
      return 0;
    if (!Win98DcInformation::DrawingAllowed(dc.signature)) {
      ReleasePath(dc);
      return 1;
    }
    const bool fill = !API_IS(name, "StrokePath");
    const bool stroke = !API_IS(name, "FillPath");
    const bool ok = PaintPath(dc, io, fill, stroke, have_outline ? &widened : nullptr);
    // All three operations drop the path afterwards.
    ReleasePath(dc);
    return ok;
  }
  // PATHTOREGION hands the region out and drops the path.
  API_CASE("PathToRegion") {
    // A closed path without a point (Rectangle in a path records nothing)
    // has no region: Windows 98 answers NULL with error 87 (measured).
    if (dc.path && !dc.path->count && !(dc.path_flags & Win98GdiPath::Open)) {
      io.Error(87);
      return 0;
    }
    if (!UsablePath(dc))
      return 0;
    if (!region_store.Initialize()) {
      io.Error(8);
      return 0;
    }
    const unsigned region = PathRegion(dc, io);
    ReleasePath(dc);
    return region ? PublishRegion(region) : 0;
  }
  // Windows 98 validates the mode against 1..5 before Windows 98 builds the region
  // and combines it into the application clip.
  API_CASE("SelectClipPath") {
    if (a[1] < 1 || a[1] > 5) {
      io.Error(87);
      return 0;
    }
    if (!UsablePath(dc))
      return 0;
    if (!region_store.Initialize()) {
      io.Error(8);
      return 0;
    }
    unsigned region = PathRegion(dc, io);
    ReleasePath(dc);
    if (!region)
      return 0;
    if (a[1] != 5) {
      unsigned previous = CopyClip(dc.current, true);
      if (!previous) {
        region_store.Destroy(region);
        return 0;
      }
      unsigned combined = Win98RegionApi::Combine(region_store, region_store.state,
                                                  region, previous, region, a[1]);
      region_store.Destroy(previous);
      if (!combined) {
        region_store.Destroy(region);
        return 0;
      }
    }
    return ReplaceClip(dc.current, region, true) ? EffectiveClipType(dc.current) : 0;
  }
  // GDI.EXE's widener (src/win98_gdi_widen.h) on the path in 28.4 device
  // units; the outline's points come back to logical units as GetPath
  // rounds them.
  API_CASE("WidenPath") {
    // An empty closed path widens to itself (measured).
    if (dc.path && !dc.path->count && !(dc.path_flags & Win98GdiPath::Open))
      return 1;
    if (!dc.path || !dc.path->count || (dc.path_flags & Win98GdiPath::Open))
      return 0;
    auto *pen = Find(dc.current.pen, PenObject);
    if (!pen)
      return 0;
    // A pen without a width (a cosmetic one) widens nothing: FALSE with
    // error 87 for every style (measured).
    const int width = short(Win98PenLine::Word(pen->pen.width_x));
    if (!width) { io.Error(87); return 0; }
    uint32_t limit; memcpy(&limit, &dc.current.miter_limit, 4);
    Output widened;
    if (!WidenStoredPath(dc, pen->pen.flags, width, limit, widened))
      return 0;
    ReleasePath(dc);
    Context &target = dc;
    dc.path = nullptr;
    bool ok = ReservePath(target, 1);
    for (const auto &f : widened.figures) {
      for (size_t i = 0; ok && i < f.points.size(); ++i) {
        const auto q = LogicalPoint(dc.current, (f.points[i].x + 8) >> 4, (f.points[i].y + 8) >> 4);
        unsigned char type = i ? Win98GdiPath::LineToType : Win98GdiPath::MoveToType;
        if (i + 1 == f.points.size() && f.closed) type |= Win98GdiPath::CloseFigureType;
        ok = AddPathPoint(target, q.x, q.y, type);
      }
    }
    if (!ok) { ReleasePath(dc); io.Error(8); return 0; }
    dc.path_flags &= ~(Win98GdiPath::Open|Win98GdiPath::Curved);
    return 1;
  }
  // The three curve and polyline entries of the collection, drawn rather than
  // recorded. and Windows 98 validate the point count, then segment 32
  // flattens; POLYPOLYLINE has no own GDI.EXE export and draws one POLYLINE
  // per contour.
  API_CASE("PolyBezier") API_CASE("PolyBezierTo") {
    const unsigned count = a[2] & 65535;
    const bool to = API_IS(name, "PolyBezierTo");
    const unsigned rest = to ? count : (count ? count - 1 : 0);
    if ((count & 0xc000) || !rest || rest % 3) {
      io.Error(87);
      return 0;
    }
    auto *points = (Win98GdiPath::Point *)calloc(count + 1, sizeof(Win98GdiPath::Point));
    if (!points) {
      io.Error(8);
      return 0;
    }
    unsigned first = 0;
    if (to)
      points[first++] = {dc.current.position.x, dc.current.position.y};
    bool ok = true;
    for (unsigned i = 0; ok && i < count; ++i) {
      unsigned pair[2];
      if (!io.Read(a[1] + i * 8, pair, sizeof pair))
        ok = false;
      else
        points[first + i] = {int(pair[0]), int(pair[1])};
    }
    const unsigned total = first + count;
    // Each cubic starts at the previous end point. The flattened curves are
    // drawn as one polyline, so a styled pen's pattern and a wide pen's joins
    // run on along the curve as in Windows 98.
    std::vector<Win98PenLine::Point> line;
    if (ok && total)
      line.push_back(PenDevicePoint(dc.current, unsigned(points[0].x), unsigned(points[0].y)));
    for (unsigned base = 0; ok && base + 3 < total; base += 3)
      ok = Win98GdiPath::Curve(points + base, [&](Win98GdiPath::Point q) {
        line.push_back(PenDevicePoint(dc.current, unsigned(q.x), unsigned(q.y)));
        return true;
      });
    if (ok && line.size() >= 2)
      ok = DrawPenPolyline(dc, line.data(), unsigned(line.size()), io);
    if (ok && total) {
      dc.current.position.x = points[total - 1].x;
      dc.current.position.y = points[total - 1].y;
    }
    free(points);
    return ok;
  }
  API_CASE("PolylineTo") {
    const unsigned count = a[2] & 65535;
    if (!count || (count & 0xc000)) {
      io.Error(87);
      return 0;
    }
    auto *points = (Win98PenLine::Point *)calloc(count + 1, sizeof(Win98PenLine::Point));
    if (!points) {
      io.Error(8);
      return 0;
    }
    bool ok = true;
    int last_x = dc.current.position.x, last_y = dc.current.position.y;
    points[0] = PenDevicePoint(dc.current, unsigned(last_x), unsigned(last_y));
    for (unsigned i = 0; ok && i < count; ++i) {
      unsigned pair[2];
      if (!io.Read(a[1] + i * 8, pair, sizeof pair)) {
        io.Error(87);
        ok = false;
        break;
      }
      last_x = int(pair[0]);
      last_y = int(pair[1]);
      points[i + 1] = PenDevicePoint(dc.current, pair[0], pair[1]);
    }
    if (ok)
      ok = DrawPenPolyline(dc, points, count + 1, io);
    if (ok) {
      dc.current.position.x = last_x;
      dc.current.position.y = last_y;
    }
    free(points);
    return ok;
  }
  API_CASE("PolyPolyline") {
    const unsigned contours = a[3];
    if (!contours || contours > 0x3ffd) {
      io.Error(87);
      return 0;
    }
    auto *sizes = (unsigned *)calloc(contours, sizeof(unsigned));
    if (!sizes) {
      io.Error(8);
      return 0;
    }
    bool ok = true;
    unsigned total = 0;
    for (unsigned i = 0; ok && i < contours; ++i) {
      if (!io.Read(a[2] + i * 4, sizes + i, 4) || sizes[i] < 2 || sizes[i] > 0x3fff) {
        io.Error(87);
        ok = false;
      } else
        total += sizes[i];
    }
    auto *points = ok ? (Win98PenLine::Point *)calloc(total, sizeof(Win98PenLine::Point)) : nullptr;
    if (ok && !points) {
      io.Error(8);
      ok = false;
    }
    for (unsigned i = 0; ok && i < total; ++i) {
      unsigned pair[2];
      if (!io.Read(a[1] + i * 8, pair, sizeof pair)) {
        io.Error(87);
        ok = false;
      } else
        points[i] = PenDevicePoint(dc.current, pair[0], pair[1]);
    }
    for (unsigned i = 0, base = 0; ok && i < contours; base += sizes[i], ++i)
      ok = DrawPenPolyline(dc, points + base, sizes[i], io);
    free(sizes);
    free(points);
    return ok;
  }
  // EXTFLOODFILL rejects a fill type above one with error E001h and
  // reaches the scan line filler. FLOODFILL is the same
  // call with FLOODFILLBORDER.
  API_CASE("FloodFill") API_CASE("ExtFloodFill") {
    const bool extended = API_IS(name, "ExtFloodFill");
    const unsigned type = extended ? a[4] : 0;
    if (type > 1) {
      io.Error(87);
      return 0;
    }
    if (!Win98DcInformation::DrawingAllowed(dc.signature))
      return 0;
    auto *bitmap = Find(dc.current.bitmap, BitmapObject);
    auto *brush = Find(dc.current.brush, BrushObject);
    if (!bitmap || !brush) {
      io.Error(87);
      return 0;
    }
    unsigned reference = 0;
    if (!RealizeDeviceColor(*bitmap, a[3], reference, &dc.current)) {
      io.Error(50);
      return 0;
    }
    DibEng::Brush realized{};
    unsigned pattern[64]{};
    if (brush->hollow_brush)
      return 0;
    if (!RealizeBrush(*brush, dc.current, pattern, realized)) {
      io.Error(50);
      return 0;
    }
    const auto seed = PenDevicePoint(dc.current, a[1], a[2]);
    BitmapAccess access(bitmap, true);
    // A 32 bpp DIB carries eight bits the driver never realizes; comparing
    // them would make the fill depend on an undefined byte, so the test uses
    // the bits the depth really has.
    const unsigned depth = unsigned(bitmap->bitmap.depth);
    const unsigned mask = depth >= 24 ? 0xffffffu : (1u << depth) - 1;
    reference &= mask;
    const size_t width = size_t(bitmap->bitmap.width);
    const size_t height = size_t(bitmap->bitmap.height);
    if (!width || !height || width > SIZE_MAX / height) {
      io.Error(8);
      return 0;
    }
    unsigned char *visited = (unsigned char *)calloc(width * height, 1);
    if (!visited) {
      io.Error(8);
      return 0;
    }
    struct Surface {
      Context &dc;
      DibEng::Bitmap &bitmap;
      const DibEng::Brush &brush;
      unsigned mask;
      unsigned char *visited;
      bool Inside(int x, int y) const {
        if (x < 0 || y < 0 || x >= bitmap.width || y >= bitmap.height)
          return false;
        for (unsigned i = 0; i < dc.current.clips; ++i) {
          const auto &c = ClipAt(dc.current, i);
          if (x >= c.left && x < c.right && y >= c.top && y < c.bottom)
            return true;
        }
        return false;
      }
      unsigned Read(int x, int y) const { return DibEng::ReadPixel(bitmap, x, y) & mask; }
      bool Seen(int x, int y) const { return visited[size_t(y) * size_t(bitmap.width) + size_t(x)]; }
      void Mark(int x, int y) { visited[size_t(y) * size_t(bitmap.width) + size_t(x)] = 1; }
      void Write(int x, int y) {
        const unsigned source =
            brush.pattern ? brush.pattern[(unsigned(y) & 7) * 8 + (unsigned(x) & 7)]
                          : brush.color;
        DibEng::WritePixel(bitmap, x, y,
                           Win98GdiPixel::Rop(dc.current.text_mode.rop2, source,
                                              DibEng::ReadPixel(bitmap, x, y)));
      }
    } surface{dc, bitmap->bitmap, realized, mask, visited};
    bool exhausted = false;
    const bool filled = Win98GdiFlood::Fill(surface, seed.x, seed.y, reference, type == 1,
                                            &exhausted);
    free(visited);
    if (exhausted)
      io.Error(8);
    return filled;
  }
  default:
    break;
  }
  return 0;
}
