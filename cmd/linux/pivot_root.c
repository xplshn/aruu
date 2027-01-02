/* see LICENSE file for copyright and license details */

#if FEATURE_LINUX_SYSCALL
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif
#include <sys/syscall.h>

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s new-root put-old\n", argv0);
}

// ?man pivot_root: change the root filesystem
// ?man arguments: new-root put-old
// ?man Change the root filesystem of the current process.
int
main(int argc, char *argv[])
{
  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND;

  if (argc < 2)
    usage();

  if (syscall(SYS_pivot_root, argv[0], argv[1]) < 0)
    eprintf("pivot_root:");

  return 0;
}
