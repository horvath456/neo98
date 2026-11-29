// SPDX-License-Identifier: GPL-2.0-or-later
// Included inside USER's native window provider. The drawn cursor: its shape,
// its counter, its clip rectangle and the WM_SETCURSOR the pointer sends on
// every move. The pixels come from the original USER.EXE cursor resources; the
// adapter rasters them through the shared image provider.
namespace {
void *cursor_context = nullptr;
CursorDraw cursor_draw = nullptr;
CursorToken cursor_token = nullptr;
QueueCursor queue_cursor = nullptr;
// USER keeps the ShowCursor level in the message queue, not in one global
// word: counts at [queue+3Ah] (and the thread's own tally at
// [thread+54h]), and the pointer follows the level of the
// cursor queue [0E38h] only. makes the queue of
// the capture window, or else of the window under the pointer, the cursor
// queue, and DestroyQueue forgets a dying cursor queue. A program
// that hides the pointer and ends therefore leaves nothing behind.
// The port has one queue per thread, so a level belongs to (process, thread).
struct PointerLevel { unsigned process = 0, thread = 0; int value = 0; bool used = false; };
PointerLevel pointer_levels[128];
unsigned cursor_shape = 0;      // the handle SetCursor last stored
bool cursor_composited = false; // off by default, so screenshots do not move
Win98Cursor::Rect cursor_clip = {0, 0, 800, 600};
bool cursor_clipped = false;
unsigned cursor_setcursor_window = 0, cursor_setcursor_hit = 0;
// The overlay: where the shape currently sits in the published frame, and the
// process whose icon table holds the shape.
void *cursor_owner_context = nullptr;
bool pointer_drawn = false;
int pointer_drawn_x = 0, pointer_drawn_y = 0;
unsigned pointer_drawn_shape = 0, pointer_drawn_token = 0;
// Mouse trails (SPI_SETMOUSETRAILS). The display driver of Windows 98 draws
// them: with a count of n above one it leaves the pointer's picture behind
// at every move, up to n - 1 of them, and at each tick of the PC timer (55
// ms) that finds the pointer where it was at the tick before it takes the
// oldest away, so the trail runs after a moving pointer and goes once it
// rests. Measured in Windows 98 SE under QEMU. The port draws them over the
// published frame like the pointer itself.
struct TrailImage { int x = 0, y = 0; unsigned shape = 0; void *context = nullptr; };
constexpr unsigned TrailCapacity = 16;
unsigned trail_length = 0;                  // n of SPI_SETMOUSETRAILS
TrailImage trail[TrailCapacity];             // the pictures behind the pointer, oldest first
unsigned trail_count = 0;
TrailImage trail_drawn[TrailCapacity];       // what of them is in the published frame now
unsigned trail_drawn_count = 0;
bool trail_moved = false;                    // the pointer moved since the last tick
unsigned trail_tick = 0;                     // the guest time of the last tick
} // namespace

void SetCursorProvider(void *context, CursorDraw draw) { cursor_context = context; cursor_draw = draw; }
void SetCursorTokenProvider(CursorToken provider) { cursor_token = provider; }
void SetQueueCursorProvider(QueueCursor provider) { queue_cursor = provider; }
void ShowPointer(bool on) { if (cursor_composited != on) { cursor_composited = on; MovePointer(); } }
bool PointerComposited() { return cursor_composited; }
unsigned SetPointerShape(unsigned cursor)
{
    const unsigned old = cursor_shape;
    cursor_owner_context = CurrentContext(cursor_context);
    if (old != cursor) { cursor_shape = cursor; MovePointer(); }
    return old;
}
unsigned PointerShape() { return cursor_shape; }
namespace {
PointerLevel *FindPointerLevel(unsigned process, unsigned thread, bool create)
{
    PointerLevel *free_entry = nullptr;
    for (auto &l : pointer_levels)
    {
        if (l.used && l.process == process && l.thread == thread) return &l;
        if (!free_entry && (!l.used || !l.value)) free_entry = &l;
    }
    if (!create || !free_entry) return nullptr;
    *free_entry = {process, thread, 0, true};
    return free_entry;
}
// The level of the cursor queue: Windows 98 takes the capture window first, else
// WindowFromPoint at the pointer; a window without a queue level is at zero.
int CursorQueueLevel()
{
    const HWND h = PointerCapture();
    const auto *w = h ? Find(h) : nullptr;
    const auto *l = w ? FindPointerLevel(w->process, w->thread, false) : nullptr;
    return l ? l->value : 0;
}
} // namespace
int ShowPointerCount(bool show)
{
    auto *l = FindPointerLevel(active_process, active_thread, true);
    Win98Cursor::Counter counter;
    if (l) counter.value = l->value;
    const int result = Win98Cursor::Show(counter, show);
    if (l) l->value = result;
    MovePointer();
    return result;
}
// the queue dies with its thread, and with it the level. A thread of
// zero drops every level of the process.
void DropPointerLevel(unsigned process, unsigned thread)
{
    for (auto &l : pointer_levels)
        if (l.used && l.process == process && (!thread || l.thread == thread)) l = {};
    MovePointer();
}
int PointerCount() { return CursorQueueLevel(); }
bool PointerVisible()
{
    Win98Cursor::Counter counter;
    counter.value = CursorQueueLevel();
    return Win98Cursor::Visible(counter) && cursor_shape != 0;
}
bool ClipPointer(const Gdi::RECT *r, int *moved_x, int *moved_y)
{
    Win98Cursor::Rect want;
    if (r) want = {r->left, r->top, r->right, r->bottom};
    int width = 800, height = 600, depth = 32;
    ScreenMode(width, height, depth);
    const bool okay = Win98Cursor::Clip(cursor_clip, cursor_clipped, r ? &want : nullptr,
                                        {0, 0, width, height});
    if (cursor_clipped)
    {
        int x = mouse_x, y = mouse_y;
        Win98Cursor::Confine(cursor_clip, x, y);
        if (x != mouse_x || y != mouse_y)
        {
            // The caller queues the move as input when it can; routing it
            // here would ask the window under the new point (WM_NCHITTEST)
            // inside ClipCursor and wait for another thread.
            if (moved_x && moved_y) { *moved_x = x; *moved_y = y; }
            else MouseButtons(x, y, PhysicalMouseButtons());
        }
    }
    return okay;
}
// Clamp both host mouse movement and guest SetCursorPos to the ClipCursor
// rectangle.
void ConfinePointer(int &x, int &y)
{
    if (cursor_clipped) Win98Cursor::Confine(cursor_clip, x, y);
}
bool PointerClip(Gdi::RECT *r)
{
    if (!r) return false;
    *r = {cursor_clip.left, cursor_clip.top, cursor_clip.right, cursor_clip.bottom};
    return true;
}
bool PointerClipActive() { return cursor_clipped; }
// The pointer is not part of the composition. Under Win98 the display driver
// owns it: it keeps the pixels the shape covers, restores them before the
// pointer leaves a place and draws the shape at the new one, all in the mouse
// interrupt and without repainting a single window. NEO98 does the same over
// the published frame, so a move costs two small blits and depends on no guest
// thread. The composition in Render stays pointer-free and is the source the
// overlay restores from.
namespace {
// The box a 32 by 32 shape can occupy around the hot spot, clipped to screen.
void ClippedPointerBox(int x, int y, int width, int height, int &left, int &top, int &right, int &bottom)
{
    const auto clip = [](long long value, int limit) { return value < 0 ? 0 : value > limit ? limit : int(value); };
    left = clip(static_cast<long long>(x) - 31, width);
    top = clip(static_cast<long long>(y) - 31, height);
    right = clip(static_cast<long long>(x) + 33, width);
    bottom = clip(static_cast<long long>(y) + 33, height);
}
void PointerBox(int x, int y, int &left, int &top, int &right, int &bottom)
{
    ClippedPointerBox(x, y, published_width, published_height, left, top, right, bottom);
}
void ResetPointerOverlay() { pointer_drawn = false; }
unsigned PointerShapeToken()
{
    if (!cursor_token || !cursor_shape) return 0;
    return cursor_token(cursor_owner_context ? cursor_owner_context : CurrentContext(cursor_context), cursor_shape);
}
// Draw the pointer in every mode, including exclusive DirectDraw, unless the
// application hides it through ShowCursor or SetCursor. Compose it over a
// patch of the mode surface and scale it with the underlying image. Republish
// the same surface rectangle to remove the overlay.
void ModePointerBox(int x, int y, int &left, int &top, int &right, int &bottom)
{
    int width = 800, height = 600, depth = 32;
    ScreenMode(width, height, depth);
    ClippedPointerBox(x, y, width, height, left, top, right, bottom);
}
void MoveModePointer()
{
    const bool want = cursor_composited && cursor_draw && PointerVisible();
    if (!pointer_drawn && !want) return;
    const unsigned token = want ? PointerShapeToken() : 0;
    if (pointer_drawn && want && pointer_drawn_x == mouse_x && pointer_drawn_y == mouse_y &&
        pointer_drawn_shape == cursor_shape && pointer_drawn_token == token)
        return;
    int left, top, right, bottom;
    if (pointer_drawn)
    {
        ModePointerBox(pointer_drawn_x, pointer_drawn_y, left, top, right, bottom);
        PublishModeRect(left, top, right, bottom, nullptr, 0);
        pointer_drawn = false;
    }
    if (want)
    {
        static unsigned char patch[64 * 64 * 4];
        ModePointerBox(mouse_x, mouse_y, left, top, right, bottom);
        if (left < right && top < bottom)
        {
            ReadModeRect(left, top, right, bottom, patch, 64 * 4);
            const auto dc = Gdi::CreateSurfaceDC({patch, 64, 64, 64 * 4, 32});
            if (dc)
            {
                if (cursor_draw(cursor_owner_context ? cursor_owner_context : CurrentContext(cursor_context),
                                dc, mouse_x - left, mouse_y - top, cursor_shape))
                {
                    PublishModeRect(left, top, right, bottom, patch, 64 * 4);
                    pointer_drawn = true;
                    pointer_drawn_x = mouse_x;
                    pointer_drawn_y = mouse_y;
                    pointer_drawn_shape = cursor_shape;
                    pointer_drawn_token = token;
                }
                Gdi::DeleteDC(dc);
            }
        }
    }
    ++frame_serial;
}
} // namespace
void SetPointerTrails(unsigned length)
{
    trail_length = length < TrailCapacity ? length : TrailCapacity;
    if (trail_length < 2) trail_count = 0;
    while (trail_count && trail_count > trail_length - 1)
    {
        for (unsigned i = 1; i < trail_count; ++i) trail[i - 1] = trail[i];
        --trail_count;
    }
    MovePointer();
}
unsigned PointerTrails() { return trail_length; }
// A process that ends takes the pictures of its cursors out of the trail.
void ForgetPointerTrail(void *leaving)
{
    unsigned kept = 0;
    for (unsigned i = 0; i < trail_count; ++i)
        if (trail[i].context != leaving) trail[kept++] = trail[i];
    trail_count = kept;
}
// The tick of the trail, called with the guest's time once a turn: every 55
// ms a trail behind a pointer that has not moved since the tick before loses
// its oldest picture.
void PointerTrailTick(unsigned now)
{
    if (!trail_count) { trail_tick = now; trail_moved = false; return; }
    if (now - trail_tick < 55) return;
    trail_tick = now;
    if (trail_moved) { trail_moved = false; return; }
    for (unsigned i = 1; i < trail_count; ++i) trail[i - 1] = trail[i];
    --trail_count;
    MovePointer();
}
void MovePointer()
{
    if (!published_frame || !framebuffer || rendering) return;
    // A pending scanout already owns the next frame. Its materialization
    // draws the current cursor after converting the current screen bytes;
    // drawing a patch now would force another full conversion per flip.
    if (published_deferred) return;
    // Every mode that is not 32 bits in the size of the host frame goes
    // converted into it, a program's as well as a desktop's; the
    // pointer goes with it.
    {
        int width = 800, height = 600, depth = 32;
        ScreenMode(width, height, depth);
        if (!PublishedDirect(width, height, depth)) { MoveModePointer(); return; }
    }
    const bool want = cursor_composited && cursor_draw && published_dc && PointerVisible();
    if (!pointer_drawn && !want && !trail_drawn_count) return;
    const unsigned token = want ? PointerShapeToken() : 0;
    // A move leaves the picture where the pointer was as the newest of the
    // trail.
    if (pointer_drawn && want && trail_length > 1 && (pointer_drawn_x != mouse_x || pointer_drawn_y != mouse_y))
    {
        if (trail_count == trail_length - 1)
        {
            for (unsigned i = 1; i < trail_count; ++i) trail[i - 1] = trail[i];
            --trail_count;
        }
        trail[trail_count++] = {pointer_drawn_x, pointer_drawn_y, pointer_drawn_shape,
                                cursor_owner_context ? cursor_owner_context : CurrentContext(cursor_context)};
        trail_moved = true;
    }
    if (!want) trail_count = 0;
    bool trail_same = trail_count == trail_drawn_count;
    for (unsigned i = 0; trail_same && i < trail_count; ++i)
        trail_same = trail[i].x == trail_drawn[i].x && trail[i].y == trail_drawn[i].y && trail[i].shape == trail_drawn[i].shape;
    if (pointer_drawn && want && trail_same && pointer_drawn_x == mouse_x && pointer_drawn_y == mouse_y &&
        pointer_drawn_shape == cursor_shape && pointer_drawn_token == token)
        return;
    const auto restore = [&](int x, int y) {
        int left, top, right, bottom;
        PointerBox(x, y, left, top, right, bottom);
        for (int row = top; row < bottom; ++row)
            memcpy(published_frame + (row * published_width + left) * 4, framebuffer + (row * published_width + left) * 4,
                   unsigned(right - left) * 4);
    };
    for (unsigned i = 0; i < trail_drawn_count; ++i) restore(trail_drawn[i].x, trail_drawn[i].y);
    trail_drawn_count = 0;
    if (pointer_drawn)
    {
        restore(pointer_drawn_x, pointer_drawn_y);
        pointer_drawn = false;
    }
    for (unsigned i = 0; want && i < trail_count; ++i)
    {
        const auto &image = trail[i];
        if (!image.context || !cursor_draw(image.context, published_dc, image.x, image.y, image.shape)) continue;
        trail_drawn[trail_drawn_count++] = image;
    }
    if (want && cursor_draw(cursor_owner_context ? cursor_owner_context : CurrentContext(cursor_context),
                            published_dc, mouse_x, mouse_y, cursor_shape))
    {
        pointer_drawn = true;
        pointer_drawn_x = mouse_x;
        pointer_drawn_y = mouse_y;
        pointer_drawn_shape = cursor_shape;
        pointer_drawn_token = token;
    }
    ++frame_serial;
}
// USER sends WM_SETCURSOR to the window under the pointer on every move, with
// the hit code in the low half of lParam and the mouse message in the high
// half. DefWindowProc gives the parent first refusal and then picks.
//
// The original repeats both WM_NCHITTEST and WM_SETCURSOR for every pixel the
// pointer travels. Two synchronous guest callbacks per motion packet would cost
// more than they buy here, so the native frame answer decides when anything can
// have changed, and only then does the window procedure get asked.
//
// The cursor belongs to a message queue, and the pointer shows the one of
// the cursor queue: the queue of the window it comes to. A window whose
// thread set a cursor earlier finds it back before WM_SETCURSOR, so a program
// that sets a cursor only when GetCursor answers another one (Internet
// Explorer over a link) shows it again after the pointer was over a window
// of another thread. Before, the pointer kept the cursor the other thread
// had set, and the hand over a link of a folder's web view came only once.
void PointerMoved(HWND h, int x, int y)
{
    if (!frame_send || !IsWindow(h)) return;
    const unsigned native = FrameHitTest(h, x, y);
    if (cursor_setcursor_window == h && cursor_setcursor_hit == native) return;
    const HWND before = cursor_setcursor_window;
    cursor_setcursor_window = h;
    cursor_setcursor_hit = native;
    if (queue_cursor && before != h)
        if (const auto *w = Find(h))
            if (const auto *p = Process(w->process); p && p->context)
                if (const unsigned shape = queue_cursor(p->context, w->thread); shape != ~0u)
                {
                    cursor_owner_context = p->context;
                    if (shape != cursor_shape) { cursor_shape = shape; MovePointer(); }
                }
    const unsigned hit = HitTest(h, x, y);
    if (!IsWindow(h)) return;
    TrackSend(h, 0x20, h, (hit & 0xffff) | (0x200u << 16));
}
void ResetPointerCache() { cursor_setcursor_window = 0; cursor_setcursor_hit = 0; }
// Win98 has one cursor object for all processes; the OEM cursors are shared
// and outlive every program. The port keeps a copy of them per process and
// draws the shape out of the table of the process that set it last. When that
// process ends, its table goes with it: the pointer then drew through a freed
// Application and vanished. The process that ends hands the shape to
// a living one, preferably the one under the pointer, which USER would ask
// with WM_SETCURSOR at the next move anyway.
void *PointerOwner() { return cursor_owner_context; }
void *PointerHeir(void *leaving)
{
    const HWND h = PointerCapture();
    if (auto *p = Process(WindowProcess(h))) if (p->context && p->context != leaving) return p->context;
    for (auto *p=processes;p;p=p->next) if (p->context && p->context != leaving) return p->context;
    return nullptr;
}
void HandPointer(void *context, unsigned cursor)
{
    cursor_owner_context = context;
    cursor_shape = context ? cursor : 0;
    ResetPointerCache();
    MovePointer();
}
void ForgetPointerOwner(void *context)
{
    if (!context || cursor_owner_context != context) return;
    cursor_owner_context = nullptr;
    cursor_shape = 0;
    ResetPointerCache();
    MovePointer();
}
