/* see LICENSE file for copyright and license details */
#include "../../source.h"
#include "net_bsd.h"

#include <errno.h>
#include <string.h>
#include <sys/sockio.h>
#include <net/if_bridgevar.h>

#include "../../util.h"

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
  return net_bsd_ctl(SIOCSDRVSPEC, &drv);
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

int
net_bsd_bridge_set(const char *name, const char *master)
{
  struct bridge_leave b = { name, 0 };

  if (master[0])
    return bridge_cmd(master, BRDGADD, name);
  if (net_link_each(bridge_try_leave, &b) < 0)
    return -1;
  if (!b.done) {
    errno = ENOENT;
    return -1;
  }
  return 0;
}
