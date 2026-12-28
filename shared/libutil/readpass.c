/* see LICENSE file for copyright and license details */
#include "../passwd.h"

#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

char *
pw_read(const char *prompt)
{
  static char    buf[128];
  struct termios old, raw;
  int            have_old;
  size_t         n;

  fputs(prompt, stdout);
  fflush(stdout);

  have_old = tcgetattr(STDIN_FILENO, &old) == 0;
  if (have_old) {
    raw = old;
    raw.c_lflag &= ~ECHO;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
  }

  if (!fgets(buf, sizeof(buf), stdin)) {
    if (have_old)
      tcsetattr(STDIN_FILENO, TCSAFLUSH, &old);
    return NULL;
  }

  if (have_old) {
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &old);
    fputc('\n', stdout);
  }

  n = strlen(buf);
  if (n && buf[n - 1] == '\n')
    buf[--n] = '\0';

  return buf;
}
