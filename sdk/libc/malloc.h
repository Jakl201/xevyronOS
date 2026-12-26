#pragma once
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif
size_t malloc_usable_size(void *p); /* how much of it can be used: at least what was asked for */
void *memalign(size_t align, size_t n);
#ifdef __cplusplus
}
#endif
