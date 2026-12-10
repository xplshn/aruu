/* see LICENSE file for copyright and license details */
#ifndef ARUU_DHCPSOCK_H
#define ARUU_DHCPSOCK_H

#include <sys/types.h>

#include <stddef.h>

#define DHCP_CLIENT_PORT 68
#define DHCP_SERVER_PORT 67

/* how a client with no address yet talks to a server on one interface. fd is what to wait on */
struct DhcpSock {
  int fd;
  int udp; /* for a server the kernel can route to, -1 where fd does both */
};

/* each returns -1 with errno set, ENOTSUP where there is no backend */
int dhcp_open(struct DhcpSock *s, const char *ifname);
/* dst of four 255s goes to everyone on the link */
int dhcp_send(struct DhcpSock *s, const unsigned char dst[4], const void *data, size_t n);
/* a message from a server into data: its length, 0 when what came was not one */
ssize_t dhcp_recv(struct DhcpSock *s, void *data, size_t n);

#endif
