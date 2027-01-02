/* see LICENSE file for copyright and license details */

#include <sys/types.h>
#include <sys/wait.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "sig.h"
#include "timer.h"
#include "util.h"
#include "wexec.h"

/* statuses POSIX gives timeout for itself */
#define STATUS_TIMED_OUT 124
#define STATUS_FAILED    125
#define STATUS_NO_EXEC   126
#define STATUS_NOT_FOUND 127
#define STATUS_SIGNALED  128

enum {
  TIMER_LIMIT,
  TIMER_KILL,
  TIMERS,
};

/* signals meant for the utility, which timeout passes on */
static const int passed[] = {SIGALRM, SIGHUP, SIGINT, SIGQUIT, SIGTERM};

static int sigpipefd[2];

static void
usage(void)
{
  enprintf(
      STATUS_FAILED,
      "usage: %s [-fp] [-k time] [-s signal] duration utility [argument ...]\n",
      argv0
  );
}

static void
onsignal(int sig)
{
  unsigned char c     = sig;
  int           saved = errno;

  if (write(sigpipefd[1], &c, 1) < 0) {
    /* the pipe is full, the signals in it are waiting already */
  }
  errno = saved;
}

/* a number of seconds, or of the unit its suffix names */
static struct timespec
duration(const char *s)
{
  struct timespec ts;
  char           *end;
  double          d;

  d = strtod(s, &end);
  if (end == s || !(d >= 0))
    enprintf(STATUS_FAILED, "%s: bad duration\n", s);
  switch (*end) {
    case 'd':
      d *= 24;
      /* fallthrough */
    case 'h':
      d *= 60;
      /* fallthrough */
    case 'm':
      d *= 60;
      /* fallthrough */
    case 's':
      end++;
      break;
  }
  if (*end || d > INT_MAX)
    enprintf(STATUS_FAILED, "%s: bad duration\n", s);

  ts.tv_sec  = d;
  ts.tv_nsec = (d - ts.tv_sec) * 1e9;
  return ts;
}

static void
arm(int timer, const struct timespec *ts)
{
  if ((ts->tv_sec || ts->tv_nsec) && timer_set(timer, ts) < 0)
    enprintf(STATUS_FAILED, "timer_set:");
}

/* to the utility, and unless it runs in the foreground to all it started */
static void
deliver(pid_t pid, int sig, int foreground)
{
  pid_t to = foreground ? pid : -pid;

  kill(to, sig);
  /* a stopped process takes the signal only once it runs again */
  if (sig != SIGKILL && sig != SIGCONT)
    kill(to, SIGCONT);
}

// ?man timeout: run a utility with a time limit
// ?man arguments: duration utility [argument ...]
// ?man Run utility and signal it when duration passes.
int
main(int argc, char *argv[])
{
  struct sigaction sa;
  struct timespec  limit, grace = {0};
  unsigned char    c;
  pid_t            pid;
  size_t           i;
  int foreground = 0, preserve = 0, sig = SIGTERM, timedout = 0, killed = 0, fired, status;

  ARGBEGIN
  {
    // ?man -f: Signal only the utility, which stays in the foreground.
    case 'f':
      foreground = 1;
      break;
    // ?man -p: Exit as the utility did, even when it ran out of time.
    case 'p':
      preserve = 1;
      break;
    // ?man -k time: Send KILL when the utility still runs this long after the signal.
    case 'k':
      grace = duration(EARGF(usage()));
      break;
    // ?man -s signal: The signal to send instead of TERM.
    case 's':
      if (str2sig(EARGF(usage()), &sig) < 0)
        enprintf(STATUS_FAILED, "bad signal name\n");
      break;
    default:
      usage();
  }
  ARGEND

  if (argc < 2)
    usage();
  limit = duration(argv[0]);
  argv++;

  if (pipe(sigpipefd) < 0)
    enprintf(STATUS_FAILED, "pipe:");
  for (i = 0; i < 2; i++) {
    fcntl(sigpipefd[i], F_SETFD, FD_CLOEXEC);
    fcntl(sigpipefd[i], F_SETFL, O_NONBLOCK);
  }
  if (timer_init(TIMERS) < 0)
    enprintf(STATUS_FAILED, "timer_init:");

  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = onsignal;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGCHLD, &sa, NULL);
  for (i = 0; i < LEN(passed); i++)
    sigaction(passed[i], &sa, NULL);

  switch ((pid = fork())) {
    case -1:
      enprintf(STATUS_FAILED, "fork:");
      break;
    case 0:
      if (!foreground)
        setpgid(0, 0);
      signal(SIGCHLD, SIG_DFL);
      for (i = 0; i < LEN(passed); i++)
        signal(passed[i], SIG_DFL);
      wexecvp_self(argv[0], argv);
      status = errno == ENOENT ? STATUS_NOT_FOUND : STATUS_NO_EXEC;
      weprintf("wexecvp %s:", argv[0]);
      _exit(status);
  }
  /* set here too, so a signal sent at once finds the group */
  if (!foreground)
    setpgid(pid, pid);
  arm(TIMER_LIMIT, &limit);

  for (;;) {
    if ((fired = timer_wait(sigpipefd[0])) < 0) {
      if (errno == EINTR)
        continue;
      enprintf(STATUS_FAILED, "timer_wait:");
    }
    if (fired & (1 << TIMER_LIMIT)) {
      timedout = 1;
      deliver(pid, sig, foreground);
      arm(TIMER_KILL, &grace);
    }
    if (fired & (1 << TIMER_KILL)) {
      killed = 1;
      deliver(pid, SIGKILL, foreground);
    }
    while (read(sigpipefd[0], &c, 1) == 1) {
      if (c != SIGCHLD)
        deliver(pid, c, foreground);
    }
    if (waitpid(pid, &status, WNOHANG) == pid)
      break;
  }

  if (WIFSIGNALED(status)) {
    if (timedout && !preserve && !killed && WTERMSIG(status) != SIGKILL)
      return STATUS_TIMED_OUT;
    return STATUS_SIGNALED + WTERMSIG(status);
  }
  if (timedout && !preserve)
    return STATUS_TIMED_OUT;
  return WEXITSTATUS(status);
}
