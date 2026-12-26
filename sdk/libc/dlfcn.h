#pragma once
/* There are no shared libraries: a program is complete when it is linked. These are here for programs that try, and can do without. */
#ifdef __cplusplus
extern "C" {
#endif
#define RTLD_LOCAL 0
#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_NOLOAD 4
#define RTLD_GLOBAL 0x100
#define RTLD_NODELETE 0x1000
#define RTLD_DEFAULT ((void *)0)
#define RTLD_NEXT ((void *)-1)
typedef struct { const char *dli_fname; void *dli_fbase; const char *dli_sname; void *dli_saddr; } Dl_info;
void *dlopen(const char *path, int how), *dlsym(void *library, const char *name); /* NULL, and dlerror says why */
int dlclose(void *library), dladdr(const void *p, Dl_info *out); /* dladdr: 0, nothing is known about it */
char *dlerror(void); /* once for each error, then NULL */
#ifdef __cplusplus
}
#endif
