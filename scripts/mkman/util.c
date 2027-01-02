/* see LICENSE file for copyright and license details */
#include "mkman.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int warnings;

static void
say(const char *file, int line, const char *kind, const char *fmt, va_list ap)
{
  if (file)
    fprintf(stderr, "%s:%d: %s", file, line, kind);
  else
    fprintf(stderr, "mkman: %s", kind);
  vfprintf(stderr, fmt, ap);
  fputc('\n', stderr);
}

void
die(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  say(NULL, 0, "", fmt, ap);
  exit(1);
}

void
die_at(const char *file, int line, const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  say(file, line, "error: ", fmt, ap);
  exit(1);
}

void
warn_at(const char *file, int line, const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  say(file, line, "warning: ", fmt, ap);
  va_end(ap);
  warnings++;
}

void *
resize(void *p, size_t n)
{
  if (!(p = realloc(p, n ? n : 1)))
    die("out of memory");
  return p;
}

char *
copyn(const char *s, size_t n)
{
  char *p = resize(NULL, n + 1);

  memcpy(p, s, n);
  p[n] = '\0';
  return p;
}

char *
copy(const char *s)
{
  return copyn(s, strlen(s));
}

char *
trim(char *s)
{
  size_t n;

  while (isspace((unsigned char)*s))
    s++;
  for (n = strlen(s); n && isspace((unsigned char)s[n - 1]);)
    s[--n] = '\0';
  return s;
}

void
put(struct buf *b, const char *s, size_t n)
{
  if (b->n + n + 1 > b->cap) {
    while (b->n + n + 1 > b->cap)
      b->cap = b->cap ? 2 * b->cap : 256;
    b->s = resize(b->s, b->cap);
  }
  memcpy(b->s + b->n, s, n);
  b->n += n;
  b->s[b->n] = '\0';
}

void
puts_buf(struct buf *b, const char *s)
{
  put(b, s, strlen(s));
}

void
putf(struct buf *b, const char *fmt, ...)
{
  va_list ap;
  int     n;
  char   *s;

  va_start(ap, fmt);
  n = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  s = resize(NULL, (size_t)n + 1);
  va_start(ap, fmt);
  vsnprintf(s, (size_t)n + 1, fmt, ap);
  va_end(ap);
  put(b, s, (size_t)n);
  free(s);
}

char *
read_file(const char *path)
{
  struct buf b = {0};
  char       chunk[BUFSIZ];
  size_t     n;
  FILE      *f;

  if (!(f = fopen(path, "r")))
    die("%s: %s", path, strerror(errno));
  put(&b, "", 0);
  while ((n = fread(chunk, 1, sizeof chunk, f)) > 0)
    put(&b, chunk, n);
  if (ferror(f))
    die("%s: %s", path, strerror(errno));
  fclose(f);
  return b.s;
}

// beside the file and then in its place, so that a reader never sees half of it
void
write_file(const char *path, const char *data, size_t n)
{
  struct buf tmp = {0};
  FILE      *f;

  putf(&tmp, "%s.%ld.tmp", path, (long)getpid());
  if (!(f = fopen(tmp.s, "w")))
    die("%s: %s", tmp.s, strerror(errno));
  if (fwrite(data, 1, n, f) != n || fclose(f) || rename(tmp.s, path)) {
    int e = errno;

    remove(tmp.s);
    die("%s: %s", path, strerror(e));
  }
}

lines_t
split_lines(char *data)
{
  lines_t lines = {0};
  char   *nl;
  int     no = 1;

  while (*data) {
    struct line line = {data, no++, 0};

    if ((nl = strchr(data, '\n')))
      *nl++ = '\0';
    else
      nl = data + strlen(data);
    PUSH(lines, line);
    data = nl;
  }
  return lines;
}

// fnv-1a
unsigned
hash_text(const char *s)
{
  unsigned h = 2166136261u;

  for (; *s; s++)
    h = (h ^ (unsigned char)*s) * 16777619u;
  return h;
}

char *
beside(const char *path, const char *file)
{
  const char *slash = strrchr(path, '/');
  struct buf  b     = {0};

  if (slash)
    put(&b, path, (size_t)(slash + 1 - path));
  puts_buf(&b, file);
  return b.s;
}

int
skip(const char **p, const char *lit)
{
  size_t n = strlen(lit);

  if (strncmp(*p, lit, n))
    return 0;
  *p += n;
  return 1;
}

void
skip_space(const char **p)
{
  while (isspace((unsigned char)**p))
    ++*p;
}

// a character of a name in c
int
is_word(int c)
{
  return isalnum(c) || c == '_';
}

char *
take(const char **p, int (*in)(int))
{
  const char *start = *p;

  while (**p && in((unsigned char)**p))
    ++*p;
  return copyn(start, (size_t)(*p - start));
}

char *
take_until(const char **p, const char *stops)
{
  const char *start = *p;
  size_t      n     = strcspn(start, stops);

  *p += n;
  return copyn(start, n);
}
