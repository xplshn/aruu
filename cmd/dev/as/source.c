/* the statements of the source. files, macro expansions and repeats are a
 * stack of texts, a statement ends at a newline or a semicolon */

#include "as.h"

#include <stdlib.h>
#include <string.h>

#define DEPTH_MAX 256

struct Source {
  char          *text, *p;
  const char    *name;
  int            line, expansion;
  struct Source *up;
};

static struct Source *top;
static int            depth;
static struct Vector *dirs;
static struct Loc     loc = {"as", 0};

struct Loc
source_loc(void)
{
  return loc;
}

static void
push(char *text, const char *name, int line, int expansion)
{
  struct Source *s;

  if (depth == DEPTH_MAX) {
    as_error("macros or includes nested too deep");
    return;
  }
  s            = calloc_or_die(sizeof(*s));
  s->text      = text;
  s->p         = text;
  s->name      = name;
  s->line      = line;
  s->expansion = expansion;
  s->up        = top;
  top          = s;
  ++depth;
}

static void
pop(void)
{
  struct Source *s = top;

  top = s->up;
  free(s->text);
  free(s);
  --depth;
}

void
source_text(char *text, const char *name, int line)
{
  push(text, name, line, 1);
}

void
source_exit(void)
{
  while (top) {
    int expansion = top->expansion;

    pop();
    if (expansion)
      return;
  }
}

static char *
read_all(FILE *f)
{
  char  *buf = NULL;
  size_t n = 0, cap = 0, got;

  do {
    if (cap - n < 4096) {
      cap = 2 * cap + 65536;
      buf = realloc_or_die(buf, cap);
    }
    got = fread(buf + n, 1, cap - n - 1, f);
    n += got;
  } while (got);
  buf[n] = 0;
  return buf;
}

void
source_include_dir(const char *dir)
{
  if (!dirs)
    dirs = new_vector();
  vec_push(dirs, dir);
}

/* the path of an included file, NULL if it is nowhere */
char *
source_find(const char *path)
{
  FILE *f;

  if ((f = fopen(path, "rb"))) {
    fclose(f);
    return strdup(path);
  }
  for (int i = 0; dirs && *path != '/' && i < dirs->len; ++i) {
    char *full = JOIN_PATHS(dirs->data[i], path);

    if ((f = fopen(full, "rb"))) {
      fclose(f);
      return full;
    }
    free(full);
  }
  return NULL;
}

void
source_file(const char *path)
{
  FILE *f;
  char *text;

  if (strcmp(path, "-") == 0) {
    push(read_all(stdin), "standard input", 1, 0);
    return;
  }
  if (!(f = fopen(path, "rb"))) {
    as_error("cannot open %s", path);
    return;
  }
  text = read_all(f);
  fclose(f);
  push(text, strdup(path), 1, 0);
}

static int
blank(const char *s, size_t n)
{
  while (n)
    if (s[--n] != ' ' && s[n] != '\t')
      return 0;
  return 1;
}

char *
source_next(int *sep)
{
  static char  *buf;
  static size_t cap;
  size_t        n;
  char         *p, quote;

  for (;;) {
    if (!top)
      return NULL;
    if (*top->p)
      break;
    pop();
  }
  p         = top->p;
  loc.file  = top->name;
  loc.line  = top->line;
  n         = 0;
  quote     = 0;
  if (sep)
    *sep = '\n';

#define PUT(c)                                                                                     \
  do {                                                                                             \
    if (n + 1 >= cap) {                                                                            \
      cap = 2 * cap + 256;                                                                         \
      buf = realloc_or_die(buf, cap);                                                              \
    }                                                                                              \
    buf[n++] = (c);                                                                                \
  } while (0)

  while (*p) {
    if (quote) {
      if (*p == '\\' && p[1] && p[1] != '\n')
        PUT(*p++);
      else if (*p == quote)
        quote = 0;
      else if (*p == '\n')
        break;
      PUT(*p++);
      continue;
    }
    if (*p == '\n') {
      ++p;
      ++top->line;
      break;
    }
    if (*p == ';') {
      ++p;
      if (sep)
        *sep = ';';
      break;
    }
    if ((*p == '#' && (arch->hash_comment || blank(buf, n))) || (*p == '/' && p[1] == '/')) {
      while (*p && *p != '\n')
        ++p;
      continue;
    }
    if (*p == '/' && p[1] == '*') {
      for (p += 2; *p && !(*p == '*' && p[1] == '/'); ++p)
        if (*p == '\n')
          ++top->line;
      p += *p ? 2 : 0;
      PUT(' ');
      continue;
    }
    /* a character constant may hold a quote or a semicolon */
    if (*p == '\'') {
      PUT(*p++);
      if (*p == '\\' && p[1])
        PUT(*p++);
      if (*p && *p != '\n')
        PUT(*p++);
      if (*p == '\'')
        PUT(*p++);
      continue;
    }
    if (*p == '"')
      quote = *p;
    PUT(*p++);
  }
  top->p = p;
  while (n && (buf[n - 1] == ' ' || buf[n - 1] == '\t' || buf[n - 1] == '\r'))
    --n;
  PUT(0);
#undef PUT
  return buf;
}
