#pragma once
#include <sys/posix.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { int fd[3], n; struct { int from, to; } more[32]; char *folder; } posix_spawn_file_actions_t; /* the new process has 0, 1, 2, what adddup2 names and what has lost its FD_CLOEXEC, nothing else */
typedef int posix_spawnattr_t; /* what the new process is denied. What this one is denied, it is denied as well */
enum { XEV_DENY_NET = 1, XEV_DENY_FILES = 2, XEV_DENY_SOUND = 4, XEV_DENY_SPAWN = 8, XEV_DENY_SYSTEM = 16, XEV_DENY_CODE = 32,
       XEV_DENY_MICROPHONE = 128, XEV_DENY_CAMERA = 256, XEV_DENY_OUTSIDE = 64 }; /* it opens nothing but the folder of its program and what is part of the system, only to read, and reaches no other program */
int posix_spawnattr_init(posix_spawnattr_t *a), posix_spawnattr_destroy(posix_spawnattr_t *a), posix_spawnattr_setdeny_np(posix_spawnattr_t *a, int deny), posix_spawnattr_getdeny_np(const posix_spawnattr_t *a, int *deny);
int posix_spawn(pid_t *pid, const char *path, const posix_spawn_file_actions_t *f, const posix_spawnattr_t *a, char *const argv[], char *const env[]);
int posix_spawnp(pid_t *pid, const char *name, const posix_spawn_file_actions_t *f, const posix_spawnattr_t *a, char *const argv[], char *const env[]);
int posix_spawn_file_actions_init(posix_spawn_file_actions_t *f), posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *f);
int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t *f, int from, int to), posix_spawn_file_actions_addclose(posix_spawn_file_actions_t *f, int fd);
int posix_spawn_file_actions_addchdir(posix_spawn_file_actions_t *f, const char *path), posix_spawn_file_actions_addchdir_np(posix_spawn_file_actions_t *f, const char *path); /* the program is looked for from there as well */
#ifdef __cplusplus
}
#endif
