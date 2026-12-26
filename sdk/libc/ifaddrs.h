#pragma once
/* The network card and its address, IPv4. Without a card the list is empty, without an address ifa_addr and ifa_netmask are NULL. */
#include <net/if.h>
#include <sys/socket.h>
#ifdef __cplusplus
extern "C" {
#endif
struct ifaddrs { struct ifaddrs *ifa_next; char *ifa_name; unsigned ifa_flags; struct sockaddr *ifa_addr, *ifa_netmask, *ifa_broadaddr; void *ifa_data; };
#define ifa_dstaddr ifa_broadaddr
int getifaddrs(struct ifaddrs **list);
void freeifaddrs(struct ifaddrs *list);
#ifdef __cplusplus
}
#endif
