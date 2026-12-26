#pragma once
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
struct timeval { time_t tv_sec; suseconds_t tv_usec; };
#define FD_SETSIZE 1024
typedef struct { unsigned long bits[FD_SETSIZE / 64]; } fd_set;
static inline void __fd_zero(fd_set *s) { for (int i = 0; i < FD_SETSIZE / 64; i++) s->bits[i] = 0; }
#define FD_ZERO(s) __fd_zero(s)
#define FD_SET(n, s) ((void)((s)->bits[(n) / 64] |= 1ul << ((n) % 64)))
#define FD_CLR(n, s) ((void)((s)->bits[(n) / 64] &= ~(1ul << ((n) % 64))))
#define FD_ISSET(n, s) ((int)((s)->bits[(n) / 64] >> ((n) % 64) & 1))
int select(int n, fd_set *in, fd_set *out, fd_set *bad, struct timeval *wait);
#ifdef __cplusplus
}
#endif
