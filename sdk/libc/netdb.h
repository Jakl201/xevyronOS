#pragma once
#include <sys/socket.h>
#include <netinet/in.h>
#ifdef __cplusplus
extern "C" {
#endif
struct addrinfo { int ai_flags, ai_family, ai_socktype, ai_protocol; socklen_t ai_addrlen; struct sockaddr *ai_addr; char *ai_canonname; struct addrinfo *ai_next; };
struct hostent { char *h_name, **h_aliases; int h_addrtype, h_length; char **h_addr_list; };
struct protoent { char *p_name, **p_aliases; int p_proto; };
#define h_addr h_addr_list[0]
#define AI_PASSIVE 1
#define AI_CANONNAME 2
#define AI_NUMERICHOST 4
#define AI_ADDRCONFIG 32 /* asks for nothing: there are only IPv4 addresses anyway */
#define AI_NUMERICSERV 1024
#define NI_NUMERICHOST 1
#define NI_NUMERICSERV 2
#define NI_NAMEREQD 8
#define NI_DGRAM 16
#define NI_MAXHOST 1025
#define NI_MAXSERV 32
#define EAI_NONAME (-2)
#define EAI_AGAIN (-3)
#define EAI_FAIL (-4)
#define EAI_FAMILY (-6)
#define EAI_SERVICE (-8)
#define EAI_MEMORY (-10)
#define EAI_OVERFLOW (-12)
#define HOST_NOT_FOUND 1
#define TRY_AGAIN 2
#define NO_RECOVERY 3
#define NO_DATA 4
extern int h_errno; /* what was wrong with the last one of the two below. They, and this, are shared by all threads */
int getaddrinfo(const char *host, const char *service, const struct addrinfo *want, struct addrinfo **out); /* one IPv4 address; services as numbers, or http, https, ftp, ssh, domain */
void freeaddrinfo(struct addrinfo *a);
const char *gai_strerror(int e);
struct hostent *gethostbyname(const char *name), *gethostbyaddr(const void *a, socklen_t n, int family);
int getnameinfo(const struct sockaddr *a, socklen_t an, char *host, socklen_t hn, char *service, socklen_t sn, int flags); /* the service always as a number */
struct protoent *getprotobyname(const char *name), *getprotobynumber(int n); /* ip, icmp, tcp, udp */
#ifdef __cplusplus
}
#endif
