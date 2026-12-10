/* see LICENSE file for copyright and license details */
#include "../dhcpsock.h"

#include <errno.h>

int
dhcp_open(struct DhcpSock *s, const char *ifname)
{
  (void)s;
  (void)ifname;
  errno = ENOTSUP;
  return -1;
}

int
dhcp_send(struct DhcpSock *s, const unsigned char dst[4], const void *data, size_t n)
{
  (void)s;
  (void)dst;
  (void)data;
  (void)n;
  errno = ENOTSUP;
  return -1;
}

ssize_t
dhcp_recv(struct DhcpSock *s, void *data, size_t n)
{
  (void)s;
  (void)data;
  (void)n;
  errno = ENOTSUP;
  return -1;
}
