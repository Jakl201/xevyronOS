#pragma once
#include <stdarg.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { LOG_EMERG, LOG_ALERT, LOG_CRIT, LOG_ERR, LOG_WARNING, LOG_NOTICE, LOG_INFO, LOG_DEBUG };
#define LOG_KERN   0
#define LOG_USER   (1 << 3)
#define LOG_MAIL   (2 << 3)
#define LOG_DAEMON (3 << 3)
#define LOG_AUTH   (4 << 3)
#define LOG_SYSLOG (5 << 3)
#define LOG_AUTHPRIV (10 << 3)
#define LOG_LOCAL0 (16 << 3)
#define LOG_LOCAL7 (23 << 3)
#define LOG_PRIMASK 7
#define LOG_PRI(p) ((p) & LOG_PRIMASK)
#define LOG_MASK(p) (1 << (p))
#define LOG_UPTO(p) ((1 << ((p) + 1)) - 1)
#define LOG_PID    1
#define LOG_CONS   2
#define LOG_ODELAY 4
#define LOG_NDELAY 8
#define LOG_PERROR 32
void openlog(const char *name, int options, int facility), closelog(void);
void syslog(int priority, const char *format, ...), vsyslog(int priority, const char *format, va_list ap); /* lines in the log of the system, as `dmesg` and /var/log/system.log show it */
int setlogmask(int mask);
#ifdef __cplusplus
}
#endif