#ifndef NET_H
#define NET_H

#include <netinet/in.h>
#include <sys/socket.h>
#include <stddef.h>
#include <sys/types.h>

#define NET_IFNAME_MAX       16

/* which backend a system gets: rtnetlink on Linux, routing sockets on the BSDs, none elsewhere.
 * ARUU_FORCE_POSIX asks for none */
#if defined(__linux__) && !defined(ARUU_FORCE_POSIX)
#define ARUU_NET_LINUX 1
#elif (defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__) || defined(__DragonFly__) \
       || defined(__APPLE__))                                                                       \
    && !defined(ARUU_FORCE_POSIX)
#define ARUU_NET_BSD 1
#endif

enum NetInterfaceFlag {
  NET_IF_UP          = 0x00000001,
  NET_IF_BROADCAST   = 0x00000002,
  NET_IF_DEBUG       = 0x00000004,
  NET_IF_LOOPBACK    = 0x00000008,
  NET_IF_POINTOPOINT = 0x00000010,
  NET_IF_RUNNING     = 0x00000020,
  NET_IF_NOARP       = 0x00000040,
  NET_IF_PROMISC     = 0x00000080,
  NET_IF_ALLMULTI    = 0x00000100,
  NET_IF_MULTICAST   = 0x00000200,
};

struct NetStats {
  unsigned long long rx_bytes;
  unsigned long long rx_packets;
  unsigned long long rx_errs;
  unsigned long long rx_drop;
  unsigned long long tx_bytes;
  unsigned long long tx_packets;
  unsigned long long tx_errs;
  unsigned long long tx_drop;
};

struct NetInterface {
  char                name[NET_IFNAME_MAX];
  unsigned int        flags;
  int                 mtu;
  int                 metric;
  unsigned char       mac[6];
  int                 has_mac;
  struct sockaddr_in  ipv4_addr;
  int                 has_ipv4;
  struct sockaddr_in  ipv4_mask;
  struct sockaddr_in  ipv4_brd;
  struct sockaddr_in6 ipv6_addr;
  int                 has_ipv6;
  unsigned int        ipv6_scope;
  unsigned int        ipv6_prefix;
};

int net_get_interfaces(struct NetInterface **, int *);
int net_get_stats(const char *, struct NetStats *);
int net_set_flags(const char *, unsigned int, int);
int net_set_mtu(const char *, int);
int net_set_metric(const char *, int);
int net_set_mac(const char *, const unsigned char *);
int net_set_mask(const char *, const char *);
int net_set_broadcast(const char *, const char *);
int net_set_dstaddr(const char *, const char *);
int net_add_addr(const char *, const char *, int);
int net_set_txqueuelen(const char *, int);
int net_set_name(const char *, const char *);
int net_tun_open(void);
int net_tun_attach(int, char *, size_t, int);
int net_tun_persist(int, int);
int net_tun_owner(int, uid_t);
int net_bind_device(int, const char *);
int net_get_hwaddr(int, const char *, unsigned char *, size_t);
int
net_set_lease(const char *, const unsigned char[4], const unsigned char[4], const unsigned char[4]);

/* what ip(8) does and the ioctls above cannot: both address families, many addresses on a link,
 * links made and removed, routes, rules. every call returns 0, or -1 with errno; ENOTSUP
 * says the system has no such thing (policy rules, bridges and tables are not everywhere) */

#define NET_ADDR_MAX 16
#define NET_LLTYPE_MAX 16

/* family is AF_INET or AF_INET6, 0 for none */
struct NetAddr {
  int           family;
  unsigned char b[NET_ADDR_MAX];
};

struct NetLink {
  int           index;
  char          name[NET_IFNAME_MAX];
  char          kind[NET_IFNAME_MAX];     /* what made it: bridge, vlan, wireguard; "" for a device */
  char          lltype[NET_LLTYPE_MAX];   /* ether, loopback, none, ppp: what ip prints after link/ */
  char          qdisc[NET_IFNAME_MAX];
  unsigned int  flags;                    /* NetInterfaceFlag bits, and NET_IF_LOWER_UP */
  int           mtu;
  int           qlen;
  int           master;                   /* index of the bridge it is in, 0 for none */
  int           link;                     /* index of the link under it (a vlan), -1 for none given */
  int           state;                    /* enum NetLinkState */
  unsigned char mac[6];
  int           has_mac;
  unsigned char brd[6];
  int           has_brd;
};

enum NetLinkState {
  NET_STATE_UNKNOWN,
  NET_STATE_NOTPRESENT,
  NET_STATE_DOWN,
  NET_STATE_LOWERLAYERDOWN,
  NET_STATE_TESTING,
  NET_STATE_DORMANT,
  NET_STATE_UP,
};

#define NET_IF_LOWER_UP 0x00001000
#define NET_FOREVER     0xffffffffu

/* the family of -0 and -f link: no system gives a link layer the same AF_ number */
#define NET_AF_LINK     (-2)

enum NetScope {
  NET_SCOPE_GLOBAL = 0,
  NET_SCOPE_SITE   = 200,
  NET_SCOPE_LINK   = 253,
  NET_SCOPE_HOST   = 254,
  NET_SCOPE_NOWHERE = 255,
};

/* an address as the system holds it, and the one to give it. what is not given is 0 or family 0;
 * the scope -1 asks for the usual one */
struct NetAddrEntry {
  int            family;
  int            index;
  int            prefix;
  int            scope;
  unsigned int   flags;
  unsigned int   valid;
  unsigned int   preferred;
  struct NetAddr local;
  struct NetAddr peer;
  struct NetAddr brd;
  int            brd_auto;     /* broadcast + or - on the line: the usual one for the prefix */
  char           label[NET_IFNAME_MAX];
};

#define NET_ADDR_F_PERMANENT    0x80
#define NET_ADDR_F_NOPREFIXROUTE 0x200

/* a route to ask for or one found; -1 is "not given" in the numbers */
struct NetRouteSpec {
  struct NetAddr dst;
  struct NetAddr gw;
  struct NetAddr src;
  int            family;
  int            prefix;
  char           dev[NET_IFNAME_MAX];
  int            metric;
  int            table;
  int            scope;
  int            proto;
  int            type;
  int            mtu;
  int            onlink;
};

/* a policy rule */
struct NetRuleSpec {
  struct NetAddr from;
  struct NetAddr to;
  int            family;
  int            from_len;
  int            to_len;
  unsigned int   fwmark;
  unsigned int   fwmask;
  int            has_fwmark;
  int            table;
  int            priority;
  int            type;
  int            tos;
  int            invert;
  char           iif[NET_IFNAME_MAX];
  char           oif[NET_IFNAME_MAX];
};

enum NetChange {
  NET_CHANGE_ADD,
  NET_CHANGE_REPLACE,
  NET_CHANGE_DEL,
  NET_CHANGE_APPEND,
};

int         net_addr_parse(const char *, struct NetAddr *);
const char *net_addr_str(const struct NetAddr *, char *, size_t);
/* "a/p", "default" (of a given family) or a bare address, the prefix -1 for none */
int net_prefix_parse(const char *, struct NetAddr *, int *, int);

/* kind: what to make (wireguard, dummy, bridge, vlan) and the link under it, or 0, and the vlan id */
int net_link_add(const char *, const char *, int, int);
int net_link_del(const char *);
int net_link_set_master(const char *, const char *);
int net_link_each(int (*)(const struct NetLink *, void *), void *);
int net_addr_each(int, int (*)(const struct NetAddrEntry *, void *), void *);
int net_addr_change(enum NetChange, const struct NetAddrEntry *);
/* family 0 asks for both. table 0 is the main table, -1 every table */
int net_route_each(int, int, int (*)(const struct NetRouteSpec *, void *), void *);
int net_route_change(enum NetChange, const struct NetRouteSpec *);
int net_route_get(const struct NetAddr *, struct NetRouteSpec *);
int net_rule_each(int, int (*)(const struct NetRuleSpec *, void *), void *);
int net_rule_change(enum NetChange, const struct NetRuleSpec *);

#endif
