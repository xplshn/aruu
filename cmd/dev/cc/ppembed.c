/* #embed and __has_embed, as c23 has them: a file read as numbers with commas between them */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"
#include "pp.h"

struct embed {
  /* the most bytes to take */
  unsigned long long limit;
  /* tokens put around the bytes, or in their place when there are none */
  struct array prefix, suffix, ifempty;
};

/* a parameter may be written __name__, which no macro of the program can change */
static bool
named(const struct token *t, const char *name)
{
  const char *s = ppspell(t);
  size_t      n = strlen(name);

  return !strcmp(s, name)
         || (strlen(s) == n + 4 && !strncmp(s, "__", 2) && !strncmp(s + 2, name, n)
             && !strcmp(s + 2 + n, "__"));
}

/* the tokens between the parentheses that start at t[0], and how many are used up, or 0 */
static size_t
clause(const struct token *t, size_t n, struct array *into)
{
  size_t i;
  int    depth = 0;

  if (!n || t[0].kind != TLPAREN)
    return 0;
  for (i = 0; i < n; ++i) {
    if (t[i].kind == TLPAREN || t[i].kind == TLBRACK || t[i].kind == TLBRACE)
      ++depth;
    else if ((t[i].kind == TRPAREN || t[i].kind == TRBRACK || t[i].kind == TRBRACE) && !--depth)
      break;
  }
  if (i == n)
    return 0;
  if (i > 1)
    arrayaddbuf(into, t + 1, (i - 1) * sizeof(*t));
  return i + 1;
}

/* reads the parameters after the header name. false when one is not supported, which __has_embed
 * answers with no and #embed with an error */
static bool
parameters(const struct token *t, size_t n, struct embed *e, const struct location *loc)
{
  struct array tokens = {0}, expanded = {0}, *into;
  size_t       i       = 0, used;
  bool         limited = false;

  *e = (struct embed){.limit = UINT64_MAX};
  while (i < n) {
    if (named(&t[i], "limit"))
      into = &tokens;
    else if (named(&t[i], "prefix"))
      into = &e->prefix;
    else if (named(&t[i], "suffix"))
      into = &e->suffix;
    else if (named(&t[i], "if_empty"))
      into = &e->ifempty;
    else
      return false;
    ++i;
    if (!(used = clause(t + i, n - i, into)))
      error(loc, "'%s' wants a clause in parentheses", ppspell(&t[i - 1]));
    i += used;
    if (into == &tokens) {
      if (limited)
        error(loc, "'limit' is given twice");
      limited = true;
      ppexpandlist(tokens.val, COUNT(tokens, struct token), &expanded);
      e->limit = ppcount(expanded.val, COUNT(expanded, struct token), loc);
      free(tokens.val);
      free(expanded.val);
    }
  }
  return true;
}

static void
freeembed(struct embed *e)
{
  free(e->prefix.val);
  free(e->suffix.val);
  free(e->ifempty.val);
}

static FILE *
openbytes(const char *path)
{
  FILE *f = fopen(path, "rb");

  if (!f)
    fatal("open %s:", path);
  return f;
}

/* a byte as a token. there are only so many, so their spellings are made once */
static struct token
number(int byte, const struct token *at)
{
  static char *spelled[256];
  struct token t = *at;

  if (!spelled[byte]) {
    spelled[byte] = xmalloc(4);
    snprintf(spelled[byte], 4, "%d", byte);
  }
  t.kind = TNUMBER;
  t.lit  = spelled[byte];
  return t;
}

/* what the directive stands for, put where it is read next */
static void
expand(const char *path, struct embed *e, const struct token *at)
{
  struct array       out = {0};
  struct token       t, comma;
  unsigned long long n;
  FILE              *f = openbytes(path);
  int                c = 0;

  comma      = *at;
  comma.kind = TCOMMA;
  comma.lit  = NULL;
  for (n = 0; n < e->limit && (c = getc(f)) != EOF; ++n) {
    if (n)
      arrayaddbuf(&out, &comma, sizeof(comma));
    else if (e->prefix.len)
      arrayaddbuf(&out, e->prefix.val, e->prefix.len);
    t = number(c, at);
    arrayaddbuf(&out, &t, sizeof(t));
  }
  if (ferror(f))
    fatal("read %s:", path);
  fclose(f);
  if (!n && e->ifempty.len)
    arrayaddbuf(&out, e->ifempty.val, e->ifempty.len);
  else if (n && e->suffix.len)
    arrayaddbuf(&out, e->suffix.val, e->suffix.len);
  if (out.len)
    pppush(out.val, COUNT(out, struct token), false);
}

void
ppembed(const struct token *at)
{
  struct array    line = {0}, expanded = {0};
  struct token   *t;
  struct embed    e;
  struct location loc = at->loc;
  char           *name, *path;
  size_t          n, used = 0;
  bool            angled = false, system = false;

  if (ppstd < 202311L)
    ppextension(&loc, "#embed came with C23");
  name = scaninclude(&angled);
  ppline(&line);
  t = line.val;
  n = COUNT(line, struct token);
  if (!name) {
    /* the whole line is made of macros */
    ppexpandlist(line.val, n, &expanded);
    t    = expanded.val;
    n    = COUNT(expanded, struct token);
    name = ppheadername(t, n, &angled, &used);
    if (!name)
      error(&loc, "expected a file name after #embed");
  }
  if (!parameters(t + used, n - used, &e, &loc))
    error(&loc, "a parameter of #embed is not supported");
  path = ppfind(name, angled, &system);
  if (!path)
    error(&loc, "file to embed '%s' not found", name);
  expand(path, &e, at);
  ppdepend(path, system);
  freeembed(&e);
  free(line.val);
  free(expanded.val);
  free(name);
}

/* 0 when the file or a parameter is not there to be had, 1 when there are bytes, 2 when there are
 * none, as __STDC_EMBED_NOT_FOUND__ and the rest have it */
int
pphasembed(const struct token *t, size_t n, const struct location *loc)
{
  struct array expanded = {0};
  struct embed e;
  char        *name, *path;
  size_t       used   = 0;
  bool         angled = false, system = false;
  FILE        *f;
  int          found = 0;

  name = ppheadername(t, n, &angled, &used);
  if (!name) {
    ppexpandlist(t, n, &expanded);
    t    = expanded.val;
    n    = COUNT(expanded, struct token);
    name = ppheadername(t, n, &angled, &used);
    if (!name)
      error(loc, "expected a file name in __has_embed");
  }
  if (parameters(t + used, n - used, &e, loc)) {
    if ((path = ppfind(name, angled, &system))) {
      f     = openbytes(path);
      found = e.limit && getc(f) != EOF ? 1 : 2;
      fclose(f);
      free(path);
    }
  }
  freeembed(&e);
  free(expanded.val);
  free(name);
  return found;
}
