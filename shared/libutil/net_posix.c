#include "../net.h"

#include <errno.h>
#include <stddef.h>

/* a system with no backend of its own: every call says so */
#if !defined(ARUU_NET_LINUX) && !defined(ARUU_NET_BSD)
int
net_get_interfaces(struct NetInterface **ifaces, int *count)
{
  *ifaces = NULL;
  *count  = 0;
  errno   = ENOTSUP;
  return -1;
}

int
net_get_stats(const char *ifname, struct NetStats *stats)
{
  (void)ifname;
  (void)stats;
  errno = ENOTSUP;
  return -1;
}

int
net_set_flags(const char *name, unsigned int flags, int set)
{
  (void)name;
  (void)flags;
  (void)set;
  errno = ENOTSUP;
  return -1;
}

int
net_set_mtu(const char *name, int mtu)
{
  (void)name;
  (void)mtu;
  errno = ENOTSUP;
  return -1;
}

int
net_set_metric(const char *name, int metric)
{
  (void)name;
  (void)metric;
  errno = ENOTSUP;
  return -1;
}

int
net_set_mac(const char *name, const unsigned char *mac)
{
  (void)name;
  (void)mac;
  errno = ENOTSUP;
  return -1;
}

int
net_set_mask(const char *name, const char *mask)
{
  (void)name;
  (void)mask;
  errno = ENOTSUP;
  return -1;
}

int
net_set_broadcast(const char *name, const char *broadcast)
{
  (void)name;
  (void)broadcast;
  errno = ENOTSUP;
  return -1;
}

int
net_set_dstaddr(const char *name, const char *dstaddr)
{
  (void)name;
  (void)dstaddr;
  errno = ENOTSUP;
  return -1;
}

int
net_add_addr(const char *name, const char *addr, int prefix)
{
  (void)name;
  (void)addr;
  (void)prefix;
  errno = ENOTSUP;
  return -1;
}

int
net_set_txqueuelen(const char *name, int qlen)
{
  (void)name;
  (void)qlen;
  errno = ENOTSUP;
  return -1;
}

int
net_set_name(const char *name, const char *newname)
{
  (void)name;
  (void)newname;
  errno = ENOTSUP;
  return -1;
}

int
net_tun_open(void)
{
  errno = ENOTSUP;
  return -1;
}

int
net_tun_attach(int fd, char *name, size_t namesz, int tap)
{
  (void)fd;
  (void)name;
  (void)namesz;
  (void)tap;
  errno = ENOTSUP;
  return -1;
}

int
net_tun_persist(int fd, int on)
{
  (void)fd;
  (void)on;
  errno = ENOTSUP;
  return -1;
}

int
net_tun_owner(int fd, uid_t uid)
{
  (void)fd;
  (void)uid;
  errno = ENOTSUP;
  return -1;
}

int
net_bind_device(int fd, const char *name)
{
  (void)fd;
  (void)name;
  errno = ENOTSUP;
  return -1;
}

int
net_get_hwaddr(int fd, const char *name, unsigned char *mac, size_t n)
{
  (void)fd;
  (void)name;
  (void)mac;
  (void)n;
  errno = ENOTSUP;
  return -1;
}

int
net_set_lease(
    const char         *name,
    const unsigned char ip[4],
    const unsigned char mask[4],
    const unsigned char gw[4]
)
{
  (void)name;
  (void)ip;
  (void)mask;
  (void)gw;
  errno = ENOTSUP;
  return -1;
}

int
net_link_add(const char *name, const char *kind, int under, int id)
{
  (void)name;
  (void)kind;
  (void)under;
  (void)id;
  errno = ENOTSUP;
  return -1;
}

int
net_link_del(const char *name)
{
  (void)name;
  errno = ENOTSUP;
  return -1;
}

int
net_link_set_master(const char *name, const char *master)
{
  (void)name;
  (void)master;
  errno = ENOTSUP;
  return -1;
}

int
net_link_each(int (*fn)(const struct NetLink *, void *), void *arg)
{
  (void)fn;
  (void)arg;
  errno = ENOTSUP;
  return -1;
}

int
net_addr_each(int family, int (*fn)(const struct NetAddrEntry *, void *), void *arg)
{
  (void)family;
  (void)fn;
  (void)arg;
  errno = ENOTSUP;
  return -1;
}

int
net_addr_change(enum NetChange op, const struct NetAddrEntry *e)
{
  (void)op;
  (void)e;
  errno = ENOTSUP;
  return -1;
}

int
net_route_each(int family, int table, int (*fn)(const struct NetRouteSpec *, void *), void *arg)
{
  (void)family;
  (void)table;
  (void)fn;
  (void)arg;
  errno = ENOTSUP;
  return -1;
}

int
net_route_change(enum NetChange op, const struct NetRouteSpec *r)
{
  (void)op;
  (void)r;
  errno = ENOTSUP;
  return -1;
}

int
net_route_get(const struct NetAddr *to, struct NetRouteSpec *r)
{
  (void)to;
  (void)r;
  errno = ENOTSUP;
  return -1;
}

int
net_rule_each(int family, int (*fn)(const struct NetRuleSpec *, void *), void *arg)
{
  (void)family;
  (void)fn;
  (void)arg;
  errno = ENOTSUP;
  return -1;
}

int
net_rule_change(enum NetChange op, const struct NetRuleSpec *s)
{
  (void)op;
  (void)s;
  errno = ENOTSUP;
  return -1;
}
#endif
