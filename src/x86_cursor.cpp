// SPDX-License-Identifier: GPL-2.0-or-later
// The guest side of the drawn cursor: the OEM table USER loads at startup, the
// raster of one cursor into the compositor surface, DefWindowProc's
// WM_SETCURSOR choice, and the IDC_APPSTARTING feedback after a launch.
#include "x86_app.h"
#include "win98_cursor.h"
namespace X86 {
const unsigned char *Application::HostDesktopIconMask(unsigned now, int width, int height)
{
    const unsigned shell = User::RegisteredShellWindow();
    auto *owner = shell ? static_cast<Application *>(User::ProcessContextOf(User::WindowProcess(shell))) : nullptr;
    if (!owner) return nullptr;
    if (!owner->host_desktop_pending && (!owner->host_desktop_mask || now - owner->host_desktop_time >= 250)) {
        owner->host_desktop_time = now;
        owner->host_desktop_pending = 1;
        const unsigned view = User::FindWindowEx(shell, 0, "SHELLDLL_DefView", nullptr);
        const unsigned list = view ? User::FindWindowEx(view, 0, "SysListView32", nullptr) : 0;
        User::PostMessage(list ? list : shell, 0, 0, 0);
    }
    return owner->host_desktop_width == width && owner->host_desktop_height == height ? owner->host_desktop_mask : nullptr;
}
void Application::ServeHostDesktopIcons()
{
    if (host_desktop_pending != 1) return;
    const unsigned shell = User::RegisteredShellWindow();
    if (!shell || User::WindowProcess(shell) != process_id) { host_desktop_pending = false; return; }
    const unsigned view = User::FindWindowEx(shell, 0, "SHELLDLL_DefView", nullptr);
    const unsigned list = view ? User::FindWindowEx(view, 0, "SysListView32", nullptr) : 0;
    // Explorer has several UI threads which can wait for one another during
    // startup. Sampling must run on the ListView's own thread, never introduce
    // synchronous sends from its other message loops.
    if (list && User::WindowThread(list) != threads[current_thread].id) return;
    host_desktop_pending = false;
    int width = 0, height = 0, depth = 0;
    User::ScreenMode(width, height, depth);
    if (width <= 0 || height <= 0 || width > 8192 || height > 8192) return;
    host_desktop_pending = 2;
    const unsigned bytes = unsigned(width) * unsigned(height);
    const unsigned error = last_error;
    auto *mask = new unsigned char[bytes]{};
    const unsigned module = FindModule("COMCTL32.DLL");
    const unsigned get_icon = ModuleProcedure(module, "ImageList_GetIcon", 0);
    const unsigned scratch = list && get_icon ? Allocate(64) : 0;
    if (scratch) {
        const unsigned images = Send(list, 0x1002, 0, 0); // LVM_GETIMAGELIST, LVSIL_NORMAL
        const unsigned count = Send(list, 0x1004, 0, 0); // LVM_GETITEMCOUNT
        Gdi::RECT client{}; User::ClientScreenRect(list, &client);
        auto fill = [&](const Gdi::RECT &r) {
            for (int y = r.top; y < r.bottom && y < height; ++y)
                for (int x = r.left; x < r.right && x < width; ++x)
                    if (x >= 0 && y >= 0) mask[unsigned(y) * width + x] = 255;
        };
        auto rectangle = [&](unsigned index, unsigned part, Gdi::RECT &r) {
            Write32(scratch + 48, part);
            if (!Send(list, 0x100e, index, scratch + 48) || !Read(scratch + 48, &r, sizeof r)) return false;
            r.left += client.left; r.right += client.left;
            r.top += client.top; r.bottom += client.top;
            return true;
        };
        // Query the real control, including callback image indices and overlay
        // masks. No COMCTL32 private layout or desktop colour is inferred here.
        for (unsigned i = 0; images && i < count && i < 4096 && state != Failed; ++i) {
            unsigned item[10] = {0x0a, i, 0, 0, 0x0f00}; // LVIF_IMAGE | LVIF_STATE
            Store(scratch, item, sizeof item);
            if (!Send(list, 0x1005, 0, scratch) || !Read(scratch, item, sizeof item)) continue;
            Gdi::RECT r{};
            if (rectangle(i, 1, r)) { // LVIR_ICON
                const unsigned args[] = {images, item[7], 1u | (item[3] & 0x0f00)};
                const unsigned handle = Call(get_icon, args, 3);
                auto *icon = FindIcon(handle);
                if (icon && icon->data && icon->data->mask && icon->data->color) {
                    const auto &image = *icon->data;
                    // LVIR_ICON contains the padded icon cell, not just the
                    // image. COMCTL32 centers the image in both dimensions.
                    const int left = r.left + (r.right - r.left - int(image.width)) / 2;
                    const int top = r.top + (r.bottom - r.top - int(image.height)) / 2;
                    for (unsigned y = 0; y < image.height; ++y)
                        for (unsigned x = 0; x < image.width; ++x) {
                            const unsigned at = y * image.width + x;
                            const int dx = left + int(x), dy = top + int(y);
                            if (dx >= 0 && dy >= 0 && dx < width && dy < height &&
                                (!(image.mask[at] & 0xffffffu) || (image.color[at] & 0xffffffu)))
                                mask[unsigned(dy) * width + dx] = 255;
                        }
                }
                if (handle) ImageApi("DestroyIcon", &handle);
            }
            if (rectangle(i, 2, r)) fill(r); // original opaque label background
        }
        Free(scratch);
    }
    delete[] host_desktop_mask;
    host_desktop_mask = mask;
    host_desktop_bytes = bytes;
    host_desktop_width = width; host_desktop_height = height;
    last_error = error;
    host_desktop_pending = 0;
}
unsigned Application::CurrentCursor()
{
    auto &current=threads[current_thread].cursor_handle;
    if(current==~0u)
    {
        // USER's queue field starts at IDC_WAIT, independently of the cursor
        // another thread selected. An explicit NULL remains NULL thereafter.
        const unsigned error=last_error,args[]={0,Win98Cursor::Wait};
        const unsigned handle=ImageApi("LoadCursorA",args);
        if(handle)current=handle;
        last_error=error;
        if(!handle)return 0;
    }
    return current;
}
// The cursor the thread with this id last set, for the pointer over its
// windows (User::PointerOver); ~0u when it has set none yet or is gone.
unsigned Application::QueueCursor(unsigned thread_id)
{
    for (unsigned i = 0; thread_id && i < ThreadCapacity; ++i)
        if (threads[i].id == thread_id && !threads[i].done) return threads[i].cursor_handle;
    return ~0u;
}
// The handle of one OEM cursor. Zero before InitializeImageResources ran.
unsigned Application::SystemCursor(unsigned identifier)
{
    const unsigned index = Win98Cursor::Index(identifier);
    return index < 16 ? system_cursors[index] : 0;
}
// The pointer scheme. SPI_SETCURSORS loads, for each of the sixteen OEM
// cursors, the file HKCU\Control Panel\Cursors names under the cursor's
// name, or USER's own cursor again when there is none, and puts what it
// loaded into the OEM cursor itself: LoadCursor(NULL, IDC_*) keeps handing
// out the same handle to every program, 32-bit and 16-bit, and that handle
// now draws, answers GetIconInfo and animates as the cursor of the scheme,
// also where it is on the screen already. SetSystemCursor copies a cursor
// into an OEM cursor the same way and leaves the handle passed in to the
// caller. Measured in Windows 98 SE (tools/test_pointer_scheme_host.py,
// docs/CONTROL-PANEL.md). The port keeps an OEM cursor per process
// (system_cursors); the session keeps here what each of the sixteen shows,
// as pictures of their own that outlive the process that loaded them, and
// every process takes them into its own, those that start later as well
// (Application::ApplySchemeCursors).
namespace {
struct SchemePicture
{
    WinImage::Image *image = nullptr;
    WinImage::Animation *animation = nullptr;
    unsigned hot_x = 0, hot_y = 0;
    void Clear()
    {
        delete image;
        delete animation;
        *this = SchemePicture{};
    }
};
// What each OEM cursor shows when the scheme names nothing for it: USER's
// own, taken from the first process that loaded them.
SchemePicture original_cursors[Win98Cursor::Count];
SchemePicture scheme_cursors[Win98Cursor::Count];
// The system icons of Control Panel\Icons: SPI_SETICONS puts the picture of
// a file into the icon it loaded at start, so every handle LoadIcon(NULL,
// IDI_*) has handed out shows it; an icon without a file keeps the picture
// it has, as on Windows.
WinImage::Image *scheme_icons[6] = {};
// Counts every change of the scheme, so that the drawn pointer knows when
// to draw again.
unsigned scheme_generation = 1;
// The animation the pointer shows and since when: a newly shown animated
// cursor starts with its first step.
const void *animation_shown = nullptr;
unsigned long long animation_since = 0;
bool pointer_animated = false;
bool CopyPicture(SchemePicture &to, const WinImage::Image &image, const WinImage::Animation *animation, unsigned hot_x,
                 unsigned hot_y)
{
    auto *copy = new WinImage::Image;
    if (!copy || !copy->Copy(image)) { delete copy; return false; }
    WinImage::Animation *frames = nullptr;
    if (animation && !(frames = animation->Clone())) { delete copy; return false; }
    to.Clear();
    to = SchemePicture{copy, frames, hot_x, hot_y};
    return true;
}
} // namespace
// What the pointer shows for a cursor handle of this process: its picture,
// of an animated cursor the frame of the step due now. The token changes
// whenever the picture does.
bool Application::ResolvePointer(unsigned cursor, PointerPicture &picture)
{
    picture = PointerPicture{};
    auto *record = FindIcon(cursor);
    if (!record || !record->data) return false;
    const WinImage::Image *image = record->data;
    const WinImage::Animation *animation = record->animation;
    unsigned hot_x = record->hotspot_x, hot_y = record->hotspot_y;
    for (unsigned i = 0; i < Win98Cursor::Count; ++i)
        if (system_cursors[i] == cursor && scheme_cursors[i].image) picture.replaced = true;
    unsigned step = 0;
    pointer_animated = animation != nullptr;
    if (animation)
    {
        const unsigned long long now = Now();
        if (animation_shown != animation) { animation_shown = animation; animation_since = now; }
        step = animation->StepAt(now - animation_since);
        unsigned frame_x = 0, frame_y = 0;
        if (const auto *frame = animation->Frame(step, frame_x, frame_y))
        {
            image = frame;
            hot_x = frame_x;
            hot_y = frame_y;
        }
    }
    picture.image = image;
    picture.hot_x = hot_x;
    picture.hot_y = hot_y;
    picture.token = scheme_generation << 12 | (step & 0xfff);
    return true;
}
// The OEM cursors of this process take what the session shows for them: the
// scheme's cursor, or USER's own. The first process to come here keeps its
// own as the originals.
void Application::ApplySchemeCursors()
{
    for (unsigned i = 0; i < Win98Cursor::Count; ++i)
    {
        auto *record = system_cursors[i] ? FindIcon(system_cursors[i]) : nullptr;
        if (!record || !record->data) continue;
        auto &original = original_cursors[i];
        if (!original.image &&
            !CopyPicture(original, *record->data, record->animation, record->hotspot_x, record->hotspot_y))
            continue;
        const auto &source = scheme_cursors[i].image ? scheme_cursors[i] : original;
        auto *image = new WinImage::Image;
        if (!image || !image->Copy(*source.image)) { delete image; continue; }
        WinImage::Animation *animation = nullptr;
        if (source.animation && !(animation = source.animation->Clone())) { delete image; continue; }
        delete record->data;
        delete record->animation;
        record->data = image;
        record->animation = animation;
        record->hotspot_x = source.hot_x;
        record->hotspot_y = source.hot_y;
    }
}
// The scheme changed: every process takes it, and the pointer is drawn again.
void Application::SchemeCursorsChanged()
{
    ++scheme_generation;
    animation_shown = nullptr;
    ApplySchemeCursors();
    void *contexts[128];
    const unsigned count = User::ProcessContexts(contexts, 128);
    for (unsigned i = 0; i < count && i < 128; ++i)
        if (contexts[i] != this) static_cast<Application *>(contexts[i])->ApplySchemeCursors();
    User::MovePointer();
}
// One OEM cursor of the scheme: a copy of the cursor `handle` of this
// process, or USER's own again for a zero handle. The caller tells every
// process afterwards (SchemeCursorsChanged).
bool Application::SetSchemeCursor(unsigned index, unsigned handle)
{
    if (index >= Win98Cursor::Count) return false;
    if (!handle) { scheme_cursors[index].Clear(); return true; }
    auto *record = FindIcon(handle);
    if (!record || !record->data) return false;
    if (!CopyPicture(scheme_cursors[index], *record->data, record->animation, record->hotspot_x, record->hotspot_y))
    {
        last_error = 8;
        return false;
    }
    return true;
}
// One system icon of the scheme: the picture of the icon `handle` goes into
// the system icon `index` of every process. A zero handle changes nothing.
bool Application::SetSchemeIcon(unsigned index, unsigned handle)
{
    if (index >= 6) return false;
    if (!handle) return true;
    auto *record = FindIcon(handle);
    if (!record || !record->data) return false;
    auto *image = new WinImage::Image;
    if (!image || !image->Copy(*record->data)) { delete image; last_error = 8; return false; }
    delete scheme_icons[index];
    scheme_icons[index] = image;
    void *contexts[128];
    const unsigned count = User::ProcessContexts(contexts, 128);
    for (unsigned i = 0; i < count && i < 128; ++i)
        static_cast<Application *>(contexts[i])->ApplySchemeIcons();
    return true;
}
// The system icons of this process take the pictures of the scheme.
void Application::ApplySchemeIcons()
{
    for (unsigned index = 0; index < 6; ++index)
    {
        if (!scheme_icons[index]) continue;
        auto *record = FindIcon(SystemIconHandle(index));
        if (!record) continue;
        auto *image = new WinImage::Image;
        if (!image || !image->Copy(*scheme_icons[index])) { delete image; continue; }
        delete record->data;
        delete record->animation;
        record->animation = nullptr;
        record->data = image;
        record->hotspot_x = image->width / 2;
        record->hotspot_y = image->height / 2;
    }
}
// Once a turn of the first process: an animated pointer goes on to its next
// step.
void Application::PointerPulse()
{
    if (pointer_animated) User::MovePointer();
    User::PointerTrailTick(unsigned(Now() / 1000));
}
// The compositor's top layer. The image carries the original AND and XOR
// planes; Draw's mode 3 applies them in that order, which is what USER's own
// blit does. The hotspot moves the image so that the point the user aims with
// lands on the pixel the guest asked for.
bool Application::DrawCursorShape(Gdi::HDC dc, int x, int y, unsigned cursor)
{
    PointerPicture picture;
    if (!ResolvePointer(cursor, picture)) return false;
    return picture.image->Draw(dc, x - int(picture.hot_x), y - int(picture.hot_y), 3);
}
unsigned Application::PointerToken(unsigned cursor)
{
    PointerPicture picture;
    return ResolvePointer(cursor, picture) ? picture.token : 0;
}
bool Application::HostPointer(unsigned &identifier, unsigned &handle, int &width, int &height, int &hot_x, int &hot_y,
                              unsigned *argb, unsigned capacity)
{
    identifier = handle = 0;
    width = height = hot_x = hot_y = 0;
    auto *owner = static_cast<Application *>(User::PointerOwner());
    const unsigned cursor = User::PointerShape();
    if (!owner || !cursor || !User::PointerVisible()) return false;
    return HostCursorPicture(owner, cursor, identifier, handle, width, height, hot_x, hot_y, argb, capacity);
}
// The picture of a cursor of a process for the host: ARGB, the AND plane's
// kept pixels clear, the inverted ones black.
bool Application::HostCursorPicture(void *context, unsigned cursor, unsigned &identifier, unsigned &handle, int &width,
                                    int &height, int &hot_x, int &hot_y, unsigned *argb, unsigned capacity)
{
    identifier = handle = 0;
    width = height = hot_x = hot_y = 0;
    auto *owner = static_cast<Application *>(context);
    if (!owner || !cursor) return false;
    handle = cursor;
    for (unsigned i = 0; i < Win98Cursor::Count; ++i)
        if (owner->system_cursors[i] == cursor) { identifier = Win98Cursor::Identifier(i); break; }
    // A cursor the scheme replaces is shown with its picture, not as the
    // host's counterpart of the OEM cursor; of an animated cursor the host
    // gets the frame due now and asks again.
    PointerPicture picture;
    if (!owner->ResolvePointer(cursor, picture)) return identifier != 0;
    if (picture.replaced) identifier = 0;
    if (!picture.image->color || !picture.image->mask) return identifier != 0;
    const auto &image = *picture.image;
    if (!image.width || !image.height || image.width * image.height > capacity) return identifier != 0;
    width = int(image.width);
    height = int(image.height);
    hot_x = int(picture.hot_x);
    hot_y = int(picture.hot_y);
    for (unsigned i = 0; i < image.width * image.height; ++i)
    {
        // The AND plane keeps the screen where it is set; the XOR plane then
        // inverts it where it is set as well.
        const unsigned keep = image.mask[i] & 0xffffffu, colour = image.color[i] & 0xffffffu;
        argb[i] = !keep ? 0xff000000u | colour : colour ? 0xff000000u : 0u;
    }
    return true;
}
bool Application::HostWindowProgram(unsigned hwnd, unsigned &process, char *program, unsigned program_size, int &width,
                                    int &height, unsigned *argb, unsigned capacity)
{
    width = height = 0;
    process = User::IsWindow(hwnd) ? User::WindowProcess(hwnd) : 0;
    auto *owner = process ? static_cast<Application *>(User::ProcessContextOf(process)) : nullptr;
    if (!owner) return false;
    if (program && program_size)
    {
        unsigned n = 0;
        for (; n + 1 < program_size && owner->program_name[n]; ++n) program[n] = owner->program_name[n];
        program[n] = 0;
    }
    // The order the shell takes for a button of the taskbar, large first.
    unsigned icon = User::WindowIcon(hwnd, true);
    if (!icon) icon = User::ClassAccess(hwnd, -14, 0, 2); // GCL_HICON
    if (!icon) icon = User::WindowIcon(hwnd, false);
    if (!icon) icon = User::ClassAccess(hwnd, -34, 0, 2); // GCL_HICONSM
    // No window icon and no class icon: the first icon of the program file,
    // the one Explorer shows for it. The process loads it itself on its next
    // turn through the message queue; until then the program is not reported,
    // so the host sees it with its icon the first time. A process that does
    // not come by within a few calls is reported without.
    if (!icon)
    {
        if (!owner->host_icon_tried)
        {
            // A thread that waits in GetMessage comes by after a WM_NULL.
            if (!owner->host_icon_wanted) User::PostMessage(hwnd, 0, 0, 0);
            owner->host_icon_wanted = true;
            if (++owner->host_icon_asked < 12) return false;
            owner->host_icon_tried = true;
        }
        icon = owner->host_program_icon;
    }
    auto *record = icon ? owner->FindIcon(icon) : nullptr;
    if (!record || !record->data || !record->data->color || !record->data->mask) return true;
    const auto &image = *record->data;
    if (!image.width || !image.height || image.width * image.height > capacity) return true;
    width = int(image.width);
    height = int(image.height);
    for (unsigned i = 0; i < image.width * image.height; ++i)
        argb[i] = (image.mask[i] & 0xffffffu) ? 0u : 0xff000000u | (image.color[i] & 0xffffffu);
    return true;
}
bool Application::HostWindowProgramPath(unsigned hwnd, char *path, unsigned path_size)
{
    const unsigned process = User::IsWindow(hwnd) ? User::WindowProcess(hwnd) : 0;
    auto *owner = process ? static_cast<Application *>(User::ProcessContextOf(process)) : nullptr;
    if (!owner || !path || !path_size || !owner->modules[0].path[0]) return false;
    unsigned n = 0;
    for (; n + 1 < path_size && owner->modules[0].path[n]; ++n) path[n] = owner->modules[0].path[n];
    path[n] = 0;
    return true;
}
// DefWindowProc WM_SETCURSOR. The parent gets first refusal, then the frame hit
// code picks a sizing arrow, and the client area falls back to the class
// cursor. A window that answers nonzero has taken the decision itself.
unsigned Application::DefaultSetCursor(unsigned hwnd, unsigned wparam, unsigned lparam)
{
    const unsigned hit = lparam & 0xffff;
    if ((User::Style(hwnd) & 0x40000000) && User::Parent(hwnd))
        if (NotifyParent(User::Parent(hwnd), 0x20, wparam, lparam)) return 1;
    if (!User::IsWindow(hwnd)) return 1;
    // HTERROR, the hit code of a disabled window: a left press looks for a
    // visible, enabled window of the same queue that the window owns, from
    // the window after it in the z-order round to it again; a window of the
    // queue that is visible, enabled, neither owned by it nor topmost ends
    // the search (USER). Unless that pop-up is the first window of
    // the screen already, the window comes to the front without the
    // activation and the pop-up is activated (SetActiveWindow). Every left,
    // right or middle press then beeps (MessageBeep(0)), and the
    // pointer is the arrow. A click on a window that its modal box disabled
    // thus activates the box, which comes to the front with its owner.
    if ((hit & 0xffff) == 0xfffe)
    {
        const unsigned message = lparam >> 16;
        if (message == 0x201)
        {
            unsigned popup = 0;
            const unsigned queue = User::WindowThread(hwnd);
            for (unsigned at = User::GetWindow(hwnd, 2), n = 0; n < User::WindowCapacity; ++n)
            {
                if (!at) at = User::GetWindow(User::GetDesktopWindow(), 5);
                if (!at || at == hwnd) break;
                const unsigned style = User::Style(at);
                if (User::WindowThread(at) == queue && !(style & 0x08000000) && (style & 0x10000000))
                {
                    for (unsigned owner = User::Owner(at), m = 0; owner && m < User::WindowCapacity;
                         owner = User::Owner(owner), ++m)
                        if (owner == hwnd) { popup = at; break; }
                    if (popup || !(User::ExtendedStyle(at) & 8)) break;
                }
                at = User::GetWindow(at, 2);
            }
            if (popup && popup != User::GetWindow(User::GetDesktopWindow(), 5))
            {
                unsigned position[1][7] = {{hwnd, 0, 0, 0, 0, 0, 0x13}};
                PositionWindows(1, position);
                if (state == Failed || state == Exited) return 0;
                if (User::IsWindow(popup)) Api("SetActiveWindow", &popup);
            }
        }
        if (message == 0x201 || message == 0x204 || message == 0x207)
        {
            const unsigned beep = 0;
            Api("MessageBeep", &beep);
        }
        if (const unsigned arrow = SystemCursor(Win98Cursor::Arrow))
        {
            this->cursor = arrow;
            threads[current_thread].cursor_handle = arrow;
            User::SetPointerShape(arrow);
        }
        return 0;
    }
    unsigned identifier = Win98Cursor::ForHit(hit);
    unsigned cursor = 0;
    if (!identifier)
    {
        cursor = User::ClassAccess(hwnd, -12, 0, 2);   // GCL_HCURSOR
        // The system classes here carry no class cursor; USER gives
        // EDIT IDC_IBEAM and the others IDC_ARROW. A superclass of EDIT
        // copies that cursor, so every edit control shows the text cursor.
        if (!cursor) identifier = User::IsEdit(hwnd) ? Win98Cursor::IBeam : Win98Cursor::Arrow;
    }
    if (identifier) cursor = SystemCursor(identifier);
    if (!cursor) return 0;
    this->cursor = cursor;
    threads[current_thread].cursor_handle = cursor;
    User::SetPointerShape(cursor);
    return 0;
}
// KERNEL32 decides the launch feedback from the new
// process's own STARTUPINFO: a normal GUI process gets it unless it asked for
// STARTF_FORCEOFFFEEDBACK. USER then shows IDC_APPSTARTING until the child
// pumps its queue. The USER-side timeout constant is not confirmed from the
// original; this uses the ten seconds KERNEL32's own WinExec helper waits with.
void Application::BeginLaunchFeedback(unsigned slot, unsigned startup_flags)
{
    if (startup_flags & 0x80) return;               // STARTF_FORCEOFFFEEDBACK
    const unsigned starting = SystemCursor(Win98Cursor::AppStarting);
    if (!starting) return;
    feedback_process = slot + 1;
    feedback_deadline = unsigned(Now() / 1000) + 10000;
    cursor = starting;
    User::SetPointerShape(starting);
}
void Application::UpdateLaunchFeedback()
{
    if (!feedback_process) return;
    bool finished = false;
    auto *child = ChildApplication(feedback_process - 1, finished);
    const bool idle = !child || finished || child->input_idle;
    if (!idle && (int)(unsigned(Now() / 1000) - feedback_deadline) < 0) return;
    feedback_process = 0;
    feedback_deadline = 0;
    const unsigned arrow = SystemCursor(Win98Cursor::Arrow);
    if (arrow && cursor == SystemCursor(Win98Cursor::AppStarting))
    {
        cursor = arrow;
        User::SetPointerShape(arrow);
    }
}
// A process that ends while its table holds the pointer's shape hands the
// shape to a living process (User::HandPointer). An OEM cursor becomes
// the same OEM cursor of the heir; a cursor of the process's own becomes the
// heir's arrow until the next WM_SETCURSOR asks the window under the pointer.
void Application::HandOffPointer()
{
    User::ForgetPointerTrail(this);
    if (User::PointerOwner() != this) return;
    auto *heir = static_cast<Application *>(User::PointerHeir(this));
    if (!heir) { User::ForgetPointerOwner(this); return; }
    const unsigned shape = User::PointerShape();
    unsigned index = Win98Cursor::Index(Win98Cursor::Arrow);
    for (unsigned i = 0; i < 16; ++i)
        if (shape && system_cursors[i] == shape) { index = i; break; }
    unsigned cursor = index < 16 ? heir->system_cursors[index] : 0;
    if (!cursor) cursor = heir->SystemCursor(Win98Cursor::Arrow);
    heir->cursor = cursor;
    User::HandPointer(heir, cursor);
}
} // namespace X86
