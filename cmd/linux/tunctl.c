/* see LICENSE file for copyright and license details */

#include <sys/types.h>

#include <errno.h>
#include <limits.h>
#include <net/if.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>

#include "net.h"
#include "util.h"

static int   dflag;
static int   Tflag;
static char *owner;

static void
usage(void)
{
  eprintf("usage: %s [-dtT] [-u owner] [device]\n", argv0);
}

// ?man tunctl: configure tun/tap interfaces
// ?man arguments: device
// ?man Create or destroy tun/tap network interfaces.
int
main(int argc, char *argv[])
{
  char           name[NET_IFNAME_MAX];
  struct passwd *pw;
  uid_t          owner_uid = 0;
  const char    *kind;
  int            i = 0;

  ARGBEGIN
  {
    // ?man -d: Take the device away.
    case 'd':
      dflag = 1;
      break;
    // ?man -t: Make the device, which stays until it is taken away.
    case 't':
      dflag = 0;
      break;
    // ?man -T: A tap, which carries frames, and not a tun.
    case 'T':
      Tflag = 1;
      break;
    // ?man -u str: The user who may open it without privilege.
    case 'u':
      owner = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND

  if (owner) {
    pw = getpwnam(owner);
    if (!pw)
      owner_uid = estrtonum(owner, 0, UINT_MAX);
    else
      owner_uid = pw->pw_uid;
  }
  kind = Tflag ? "tap" : "tun";

  if (argc > 0)
    estrlcpy(name, argv[0], sizeof(name));
  else if (dflag)
    usage();
  else
    do
      snprintf(name, sizeof(name), "%s%d", kind, i++);
    while (if_nametoindex(name));

  if (dflag) {
    if (net_link_del(name) < 0)
      eprintf("%s:", name);
    printf("Set '%s' non-persistent\n", name);
    return 0;
  }
  if (net_link_add(name, kind, 0, 0) < 0 && errno != EEXIST)
    eprintf("%s:", name);
  if (owner && net_link_set_owner(name, owner_uid) < 0)
    eprintf("%s: owner:", name);
  printf("Set '%s' persistent and owned by %u\n", name, (unsigned)owner_uid);
  return 0;
}
