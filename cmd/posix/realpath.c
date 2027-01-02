/* see LICENSE file for copyright and license details */

#include "source.h"

#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s [-E | -e] path...\n", argv0);
}

/* a path whose last component is missing is resolved through the directory that would hold it */
static int
resolve(const char *path, int missing_ok, char *buf)
{
  char   dir[PATH_MAX], name[PATH_MAX];
  size_t n;
  int    r;

  if (realpath(path, buf))
    return 0;
  if (!missing_ok || errno != ENOENT)
    return -1;
  if (strlcpy(dir, path, sizeof dir) >= sizeof dir
      || strlcpy(name, path, sizeof name) >= sizeof name) {
    errno = ENAMETOOLONG;
    return -1;
  }
  if (!realpath(dirname(dir), buf))
    return -1;
  n = strlen(buf);
  r = snprintf(buf + n, PATH_MAX - n, "%s%s", n > 1 ? "/" : "", basename(name));
  if (r < 0 || (size_t)r >= PATH_MAX - n) {
    errno = ENAMETOOLONG;
    return -1;
  }
  return 0;
}

// ?man realpath: print resolved path
// ?man arguments: path...
// ?man Print each path with its symbolic links, dot and dot dot resolved.
int
main(int argc, char *argv[])
{
  char buf[PATH_MAX];
  int  missing_ok = 1, rc = 0;

  ARGBEGIN
  {
    // ?man -E: The last component need not exist, as without an option.
    case 'E':
      missing_ok = 1;
      break;
    // ?man -e: Every component has to exist.
    case 'e':
      missing_ok = 0;
      break;
    default:
      usage();
  }
  ARGEND

  if (!argc)
    usage();

  for (; *argv; argv++) {
    if (resolve(*argv, missing_ok, buf) < 0) {
      weprintf("%s:", *argv);
      rc = 1;
    } else {
      puts(buf);
    }
  }

  return fshut(stdout, "<stdout>") || rc;
}
