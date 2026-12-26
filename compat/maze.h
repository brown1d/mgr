// The local solo transport echoes each position datagram to this player only.
// Translate the old integer descriptor mask to a real fd_set.
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <string.h>
#include <errno.h>
static int endpoints[2];
static int maze_socket(void) {
    static int count;
    if (!count && socketpair(AF_UNIX, SOCK_DGRAM, 0, endpoints) < 0)
        exit(2);
    return endpoints[count++];
}
static int maze_select(int *mask) {
    fd_set set;
    FD_ZERO(&set);
    for (int i = 0; i < 31; i++)
        if (*mask & (1 << i))
            FD_SET(i, &set);
    int n = select(31, &set, NULL, NULL, NULL);
    *mask = 0;
    if (n < 0)
        return n;
    for (int i = 0; i < 31; i++)
        if (FD_ISSET(i, &set))
            *mask |= 1 << i;
    return n;
}
static struct servent local_service = {.s_name = "mazewar"};
static struct hostent local_host = {.h_name = "localhost", .h_addrtype = AF_INET};
static void maze_error(const char *what) {
    if (strcmp(what, "read"))
        perror(what);
}
#define socket(...) maze_socket()
#define gethostbyname(...) (&local_host)
#define getservbyname(...) (&local_service)
#define inet_netof(...) 127
#define inet_lnaof(...) 1
#define inet_makeaddr(...) ((struct in_addr){0})
#define bind(...) 0
#define setsockopt(...) ((void)0)
#define sendto(fd, buf, len, ...) send(fd, buf, len, 0)
#define select(n, m, ...) maze_select(m)
#define perror maze_error
#define getpid() (getpid() & 32767)
