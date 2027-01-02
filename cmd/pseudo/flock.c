/* see LICENSE file for copyright and license details */

#include "source.h"

#include <sys/file.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#include "util.h"
#include "wexec.h"

static void
usage(void)
{
  eprintf("usage: %s [-nosux] file cmd [arg ...]\n", argv0);
}

// ?man flock: manage locks
// ?man arguments: file cmd [arg ...]
// ?man Acquire or release locks from shell scripts.
int
main(int argc, char *argv[])
{
  int   fd, status, savederrno, flags = LOCK_EX, nonblk = 0, oflag = 0;
  pid_t pid;

  ARGBEGIN
  {
    // ?man -n: Fail at once when the lock is held.
    case 'n':
      nonblk = LOCK_NB;
      break;
    // ?man -o: Close the lock before running the command.
    case 'o':
      oflag = 1;
      break;
    // ?man -s: Take a shared lock.
    case 's':
      flags = LOCK_SH;
      break;
    // ?man -u: Release the lock.
    case 'u':
      flags = LOCK_UN;
      break;
    // ?man -x: Take an exclusive lock, which is the default.
    case 'x':
      flags = LOCK_EX;
      break;
    default:
      usage();
  }
  ARGEND

  if (argc < 2)
    usage();

  if ((fd = open(*argv, O_RDONLY | O_CREAT, 0644)) < 0)
    eprintf("open %s:", *argv);

  if (flock(fd, flags | nonblk)) {
    if (nonblk && errno == EWOULDBLOCK)
      return 1;
    eprintf("flock:");
  }

  switch ((pid = fork())) {
    case -1:
      eprintf("fork:");
      /* fallthrough */
    case 0:
      if (oflag && close(fd) < 0)
        eprintf("close:");
      argv++;
      wexecvp_self(*argv, argv);
      savederrno = errno;
      weprintf("wexecvp %s:", *argv);
      _exit(126 + (savederrno == ENOENT));
    default:
      break;
  }
  if (waitpid(pid, &status, 0) < 0)
    eprintf("waitpid:");

  if (close(fd) < 0)
    eprintf("close:");

  if (WIFSIGNALED(status))
    return 128 + WTERMSIG(status);
  if (WIFEXITED(status))
    return WEXITSTATUS(status);

  return 0;
}
