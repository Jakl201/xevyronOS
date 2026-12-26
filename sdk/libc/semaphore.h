#pragma once
#include <time.h>
#ifdef __cplusplus
extern "C" {
#endif
#define SEM_VALUE_MAX 0x7FFFFFFF
typedef struct { volatile unsigned long v; } sem_t; /* between threads, and in shared memory also between processes */
#define SEM_FAILED ((sem_t *)-1)
int sem_init(sem_t *s, int shared, unsigned n), sem_destroy(sem_t *s), sem_wait(sem_t *s), sem_trywait(sem_t *s), sem_post(sem_t *s), sem_getvalue(sem_t *s, int *n);
int sem_timedwait(sem_t *s, const struct timespec *until), sem_clockwait(sem_t *s, int clock, const struct timespec *until);
sem_t *sem_open(const char *name, int flags, ...); /* O_CREAT, O_EXCL; then mode and value. As with shm_open() no / inside the name, and it is gone when the computer is switched off */
int sem_close(sem_t *s), sem_unlink(const char *name);
#ifdef __cplusplus
}
#endif
