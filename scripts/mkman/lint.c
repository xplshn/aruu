/* see LICENSE file for copyright and license details */
/* where a page and its code no longer say the same */
#include "mkman.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

// a word of small letters only, which starts no sentence
static int
small_word(const char *s)
{
  const char *p = s;

  while (islower((unsigned char)*p))
    p++;
  return p > s && (!*p || *p == ' ' || *p == ',' || (*p == '.' && (!p[1] || p[1] == ' ')));
}

// whether the full stop at p ends an abbreviation
static int
abbreviation(const char *text, const char *p)
{
  static const char *const known[] = { "e.g", "i.e", "etc", "vs", "cf" };

  for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
    size_t n = strlen(known[i]);

    if ((size_t)(p - text) >= n && !strncmp(p - n, known[i], n))
      return 1;
  }
  return p > text + 1 && p[-1] == '.';
}

void
lint_sentences(const char *path, const char *text, int first, int last)
{
  size_t n = strlen(text);

  if (!n)
    return;
  if (small_word(text))
    warn_at(path, first, "a sentence starts with a capital: %.*s", (int)strcspn(text, " "), text);
  for (const char *p = text; (p = strstr(p, ". ")); p += 2)
    if (small_word(p + 2) && !abbreviation(text, p))
      warn_at(path, first, "a sentence starts with a capital: %.*s", (int)strcspn(p + 2, " "), p + 2);
  while (n && strchr(")\"'", text[n - 1]))
    n--;
  if (!n || !strchr(".:?", text[n - 1]))
    warn_at(path, last, "a sentence ends with a full stop");
}

// the code of the program: this file, and its folder when it is a main.c
static ARRAY(struct source) program;

static void
read_program(const struct source *src)
{
  const char    *slash = strrchr(src->path, '/');
  struct dirent *e;
  char          *dir;
  DIR           *d;

  PUSH(program, *src);
  if (!slash || strcmp(slash + 1, "main.c"))
    return;
  dir = copyn(src->path, (size_t)(slash - src->path));
  if (!(d = opendir(dir)))
    die("%s: %s", dir, strerror(errno));
  while ((e = readdir(d))) {
    const char   *dot = strrchr(e->d_name, '.');
    struct buf    path = {0};
    struct source other = {0};

    if (!dot || (strcmp(dot, ".c") && strcmp(dot, ".h")) || !strcmp(e->d_name, "main.c"))
      continue;
    putf(&path, "%s/%s", dir, e->d_name);
    source_read(&other, path.s);
    PUSH(program, other);
  }
  closedir(d);
}

static const struct option *
option_of(const struct page *page, const char *flag)
{
  for (size_t i = 0; i < page->options.n; i++)
    if (!strcmp(page->options.v[i].spec.v[0].text, flag))
      return &page->options.v[i];
  return NULL;
}

static int
token_is(const struct source *src, size_t i, const char *word)
{
  return i < src->code.n && c_is(src->text, &src->code.v[i], word);
}

// the letter of a character constant of one, else 0
static int
letter(const struct source *src, size_t i)
{
  const struct ctoken *t;

  if (i >= src->code.n)
    return 0;
  t = &src->code.v[i];
  return t->kind == C_CHAR && t->len == 3 ? src->text[t->start + 1] : 0;
}

// the options of an ARGBEGIN switch, each of which the page has to describe, with
// the argument it takes named
static void
undocumented(const struct source *src, const struct page *page)
{
  int        in = 0, depth = 0, level = -1;
  struct buf cases = {0}; /* the flags whose code is being read */

  for (size_t i = 0; i < src->code.n; i++) {
    int no = src->code.v[i].line;

    if (token_is(src, i, "ARGBEGIN")) {
      in    = 1;
      depth = 0;
      level = -1;
    }
    if (!in)
      continue;
    depth += token_is(src, i, "{") - token_is(src, i, "}");
    if (token_is(src, i, "ARGEND")) {
      in = 0;
    } else if (token_is(src, i, "case") && letter(src, i + 1)) {
      char flag[3] = {'-', (char)letter(src, i + 1), '\0'};

      // the cases of the switch itself, not of one inside it
      if (level < 0)
        level = depth;
      if (depth != level || flag[1] == '-')
        continue;
      put(&cases, flag + 1, 1);
      // -num stands for every digit
      if (!option_of(page, flag) && !(isdigit((unsigned char)flag[1]) && option_of(page, "-num")))
        warn_at(src->path, no, "%s is an option which the page does not describe", flag);
    } else if (token_is(src, i, "break")) {
      cases.n = 0;
    } else if (token_is(src, i, "EARGF")) {
      for (size_t k = 0; k < cases.n; k++) {
        char                 flag[3] = {'-', cases.s[k], '\0'};
        const struct option *o       = option_of(page, flag);

        if (o && o->spec.n == 1)
          warn_at(src->path, o->line, "%s takes an argument which the page does not name", flag);
      }
      cases.n = 0;
    }
  }
}

// what a string literal holds, between its quotes
static char *
held(const struct source *src, const struct ctoken *t)
{
  return copyn(src->text + t->start + 1, t->len > 1 ? t->len - 2 : 0);
}

// a string of the flags a program takes, as getopt has them
static int
is_flag_string(const char *s)
{
  for (; *s; s++)
    if (!isalnum((unsigned char)*s) && *s != ':')
      return 0;
  return 1;
}

// whether one token names the flag in some way a program reads it
static int
names(const struct source *src, size_t i, const char *flag)
{
  const struct ctoken *t    = &src->code.v[i];
  const char          *bare = flag + strspn(flag, "-");
  size_t               n    = strcspn(bare, "=");
  const char          *s, *p;

  // a parser of its own finds the number by its first digit
  if (!strcmp(flag, "-num"))
    return token_is(src, i, "ARGNUM") || token_is(src, i, "isdigit")
           || (token_is(src, i, "case") && letter(src, i + 1) == '1');
  if (n == 1 && t->kind == C_CHAR)
    return letter(src, i) == *bare;
  if (t->kind != C_STRING)
    return 0;
  s = p = held(src, t);
  if (n == 1)
    return !strcmp(s, flag) || (is_flag_string(s) && strchr(s, *bare));
  // a long option is compared with its dashes, with the one ARGBEGIN leaves, or with none
  while (*p == '-' && p - s < bare - flag)
    p++;
  return !strncmp(p, bare, n);
}

static int
handled(const char *flag)
{
  for (size_t f = 0; f < program.n; f++)
    for (size_t i = 0; i < program.v[f].code.n; i++)
      if (names(&program.v[f], i, flag))
        return 1;
  return 0;
}

void
lint_options(const struct source *src, const struct page *page)
{
  undocumented(src, page);
  if (!page->options.n)
    return;
  read_program(src);
  for (size_t i = 0; i < page->options.n; i++) {
    const struct option *o    = &page->options.v[i];
    const char          *flag = o->spec.v[0].text;

    if (!handled(flag))
      warn_at(src->path, o->line, "%s is described, but the program does not read it", flag);
  }
}

// "tracks: FILE#NAME HASH": the text around was written about that code as it was
void
lint_tracks(const struct source *src, const struct page *page, int update)
{
  struct buf out  = {0};
  size_t     done = 0; // how much of the source is copied into out

  for (size_t i = 0; i < page->tracks.n; i++) {
    const struct token *t = &page->tracks.v[i];
    char                now[HASH_DIGITS + 1];

    snprintf(now, sizeof now, "%08x", code_hash(src, t->arg, t->no));
    if (t->hash && !strcmp(t->hash, now))
      continue;
    if (update) {
      put(&out, src->text + done, t->at - done);
      putf(&out, "tracks: %s %s", t->arg, now);
      done = t->at + t->len;
    } else if (!t->hash) {
      warn_at(src->path, t->no, "%s is tracked with no hash yet, see mkman -u", t->arg);
    } else {
      warn_at(src->path, t->no, "%s changed since this was written: review the text, then mkman -u", t->arg);
    }
  }
  if (done) {
    puts_buf(&out, src->text + done);
    write_file(src->path, out.s, out.n);
  }
}
