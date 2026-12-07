#include "../net.h"
#include "../util.h"

/* the BSDs and macOS: getifaddrs for what is there, ioctls for the links and addresses, a routing
 * socket (PF_ROUTE) for the routes. tested on FreeBSD; the others share the interfaces used here
 * and leave out what their headers do not have (ENOTSUP) */
#ifdef ARUU_NET_BSD
#include <sys/param.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_types.h>
#include <net/route.h>
#include <netinet/in.h>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef __FreeBSD__
#include <net/if_bridgevar.h>
#include <net/if_vlan_var.h>
#include <net/if_var.h>
#include <netinet6/in6_var.h>
#endif

#define ROUTE_BUF 2048

/* a clone is made by its kind's name, and the system answers with the unit it gave */
#ifdef SIOCIFCREATE2
#define IF_CREATE SIOCIFCREATE2
#else
#define IF_CREATE SIOCIFCREATE
#endif

/* entries the kernel keeps for neighbours and clones, which are not routes anyone added */
#ifndef RTF_WASCLONED
#define RTF_WASCLONED 0
#endif
#ifndef RTF_LOCAL
#define RTF_LOCAL 0
#define RTF_BROADCAST 0
#define RTF_MULTICAST 0
#endif
#define RTF_NOT_A_ROUTE (RTF_LLINFO | RTF_WASCLONED | RTF_LOCAL | RTF_BROADCAST | RTF_MULTICAST)
#define MAX_PREFIX_V4 32
#define MAX_PREFIX_V6 128

static int
sock_dgram(void)
{
  return socket(AF_INET, SOCK_DGRAM, 0);
}

/* run one ioctl on a fresh datagram socket */
static int
ctl(unsigned long req, void *arg)
{
  int s = sock_dgram(), r;

  if (s < 0)
    return -1;
  r = ioctl(s, req, arg);
  {
    int e = errno;

    close(s);
    errno = e;
  }
  return r < 0 ? -1 : 0;
}

/* the inet6 ioctls are taken by an inet6 socket only */
static int
ctl6(unsigned long req, void *arg)
{
  int s = socket(AF_INET6, SOCK_DGRAM, 0), r, e;

  if (s < 0)
    return -1;
  r = ioctl(s, req, arg);
  e = errno;
  close(s);
  errno = e;
  return r < 0 ? -1 : 0;
}

static void
ifr_name(struct ifreq *ifr, const char *name)
{
  memset(ifr, 0, sizeof *ifr);
  strlcpy(ifr->ifr_name, name, sizeof ifr->ifr_name);
}

/* what ifconfig shows. the bit values differ between the BSDs, so each is named */
static const struct {
  unsigned int bsd;
  unsigned int net;
} flag_map[] = {
  { IFF_UP, NET_IF_UP },
  { IFF_BROADCAST, NET_IF_BROADCAST },
  { IFF_DEBUG, NET_IF_DEBUG },
  { IFF_LOOPBACK, NET_IF_LOOPBACK },
  { IFF_POINTOPOINT, NET_IF_POINTOPOINT },
  { IFF_RUNNING, NET_IF_RUNNING },
  { IFF_NOARP, NET_IF_NOARP },
  { IFF_PROMISC, NET_IF_PROMISC },
  { IFF_ALLMULTI, NET_IF_ALLMULTI },
  { IFF_MULTICAST, NET_IF_MULTICAST },
};

static unsigned int
flags_from_bsd(unsigned int f)
{
  unsigned int out = 0;
  size_t       i;

  for (i = 0; i < sizeof flag_map / sizeof *flag_map; i++)
    if (f & flag_map[i].bsd)
      out |= flag_map[i].net;
  return out;
}

static unsigned int
flags_to_bsd(unsigned int f)
{
  unsigned int out = 0;
  size_t       i;

  for (i = 0; i < sizeof flag_map / sizeof *flag_map; i++)
    if (f & flag_map[i].net)
      out |= flag_map[i].bsd;
  return out;
}

static int
flags_get(const char *name, unsigned int *flags)
{
  struct ifreq ifr;

  ifr_name(&ifr, name);
  if (ctl(SIOCGIFFLAGS, &ifr) < 0)
    return -1;
  *flags = (unsigned short)ifr.ifr_flags;
#ifdef ifr_flagshigh
  *flags |= (unsigned int)ifr.ifr_flagshigh << 16;
#endif
  return 0;
}

int
net_set_flags(const char *name, unsigned int flags, int set)
{
  struct ifreq ifr;
  unsigned int cur, want = flags_to_bsd(flags);

  if (flags_get(name, &cur) < 0)
    return -1;
  cur = set ? cur | want : cur & ~want;
  ifr_name(&ifr, name);
  ifr.ifr_flags = (short)(cur & 0xffff);
#ifdef ifr_flagshigh
  ifr.ifr_flagshigh = (short)(cur >> 16);
#endif
  return ctl(SIOCSIFFLAGS, &ifr);
}

int
net_set_mtu(const char *name, int mtu)
{
  struct ifreq ifr;

  ifr_name(&ifr, name);
  ifr.ifr_mtu = mtu;
  return ctl(SIOCSIFMTU, &ifr);
}

int
net_set_metric(const char *name, int metric)
{
  struct ifreq ifr;

  ifr_name(&ifr, name);
  ifr.ifr_metric = metric;
  return ctl(SIOCSIFMETRIC, &ifr);
}

int
net_set_mac(const char *name, const unsigned char *mac)
{
#ifdef SIOCSIFLLADDR
  struct ifreq ifr;

  ifr_name(&ifr, name);
  ifr.ifr_addr.sa_len    = 6;
  ifr.ifr_addr.sa_family = AF_LINK;
  memcpy(ifr.ifr_addr.sa_data, mac, 6);
  return ctl(SIOCSIFLLADDR, &ifr);
#else
  (void)name;
  (void)mac;
  errno = ENOTSUP;
  return -1;
#endif
}

/* an ifreq address from a dotted quad */
static int
ifr_inet(struct ifreq *ifr, const char *name, const char *text)
{
  struct sockaddr_in *sin = (struct sockaddr_in *)&ifr->ifr_addr;

  ifr_name(ifr, name);
  sin->sin_len    = sizeof *sin;
  sin->sin_family = AF_INET;
  if (inet_pton(AF_INET, text, &sin->sin_addr) != 1) {
    errno = EINVAL;
    return -1;
  }
  return 0;
}

static int
set_inet(unsigned long req, const char *name, const char *text)
{
  struct ifreq ifr;

  if (ifr_inet(&ifr, name, text) < 0)
    return -1;
  return ctl(req, &ifr);
}

int
net_set_mask(const char *name, const char *mask)
{
  return set_inet(SIOCSIFNETMASK, name, mask);
}

int
net_set_broadcast(const char *name, const char *broadcast)
{
  return set_inet(SIOCSIFBRDADDR, name, broadcast);
}

int
net_set_dstaddr(const char *name, const char *dstaddr)
{
  return set_inet(SIOCSIFDSTADDR, name, dstaddr);
}

static void
v4_mask(int prefix, struct in_addr *mask)
{
  mask->s_addr = prefix ? htonl(~0u << (MAX_PREFIX_V4 - prefix)) : 0;
}

int
net_add_addr(const char *name, const char *addr, int prefix)
{
  struct ifaliasreq req;
  struct sockaddr_in *sin;

  if (prefix < 0 || prefix > MAX_PREFIX_V4) {
    errno = EINVAL;
    return -1;
  }
  memset(&req, 0, sizeof req);
  strlcpy(req.ifra_name, name, sizeof req.ifra_name);
  sin             = (struct sockaddr_in *)&req.ifra_addr;
  sin->sin_len    = sizeof *sin;
  sin->sin_family = AF_INET;
  if (inet_pton(AF_INET, addr, &sin->sin_addr) != 1) {
    errno = EINVAL;
    return -1;
  }
  sin             = (struct sockaddr_in *)&req.ifra_mask;
  sin->sin_len    = sizeof *sin;
  sin->sin_family = AF_INET;
  v4_mask(prefix, &sin->sin_addr);
  return ctl(SIOCAIFADDR, &req);
}

/* a queue length is Linux's: the BSDs size theirs themselves */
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
#ifdef SIOCSIFNAME
  struct ifreq ifr;
  char         buf[IFNAMSIZ];

  ifr_name(&ifr, name);
  strlcpy(buf, newname, sizeof buf);
  ifr.ifr_data = buf;
  return ctl(SIOCSIFNAME, &ifr);
#else
  (void)name;
  (void)newname;
  errno = ENOTSUP;
  return -1;
#endif
}

/* tun and tap devices are made and kept the BSD way (/dev/tun, ifconfig create): the Linux
 * persistence and owner calls have no counterpart */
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

/* a socket cannot be bound to a device here: the address it takes is the interface's */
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
  struct ifaddrs *all, *a;
  int             r = -1;

  (void)fd;
  if (n < 6) {
    errno = EINVAL;
    return -1;
  }
  if (getifaddrs(&all) < 0)
    return -1;
  errno = ENODEV;
  for (a = all; a; a = a->ifa_next) {
    struct sockaddr_dl *dl = (struct sockaddr_dl *)a->ifa_addr;

    if (a->ifa_addr && a->ifa_addr->sa_family == AF_LINK && !strcmp(a->ifa_name, name) &&
        dl->sdl_alen == 6) {
      memcpy(mac, LLADDR(dl), 6);
      r = 0;
      break;
    }
  }
  freeifaddrs(all);
  return r;
}

/* addresses, as the contract holds them */

static void
addr_from_sa(const struct sockaddr *sa, struct NetAddr *a)
{
  memset(a, 0, sizeof *a);
  if (!sa)
    return;
  if (sa->sa_family == AF_INET) {
    a->family = AF_INET;
    memcpy(a->b, &((const struct sockaddr_in *)sa)->sin_addr, 4);
  } else if (sa->sa_family == AF_INET6) {
    a->family = AF_INET6;
    memcpy(a->b, &((const struct sockaddr_in6 *)sa)->sin6_addr, 16);
    /* KAME keeps the zone of a link-local address in bytes 2 and 3 */
    if (a->b[0] == 0xfe && (a->b[1] & 0xc0) == 0x80)
      a->b[2] = a->b[3] = 0;
  }
}

/* the prefix length of a netmask sockaddr, which a routing message may cut short */
static int
mask_len(const struct sockaddr *sa, int family)
{
  struct sockaddr_storage st;
  const unsigned char    *p;
  size_t                  n = family == AF_INET6 ? 16 : 4, len = sa->sa_len, i;
  int                     bits = 0;

  memset(&st, 0, sizeof st);
  memcpy(&st, sa, len < sizeof st ? len : sizeof st);
  p = family == AF_INET6 ? (const unsigned char *)&((struct sockaddr_in6 *)&st)->sin6_addr
                         : (const unsigned char *)&((struct sockaddr_in *)&st)->sin_addr;
  for (i = 0; i < n; i++) {
    unsigned char c = p[i];

    for (; c & 0x80; c <<= 1)
      bits++;
    if (p[i] != 0xff)
      break;
  }
  return bits;
}

static size_t
sa_from_addr(const struct NetAddr *a, void *buf)
{
  if (a->family == AF_INET6) {
    struct sockaddr_in6 *s = buf;

    memset(s, 0, sizeof *s);
    s->sin6_len    = sizeof *s;
    s->sin6_family = AF_INET6;
    memcpy(&s->sin6_addr, a->b, 16);
    return sizeof *s;
  } else {
    struct sockaddr_in *s = buf;

    memset(s, 0, sizeof *s);
    s->sin_len    = sizeof *s;
    s->sin_family = AF_INET;
    memcpy(&s->sin_addr, a->b, 4);
    return sizeof *s;
  }
}

static void
sa_mask(int family, int prefix, void *buf)
{
  struct NetAddr m;
  int            i, max = family == AF_INET6 ? MAX_PREFIX_V6 : MAX_PREFIX_V4;

  memset(&m, 0, sizeof m);
  m.family = family;
  for (i = 0; i < prefix && i < max; i++)
    m.b[i / 8] |= 0x80 >> (i % 8);
  sa_from_addr(&m, buf);
}

static int
scope_of(const struct NetAddr *a)
{
  if (a->family == AF_INET) {
    if (a->b[0] == 127)
      return NET_SCOPE_HOST;
    if (a->b[0] == 169 && a->b[1] == 254)
      return NET_SCOPE_LINK;
    return NET_SCOPE_GLOBAL;
  }
  if (a->b[0] == 0xfe && (a->b[1] & 0xc0) == 0x80)
    return NET_SCOPE_LINK;
  {
    static const unsigned char loop[16] = { [15] = 1 };

    return memcmp(a->b, loop, 16) == 0 ? NET_SCOPE_HOST : NET_SCOPE_GLOBAL;
  }
}

int
net_get_interfaces(struct NetInterface **ifaces, int *count)
{
  struct ifaddrs      *all, *a;
  struct NetInterface *list = NULL, *it;
  int                  n = 0, i;

  if (getifaddrs(&all) < 0)
    return -1;
  for (a = all; a; a = a->ifa_next) {
    it = NULL;
    for (i = 0; i < n; i++)
      if (!strcmp(list[i].name, a->ifa_name))
        it = &list[i];
    if (!it) {
      struct NetInterface *grown = reallocarray(list, n + 1, sizeof *list);

      if (!grown) {
        free(list);
        freeifaddrs(all);
        return -1;
      }
      list = grown;
      it   = &list[n++];
      memset(it, 0, sizeof *it);
      strlcpy(it->name, a->ifa_name, sizeof it->name);
      it->flags = flags_from_bsd(a->ifa_flags);
    }
    if (!a->ifa_addr)
      continue;
    switch (a->ifa_addr->sa_family) {
      case AF_INET:
        memcpy(&it->ipv4_addr, a->ifa_addr, sizeof it->ipv4_addr);
        it->has_ipv4 = 1;
        if (a->ifa_netmask)
          memcpy(&it->ipv4_mask, a->ifa_netmask, sizeof it->ipv4_mask);
        if (a->ifa_broadaddr && (a->ifa_flags & IFF_BROADCAST))
          memcpy(&it->ipv4_brd, a->ifa_broadaddr, sizeof it->ipv4_brd);
        break;
      case AF_INET6:
        memcpy(&it->ipv6_addr, a->ifa_addr, sizeof it->ipv6_addr);
        it->has_ipv6 = 1;
        it->ipv6_scope = ((struct sockaddr_in6 *)a->ifa_addr)->sin6_scope_id;
        if (a->ifa_netmask)
          it->ipv6_prefix = mask_len(a->ifa_netmask, AF_INET6);
        break;
      case AF_LINK: {
        struct sockaddr_dl *dl = (struct sockaddr_dl *)a->ifa_addr;
        struct if_data     *d  = a->ifa_data;

        if (dl->sdl_alen == 6) {
          memcpy(it->mac, LLADDR(dl), 6);
          it->has_mac = 1;
        }
        if (d) {
          it->mtu    = d->ifi_mtu;
          it->metric = d->ifi_metric;
        }
        break;
      }
    }
  }
  freeifaddrs(all);
  *ifaces = list;
  *count  = n;
  return 0;
}

int
net_get_stats(const char *name, struct NetStats *st)
{
  struct ifaddrs *all, *a;
  int             r = -1;

  memset(st, 0, sizeof *st);
  if (getifaddrs(&all) < 0)
    return -1;
  errno = ENODEV;
  for (a = all; a; a = a->ifa_next) {
    struct if_data *d = a->ifa_data;

    if (!a->ifa_addr || a->ifa_addr->sa_family != AF_LINK || strcmp(a->ifa_name, name) || !d)
      continue;
    st->rx_bytes   = d->ifi_ibytes;
    st->rx_packets = d->ifi_ipackets;
    st->rx_errs    = d->ifi_ierrors;
    st->rx_drop    = d->ifi_iqdrops;
    st->tx_bytes   = d->ifi_obytes;
    st->tx_packets = d->ifi_opackets;
    st->tx_errs    = d->ifi_oerrors;
    r              = 0;
    break;
  }
  freeifaddrs(all);
  return r;
}

/* the links */

static const char *
lltype_of(int type)
{
  switch (type) {
    case IFT_ETHER:
    case IFT_BRIDGE:
    case IFT_L2VLAN:
      return "ether";
    case IFT_LOOP:
      return "loopback";
    default:
      return "none";
  }
}

int
net_link_each(int (*fn)(const struct NetLink *, void *), void *arg)
{
  struct ifaddrs *all, *a;
  int             r = 0;

  if (getifaddrs(&all) < 0)
    return -1;
  for (a = all; a && !r; a = a->ifa_next) {
    struct sockaddr_dl *dl = (struct sockaddr_dl *)a->ifa_addr;
    struct if_data     *d  = a->ifa_data;
    struct NetLink      l;

    if (!a->ifa_addr || a->ifa_addr->sa_family != AF_LINK)
      continue;
    memset(&l, 0, sizeof l);
    l.index = dl->sdl_index;
    strlcpy(l.name, a->ifa_name, sizeof l.name);
    l.flags = flags_from_bsd(a->ifa_flags);
    l.link  = -1;
    l.state = NET_STATE_UNKNOWN;
    if (d) {
      l.mtu = d->ifi_mtu;
      strlcpy(l.lltype, lltype_of(d->ifi_type), sizeof l.lltype);
      if (!(a->ifa_flags & IFF_UP))
        l.state = NET_STATE_DOWN;
      else if (d->ifi_link_state == LINK_STATE_UP)
        l.state = NET_STATE_UP;
      else if (d->ifi_link_state == LINK_STATE_DOWN)
        l.state = NET_STATE_LOWERLAYERDOWN;
      if (d->ifi_type == IFT_BRIDGE)
        strlcpy(l.kind, "bridge", sizeof l.kind);
      else if (d->ifi_type == IFT_L2VLAN)
        strlcpy(l.kind, "vlan", sizeof l.kind);
    }
    if ((a->ifa_flags & IFF_UP) && (a->ifa_flags & IFF_RUNNING))
      l.flags |= NET_IF_LOWER_UP;
    if (dl->sdl_alen == 6) {
      memcpy(l.mac, LLADDR(dl), 6);
      l.has_mac = 1;
      if (a->ifa_flags & IFF_BROADCAST) {
        memset(l.brd, 0xff, 6);
        l.has_brd = 1;
      }
    }
#ifdef SIOCGETVLAN
    if (d && d->ifi_type == IFT_L2VLAN) {
      struct ifreq   ifr;
      struct vlanreq vr;

      memset(&vr, 0, sizeof vr);
      ifr_name(&ifr, a->ifa_name);
      ifr.ifr_data = (void *)&vr;
      if (ctl(SIOCGETVLAN, &ifr) == 0 && vr.vlr_parent[0])
        l.link = if_nametoindex(vr.vlr_parent);
    }
#endif
    r = fn(&l, arg);
  }
  freeifaddrs(all);
  return r;
}

/* made as the kind's own name, then given the name asked for. the kinds Linux has that are
 * called otherwise here are the first two */
static const struct {
  const char *linux_kind;
  const char *bsd_kind;
} kinds[] = {
  { "dummy", "disc" },
  { "wireguard", "wg" },
};

int
net_link_add(const char *name, const char *kind, int under, int id)
{
  struct ifreq ifr;
  size_t       i;
  char         made[IFNAMSIZ];

  for (i = 0; i < sizeof kinds / sizeof *kinds; i++)
    if (!strcmp(kind, kinds[i].linux_kind))
      kind = kinds[i].bsd_kind;
  if (!strcmp(kind, "vrf")) {
    errno = ENOTSUP;
    return -1;
  }
  ifr_name(&ifr, kind);
  if (ctl(IF_CREATE, &ifr) < 0)
    return -1;
  strlcpy(made, ifr.ifr_name, sizeof made);
#ifdef SIOCSETVLAN
  if (!strcmp(kind, "vlan")) {
    struct vlanreq vr;
    char           parent[IFNAMSIZ];

    memset(&vr, 0, sizeof vr);
    if (!under || !if_indextoname(under, parent)) {
      net_link_del(made);
      errno = EINVAL;
      return -1;
    }
    strlcpy(vr.vlr_parent, parent, sizeof vr.vlr_parent);
    vr.vlr_tag = id;
    ifr_name(&ifr, made);
    ifr.ifr_data = (void *)&vr;
    if (ctl(SIOCSETVLAN, &ifr) < 0) {
      int e = errno;

      net_link_del(made);
      errno = e;
      return -1;
    }
  }
#else
  (void)under;
  (void)id;
#endif
  if (strcmp(made, name) && net_set_name(made, name) < 0) {
    int e = errno;

    net_link_del(made);
    errno = e;
    return -1;
  }
  return 0;
}

int
net_link_del(const char *name)
{
  struct ifreq ifr;

  ifr_name(&ifr, name);
  return ctl(SIOCIFDESTROY, &ifr);
}

#ifdef BRDGADD
static int
bridge_cmd(const char *bridge, unsigned long cmd, const char *member)
{
  struct ifdrv  drv;
  struct ifbreq req;

  memset(&drv, 0, sizeof drv);
  memset(&req, 0, sizeof req);
  strlcpy(drv.ifd_name, bridge, sizeof drv.ifd_name);
  strlcpy(req.ifbr_ifsname, member, sizeof req.ifbr_ifsname);
  drv.ifd_cmd  = cmd;
  drv.ifd_len  = sizeof req;
  drv.ifd_data = &req;
  return ctl(SIOCSDRVSPEC, &drv);
}

struct bridge_leave {
  const char *member;
  int         done;
};

static int
bridge_try_leave(const struct NetLink *l, void *arg)
{
  struct bridge_leave *b = arg;

  if (!strcmp(l->kind, "bridge") && bridge_cmd(l->name, BRDGDEL, b->member) == 0)
    b->done = 1;
  return 0;
}
#endif

/* an empty master leaves whatever bridge holds the link */
int
net_link_set_master(const char *name, const char *master)
{
#ifdef BRDGADD
  if (master[0])
    return bridge_cmd(master, BRDGADD, name);
  {
    struct bridge_leave b = { name, 0 };

    if (net_link_each(bridge_try_leave, &b) < 0)
      return -1;
    if (!b.done) {
      errno = ENOENT;
      return -1;
    }
    return 0;
  }
#else
  (void)name;
  (void)master;
  errno = ENOTSUP;
  return -1;
#endif
}

/* addresses */

int
net_addr_each(int family, int (*fn)(const struct NetAddrEntry *, void *), void *arg)
{
  struct ifaddrs *all, *a;
  int             r = 0;

  if (getifaddrs(&all) < 0)
    return -1;
  for (a = all; a && !r; a = a->ifa_next) {
    struct NetAddrEntry e;
    int                 fam;

    if (!a->ifa_addr)
      continue;
    fam = a->ifa_addr->sa_family;
    if ((fam != AF_INET && fam != AF_INET6) || (family != AF_UNSPEC && family != fam))
      continue;
    memset(&e, 0, sizeof e);
    e.family = fam;
    e.index  = if_nametoindex(a->ifa_name);
    e.flags  = NET_ADDR_F_PERMANENT;
    addr_from_sa(a->ifa_addr, &e.local);
    e.prefix = a->ifa_netmask ? mask_len(a->ifa_netmask, fam) : (fam == AF_INET6 ? MAX_PREFIX_V6 : MAX_PREFIX_V4);
    e.scope  = scope_of(&e.local);
    if (a->ifa_broadaddr && (a->ifa_flags & IFF_BROADCAST))
      addr_from_sa(a->ifa_broadaddr, &e.brd);
    if (a->ifa_dstaddr && (a->ifa_flags & IFF_POINTOPOINT))
      addr_from_sa(a->ifa_dstaddr, &e.peer);
    r = fn(&e, arg);
  }
  freeifaddrs(all);
  return r;
}

static int
addr_v4(enum NetChange op, const struct NetAddrEntry *e, const char *name)
{
  struct ifaliasreq req;

  memset(&req, 0, sizeof req);
  strlcpy(req.ifra_name, name, sizeof req.ifra_name);
  sa_from_addr(&e->local, &req.ifra_addr);
  if (op == NET_CHANGE_DEL) {
    struct ifreq ifr;

    ifr_name(&ifr, name);
    memcpy(&ifr.ifr_addr, &req.ifra_addr, sizeof(struct sockaddr_in));
    return ctl(SIOCDIFADDR, &ifr);
  }
  sa_mask(AF_INET, e->prefix, &req.ifra_mask);
  if (e->peer.family)
    sa_from_addr(&e->peer, &req.ifra_broadaddr);
  else if (e->brd.family)
    sa_from_addr(&e->brd, &req.ifra_broadaddr);
  else if (e->brd_auto >= 0 && e->prefix < MAX_PREFIX_V4 - 1) {
    struct NetAddr b = e->local;
    int            i;

    for (i = e->prefix; i < MAX_PREFIX_V4; i++)
      b.b[i / 8] |= 0x80 >> (i % 8);
    sa_from_addr(&b, &req.ifra_broadaddr);
  }
  return ctl(SIOCAIFADDR, &req);
}

static int
addr_v6(enum NetChange op, const struct NetAddrEntry *e, const char *name)
{
#if defined(__FreeBSD__)
  struct in6_aliasreq req;

  memset(&req, 0, sizeof req);
  strlcpy(req.ifra_name, name, sizeof req.ifra_name);
  sa_from_addr(&e->local, &req.ifra_addr);
  if (op == NET_CHANGE_DEL)
    return ctl6(SIOCDIFADDR_IN6, &req);
  sa_mask(AF_INET6, e->prefix, &req.ifra_prefixmask);
  req.ifra_lifetime.ia6t_vltime = req.ifra_lifetime.ia6t_pltime = NET_FOREVER;
  return ctl6(SIOCAIFADDR_IN6, &req);
#else
  (void)op;
  (void)e;
  (void)name;
  errno = ENOTSUP;
  return -1;
#endif
}

int
net_addr_change(enum NetChange op, const struct NetAddrEntry *e)
{
  char name[IFNAMSIZ];

  if (!if_indextoname(e->index, name))
    return -1;
  return e->local.family == AF_INET6 ? addr_v6(op, e, name) : addr_v4(op, e, name);
}

/* routes: the routing socket holds the table. a FIB number is the Linux table, where there are
 * several (FreeBSD); the main table is FIB 0 */

#define TABLE_MAIN 254

static int
fib_of(int table)
{
  return table == TABLE_MAIN || table < 0 ? 0 : table;
}

struct rt_walk {
  char  *buf;
  size_t len;
};

#define RTM_ALIGN(n) ((n) ? (1 + (((n) - 1) | (sizeof(long) - 1))) : sizeof(long))

/* the sockaddrs after an rt_msghdr, by RTAX slot */
static void
rtm_addrs(const struct rt_msghdr *rtm, const struct sockaddr *sa[RTAX_MAX])
{
  const char *p   = (const char *)(rtm + 1);
  int         i;

  memset(sa, 0, RTAX_MAX * sizeof *sa);
  for (i = 0; i < RTAX_MAX; i++) {
    if (!(rtm->rtm_addrs & (1 << i)))
      continue;
    sa[i] = (const struct sockaddr *)p;
    p += RTM_ALIGN(sa[i]->sa_len);
  }
}

static int
index_is_loopback(int index)
{
  char         name[IFNAMSIZ];
  unsigned int flags;

  return if_indextoname(index, name) && flags_get(name, &flags) == 0 && (flags & NET_IF_LOOPBACK);
}

/* false for entries that are not routes a user adds: ARP and neighbour entries */
static int
rtm_to_spec(const struct rt_msghdr *rtm, struct NetRouteSpec *r, int answer)
{
  const struct sockaddr *sa[RTAX_MAX];
  int                    fam;

  rtm_addrs(rtm, sa);
  if (!sa[RTAX_DST] || (rtm->rtm_flags & RTF_NOT_A_ROUTE))
    return 0;
  /* the route to an address of this machine: a host route out of a loopback link. Linux keeps those
   * in its local table */
  if ((rtm->rtm_flags & RTF_HOST) && !(rtm->rtm_flags & (RTF_BLACKHOLE | RTF_REJECT)) &&
      sa[RTAX_GATEWAY] && sa[RTAX_GATEWAY]->sa_family == AF_LINK && index_is_loopback(rtm->rtm_index))
    return 0;
  fam = sa[RTAX_DST]->sa_family;
  if (fam != AF_INET && fam != AF_INET6)
    return 0;
  memset(r, 0, sizeof *r);
  r->family = fam;
  r->metric = r->mtu = r->proto = -1;
  r->table  = TABLE_MAIN;
  r->type   = 1;
  addr_from_sa(sa[RTAX_DST], &r->dst);
  r->prefix = (rtm->rtm_flags & RTF_HOST) ? (fam == AF_INET6 ? MAX_PREFIX_V6 : MAX_PREFIX_V4)
              : sa[RTAX_NETMASK]        ? mask_len(sa[RTAX_NETMASK], fam)
                                        : 0;
  if (rtm->rtm_flags & RTF_BLACKHOLE)
    r->type = 6;
  else if (rtm->rtm_flags & RTF_REJECT)
    r->type = 7;
  /* a route that drops holds the loopback as its gateway: that is not a way out */
  if (r->type == 1 && sa[RTAX_GATEWAY] && (sa[RTAX_GATEWAY]->sa_family == fam))
    addr_from_sa(sa[RTAX_GATEWAY], &r->gw);
  /* the interface address is the source only when the system picked it for a lookup */
  if (answer && sa[RTAX_IFA])
    addr_from_sa(sa[RTAX_IFA], &r->src);
  if (rtm->rtm_index)
    if_indextoname(rtm->rtm_index, r->dev);
  r->scope = r->gw.family ? NET_SCOPE_GLOBAL : NET_SCOPE_LINK;
  if (rtm->rtm_rmx.rmx_mtu)
    r->mtu = rtm->rtm_rmx.rmx_mtu;
  return 1;
}

int
net_route_each(int family, int table, int (*fn)(const struct NetRouteSpec *, void *), void *arg)
{
  int    mib[7] = { CTL_NET, PF_ROUTE, 0, family == AF_UNSPEC ? 0 : family, NET_RT_DUMP, 0, 0 };
  size_t len = 0;
  char  *buf, *p;
  int    r = 0;

#ifdef __FreeBSD__
  mib[5] = fib_of(table);
#else
  if (fib_of(table) != 0) {
    errno = ENOTSUP;
    return -1;
  }
#endif
  if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0)
    return -1;
  buf = malloc(len ? len : 1);
  if (!buf)
    return -1;
  if (sysctl(mib, 6, buf, &len, NULL, 0) < 0) {
    int e = errno;

    free(buf);
    errno = e;
    return -1;
  }
  for (p = buf; p < buf + len && !r;) {
    const struct rt_msghdr *rtm = (const struct rt_msghdr *)p;
    struct NetRouteSpec     s;

    if (rtm->rtm_msglen == 0)
      break;
    p += rtm->rtm_msglen;
    if (!rtm_to_spec(rtm, &s, 0))
      continue;
    s.table = table < 0 ? TABLE_MAIN : table;
    r       = fn(&s, arg);
  }
  free(buf);
  return r;
}

/* one request on the routing socket, and its answer when read is given */
static int
route_talk(int fib, struct rt_msghdr *msg, size_t len, size_t cap, int want_reply)
{
  static int seq;
  int        s = socket(PF_ROUTE, SOCK_RAW, AF_UNSPEC), r = -1, e;
  pid_t      pid = getpid();
  ssize_t    n;

  if (s < 0)
    return -1;
#ifdef SO_SETFIB
  if (setsockopt(s, SOL_SOCKET, SO_SETFIB, &fib, sizeof fib) < 0)
    goto out;
#else
  if (fib != 0) {
    errno = ENOTSUP;
    goto out;
  }
#endif
  msg->rtm_version = RTM_VERSION;
  msg->rtm_seq     = ++seq;
  msg->rtm_msglen  = len;
  if (write(s, msg, len) < 0)
    goto out;
  if (!want_reply) {
    r = 0;
    goto out;
  }
  do {
    n = read(s, msg, cap);
  } while (n > 0 && (msg->rtm_seq != seq || msg->rtm_pid != pid));
  if (n < 0)
    goto out;
  if (msg->rtm_errno) {
    errno = msg->rtm_errno;
    goto out;
  }
  r = 0;
out:
  e = errno;
  close(s);
  errno = e;
  return r;
}

static char *
put_sa(char *p, const void *sa)
{
  size_t n = ((const struct sockaddr *)sa)->sa_len;

  memcpy(p, sa, n);
  return p + RTM_ALIGN(n);
}

int
net_route_change(enum NetChange op, const struct NetRouteSpec *r)
{
  union {
    struct rt_msghdr h;
    char             raw[ROUTE_BUF];
  } m;
  struct sockaddr_storage st;
  struct sockaddr_dl      dl;
  char                   *p;
  int                     family = r->dst.family ? r->dst.family : r->family, prefix = r->prefix;
  int                     host = family == AF_INET6 ? MAX_PREFIX_V6 : MAX_PREFIX_V4;
  int                     index = r->dev[0] ? (int)if_nametoindex(r->dev) : 0;
  int                     type;

  if (r->dev[0] && !index) {
    errno = ENODEV;
    return -1;
  }
  if (r->metric >= 0 || r->proto >= 0) {
    errno = ENOTSUP;
    return -1;
  }
  if (prefix < 0)
    prefix = host;
  memset(&m, 0, sizeof m);
  m.h.rtm_type  = op == NET_CHANGE_DEL ? RTM_DELETE : RTM_ADD;
  m.h.rtm_flags = RTF_UP | RTF_STATIC;
  m.h.rtm_pid   = getpid();
  m.h.rtm_index = index;
  if (prefix == host)
    m.h.rtm_flags |= RTF_HOST;
  if (r->gw.family)
    m.h.rtm_flags |= RTF_GATEWAY;
  type = r->type > 0 ? r->type : 1;
  if (type == 6)
    m.h.rtm_flags |= RTF_BLACKHOLE;
  else if (type == 7)
    m.h.rtm_flags |= RTF_REJECT;
  if (r->mtu >= 0) {
    m.h.rtm_rmx.rmx_mtu = r->mtu;
    m.h.rtm_inits |= RTV_MTU;
  }
  p = m.raw + sizeof m.h;
  sa_from_addr(&r->dst, &st);
  p = put_sa(p, &st);
  m.h.rtm_addrs |= RTA_DST;
  if (r->gw.family) {
    sa_from_addr(&r->gw, &st);
    p = put_sa(p, &st);
    m.h.rtm_addrs |= RTA_GATEWAY;
  } else if (type != 6 && type != 7) {
    /* no gateway: the link itself, by its index */
    if (!index) {
      errno = EINVAL;
      return -1;
    }
    memset(&dl, 0, sizeof dl);
    dl.sdl_len    = sizeof dl;
    dl.sdl_family = AF_LINK;
    dl.sdl_index  = index;
    p             = put_sa(p, &dl);
    m.h.rtm_addrs |= RTA_GATEWAY;
  } else {
    /* a route that drops packets needs a gateway to hold: the loopback */
    struct NetAddr lo;

    memset(&lo, 0, sizeof lo);
    lo.family = family;
    lo.b[family == AF_INET6 ? 15 : 0] = family == AF_INET6 ? 1 : 127;
    if (family == AF_INET)
      lo.b[3] = 1;
    sa_from_addr(&lo, &st);
    p = put_sa(p, &st);
    m.h.rtm_addrs |= RTA_GATEWAY;
  }
  if (prefix != host) {
    sa_mask(family, prefix, &st);
    p = put_sa(p, &st);
    m.h.rtm_addrs |= RTA_NETMASK;
  }
  if (r->src.family) {
    sa_from_addr(&r->src, &st);
    p = put_sa(p, &st);
    m.h.rtm_addrs |= RTA_IFA;
  }
  if (op == NET_CHANGE_REPLACE) {
    m.h.rtm_type = RTM_DELETE;
    if (route_talk(fib_of(r->table), &m.h, p - m.raw, sizeof m, 1) < 0 && errno != ESRCH)
      return -1;
    m.h.rtm_type = RTM_ADD;
    m.h.rtm_errno = 0;
  }
  return route_talk(fib_of(r->table), &m.h, p - m.raw, sizeof m, 1);
}

int
net_route_get(const struct NetAddr *to, struct NetRouteSpec *out)
{
  union {
    struct rt_msghdr h;
    char             raw[ROUTE_BUF];
  } m;
  struct sockaddr_storage st;
  char                   *p;

  memset(&m, 0, sizeof m);
  m.h.rtm_type  = RTM_GET;
  m.h.rtm_flags = RTF_UP | RTF_HOST | RTF_GATEWAY;
  m.h.rtm_pid   = getpid();
  m.h.rtm_addrs = RTA_DST | RTA_IFP;
  p = m.raw + sizeof m.h;
  sa_from_addr(to, &st);
  p = put_sa(p, &st);
  {
    struct sockaddr_dl dl;

    memset(&dl, 0, sizeof dl);
    dl.sdl_len    = sizeof dl;
    dl.sdl_family = AF_LINK;
    p = put_sa(p, &dl);
  }
  if (route_talk(0, &m.h, p - m.raw, sizeof m, 1) < 0)
    return -1;
  if (!rtm_to_spec(&m.h, out, 1)) {
    errno = ESRCH;
    return -1;
  }
  out->dst    = *to;
  out->prefix = to->family == AF_INET6 ? MAX_PREFIX_V6 : MAX_PREFIX_V4;
  return 0;
}

/* policy rules are Linux's: a BSD picks a table with setfib(1) and has no rule list to show */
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

int
net_set_lease(const char *name, const unsigned char client[4], const unsigned char mask[4], const unsigned char router[4])
{
  struct NetAddrEntry e;
  struct NetRouteSpec r;
  int                 i, prefix = 0;

  for (i = 0; i < 32; i++)
    if (mask[i / 8] & (0x80 >> (i % 8)))
      prefix++;
  memset(&e, 0, sizeof e);
  e.family = e.local.family = AF_INET;
  e.index  = if_nametoindex(name);
  e.prefix = prefix;
  e.brd_auto = 1;
  e.scope  = -1;
  memcpy(e.local.b, client, 4);
  if (!e.index || net_addr_change(NET_CHANGE_REPLACE, &e) < 0)
    return -1;
  memset(&r, 0, sizeof r);
  r.family = r.gw.family = r.dst.family = AF_INET;
  r.prefix = 0;
  r.metric = r.mtu = r.proto = -1;
  r.table  = TABLE_MAIN;
  r.type   = 1;
  memcpy(r.gw.b, router, 4);
  strlcpy(r.dev, name, sizeof r.dev);
  return net_route_change(NET_CHANGE_REPLACE, &r);
}
#endif
