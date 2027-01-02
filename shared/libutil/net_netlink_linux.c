#include "../source.h"
#include "../net.h"
#include "../util.h"
#include "../aruu_paths.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/fib_rules.h>
#include <linux/if_addr.h>
#include <linux/if_link.h>
#include <linux/if_tun.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

/* rtnetlink for ip(8): one socket and one request each call, so nothing is held between calls.
 * a dump is read as it arrives and handed to the caller's function, which returns 0 to go on,
 * 1 to stop, -1 for an error (errno set) */

#define REQ_BODY      1024
#define REPLY_MAX     32768
#define FRA_MAX_KNOWN FRA_MAX
/* the link types of linux/if_arp.h, which clashes with net/if.h on some libcs */
#define ARPHRD_ETHER              1
#define ARPHRD_SLIP               256
#define ARPHRD_PPP                512
#define ARPHRD_TUNNEL             768
#define ARPHRD_TUNNEL6            769
#define ARPHRD_LOOPBACK           772
#define ARPHRD_SIT                776
#define ARPHRD_IPGRE              778
#define ARPHRD_INFINIBAND         32
#define ARPHRD_IEEE80211          801
#define ARPHRD_IEEE80211_RADIOTAP 803
#define ARPHRD_IEEE802154         804
#define ARPHRD_VOID               0xFFFF
#define ARPHRD_NONE               0xFFFE
#ifndef IFF_LOWER_UP
#define IFF_LOWER_UP 0x10000
#endif
#define TABLE_MAIN   ((int)RT_TABLE_MAIN)
#define TABLE_UNSPEC ((int)RT_TABLE_UNSPEC)

struct request {
  struct nlmsghdr head;
  char            body[REQ_BODY];
};

typedef int (*message_fn)(const struct nlmsghdr *, void *);

static void
request_init(struct request *r, int type, int flags, size_t payload)
{
  memset(r, 0, sizeof *r);
  r->head.nlmsg_len   = NLMSG_LENGTH(payload);
  r->head.nlmsg_type  = type;
  r->head.nlmsg_flags = NLM_F_REQUEST | flags;
  r->head.nlmsg_seq   = 1;
}

static int
attr_put(struct request *r, int type, const void *data, size_t n)
{
  size_t         at   = NLMSG_ALIGN(r->head.nlmsg_len);
  size_t         need = RTA_LENGTH(n);
  struct rtattr *a;

  if (at + RTA_ALIGN(need) > sizeof *r) {
    errno = EMSGSIZE;
    return -1;
  }
  a           = (struct rtattr *)((char *)r + at);
  a->rta_type = type;
  a->rta_len  = need;
  if (n)
    memcpy(RTA_DATA(a), data, n);
  r->head.nlmsg_len = at + RTA_ALIGN(need);
  return 0;
}

static int
attr_u32(struct request *r, int type, uint32_t v)
{
  return attr_put(r, type, &v, sizeof v);
}

static int
attr_str(struct request *r, int type, const char *s)
{
  return attr_put(r, type, s, strlen(s) + 1);
}

/* an attribute that holds others: the offset to close it with */
static long
nest_begin(struct request *r, int type)
{
  long at = (long)NLMSG_ALIGN(r->head.nlmsg_len);

  if (attr_put(r, type, NULL, 0) < 0)
    return -1;
  return at;
}

static void
nest_end(struct request *r, long at)
{
  ((struct rtattr *)((char *)r + at))->rta_len = r->head.nlmsg_len - at;
}

static void
attrs_parse(struct rtattr **tb, int max, struct rtattr *a, int len)
{
  memset(tb, 0, sizeof *tb * (max + 1));
  for (; RTA_OK(a, len); a = RTA_NEXT(a, len)) {
    int t = a->rta_type & ~NLA_F_NESTED;

    if (t <= max && !tb[t])
      tb[t] = a;
  }
}

/* send the request and read until its answer: the acknowledgement, or the end of a dump */
static int
exchange(struct request *r, message_fn fn, void *arg)
{
  struct sockaddr_nl peer = {.nl_family = AF_NETLINK};
  uint32_t           reply[REPLY_MAX / sizeof(uint32_t)];
  int                fd, rc = 0, done = 0, saved;

  fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
  if (fd < 0)
    return -1;
  if (sendto(fd, r, r->head.nlmsg_len, 0, (struct sockaddr *)&peer, sizeof peer) < 0) {
    saved = errno;
    close(fd);
    errno = saved;
    return -1;
  }
  while (!done) {
    ssize_t          n = recv(fd, reply, sizeof reply, 0);
    struct nlmsghdr *h;

    if (n < 0) {
      if (errno == EINTR)
        continue;
      rc = -1;
      break;
    }
    for (h = (struct nlmsghdr *)reply; NLMSG_OK(h, (size_t)n) && !done; h = NLMSG_NEXT(h, n)) {
      if (h->nlmsg_seq != r->head.nlmsg_seq)
        continue;
      if (h->nlmsg_type == NLMSG_DONE) {
        done = 1;
      } else if (h->nlmsg_type == NLMSG_ERROR) {
        struct nlmsgerr *e = NLMSG_DATA(h);

        if (h->nlmsg_len < NLMSG_LENGTH(sizeof *e)) {
          errno = EBADMSG;
          rc    = -1;
        } else if (e->error) {
          errno = -e->error;
          rc    = -1;
        }
        done = 1;
      } else if (fn) {
        int v = fn(h, arg);

        if (v) {
          rc   = v < 0 ? -1 : 0;
          done = 1;
        }
      }
    }
  }
  saved = errno;
  close(fd);
  errno = saved;
  return rc;
}

static int
addr_bits(int family)
{
  return family == AF_INET ? 32 : 128;
}

static void
addr_from(struct NetAddr *a, int family, const struct rtattr *attr)
{
  memset(a, 0, sizeof *a);
  if (!attr)
    return;
  a->family = family;
  memcpy(a->b, RTA_DATA(attr), RTA_PAYLOAD(attr) < NET_ADDR_MAX ? RTA_PAYLOAD(attr) : NET_ADDR_MAX);
}

static int
index_of(const char *dev)
{
  int i = if_nametoindex(dev);

  if (!i)
    errno = ENODEV;
  return i;
}

static const char *
name_of(int index, char *buf)
{
  buf[0] = '\0';
  if (index)
    if_indextoname(index, buf);
  return buf;
}

/* links */

/* tun and tap are not made over netlink: the clone device is opened and attached to the name, which
 * makes the device when there is none of it, and is told what to keep */
static int
tun_set(const char *name, int tap, unsigned long request, unsigned long argument)
{
  struct ifreq ifr;
  int          fd, r, e;

  if ((fd = open(ARUU_PATH_DEVTUN, O_RDWR)) < 0)
    return -1;
  memset(&ifr, 0, sizeof(ifr));
  ifr.ifr_flags = (tap ? IFF_TAP : IFF_TUN) | IFF_NO_PI;
  strlcpy(ifr.ifr_name, name, sizeof(ifr.ifr_name));
  r = ioctl(fd, TUNSETIFF, (void *)&ifr);
  if (r >= 0)
    r = ioctl(fd, request, (void *)argument);
  e = errno;
  close(fd);
  errno = e;
  return r < 0 ? -1 : 0;
}

int
net_link_set_owner(const char *name, uid_t uid)
{
  int r;

  if (!if_nametoindex(name))
    return -1;
  /* the type is said on attaching, and the wrong one is refused as a link that is neither is */
  if ((r = tun_set(name, 0, TUNSETOWNER, uid)) < 0 && errno == EINVAL)
    r = tun_set(name, 1, TUNSETOWNER, uid);
  if (r < 0 && errno == EINVAL)
    errno = ENOTSUP;
  return r;
}

/* a vlan is made over a link with its id; a vrf with the table it holds in id */
int
net_link_add(const char *name, const char *kind, int link, int id)
{
  struct request r;
  long           info, data;
  int            vlan = strcmp(kind, "vlan") == 0, vrf = strcmp(kind, "vrf") == 0;

  if (strlen(name) >= NET_IFNAME_MAX) {
    errno = ENAMETOOLONG;
    return -1;
  }
  if (!strcmp(kind, "tun") || !strcmp(kind, "tap")) {
    if (if_nametoindex(name)) {
      errno = EEXIST;
      return -1;
    }
    return tun_set(name, kind[1] == 'a', TUNSETPERSIST, 1);
  }
  request_init(&r, RTM_NEWLINK, NLM_F_ACK | NLM_F_CREATE | NLM_F_EXCL, sizeof(struct ifinfomsg));
  if (attr_str(&r, IFLA_IFNAME, name) < 0 || (link && attr_u32(&r, IFLA_LINK, link) < 0)
      || (info = nest_begin(&r, IFLA_LINKINFO)) < 0 || attr_str(&r, IFLA_INFO_KIND, kind) < 0)
    return -1;
  if (vlan || vrf) {
    if ((data = nest_begin(&r, IFLA_INFO_DATA)) < 0
        || attr_u32(&r, vlan ? IFLA_VLAN_ID : IFLA_VRF_TABLE, id) < 0)
      return -1;
    nest_end(&r, data);
  }
  nest_end(&r, info);
  return exchange(&r, NULL, NULL);
}

int
net_link_del(const char *name)
{
  struct request r;

  request_init(&r, RTM_DELLINK, NLM_F_ACK, sizeof(struct ifinfomsg));
  if (attr_str(&r, IFLA_IFNAME, name) < 0)
    return -1;
  return exchange(&r, NULL, NULL);
}

/* master "" frees the link from its bridge */
int
net_link_set_master(const char *name, const char *master)
{
  struct request r;
  int            index = master[0] ? index_of(master) : 0;

  if (master[0] && !index)
    return -1;
  request_init(&r, RTM_NEWLINK, NLM_F_ACK, sizeof(struct ifinfomsg));
  if (attr_str(&r, IFLA_IFNAME, name) < 0 || attr_u32(&r, IFLA_MASTER, index) < 0)
    return -1;
  return exchange(&r, NULL, NULL);
}

static unsigned int
flags_from_kernel(unsigned int f)
{
  static const struct {
    unsigned int kernel, net;
  } map[] = {
      {IFF_UP, NET_IF_UP},
      {IFF_BROADCAST, NET_IF_BROADCAST},
      {IFF_DEBUG, NET_IF_DEBUG},
      {IFF_LOOPBACK, NET_IF_LOOPBACK},
      {IFF_POINTOPOINT, NET_IF_POINTOPOINT},
      {IFF_RUNNING, NET_IF_RUNNING},
      {IFF_NOARP, NET_IF_NOARP},
      {IFF_PROMISC, NET_IF_PROMISC},
      {IFF_ALLMULTI, NET_IF_ALLMULTI},
      {IFF_MULTICAST, NET_IF_MULTICAST},
      {IFF_LOWER_UP, NET_IF_LOWER_UP},
  };
  unsigned int out = 0;
  size_t       i;

  for (i = 0; i < sizeof map / sizeof *map; i++)
    if (f & map[i].kernel)
      out |= map[i].net;
  return out;
}

/* the names ip prints after link/ for the types a person meets; any other is its number */
static void
lltype_name(int type, char *out)
{
  static const struct {
    int         type;
    const char *name;
  } names[] = {
      {ARPHRD_ETHER, "ether"},
      {ARPHRD_LOOPBACK, "loopback"},
      {ARPHRD_NONE, "none"},
      {ARPHRD_PPP, "ppp"},
      {ARPHRD_TUNNEL, "ipip"},
      {ARPHRD_TUNNEL6, "tunnel6"},
      {ARPHRD_SIT, "sit"},
      {ARPHRD_IPGRE, "gre"},
      {ARPHRD_IEEE80211, "ieee802.11"},
      {ARPHRD_IEEE80211_RADIOTAP, "ieee802.11/radiotap"},
      {ARPHRD_VOID, "void"},
      {ARPHRD_INFINIBAND, "infiniband"},
      {ARPHRD_SLIP, "slip"},
      {ARPHRD_IEEE802154, "ieee802.15.4"},
  };
  size_t i;

  for (i = 0; i < sizeof names / sizeof *names; i++) {
    if (names[i].type == type) {
      strlcpy(out, names[i].name, NET_LLTYPE_MAX);
      return;
    }
  }
  snprintf(out, NET_LLTYPE_MAX, "[%d]", type);
}

struct link_each {
  int (*fn)(const struct NetLink *, void *);
  void *arg;
};

static int
link_message(const struct nlmsghdr *h, void *arg)
{
  struct link_each *e = arg;
  struct ifinfomsg *m = NLMSG_DATA(h);
  struct rtattr    *tb[IFLA_MAX + 1], *li[IFLA_INFO_MAX + 1];
  struct NetLink    l;

  if (h->nlmsg_type != RTM_NEWLINK)
    return 0;
  attrs_parse(tb, IFLA_MAX, IFLA_RTA(m), IFLA_PAYLOAD(h));
  memset(&l, 0, sizeof l);
  l.index = m->ifi_index;
  l.flags = flags_from_kernel(m->ifi_flags);
  lltype_name(m->ifi_type, l.lltype);
  l.link = -1;
  if (tb[IFLA_IFNAME])
    strlcpy(l.name, RTA_DATA(tb[IFLA_IFNAME]), sizeof l.name);
  if (tb[IFLA_MTU])
    l.mtu = *(uint32_t *)RTA_DATA(tb[IFLA_MTU]);
  if (tb[IFLA_TXQLEN])
    l.qlen = *(uint32_t *)RTA_DATA(tb[IFLA_TXQLEN]);
  if (tb[IFLA_MASTER])
    l.master = *(uint32_t *)RTA_DATA(tb[IFLA_MASTER]);
  if (tb[IFLA_LINK])
    l.link = *(int32_t *)RTA_DATA(tb[IFLA_LINK]);
  if (tb[IFLA_QDISC])
    strlcpy(l.qdisc, RTA_DATA(tb[IFLA_QDISC]), sizeof l.qdisc);
  if (tb[IFLA_OPERSTATE])
    l.state = *(uint8_t *)RTA_DATA(tb[IFLA_OPERSTATE]);
  if (tb[IFLA_ADDRESS] && RTA_PAYLOAD(tb[IFLA_ADDRESS]) == 6) {
    memcpy(l.mac, RTA_DATA(tb[IFLA_ADDRESS]), 6);
    l.has_mac = 1;
  }
  if (tb[IFLA_BROADCAST] && RTA_PAYLOAD(tb[IFLA_BROADCAST]) == 6) {
    memcpy(l.brd, RTA_DATA(tb[IFLA_BROADCAST]), 6);
    l.has_brd = 1;
  }
  if (tb[IFLA_LINKINFO]) {
    attrs_parse(li, IFLA_INFO_MAX, RTA_DATA(tb[IFLA_LINKINFO]), RTA_PAYLOAD(tb[IFLA_LINKINFO]));
    if (li[IFLA_INFO_KIND])
      strlcpy(l.kind, RTA_DATA(li[IFLA_INFO_KIND]), sizeof l.kind);
  }
  return e->fn(&l, e->arg);
}

int
net_link_each(int (*fn)(const struct NetLink *, void *), void *arg)
{
  struct request   r;
  struct link_each e = {fn, arg};

  request_init(&r, RTM_GETLINK, NLM_F_DUMP, sizeof(struct ifinfomsg));
  return exchange(&r, link_message, &e);
}

/* addresses */

struct addr_each {
  int (*fn)(const struct NetAddrEntry *, void *);
  void *arg;
};

static int
addr_message(const struct nlmsghdr *h, void *arg)
{
  struct addr_each   *e = arg;
  struct ifaddrmsg   *m = NLMSG_DATA(h);
  struct rtattr      *tb[IFA_MAX + 1];
  struct NetAddrEntry a;

  if (h->nlmsg_type != RTM_NEWADDR)
    return 0;
  attrs_parse(tb, IFA_MAX, IFA_RTA(m), IFA_PAYLOAD(h));
  memset(&a, 0, sizeof a);
  a.family = m->ifa_family;
  a.index  = m->ifa_index;
  a.prefix = m->ifa_prefixlen;
  a.scope  = m->ifa_scope;
  a.flags  = tb[IFA_FLAGS] ? *(uint32_t *)RTA_DATA(tb[IFA_FLAGS]) : m->ifa_flags;
  if (tb[IFA_LOCAL]) {
    addr_from(&a.local, a.family, tb[IFA_LOCAL]);
    if (tb[IFA_ADDRESS])
      addr_from(&a.peer, a.family, tb[IFA_ADDRESS]);
  } else {
    addr_from(&a.local, a.family, tb[IFA_ADDRESS]);
  }
  addr_from(&a.brd, a.family, tb[IFA_BROADCAST]);
  a.valid = a.preferred = NET_FOREVER;
  if (tb[IFA_CACHEINFO] && RTA_PAYLOAD(tb[IFA_CACHEINFO]) >= sizeof(struct ifa_cacheinfo)) {
    const struct ifa_cacheinfo *ci = RTA_DATA(tb[IFA_CACHEINFO]);

    a.valid     = ci->ifa_valid;
    a.preferred = ci->ifa_prefered;
  }
  if (tb[IFA_LABEL])
    strlcpy(a.label, RTA_DATA(tb[IFA_LABEL]), sizeof a.label);
  return e->fn(&a, e->arg);
}

int
net_addr_each(int family, int (*fn)(const struct NetAddrEntry *, void *), void *arg)
{
  struct request    r;
  struct addr_each  e = {fn, arg};
  struct ifaddrmsg *m;

  request_init(&r, RTM_GETADDR, NLM_F_DUMP, sizeof(struct ifaddrmsg));
  m             = NLMSG_DATA(&r.head);
  m->ifa_family = family;
  return exchange(&r, addr_message, &e);
}

static int
addr_scope(const struct NetAddr *a)
{
  static const unsigned char loop[16] = {[15] = 1};

  if (a->family == AF_INET)
    return a->b[0] == 127 ? NET_SCOPE_HOST : NET_SCOPE_GLOBAL;
  if (a->b[0] == 0xfe && (a->b[1] & 0xc0) == 0x80)
    return NET_SCOPE_LINK;
  return memcmp(a->b, loop, 16) == 0 ? NET_SCOPE_HOST : NET_SCOPE_GLOBAL;
}

/* the broadcast address of an IPv4 prefix: the host bits all ones (+) or all zeros (-) */
static void
brd_of(const struct NetAddr *a, int prefix, int plus, unsigned char out[4])
{
  uint32_t ip, mask = prefix ? ~0u << (32 - prefix) : 0;

  memcpy(&ip, a->b, 4);
  ip = (ntohl(ip) & mask) | (plus > 0 ? ~mask : 0);
  ip = htonl(ip);
  memcpy(out, &ip, 4);
}

int
net_addr_change(enum NetChange op, const struct NetAddrEntry *e)
{
  struct request    r;
  struct ifaddrmsg *m;
  size_t            len   = e->family == AF_INET ? 4 : 16;
  int               flags = NLM_F_ACK, prefix = e->prefix < 0 ? addr_bits(e->family) : e->prefix;

  if (e->family != AF_INET && e->family != AF_INET6) {
    errno = EAFNOSUPPORT;
    return -1;
  }
  if (op == NET_CHANGE_ADD || op == NET_CHANGE_APPEND)
    flags |= NLM_F_CREATE | NLM_F_EXCL;
  else if (op == NET_CHANGE_REPLACE)
    flags |= NLM_F_CREATE | NLM_F_REPLACE;
  request_init(&r, op == NET_CHANGE_DEL ? RTM_DELADDR : RTM_NEWADDR, flags, sizeof *m);
  m                = NLMSG_DATA(&r.head);
  m->ifa_family    = e->family;
  m->ifa_prefixlen = prefix;
  m->ifa_scope     = e->scope >= 0 ? e->scope : addr_scope(&e->local);
  m->ifa_index     = e->index;
  if (attr_put(&r, IFA_LOCAL, e->local.b, len) < 0
      || attr_put(&r, IFA_ADDRESS, e->peer.family ? e->peer.b : e->local.b, len) < 0)
    return -1;
  if (e->brd.family && attr_put(&r, IFA_BROADCAST, e->brd.b, len) < 0)
    return -1;
  if (e->brd_auto && e->family == AF_INET) {
    unsigned char b[4];

    brd_of(&e->local, prefix, e->brd_auto, b);
    if (attr_put(&r, IFA_BROADCAST, b, 4) < 0)
      return -1;
  }
  if (e->label[0] && attr_str(&r, IFA_LABEL, e->label) < 0)
    return -1;
  if (e->flags && attr_u32(&r, IFA_FLAGS, e->flags) < 0)
    return -1;
  return exchange(&r, NULL, NULL);
}

/* routes */

static void
route_fill(const struct rtmsg *m, struct rtattr **tb, struct NetRouteSpec *s)
{
  char     name[NET_IFNAME_MAX];
  uint32_t v;

  memset(s, 0, sizeof *s);
  s->family = m->rtm_family;
  s->prefix = m->rtm_dst_len;
  s->scope  = m->rtm_scope;
  s->proto  = m->rtm_protocol;
  s->type   = m->rtm_type;
  s->table  = tb[RTA_TABLE] ? (int)*(uint32_t *)RTA_DATA(tb[RTA_TABLE]) : m->rtm_table;
  s->metric = -1;
  addr_from(&s->dst, s->family, tb[RTA_DST]);
  if (!tb[RTA_DST])
    s->dst.family = s->family;
  addr_from(&s->gw, s->family, tb[RTA_GATEWAY]);
  addr_from(&s->src, s->family, tb[RTA_PREFSRC]);
  if (tb[RTA_PRIORITY]) {
    v         = *(uint32_t *)RTA_DATA(tb[RTA_PRIORITY]);
    s->metric = (int)v;
  }
  if (tb[RTA_OIF])
    strlcpy(s->dev, name_of(*(int32_t *)RTA_DATA(tb[RTA_OIF]), name), sizeof s->dev);
  s->onlink = !!(m->rtm_flags & RTNH_F_ONLINK);
  s->mtu    = -1;
  if (tb[RTA_METRICS]) {
    struct rtattr *mx[RTAX_MAX + 1];

    attrs_parse(mx, RTAX_MAX, RTA_DATA(tb[RTA_METRICS]), RTA_PAYLOAD(tb[RTA_METRICS]));
    if (mx[RTAX_MTU])
      s->mtu = *(uint32_t *)RTA_DATA(mx[RTAX_MTU]);
  }
}

struct route_each {
  int (*fn)(const struct NetRouteSpec *, void *);
  void *arg;
  int   table;
};

static int
route_message(const struct nlmsghdr *h, void *arg)
{
  struct route_each  *e = arg;
  struct rtmsg       *m = NLMSG_DATA(h);
  struct rtattr      *tb[RTA_MAX + 1];
  struct NetRouteSpec s;

  if (h->nlmsg_type != RTM_NEWROUTE || (m->rtm_flags & RTM_F_CLONED))
    return 0;
  attrs_parse(tb, RTA_MAX, RTM_RTA(m), RTM_PAYLOAD(h));
  route_fill(m, tb, &s);
  if (e->table >= 0 && s.table != (e->table ? e->table : TABLE_MAIN))
    return 0;
  return e->fn(&s, e->arg);
}

int
net_route_each(int family, int table, int (*fn)(const struct NetRouteSpec *, void *), void *arg)
{
  struct request    r;
  struct route_each e = {fn, arg, table};
  struct rtmsg     *m;

  request_init(&r, RTM_GETROUTE, NLM_F_DUMP, sizeof *m);
  m             = NLMSG_DATA(&r.head);
  m->rtm_family = family;
  return exchange(&r, route_message, &e);
}

struct route_get {
  struct NetRouteSpec *out;
  int                  found;
};

static int
route_get_message(const struct nlmsghdr *h, void *arg)
{
  struct route_get *g = arg;
  struct rtmsg     *m = NLMSG_DATA(h);
  struct rtattr    *tb[RTA_MAX + 1];

  if (h->nlmsg_type != RTM_NEWROUTE)
    return 0;
  attrs_parse(tb, RTA_MAX, RTM_RTA(m), RTM_PAYLOAD(h));
  route_fill(m, tb, g->out);
  g->found = 1;
  return 1;
}

int
net_route_get(const struct NetAddr *to, struct NetRouteSpec *out)
{
  struct request   r;
  struct route_get g = {out, 0};
  struct rtmsg    *m;

  request_init(&r, RTM_GETROUTE, NLM_F_ACK, sizeof *m);
  m              = NLMSG_DATA(&r.head);
  m->rtm_family  = to->family;
  m->rtm_dst_len = addr_bits(to->family);
  if (attr_put(&r, RTA_DST, to->b, to->family == AF_INET ? 4 : 16) < 0)
    return -1;
  if (exchange(&r, route_get_message, &g) < 0)
    return -1;
  if (!g.found) {
    errno = ENETUNREACH;
    return -1;
  }
  return 0;
}

int
net_route_change(enum NetChange op, const struct NetRouteSpec *s)
{
  struct request r;
  struct rtmsg  *m;
  int            family = s->family ? s->family : s->dst.family ? s->dst.family : s->gw.family;
  int            flags = NLM_F_ACK, table = s->table > 0 ? s->table : TABLE_MAIN;
  int            prefix = s->prefix < 0 ? addr_bits(family) : s->prefix, type = s->type;
  size_t         len = family == AF_INET ? 4 : 16;

  if (family != AF_INET && family != AF_INET6) {
    errno = EAFNOSUPPORT;
    return -1;
  }
  if ((s->gw.family && s->gw.family != family) || (s->src.family && s->src.family != family)) {
    errno = EAFNOSUPPORT;
    return -1;
  }
  if (op == NET_CHANGE_ADD)
    flags |= NLM_F_CREATE | NLM_F_EXCL;
  else if (op == NET_CHANGE_APPEND)
    flags |= NLM_F_CREATE | NLM_F_APPEND;
  else if (op == NET_CHANGE_REPLACE)
    flags |= NLM_F_CREATE | NLM_F_REPLACE;
  if (type < 0)
    type = RTN_UNICAST;
  request_init(&r, op == NET_CHANGE_DEL ? RTM_DELROUTE : RTM_NEWROUTE, flags, sizeof *m);
  m               = NLMSG_DATA(&r.head);
  m->rtm_family   = family;
  m->rtm_dst_len  = prefix;
  m->rtm_table    = table < 256 ? table : TABLE_UNSPEC;
  m->rtm_type     = type;
  m->rtm_protocol = s->proto >= 0 ? s->proto : (op == NET_CHANGE_DEL ? RTPROT_UNSPEC : RTPROT_BOOT);
  if (s->scope >= 0)
    m->rtm_scope = s->scope;
  else if (op == NET_CHANGE_DEL)
    m->rtm_scope = RT_SCOPE_NOWHERE;
  else if (type == RTN_LOCAL || type == RTN_NAT)
    m->rtm_scope = RT_SCOPE_HOST;
  else if (type == RTN_BROADCAST || type == RTN_MULTICAST || type == RTN_ANYCAST
           || (!s->gw.family && s->dev[0]))
    m->rtm_scope = RT_SCOPE_LINK;
  else
    m->rtm_scope = RT_SCOPE_UNIVERSE;
  if (prefix > 0 && attr_put(&r, RTA_DST, s->dst.b, len) < 0)
    return -1;
  if (table >= 256 && attr_u32(&r, RTA_TABLE, table) < 0)
    return -1;
  if (s->gw.family && attr_put(&r, RTA_GATEWAY, s->gw.b, len) < 0)
    return -1;
  if (s->src.family && attr_put(&r, RTA_PREFSRC, s->src.b, len) < 0)
    return -1;
  if (s->dev[0]) {
    int index = index_of(s->dev);

    if (!index || attr_u32(&r, RTA_OIF, index) < 0)
      return -1;
  }
  if (s->metric >= 0 && attr_u32(&r, RTA_PRIORITY, s->metric) < 0)
    return -1;
  if (s->onlink)
    m->rtm_flags |= RTNH_F_ONLINK;
  if (s->mtu >= 0) {
    long mx = nest_begin(&r, RTA_METRICS);

    if (mx < 0 || attr_u32(&r, RTAX_MTU, s->mtu) < 0)
      return -1;
    nest_end(&r, mx);
  }
  return exchange(&r, NULL, NULL);
}

/* rules */

struct rule_each {
  int (*fn)(const struct NetRuleSpec *, void *);
  void *arg;
};

static int
rule_message(const struct nlmsghdr *h, void *arg)
{
  struct rule_each    *e = arg;
  struct fib_rule_hdr *m = NLMSG_DATA(h);
  struct rtattr       *tb[FRA_MAX_KNOWN + 1];
  struct NetRuleSpec   s;

  if (h->nlmsg_type != RTM_NEWRULE)
    return 0;
  attrs_parse(
      tb,
      FRA_MAX_KNOWN,
      (struct rtattr *)((char *)m + NLMSG_ALIGN(sizeof *m)),
      NLMSG_PAYLOAD(h, sizeof *m)
  );
  memset(&s, 0, sizeof s);
  s.family   = m->family;
  s.from_len = m->src_len;
  s.to_len   = m->dst_len;
  s.type     = m->action;
  s.tos      = m->tos;
  s.invert   = !!(m->flags & FIB_RULE_INVERT);
  s.table    = tb[FRA_TABLE] ? (int)*(uint32_t *)RTA_DATA(tb[FRA_TABLE]) : m->table;
  s.priority = tb[FRA_PRIORITY] ? (int)*(uint32_t *)RTA_DATA(tb[FRA_PRIORITY]) : 0;
  addr_from(&s.from, s.family, tb[FRA_SRC]);
  addr_from(&s.to, s.family, tb[FRA_DST]);
  if (tb[FRA_FWMARK]) {
    s.fwmark     = *(uint32_t *)RTA_DATA(tb[FRA_FWMARK]);
    s.has_fwmark = 1;
    s.fwmask     = tb[FRA_FWMASK] ? *(uint32_t *)RTA_DATA(tb[FRA_FWMASK]) : 0xffffffffu;
  }
  if (tb[FRA_IIFNAME])
    strlcpy(s.iif, RTA_DATA(tb[FRA_IIFNAME]), sizeof s.iif);
  if (tb[FRA_OIFNAME])
    strlcpy(s.oif, RTA_DATA(tb[FRA_OIFNAME]), sizeof s.oif);
  return e->fn(&s, e->arg);
}

int
net_rule_each(int family, int (*fn)(const struct NetRuleSpec *, void *), void *arg)
{
  struct request       r;
  struct rule_each     e = {fn, arg};
  struct fib_rule_hdr *m;

  request_init(&r, RTM_GETRULE, NLM_F_DUMP, sizeof *m);
  m         = NLMSG_DATA(&r.head);
  m->family = family;
  return exchange(&r, rule_message, &e);
}

int
net_rule_change(enum NetChange op, const struct NetRuleSpec *s)
{
  struct request       r;
  struct fib_rule_hdr *m;
  int                  family = s->family ? s->family : AF_INET, flags = NLM_F_ACK;
  size_t               len = family == AF_INET ? 4 : 16;

  if (op == NET_CHANGE_ADD)
    flags |= NLM_F_CREATE | NLM_F_EXCL;
  request_init(&r, op == NET_CHANGE_DEL ? RTM_DELRULE : RTM_NEWRULE, flags, sizeof *m);
  m         = NLMSG_DATA(&r.head);
  m->family = family;
  /* a rule taken away with no action said is found whatever it does */
  m->action  = s->type > 0 ? s->type : op == NET_CHANGE_DEL ? 0 : FR_ACT_TO_TBL;
  m->tos     = s->tos > 0 ? s->tos : 0;
  m->src_len = s->from.family ? (s->from_len < 0 ? addr_bits(family) : s->from_len) : 0;
  m->dst_len = s->to.family ? (s->to_len < 0 ? addr_bits(family) : s->to_len) : 0;
  if (s->invert)
    m->flags |= FIB_RULE_INVERT;
  if (s->table > 0) {
    m->table = s->table < 256 ? s->table : TABLE_UNSPEC;
    if (s->table >= 256 && attr_u32(&r, FRA_TABLE, s->table) < 0)
      return -1;
  }
  if (s->from.family && attr_put(&r, FRA_SRC, s->from.b, len) < 0)
    return -1;
  if (s->to.family && attr_put(&r, FRA_DST, s->to.b, len) < 0)
    return -1;
  if (s->priority > 0 && attr_u32(&r, FRA_PRIORITY, s->priority) < 0)
    return -1;
  if (s->has_fwmark
      && (attr_u32(&r, FRA_FWMARK, s->fwmark) < 0 || attr_u32(&r, FRA_FWMASK, s->fwmask) < 0))
    return -1;
  if (s->iif[0] && attr_str(&r, FRA_IIFNAME, s->iif) < 0)
    return -1;
  if (s->oif[0] && attr_str(&r, FRA_OIFNAME, s->oif) < 0)
    return -1;
  return exchange(&r, NULL, NULL);
}
