/* see LICENSE file for copyright and license details */

#include <termios.h>
#include <unistd.h>

#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s\n", argv0);
}

// the control characters a terminal starts with, which a program that died may have left changed
static void
defaults(struct termios *t)
{
  t->c_cc[VINTR]  = 'C' - '@';
  t->c_cc[VQUIT]  = '\\' - '@';
  t->c_cc[VERASE] = 127;
  t->c_cc[VKILL]  = 'U' - '@';
  t->c_cc[VEOF]   = 'D' - '@';
  t->c_cc[VSUSP]  = 'Z' - '@';
  t->c_cc[VSTART] = 'Q' - '@';
  t->c_cc[VSTOP]  = 'S' - '@';
  t->c_cc[VMIN]   = 1;
  t->c_cc[VTIME]  = 0;
}

// ?man reset: put a terminal back in order
// ?man Give the terminal its usual line settings again and send it a full reset, which clears the screen, after a program left it unreadable. The terminal is the one on standard error, so a redirected output does not matter.
int
main(int argc, char *argv[])
{
  static const char full[] = "\033c";
  struct termios    t;

  argv0 = argv[0], argc--, argv++;

  if (argc)
    usage();

  if (tcgetattr(STDERR_FILENO, &t) < 0)
    eprintf("tcgetattr:");

  t.c_iflag &= ~(tcflag_t)(IGNBRK | INLCR | IGNCR | ISTRIP | IXOFF);
  t.c_iflag |= BRKINT | ICRNL | IXON;
  t.c_oflag |= OPOST | ONLCR;
  t.c_cflag |= CREAD;
  t.c_lflag &= ~(tcflag_t)(ECHONL | NOFLSH | TOSTOP);
  t.c_lflag |= ISIG | ICANON | IEXTEN | ECHO | ECHOE | ECHOK;
  defaults(&t);

  if (tcsetattr(STDERR_FILENO, TCSADRAIN, &t) < 0)
    eprintf("tcsetattr:");
  if (write(STDERR_FILENO, full, sizeof full - 1) != (ssize_t)(sizeof full - 1))
    eprintf("write:");

  return 0;
}
