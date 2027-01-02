/* see LICENSE file for copyright and license details */

#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "aruu_paths.h"
#include "util.h"
#include "noreturn.h"

#define CONSOLE ARUU_PATH_DEVCONSOLE

#define VT_LOCKSWITCH   0x560B /* disallow vt switching */
#define VT_UNLOCKSWITCH 0x560C /* allow vt switching */

static noreturn void
usage(void)
{
  eprintf("usage: %s n | y\n", argv0);
}

// ?man vtallow: allow non-root vt access
// ?man arguments: n | y
// ?man Allow non-root users to access virtual terminal devices.
int
main(int argc, char *argv[])
{
  int fd;
  int allow = 0;

  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND;

  if (argc != 1)
    usage();

  if (!strcmp(argv[0], "y"))
    allow = 1;
  else if (!strcmp(argv[0], "n"))
    allow = 0;
  else
    usage();

  if ((fd = open(CONSOLE, O_WRONLY)) < 0)
    eprintf("open %s:", CONSOLE);
  if (ioctl(fd, allow ? VT_UNLOCKSWITCH : VT_LOCKSWITCH) < 0)
    eprintf("cannot %s VT switch:", allow ? "unlock" : "lock");
  close(fd);
  return 0;
}
