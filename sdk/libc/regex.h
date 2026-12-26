#pragma once
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { size_t re_nsub; void *re_code; int re_flags; } regex_t;
typedef long regoff_t;
typedef struct { regoff_t rm_so, rm_eo; } regmatch_t; /* bytes; -1: this part has not matched */
#define REG_EXTENDED 1
#define REG_ICASE    2
#define REG_NEWLINE  4
#define REG_NOSUB    8
#define REG_NOTBOL   1
#define REG_NOTEOL   2
#define REG_STARTEND 4 /* the text is what m[0] names, it does not end with a 0 */
enum { REG_NOMATCH = 1, REG_BADPAT, REG_ECOLLATE, REG_ECTYPE, REG_EESCAPE, REG_ESUBREG, REG_EBRACK, REG_EPAREN, REG_EBRACE, REG_BADBR, REG_ERANGE, REG_ESPACE, REG_BADRPT };
int regcomp(regex_t *r, const char *pattern, int flags); /* without \1: REG_ESUBREG */
int regexec(const regex_t *r, const char *text, size_t n, regmatch_t m[], int flags);
size_t regerror(int e, const regex_t *r, char *b, size_t size);
void regfree(regex_t *r);
#ifdef __cplusplus
}
#endif