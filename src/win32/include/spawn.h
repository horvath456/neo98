// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <errno.h>
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct posix_spawn_file_actions
{
    int count;
    int fd[4];
    int flags[4];
    int mode[4];
    char path[4][260];
} posix_spawn_file_actions_t;
typedef int posix_spawnattr_t;
int posix_spawn_file_actions_init(posix_spawn_file_actions_t *actions);
int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *actions);
int posix_spawn_file_actions_addopen(posix_spawn_file_actions_t *actions, int fd, const char *path, int flags, int mode);
int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *actions,
                const posix_spawnattr_t *attr, char *const argv[], char *const envp[]);
int posix_spawnp(pid_t *pid, const char *file, const posix_spawn_file_actions_t *actions,
                 const posix_spawnattr_t *attr, char *const argv[], char *const envp[]);
#ifdef __cplusplus
}
#endif
