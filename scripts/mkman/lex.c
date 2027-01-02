/* see LICENSE file for copyright and license details */
/* the man comments cut into marked lines, and their text into inline markup */
#include "mkman.h"

#include <ctype.h>
#include <string.h>

int
lex_is_name(const char *s)
{
  if (!isalnum((unsigned char)*s))
    return 0;
  for (; *s; s++)
    if (!isalnum((unsigned char)*s) && !strchr("+_.-", *s))
      return 0;
  return 1;
}

static int
is_alnum(int c)
{
  return isalnum(c);
}

int
lex_reference(const char *s, struct ref *ref)
{
  char *name = take_until(&s, "("), *section;

  if (!skip(&s, "(") || !isdigit((unsigned char)*s))
    return 0;
  section = take(&s, is_alnum);
  if (!skip(&s, ")") || *s || !lex_is_name(name))
    return 0;
  ref->name    = name;
  ref->section = section;
  return 1;
}

/* inline markup: `literal`, _emphasis_, and what a literal is by how it looks */

static struct inl
literal(char *s)
{
  struct inl in = {INL_LITERAL, NULL, NULL, {0}};
  struct ref ref;

  s = trim(s);
  if (lex_reference(s, &ref)) {
    in.kind    = INL_XREF;
    in.text    = ref.name;
    in.section = ref.section;
    return in;
  }
  if (*s == '/') {
    in.kind = INL_PATH;
  } else if (*s == '-' && s[1]) {
    in.kind = INL_FLAG;
    s++;
  }
  in.text = s;
  return in;
}

static void
plain(inls_t *out, const char *s, size_t n)
{
  struct inl in = {INL_TEXT, NULL, NULL, {0}};

  if (!n)
    return;
  in.text = copyn(s, n);
  PUSH(*out, in);
}

// an underscore which can open emphasis starts a word, one which closes it ends one
static const char *
emphasis_end(const char *start, const char *s)
{
  // two of them are part of a name, as in __int128
  if ((s > start && is_word((unsigned char)s[-1])) || isspace((unsigned char)s[1]) || s[1] == '_')
    return NULL;
  for (const char *p = s + 1; (p = strchr(p, '_')); p++)
    if (!is_word((unsigned char)p[1]) && p[-1] != '_' && p > s + 1)
      return p;
  return NULL;
}

inls_t
lex_inline(const char *s)
{
  inls_t      out  = {0};
  const char *from = s, *p = s, *end;

  while (*p) {
    struct inl in = {INL_EMPH, NULL, NULL, {0}};

    if (*p == '`' && (end = strchr(p + 1, '`'))) {
      in = literal(copyn(p + 1, (size_t)(end - p - 1)));
    } else if (*p == '_' && (end = emphasis_end(s, p))) {
      in.kids = lex_inline(copyn(p + 1, (size_t)(end - p - 1)));
    } else {
      p++;
      continue;
    }
    plain(&out, from, (size_t)(p - from));
    PUSH(out, in);
    p = from = end + 1;
  }
  plain(&out, from, (size_t)(p - from));
  return out;
}

strs_t
lex_words(const char *s)
{
  strs_t out = {0};

  for (skip_space(&s); *s; skip_space(&s)) {
    if (strchr("[]{}|", *s))
      PUSH(out, copyn(s++, 1));
    else
      PUSH(out, take_until(&s, "[]{}| \t\n"));
  }
  return out;
}

/* marked lines */

// "code: FILE#NAME" or "decl: FILE#NAME"
static int
quotes(const char *s, struct token *t)
{
  if (skip(&s, "decl:"))
    t->signature = 1;
  else if (!skip(&s, "code:"))
    return 0;
  skip_space(&s);
  t->arg = copy(s);
  return 1;
}

// "[x] text", "[-] text" or "[if CONDITION] text"
static int
check(const char *s, struct token *t)
{
  char *mark;

  if (!skip(&s, "["))
    return 0;
  mark = take_until(&s, "]");
  if (!skip(&s, "] ") || (strcmp(mark, "x") && strcmp(mark, "-") && strncmp(mark, "if ", 3)))
    return 0;
  skip_space(&s);
  t->arg  = mark;
  t->text = copy(s);
  return 1;
}

// the spec of an option ends at the first colon with a blank or nothing after it
static void
split_option(const char *s, struct token *t)
{
  const char *sep = s;

  while ((sep = strchr(sep, ':')) && sep[1] && sep[1] != ' ')
    sep++;
  if (!sep) {
    t->arg = copy(s);
    return;
  }
  t->arg = trim(copyn(s, (size_t)(sep - s)));
  s      = sep + 1;
  skip_space(&s);
  t->text = copy(s);
}

static struct token
marked(const char *path, const struct line *l)
{
  struct token t = {T_TEXT, l->text, NULL, NULL, 0, l->no, l->at, strlen(l->text)};
  const char  *s = l->text;

  if (!*s) {
    t.kind = T_BLANK;
  } else if (skip(&s, "### ")) {
    t.kind = T_SUBSECTION;
    t.text = trim(copy(s));
  } else if (skip(&s, "## ")) {
    t.kind = T_SECTION;
    t.text = trim(copy(s));
  } else if (*s == '-' && s[1]) {
    t.kind = T_OPTION;
    t.text = NULL;
    split_option(s, &t);
  } else if (skip(&s, ":")) {
    t.kind = T_TERM;
    t.text = trim(copy(s));
  } else if (check(s, &t)) {
    t.kind = T_CHECK;
  } else if (quotes(s, &t)) {
    t.kind = T_CODE;
  } else if (skip(&s, "image:")) {
    t.kind = T_IMAGE;
    skip_space(&s);
    t.arg = take_until(&s, " \t");
    skip_space(&s);
    t.text = copy(s);
  } else if (skip(&s, "synopsis:")) {
    t.kind = T_SYNOPSIS;
    skip_space(&s);
    t.text = copy(s);
    quotes(s, &t);
  } else if (skip(&s, "arguments:")) {
    t.kind = T_ARGUMENTS;
    skip_space(&s);
    t.text = copy(s);
    if (!*s)
      die_at(path, l->no, "arguments: without any");
  } else if (skip(&s, "messages:")) {
    t.kind = T_MESSAGES;
    skip_space(&s);
    t.text = copy(s);
  } else if (skip(&s, "tracks:")) {
    t.kind = T_TRACKS;
    skip_space(&s);
    t.arg = take_until(&s, " \t");
    skip_space(&s);
    t.hash = *s ? copy(s) : NULL;
  } else if (!strcmp(s, "synopsis") || !strcmp(s, "arguments")) {
    die_at(path, l->no, "%s without its colon", s);
  }
  return t;
}

tokens_t
lex_man(const char *path, const lines_t *lines)
{
  tokens_t out = {0};

  for (size_t i = 0; i < lines->n; i++)
    PUSH(out, marked(path, &lines->v[i]));
  return out;
}
