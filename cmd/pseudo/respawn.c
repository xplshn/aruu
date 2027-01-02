/* see LICENSE file for copyright and license details */

#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "util.h"
#include "wexec.h"

static void
sigterm(int sig)
{
  if (sig == SIGTERM) {
    kill(0, SIGTERM);
    _exit(0);
  }
}

static void
usage(void)
{
  eprintf("usage: %s [-l fifo] [-d N] cmd [args...]\n", argv0);
}

// ?man respawn: restart command on exit
// ?man arguments: cmd [args ...]
// ?man Run a command and restart it automatically when it exits.
int
main(int argc, char *argv[])
{
  char         *fifo  = NULL;
  unsigned int  delay = 0;
  pid_t         pid;
  char          buf[BUFSIZ];
  int           savederrno;
  ssize_t       n;
  struct pollfd pollset[1];
  int           polln;

  ARGBEGIN
  {
    // ?man -d seconds: Wait this long before running the command again.
    case 'd':
      delay = estrtol(EARGF(usage()), 0);
      break;
    // ?man -l fifo: Run the command again when something is written to the FIFO.
    case 'l':
      fifo = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND;

  if (argc < 1)
    usage();

  if (fifo && delay > 0)
    usage();

  setsid();

  signal(SIGTERM, sigterm);

  if (fifo) {
    pollset->fd = open(fifo, O_RDONLY | O_NONBLOCK);
    if (pollset->fd < 0)
      eprintf("open %s:", fifo);
    pollset->events = POLLIN;
  }

  while (1) {
    if (fifo) {
      pollset->revents = 0;
      polln            = poll(pollset, 1, -1);
      if (polln <= 0) {
        if (polln == 0 || errno == EAGAIN)
          continue;
        eprintf("poll:");
      }
      while ((n = read(pollset->fd, buf, sizeof(buf))) > 0)
        ;
      if (n < 0)
        if (errno != EAGAIN)
          eprintf("read %s:", fifo);
      if (n == 0) {
        close(pollset->fd);
        pollset->fd = open(fifo, O_RDONLY | O_NONBLOCK);
        if (pollset->fd < 0)
          eprintf("open %s:", fifo);
        pollset->events = POLLIN;
      }
    }
    pid = fork();
    if (pid < 0)
      eprintf("fork:");
    switch (pid) {
      case 0:
        wexecvp_self(argv[0], argv);
        savederrno = errno;
        weprintf("wexecvp %s:", argv[0]);
        _exit(savederrno == ENOENT ? 127 : 126);
        break;
      default:
        waitpid(pid, NULL, 0);
        break;
    }
    if (!fifo)
      sleep(delay);
  }
  /* not reachable */
  return 0;
}
