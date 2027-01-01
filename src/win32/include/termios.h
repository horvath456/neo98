// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
struct termios
{
    unsigned c_iflag, c_oflag, c_cflag, c_lflag;
    unsigned char c_cc[32];
};
typedef unsigned speed_t;
typedef unsigned tcflag_t;
#define B300 300
#define B1200 1200
#define B2400 2400
#define B4800 4800
#define B9600 9600
#define B19200 19200
#define B38400 38400
#define B57600 57600
#define B115200 115200
#define B230400 230400
#define CS5 5
#define CS6 6
#define CS7 7
#define CS8 8
#define CSIZE 0x0f
#define CREAD 0x80
#define CLOCAL 0x800
#define TCSANOW 0
#define PARENB 0x100
#define PARODD 0x200
#define CSTOPB 0x400
#define CRTSCTS 0x80000000
#define VMIN 6
#define VTIME 5
#define TIOCMGET 0x5415
#define TIOCMBIS 0x5416
#define TIOCMBIC 0x5417
#define TIOCM_DTR 0x002
#define TIOCM_RTS 0x004
#define TIOCM_CTS 0x020
#define TIOCM_CD 0x040
#define TIOCM_RI 0x080
#define TIOCM_DSR 0x100
#define TIOCSBRK 0x5427
#define TIOCCBRK 0x5428
#ifndef O_NOCTTY
#define O_NOCTTY 0
#endif
#ifdef __cplusplus
extern "C" {
#endif
int tcgetattr(int fd, struct termios *out);
int tcsetattr(int fd, int action, const struct termios *in);
int cfsetspeed(struct termios *out, unsigned baud);
int cfsetispeed(struct termios *out, unsigned baud);
int cfsetospeed(struct termios *out, unsigned baud);
void cfmakeraw(struct termios *out);
int neo98_com_open(const char *path);
int neo98_com_fd(int fd);
#ifdef __cplusplus
}
#endif
