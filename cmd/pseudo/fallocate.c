/* see LICENSE file for copyright and license details */

#include <sys/stat.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "filesystem.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s [-o num] -l num file ...\n", argv0);
}

// ?man fallocate: preallocate file space
// ?man arguments: -l num file ...
// ?man Preallocate or deallocate space to a file.
int
main(int argc, char *argv[])
{
  int   fd, err, ret = 0;
  off_t size = 0, offset = 0;

  ARGBEGIN
  {
    // ?man -l length: Reserve this many bytes.
    case 'l':
      size = estrtonum(
          EARGF(usage()), 1, MIN((unsigned long long)LLONG_MAX, (unsigned long long)SIZE_MAX)
      );
      break;
    // ?man -o offset: Start at this many bytes into the file.
    case 'o':
      offset = estrtonum(
          EARGF(usage()), 0, MIN((unsigned long long)LLONG_MAX, (unsigned long long)SIZE_MAX)
      );
      break;
    default:
      usage();
  }
  ARGEND;

  if (!argc || !size)
    usage();

  for (; *argv; argc--, argv++) {
    if ((fd = open(*argv, O_RDWR | O_CREAT, 0644)) < 0) {
      weprintf("open %s:", *argv);
      ret = 1;
    } else if ((err = prealloc(fd, offset, size)) != 0) {
      /* it returns the error and leaves errno alone */
      errno = err;
      weprintf("prealloc %s:", *argv);
      ret = 1;
    }

    if (fd >= 0 && close(fd) < 0) {
      weprintf("close %s:", *argv);
      ret = 1;
    }
  }

  return ret;
}
