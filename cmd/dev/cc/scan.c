/* text into tokens. a source is read whole, its lines already joined where a
   backslash ended them, so a spelling is a slice of it */
#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"

struct scanner {
  int             chr;
  bool            sawspace;
  bool            bol;
  const char     *p, *end;
  char           *text;
  struct location loc;
  struct scanner *next;
};

static struct scanner *scanner;

/* assembly spells $ before an immediate, where c takes it as part of a name */
bool scanasm;

/* spellings are kept for as long as the compiler runs */
static char *
keep(const char *s, size_t n)
{
  static char *pos, *end;
  size_t       size;
  char        *r;

  if (!pos || (size_t)(end - pos) <= n) {
    size = n + 1 > 1 << 16 ? n + 1 : 1 << 16;
    pos  = xmalloc(size);
    end  = pos + size;
  }
  r    = memcpy(pos, s, n);
  r[n] = '\0';
  pos += n + 1;
  return r;
}

static void
nextchar(struct scanner *s)
{
  /* a newline belongs to the line it ends */
  if (s->chr == '\n')
    ++s->loc.line, s->loc.col = 0;
  ++s->loc.col;
  s->chr = s->p < s->end ? (unsigned char)*s->p++ : EOF;
}

/* where the present character is */
static const char *
here(const struct scanner *s)
{
  return s->chr == EOF ? s->p : s->p - 1;
}

/* join the lines a backslash continues and drop the returns before newlines,
   in place. the newlines taken out follow the joined line, so that later lines
   keep their numbers */
static size_t
join(char *text, size_t n)
{
  size_t in, out = 0, owed = 0, skip;

  for (in = 0; in < n; ++in) {
    if (text[in] == '\\') {
      skip = in + 1 < n && text[in + 1] == '\r' ? 2 : 1;
      if (in + skip < n && text[in + skip] == '\n') {
        in += skip;
        ++owed;
        continue;
      }
    } else if (text[in] == '\r' && in + 1 < n && text[in + 1] == '\n') {
      continue;
    }
    text[out++] = text[in];
    if (text[in] == '\n') {
      for (; owed; --owed)
        text[out++] = '\n';
    }
  }
  return out;
}

static int
op2(struct scanner *s, int t1, int t2)
{
  nextchar(s);
  if (s->chr != '=')
    return t1;
  nextchar(s);
  return t2;
}

static int
op3(struct scanner *s, int t1, int t2, int t3)
{
  int c;

  c = s->chr;
  nextchar(s);
  if (s->chr == '=') {
    nextchar(s);
    return t2;
  }
  if (s->chr != c)
    return t1;
  nextchar(s);
  return t3;
}

static int
op4(struct scanner *s, int t1, int t2, int t3, int t4)
{
  int c;

  c = s->chr;
  nextchar(s);
  if (s->chr == '=') {
    nextchar(s);
    return t2;
  }
  if (s->chr != c)
    return t1;
  nextchar(s);
  if (s->chr != '=')
    return t3;
  nextchar(s);
  return t4;
}

/* asked of every character of every name, so no locale table */
static bool
isnamechar(int c)
{
  return (unsigned)((c | 0x20) - 'a') < 26 || (unsigned)(c - '0') < 10 || c == '_'
         || (c == '$' && !scanasm);
}

static int
ident(struct scanner *s, const char *start)
{
  const char *p;

  if (isnamechar(s->chr)) {
    /* a name has no newline to count: run over it at once */
    for (p = s->p; p < s->end && isnamechar((unsigned char)*p); ++p)
      ;
    s->loc.col += p - s->p;
    s->p = p;
    nextchar(s);
  }
  return tokenget(start, here(s) - start);
}

/* a preprocessing number: digits, letters, points and signed exponents */
static enum tokenkind
number(struct scanner *s)
{
  int last;

  for (;;) {
    last = s->chr;
    nextchar(s);
    if (isalnum(s->chr) || s->chr == '_' || s->chr == '.')
      continue;
    if ((s->chr == '+' || s->chr == '-') && last && strchr("eEpP", last))
      continue;
    /* a separator between digits */
    if (s->chr == '\'' && s->p < s->end && isalnum((unsigned char)*s->p))
      continue;
    return TNUMBER;
  }
}

/* what an escape says is for the parser: here only the quote it may hide */
static enum tokenkind
quoted(struct scanner *s, int quote, enum tokenkind kind)
{
  nextchar(s);
  for (;;) {
    if (s->chr == quote) {
      nextchar(s);
      return kind;
    }
    /* skipped groups and assembly have apostrophes of their own */
    if (s->chr == '\n' || s->chr == EOF)
      return TOTHER;
    if (s->chr == '\\')
      nextchar(s);
    if (s->chr != '\n' && s->chr != EOF)
      nextchar(s);
  }
}

static bool
comment(struct scanner *s)
{
  int last;

  switch (s->chr) {
    case '/': /* c++-style comment */
      do
        nextchar(s);
      while (s->chr != '\n' && s->chr != EOF);
      break;
    case '*': /* c-style comment */
      nextchar(s);
      do {
        last = s->chr;
        nextchar(s);
        if (s->chr == EOF)
          error(&s->loc, "EOF in comment");
      } while (last != '*' || s->chr != '/');
      nextchar(s);
      break;
    default:
      return false;
  }
  s->sawspace = true;
  return true;
}

static int
scankind(struct scanner *s, struct location *loc, const char **start)
{
  enum tokenkind tok;
  const char    *p;

again:
  *loc   = s->loc;
  *start = here(s);
  switch (s->chr) {
    case ' ':
    case '\t':
    case '\f':
    case '\v':
    case '\r':
      s->sawspace = true;
      nextchar(s);
      goto again;
    case '!':
      return op2(s, TLNOT, TNEQ);
    case '"':
      return quoted(s, '"', TSTRINGLIT);
    case '#':
      nextchar(s);
      if (s->chr != '#')
        return THASH;
      nextchar(s);
      return THASHHASH;
    case '%':
      return op2(s, TMOD, TMODASSIGN);
    case '&':
      return op3(s, TBAND, TBANDASSIGN, TLAND);
    case '\'':
      return quoted(s, '\'', TCHARCONST);
    case '*':
      return op2(s, TMUL, TMULASSIGN);
    case '+':
      return op3(s, TADD, TADDASSIGN, TINC);
    case '-':
      tok = op3(s, TSUB, TSUBASSIGN, TDEC);
      if (tok != TSUB || s->chr != '>')
        return tok;
      nextchar(s);
      return TARROW;
    case '/':
      tok = op2(s, TDIV, TDIVASSIGN);
      if (tok == TDIV && comment(s))
        goto again;
      return tok;
    case '<':
      return op4(s, TLESS, TLEQ, TSHL, TSHLASSIGN);
    case '=':
      return op2(s, TASSIGN, TEQL);
    case '>':
      return op4(s, TGREATER, TGEQ, TSHR, TSHRASSIGN);
    case '^':
      return op2(s, TXOR, TXORASSIGN);
    case '|':
      return op3(s, TBOR, TBORASSIGN, TLOR);
    case '\n':
      nextchar(s);
      return TNEWLINE;
    case '[':
      nextchar(s);
      return TLBRACK;
    case ']':
      nextchar(s);
      return TRBRACK;
    case '(':
      nextchar(s);
      return TLPAREN;
    case ')':
      nextchar(s);
      return TRPAREN;
    case '{':
      nextchar(s);
      return TLBRACE;
    case '}':
      nextchar(s);
      return TRBRACE;
    case '.':
      nextchar(s);
      if (isdigit(s->chr))
        return number(s);
      if (s->chr != '.' || s->p >= s->end || *s->p != '.')
        return TPERIOD;
      nextchar(s);
      nextchar(s);
      return TELLIPSIS;
    case '~':
      nextchar(s);
      return TBNOT;
    case '?':
      nextchar(s);
      return TQUESTION;
    case ':':
      nextchar(s);
      if (s->chr != ':')
        return TCOLON;
      nextchar(s);
      return TCOLONCOLON;
    case ';':
      nextchar(s);
      return TSEMICOLON;
    case ',':
      nextchar(s);
      return TCOMMA;
    case 'L':
    case 'U':
    case 'u':
      p = here(s);
      nextchar(s);
      if (*p == 'u' && s->chr == '8')
        nextchar(s);
      if (s->chr == '\'')
        return quoted(s, '\'', TCHARCONST);
      if (s->chr == '"')
        return quoted(s, '"', TSTRINGLIT);
      return ident(s, p);
    case EOF:
      return TEOF;
    default:
      if (isdigit(s->chr))
        return number(s);
      if (isnamechar(s->chr))
        return ident(s, here(s));
      nextchar(s);
      return TOTHER;
  }
}

static void
scanpush(const char *name, char *text, size_t len)
{
  struct scanner *s = xmalloc(sizeof(*s));

  *s          = (struct scanner){.bol = true, .text = text, .p = text};
  s->end      = text + join(text, len);
  s->loc.file = name;
  s->loc.line = 1;
  s->next     = scanner;
  scanner     = s;
  nextchar(s);
}

void
scanfrom(const char *name, FILE *file)
{
  char  *text = NULL;
  size_t len = 0, cap = 0, n;

  do {
    if (cap - len < 1 << 14) {
      cap  = cap ? cap * 2 : 1 << 16;
      text = xreallocarray(text, cap, 1);
    }
    n = fread(text + len, 1, cap - len, file);
    len += n;
  } while (n);
  if (ferror(file))
    fatal("read %s:", name);
  if (file != stdin)
    fclose(file);
  scanpush(name, text, len);
}

void
scanmem(const char *name, const char *text, size_t len)
{
  char *copy = xmalloc(len ? len : 1);

  if (len)
    memcpy(copy, text, len);
  scanpush(name, copy, len);
}

void
scanpop(void)
{
  struct scanner *s = scanner;

  scanner = s->next;
  free(s->text);
  free(s);
}

void
scansetloc(struct location loc)
{
  scanner->loc = loc;
}

/* the header name of an #include, when one is written there */
char *
scaninclude(bool *is_system)
{
  struct scanner *s = scanner;
  const char     *start;
  char           *name;
  int             delim;

  while (s->chr == ' ' || s->chr == '\t' || s->chr == '\f' || s->chr == '\v')
    nextchar(s);

  if (s->chr == '"')
    delim = '"';
  else if (s->chr == '<')
    delim = '>';
  else
    return NULL;
  *is_system = delim == '>';

  nextchar(s);
  start = here(s);
  while (s->chr != delim && s->chr != '\n' && s->chr != EOF)
    nextchar(s);
  if (s->chr != delim)
    return NULL;
  name = xmalloc(here(s) - start + 1);
  memcpy(name, start, here(s) - start);
  name[here(s) - start] = '\0';
  nextchar(s);
  return name;
}

/* the digit separators of c23 mean nothing to what reads numbers */
static void
unseparate(char *s)
{
  char *d = s;

  for (; *s; ++s) {
    if (*s != '\'')
      *d++ = *s;
  }
  *d = '\0';
}

/* one token of the current source. the end of it is TEOF, preceded by a newline
   when the last line has none */
void
scan(struct token *t)
{
  struct scanner *s = scanner;
  const char     *start;

  s->sawspace = false;
  t->kind     = scankind(s, &t->loc, &start);
  if (t->kind == TEOF && !s->bol)
    t->kind = TNEWLINE;
  switch (t->kind) {
    case TNUMBER:
    case TCHARCONST:
    case TSTRINGLIT:
    case TOTHER:
      t->lit = keep(start, here(s) - start);
      if (t->kind == TNUMBER)
        unseparate(t->lit);
      break;
    default:
      t->lit = NULL;
  }
  t->space = s->sawspace;
  t->bol   = s->bol;
  t->hide  = 0;
  s->bol   = t->kind == TNEWLINE;
}
