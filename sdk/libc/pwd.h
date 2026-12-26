#pragma once
/* The people who may log in, and root. The passwords are not here: only the system reads them. */
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
struct passwd { char *pw_name, *pw_passwd; uid_t pw_uid; gid_t pw_gid; char *pw_gecos, *pw_dir, *pw_shell; }; /* pw_passwd is always "x" */
struct passwd *getpwnam(const char *name), *getpwuid(uid_t uid); /* until the next call of one of the two. NULL and errno 0: there is nobody like this */
int getpwnam_r(const char *name, struct passwd *out, char *buf, size_t n, struct passwd **found); /* an error number; ERANGE: buf is too small. *found is NULL if there is nobody */
int getpwuid_r(uid_t uid, struct passwd *out, char *buf, size_t n, struct passwd **found);
#ifdef __cplusplus
}
#endif
