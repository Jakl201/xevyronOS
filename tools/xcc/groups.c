/* For the test "groups": joins two groups of computers, sends something to one, writes down what arrives, and leaves again. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
int main(void) {
    int s = socket(AF_INET, SOCK_DGRAM, 0), ttl = 5, tos = 0x20, off = 0;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(5000)}, to = a;
    struct ip_mreq m = {{inet_addr("239.1.2.3")}, {0}}, near = {{inet_addr("224.0.0.251")}, {0}};
    struct timeval wait = {20, 0};
    FILE *f = fopen("/tmp/groups.txt", "w");
    if (s < 0 || !f || bind(s, (struct sockaddr *)&a, sizeof a) || setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m) || setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &near, sizeof near)) { perror("groups"); return 1; }
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl); setsockopt(s, IPPROTO_IP, IP_TOS, &tos, sizeof tos); setsockopt(s, IPPROTO_IP, IP_MULTICAST_LOOP, &off, sizeof off); setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    to.sin_addr = m.imr_multiaddr;
    if (sendto(s, "hello, group", 12, 0, (struct sockaddr *)&to, sizeof to) != 12) perror("sendto");
    for (int i = 0; i < 2; i++) { char b[100]; ssize_t n = recv(s, b, sizeof b, 0); if (n < 0) { perror("recv"); break; } fprintf(f, "got %.*s\n", (int)n, b); fflush(f); }
    setsockopt(s, IPPROTO_IP, IP_DROP_MEMBERSHIP, &m, sizeof m);
    fprintf(f, "the end\n"); fclose(f);
    return 0;
}
