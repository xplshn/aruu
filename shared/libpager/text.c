/* see LICENSE file for copyright and license details */
/* the lines of a file, found as far as they are asked for */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "parts.h"

#define CHUNK 65536

/* a file with no name, gone when it is closed */
static int
scratch(void)
{
  FILE *f = tmpfile();
  int   fd;

  if (!f)
    return -1;
  fd = dup(fileno(f));
  fclose(f);
  return fd;
}

static void
push(struct text *t, off_t at)
{
  if (t->lines + 2 > t->room) {
    t->room  = t->room ? 2 * t->room : 1024;
    t->start = ereallocarray(t->start, t->room, sizeof(t->start[0]));
  }
  t->start[++t->lines] = at;
}

static void
begin(struct text *t)
{
  memset(t, 0, sizeof(*t));
  t->from     = -1;
  t->room     = 1024;
  t->start    = ereallocarray(NULL, t->room, sizeof(t->start[0]));
  t->start[0] = 0;
}

int
text_open(struct text *t, const char *name, int in)
{
  struct stat st;
  int         fd = strcmp(name, "-") ? open(name, O_RDONLY) : dup(in);

  if (fd < 0)
    return -1;
  if (fstat(fd, &st) < 0 || S_ISDIR(st.st_mode)) {
    if (S_ISDIR(st.st_mode))
      errno = EISDIR;
    close(fd);
    return -1;
  }
  begin(t);
  /* a file of /proc says it has no bytes, and is read as a pipe is */
  if (S_ISREG(st.st_mode) && st.st_size > 0 && strcmp(name, "-")) {
    t->fd   = fd;
    t->size = st.st_size;
    return 0;
  }
  t->from = fd;
  t->copy = 1;
  if ((t->fd = scratch()) < 0) {
    text_close(t);
    return -1;
  }
  return 0;
}

int
text_string(struct text *t, const char *s)
{
  begin(t);
  if ((t->fd = scratch()) < 0 || writeall(t->fd, s, strlen(s)) < 0) {
    text_close(t);
    return -1;
  }
  t->size = strlen(s);
  return 0;
}

void
text_close(struct text *t)
{
  if (t->from >= 0)
    close(t->from);
  if (t->fd >= 0)
    close(t->fd);
  free(t->start);
  free(t->chunk);
  memset(t, 0, sizeof(*t));
  t->fd = t->from = -1;
}

/* more of what is being copied. 0 at its end, -1 when a signal broke the wait */
static int
pull(struct text *t)
{
  char    buf[CHUNK];
  ssize_t n;

  /* what is written is to be seen while more is waited for */
  fflush(stdout);
  n = read(t->from, buf, sizeof(buf));
  if (n < 0 && errno == EINTR)
    return -1;
  if (n > 0 && pwrite(t->fd, buf, n, t->size) == n) {
    t->size += n;
    return 1;
  }
  if (n)
    weprintf("cannot read on:");
  close(t->from);
  t->from = -1;
  return 0;
}

int
text_has(struct text *t, size_t line)
{
  char buf[CHUNK];

  while (t->lines <= line && !t->whole) {
    const char *nl, *at;
    ssize_t     n;

    if (t->scanned == t->size) {
      if (t->from >= 0) {
        if (t->hold || pull(t) < 0)
          break;
        continue;
      }
      if (t->size > t->start[t->lines]) { /* the last line has no newline */
        push(t, t->size);
        t->partial = 1;
      }
      t->whole = 1;
      break;
    }
    n = pread(t->fd, buf, MIN((off_t)sizeof(buf), t->size - t->scanned), t->scanned);
    if (n <= 0) { /* it was cut short under us */
      t->size = t->scanned;
      continue;
    }
    for (at = buf; (nl = memchr(at, '\n', buf + n - at)); at = nl + 1)
      push(t, t->scanned + (nl - buf) + 1);
    t->scanned += n;
  }
  return line < t->lines;
}

const char *
text_line(struct text *t, size_t line, size_t *len)
{
  off_t       start, end;
  size_t      n;
  const char *s;

  *len = 0;
  if (!text_has(t, line))
    return "";
  start = t->start[line];
  end   = t->start[line + 1];
  n     = end - start;
  if (start < t->base || end > t->base + (off_t)t->held) {
    /* going back, the chunk read ends with the line rather than starts with it */
    off_t   base = start < t->base ? MAX(end - CHUNK, 0) : start;
    ssize_t got;
    size_t  want;

    base = MIN(base, start);
    want = MAX((size_t)(end - base), CHUNK);
    if (want > t->chunk_room) {
      t->chunk_room = want;
      t->chunk      = erealloc(t->chunk, want);
    }
    got     = pread(t->fd, t->chunk, want, base);
    t->base = base;
    t->held = got > 0 ? got : 0;
    if (end > base + (off_t)t->held)
      return "";
  }
  s    = t->chunk + (start - t->base);
  *len = n - (s[n - 1] == '\n');
  return s;
}

off_t
text_offset(struct text *t, size_t line)
{
  return text_has(t, line) ? t->start[line] : t->size;
}

int
text_grow(struct text *t)
{
  off_t       before = t->size;
  struct stat st;

  if (t->from >= 0)
    pull(t);
  else if (!t->copy && !fstat(t->fd, &st) && st.st_size > t->size)
    t->size = st.st_size;
  if (t->size == before)
    return 0;
  /* a line without its newline may have more to it now */
  if (t->partial) {
    t->scanned = t->start[--t->lines];
    t->partial = 0;
    t->held    = 0;
  }
  t->whole = 0;
  return 1;
}
