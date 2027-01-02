/* see LICENSE file for copyright and license details */

#include <errno.h>
#include <unistd.h>

#include "util.h"
#include "wexec.h"

static int fflag = 0;

static void
usage(void)
{
  eprintf("usage: %s [-f] cmd [arg ...]\n", argv0);
}

// ?man setsid: run in new session
// ?man arguments: cmd [arg ...]
// ?man Run a program in a new session.
int
main(int argc, char *argv[])
{
  int savederrno;

  ARGBEGIN
  {
    // ?man -f: Fork even when not the leader of a process group.
    case 'f':
      fflag = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (!argc)
    usage();

  if (fflag || getpgrp() == getpid()) {
    switch (fork()) {
      case -1:
        eprintf("fork:");
      case 0:
        break;
      default:
        return 0;
    }
  }
  if (setsid() < 0)
    eprintf("setsid:");
  wexecvp_self(argv[0], argv);
  savederrno = errno;
  weprintf("wexecvp %s:", argv[0]);

  _exit(126 + (savederrno == ENOENT));
}
