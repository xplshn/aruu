/* what net_bsd.c asks of one system, a file each: netvlan, netbridge, netaddr6, netfib (_fbsd where
 * the system has the facility, _other where it does not, which says ENOTSUP). net_bsd.c gives them
 * its ioctls */
#ifndef NET_BSD_H
#define NET_BSD_H

#include "../../net.h"

#include <stddef.h>
#include <sys/socket.h>
#include <net/if.h>

int  net_bsd_ctl(unsigned long req, void *arg);
int  net_bsd_ctl6(unsigned long req, void *arg);
void net_bsd_ifr_name(struct ifreq *ifr, const char *name);

/* a socket address made of an address, its length returned, and the mask of a prefix */
size_t net_bsd_sa_from_addr(const struct NetAddr *a, void *buf);
void   net_bsd_sa_mask(int family, int prefix, void *buf);

/* the interface a vlan sits on, 0 when none */
unsigned net_bsd_vlan_parent(const char *name);
/* the vlan just made put on its parent with its tag: -1 with errno set */
int net_bsd_vlan_set(const char *made, unsigned under, int tag);
/* a link put in the bridge master, or out of whichever holds it when master is empty */
int net_bsd_bridge_set(const char *name, const char *master);
/* an inet6 address added, replaced or removed */
int net_bsd_addr6(enum NetChange op, const struct NetAddrEntry *e, const char *name);
/* the routing table fib read by sysctl (mib[5]) and by a routing socket: ENOTSUP for any but the
 * main one where the system has one table */
int net_bsd_fib_mib(int fib, int mib[7]);
int net_bsd_fib_socket(int s, int fib);

#endif
