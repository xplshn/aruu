/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <errno.h>
#include <string.h>
#include <sys/sockio.h>
#include <net/if_vlan_var.h>

#include "../../util.h"

unsigned
net_bsd_vlan_parent(const char *name)
{
  struct ifreq   ifr;
  struct vlanreq vr;

  memset(&vr, 0, sizeof vr);
  net_bsd_ifr_name(&ifr, name);
  ifr.ifr_data = (void *)&vr;
  if (net_bsd_ctl(SIOCGETVLAN, &ifr) == 0 && vr.vlr_parent[0])
    return if_nametoindex(vr.vlr_parent);
  return 0;
}

int
net_bsd_vlan_set(const char *made, unsigned under, int tag)
{
  struct ifreq   ifr;
  struct vlanreq vr;
  char           parent[IFNAMSIZ];

  memset(&vr, 0, sizeof vr);
  if (!under || !if_indextoname(under, parent)) {
    errno = EINVAL;
    return -1;
  }
  strlcpy(vr.vlr_parent, parent, sizeof vr.vlr_parent);
  vr.vlr_tag = tag;
  net_bsd_ifr_name(&ifr, made);
  ifr.ifr_data = (void *)&vr;
  return net_bsd_ctl(SIOCSETVLAN, &ifr);
}
