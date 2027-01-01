// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <sys/types.h>
#define WIFEXITED(status) (((status) & 0x7f) == 0)
#define WEXITSTATUS(status) (((status) >> 8) & 0xff)
#define WIFSIGNALED(status) (((status) & 0x7f) != 0 && ((status) & 0x7f) != 0x7f)
#define WTERMSIG(status) ((status) & 0x7f)
#define WNOHANG 1
#ifdef __cplusplus
extern "C" {
#endif
int waitpid(int pid, int *status, int options);
#ifdef __cplusplus
}
#endif
