/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <string.h>
#include <sys/ioctl.h>
#include <net/if_var.h>
#include <netinet/in.h>
#include <netinet6/in6_var.h>

#include "../../util.h"

int
net_bsd_addr6(enum NetChange op, const struct NetAddrEntry *e, const char *name)
{
  struct in6_aliasreq req;

  memset(&req, 0, sizeof req);
  strlcpy(req.ifra_name, name, sizeof req.ifra_name);
  net_bsd_sa_from_addr(&e->local, &req.ifra_addr);
  if (op == NET_CHANGE_DEL)
    return net_bsd_ctl6(SIOCDIFADDR_IN6, &req);
  net_bsd_sa_mask(AF_INET6, e->prefix, &req.ifra_prefixmask);
  req.ifra_lifetime.ia6t_vltime = req.ifra_lifetime.ia6t_pltime = NET_FOREVER;
  return net_bsd_ctl6(SIOCAIFADDR_IN6, &req);
}
