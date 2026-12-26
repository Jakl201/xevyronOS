#pragma once
/* The system uses one network card, which has the number 1. */
#ifdef __cplusplus
extern "C" {
#endif
#define IF_NAMESIZE 16
#define IFNAMSIZ IF_NAMESIZE
#define IFF_UP 1
#define IFF_BROADCAST 2
#define IFF_LOOPBACK 8
#define IFF_RUNNING 64 /* there is a link */
unsigned if_nametoindex(const char *name); /* 0 and ENODEV: there is none with this name */
char *if_indextoname(unsigned index, char *name); /* name: IF_NAMESIZE bytes. NULL and ENXIO: there is none with this number */
#ifdef __cplusplus
}
#endif
