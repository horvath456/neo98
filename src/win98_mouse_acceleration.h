// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// How Windows 98 turns the mickeys of a relative mouse movement into the
// pixels the pointer moves, as measured in Windows 98 SE under QEMU with
// mouse_event (tools/test_mouse_acceleration_host.py):
//
//   - each axis on its own: a movement larger than the first threshold is
//     doubled when the speed (SPI_SETMOUSE) is 1 or 2, and larger than the
//     second threshold doubled again when the speed is 2; the thresholds are
//     compared with the mickeys before any doubling;
//   - then the pointer speed of the Motion page (SPI_SETMOUSESPEED,
//     "MouseSensitivity", 1 to 20) scales it: 1/32 and 1/16 at 1 and 2, an
//     eighth more for every step from 3 (1/8) to 10 (1), and a quarter more
//     for every step above it, up to 3 1/2 at 20;
//   - what the scale leaves below a pixel is kept, for each axis, and goes
//     with the next movement; the pixels are rounded down, towards minus
//     infinity;
//   - the scale keeps its result in a signed byte: a scaled movement of
//     more than 127 pixels wraps around (-168 moves 88 to the right); at the
//     pointer speed of 10, which scales by 1, nothing is scaled and nothing
//     wraps (40 mickeys doubled twice move 160).
//
// An absolute movement is never accelerated. Windows 95 has the doubling
// alone: it knows no pointer speed.
namespace Win98MouseAcceleration
{
// The scale of each pointer speed, in 32nds.
inline int Scale(unsigned speed)
{
    constexpr int table[20] = {1, 2, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112};
    if (speed < 1) speed = 1;
    if (speed > 20) speed = 20;
    return table[speed - 1];
}
// The doubling of SPI_SETMOUSE for one axis.
inline int Double(int mickeys, int threshold1, int threshold2, int speed)
{
    const int size = mickeys < 0 ? -mickeys : mickeys;
    int result = mickeys;
    if (speed >= 1 && size > threshold1) result *= 2;
    if (speed >= 2 && size > threshold2) result *= 2;
    return result;
}
// The pixels of one axis; `remainder` is what the scale left over, in 32nds.
inline int Axis(int mickeys, int threshold1, int threshold2, int speed, unsigned pointer_speed, int &remainder)
{
    const long long total = (long long)Double(mickeys, threshold1, threshold2, speed) * Scale(pointer_speed) + remainder;
    long long pixels = total / 32;
    if (total % 32 && total < 0) --pixels;
    remainder = int(total - pixels * 32);
    if (Scale(pointer_speed) == 32)
        return int(pixels);
    return int((signed char)(pixels & 0xff));
}
} // namespace Win98MouseAcceleration
