/* see LICENSE file for copyright and license details */
/* a source read as the compiler would: the conditionals of the configuration say
 * which of it is built. man comments in what is not built are not part of the page */
#include "mkman.h"

#include <ctype.h>
#include <string.h>

#define MARK "?man"

struct setting {
  char *key, *value;
};
static ARRAY(struct setting) settings;

static const char *
setting(const char *key)
{
  for (size_t i = 0; i < settings.n; i++)
    if (!strcmp(settings.v[i].key, key))
      return settings.v[i].value;
  return NULL;
}

// a string literal as the text it stands for
static char *
unquote(const char *path, int line, const char *s, size_t n)
{
  struct buf b = {0};

  if (n < 2 || s[n - 1] != '"')
    die_at(path, line, "a value does not end at its quote");
  put(&b, "", 0);
  for (size_t i = 1; i < n - 1; i++) {
    if (s[i] == '\\') {
      if (s[i + 1] != '\\' && s[i + 1] != '"')
        die_at(path, line, "unknown escape in a value");
      i++;
    }
    put(&b, s + i, 1);
  }
  return b.s;
}

// KEY="value" lines, and # lines which say nothing
void
config_read(const char *path)
{
  char     *text = read_file(path);
  ctokens_t t    = clex(text);

  for (size_t i = 0; i < t.n;) {
    size_t         end = i + 1;
    struct setting set;
    int            no = t.v[i].line;

    while (end < t.n && !t.v[end].first)
      end++;
    if (c_is(text, &t.v[i], "#")) {
      i = end;
      continue;
    }
    if (end - i != 3 || t.v[i].kind != C_IDENT || !c_is(text, &t.v[i + 1], "=") || t.v[i + 2].kind != C_STRING)
      die_at(path, no, "a setting is written KEY=\"value\"");
    set.key   = c_text(text, &t.v[i]);
    set.value = unquote(path, no, text + t.v[i + 2].start, t.v[i + 2].len);
    if (setting(set.key))
      die_at(path, no, "%s is set twice", set.key);
    PUSH(settings, set);
    i = end;
  }
}

/* conditions, in three values: one which cannot be decided matters only when the
 * others do not decide the whole */

#define UNKNOWN -1

struct condition {
  const char          *text;
  const struct ctoken *v;
  size_t               n, i;
};

static int
next_is(const struct condition *c, const char *word)
{
  return c->i < c->n && c_is(c->text, &c->v[c->i], word);
}

static int
accept(struct condition *c, const char *word)
{
  if (!next_is(c, word))
    return 0;
  c->i++;
  return 1;
}

static int either(struct condition *c);

// past what cannot be read, to where the condition may go on
static void
recover(struct condition *c)
{
  for (int depth = 0; c->i < c->n; c->i++) {
    if (!depth && (next_is(c, "&&") || next_is(c, "||") || next_is(c, ")")))
      return;
    depth += next_is(c, "(") - next_is(c, ")");
  }
}

// X, X == 0, defined X, !term, (condition)
static int
term(struct condition *c)
{
  const char *v;
  char       *name;
  int         value, defined, paren, equal;

  if (accept(c, "!")) {
    value = term(c);
    return value == UNKNOWN ? UNKNOWN : !value;
  }
  if (accept(c, "(")) {
    value = either(c);
    return accept(c, ")") ? value : UNKNOWN;
  }
  if (c->i >= c->n || c->v[c->i].kind != C_IDENT)
    return UNKNOWN;
  defined = accept(c, "defined");
  paren   = defined && accept(c, "(");
  if (c->i >= c->n || c->v[c->i].kind != C_IDENT)
    return UNKNOWN;
  name = c_text(c->text, &c->v[c->i++]);
  v    = setting(name);
  if (paren && !accept(c, ")"))
    return UNKNOWN;
  if (defined)
    return v != NULL;
  equal = accept(c, "==");
  if (equal || accept(c, "!=")) {
    if (next_is(c, "0") || next_is(c, "1")) {
      value = v && c_is(c->text, &c->v[c->i], v);
      c->i++;
      return value == equal;
    }
    return UNKNOWN;
  }
  return v && !strcmp(v, "1");
}

// a term with whatever follows it that no join starts, which makes it unknown
static int
whole_term(struct condition *c)
{
  int value = term(c);

  if (c->i < c->n && !next_is(c, "&&") && !next_is(c, "||") && !next_is(c, ")")) {
    recover(c);
    return UNKNOWN;
  }
  return value;
}

static int
both(struct condition *c)
{
  int value = whole_term(c);

  while (accept(c, "&&")) {
    int other = whole_term(c);

    if (!value || !other)
      value = 0;
    else if (other == UNKNOWN)
      value = UNKNOWN;
  }
  return value;
}

static int
either(struct condition *c)
{
  int value = both(c);

  while (accept(c, "||")) {
    int other = both(c);

    if (value == 1 || other == 1)
      value = 1;
    else if (other == UNKNOWN)
      value = UNKNOWN;
  }
  return value;
}

static int
evaluate(const char *text, const ctokens_t *t)
{
  struct condition c     = {text, t->v, t->n, 0};
  int              value = either(&c);

  return c.i == c.n ? value : UNKNOWN;
}

int
config_condition(const char *expr)
{
  ctokens_t t = clex(expr);

  return evaluate(expr, &t);
}

/* #if and its kin */

struct frame {
  int active, seen, else_seen;
  int unknown; // the line of a condition which could not be decided, or 0
};
typedef ARRAY(struct frame) frames_t;

// whether the first n frames are all taken
static int
active(const frames_t *frames, size_t n)
{
  for (size_t i = 0; i < n; i++)
    if (!frames->v[i].active)
      return 0;
  return 1;
}

static int
undecided(const frames_t *frames)
{
  for (size_t i = 0; i < frames->n; i++)
    if (frames->v[i].unknown)
      return frames->v[i].unknown;
  return 0;
}

// t is what follows the # of a directive
static void
directive(struct source *src, frames_t *frames, const ctokens_t *t)
{
  const char   *text = src->text;
  ctokens_t     rest = {0};
  struct frame *top  = frames->n ? &frames->v[frames->n - 1] : NULL;
  int           no;
  char         *word;

  if (!t->n)
    return;
  no   = t->v[0].line;
  word = c_text(text, &t->v[0]);
  for (size_t i = 1; i < t->n; i++)
    PUSH(rest, t->v[i]);

  if (!strcmp(word, "if") || !strcmp(word, "ifdef") || !strcmp(word, "ifndef")) {
    struct frame f = {0, 1, 0, 0};

    // a region which is not taken reads no condition
    if (active(frames, frames->n)) {
      int value;

      if (word[2]) {
        if (!rest.n)
          die_at(src->path, no, "#%s without a name", word);
        value = (setting(c_text(text, &rest.v[0])) != NULL) != (word[2] == 'n');
      } else {
        value = evaluate(text, &rest);
      }
      if (value == UNKNOWN)
        f.unknown = no;
      else
        f.active = f.seen = value;
    }
    PUSH(*frames, f);
    return;
  }
  if (strcmp(word, "else") && strcmp(word, "elif") && strcmp(word, "endif"))
    return;
  if (!top)
    die_at(src->path, no, "#%s without #if", word);
  if (!strcmp(word, "endif")) {
    frames->n--;
    return;
  }
  if (top->else_seen)
    die_at(src->path, no, "#%s after #else", word);
  top->active = 0;
  if (!strcmp(word, "else")) {
    top->else_seen = 1;
    top->active    = !top->seen && active(frames, frames->n - 1);
    top->seen      = 1;
  } else if (!top->unknown && !top->seen && active(frames, frames->n - 1)) {
    int value = evaluate(text, &rest);

    if (value == UNKNOWN) {
      top->unknown = no;
      top->seen    = 1;
    } else {
      top->active = top->seen = value;
    }
  }
}

static const char *
trimmed(const char *s, const char **end)
{
  while (s < *end && isspace((unsigned char)*s))
    s++;
  while (*end > s && isspace((unsigned char)(*end)[-1]))
    --*end;
  return s;
}

// one line of a man comment, from s to end
static void
man_line(struct source *src, const char *s, const char *end, int no, int in_block)
{
  struct line line;

  s = trimmed(s, &end);
  // the stars a block comment starts its lines with are not text
  if (in_block && s < end && *s == '*' && (s + 1 == end || isspace((unsigned char)s[1])))
    s = trimmed(s + 1, &end);
  if (end - s >= 7 && !strncmp(s, "// " MARK, 7))
    s = trimmed(s + 7, &end);
  line.text = copyn(s, (size_t)(end - s));
  line.no   = no;
  line.at   = (size_t)(s - src->text);
  PUSH(src->man, line);
}

static void
comment(struct source *src, const frames_t *frames, const struct ctoken *t)
{
  const char *s = src->text + t->start, *end = s + t->len;
  int         block = s[1] == '*', no = t->line;

  s += 2;
  if (block && c_closed(src->text, t))
    end -= 2;
  while (*s == ' ' || *s == '\t')
    s++;
  if (!skip(&s, MARK))
    return;
  if (!c_closed(src->text, t))
    die_at(src->path, no, "a man comment does not end");
  if (undecided(frames))
    die_at(src->path, undecided(frames), "a man comment is inside this condition, which cannot be read");
  if (!active(frames, frames->n)) {
    struct buf text = {0};

    put(&text, s, (size_t)(end - s));
    PUSH(src->unbuilt, text.s);
    return;
  }
  for (;;) {
    const char *eol = memchr(s, '\n', (size_t)(end - s));

    man_line(src, s, eol ? eol : end, no, block && no > t->line);
    if (!eol)
      return;
    s = eol + 1;
    no++;
  }
}

void
source_read(struct source *src, const char *path)
{
  frames_t  frames = {0};
  ctokens_t all;

  src->path = path;
  src->text = read_file(path);
  all       = clex(src->text);
  for (size_t i = 0; i < all.n;) {
    const struct ctoken *t = &all.v[i];

    if (t->first && c_is(src->text, t, "#")) {
      ctokens_t words = {0};
      size_t    end;

      for (end = i + 1; end < all.n && (all.v[end].kind == C_COMMENT || !all.v[end].first); end++)
        if (all.v[end].kind != C_COMMENT)
          PUSH(words, all.v[end]);
      directive(src, &frames, &words);
      // the comments of its lines, and below it, are read in what it opens or closes
      for (size_t k = i + 1; k < end; k++)
        if (all.v[k].kind == C_COMMENT)
          comment(src, &frames, &all.v[k]);
      i = end;
      continue;
    }
    if (t->kind == C_COMMENT)
      comment(src, &frames, t);
    else if (active(&frames, frames.n))
      PUSH(src->code, *t);
    i++;
  }
  if (frames.n)
    die_at(path, all.v[all.n - 1].end_line, "a conditional does not end");
}
