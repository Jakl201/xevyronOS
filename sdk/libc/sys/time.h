#pragma once
#include <sys/select.h>
#ifdef __cplusplus
extern "C" {
#endif
struct timezone { int tz_minuteswest, tz_dsttime; }; /* only a name: gettimeofday() leaves it as it is */
#define timerclear(t) ((t)->tv_sec = 0, (t)->tv_usec = 0)
#define timerisset(t) ((t)->tv_sec || (t)->tv_usec)
#define timercmp(a, b, how) ((a)->tv_sec == (b)->tv_sec ? (a)->tv_usec how (b)->tv_usec : (a)->tv_sec how (b)->tv_sec)
#define timeradd(a, b, to) do { (to)->tv_sec = (a)->tv_sec + (b)->tv_sec; (to)->tv_usec = (a)->tv_usec + (b)->tv_usec; if ((to)->tv_usec >= 1000000) { (to)->tv_sec++; (to)->tv_usec -= 1000000; } } while (0)
int gettimeofday(struct timeval *t, void *zone), utimes(const char *path, const struct timeval t[2]);
#define timersub(a, b, r) do { (r)->tv_sec = (a)->tv_sec - (b)->tv_sec; (r)->tv_usec = (a)->tv_usec - (b)->tv_usec; if ((r)->tv_usec < 0) { (r)->tv_sec--; (r)->tv_usec += 1000000; } } while (0)
#ifdef __cplusplus
}
#endif
