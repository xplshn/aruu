#include "../net.h"
#include "../util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int
net_addr_parse(const char *s, struct NetAddr *a)
{
  memset(a, 0, sizeof *a);
  if (inet_pton(AF_INET, s, a->b) == 1) {
    a->family = AF_INET;
    return 0;
  }
  if (inet_pton(AF_INET6, s, a->b) == 1) {
    a->family = AF_INET6;
    return 0;
  }
  errno = EINVAL;
  return -1;
}

const char *
net_addr_str(const struct NetAddr *a, char *buf, size_t n)
{
  if (a->family != AF_INET && a->family != AF_INET6) {
    errno = EAFNOSUPPORT;
    return NULL;
  }
  return inet_ntop(a->family, a->b, buf, n);
}

int
net_prefix_parse(const char *s, struct NetAddr *a, int *prefix, int family)
{
  char        host[INET6_ADDRSTRLEN + 1];
  const char *slash = strchr(s, '/');
  char       *end;
  long        p = -1;
  size_t      n = slash ? (size_t)(slash - s) : strlen(s);

  if (strcmp(s, "default") == 0 || strcmp(s, "all") == 0) {
    memset(a, 0, sizeof *a);
    a->family = family ? family : AF_INET;
    *prefix   = 0;
    return 0;
  }
  if (n == 0 || n >= sizeof host) {
    errno = EINVAL;
    return -1;
  }
  memcpy(host, s, n);
  host[n] = '\0';
  if (net_addr_parse(host, a) < 0)
    return -1;
  if (family && a->family != family) {
    errno = EAFNOSUPPORT;
    return -1;
  }
  if (slash) {
    p = strtol(slash + 1, &end, 10);
    if (slash[1] == '\0' || *end != '\0' || p < 0 || p > (a->family == AF_INET ? 32 : 128)) {
      errno = EINVAL;
      return -1;
    }
  }
  *prefix = (int)p;
  return 0;
}

int
net_mask_prefix(const unsigned char mask[4])
{
  int i, b, n = 0;

  for (i = 0; i < 4; i++)
    for (b = 0x80; mask[i] & b; b >>= 1)
      n++;
  return n;
}

int
net_drop_lease(
    const char         *name,
    const unsigned char client[4],
    const unsigned char mask[4],
    const unsigned char router[4]
)
{
  static const unsigned char none[4];
  struct NetAddrEntry        e;
  struct NetRouteSpec        r;
  int                        rc = 0;

  memset(&r, 0, sizeof r);
  r.family = r.gw.family = r.dst.family = AF_INET;
  r.metric = r.mtu = r.proto = -1;
  r.type                     = 1;
  memcpy(r.gw.b, router, 4);
  strlcpy(r.dev, name, sizeof r.dev);
  /* a system that took the route along with something else has none to remove */
  if (memcmp(router, none, 4) != 0 && net_route_change(NET_CHANGE_DEL, &r) < 0 && errno != ESRCH)
    rc = -1;
  memset(&e, 0, sizeof e);
  e.family = e.local.family = AF_INET;
  e.index                   = if_nametoindex(name);
  e.prefix                  = net_mask_prefix(mask);
  e.scope                   = -1;
  memcpy(e.local.b, client, 4);
  if (!e.index || net_addr_change(NET_CHANGE_DEL, &e) < 0)
    rc = -1;
  return rc;
}
