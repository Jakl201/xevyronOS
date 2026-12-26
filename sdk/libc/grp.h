#pragma once
/* There are two groups: root, and users with all people in it. */
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
struct group { char *gr_name, *gr_passwd; gid_t gr_gid; char **gr_mem; };
struct group *getgrnam(const char *name), *getgrgid(gid_t gid); /* until the next call of one of the two. NULL and errno 0: there is none like this */
int getgrnam_r(const char *name, struct group *out, char *buf, size_t n, struct group **found); /* an error number; ERANGE: buf is too small */
int getgrgid_r(gid_t gid, struct group *out, char *buf, size_t n, struct group **found);
#ifdef __cplusplus
}
#endif
