/* see LICENSE file for copyright and license details */

#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s [-u] [file ...]\n", argv0);
}

// ?man messages: cat_man.msg
// ?man cat: @cat_man_summary
// ?man arguments: [file ...]
// ?man @cat_man_reads
// ?man
// ?man @cat_man_stdin
// ?man
// ?man ## SEE ALSO
// ?man cp(1), dd(1)
// ?man ## DIAGNOSTICS
// ?man @cat_man_status
// ?man ## STANDARDS
// ?man ### POSIX.1-2008
// ?man [x] @cat_man_posix_order
// ?man [x] @cat_man_posix_u
// ?man [x] @cat_man_posix_none
// ?man [x] @cat_man_posix_dash
// ?man [x] @cat_man_posix_types
// ?man [x] @cat_man_posix_streams
// ?man [x] @cat_man_posix_status
// ?man ## BUGS
// ?man @cat_man_bugs
// ?man ## HISTORY
// ?man @cat_man_first
// ?man
// ?man @cat_man_v3
// ?man
// ?man @cat_man_u_history
int
main(int argc, char *argv[])
{
  int fd, ret = 0;

  ARGBEGIN
  {
    case 'u':
      // ?man -u: @cat_man_u
      break;
    default:
      usage();
  }
  ARGEND

  if (!argc) {
    if (concat(0, "<stdin>", 1, "<stdout>") < 0)
      ret = 1;
  } else {
    for (; *argv; argc--, argv++) {
      if (!strcmp(*argv, "-")) {
        *argv = "<stdin>";
        fd    = 0;
      } else if ((fd = open(*argv, O_RDONLY)) < 0) {
        weprintf("open %s:", *argv);
        ret = 1;
        continue;
      }
      switch (concat(fd, *argv, 1, "<stdout>")) {
        case -1:
          ret = 1;
          break;
        case -2:
          return 1; /* exit on write error */
      }
      if (fd != 0)
        close(fd);
    }
  }

  return ret;
}
