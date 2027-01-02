/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../dhcpsock.h"
#include "../util.h"

#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <string.h>
#include <unistd.h>

static void
address(struct sockaddr_in *a, const unsigned char ip[4], int port)
{
  memset(a, 0, sizeof(*a));
  a->sin_family = AF_INET;
  a->sin_port   = htons(port);
  memcpy(&a->sin_addr, ip, 4);
}

int
dhcp_open(struct DhcpSock *s, const char *ifname)
{
  static const unsigned char everyone[4] = {255, 255, 255, 255};
  struct sockaddr_in         a;
  struct ifreq               ifr;
  int                        on = 1;

  s->udp = -1;
  if ((s->fd = socket(AF_INET, SOCK_DGRAM, 0)) < 0)
    return -1;
  address(&a, everyone, DHCP_CLIENT_PORT);
  /* only packets that came in on ifname reach the socket */
  memset(&ifr, 0, sizeof(ifr));
  strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
  if (setsockopt(s->fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)) < 0
      || setsockopt(s->fd, SOL_SOCKET, SO_BINDTODEVICE, &ifr, sizeof(ifr)) < 0
      || bind(s->fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
    close(s->fd);
    return -1;
  }
  return 0;
}

int
dhcp_send(struct DhcpSock *s, const unsigned char dst[4], const void *data, size_t n)
{
  struct sockaddr_in a;

  address(&a, dst, DHCP_SERVER_PORT);
  return sendto(s->fd, data, n, 0, (struct sockaddr *)&a, sizeof(a)) < 0 ? -1 : 0;
}

ssize_t
dhcp_recv(struct DhcpSock *s, void *data, size_t n)
{
  return recvfrom(s->fd, data, n, 0, NULL, NULL);
}
