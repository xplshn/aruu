#include "../net.h"
#include "../util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/links.h>

/* the interfaces, their addresses and the routes are what the libc gives (sys/links.h), the same on every kernel
 * MICE runs on. what it does not give (tunnels and policy rules) is
 * said to be absent. the numbers of the flags are those of the libc */
/* the number linux has for the main table, which the libc calls 0 */
#define NET_MAIN_TABLE 254

_Static_assert(NET_IF_UP == IFLINK_UP && NET_IF_BROADCAST == IFLINK_BROADCAST && NET_IF_DEBUG == IFLINK_DEBUG &&
                  NET_IF_LOOPBACK == IFLINK_LOOPBACK && NET_IF_POINTOPOINT == IFLINK_POINTOPOINT &&
                  NET_IF_RUNNING == IFLINK_RUNNING && NET_IF_NOARP == IFLINK_NOARP &&
                  NET_IF_PROMISC == IFLINK_PROMISC && NET_IF_ALLMULTI == IFLINK_ALLMULTI &&
                  NET_IF_MULTICAST == IFLINK_MULTICAST,
              "the flags of an interface are the libc's");
_Static_assert(NET_ADDR_MAX == IFLINK_ADDR_BYTES, "an address is as long as the libc's");

static int
absent(void)
{
  errno = ENOTSUP;
  return -1;
}

static int
family_of(int version)
{
  return version == 4 ? AF_INET : AF_INET6;
}

static int
version_of(int family)
{
  return family == AF_INET ? 4 : 6;
}

static void
addr_from(struct NetAddr *to, int version, const unsigned char *bytes)
{
  memset(to, 0, sizeof *to);
  to->family = family_of(version);
  memcpy(to->b, bytes, version == 4 ? 4 : 16);
}

static void
mask_of(unsigned char *bytes, int bits, int n)
{
  int i;

  memset(bytes, 0, n);
  for (i = 0; i < n && bits > 0; i++, bits -= 8)
    bytes[i] = bits >= 8 ? 0xff : (unsigned char)(0xff << (8 - bits));
}

/* the index of the interface of a name, said once when there is none */
static int
index_of(const char *name)
{
  int i = (int)if_nametoindex(name);

  if (i == 0)
    errno = ENODEV;
  return i;
}

struct names {
  int  index;
  char name[NET_IFNAME_MAX];
};

static int
name_found(void *arg, const struct iflink *l)
{
  struct names *n = arg;

  if (l->index != n->index)
    return 0;
  strlcpy(n->name, l->name, sizeof n->name);
  return 1;
}

static const char *
name_of(int index, char *buf)
{
  struct names n = { index, "" };

  if (getlinks(name_found, &n) != 1)
    return NULL;
  strlcpy(buf, n.name, NET_IFNAME_MAX);
  return buf;
}

static int
prefix_of(const unsigned char mask[4])
{
  int i, b, n = 0;

  for (i = 0; i < 4; i++)
    for (b = 0x80; mask[i] & b; b >>= 1)
      n++;
  return n;
}

static void
broadcast_of(unsigned char *to, const unsigned char *addr, const unsigned char mask[4])
{
  int i;

  for (i = 0; i < 4; i++)
    to[i] = addr[i] | (unsigned char)~mask[i];
}

/* the link of a name, -1 and ENODEV when there is none */
struct wanted {
  const char    *name;
  struct iflink *link;
};

static int
link_wanted(void *arg, const struct iflink *l)
{
  struct wanted *w = arg;

  if (strcmp(l->name, w->name) != 0)
    return 0;
  *w->link = *l;
  return 1;
}

static int
link_of(const char *name, struct iflink *l)
{
  struct wanted w = { name, l };
  int           r = getlinks(link_wanted, &w);

  if (r == 0)
    errno = ENODEV;
  return r == 1 ? 0 : -1;
}

struct gathered {
  struct NetInterface *ifaces;
  int                  count;
  int                  failed;
};

static int
link_gather(void *arg, const struct iflink *l)
{
  struct gathered     *g = arg;
  struct NetInterface *n = realloc(g->ifaces, (g->count + 1) * sizeof *n);

  if (!n) {
    g->failed = 1;
    return 1;
  }
  g->ifaces = n;
  n += g->count++;
  memset(n, 0, sizeof *n);
  strlcpy(n->name, l->name, sizeof n->name);
  n->flags   = l->flags;
  n->mtu     = l->mtu;
  n->has_mac = l->has_mac;
  memcpy(n->mac, l->mac, sizeof n->mac);
  return 0;
}

/* the first address of each kind of every interface, the one a line of ifconfig shows */
static int
address_gather(void *arg, const struct ifaddress *a)
{
  struct gathered     *g = arg;
  struct names         n = { a->index, "" };
  struct NetInterface *i = NULL;
  int                  at;

  if (getlinks(name_found, &n) != 1)
    return 0;
  for (at = 0; at < g->count; at++)
    if (!strcmp(g->ifaces[at].name, n.name))
      i = &g->ifaces[at];
  if (!i)
    return 0;
  if (a->version == 4 && !i->has_ipv4) {
    unsigned char mask[4];

    i->has_ipv4                  = 1;
    i->ipv4_addr.sin_family      = AF_INET;
    i->ipv4_mask.sin_family      = AF_INET;
    i->ipv4_brd.sin_family       = AF_INET;
    memcpy(&i->ipv4_addr.sin_addr, a->addr, 4);
    mask_of(mask, a->prefix, 4);
    memcpy(&i->ipv4_mask.sin_addr, mask, 4);
    if (a->has_broadcast)
      memcpy(&i->ipv4_brd.sin_addr, a->broadcast, 4);
  } else if (a->version == 6 && !i->has_ipv6) {
    i->has_ipv6               = 1;
    i->ipv6_addr.sin6_family  = AF_INET6;
    memcpy(&i->ipv6_addr.sin6_addr, a->addr, 16);
    i->ipv6_prefix = a->prefix;
  }
  return 0;
}

int
net_get_interfaces(struct NetInterface **ifaces, int *count)
{
  struct gathered g = { NULL, 0, 0 };

  *ifaces = NULL;
  *count  = 0;
  if (getlinks(link_gather, &g) < 0 || g.failed || getaddresses(address_gather, &g) < 0) {
    int e = g.failed ? ENOMEM : errno;

    free(g.ifaces);
    errno = e;
    return -1;
  }
  *ifaces = g.ifaces;
  *count  = g.count;
  return 0;
}

int
net_set_flags(const char *name, unsigned int flags, int set)
{
  int i = index_of(name);

  return i ? setlink(i, flags, set ? flags : 0, 0) : -1;
}

int
net_set_mtu(const char *name, int mtu)
{
  int i = index_of(name);

  return i ? setlink(i, 0, 0, mtu) : -1;
}

/* the first ipv4 address of an interface, the one ifconfig shows and sets the mask and broadcast of */
struct first {
  int              index;
  struct ifaddress a;
};

static int
first_found(void *arg, const struct ifaddress *a)
{
  struct first *f = arg;

  if (a->index != f->index || a->version != 4)
    return 0;
  f->a = *a;
  return 1;
}

static int
first_address(const char *name, struct ifaddress *out)
{
  struct first f = { .index = index_of(name) };
  int          r;

  if (!f.index)
    return -1;
  if ((r = getaddresses(first_found, &f)) != 1) {
    if (!r)
      errno = EADDRNOTAVAIL;
    return -1;
  }
  *out = f.a;
  return 0;
}

/* an address is not changed in place: it is taken away and added as it is to be, and put back when that fails */
static int
readdress(const struct ifaddress *was, const struct ifaddress *is)
{
  int e;

  if (deladdress(was) < 0)
    return -1;
  if (!addaddress(is))
    return 0;
  e = errno;
  if (addaddress(was) < 0)
    fprintf(stderr, "net: the address taken away could not be put back: %s\n", strerror(errno));
  errno = e;
  return -1;
}

int
net_add_addr(const char *name, const char *addr, int prefix)
{
  struct NetAddr   a;
  struct ifaddress x, was;
  struct iflink    l;
  unsigned char    mask[4];

  if (link_of(name, &l) < 0 || net_addr_parse(addr, &a) < 0)
    return -1;
  memset(&x, 0, sizeof x);
  x.index   = l.index;
  x.version = version_of(a.family);
  memcpy(x.addr, a.b, sizeof x.addr);
  /* an address with no prefix said has that of its class, as ifconfig has it */
  x.prefix = prefix >= 0 ? prefix : x.version == 6 ? 64 : x.addr[0] < 128 ? 8 : x.addr[0] < 192 ? 16 : 24;
  if (x.version == 4 && (l.flags & IFLINK_BROADCAST)) {
    mask_of(mask, x.prefix, 4);
    broadcast_of(x.broadcast, x.addr, mask);
    x.has_broadcast = 1;
  }
  if (setlink(l.index, IFLINK_UP, IFLINK_UP, 0) < 0)
    return -1;
  /* ifconfig names the one ipv4 address of an interface: it is replaced */
  if (x.version == 4) {
    if (!first_address(name, &was))
      return readdress(&was, &x);
    if (errno != EADDRNOTAVAIL)
      return -1;
  }
  return addaddress(&x);
}

static const char *
lltype_of(const struct iflink *l)
{
  if (l->flags & IFLINK_LOOPBACK)
    return "loopback";
  return l->has_mac ? "ether" : "none";
}

static int
link_state(unsigned flags)
{
  if (!(flags & IFLINK_UP))
    return NET_STATE_DOWN;
  return (flags & IFLINK_RUNNING) ? NET_STATE_UP : NET_STATE_LOWERLAYERDOWN;
}

struct link_each {
  int (*fn)(const struct NetLink *, void *);
  void *arg;
};

static int
link_each_one(void *arg, const struct iflink *l)
{
  struct link_each *e = arg;
  struct NetLink    n;

  memset(&n, 0, sizeof n);
  n.index = l->index;
  strlcpy(n.name, l->name, sizeof n.name);
  strlcpy(n.lltype, lltype_of(l), sizeof n.lltype);
  n.flags   = l->flags | ((l->flags & IFLINK_RUNNING) ? NET_IF_LOWER_UP : 0);
  n.mtu     = l->mtu;
  n.link    = l->under ? l->under : -1;
  n.master  = l->master;
  strlcpy(n.kind, l->kind, sizeof n.kind);
  n.state   = link_state(l->flags);
  n.has_mac = l->has_mac;
  memcpy(n.mac, l->mac, sizeof n.mac);
  return e->fn(&n, e->arg);
}

int
net_link_each(int (*fn)(const struct NetLink *, void *), void *arg)
{
  struct link_each e = { fn, arg };
  int              r = getlinks(link_each_one, &e);

  return r < 0 ? -1 : r;
}

struct addr_each {
  int   family;
  int (*fn)(const struct NetAddrEntry *, void *);
  void *arg;
};

static int
scope_of(const struct ifaddress *a)
{
  static const unsigned char loop6[16] = { [15] = 1 };

  if (a->version == 4 ? a->addr[0] == 127 : !memcmp(a->addr, loop6, sizeof loop6))
    return NET_SCOPE_HOST;
  if (a->version == 4 ? a->addr[0] == 169 && a->addr[1] == 254 : a->addr[0] == 0xfe && (a->addr[1] & 0xc0) == 0x80)
    return NET_SCOPE_LINK;
  return NET_SCOPE_GLOBAL;
}

static int
addr_each_one(void *arg, const struct ifaddress *a)
{
  struct addr_each   *e = arg;
  struct NetAddrEntry x;
  char                name[NET_IFNAME_MAX];

  if (e->family && e->family != family_of(a->version))
    return 0;
  memset(&x, 0, sizeof x);
  x.family = family_of(a->version);
  x.index  = a->index;
  x.prefix = a->prefix;
  x.scope  = scope_of(a);
  x.flags  = NET_ADDR_F_PERMANENT;
  x.valid = x.preferred = NET_FOREVER;
  addr_from(&x.local, a->version, a->addr);
  if (a->has_broadcast)
    addr_from(&x.brd, a->version, a->broadcast);
  if (name_of(a->index, name) && strcmp(name, ""))
    strlcpy(x.label, name, sizeof x.label);
  return e->fn(&x, e->arg);
}

int
net_addr_each(int family, int (*fn)(const struct NetAddrEntry *, void *), void *arg)
{
  struct addr_each e = { family, fn, arg };
  int              r = getaddresses(addr_each_one, &e);

  return r < 0 ? -1 : r;
}

int
net_addr_change(enum NetChange op, const struct NetAddrEntry *e)
{
  struct ifaddress a;

  memset(&a, 0, sizeof a);
  a.index   = e->index;
  a.version = version_of(e->local.family);
  a.prefix  = e->prefix;
  memcpy(a.addr, e->local.b, sizeof a.addr);
  if (e->brd.family) {
    a.has_broadcast = 1;
    memcpy(a.broadcast, e->brd.b, sizeof a.broadcast);
  }
  if (op == NET_CHANGE_DEL)
    return deladdress(&a);
  if (addaddress(&a) == 0)
    return 0;
  /* to replace what is there is to leave it */
  return op == NET_CHANGE_REPLACE && errno == EEXIST ? 0 : -1;
}

struct route_each {
  int   family;
  int (*fn)(const struct NetRouteSpec *, void *);
  void *arg;
};

static int
route_each_one(void *arg, const struct ifroute *r)
{
  struct route_each *e = arg;
  struct NetRouteSpec s;

  if (e->family && e->family != family_of(r->version))
    return 0;
  memset(&s, 0, sizeof s);
  s.family = family_of(r->version);
  addr_from(&s.dst, r->version, r->dst);
  if (r->has_gateway)
    addr_from(&s.gw, r->version, r->gateway);
  s.prefix  = r->prefix;
  s.metric  = r->metric ? r->metric : -1;
  s.table   = r->table ? r->table : NET_MAIN_TABLE;
  s.scope   = r->has_gateway ? NET_SCOPE_GLOBAL : NET_SCOPE_LINK;
  s.proto   = -1;
  s.type    = 1;
  s.mtu     = -1;
  name_of(r->index, s.dev);
  return e->fn(&s, e->arg);
}

/* a table as the libc numbers it: 0 for the main one, -1 for every one */
static int
table_of(int table)
{
  return table == NET_MAIN_TABLE ? 0 : table;
}

int
net_route_each(int family, int table, int (*fn)(const struct NetRouteSpec *, void *), void *arg)
{
  struct route_each e = { family, fn, arg };
  int               r;

  r = getroutes(table_of(table), route_each_one, &e);
  return r < 0 ? -1 : r;
}

int
net_route_change(enum NetChange op, const struct NetRouteSpec *s)
{
  struct ifroute r;

  memset(&r, 0, sizeof r);
  r.table   = s->table > 0 ? table_of(s->table) : 0;
  r.version = version_of(s->family);
  r.prefix  = s->prefix < 0 ? (r.version == 4 ? 32 : 128) : s->prefix;
  r.metric  = s->metric > 0 ? s->metric : 0;
  memcpy(r.dst, s->dst.b, sizeof r.dst);
  if (s->gw.family) {
    r.has_gateway = 1;
    memcpy(r.gateway, s->gw.b, sizeof r.gateway);
  }
  if (s->dev[0] && !(r.index = index_of(s->dev)))
    return -1;
  if (op == NET_CHANGE_DEL)
    return delroute(&r);
  if (addroute(&r) == 0)
    return 0;
  return op == NET_CHANGE_REPLACE && errno == EEXIST ? 0 : -1;
}

struct best {
  const struct NetAddr *to;
  struct NetRouteSpec   found;
  int                   have;
};

static int
route_best(const struct NetRouteSpec *s, void *arg)
{
  struct best *b = arg;
  int          whole = s->prefix / 8, rest = s->prefix % 8;

  if (s->dst.family != b->to->family || (b->have && s->prefix <= b->found.prefix))
    return 0;
  if (memcmp(s->dst.b, b->to->b, whole) || (rest && ((s->dst.b[whole] ^ b->to->b[whole]) >> (8 - rest))))
    return 0;
  b->found = *s;
  b->have  = 1;
  return 0;
}

/* the route a packet to an address takes: the longest of those that hold it */
int
net_route_get(const struct NetAddr *to, struct NetRouteSpec *out)
{
  struct best b = { to, { 0 }, 0 };

  if (net_route_each(to->family, 0, route_best, &b) < 0)
    return -1;
  if (!b.have) {
    errno = ESRCH;
    return -1;
  }
  *out = b.found;
  return 0;
}

int
net_get_stats(const char *ifname, struct NetStats *stats)
{
  struct iflink l;

  if (link_of(ifname, &l) < 0)
    return -1;
  *stats = (struct NetStats){
    .rx_bytes = l.rx.bytes, .rx_packets = l.rx.packets, .rx_errs = l.rx.errors, .rx_drop = l.rx.dropped,
    .tx_bytes = l.tx.bytes, .tx_packets = l.tx.packets, .tx_errs = l.tx.errors, .tx_drop = l.tx.dropped,
  };
  return 0;
}

int
net_set_metric(const char *name, int metric)
{
  (void)name;
  (void)metric;
  return absent();
}

int
net_set_mac(const char *name, const unsigned char *mac)
{
  int i = index_of(name);

  return i ? setlinkmac(i, mac) : -1;
}

int
net_set_mask(const char *name, const char *mask)
{
  struct ifaddress was, is;
  struct NetAddr   m;
  unsigned char    check[4];

  if (net_addr_parse(mask, &m) < 0 || m.family != AF_INET) {
    errno = EINVAL;
    return -1;
  }
  if (first_address(name, &was) < 0)
    return -1;
  is        = was;
  is.prefix = prefix_of(m.b);
  mask_of(check, is.prefix, 4);
  if (memcmp(check, m.b, 4)) {
    errno = EINVAL;
    return -1;
  }
  if (is.has_broadcast)
    broadcast_of(is.broadcast, is.addr, check);
  return readdress(&was, &is);
}

int
net_set_broadcast(const char *name, const char *broadcast)
{
  struct ifaddress was, is;
  struct NetAddr   b;

  if (net_addr_parse(broadcast, &b) < 0 || b.family != AF_INET) {
    errno = EINVAL;
    return -1;
  }
  if (first_address(name, &was) < 0)
    return -1;
  is               = was;
  is.has_broadcast = 1;
  memcpy(is.broadcast, b.b, 4);
  return readdress(&was, &is);
}

int
net_set_dstaddr(const char *name, const char *dstaddr)
{
  (void)name;
  (void)dstaddr;
  return absent();
}

int
net_set_txqueuelen(const char *name, int qlen)
{
  (void)name;
  (void)qlen;
  return absent();
}

int
net_set_name(const char *name, const char *newname)
{
  int i = index_of(name);

  return i ? setlinkname(i, newname) : -1;
}

int
net_tun_open(void)
{
  return absent();
}

int
net_tun_attach(int fd, char *name, size_t namesz, int tap)
{
  (void)fd;
  (void)name;
  (void)namesz;
  (void)tap;
  return absent();
}

int
net_tun_persist(int fd, int on)
{
  (void)fd;
  (void)on;
  return absent();
}

int
net_tun_owner(int fd, uid_t uid)
{
  (void)fd;
  (void)uid;
  return absent();
}

int
net_get_hwaddr(int fd, const char *name, unsigned char *mac, size_t n)
{
  struct iflink l;

  (void)fd;
  if (link_of(name, &l) < 0)
    return -1;
  if (!l.has_mac)
    return absent();
  memset(mac, 0, n);
  memcpy(mac, l.mac, n < sizeof l.mac ? n : sizeof l.mac);
  return 0;
}

int
net_set_lease(const char *name, const unsigned char ip[4], const unsigned char mask[4], const unsigned char gw[4])
{
  struct ifaddress a = { .version = 4, .has_broadcast = 1 };
  struct ifroute   r = { .version = 4, .has_gateway = 1 };

  if (!(a.index = r.index = index_of(name)))
    return -1;
  broadcast_of(a.broadcast, ip, mask);
  a.prefix = prefix_of(mask);
  memcpy(a.addr, ip, 4);
  memcpy(r.gateway, gw, 4);
  /* a lease taken again finds what it put there */
  if ((addaddress(&a) < 0 && errno != EEXIST) || setlink(a.index, IFLINK_UP, IFLINK_UP, 0) < 0 ||
      (addroute(&r) < 0 && errno != EEXIST))
    return -1;
  return 0;
}

int
net_link_add(const char *name, const char *kind, int under, int id)
{
  return addlink(name, kind, under, id);
}

int
net_link_del(const char *name)
{
  int i = index_of(name);

  return i ? dellink(i) : -1;
}

int
net_link_set_master(const char *name, const char *master)
{
  int i = index_of(name), m = 0;

  /* an empty master takes it out of the bridge it is in */
  if (!i || (*master && !(m = index_of(master))))
    return -1;
  return setlinkmaster(i, m);
}

struct rule_each {
  int   family;
  int (*fn)(const struct NetRuleSpec *, void *);
  void *arg;
};

static int
rule_each_one(void *arg, const struct ifrule *r)
{
  struct rule_each  *e = arg;
  struct NetRuleSpec s;

  if (e->family && e->family != family_of(r->version))
    return 0;
  memset(&s, 0, sizeof s);
  s.family = family_of(r->version);
  if (r->from_bits)
    addr_from(&s.from, r->version, r->from);
  if (r->to_bits)
    addr_from(&s.to, r->version, r->to);
  s.from_len = r->from_bits;
  s.to_len   = r->to_bits;
  s.type     = r->action;
  s.tos      = r->tos;
  s.invert   = r->invert;
  /* the libc says 0 for the main table and -1 for none */
  s.table      = r->table < 0 ? 0 : r->table ? r->table : NET_MAIN_TABLE;
  s.priority   = r->priority;
  s.fwmark     = r->mark;
  s.fwmask     = r->mark_mask;
  s.has_fwmark = r->mark_mask != 0;
  strlcpy(s.iif, r->in, sizeof s.iif);
  strlcpy(s.oif, r->out, sizeof s.oif);
  return e->fn(&s, e->arg);
}

int
net_rule_each(int family, int (*fn)(const struct NetRuleSpec *, void *), void *arg)
{
  struct rule_each e = { family, fn, arg };

  return getrules(rule_each_one, &e);
}

int
net_rule_change(enum NetChange op, const struct NetRuleSpec *s)
{
  struct ifrule r;
  int           family = s->family ? s->family : AF_INET, bits = family == AF_INET ? 32 : 128;

  memset(&r, 0, sizeof r);
  r.version = version_of(family);
  if (s->from.family) {
    r.from_bits = s->from_len < 0 ? bits : s->from_len;
    memcpy(r.from, s->from.b, sizeof r.from);
  }
  if (s->to.family) {
    r.to_bits = s->to_len < 0 ? bits : s->to_len;
    memcpy(r.to, s->to.b, sizeof r.to);
  }
  r.action = s->type > 0 ? s->type : 0;
  /* a rule added with no table named asks the main one, unless it does something else */
  r.table     = s->table > 0 ? table_of(s->table) : op != NET_CHANGE_DEL && !r.action ? 0 : -1;
  r.priority  = s->priority > 0 ? s->priority : 0;
  r.tos       = s->tos > 0 ? s->tos : 0;
  r.invert    = s->invert;
  r.mark      = s->fwmark;
  r.mark_mask = s->has_fwmark ? s->fwmask : 0;
  strlcpy(r.in, s->iif, sizeof r.in);
  strlcpy(r.out, s->oif, sizeof r.out);
  return op == NET_CHANGE_DEL ? delrule(&r) : addrule(&r);
}
