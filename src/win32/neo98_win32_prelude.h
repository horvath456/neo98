// SPDX-License-Identifier: GPL-2.0-or-later
// Force-included on Windows. CRT declarations come first so the POSIX
// call macros do not rewrite those declarations. windows.h stays out of
// the Win98 core: it redefines SRCCOPY, RGB and the other guest names.
#pragma once
#if defined(_WIN32) && !defined(__ASSEMBLER__)
#include <fcntl.h>
#include <io.h>
#include <stdlib.h>
#include <unistd.h>
#include "neo98_win32.h"
#undef near
#undef far
#undef environ
#undef pascal
/* The Windows CRT keeps the process environment as _environ. The host and
   the POSIX spawn shims read it by the POSIX name. */
#define environ _environ
#define mmap neo98_mmap
#define munmap neo98_munmap
#define mprotect neo98_mprotect
#define msync neo98_msync
#define madvise neo98_madvise
#define posix_memalign neo98_posix_memalign
#define memalign neo98_memalign
#define free neo98_free
#define getpagesize neo98_getpagesize
#define sysconf neo98_sysconf
#define mkdir neo98_mkdir
#define rename neo98_rename
#define pread neo98_pread
#define pwrite neo98_pwrite
#define fchmod neo98_fchmod
#define flock neo98_flock
#define fsync neo98_fsync
#define setenv neo98_setenv
#define unsetenv neo98_unsetenv
#define realpath neo98_realpath
#define readlink neo98_readlink
#define dlopen neo98_dlopen
#define dlsym neo98_dlsym
#define dlclose neo98_dlclose
#define dlerror neo98_dlerror
#define close neo98_close
#define read neo98_read
#define write neo98_write
#define fcntl neo98_fcntl
#define ioctl neo98_ioctl
#define pipe neo98_pipe
#ifndef _SC_PAGESIZE
#define _SC_PAGESIZE 30
#endif
#ifndef _SC_PAGE_SIZE
#define _SC_PAGE_SIZE 30
#endif
#ifndef _SC_PHYS_PAGES
#define _SC_PHYS_PAGES 85
#endif
#ifndef _SC_NPROCESSORS_ONLN
#define _SC_NPROCESSORS_ONLN 84
#endif
#include <sys/time.h>
#include <time.h>
static inline struct tm *localtime_r(const time_t *when, struct tm *out)
{
    return localtime_s(out, when) ? 0 : out;
}
static inline struct tm *gmtime_r(const time_t *when, struct tm *out)
{
    return gmtime_s(out, when) ? 0 : out;
}
#ifdef __cplusplus
extern "C" {
#endif
int utimes(const char *path, const struct timeval *times);
#ifdef __cplusplus
}
#endif
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#ifndef EHOSTDOWN
#define EHOSTDOWN 125
#endif
#ifndef ESHUTDOWN
#define ESHUTDOWN 127
#endif
#ifndef lstat
#define lstat stat
#endif
#ifndef S_ISLNK
#define S_ISLNK(mode) 0
#endif
static inline int symlink(const char *, const char *) { return -1; }
typedef unsigned long nfds_t;
#ifdef __cplusplus
extern "C"
#endif
int sockatmark(int fd);
#endif

