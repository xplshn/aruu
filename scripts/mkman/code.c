/* see LICENSE file for copyright and license details */
/* the code a page quotes, taken from the source itself: the lines between
 * "?snip NAME" and "?snip", or what the file defines by that name at its top
 * level, with the comment right above it */
#include "mkman.h"

#include <ctype.h>
#include <string.h>

#define SNIP "?snip"
#define TAB 8

static strs_t read;

void
code_deps(strs_t *deps)
{
  for (size_t i = 0; i < read.n; i++)
    PUSH(*deps, read.v[i]);
}

// one thing at the top level of a file: a declaration, a definition or a directive.
// first and end are the tokens it spans, body the brace of a function, or 0
struct span {
  size_t first, end, body;
};
typedef ARRAY(struct span) spans_t;

struct file {
  char     *text;
  ctokens_t all;  // with the comments
  ctokens_t code; // without them
};

static struct file
lex_file(const char *path)
{
  struct file f = {0};

  f.text = read_file(path);
  f.all  = clex(f.text);
  for (size_t i = 0; i < f.all.n; i++)
    if (f.all.v[i].kind != C_COMMENT)
      PUSH(f.code, f.all.v[i]);
  return f;
}

static int
is(const struct file *f, size_t i, const char *word)
{
  return i < f->code.n && c_is(f->text, &f->code.v[i], word);
}

// the token past the parenthesis which closes the one at i
static size_t
past_parenthesis(const struct file *f, size_t i, size_t end)
{
  for (int depth = 0; i < end; i++) {
    depth += is(f, i, "(") - is(f, i, ")");
    if (!depth)
      return i + 1;
  }
  return end;
}

static size_t
item_end(const struct file *f, size_t i, size_t *body)
{
  int depth = 0, paren = 0, closes = 0, assigns = 0;

  *body = 0;
  if (is(f, i, "#")) {
    for (i++; i < f->code.n && !f->code.v[i].first;)
      i++;
    return i;
  }
  for (; i < f->code.n; i++) {
    paren += is(f, i, "(") - is(f, i, ")");
    closes |= is(f, i, ")");
    assigns |= !depth && is(f, i, "=");
    if (is(f, i, "{")) {
      // a brace after a parenthesis and with no = before it starts a function
      if (!depth && !paren && closes && !assigns && !*body)
        *body = i;
      depth++;
    } else if (is(f, i, "}")) {
      if (!--depth && *body)
        return i + 1;
    } else if (is(f, i, ";") && !depth && !paren) {
      return i + 1;
    }
  }
  return i;
}

static spans_t
spans_of(const struct file *f)
{
  spans_t spans = {0};

  for (size_t i = 0; i < f->code.n;) {
    struct span span = {i, 0, 0};

    if (is(f, i, "}")) {
      i++;
      continue;
    }
    span.end = item_end(f, i, &span.body);
    PUSH(spans, span);
    i = span.end;
  }
  return spans;
}

// whether the last name in [first, at) is name
static int
named_before(const struct file *f, size_t first, size_t at, const char *name)
{
  while (at > first)
    if (f->code.v[--at].kind == C_IDENT)
      return is(f, at, name);
  return 0;
}

// whether the item gives name: as a function, a macro, a tag, a type or a variable
static int
defines(const struct file *f, const struct span *span, const char *name)
{
  size_t i, brace = 0, close = 0;
  int    depth = 0;

  if (is(f, span->first, "#"))
    return is(f, span->first + 1, "define") && is(f, span->first + 2, name);
  for (i = span->first; i < span->end; i++) {
    if (is(f, i, "{")) {
      if (!depth++ && !brace)
        brace = i;
    } else if (is(f, i, "}")) {
      if (!--depth)
        close = i;
    } else if (is(f, i, "(") && !depth) {
      size_t j = i + 1;

      // a pointer to a function has its name inside the parenthesis
      if (is(f, j, "*")) {
        while (is(f, j, "*"))
          j++;
        return is(f, j, name);
      }
      if (!is(f, i - 1, "__attribute__") && !is(f, i - 1, "__declspec"))
        return named_before(f, span->first, i, name);
      i = past_parenthesis(f, i, span->end) - 1;
    }
  }
  // the tag before the brace, and the type named after it
  if (brace)
    return named_before(f, span->first, brace, name) || named_before(f, close, span->end, name);
  for (i = span->first; i < span->end; i++)
    if (is(f, i, "=") || is(f, i, "[") || is(f, i, ";"))
      break;
  return named_before(f, span->first, i, name);
}

// where the comment right above the token at starts, with no blank line between
static size_t
comment_above(const struct file *f, const struct ctoken *at)
{
  size_t i = 0, start = at->start;
  int    line = at->line;

  while (i < f->all.n && f->all.v[i].start < at->start)
    i++;
  while (i) {
    const struct ctoken *c = &f->all.v[--i];

    if (c->kind != C_COMMENT || !c->first || line - c->end_line > 1)
      break;
    start = c->start;
    line  = c->line;
  }
  while (start && f->text[start - 1] != '\n')
    start--;
  return start;
}

// the lines of text without those for mkman, with tabs opened and the shared indent cut
static char *
tidy(const char *text)
{
  lines_t    lines  = split_lines(copy(text));
  strs_t     kept   = {0};
  struct buf out    = {0};
  size_t     indent = (size_t)-1, first = 0, last;

  for (size_t i = 0; i < lines.n; i++) {
    const char *s    = lines.v[i].text;
    struct buf  line = {0};

    if (strstr(s, SNIP) || strstr(s, "?man"))
      continue;
    put(&line, "", 0);
    for (; *s; s++) {
      if (*s == '\t')
        do
          put(&line, " ", 1);
        while (line.n % TAB);
      else
        put(&line, s, 1);
    }
    PUSH(kept, line.s);
    if (*trim(copy(line.s)) && strspn(line.s, " ") < indent)
      indent = strspn(line.s, " ");
  }
  for (last = kept.n; last && !*trim(copy(kept.v[last - 1]));)
    last--;
  while (first < last && !*trim(copy(kept.v[first])))
    first++;
  put(&out, "", 0);
  for (size_t i = first; i < last; i++)
    putf(&out, "%s\n", strlen(kept.v[i]) > indent ? kept.v[i] + indent : "");
  return out.s;
}

// the lines between the markers of the snippet name, or NULL. a marker is a line
// with "?snip NAME", in a comment of any language, and "?snip" alone ends it
static char *
region(const char *text, const char *name)
{
  const char *p = text, *start = NULL;

  while ((p = strstr(p, SNIP))) {
    const char *line = p;
    char       *word;

    while (line > text && line[-1] != '\n')
      line--;
    skip(&p, SNIP);
    if (start)
      return copyn(start, (size_t)(line - start));
    while (*p == ' ' || *p == '\t')
      p++;
    word = take_until(&p, " \t\n*");
    if (!strcmp(word, name)) {
      take_until(&p, "\n");
      skip(&p, "\n");
      start = p;
    }
  }
  return NULL;
}

// the file and the name of FILE#NAME
static const char *
split_spec(const struct source *src, const char *spec, int line, const char **name)
{
  const char *hash = strrchr(spec, '#');
  char       *path;

  if (!hash || !hash[1])
    die_at(src->path, line, "code is named FILE#NAME, or #NAME for this file: %s", spec);
  *name = hash + 1;
  if (hash == spec)
    return src->path;
  path = copyn(spec, (size_t)(hash - spec));
  PUSH(read, path);
  return path;
}

// the whole of what spec names; *cut is where its body starts, 0 without one
static char *
lookup(const struct source *src, const char *spec, int line, size_t *cut, int comment)
{
  const char *name, *path = split_spec(src, spec, line, &name);
  struct file f = lex_file(path);
  spans_t     spans;
  char       *found;
  size_t      chosen = (size_t)-1, start, last;

  *cut = 0;
  if ((found = region(f.text, name)))
    return found;
  spans = spans_of(&f);
  for (size_t i = 0; i < spans.n; i++) {
    if (!defines(&f, &spans.v[i], name))
      continue;
    // a definition is quoted before a declaration of the same name
    if (chosen == (size_t)-1 || (spans.v[i].body && !spans.v[chosen].body))
      chosen = i;
  }
  if (chosen == (size_t)-1)
    die_at(src->path, line, "%s defines no %s", path, name);
  start = f.code.v[spans.v[chosen].first].start;
  if (comment)
    start = comment_above(&f, &f.code.v[spans.v[chosen].first]);
  last = spans.v[chosen].end - 1;
  if (spans.v[chosen].body)
    *cut = f.code.v[spans.v[chosen].body].start - start;
  return copyn(f.text + start, f.code.v[last].start + f.code.v[last].len - start);
}

char *
code_quote(const struct source *src, const char *spec, int signature, int line)
{
  size_t cut;
  char  *s = lookup(src, spec, line, &cut, 1);

  if (signature && cut) {
    struct buf b = {0};

    while (cut && isspace((unsigned char)s[cut - 1]))
      cut--;
    put(&b, s, cut);
    puts_buf(&b, ";");
    s = b.s;
  }
  return tidy(s);
}

// comments and layout can change without the code changing
unsigned
code_hash(const struct source *src, const char *spec, int line)
{
  size_t     cut;
  char      *s   = lookup(src, spec, line, &cut, 0);
  ctokens_t  t   = clex(s);
  struct buf out = {0};

  put(&out, "", 0);
  for (size_t i = 0; i < t.n; i++)
    if (t.v[i].kind != C_COMMENT)
      putf(&out, "%s ", c_text(s, &t.v[i]));
  return hash_text(out.s);
}
