#include "ninqu.h"

#include <ctype.h>
#include <fnmatch.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* in nanoseconds, as ninja has it: in seconds an input changed right after a step ran would not be seen */
int64_t
mtime_of(const char *path)
{
  struct stat st;
  if (stat(path, &st) != 0)
    return -1;
  return (int64_t)st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec;
}

int
file_exists(const char *path)
{
  return mtime_of(path) >= 0;
}

int
file_contains(const char *path, const char *needle)
{
  FILE  *fp;
  char   buf[8192];
  size_t n, needlen = strlen(needle), taillen = 0, keep;
  char  *joined;
  int    found = 0;

  if (!needle[0])
    return 1;
  fp = fopen(path, "r");
  if (!fp)
    return 0;
  /* the end of the last chunk, kept so that a needle across two chunks is found: needlen - 1 bytes at most */
  joined = emalloc(needlen + sizeof buf);
  joined[0] = '\0';
  while (!found && (n = fread(buf, 1, sizeof buf - 1, fp)) > 0) {
    memcpy(joined + taillen, buf, n);
    joined[taillen + n] = '\0';
    if (strstr(joined, needle))
      found = 1;
    keep = taillen + n < needlen ? taillen + n : needlen - 1;
    memmove(joined, joined + taillen + n - keep, keep);
    taillen = keep;
    joined[taillen] = '\0';
  }
  free(joined);
  fclose(fp);
  return found;
}

/* recurse_dir lacks a userdata slot, use statics for one call */
static const char     *rg_suffix;
static struct StrList *rg_out;

static void
rg_visit(const char *path)
{
  struct stat st;

  if (lstat(path, &st) != 0)
    return;
  if (S_ISDIR(st.st_mode)) {
    recurse_dir(path, rg_visit);
    return;
  }
  if (S_ISREG(st.st_mode) && fnmatch(rg_suffix, base_of(path), 0) == 0)
    sl_push(rg_out, path);
}

static void
recurse_glob(const char *dir, const char *suffix, struct StrList *out)
{
  rg_suffix = suffix;
  rg_out    = out;
  recurse_dir(dir, rg_visit);
}

/* a word with {a,b} in it is a word for each choice, in the order written, as a shell makes
 * them: a name list is written once and a pattern need not repeat what its files share. a
 * brace never closed is a plain character */
void
brace_expand(const char *pat, struct StrList *out)
{
  const char *open = strchr(pat, '{');
  const char *close, *from, *p;
  int         depth = 0;

  if (!open) {
    sl_push(out, pat);
    return;
  }
  for (close = open; *close; close++) {
    if (*close == '{')
      depth++;
    else if (*close == '}' && --depth == 0)
      break;
  }
  if (!*close) {
    sl_push(out, pat);
    return;
  }
  depth = 0;
  for (from = p = open + 1;; p++) {
    if (*p == '{')
      depth++;
    else if (*p == '}' && p < close)
      depth--;
    if ((*p == ',' && depth == 0) || p == close) {
      size_t pre = (size_t)(open - pat), alt = (size_t)(p - from), post = strlen(close + 1);
      char  *word = emalloc(pre + alt + post + 1);

      memcpy(word, pat, pre);
      memcpy(word + pre, from, alt);
      memcpy(word + pre + alt, close + 1, post + 1);
      brace_expand(word, out);
      free(word);
      from = p + 1;
    }
    if (p == close)
      break;
  }
}

/* double-star-slash recurses, anything else goes to glob(3) */
static void
glob_word(const char *pattern, struct StrList *out)
{
  const char *rec = strstr(pattern, "**/");
  if (rec) {
    char   prefix[1024], suffix[1024];
    size_t plen = (size_t)(rec - pattern);
    if (plen >= sizeof prefix)
      plen = sizeof prefix - 1;
    memcpy(prefix, pattern, plen);
    prefix[plen] = '\0';
    if (plen > 0 && prefix[plen - 1] == '/')
      prefix[plen - 1] = '\0';
    strlcpy(suffix, rec + 3, sizeof suffix);
    recurse_glob(prefix[0] ? prefix : ".", suffix, out);
  } else {
    glob_t g;
    size_t i;
    if (glob(pattern, 0, NULL, &g) == 0)
      for (i = 0; i < g.gl_pathc; i++)
        sl_push(out, g.gl_pathv[i]);
    globfree(&g);
  }
}

void
glob_expand(const char *pattern, struct StrList *out)
{
  struct StrList words = {0};
  int            i;

  brace_expand(pattern, &words);
  for (i = 0; i < words.n; i++)
    glob_word(words.v[i], out);
  for (i = 0; i < words.n; i++)
    free(words.v[i]);
  free(words.v);
}

void
glob_all(struct Rule *r, struct StrList *out)
{
  int i;
  for (i = 0; i < r->globs.n; i++) {
    char *pat = kv_expand(r->globs.v[i]);
    glob_expand(pat, out);
    free(pat);
  }
}

int
is_wildcard_pattern(const char *pattern)
{
  return strpbrk(pattern, "*?[{") != NULL;
}

/* true if every glob on r is a literal path */
int
rule_is_literal(struct Rule *r)
{
  int i;
  if (r->globs.n == 0)
    return 0;
  for (i = 0; i < r->globs.n; i++)
    if (is_wildcard_pattern(r->globs.v[i]))
      return 0;
  return 1;
}

/* broad wildcard steps aside for literal paths so overrides need no (skip) */
int
path_claimed_elsewhere(const char *path, struct Rule *self)
{
  int i, j;
  for (i = 0; i < nrules; i++) {
    struct Rule *other = &rules[i];
    if (other == self || !rule_is_literal(other))
      continue;
    for (j = 0; j < other->globs.n; j++) {
      char *exp = kv_expand(other->globs.v[j]);
      int   hit = strcmp(exp, path) == 0;
      free(exp);
      if (hit)
        return 1;
    }
  }
  return 0;
}

void
splitext(const char *base, char *stem, size_t stemsz, char *ext, size_t extsz)
{
  const char *dot = strrchr(base, '.');
  if (dot && dot != base) {
    size_t sl = (size_t)(dot - base);
    if (sl >= stemsz)
      sl = stemsz - 1;
    memcpy(stem, base, sl);
    stem[sl] = '\0';
    strlcpy(ext, dot, extsz);
  } else {
    strlcpy(stem, base, stemsz);
    ext[0] = '\0';
  }
}

/* normalize so a gate keying off BASESTEM matches genconfig output */
void
to_ident(const char *s, char *out, size_t outsz)
{
  size_t i;
  for (i = 0; s[i] && i + 1 < outsz; i++)
    out[i] = (s[i] == '-' || s[i] == '.') ? '_' : s[i];
  out[i] = '\0';
}
