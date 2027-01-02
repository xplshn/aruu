/* see license file for copyright and license details */

// pty.c: runs a program on a pseudo terminal and drives it, for the tests of line editing. the keys
// and what is wanted come from stdin, one a line, and what the program wrote is kept as the screen
// a terminal would show, so a test says what a person would see and not which bytes drew it. a
// wanted thing is waited for, never slept for
//
//   size COLS ROWS   the size of the window, SIGWINCH goes to the program
//   > TEXT           type TEXT: \e \r \n \t \\ and \xHH are read
//   row N TEXT       until row N (the first is 0) is TEXT, with trailing blanks left out
//   cur ROW COL      until the cursor is there
//   bell N           until the bell rang N times
//   exit N           until the program exits, with status N

#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define MAXROWS 64
#define MAXCOLS 256
#define WAIT_MS 10000

// a cell holds the character and what combines with it; the second half of a wide one is empty
static char screen[MAXROWS][MAXCOLS][16];
static int  rows = 24, cols = 80;
static int  crow, ccol, wrapping, bells;
static int  master;
static char pending[64];
static int  npending;

static void
die(const char *what)
{
  perror(what);
  exit(2);
}

static void
scroll(void)
{
  memmove(screen[0], screen[1], sizeof(screen[0]) * (rows - 1));
  memset(screen[rows - 1], 0, sizeof(screen[0]));
}

static void
linefeed(void)
{
  if (++crow >= rows) {
    crow = rows - 1;
    scroll();
  }
}

static int
width(unsigned long c)
{
  if ((c >= 0x300 && c <= 0x36f) || c == 0x200d || (c >= 0xfe00 && c <= 0xfe0f))
    return 0;
  if ((c >= 0x1100 && c <= 0x115f) || (c >= 0x2e80 && c <= 0xa4cf) || (c >= 0xac00 && c <= 0xd7a3)
      || (c >= 0xf900 && c <= 0xfaff) || (c >= 0xff00 && c <= 0xff60)
      || (c >= 0x1f300 && c <= 0x1faff) || (c >= 0x20000 && c <= 0x3fffd))
    return 2;
  return 1;
}

static void
put(const char *s, int n, unsigned long c)
{
  int w = width(c);

  if (w == 0) {
    int at = wrapping ? ccol : ccol - 1;

    while (at > 0 && !screen[crow][at][0])
      at--;
    if (at >= 0 && strlen(screen[crow][at]) + n < sizeof(screen[0][0]))
      strncat(screen[crow][at], s, n);
    return;
  }
  if (wrapping || ccol + w > cols) {
    ccol     = 0;
    wrapping = 0;
    linefeed();
  }
  memset(screen[crow][ccol], 0, sizeof(screen[0][0]) * w);
  memcpy(screen[crow][ccol], s, n);
  ccol += w;
  if (ccol >= cols) {
    ccol     = cols - 1;
    wrapping = 1;
  }
}

static void
clear(int row, int from)
{
  memset(screen[row][from], 0, sizeof(screen[0][0]) * (MAXCOLS - from));
}

// one control sequence, ESC [ args final
static void
control(const char *args, char final)
{
  int  a = 0, b = 0, n, i;
  char reply[32];

  sscanf(args, "%d;%d", &a, &b);
  n = a ? a : 1;
  switch (final) {
    case 'A':
      crow = crow > n ? crow - n : 0;
      break;
    case 'B':
      crow = crow + n < rows ? crow + n : rows - 1;
      break;
    case 'C':
      ccol = ccol + n < cols ? ccol + n : cols - 1;
      break;
    case 'D':
      ccol = ccol > n ? ccol - n : 0;
      break;
    case 'H':
      crow = (a ? a : 1) - 1;
      ccol = (b ? b : 1) - 1;
      break;
    case 'K':
      clear(crow, ccol);
      break;
    case 'J':
      if (a == 2) {
        memset(screen, 0, sizeof(screen));
      } else {
        clear(crow, ccol);
        for (i = crow + 1; i < rows; i++)
          clear(i, 0);
      }
      break;
    case 'n':
      i = snprintf(reply, sizeof(reply), "\033[%d;%dR", crow + 1, ccol + 1);
      if (write(master, reply, i) != i)
        die("write");
      return;
    default:
      return;
  }
  wrapping = 0;
}

// what the terminal does with the bytes; a sequence cut short waits in pending for the rest
static void
feed(const char *data, int len)
{
  char buf[4096 + sizeof(pending)];
  int  n = npending, i, j, need;

  memcpy(buf, pending, n);
  memcpy(buf + n, data, len);
  n += len;
  npending = 0;
  for (i = 0; i < n;) {
    unsigned char c = buf[i];

    if (c == 033) {
      for (j = i + 2; j < n && i + 1 < n && buf[i + 1] == '[' && (buf[j] < '@' || buf[j] > '~');
           j++)
        ;
      if (i + 1 >= n || (buf[i + 1] == '[' && j >= n))
        break;
      if (buf[i + 1] == '[') {
        control(buf + i + 2, buf[j]);
        i = j + 1;
      } else {
        i += 2;
      }
    } else if (c == '\r') {
      ccol = wrapping = 0;
      i++;
    } else if (c == '\n') {
      linefeed();
      wrapping = 0;
      i++;
    } else if (c == '\b') {
      if (ccol > 0)
        ccol--;
      wrapping = 0;
      i++;
    } else if (c == 7) {
      bells++;
      i++;
    } else if (c < 32) {
      i++;
    } else {
      unsigned long r = c;

      need = c < 0x80             ? 1
             : (c & 0xe0) == 0xc0 ? 2
             : (c & 0xf0) == 0xe0 ? 3
             : (c & 0xf8) == 0xf0 ? 4
                                  : 1;
      if (i + need > n)
        break;
      if (need > 1)
        r = c & (0x7f >> need);
      for (j = 1; j < need; j++)
        r = r << 6 | (buf[i + j] & 0x3f);
      put(buf + i, need, r);
      i += need;
    }
  }
  npending = n - i < (int)sizeof(pending) ? n - i : 0;
  memcpy(pending, buf + i, npending);
}

static void
rowtext(int row, char *out, size_t size)
{
  int    i, last = -1, skip = 0;
  size_t len = 0;

  for (i = 0; i < cols; i++)
    if (screen[row][i][0] && strcmp(screen[row][i], " "))
      last = i;
  out[0] = '\0';
  for (i = 0; i <= last && len + 16 < size; i++) {
    if (screen[row][i][0]) {
      unsigned char c    = screen[row][i][0];
      unsigned long r    = c;
      int           need = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : 4, j;

      if (need > 1)
        r = c & (0x7f >> need);
      for (j = 1; j < need; j++)
        r = r << 6 | (screen[row][i][j] & 0x3f);
      skip = width(r) == 2;
      len += snprintf(out + len, size - len, "%s", screen[row][i]);
    } else if (skip) {
      skip = 0;
    } else {
      out[len++] = ' ';
      out[len]   = '\0';
    }
  }
}

static void
dump(void)
{
  char line[MAXCOLS * 16];
  int  i;

  for (i = 0; i < rows; i++) {
    rowtext(i, line, sizeof(line));
    fprintf(stderr, "  %2d |%s|\n", i, line);
  }
  fprintf(stderr, "  cursor %d %d, bells %d\n", crow, ccol, bells);
}

static long
now(void)
{
  struct timespec t;

  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

// read what the program wrote, waiting at most ms; 0 once it has hung up
static int
pump(int ms)
{
  struct pollfd p = {master, POLLIN, 0};
  char          buf[4096];
  ssize_t       n;

  if (poll(&p, 1, ms) <= 0)
    return 1;
  n = read(master, buf, sizeof(buf));
  if (n <= 0)
    return 0;
  feed(buf, n);
  return 1;
}

static size_t
unescape(char *s)
{
  char *d = s, *start = s;

  while (*s) {
    if (*s != '\\') {
      *d++ = *s++;
      continue;
    }
    s++;
    switch (*s) {
      case 'e':
        *d++ = 033;
        break;
      case 'r':
        *d++ = '\r';
        break;
      case 'n':
        *d++ = '\n';
        break;
      case 't':
        *d++ = '\t';
        break;
      case 'x': {
        char hex[3] = {s[1], s[2], 0};

        *d++ = (char)strtol(hex, NULL, 16);
        s += 2;
        break;
      }
      default:
        *d++ = *s;
        break;
    }
    s++;
  }
  return d - start;
}

static void
setsize(int c, int r)
{
  struct winsize ws = {0};

  cols      = c < MAXCOLS ? c : MAXCOLS;
  rows      = r < MAXROWS ? r : MAXROWS;
  ws.ws_col = cols;
  ws.ws_row = rows;
  if (ioctl(master, TIOCSWINSZ, &ws) < 0)
    die("TIOCSWINSZ");
}

int
main(int argc, char **argv)
{
  char  line[65536], got[MAXCOLS * 16];
  pid_t pid;
  int   lineno = 0, status = 0, reaped = 0;

  if (argc < 2) {
    fprintf(stderr, "usage: pty program [argument ...] < script\n");
    return 2;
  }
  if ((master = posix_openpt(O_RDWR | O_NOCTTY)) < 0 || grantpt(master) < 0 || unlockpt(master) < 0)
    die("pty");
  setsize(cols, rows);
  if ((pid = fork()) < 0)
    die("fork");
  if (pid == 0) {
    int slave;

    setsid();
    if ((slave = open(ptsname(master), O_RDWR)) < 0)
      die("pts");
#ifdef TIOCSCTTY
    ioctl(slave, TIOCSCTTY, 0);
#endif
    close(master);
    dup2(slave, 0);
    dup2(slave, 1);
    dup2(slave, 2);
    if (slave > 2)
      close(slave);
    execv(argv[1], argv + 1);
    die(argv[1]);
  }

  while (fgets(line, sizeof(line), stdin)) {
    char *text, want[MAXCOLS * 4];
    long  deadline = now() + WAIT_MS;
    int   a = 0, b = 0, ok = 0;

    lineno++;
    line[strcspn(line, "\n")] = '\0';
    if (!line[0] || line[0] == '#')
      continue;
    if (line[0] == '>') {
      size_t len = unescape(text = line + 2);

      // keep reading while typing, a program that cannot write does not read
      while (len) {
        ssize_t w = write(master, text, len < 256 ? len : 256);

        if (w < 0)
          die("write");
        text += w;
        len -= w;
        pump(0);
      }
      continue;
    }
    if (sscanf(line, "size %d %d", &a, &b) == 2) {
      setsize(a, b);
      continue;
    }
    // what follows the number and its one space is the row, leading blanks and all
    want[0] = '\0';
    if (!strncmp(line, "row ", 4)) {
      a = (int)strtol(line + 4, &text, 10);
      snprintf(want, sizeof(want), "%s", *text ? text + 1 : text);
      if (a < 0 || a >= rows) {
        fprintf(stderr, "pty: line %d: no such row: %s\n", lineno, line);
        return 2;
      }
    }
    do {
      if (!strncmp(line, "row ", 4)) {
        rowtext(a, got, sizeof(got));
        ok = !strcmp(got, want);
      } else if (sscanf(line, "cur %d %d", &a, &b) == 2) {
        ok = crow == a && ccol == b;
      } else if (sscanf(line, "bell %d", &a) == 1) {
        ok = bells == a;
      } else if (sscanf(line, "exit %d", &a) == 1) {
        if (!reaped && waitpid(pid, &status, WNOHANG) == pid)
          reaped = 1;
        ok = reaped && WIFEXITED(status) && WEXITSTATUS(status) == a;
      } else {
        fprintf(stderr, "pty: line %d: unknown: %s\n", lineno, line);
        return 2;
      }
      if (ok)
        break;
      if (!pump(20))
        nanosleep(&(struct timespec){0, 1000000}, NULL);
    } while (now() < deadline);
    if (!ok) {
      fprintf(stderr, "pty: line %d: not seen: %s\n", lineno, line);
      dump();
      kill(pid, SIGKILL);
      return 1;
    }
  }
  if (!reaped) {
    kill(pid, SIGKILL);
    waitpid(pid, &status, 0);
  }
  return 0;
}
