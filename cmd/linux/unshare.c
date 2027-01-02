/* see LICENSE file for copyright and license details */

/* this file is for one kernel and calls what that kernel alone has: pmusl is told not to warn,
 * another libc ignores this */
#define _PMUSL_NO_WARN

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "util.h"
#include "wexec.h"

static void
usage(void)
{
  eprintf("usage: %s [-muinpU] cmd [args...]\n", argv0);
}

// ?man unshare: run program in new namespaces
// ?man arguments: cmd [args ...]
// ?man Run a program with some namespaces unshared from the parent.
int
main(int argc, char *argv[])
{
  int flags = 0;

  ARGBEGIN
  {
    // ?man -m: Give the command mounts of its own.
    case 'm':
      flags |= CLONE_NEWNS;
      break;
    // ?man -u: Give it a host name of its own.
    case 'u':
      flags |= CLONE_NEWUTS;
      break;
    // ?man -i: Give it System V message queues, semaphores and shared memory of its own.
    case 'i':
      flags |= CLONE_NEWIPC;
      break;
    // ?man -n: Give it a network of its own.
    case 'n':
      flags |= CLONE_NEWNET;
      break;
    // ?man -p: Give its children a process table of their own.
    case 'p':
      flags |= CLONE_NEWPID;
      break;
    // ?man -U: Give it user and group ids of its own.
    case 'U':
      flags |= CLONE_NEWUSER;
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc < 1)
    usage();

  if (unshare(flags) < 0)
    eprintf("unshare:");

  if (0)
    wexecvp_self(argv[0], argv);
  eprintf("wexecvp:");

  return 0;
}
