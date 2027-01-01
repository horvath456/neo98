// SPDX-License-Identifier: GPL-2.0-or-later
// POSIX names the Win98 core and the host tools expect, implemented on Win32.
#pragma once
#ifdef _WIN32

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef MAP_FAILED
#define PROT_NONE 0
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4
#define MAP_SHARED 0x01
#define MAP_PRIVATE 0x02
#define MAP_FIXED 0x10
#define MAP_ANON 0x20
#define MAP_ANONYMOUS MAP_ANON
#define MAP_NORESERVE 0x40
#define MAP_FAILED ((void *)(intptr_t)-1)
#define MS_SYNC 0
#endif

void *neo98_mmap(void *addr, size_t length, int prot, int flags, int fd, long long offset);
int neo98_munmap(void *addr, size_t length);
int neo98_map_alias(void *target, void *source, size_t length);
int neo98_mprotect(void *addr, size_t length, int prot);
int neo98_msync(void *addr, size_t length, int flags);
int neo98_madvise(void *addr, size_t length, int advice);
int neo98_posix_memalign(void **memptr, size_t alignment, size_t size);
void *neo98_memalign(size_t alignment, size_t size);
int neo98_getpagesize(void);
long neo98_sysconf(int name);
int neo98_host_memory(unsigned long long *total, unsigned long long *available);
int neo98_host_cpu_brand(char *out, unsigned size);
int neo98_host_cpu_vendor(char *out, unsigned size);
int neo98_copy_file(const char *from, const char *to);
int neo98_interface_details(const char *name, unsigned char mac[6], unsigned *gateway,
                            unsigned counters[10]);
int neo98_com_open(const char *path);
int neo98_com_fd(int fd);
int neo98_file_hidden(const char *path);
int neo98_mkdir(const char *path, int mode);
int neo98_rename(const char *from, const char *to);
long long neo98_pread(int fd, void *buffer, size_t size, long long offset);
long long neo98_pwrite(int fd, const void *buffer, size_t size, long long offset);
int neo98_fchmod(int fd, int mode);
int neo98_flock(int fd, int operation);
long long neo98_readlink(const char *path, char *buffer, unsigned long size);
int neo98_fsync(int fd);
int neo98_setenv(const char *name, const char *value, int overwrite);
int neo98_unsetenv(const char *name);
char *neo98_realpath(const char *path, char *resolved);
void *neo98_dlopen(const char *path, int mode);
void *neo98_dlsym(void *handle, const char *name);
int neo98_dlclose(void *handle);
char *neo98_dlerror(void);
int neo98_dladdr(const void *address, void *info);
int neo98_close(int fd);
long long neo98_read(int fd, void *buffer, size_t size);
long long neo98_write(int fd, const void *buffer, size_t size);
int neo98_fcntl(int fd, int command, ...);
int neo98_ioctl(int fd, unsigned long request, ...);
int neo98_pipe(int fds[2]);
int neo98_socketpair_unused(void);
int neo98_icmp_open(void);
void neo98_icmp_close(int handle);
int neo98_icmp_echo(int handle, unsigned address, const void *request, unsigned request_bytes, unsigned ttl,
                    void *reply, unsigned reply_capacity, unsigned *from, unsigned timeout_ms);
unsigned neo98_sleep(unsigned seconds);
int neo98_usleep(unsigned microseconds);
int neo98_gettimeofday(void *tv, void *tz);
int neo98_clock_nanosleep_unused(void);
size_t neo98_malloc_size(const void *block);
int neo98_module_path(char *out, unsigned capacity);
void neo98_aligned_free(void *block);
void neo98_free(void *block);

#ifdef __cplusplus
}
#endif

/* Call-site macros live in neo98_win32_prelude.h, after the CRT headers. */

#ifndef MADV_DONTNEED
#define MADV_DONTNEED 4
#define MADV_HUGEPAGE 14
#define MADV_NOHUGEPAGE 15
#define MADV_DONTDUMP 16
#endif

#ifndef _SC_PAGESIZE
#define _SC_PAGESIZE 30
#define _SC_PAGE_SIZE 30
#define _SC_PHYS_PAGES 85
#define _SC_NPROCESSORS_ONLN 84
#endif

#ifndef LOCK_SH
#define LOCK_SH 1
#define LOCK_EX 2
#define LOCK_NB 4
#define LOCK_UN 8
#endif

#ifndef O_CLOEXEC
#define O_CLOEXEC 0x80000
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0x4000
#endif
#ifndef F_GETFD
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define FD_CLOEXEC 1
#endif
#ifndef F_DUPFD_CLOEXEC
#define F_DUPFD_CLOEXEC 1030
#endif

#ifndef RTLD_LAZY
#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_LOCAL 0
#define RTLD_GLOBAL 0x100
#define RTLD_DEFAULT ((void *)0)
#define RTLD_NEXT ((void *)(intptr_t)-1)
#endif

#endif
