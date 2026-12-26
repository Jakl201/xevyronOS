#pragma once
#include <stddef.h>
#ifdef __clang__ /* xcc has none */
#define alloca(n) __builtin_alloca(n)
#endif
