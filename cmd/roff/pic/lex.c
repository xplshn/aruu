/* see LICENSE file for copyright and license details */
/* the words of a description. what is read is a stack of texts: a macro, a loop body or a copied
 * file is pushed on it. one pushed with a barrier ends for its reader, the others run on into
 * what is under them */
#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "pic.h"

/* macros which call themselves are refused past DEPTH. BACK tokens may be given back */
enum { DEPTH = 1000, ARGS = 9, BACK = 4 };

struct input {
  char *text, *p;
  int   barrier;
};

struct macro {
  char *name, *body;
};

static struct input *in;
static int           nin, insz;
static struct macro *macros;
static int           nmacros;
static struct token  ahead, back[BACK];
static int           peeked, nback, line = 1, linestart = 1;

int
lex_line(void)
{
  return line;
}

void
picerr(const char *fmt, ...)
{
  char    why[256];
  va_list ap;

  va_start(ap, fmt);
  vsnprintf(why, sizeof(why), fmt, ap);
  va_end(ap);
  eprintf("line %d of the picture: %s", line, why);
}

void
lex_push(const char *text, int barrier)
{
  if (nin == DEPTH)
    picerr("more than %d macros inside one another\n", DEPTH);
  if (nin == insz) {
    insz = insz ? 2 * insz : 16;
    in   = ereallocarray(in, insz, sizeof(in[0]));
  }
  in[nin].text    = estrdup(text);
  in[nin].p       = in[nin].text;
  in[nin].barrier = barrier;
  nin++;
}

void
lex_file(const char *path)
{
  struct sbuf sb;
  FILE       *f;
  int         c;

  if (!(f = fopen(path, "r")))
    picerr("%s cannot be read\n", path);
  sbuf_init(&sb);
  while ((c = fgetc(f)) != EOF)
    sbuf_add(&sb, c);
  if (ferror(f))
    picerr("%s cannot be read\n", path);
  fclose(f);
  lex_push(sbuf_buf(&sb), 0);
  sbuf_done(&sb);
}

static void
forget(void)
{
  if (peeked)
    free(ahead.s);
  peeked = 0;
  while (nback)
    free(back[--nback].s);
}

void
lex_pop(void)
{
  forget();
  while (nin) {
    int barrier = in[--nin].barrier;

    free(in[nin].text);
    if (barrier)
      break;
  }
}

const char *
lex_macro(const char *name)
{
  int i;

  for (i = 0; i < nmacros; i++)
    if (macros[i].body && !strcmp(macros[i].name, name))
      return macros[i].body;
  return NULL;
}

/* takes body, which is NULL for a macro to forget */
void
lex_define(const char *name, char *body)
{
  int i;

  for (i = 0; i < nmacros && strcmp(macros[i].name, name); i++)
    ;
  if (i == nmacros) {
    if (!body)
      return;
    macros         = ereallocarray(macros, ++nmacros, sizeof(macros[0]));
    macros[i].name = estrdup(name);
    macros[i].body = NULL;
  }
  free(macros[i].body);
  macros[i].body = body;
}

/* the macros of one picture stay for the next one, the inputs do not */
void
lex_reset(void)
{
  forget();
  while (nin)
    free(in[--nin].text);
  line      = 1;
  linestart = 1;
}

/* the next character without taking it, dropping the inputs which are read to their end */
static int
look(void)
{
  while (nin && !*in[nin - 1].p && !in[nin - 1].barrier)
    free(in[--nin].text);
  return nin ? (unsigned char)*in[nin - 1].p : 0;
}

static int
get(void)
{
  int c = look();

  if (c) {
    in[nin - 1].p++;
    if (c == '\n' && nin == 1)
      line++;
  }
  return c;
}

static int
second(void)
{
  return look() ? (unsigned char)in[nin - 1].p[1] : 0;
}

/* blanks, comments and lines continued by a backslash */
static void
blanks(void)
{
  for (;;) {
    int c = look();

    if (c == ' ' || c == '\t') {
      get();
    } else if (c == '\\' && second() == '\n') {
      get();
      get();
    } else if (c == '#') {
      while (look() && look() != '\n')
        get();
    } else {
      return;
    }
  }
}

static void
word(struct sbuf *sb)
{
  int c;

  while (isalnum(c = look()) || c == '_')
    sbuf_add(sb, get());
}

char *
lex_name(void)
{
  struct sbuf sb;
  char       *name;

  blanks();
  if (!isalpha(look()) && look() != '_')
    return NULL;
  sbuf_init(&sb);
  word(&sb);
  name = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  return name;
}

char *
lex_rawline(void)
{
  struct sbuf sb;
  char       *s;
  int         c;

  if (!look())
    return NULL;
  sbuf_init(&sb);
  while ((c = get()) && c != '\n')
    sbuf_add(&sb, c);
  s = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  return s;
}

static void
quoted(struct sbuf *sb)
{
  int c;

  get();
  while ((c = get()) && c != '"') {
    if (c == '\\' && look() == '"')
      c = get();
    sbuf_add(sb, c);
  }
  if (c != '"')
    picerr("a string lacks its closing quote\n");
}

/* copies a string with its quotes, whatever delimiters it holds */
static void
keep_quoted(struct sbuf *sb)
{
  int c;

  sbuf_add(sb, get());
  while ((c = get())) {
    sbuf_add(sb, c);
    if (c == '\\' && look())
      sbuf_add(sb, get());
    else if (c == '"')
      return;
  }
  picerr("a string lacks its closing quote\n");
}

char *
lex_body(void)
{
  struct sbuf sb;
  int         open, close, depth = 0, c;
  char       *body;

  blanks();
  while (look() == '\n') {
    get();
    blanks();
  }
  if (!(open = get()))
    picerr("a body is missing\n");
  close = open == '{' ? '}' : open;
  sbuf_init(&sb);
  while ((c = look())) {
    if (c == '"' && close != '"') {
      keep_quoted(&sb);
      continue;
    }
    get();
    if (c == close && !depth)
      break;
    depth += c == open && open != close ? 1 : c == close ? -1 : 0;
    sbuf_add(&sb, c);
  }
  if (c != close)
    picerr("a body lacks its closing %c\n", close);
  body = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  return body;
}

/* appends body with $1 to $9 replaced by the arguments */
void
lex_apply(struct sbuf *sb, const char *body, char *const *args, int n)
{
  const char *s;

  for (s = body; *s; s++) {
    if (*s == '$' && s[1] >= '1' && s[1] <= '0' + ARGS) {
      if (s[1] - '1' < n)
        sbuf_append(sb, args[s[1] - '1']);
      s++;
    } else {
      sbuf_add(sb, *s);
    }
  }
}

/* pushes the text of a macro, with what is between the parentheses which may follow its name */
static void
expand(const char *name, const char *body)
{
  char       *args[ARGS];
  struct sbuf sb;
  int         n = 0, depth = 0, c;

  if (look() == '(') {
    get();
    sbuf_init(&sb);
    while ((c = look())) {
      if (c == '"') {
        keep_quoted(&sb);
        continue;
      }
      get();
      if (!depth && (c == ',' || c == ')')) {
        if (n == ARGS)
          picerr("%s takes no more than %d arguments\n", name, ARGS);
        args[n++] = estrdup(sbuf_buf(&sb));
        sbuf_cut(&sb, 0);
        if (c == ')')
          break;
        continue;
      }
      depth += c == '(' ? 1 : c == ')' ? -1 : 0;
      sbuf_add(&sb, c);
    }
    sbuf_done(&sb);
    if (c != ')')
      picerr("the arguments of %s lack their )\n", name);
  }
  sbuf_init(&sb);
  lex_apply(&sb, body, args, n);
  lex_push(sbuf_buf(&sb), 0);
  sbuf_done(&sb);
  while (n)
    free(args[--n]);
}

static struct token
token(int type, struct sbuf *sb)
{
  struct token t = {type, estrdup(sbuf_buf(sb)), 0};

  sbuf_done(sb);
  return t;
}

static struct token
number(struct sbuf *sb)
{
  struct token t;
  int          c;

  while (isdigit(c = look()) || c == '.')
    sbuf_add(sb, get());
  if ((c == 'e' || c == 'E') && (isdigit(second()) || second() == '-' || second() == '+')) {
    sbuf_add(sb, get());
    sbuf_add(sb, get());
    while (isdigit(look()))
      sbuf_add(sb, get());
  }
  /* 1st, 2nd, 3rd and 4th count objects */
  c = look();
  if ((c == 's' && second() == 't') || (c == 'n' && second() == 'd')
      || (c == 'r' && second() == 'd') || (c == 't' && second() == 'h')) {
    get();
    get();
    t     = token(T_NTH, sb);
    t.num = atof(t.s);
    return t;
  }
  if (c == 'i' || c == 'I') /* inches, which all numbers are */
    get();
  t     = token(T_NUM, sb);
  t.num = atof(t.s);
  return t;
}

static struct token
scan(void)
{
  static const char *const ops[] = {
      "<->", "->", "<-", "<=", ">=", "==", "!=", "&&", "||", ":=", "+", "-", "*", "/", "%", "^",
      "=",   "(",  ")",  "{",  "}",  "[",  "]",  ",",  ":",  ".",  "<", ">", "!", "`", "'",
  };
  struct sbuf sb;
  const char *body;
  int         c, start;
  size_t      i, n;

  for (;;) {
    blanks();
    c         = look();
    start     = linestart;
    linestart = 0;
    sbuf_init(&sb);
    if (!c)
      return token(T_END, &sb);
    if (c == '\n' || c == ';') {
      linestart = c == '\n';
      sbuf_add(&sb, get());
      return token(T_SEP, &sb);
    }
    /* a line which begins with a point, or with a backslash, is for troff */
    if (start && ((c == '.' && !isdigit(second())) || c == '\\')) {
      while (look() && look() != '\n')
        sbuf_add(&sb, get());
      return token(T_RAW, &sb);
    }
    if (c == '"') {
      quoted(&sb);
      return token(T_STR, &sb);
    }
    if (isdigit(c) || (c == '.' && isdigit(second())))
      return number(&sb);
    if (isalpha(c) || c == '_') {
      word(&sb);
      if (!(body = lex_macro(sbuf_buf(&sb))))
        return token(T_NAME, &sb);
      expand(sbuf_buf(&sb), body);
      sbuf_done(&sb);
      continue;
    }
    for (i = 0; i < LEN(ops); i++)
      if (!strncmp(in[nin - 1].p, ops[i], strlen(ops[i]))) {
        for (n = strlen(ops[i]); n; n--)
          sbuf_add(&sb, get());
        return token(T_OP, &sb);
      }
    picerr("%c is no part of a picture\n", c);
  }
}

struct token *
lex_peek(void)
{
  if (!peeked) {
    ahead  = nback ? back[--nback] : scan();
    peeked = 1;
  }
  return &ahead;
}

/* the caller frees the text of the token */
struct token
lex_next(void)
{
  struct token t = *lex_peek();

  peeked = 0;
  return t;
}

/* gives a token back, to be read next */
void
lex_unget(struct token t)
{
  if (nback + peeked >= BACK)
    picerr("too many words given back\n");
  if (peeked)
    back[nback++] = ahead;
  peeked        = 0;
  back[nback++] = t;
}

int
lex_is(const char *w)
{
  struct token *t = lex_peek();

  return (t->type == T_NAME || t->type == T_OP) && !strcmp(t->s, w);
}

int
lex_take(const char *w)
{
  if (!lex_is(w))
    return 0;
  free(lex_next().s);
  return 1;
}

void
lex_expect(const char *w)
{
  if (!lex_take(w))
    picerr("%s is wanted before %s\n", w, lex_peek()->s);
}
