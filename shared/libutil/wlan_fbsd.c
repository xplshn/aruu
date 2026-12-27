/* see LICENSE file for copyright and license details */
#include "../source.h"
#include "../net.h"
#include "../util.h"
#include "../wlan.h"

#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <net/if.h>
#include <net80211/ieee80211_ioctl.h>
#include <unistd.h>

/* net80211 clones a link in station mode on one of the devices of the sysctl net.wlan.devices */
int
wlan_add(const char *name, const char *device)
{
  struct ieee80211_clone_params parent;
  struct ifreq                  ifr;
  int                           s, r, e;

  memset(&parent, 0, sizeof parent);
  if (strlcpy(parent.icp_parent, device, sizeof parent.icp_parent) >= sizeof parent.icp_parent) {
    errno = ENAMETOOLONG;
    return -1;
  }
  parent.icp_opmode = IEEE80211_M_STA;
  memset(&ifr, 0, sizeof ifr);
  strlcpy(ifr.ifr_name, "wlan", sizeof ifr.ifr_name);
  ifr.ifr_data = (void *)&parent;
  if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0)
    return -1;
  r = ioctl(s, SIOCIFCREATE2, &ifr);
  e = errno;
  close(s);
  errno = e;
  if (r < 0)
    return -1;
  if (strcmp(ifr.ifr_name, name) && net_set_name(ifr.ifr_name, name) < 0) {
    e = errno;
    if (net_link_del(ifr.ifr_name) < 0)
      weprintf("%s stays:", ifr.ifr_name);
    errno = e;
    return -1;
  }
  return 0;
}
