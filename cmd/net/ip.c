/* see LICENSE file for copyright and license details */

/* ip: links, addresses, routes and rules, in busybox's syntax and output (which are iproute2's,
 * less what busybox leaves out). the system is asked through net.h, so the same text works where
 * the backend is rtnetlink or a routing socket */

#include <arpa/inet.h>
#include <errno.h>
#include <fnmatch.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net.h"
#include "util.h"
#include "wlan.h"

/* -4, -6, -0 (link) or -f: what to show. AF_UNSPEC is every family a command takes */
static int want_family = AF_UNSPEC;
static int oneline;
/* what follows a line's first part: a newline, or a backslash when each thing is one line */
static char sl = '\n';

static void
usage(void)
{
  eprintf(
      "usage: %s [-4 | -6 | -0 | -f inet|inet6|link] [-o] address | route | link | rule "
      "[args...]\n",
      argv0
  );
}

static void
bad_arg(const char *what, const char *val)
{
  eprintf("Error: argument \"%s\" is wrong: %s\n", val, what);
}

/* the first of the words list names that word begins, so "ro" is route and "a" is address */
static int
word(const char *w, const char *const *list)
{
  size_t n = strlen(w);
  int    i;

  if (n == 0)
    return -1;
  for (i = 0; list[i]; i++)
    if (strncmp(list[i], w, n) == 0)
      return i;
  return -1;
}

static char *
arg_next(char **argv, int *i)
{
  if (!argv[*i + 1])
    usage();
  return argv[++*i];
}

static int
number(const char *s, const char *what)
{
  char *end;
  long  v = strtol(s, &end, 0);

  if (!*s || *end || v < 0 || v > 0x7fffffff)
    bad_arg(what, s);
  return (int)v;
}

static int
index_of(const char *dev)
{
  int i = if_nametoindex(dev);

  if (!i)
    eprintf("Cannot find device \"%s\"\n", dev);
  return i;
}

/* names that ip prints and takes */

struct name {
  int         value;
  const char *text;
};

static const struct name scopes[] = {
    {NET_SCOPE_GLOBAL, "global"},
    {NET_SCOPE_SITE, "site"},
    {NET_SCOPE_LINK, "link"},
    {NET_SCOPE_HOST, "host"},
    {NET_SCOPE_NOWHERE, "nowhere"},
    {0, NULL},
};
static const struct name tables[] = {
    {255, "local"},
    {254, "main"},
    {253, "default"},
    {0, "unspec"},
    {0, NULL},
};
static const struct name protos[] = {
    {0, "unspec"},
    {1, "redirect"},
    {2, "kernel"},
    {3, "boot"},
    {4, "static"},
    {9, "ra"},
    {16, "dhcp"},
    {0, NULL},
};
/* the kernel's route types: unicast is 1 */
static const struct name types[] = {
    {1, "unicast"},
    {2, "local"},
    {3, "broadcast"},
    {4, "anycast"},
    {5, "multicast"},
    {6, "blackhole"},
    {7, "unreachable"},
    {8, "prohibit"},
    {9, "throw"},
    {10, "nat"},
    {0, NULL},
};

static const char *
name_of(const struct name *t, int v, char *buf, size_t n)
{
  for (; t->text; t++)
    if (t->value == v)
      return t->text;
  snprintf(buf, n, "%d", v);
  return buf;
}

static int
name_parse(const struct name *t, const char *s, const char *what)
{
  for (; t->text; t++)
    if (!strcmp(t->text, s))
      return t->value;
  return number(s, what);
}

static const char *
scope_name(int v, char *buf, size_t n)
{
  return name_of(scopes, v, buf, n);
}

/* an address with its prefix, as ip writes it: bare when it is a whole host */
static void
print_prefix(const struct NetAddr *a, int prefix, int has_addr)
{
  char buf[INET6_ADDRSTRLEN];
  int  host = a->family == AF_INET6 ? 128 : 32;

  if (has_addr) {
    if (prefix != host)
      printf("%s/%u ", net_addr_str(a, buf, sizeof buf), prefix);
    else
      printf("%s ", net_addr_str(a, buf, sizeof buf));
  } else if (prefix) {
    printf("0/%d ", prefix);
  } else {
    printf("default ");
  }
}

/* does addr lie inside pfx/len */
static int
addr_in(const struct NetAddr *a, const struct NetAddr *pfx, int len)
{
  int bytes = len / 8, bits = len % 8;

  if (a->family != pfx->family)
    return 0;
  if (memcmp(a->b, pfx->b, bytes) != 0)
    return 0;
  return bits == 0 || ((a->b[bytes] ^ pfx->b[bytes]) & (0xff << (8 - bits)) & 0xff) == 0;
}

/* the links, kept for the names and flags of an index */

struct links {
  struct NetLink *v;
  size_t          n;
};

static int
link_keep(const struct NetLink *l, void *arg)
{
  struct links *ls = arg;

  ls->v          = ereallocarray(ls->v, ls->n + 1, sizeof *ls->v);
  ls->v[ls->n++] = *l;
  return 0;
}

static void
links_load(struct links *ls)
{
  ls->v = NULL;
  ls->n = 0;
  if (net_link_each(link_keep, ls) < 0)
    eprintf("ip: cannot list links:");
}

static const struct NetLink *
link_by_index(const struct links *ls, int index)
{
  size_t i;

  for (i = 0; i < ls->n; i++)
    if (ls->v[i].index == index)
      return &ls->v[i];
  return NULL;
}

/* link */

static const char *
state_name(int s)
{
  static const char *const names[] = {
      "UNKNOWN", "NOTPRESENT", "DOWN", "LOWERLAYERDOWN", "TESTING", "DORMANT", "UP"
  };

  return s >= 0 && s < (int)(sizeof names / sizeof *names) ? names[s] : "UNKNOWN";
}

static void
print_link_flags(unsigned int flags, int master_down)
{
  static const struct {
    unsigned int bit;
    const char  *name;
  } shown[] = {
      {NET_IF_LOOPBACK, "LOOPBACK"},
      {NET_IF_BROADCAST, "BROADCAST"},
      {NET_IF_POINTOPOINT, "POINTOPOINT"},
      {NET_IF_MULTICAST, "MULTICAST"},
      {NET_IF_NOARP, "NOARP"},
      {NET_IF_UP, "UP"},
      {NET_IF_LOWER_UP, "LOWER_UP"},
  };
  const char *sep = "";
  size_t      i;

  putchar('<');
  if ((flags & NET_IF_UP) && !(flags & NET_IF_RUNNING)) {
    printf("NO-CARRIER");
    sep = ",";
  }
  for (i = 0; i < sizeof shown / sizeof *shown; i++) {
    if (flags & shown[i].bit) {
      printf("%s%s", sep, shown[i].name);
      sep = ",";
    }
  }
  if (master_down)
    printf("%sM-DOWN", sep);
  printf("> ");
}

static void
print_mac(const unsigned char *m)
{
  printf("%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}

static void
print_link(const struct NetLink *l, const struct links *ls)
{
  const struct NetLink *under  = l->link > 0 ? link_by_index(ls, l->link) : NULL;
  const struct NetLink *master = l->master ? link_by_index(ls, l->master) : NULL;

  printf("%d: %s", l->index, l->name);
  if (l->link == 0)
    printf("@NONE: ");
  else if (l->link > 0)
    printf("@%s: ", under ? under->name : "?");
  else
    printf(": ");
  print_link_flags(l->flags, under && !(under->flags & NET_IF_UP));
  if (l->mtu)
    printf("mtu %u ", l->mtu);
  if (l->qdisc[0])
    printf("qdisc %s ", l->qdisc);
  if (master)
    printf("master %s ", master->name);
  printf("state %s ", state_name(l->state));
  if (want_family == AF_UNSPEC || want_family == NET_AF_LINK) {
    printf("%c    link/%s ", sl, l->lltype);
    if (l->has_mac)
      print_mac(l->mac);
    if (l->has_brd) {
      printf((l->flags & NET_IF_POINTOPOINT) ? " peer " : " brd ");
      print_mac(l->brd);
    }
  }
  putchar('\n');
}

#if FEATURE_IP_LINK_SET
static int
on_off(const char *s, const char *what)
{
  if (!strcmp(s, "on"))
    return 1;
  if (!strcmp(s, "off"))
    return 0;
  bad_arg(what, s);
  return 0;
}

static void
parse_mac(const char *str, unsigned char mac[6])
{
  unsigned int val;
  int          i;
  const char  *p = str;

  for (i = 0; i < 6; i++) {
    if (i > 0) {
      if (*p != ':')
        eprintf("invalid mac address: %s\n", str);
      p++;
    }
    if (sscanf(p, "%2x", &val) != 1)
      eprintf("invalid mac address: %s\n", str);
    mac[i] = val;
    p += 2;
  }
}

static void
link_set(char **argv)
{
  static const char *const keys[] = {
      "up",
      "down",
      "arp",
      "multicast",
      "allmulticast",
      "promisc",
      "mtu",
      "name",
      "qlen",
      "txqueuelen",
      "address",
      "master",
      "nomaster",
      "dev",
      "netns",
      NULL
  };
  const char *dev = NULL;
  int         i;

  for (i = 0; argv[i]; i++) {
    int k = word(argv[i], keys);

    if (k < 0) {
      if (dev)
        usage();
      dev = argv[i];
      continue;
    }
    switch (k) {
      case 0:
        if (!dev || net_set_flags(dev, NET_IF_UP, 1) < 0)
          eprintf("ip link set up:");
        break;
      case 1:
        if (!dev || net_set_flags(dev, NET_IF_UP, 0) < 0)
          eprintf("ip link set down:");
        break;
      case 2:
        if (net_set_flags(dev, NET_IF_NOARP, !on_off(arg_next(argv, &i), "arp")) < 0)
          eprintf("ip link set arp:");
        break;
      case 3:
        if (net_set_flags(dev, NET_IF_MULTICAST, on_off(arg_next(argv, &i), "multicast")) < 0)
          eprintf("ip link set multicast:");
        break;
      case 4:
        if (net_set_flags(dev, NET_IF_ALLMULTI, on_off(arg_next(argv, &i), "allmulticast")) < 0)
          eprintf("ip link set allmulticast:");
        break;
      case 5:
        if (net_set_flags(dev, NET_IF_PROMISC, on_off(arg_next(argv, &i), "promisc")) < 0)
          eprintf("ip link set promisc:");
        break;
      case 6:
        if (net_set_mtu(dev, number(arg_next(argv, &i), "mtu")) < 0)
          eprintf("ip link set mtu:");
        break;
      case 7:
        if (net_set_name(dev, arg_next(argv, &i)) < 0)
          eprintf("ip link set name:");
        dev = argv[i];
        break;
      case 8:
      case 9:
        if (net_set_txqueuelen(dev, number(arg_next(argv, &i), "qlen")) < 0)
          eprintf("ip link set qlen:");
        break;
      case 10: {
        unsigned char mac[6];

        parse_mac(arg_next(argv, &i), mac);
        if (net_set_mac(dev, mac) < 0)
          eprintf("ip link set address:");
        break;
      }
      case 11:
        if (net_link_set_master(dev, arg_next(argv, &i)) < 0)
          eprintf("ip link set master:");
        break;
      case 12:
        if (net_link_set_master(dev, "") < 0)
          eprintf("ip link set nomaster:");
        break;
      case 13:
        dev = arg_next(argv, &i);
        break;
      default:
        eprintf("ip link set netns: not supported\n");
    }
  }
  if (!dev)
    usage();
}

static void
link_add(char **argv)
{
  const char   *name = NULL, *kind = NULL, *device = NULL;
  unsigned char mac[6];
  int           has_mac = 0, under = 0, id = 0, i;

  for (i = 0; argv[i]; i++) {
    if (!strcmp(argv[i], "link")) {
      under = index_of(arg_next(argv, &i));
    } else if (!strcmp(argv[i], "type")) {
      kind = arg_next(argv, &i);
    } else if (!strcmp(argv[i], "device")) {
      device = arg_next(argv, &i);
    } else if (!strcmp(argv[i], "address")) {
      parse_mac(arg_next(argv, &i), mac);
      has_mac = 1;
    } else if (!strcmp(argv[i], "name") || !strcmp(argv[i], "dev")) {
      name = arg_next(argv, &i);
    } else if (!strcmp(argv[i], "id")) {
      id = number(arg_next(argv, &i), "id");
    } else if (!strcmp(argv[i], "table")) {
      id = number(arg_next(argv, &i), "table");
    } else if (!name) {
      name = argv[i];
    } else {
      eprintf("ip link add: unknown argument \"%s\"\n", argv[i]);
    }
  }
  if (!name || !kind || (device && strcmp(kind, "wlan")))
    usage();
  /* a wireless link is made on a radio, which is no link to be under */
  if ((device ? wlan_add(name, device) : net_link_add(name, kind, under, id)) < 0)
    eprintf("ip link add %s:", name);
  if (has_mac && net_set_mac(name, mac) < 0)
    eprintf("ip link set address:");
}

static void
link_del(char **argv)
{
  const char *name = NULL;
  int         i;

  for (i = 0; argv[i]; i++) {
    if (!strcmp(argv[i], "type")) {
      arg_next(argv, &i);
    } else if (!strcmp(argv[i], "dev")) {
      name = arg_next(argv, &i);
    } else if (!name) {
      name = argv[i];
    } else {
      usage();
    }
  }
  if (!name)
    usage();
  if (net_link_del(name) < 0)
    eprintf("ip link delete %s:", name);
}
#endif

static int
do_link(char **argv)
{
  static const char *const cmds[] = {"show", "list", "lst", "set", "add", "delete", "del", NULL};
  struct links             ls;
  int                      c = argv[0] ? word(argv[0], cmds) : 0, only = 0;
  size_t                   i;

  if (argv[0] && c < 0)
    c = -2;
  switch (c) {
#if FEATURE_IP_LINK_SET
    case 3:
      link_set(argv + 1);
      return 0;
    case 4:
      link_add(argv + 1);
      return 0;
    case 5:
    case 6:
      link_del(argv + 1);
      return 0;
#endif
    case 0:
    case 1:
    case 2:
      break;
    default:
      usage();
  }
  if (argv[0] && argv[1]) {
    char **a = argv + 1;

    if (!strcmp(*a, "dev") || !strcmp(*a, "dev"))
      a++;
    if (!*a)
      usage();
    only = index_of(*a);
  }
  links_load(&ls);
  for (i = 0; i < ls.n; i++)
    if (!only || ls.v[i].index == only)
      print_link(&ls.v[i], &ls);
  free(ls.v);
  return 0;
}

/* address */

struct addr_filter {
  int            index;
  int            scope;
  int            scope_given;
  struct NetAddr pfx;
  int            pfx_len;
  const char    *label;
  int            up;
};

struct addrs {
  struct NetAddrEntry *v;
  size_t               n;
};

static int
addr_keep(const struct NetAddrEntry *a, void *arg)
{
  struct addrs *as = arg;

  as->v          = ereallocarray(as->v, as->n + 1, sizeof *as->v);
  as->v[as->n++] = *a;
  return 0;
}

static int
addr_selected(const struct NetAddrEntry *a, const struct addr_filter *f, const struct links *ls)
{
  const struct NetLink *l = link_by_index(ls, a->index);

  if (want_family != AF_UNSPEC && want_family != a->family)
    return 0;
  if (f->index && f->index != a->index)
    return 0;
  if (f->scope_given && f->scope != a->scope)
    return 0;
  if (f->up && (!l || !(l->flags & NET_IF_UP)))
    return 0;
  if (f->pfx.family && !addr_in(&a->local, &f->pfx, f->pfx_len))
    return 0;
  if (f->label) {
    const char *label = a->label[0] ? a->label : l ? l->name : "";

    if (fnmatch(f->label, label, 0) != 0)
      return 0;
  }
  return 1;
}

static void
print_addr(const struct NetAddrEntry *a, const struct links *ls)
{
  const struct NetLink *l     = link_by_index(ls, a->index);
  unsigned int          flags = a->flags;
  char                  buf[INET6_ADDRSTRLEN], scope[16];

  if (oneline)
    printf("%u: %s", a->index, l ? l->name : "?");
  printf(a->family == AF_INET ? "    inet " : "    inet6 ");
  printf("%s", net_addr_str(&a->local, buf, sizeof buf));
  if (!a->peer.family || !memcmp(a->peer.b, a->local.b, a->family == AF_INET ? 4 : 16))
    printf("/%d ", a->prefix);
  else
    printf(" peer %s/%d ", net_addr_str(&a->peer, buf, sizeof buf), a->prefix);
  if (a->brd.family)
    printf("brd %s ", net_addr_str(&a->brd, buf, sizeof buf));
  printf("scope %s ", scope_name(a->scope, scope, sizeof scope));
  if (flags & 0x01)
    printf("secondary ");
  if (flags & 0x40)
    printf("tentative ");
  if (flags & 0x08)
    printf("dadfailed ");
  if (flags & 0x20)
    printf("deprecated ");
  if (!(flags & NET_ADDR_F_PERMANENT))
    printf("dynamic ");
  if (flags & NET_ADDR_F_NOPREFIXROUTE)
    printf("noprefixroute ");
  flags &= ~(0x01u | 0x40u | 0x08u | 0x20u | NET_ADDR_F_PERMANENT | NET_ADDR_F_NOPREFIXROUTE);
  if (flags)
    printf("flags %02x ", flags);
  if (a->label[0])
    printf("%s", a->label);
  if (a->valid || a->preferred) {
    char life[64];

    printf("%c       ", sl);
    if (a->valid == NET_FOREVER)
      snprintf(life, sizeof life, "valid_lft forever");
    else
      snprintf(life, sizeof life, "valid_lft %usec", a->valid);
    printf("%s", life);
    if (a->preferred == NET_FOREVER)
      printf(" preferred_lft forever");
    else
      printf(" preferred_lft %usec", a->preferred);
  }
  putchar('\n');
}

static void
addr_filter_parse(char **argv, struct addr_filter *f)
{
  static const char *const keys[] = {"to", "scope", "up", "label", "dev", NULL};
  int                      i;

  memset(f, 0, sizeof *f);
  for (i = 0; argv[i]; i++) {
    int k = word(argv[i], keys);

    if (k < 0) {
      if (argv[i + 1] && !f->pfx.family && f->index == 0) {
        /* a bare device name, as ip addr show eth0 */
        f->index = index_of(argv[i]);
        continue;
      }
      if (!f->index && !argv[i + 1]) {
        f->index = index_of(argv[i]);
        continue;
      }
      usage();
    }
    switch (k) {
      case 0:
        if (net_prefix_parse(arg_next(argv, &i), &f->pfx, &f->pfx_len, want_family) < 0)
          bad_arg("to", argv[i]);
        if (f->pfx_len < 0)
          f->pfx_len = f->pfx.family == AF_INET ? 32 : 128;
        break;
      case 1:
        f->scope       = name_parse(scopes, arg_next(argv, &i), "scope");
        f->scope_given = 1;
        break;
      case 2:
        f->up = 1;
        break;
      case 3:
        f->label = arg_next(argv, &i);
        break;
      default:
        f->index = index_of(arg_next(argv, &i));
    }
  }
}

static void
addr_show(char **argv, int flush)
{
  struct addr_filter f;
  struct links       ls;
  struct addrs       as = {NULL, 0};
  size_t             i, j;

  addr_filter_parse(argv, &f);
  if (flush && !argv[0])
    eprintf("ip addr flush: requires arguments\n");
  links_load(&ls);
  if (net_addr_each(AF_UNSPEC, addr_keep, &as) < 0)
    eprintf("ip: cannot list addresses:");
  if (flush) {
#if FEATURE_IP_ADDR_FLUSH
    for (j = 0; j < as.n; j++) {
      /* removing a primary address takes its secondaries with it: those are already gone */
      if (addr_selected(&as.v[j], &f, &ls) && net_addr_change(NET_CHANGE_DEL, &as.v[j]) < 0
          && errno != EADDRNOTAVAIL)
        eprintf("ip addr flush:");
    }
#else
    eprintf("ip addr flush: not built in\n");
#endif
    free(as.v);
    free(ls.v);
    return;
  }
  for (i = 0; i < ls.n; i++) {
    int shown = 0;

    if ((f.index && f.index != ls.v[i].index) || (f.up && !(ls.v[i].flags & NET_IF_UP)))
      continue;
    for (j = 0; j < as.n; j++) {
      if (as.v[j].index != ls.v[i].index || !addr_selected(&as.v[j], &f, &ls))
        continue;
      if (!shown && !oneline) {
        print_link(&ls.v[i], &ls);
      }
      shown = 1;
      print_addr(&as.v[j], &ls);
    }
    if (!shown && !oneline && !f.pfx.family && !f.label && !f.scope_given
        && want_family == AF_UNSPEC)
      print_link(&ls.v[i], &ls);
  }
  free(as.v);
  free(ls.v);
}

#if FEATURE_IP_ROUTE_ADD_DEL
static void
addr_modify(enum NetChange op, char **argv)
{
  static const char *const keys[] = {
      "peer", "remote", "broadcast", "brd", "label", "scope", "dev", "local", "noprefixroute", NULL
  };
  struct NetAddrEntry e;
  int                 i, have_local = 0;

  memset(&e, 0, sizeof e);
  e.scope = -1;
  e.flags = NET_ADDR_F_PERMANENT;
  for (i = 0; argv[i]; i++) {
    int k = word(argv[i], keys);

    if (k < 0 || k == 7) {
      char *s = k == 7 ? arg_next(argv, &i) : argv[i];

      if (have_local)
        usage();
      if (net_prefix_parse(s, &e.local, &e.prefix, want_family) < 0)
        bad_arg("local", s);
      e.family   = e.local.family;
      have_local = 1;
      continue;
    }
    switch (k) {
      case 0:
      case 1:
        if (net_prefix_parse(arg_next(argv, &i), &e.peer, &e.prefix, want_family) < 0)
          bad_arg("peer", argv[i]);
        break;
      case 2:
      case 3: {
        char *s = arg_next(argv, &i);

        if (!strcmp(s, "+"))
          e.brd_auto = 1;
        else if (!strcmp(s, "-"))
          e.brd_auto = -1;
        else if (net_addr_parse(s, &e.brd) < 0)
          bad_arg("broadcast", s);
        break;
      }
      case 4:
        if (strlen(arg_next(argv, &i)) >= NET_IFNAME_MAX)
          bad_arg("label", argv[i]);
        strlcpy(e.label, argv[i], sizeof e.label);
        break;
      case 5:
        e.scope = name_parse(scopes, arg_next(argv, &i), "scope");
        break;
      case 6:
        e.index = index_of(arg_next(argv, &i));
        break;
      default:
        e.flags |= NET_ADDR_F_NOPREFIXROUTE;
    }
  }
  if (!e.index || !have_local)
    usage();
  if (e.peer.family && e.peer.family != e.family)
    bad_arg("peer", "family");
  if (op == NET_CHANGE_DEL)
    e.flags = 0;
  if (net_addr_change(op, &e) < 0)
    eprintf("ip addr:");
}
#endif

static int
do_addr(char **argv)
{
  static const char *const cmds[] = {
      "show", "list", "lst", "add", "change", "chg", "replace", "delete", "del", "flush", NULL
  };
  int c = argv[0] ? word(argv[0], cmds) : 0;

  if (argv[0] && c < 0)
    usage();
  switch (c) {
    case 0:
    case 1:
    case 2:
      addr_show(argv[0] ? argv + 1 : argv, 0);
      return 0;
    case 9:
      addr_show(argv + 1, 1);
      return 0;
#if FEATURE_IP_ROUTE_ADD_DEL
    case 3:
      addr_modify(NET_CHANGE_ADD, argv + 1);
      return 0;
    case 4:
    case 5:
    case 6:
      addr_modify(NET_CHANGE_REPLACE, argv + 1);
      return 0;
    case 7:
    case 8:
      addr_modify(NET_CHANGE_DEL, argv + 1);
      return 0;
#endif
    default:
      usage();
  }
  return 1;
}

/* route */

static void
print_route(const struct NetRouteSpec *r, int table_filtered)
{
  char buf[INET6_ADDRSTRLEN], name[16];

  if (r->type != 1)
    printf("%s ", name_of(types, r->type, name, sizeof name));
  if (r->dst.family && r->prefix)
    print_prefix(&r->dst, r->prefix, 1);
  else if (r->prefix)
    print_prefix(&r->dst, r->prefix, 0);
  else
    printf("default ");
  if (r->gw.family)
    printf("via %s ", net_addr_str(&r->gw, buf, sizeof buf));
  if (r->dev[0])
    printf("dev %s ", r->dev);
  if (r->table && r->table != 254 && !table_filtered)
    printf("table %s ", name_of(tables, r->table, name, sizeof name));
  if (r->scope != NET_SCOPE_GLOBAL)
    printf("scope %s ", scope_name(r->scope, name, sizeof name));
  if (r->src.family)
    printf(" src %s ", net_addr_str(&r->src, buf, sizeof buf));
  if (r->metric >= 0)
    printf(" metric %d ", r->metric);
  if (r->onlink)
    printf("onlink ");
  putchar('\n');
}

struct route_filter {
  int            table; /* -1 every table */
  struct NetAddr root, match;
  int            root_len, match_len;
  int            dev_index;
  int            scope, scope_given;
  const char    *dev;
};

static int
route_wanted(const struct NetRouteSpec *r, const struct route_filter *f)
{
  if (want_family != AF_UNSPEC && want_family != r->family)
    return 0;
  if (f->scope_given && f->scope != r->scope)
    return 0;
  if (f->dev && strcmp(f->dev, r->dev))
    return 0;
  /* root P: routes inside P; match P: routes that P holds */
  if (f->root.family
      && (r->family != f->root.family || r->prefix < f->root_len
          || !addr_in(&r->dst, &f->root, f->root_len)))
    return 0;
  if (f->match.family
      && (r->family != f->match.family || r->prefix > f->match_len
          || !addr_in(&f->match, &r->dst, r->prefix)))
    return 0;
  return 1;
}

struct route_walk {
  const struct route_filter *f;
  int                        flush;
  int                        error;
};

static int
route_visit(const struct NetRouteSpec *r, void *arg)
{
  struct route_walk *w = arg;

  if (!route_wanted(r, w->f))
    return 0;
  if (w->flush) {
#if FEATURE_IP_ROUTE_ADD_DEL
    if (net_route_change(NET_CHANGE_DEL, r) < 0)
      w->error = errno;
#endif
    return 0;
  }
  print_route(r, w->f->table != -1 && w->f->table != 0);
  return 0;
}

static void
prefix_arg(const char *s, struct NetAddr *a, int *len)
{
  if (net_prefix_parse(s, a, len, want_family) < 0)
    bad_arg("prefix", s);
  if (*len < 0)
    *len = a->family == AF_INET6 ? 128 : 32;
}

static void
route_list(char **argv, int flush)
{
  static const char *const keys[] = {
      "protocol",
      "dev",
      "oif",
      "via",
      "table",
      "scope",
      "from",
      "to",
      "all",
      "root",
      "match",
      "exact",
      "main",
      NULL
  };
  struct route_filter f;
  struct route_walk   w;
  int                 i, family = want_family;

  memset(&f, 0, sizeof f);
  f.table = 254;
  if (flush && !argv[0])
    eprintf("\"ip route flush\" requires arguments\n");
  for (i = 0; argv[i]; i++) {
    int k = word(argv[i], keys);

    switch (k) {
      case 0:
        arg_next(argv, &i);
        break;
      case 1:
      case 2:
        f.dev = arg_next(argv, &i);
        index_of(f.dev);
        break;
      case 3:
        arg_next(argv, &i);
        break;
      case 4: {
        char *t = arg_next(argv, &i);

        f.table = !strcmp(t, "all") ? -1 : name_parse(tables, t, "table");
        break;
      }
      case 5:
        f.scope       = name_parse(scopes, arg_next(argv, &i), "scope");
        f.scope_given = 1;
        break;
      case 6:
        arg_next(argv, &i);
        break;
      default: {
        int w2 = k == 7 ? word(arg_next(argv, &i), keys) : k;

        if (w2 == 9) {
          prefix_arg(arg_next(argv, &i), &f.root, &f.root_len);
        } else if (w2 == 10) {
          prefix_arg(arg_next(argv, &i), &f.match, &f.match_len);
        } else {
          if (w2 == 11)
            arg_next(argv, &i);
          prefix_arg(argv[i], &f.root, &f.root_len);
          f.match     = f.root;
          f.match_len = f.root_len;
        }
      }
    }
  }
  /* without -6 the list is IPv4, as with busybox */
  if (family == AF_UNSPEC)
    want_family = AF_INET;
  w.f     = &f;
  w.flush = flush;
  w.error = 0;
  if (net_route_each(want_family, f.table, route_visit, &w) < 0)
    eprintf("ip route:");
  if (w.error) {
    errno = w.error;
    eprintf("ip route flush:");
  }
}

#if FEATURE_IP_ROUTE_ADD_DEL
static void
route_modify(enum NetChange op, char **argv)
{
  static const char *const keys[] = {
      "src",
      "via",
      "mtu",
      "advmss",
      "scope",
      "protocol",
      "table",
      "dev",
      "oif",
      "to",
      "metric",
      "onlink",
      "proto",
      NULL
  };
  struct NetRouteSpec r;
  int                 i, have_dst = 0;

  memset(&r, 0, sizeof r);
  r.metric = r.table = r.scope = r.proto = r.type = r.mtu = -1;
  r.prefix                                                = -1;
  for (i = 0; argv[i]; i++) {
    int k = word(argv[i], keys);

    if (k < 0 && !have_dst) {
      int t = word(
          argv[i],
          (const char *const[]){"unicast",
                                "local",
                                "broadcast",
                                "anycast",
                                "multicast",
                                "blackhole",
                                "unreachable",
                                "prohibit",
                                "throw",
                                "nat",
                                NULL}
      );

      if (t >= 0 && argv[i + 1]) {
        r.type = t + 1;
        continue;
      }
    }
    if (k < 0 || k == 9) {
      char *s = k == 9 ? arg_next(argv, &i) : argv[i];

      if (have_dst)
        usage();
      if (net_prefix_parse(s, &r.dst, &r.prefix, want_family) < 0)
        bad_arg("to", s);
      r.family = r.dst.family;
      have_dst = 1;
      continue;
    }
    switch (k) {
      case 0:
        if (net_addr_parse(arg_next(argv, &i), &r.src) < 0)
          bad_arg("src", argv[i]);
        break;
      case 1: {
        char *s = arg_next(argv, &i);

        if (!strcmp(s, "inet") || !strcmp(s, "inet6"))
          s = arg_next(argv, &i);
        if (net_addr_parse(s, &r.gw) < 0)
          bad_arg("via", s);
        break;
      }
      case 2:
        if (!strcmp(arg_next(argv, &i), "lock"))
          arg_next(argv, &i);
        r.mtu = number(argv[i], "mtu");
        break;
      case 3:
        eprintf("ip route: advmss is not supported\n");
        break;
      case 4:
        r.scope = name_parse(scopes, arg_next(argv, &i), "scope");
        break;
      case 5:
      case 12:
        r.proto = name_parse(protos, arg_next(argv, &i), "protocol");
        break;
      case 6:
        r.table = name_parse(tables, arg_next(argv, &i), "table");
        break;
      case 7:
      case 8:
        if (strlcpy(r.dev, arg_next(argv, &i), sizeof r.dev) >= sizeof r.dev)
          bad_arg("dev", argv[i]);
        break;
      case 10:
        r.metric = number(arg_next(argv, &i), "metric");
        break;
      default:
        r.onlink = 1;
    }
  }
  if (!have_dst)
    usage();
  if (r.gw.family && r.dst.family != r.gw.family)
    bad_arg("via", "address family differs from the destination");
  if (net_route_change(op, &r) < 0)
    eprintf("ip route:");
}
#endif

static void
route_get(char **argv)
{
  struct NetAddr      to;
  struct NetRouteSpec r;
  int                 i;

  if (!argv[0])
    usage();
  for (i = 0; argv[i]; i++) {
    if (!strcmp(argv[i], "from") || !strcmp(argv[i], "iif") || !strcmp(argv[i], "oif")
        || !strcmp(argv[i], "tos"))
      eprintf("ip route get: \"%s\" is not supported\n", argv[i]);
  }
  if (net_addr_parse(argv[0], &to) < 0)
    bad_arg("to", argv[0]);
  if (net_route_get(&to, &r) < 0)
    eprintf("ip route get:");
  print_route(&r, 0);
}

static int
do_route(char **argv)
{
  static const char *const cmds[] = {
      "list",
      "show",
      "flush",
      "get",
      "add",
      "append",
      "change",
      "chg",
      "delete",
      "replace",
      "test",
      "prepend",
      NULL
  };
  int c = argv[0] ? word(argv[0], cmds) : 0;

  if (!argv[0])
    route_list(argv, 0);
  else if (c < 0)
    route_list(argv, 0);
  else
    switch (c) {
      case 0:
      case 1:
        route_list(argv + 1, 0);
        break;
      case 2:
        route_list(argv + 1, 1);
        break;
      case 3:
        route_get(argv + 1);
        break;
#if FEATURE_IP_ROUTE_ADD_DEL
      case 4:
      case 11:
        route_modify(NET_CHANGE_ADD, argv + 1);
        break;
      case 5:
        route_modify(NET_CHANGE_APPEND, argv + 1);
        break;
      case 6:
      case 7:
      case 9:
        route_modify(NET_CHANGE_REPLACE, argv + 1);
        break;
      case 8:
        route_modify(NET_CHANGE_DEL, argv + 1);
        break;
      case 10:
        break;
#endif
      default:
        usage();
    }
  return 0;
}

/* rule */

static void
print_rule(const struct NetRuleSpec *s)
{
  char buf[INET6_ADDRSTRLEN], name[16];

  printf("%u:\t", s->priority);
  if (s->invert)
    printf("not ");
  printf("from ");
  if (s->from.family) {
    if (s->from_len != (s->family == AF_INET6 ? 128 : 32))
      printf("%s/%u", net_addr_str(&s->from, buf, sizeof buf), s->from_len);
    else
      printf("%s", net_addr_str(&s->from, buf, sizeof buf));
  } else if (s->from_len) {
    printf("0/%d", s->from_len);
  } else {
    printf("all");
  }
  putchar(' ');
  if (s->to.family) {
    if (s->to_len != (s->family == AF_INET6 ? 128 : 32))
      printf("to %s/%u ", net_addr_str(&s->to, buf, sizeof buf), s->to_len);
    else
      printf("to %s ", net_addr_str(&s->to, buf, sizeof buf));
  } else if (s->to_len) {
    printf("to 0/%d ", s->to_len);
  }
  if (s->tos)
    printf("tos 0x%02x ", s->tos);
  if (s->has_fwmark) {
    if (s->fwmask != 0xffffffffu)
      printf("fwmark %#x/%#x ", s->fwmark, s->fwmask);
    else
      printf("fwmark %#x ", s->fwmark);
  }
  if (s->iif[0])
    printf("iif %s ", s->iif);
  if (s->oif[0])
    printf("oif %s ", s->oif);
  if (s->table)
    printf("lookup %s ", name_of(tables, s->table, name, sizeof name));
  if (s->type != 1)
    printf("%s", name_of(types, s->type == 6 ? 6 : s->type, name, sizeof name));
  putchar('\n');
}

static int
rule_visit(const struct NetRuleSpec *s, void *arg)
{
  (void)arg;
  print_rule(s);
  return 0;
}

#if FEATURE_IP_ROUTE_ADD_DEL
static void
rule_modify(enum NetChange op, char **argv)
{
  static const char *const keys[] = {
      "from",
      "to",
      "preference",
      "order",
      "priority",
      "tos",
      "fwmark",
      "table",
      "lookup",
      "dev",
      "iif",
      "oif",
      "not",
      "prohibit",
      "reject",
      "unreachable",
      "blackhole",
      NULL
  };
  struct NetRuleSpec s;
  int                i;

  memset(&s, 0, sizeof s);
  s.family   = want_family == AF_INET6 ? AF_INET6 : AF_INET;
  s.from_len = s.to_len = -1;
  for (i = 0; argv[i]; i++) {
    int k = word(argv[i], keys);

    switch (k) {
      case 0:
      case 1: {
        struct NetAddr *a   = k == 0 ? &s.from : &s.to;
        int            *len = k == 0 ? &s.from_len : &s.to_len;
        char           *p   = arg_next(argv, &i);

        if (!strcmp(p, "all")) {
          *len = 0;
          break;
        }
        if (net_prefix_parse(p, a, len, 0) < 0)
          bad_arg(k == 0 ? "from" : "to", p);
        s.family = a->family;
        break;
      }
      case 2:
      case 3:
      case 4:
        s.priority = number(arg_next(argv, &i), "preference");
        break;
      case 5:
        s.tos = number(arg_next(argv, &i), "tos");
        break;
      case 6: {
        char *p = arg_next(argv, &i), *slash = strchr(p, '/');

        if (slash)
          *slash = '\0';
        s.fwmark     = strtoul(p, NULL, 0);
        s.fwmask     = slash ? strtoul(slash + 1, NULL, 0) : 0xffffffffu;
        s.has_fwmark = 1;
        break;
      }
      case 7:
      case 8:
        s.table = name_parse(tables, arg_next(argv, &i), "table");
        break;
      case 9:
      case 10:
        strlcpy(s.iif, arg_next(argv, &i), sizeof s.iif);
        break;
      case 11:
        strlcpy(s.oif, arg_next(argv, &i), sizeof s.oif);
        break;
      case 12:
        s.invert = 1;
        break;
      case 13:
        s.type = 8;
        break;
      case 14:
      case 15:
        s.type = 7;
        break;
      case 16:
        s.type = 6;
        break;
      default:
        usage();
    }
  }
  if (net_rule_change(op, &s) < 0)
    eprintf("ip rule:");
}
#endif

static int
do_rule(char **argv)
{
  static const char *const cmds[] = {"list", "show", "add", "delete", "del", NULL};
  int                      c      = argv[0] ? word(argv[0], cmds) : 0;

  if (argv[0] && c < 0)
    usage();
  switch (c) {
    case 0:
    case 1:
      if (argv[0] && argv[1])
        usage();
      if (net_rule_each(want_family == AF_UNSPEC ? AF_INET : want_family, rule_visit, NULL) < 0)
        eprintf("ip rule:");
      return 0;
#if FEATURE_IP_ROUTE_ADD_DEL
    case 2:
      rule_modify(NET_CHANGE_ADD, argv + 1);
      return 0;
    case 3:
    case 4:
      rule_modify(NET_CHANGE_DEL, argv + 1);
      return 0;
#endif
    default:
      usage();
  }
  return 1;
}

// ?man ip: show or configure devices, addresses, routes and rules
// ?man arguments: address | route | link | rule [args ...]
// ?man The syntax and the output of busybox's ip, which are iproute2's. An object name and a
// ?man command may be shortened to what is unambiguous (a, ro, li, ru, add, del).
// ?man -4: Show only IPv4 addresses and routes.
// ?man -6: Show only IPv6 addresses and routes.
// ?man -0: Show links only.
// ?man -f inet|inet6|link: Show only that family.
// ?man -o: Write one line for each thing shown.
// ?man ### address show [dev <device>] [scope <scope>] [to <prefix>] [label <pattern>] [up]
// ?man List addresses with their links.
// ?man ### address add | change | replace | del <prefix> [peer <prefix>] [broadcast <addr> | + | -] [label <name>] [scope <scope>] [noprefixroute] dev <device>
// ?man Add, replace or remove an address. A link may hold many, of both families.
// ?man ### address flush [dev <device>] [scope <scope>] [to <prefix>] [label <pattern>]
// ?man Remove the addresses that match.
// ?man ### link show [<device>]
// ?man List links.
// ?man ### link set <device> [up | down | arp on|off | multicast on|off | allmulticast on|off | promisc on|off | mtu <n> | name <name> | qlen <n> | address <mac> | master <device> | nomaster]
// ?man Change a link.
// ?man ### link add [link <device>] <name> [address <mac>] type <type> [id <vlan id> | table <vrf table>]
// ?man ### link add <name> type wlan device <radio>
// ?man Make a link: dummy, bridge, vlan, wireguard, vrf and the like, where the system has them.
// ?man ### link del <name>
// ?man Remove a link.
// ?man ### route [show | list] [root <prefix>] [match <prefix>] [exact <prefix>] [dev <device>] [scope <scope>] [table <table> | all]
// ?man List routes: the main table, IPv4 unless -6 is given.
// ?man ### route add | append | change | replace | del [<type>] <prefix> [via <addr>] [dev <device>] [src <addr>] [metric <n>] [table <table>] [scope <scope>] [proto <proto>] [mtu <n>] [onlink]
// ?man Change a route. <prefix> is an address, a/n or default.
// ?man ### route get <addr>
// ?man Show the route an address takes.
// ?man ### route flush <selector>
// ?man Remove the routes that match.
// ?man ### rule [list]
// ?man List the policy rules.
// ?man ### rule add | del [not] [from <prefix>] [to <prefix>] [tos <n>] [fwmark <n>[/<mask>]] [iif <device>] [oif <device>] [pref <n>] [table <table>] [prohibit | unreachable | blackhole]
// ?man Add or remove a policy rule.
int
main(int argc, char *argv[])
{
  static const char *const objects[] = {"address", "route", "r", "link", "rule", NULL};

  ARGBEGIN
  {
    case '4':
      want_family = AF_INET;
      break;
    case '6':
      want_family = AF_INET6;
      break;
    case '0':
      want_family = NET_AF_LINK;
      break;
    case 'o':
      oneline = 1;
      sl      = '\\';
      break;
    case 'f': {
      char *f = EARGF(usage());

      if (!strcmp(f, "inet"))
        want_family = AF_INET;
      else if (!strcmp(f, "inet6"))
        want_family = AF_INET6;
      else if (!strcmp(f, "link"))
        want_family = NET_AF_LINK;
      else
        bad_arg("family", f);
      break;
    }
    default:
      usage();
  }
  ARGEND

  if (argc == 0)
    usage();
  switch (word(argv[0], objects)) {
    case 0:
      return do_addr(argv + 1);
    case 1:
    case 2:
      return do_route(argv + 1);
    case 3:
      return do_link(argv + 1);
    case 4:
      return do_rule(argv + 1);
    default:
      usage();
  }
  return 1;
}
