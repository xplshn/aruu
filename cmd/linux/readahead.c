/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn,
 * another libc ignores this */
#define _PMUSL_NO_WARN

#if FEATURE_LINUX_READAHEAD
#include "source.h"
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s file...\n", argv0);
}

// ?man readahead: read files into page cache
// ?man arguments: file...
// ?man Preload file contents into the page cache.
int
main(int argc, char *argv[])
{
  FILE *fp;

  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND;

  if (argc == 0)
    usage();

  for (; argc > 0; argc--, argv++) {
    if (!(fp = fopen(argv[0], "r"))) {
      weprintf("fopen %s:", argv[0]);
      continue;
    }
    if (readahead(fileno(fp), 0, -1) < 0)
      weprintf("readahead %s:", argv[0]);
    fclose(fp);
  }
  return 0;
}
