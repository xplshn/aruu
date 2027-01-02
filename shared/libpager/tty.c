/* see LICENSE file for copyright and license details */
/* the terminal which commands are typed at */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "aruu_paths.h"
#include "parts.h"
#include "redline.h"

static struct termios was;

/* commands come from the terminal standard error is on, which becomes standard input:
 * what was read there is looked at, or a file */
void
tty_open(void)
{
  int fd = isatty(2) ? 2 : open(ARUU_PATH_DEVTTY, O_RDWR);

  if (fd < 0 || dup2(fd, 0) < 0 || tcgetattr(0, &was) < 0)
    eprintf("cannot read commands from a terminal:");
  if (fd > 2)
    close(fd);
}

static void
mode(int min, int time)
{
  struct termios t = was;

  t.c_lflag &= ~(ICANON | ECHO);
  t.c_cc[VMIN]  = min;
  t.c_cc[VTIME] = time;
  if (tcsetattr(0, TCSADRAIN, &t) < 0 && errno != EINTR)
    weprintf("tcsetattr:");
}

void
tty_raw(void)
{
  mode(1, 0);
}

void
tty_cooked(void)
{
  tcsetattr(0, TCSADRAIN, &was);
}

static int
from_environment(const char *name)
{
  const char *s = getenv(name);
  char       *end;
  long        n = s ? strtol(s, &end, 10) : 0;

  return s && *s && !*end && n > 0 && n < 1 << 16 ? n : 0;
}

void
tty_size(int *rows, int *columns)
{
  if (!(*rows = from_environment("LINES")) && !(*rows = termrows(1)))
    *rows = 24;
  if (!(*columns = from_environment("COLUMNS")) && !(*columns = termcolumns(1)))
    *columns = 80;
}

size_t
tty_escape(char *s, size_t size)
{
  size_t n = 0;

  mode(0, 1); /* what follows an escape comes with it */
  while (n < size - 1 && read(0, s + n, 1) == 1) {
    n++;
    if (n > 1 && (unsigned char)s[n - 1] >= 0x40)
      break;
  }
  tty_raw();
  s[n] = '\0';
  return n;
}

int
tty_sequence(void)
{
  static const struct {
    const char *s;
    int         key;
  } keys[] = {
      {"[A", KEY_UP},
      {"OA", KEY_UP},
      {"[B", KEY_DOWN},
      {"OB", KEY_DOWN},
      {"[5~", KEY_PGUP},
      {"[6~", KEY_PGDN},
      {"[H", KEY_HOME},
      {"OH", KEY_HOME},
      {"[1~", KEY_HOME},
      {"[F", KEY_LAST},
      {"OF", KEY_LAST},
      {"[4~", KEY_LAST},
  };
  char   s[8];
  size_t i;

  tty_escape(s, sizeof(s));
  for (i = 0; i < LEN(keys); i++)
    if (!strcmp(s, keys[i].s))
      return keys[i].key;
  return '\033';
}

int
tty_key(void)
{
  unsigned char c;
  ssize_t       n = read(0, &c, 1);

  if (n < 0 && errno == EINTR)
    return KEY_NONE;
  if (n != 1)
    return KEY_END;
  return c;
}

const char *
tty_line(const char *prompt)
{
  static char line[1024];
  const char *s;

  fflush(stdout);
  tty_cooked();
  if (redlineUsable()) {
    s = redline(prompt);
    /* the arrows give the earlier ones back */
    if (s && *s && redlineHistoryAdd(s))
      weprintf("history:");
  } else {
    fputs(prompt, stderr);
    s = fgets(line, sizeof(line), stdin);
    if (s)
      line[strcspn(line, "\n")] = '\0';
    clearerr(stdin);
  }
  tty_raw();
  return s;
}
