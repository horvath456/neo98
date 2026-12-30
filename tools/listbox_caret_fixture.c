/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A multiple-selection list with an owner that toggles focus by XOR. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
typedef struct { U style, proc; int ce, we; U instance, icon, cursor, background; const char *menu, *name; } Class;
typedef struct { int left, top, right, bottom; } Rect;
API U GetModuleHandleA(const char *);
API void ExitProcess(U);
API U RegisterClassA(const Class *);
API U CreateWindowExA(U, const char *, const char *, U, int, int, int, int, U, U, U, U);
API U DefWindowProcA(U, U, U, U);
API U SendMessageA(U, U, U, U);
API U SetFocus(U);
API U GetFocus(void);
API U UpdateWindow(U);
API U GetDC(U);
API U ReleaseDC(U, U);
API U DrawFocusRect(U, const Rect *);
API U FillRect(U, const Rect *, U);
API U GetStockObject(int);
API U GetPixel(U, int, int);
#define CHECK(condition) do { if (!(condition)) ExitProcess(__LINE__); } while (0)
enum { DrawEntire = 1, DrawFocus = 4, Focused = 16 };
static U list, move_during, callbacks, notifications, plain, outlined;
static U send(U msg, U w, U l) { return SendMessageA(list, msg, w, l); }

static U row_pixel(unsigned row)
{
    Rect bounds;
    CHECK(send(0x198, row, (U)&bounds) != ~0u);
    U dc = GetDC(list);
    U pixel = GetPixel(dc, bounds.left, bounds.top);
    ReleaseDC(list, dc);
    return pixel;
}

// Compare the corner pixel of every row, including those that lost focus.
static void check_focus(U row)
{
    for (U i = 0; i < 3; ++i)
        CHECK(row_pixel(i) == (i == row ? outlined : plain));
}

static U __stdcall owner(U h, U m, U w, U l)
{
    U *item = (U *)l;
    if (m == 0x111 && (w >> 16) == 1) ++notifications;
    if (m == 0x2c) { item[4] = 12; return 1; }
    if (m != 0x2b) return DefWindowProcA(h, m, w, l);

    U row = item[2], action = item[3], dc = item[6];
    Rect *bounds = (Rect *)(item + 7);
    if (action == DrawFocus) ++callbacks;
    if (action == DrawEntire) FillRect(dc, bounds, GetStockObject(0));
    if (action == DrawFocus || (item[4] & Focused)) DrawFocusRect(dc, bounds);

    // Reenter while erasing row 0, or after painting row 2.
    if (move_during && action == move_during && row == (action == DrawFocus ? 0 : 2))
    {
        move_during = 0;
        if (action == DrawFocus) CHECK(!(item[4] & Focused));
        CHECK(send(0x19e, action == DrawFocus ? 2 : 0, 0) == 0);
    }
    return 1;
}

void mainCRTStartup(void)
{
    U instance = GetModuleHandleA(0);
    Class cls = {0, (U)owner, 0, 0, instance, 0, 0, 0, 0, "ListCaret"};
    CHECK(RegisterClassA(&cls));
    U parent = CreateWindowExA(0, cls.name, "List caret", 0x10cf0000, 20, 20, 240, 180, 0, 0, instance, 0);
    list = CreateWindowExA(0, "LISTBOX", "", 0x50000019, 10, 10, 140, 72, parent, 17, instance, 0);
    CHECK(parent && list);
    for (U i = 0; i < 3; ++i) CHECK(send(0x180, 0, i) == i);
    SetFocus(list);
    CHECK(GetFocus() == list);
    send(0x185, 1, 2);
    UpdateWindow(list);
    plain = row_pixel(1);
    outlined = row_pixel(0);
    CHECK(plain != outlined);

    // LB_SETCARETINDEX and Up move the outline without changing selection.
    callbacks = 0;
    send(0x19e, 1, 0);
    CHECK(callbacks == 2);
    check_focus(1);
    callbacks = 0;
    send(0x100, 0x26, 0);
    CHECK(callbacks == 2 && notifications == 1);
    CHECK(send(0x190, 0, 0) == 1 && send(0x187, 2, 0) == 1);
    check_focus(0);

    // WM_SETREDRAW suppresses drawing but the caret still moves.
    callbacks = 0;
    send(0xb, 0, 0);
    send(0x19e, 1, 0);
    send(0x100, 0x28, 0);
    UpdateWindow(list);
    CHECK(!callbacks && send(0x19f, 0, 0) == 2);
    CHECK(notifications == 2 && send(0x187, 2, 0) == 1);
    check_focus(0);
    send(0xb, 1, 0);
    UpdateWindow(list);
    check_focus(2);
    send(0x19e, 0, 0);
    check_focus(0);

    callbacks = 0;
    move_during = DrawFocus;
    send(0x19e, 1, 0);
    CHECK(!move_during && callbacks == 1 && send(0x19f, 0, 0) == 2);
    CHECK(row_pixel(1) == plain);
    UpdateWindow(list);
    check_focus(2);

    callbacks = 0;
    move_during = DrawEntire;
    send(0x185, 0, 2);
    UpdateWindow(list);
    CHECK(!move_during && !callbacks);
    UpdateWindow(list);
    check_focus(0);

    // Scrolling must repaint the newly visible rows.
    for (U i = 3; i < 10; ++i) CHECK(send(0x180, 0, i) == i);
    UpdateWindow(list);
    send(0x19e, 9, 0);
    UpdateWindow(list);
    CHECK(send(0x18e, 0, 0) && row_pixel(9) == outlined && row_pixel(8) == plain);
    ExitProcess(0);
}
