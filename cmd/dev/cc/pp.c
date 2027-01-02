/* macro expansion by hide sets: every token carries the names of the macros that
   made it, and none of those expands it again. tokens to be read again wait on
   a stack of frames, above the files */
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"
#include "pp.h"

enum macrokind {
  MOBJECT,
  MFUNC,
  /* the built in ones, which only ask or answer */
  MLINE,
  MFILE,
  MBASEFILE,
  MFILENAME,
  MLEVEL,
  MCOUNTER,
  MPRAGMA,
  MHASINCLUDE,
  MHASINCLUDENEXT,
  MHASEMBED,
  MHASATTRIBUTE,
  MHASCATTRIBUTE,
  MHASBUILTIN,
};

/* a body token is a parameter, the start of __VA_OPT__, or itself */
enum { REFNONE = -1, REFVAOPT = -2 };

struct macro {
  unsigned char   kind;
  bool            variadic;
  int             nparam;
  enum tokenkind *param;
  struct token   *body;
  int            *ref;
  size_t          nbody;
};

struct arg {
  struct array raw, exp;
  bool         expanded;
};

struct frame {
  struct token *tok;
  size_t        len, pos;
  /* reading stops here rather than going on to what is below */
  bool barrier;
};

struct hsnode {
  int      name;
  unsigned next;
};

struct cond {
  bool on, done, seenelse;
};

enum ppflags ppflags;

static struct array   macros, frames, hsnodes, conds;
static enum tokenkind idefined, ivaopt, icounter;

/* hide sets are shared lists, 0 the empty one */

static bool
hshas(unsigned s, int name)
{
  for (; s; s = ELEM(hsnodes, struct hsnode, s)->next) {
    if (ELEM(hsnodes, struct hsnode, s)->name == name)
      return true;
  }
  return false;
}

static unsigned
hsadd(unsigned s, int name)
{
  static unsigned lasts, lastr;
  static int      lastname;
  struct hsnode  *n;

  if (hshas(s, name))
    return s;
  /* the tokens of one expansion ask for the same node */
  if (lastr && lasts == s && lastname == name)
    return lastr;
  if (!hsnodes.len)
    arrayadd(&hsnodes, sizeof(*n));
  n        = arrayadd(&hsnodes, sizeof(*n));
  n->name  = name;
  n->next  = s;
  lasts    = s;
  lastname = name;
  lastr    = COUNT(hsnodes, struct hsnode) - 1;
  return lastr;
}

static unsigned
hsunion(unsigned a, unsigned b)
{
  static unsigned lasta, lastb, lastr;
  unsigned        r, s;

  if (!a)
    return b;
  if (!b || a == b)
    return a;
  if (a == lasta && b == lastb)
    return lastr;
  for (r = a, s = b; s; s = ELEM(hsnodes, struct hsnode, s)->next)
    r = hsadd(r, ELEM(hsnodes, struct hsnode, s)->name);
  lasta = a, lastb = b;
  return lastr = r;
}

static unsigned
hsinter(unsigned a, unsigned b)
{
  unsigned r = 0;

  if (a == b)
    return a;
  for (; a; a = ELEM(hsnodes, struct hsnode, a)->next) {
    if (hshas(b, ELEM(hsnodes, struct hsnode, a)->name))
      r = hsadd(r, ELEM(hsnodes, struct hsnode, a)->name);
  }
  return r;
}

static struct macro *
lookup(int name)
{
  return name >= TPPIDENT ? arraygetptr(&macros, name - TPPIDENT) : NULL;
}

bool
ppdefined(int name)
{
  return lookup(name) != NULL;
}

const char *
ppspell(const struct token *t)
{
  if (t->kind == TNEWLINE)
    return "\n";
  if (t->kind == TPLACEMARK || t->kind == TEOF)
    return "";
  return t->lit ? t->lit : tokenstr(t->kind);
}

/* the stream */

void
pppush(struct token *tok, size_t len, bool barrier)
{
  struct frame *f = arrayadd(&frames, sizeof(*f));

  *f = (struct frame){.tok = tok, .len = len, .barrier = barrier};
}

void
pppop(void)
{
  struct frame *f = arraylast(&frames, sizeof(*f));

  free(f->tok);
  frames.len -= sizeof(*f);
}

static void
unread(const struct token *t, size_t n)
{
  struct token *copy;

  if (!n)
    return;
  copy = xreallocarray(NULL, n, sizeof(*copy));
  memcpy(copy, t, n * sizeof(*copy));
  pppush(copy, n, false);
}

static void directive(const struct token *);
static void skipline(void);

/* whether a word after # begins a directive */
static bool
directivename(int kind)
{
  switch (kind) {
    case TNEWLINE:
    case TNUMBER:
    case TIF:
    case TIFDEF:
    case TIFNDEF:
    case TELIF:
    case TELIFDEF:
    case TELIFNDEF:
    case TELSE:
    case TENDIF:
    case TINCLUDE:
    case TINCLUDE_NEXT:
    case TEMBED:
    case TDEFINE:
    case TUNDEF:
    case TLINE:
    case TERROR:
    case TWARNING:
    case TPRAGMA:
      return true;
    default:
      return false;
  }
}

static bool
skipping(void)
{
  return conds.len && !((struct cond *)arraylast(&conds, sizeof(struct cond)))->on;
}

/* the next token of the files, directives obeyed and skipped groups left out */
static void
fromfile(struct token *t)
{
  for (;;) {
    scan(t);
    if (t->kind == TEOF) {
      if (COUNT(conds, struct cond) > *ppconds())
        error(&t->loc, "unterminated conditional directive");
      if (!ppincdepth)
        return;
      ppfileend(&t->loc);
      continue;
    }
    if (t->bol && t->kind == THASH) {
      struct token name, hash = *t;

      scan(&name);
      /* assembly has comments that begin like directives: they pass through */
      if (scanasm && !directivename(name.kind)) {
        if (skipping()) {
          skipline();
          continue;
        }
        unread(&name, 1);
        *t = hash;
        return;
      }
      directive(&name);
      /* a directive may leave tokens of its own to be read */
      if (frames.len) {
        ppraw(t);
        return;
      }
      continue;
    }
    if (!skipping())
      return;
  }
}

void
ppraw(struct token *t)
{
  struct frame *f;

  while (frames.len) {
    f = arraylast(&frames, sizeof(*f));
    if (f->pos < f->len) {
      *t = f->tok[f->pos++];
      return;
    }
    if (f->barrier) {
      *t = (struct token){.kind = TEOF};
      if (f->len)
        t->loc = f->tok[f->len - 1].loc;
      return;
    }
    pppop();
  }
  fromfile(t);
}

/* the rest of a directive line, as it stands */
void
ppline(struct array *a)
{
  struct token t;

  a->len = 0;
  for (;;) {
    scan(&t);
    if (t.kind == TNEWLINE || t.kind == TEOF)
      return;
    arrayaddbuf(a, &t, sizeof(t));
  }
}

static void
skipline(void)
{
  struct token t;

  do
    scan(&t);
  while (t.kind != TNEWLINE && t.kind != TEOF);
}

/* tokens of a string, for pasting and _Pragma */
size_t
pplex(const char *text, struct array *out)
{
  struct token t;
  size_t       n = 0;

  scanmem("<paste>", text, strlen(text));
  for (;;) {
    scan(&t);
    if (t.kind == TNEWLINE || t.kind == TEOF)
      break;
    arrayaddbuf(out, &t, sizeof(t));
    ++n;
  }
  scanpop();
  return n;
}

static struct token
mktoken(enum tokenkind kind, char *lit, const struct token *from)
{
  struct token t = *from;

  t.kind = kind;
  t.lit  = lit;
  return t;
}

static char *
copystr(const char *s)
{
  size_t n = strlen(s) + 1;

  return memcpy(xmalloc(n), s, n);
}

static void
addstr(struct array *a, const char *s)
{
  arrayaddbuf(a, s, strlen(s));
}

/* a string literal of s */
static char *
quote(const char *s)
{
  struct array a = {0};

  addstr(&a, "\"");
  for (; *s; ++s) {
    if (*s == '"' || *s == '\\')
      addstr(&a, "\\");
    arrayaddbuf(&a, s, 1);
  }
  arrayaddbuf(&a, "\"", 2);
  return a.val;
}

/* what # makes of the tokens of an argument */
static char *
stringize(const struct array *tokens)
{
  const struct token *t = tokens->val;
  struct array        a = {0};
  const char         *s;
  size_t              i, n = tokens->len / sizeof(*t);

  addstr(&a, "\"");
  for (i = 0; i < n; ++i, ++t) {
    if (t->kind == TPLACEMARK)
      continue;
    if (a.len > 1 && (t->space || t->bol))
      addstr(&a, " ");
    for (s = ppspell(t); *s; ++s) {
      if ((t->kind == TSTRINGLIT || t->kind == TCHARCONST) && (*s == '"' || *s == '\\'))
        addstr(&a, "\\");
      arrayaddbuf(&a, s, 1);
    }
  }
  arrayaddbuf(&a, "\"", 2);
  return a.val;
}

/* glue rhs onto the last token of out */
static void
paste(struct array *out, const struct token *rhs)
{
  struct array  lex = {0};
  struct token *lhs = arraylast(out, sizeof(*lhs)), t;
  const char   *a, *b;
  char         *s;

  if (!lhs) {
    arrayaddbuf(out, rhs, sizeof(*rhs));
    return;
  }
  if (rhs->kind == TPLACEMARK)
    return;
  if (lhs->kind == TPLACEMARK) {
    t       = *rhs;
    t.space = lhs->space;
    *lhs    = t;
    return;
  }
  a = ppspell(lhs);
  b = ppspell(rhs);
  s = xmalloc(strlen(a) + strlen(b) + 1);
  strcpy(s, a);
  strcat(s, b);
  if (pplex(s, &lex) == 1 && ((struct token *)lex.val)->kind != TOTHER) {
    t       = *(struct token *)lex.val;
    t.space = lhs->space;
    t.bol   = false;
    t.loc   = lhs->loc;
    t.hide  = hsinter(lhs->hide, rhs->hide);
    *lhs    = t;
  } else if (scanasm) {
    t       = *rhs;
    t.space = false;
    arrayaddbuf(out, &t, sizeof(t));
  } else {
    error(&lhs->loc, "pasting '%s' and '%s' does not give one token", a, b);
  }
  free(s);
  free(lex.val);
}

/* an argument with its macros expanded, done once and only when asked */
static struct array *
expanded(struct arg *a)
{
  if (!a->expanded) {
    ppexpandlist(a->raw.val, COUNT(a->raw, struct token), &a->exp);
    a->expanded = true;
  }
  return &a->exp;
}

/* n tokens onto out, the first spaced as told */
static void
append(struct array *out, const struct token *t, size_t n, bool space)
{
  size_t first = out->len;

  if (!n)
    return;
  arrayaddbuf(out, t, n * sizeof(*t));
  ((struct token *)((char *)out->val + first))->space = space;
}

static void
placemark(struct array *out, const struct token *from)
{
  struct token t = mktoken(TPLACEMARK, NULL, from);

  arrayaddbuf(out, &t, sizeof(t));
}

static size_t
closing(const struct macro *m, size_t i)
{
  int depth = 0;

  for (; i < m->nbody; ++i) {
    if (m->body[i].kind == TLPAREN)
      ++depth;
    else if (m->body[i].kind == TRPAREN && !--depth)
      break;
  }
  return i;
}

static void substitute(struct macro *, struct arg *, bool, size_t, size_t, struct array *);

/* what one operand of # or ## at body[*i] stands for, onto out. *i is left at
   its last token */
static void
operand_(struct macro *m, struct arg *args, bool omitted, size_t *i, struct array *out)
{
  struct token s;
  struct array sub = {0}, *a;
  size_t       close;

  if (m->body[*i].kind == THASH && m->kind == MFUNC && *i + 1 < m->nbody
      && m->ref[*i + 1] != REFNONE) {
    ++*i;
    if (m->ref[*i] == REFVAOPT) {
      operand_(m, args, omitted, i, &sub);
      s = mktoken(TSTRINGLIT, stringize(&sub), &m->body[*i]);
    } else {
      s = mktoken(TSTRINGLIT, stringize(&args[m->ref[*i]].raw), &m->body[*i]);
    }
    s.space = m->body[*i - 1].space;
    arrayaddbuf(out, &s, sizeof(s));
  } else if (m->ref[*i] == REFVAOPT) {
    close = closing(m, *i + 1);
    if (expanded(&args[m->nparam - 1])->len)
      substitute(m, args, omitted, *i + 2, close, out);
    *i = close;
  } else if (m->ref[*i] >= 0) {
    a = &args[m->ref[*i]].raw;
    append(out, a->val, a->len / sizeof(struct token), m->body[*i].space);
  } else {
    arrayaddbuf(out, &m->body[*i], sizeof(struct token));
  }
  free(sub.val);
}

/* the body from i to end, parameters replaced, onto out */
static void
substitute(struct macro *m, struct arg *args, bool omitted, size_t i, size_t end, struct array *out)
{
  struct token *t;
  struct array *a, sub;
  size_t        k;
  int           ref;
  bool          glued;

  for (; i < end; ++i) {
    t   = &m->body[i];
    ref = m->ref[i];
    if (t->kind == THASHHASH && i + 1 < end) {
      ++i;
      ref = m->ref[i];
      /* ", ## __VA_ARGS__" loses its comma when the arguments are left out */
      if (m->variadic && ref == m->nparam - 1 && i >= 2 && m->body[i - 2].kind == TCOMMA) {
        if (omitted) {
          if (out->len)
            out->len -= sizeof(struct token);
        } else {
          /* as beside any ##, the argument stays as written: it may be
           * an operand of ## in what it is passed on to */
          a = &args[ref].raw;
          append(out, a->val, a->len / sizeof(struct token), m->body[i].space);
        }
        continue;
      }
      sub = (struct array){0};
      operand_(m, args, omitted, &i, &sub);
      if (sub.len) {
        t = sub.val;
        paste(out, t);
        k = sub.len / sizeof(*t) - 1;
        append(out, t + 1, k, k && t[1].space);
      }
      free(sub.val);
      continue;
    }
    glued = i + 1 < end && m->body[i + 1].kind == THASHHASH;
    if (t->kind == THASH && m->kind == MFUNC && i + 1 < end && m->ref[i + 1] != REFNONE) {
      operand_(m, args, omitted, &i, out);
      continue;
    }
    if (ref >= 0) {
      /* beside ## an argument stays as written, and an empty one holds its place */
      a = glued ? &args[ref].raw : expanded(&args[ref]);
      if (a->len)
        append(out, a->val, a->len / sizeof(struct token), t->space);
      else if (glued)
        placemark(out, t);
      continue;
    }
    if (ref == REFVAOPT) {
      k = out->len;
      operand_(m, args, omitted, &i, out);
      if (out->len == k)
        placemark(out, t);
      else
        ((struct token *)((char *)out->val + k))->space = t->space;
      continue;
    }
    arrayaddbuf(out, t, sizeof(*t));
  }
}

/* put the replacement of the macro named by the invocation on the stream */
static void
replace(struct macro *m, struct arg *args, bool omitted, unsigned hide, const struct token *inv)
{
  struct array  out = {0};
  struct token *t;
  size_t        i, n, k;

  substitute(m, args, omitted, 0, m->nbody, &out);
  t = out.val;
  n = COUNT(out, struct token);
  for (i = 0, k = 0; i < n; ++i) {
    if (t[i].kind == TPLACEMARK)
      continue;
    t[k]      = t[i];
    t[k].hide = hsunion(t[k].hide, hide);
    t[k].loc  = inv->loc;
    t[k].bol  = false;
    if (!k) {
      t[k].space = inv->space;
      t[k].bol   = inv->bol;
    }
    ++k;
  }
  pppush(t, k, false);
}

/* true when the next token past newlines is a parenthesis, which is taken */
static bool
lparen(void)
{
  struct array seen = {0};
  struct token t;
  bool         found;

  for (;;) {
    ppraw(&t);
    if (t.kind != TNEWLINE)
      break;
    arrayaddbuf(&seen, &t, sizeof(t));
  }
  found = t.kind == TLPAREN;
  if (!found) {
    /* the end of a barrier or of the input is found again by itself */
    if (t.kind != TEOF)
      arrayaddbuf(&seen, &t, sizeof(t));
    unread(seen.val, COUNT(seen, struct token));
  }
  free(seen.val);
  return found;
}

/* the arguments of a call, its parenthesis already taken */
static struct arg *
collect(struct macro *m, const struct token *name, struct token *rparen, bool *omitted)
{
  struct arg  *args;
  struct token t;
  int          n = 0, depth = 0, slots = m->nparam ? m->nparam : 1;
  bool         newline = false;

  args = xreallocarray(NULL, slots, sizeof(*args));
  memset(args, 0, slots * sizeof(*args));
  for (;;) {
    ppraw(&t);
    if (t.kind == TEOF)
      error(&name->loc, "unterminated argument list of macro '%s'", tokenstr(name->kind));
    if (t.kind == TNEWLINE) {
      newline = true;
      continue;
    }
    if (newline)
      t.space = true, t.bol = false, newline = false;
    if (!depth) {
      if (t.kind == TRPAREN)
        break;
      if (t.kind == TCOMMA && !(m->variadic && n >= m->nparam - 1)) {
        if (++n >= m->nparam)
          error(&t.loc, "too many arguments for macro '%s'", tokenstr(name->kind));
        continue;
      }
    }
    if (t.kind == TLPAREN)
      ++depth;
    else if (t.kind == TRPAREN)
      --depth;
    if (!m->nparam)
      error(&t.loc, "too many arguments for macro '%s'", tokenstr(name->kind));
    arrayaddbuf(&args[n].raw, &t, sizeof(t));
  }
  *rparen  = t;
  *omitted = false;
  if (n + 1 < m->nparam) {
    if (!m->variadic || n + 1 != m->nparam - 1)
      error(&t.loc, "not enough arguments for macro '%s'", tokenstr(name->kind));
    *omitted = true;
  } else if (m->variadic && m->nparam == 1 && !args[0].raw.len) {
    *omitted = true;
  }
  return args;
}

static void
freeargs(struct arg *args, int n)
{
  int i;

  for (i = 0; i < n; ++i) {
    free(args[i].raw.val);
    free(args[i].exp.val);
  }
  free(args);
}

/* the tokens between the parentheses after a __has_ name */
static void
parentokens(const struct token *name, struct array *a)
{
  struct token t;
  int          depth = 1;

  if (!lparen())
    error(&name->loc, "expected '(' after '%s'", tokenstr(name->kind));
  for (;;) {
    ppraw(&t);
    if (t.kind == TEOF)
      error(&name->loc, "missing ')' after '%s'", tokenstr(name->kind));
    if (t.kind == TNEWLINE)
      continue;
    if (t.kind == TLPAREN)
      ++depth;
    else if (t.kind == TRPAREN && !--depth)
      break;
    arrayaddbuf(a, &t, sizeof(t));
  }
}

/* the parenthesised words after a __has_ name, as one text */
static char *
parenthesised(const struct token *name)
{
  struct array  tokens = {0}, a = {0};
  struct token *t;
  size_t        i;

  parentokens(name, &tokens);
  t = tokens.val;
  for (i = 0; i < COUNT(tokens, struct token); ++i) {
    if (t[i].space && a.len)
      addstr(&a, " ");
    addstr(&a, ppspell(&t[i]));
  }
  free(tokens.val);
  arrayaddbuf(&a, "", 1);
  return a.val;
}

/* whether __has_include(text) finds its header, the text maybe a macro */
static bool
hasinclude(const struct token *name, bool next)
{
  struct array  lex = {0}, exp = {0}, joined = {0};
  struct token *t;
  size_t        i, len;
  char         *s;
  bool          found;

  s = parenthesised(name);
  if (*s != '<' && *s != '"') {
    pplex(s, &lex);
    ppexpandlist(lex.val, COUNT(lex, struct token), &exp);
    t = exp.val;
    for (i = 0; i < COUNT(exp, struct token); ++i)
      addstr(&joined, ppspell(&t[i]));
    arrayaddbuf(&joined, "", 1);
    free(s);
    s = joined.val;
    free(lex.val);
    free(exp.val);
  }
  len = strlen(s);
  if (len < 2 || (*s != '<' && *s != '"'))
    error(&name->loc, "expected a header name in '%s'", tokenstr(name->kind));
  s[len - 1] = '\0';
  found      = ppfound(s + 1, *s == '<', next);
  free(s);
  return found;
}

static void pragma(const struct token *, size_t, const struct location *);

/* the next token past newlines, macros expanded */
static void
nextexpanded(struct token *t)
{
  do
    ppraw(t);
  while (t->kind == TNEWLINE || (t->kind >= TPPIDENT && ppexpand(t)));
}

/* _Pragma("...") is the line "#pragma ..." */
static void
pragmaop(const struct token *name)
{
  struct array a = {0};
  struct token t;
  char        *s = NULL, *d, *text;

  if (!lparen())
    error(&name->loc, "expected '(' after '_Pragma'");
  nextexpanded(&t);
  if (t.kind != TSTRINGLIT || !(s = strchr(t.lit, '"')))
    error(&name->loc, "_Pragma takes a string literal");
  text = copystr(s + 1);
  for (s = d = text; s[0] && s[1]; ++s) {
    if (*s == '\\' && (s[1] == '"' || s[1] == '\\'))
      ++s;
    *d++ = *s;
  }
  *d = '\0';
  nextexpanded(&t);
  if (t.kind != TRPAREN)
    error(&name->loc, "expected ')' after _Pragma");
  pplex(text, &a);
  pragma(a.val, COUNT(a, struct token), &name->loc);
  free(a.val);
  free(text);
}

static void
builtin(struct macro *m, const struct token *name)
{
  struct token *t;
  char          buf[32], *s = NULL, *p;
  const char   *file;
  long          v = 0;

  switch (m->kind) {
    case MPRAGMA:
      pragmaop(name);
      return;
    case MLINE:
      v = name->loc.line;
      break;
    case MCOUNTER:
      v = icounter++;
      break;
    case MLEVEL:
      v = ppincdepth;
      break;
    case MFILE:
      s = quote(ppmapped(name->loc.file));
      break;
    case MBASEFILE:
      s = quote(ppmapped(ppmainfile()));
      break;
    case MFILENAME:
      file = strrchr(name->loc.file, '/');
      s    = quote(file ? file + 1 : name->loc.file);
      break;
    case MHASINCLUDE:
    case MHASINCLUDENEXT:
      v = hasinclude(name, m->kind == MHASINCLUDENEXT);
      break;
    case MHASEMBED: {
      struct array tokens = {0};

      parentokens(name, &tokens);
      v = pphasembed(tokens.val, COUNT(tokens, struct token), &name->loc);
      free(tokens.val);
      break;
    }
    case MHASATTRIBUTE:
    case MHASCATTRIBUTE:
      p = parenthesised(name);
      v = attrknown(p);
      free(p);
      break;
    case MHASBUILTIN:
      p = parenthesised(name);
      v = builtinknown(p);
      free(p);
      break;
    default:
      break;
  }
  t = xmalloc(sizeof(*t));
  if (s) {
    *t = mktoken(TSTRINGLIT, s, name);
  } else {
    snprintf(buf, sizeof(buf), "%ld", v);
    *t = mktoken(TNUMBER, copystr(buf), name);
  }
  pppush(t, 1, false);
}

/* replaces the macro t names, when it names one that may expand here */
bool
ppexpand(const struct token *t)
{
  struct token  name = *t, rparen;
  struct macro *m;
  struct arg   *args;
  bool          omitted;

  m = lookup(name.kind);
  if (!m || hshas(name.hide, name.kind))
    return false;
  if (m->kind > MFUNC) {
    builtin(m, &name);
    return true;
  }
  if (m->kind == MOBJECT) {
    replace(m, NULL, false, hsadd(name.hide, name.kind), &name);
    return true;
  }
  if (!lparen())
    return false;
  args = collect(m, &name, &rparen, &omitted);
  replace(m, args, omitted, hsadd(hsinter(name.hide, rparen.hide), name.kind), &name);
  freeargs(args, m->nparam ? m->nparam : 1);
  return true;
}

/* the macros of a list of tokens expanded by itself. in a condition, "defined"
   keeps its operand from expanding, even when a macro made it */
static void
expandinto(const struct token *in, size_t n, struct array *out, bool condition)
{
  struct token *copy, t, u;
  bool          paren;

  copy = xreallocarray(NULL, n ? n : 1, sizeof(*copy));
  if (n)
    memcpy(copy, in, n * sizeof(*copy));
  pppush(copy, n, true);
  for (;;) {
    ppraw(&t);
    if (t.kind == TEOF)
      break;
    if (condition && t.kind == idefined) {
      ppraw(&u);
      paren = u.kind == TLPAREN;
      if (paren)
        ppraw(&u);
      if (u.kind < TPPIDENT)
        error(&t.loc, "'defined' takes a name");
      t = mktoken(TNUMBER, ppdefined(u.kind) ? "1" : "0", &t);
      if (paren) {
        ppraw(&u);
        if (u.kind != TRPAREN)
          error(&t.loc, "missing ')' after 'defined'");
      }
    } else if (t.kind >= TPPIDENT && ppexpand(&t)) {
      continue;
    }
    arrayaddbuf(out, &t, sizeof(t));
  }
  pppop();
}

void
ppexpandlist(const struct token *in, size_t n, struct array *out)
{
  expandinto(in, n, out, false);
}

static bool
samemacro(const struct macro *a, const struct macro *b)
{
  size_t i;

  if (a->kind != b->kind || a->variadic != b->variadic || a->nparam != b->nparam
      || a->nbody != b->nbody)
    return false;
  for (i = 0; i < a->nbody; ++i) {
    if (a->body[i].kind != b->body[i].kind || a->ref[i] != b->ref[i]
        || strcmp(ppspell(&a->body[i]), ppspell(&b->body[i])) != 0)
      return false;
  }
  return true;
}

static void
freemacro(struct macro *m)
{
  free(m->param);
  free(m->body);
  free(m->ref);
  free(m);
}

static void
undefine(int name)
{
  struct macro *m = lookup(name);

  if (!m)
    return;
  freemacro(m);
  ((void **)macros.val)[name - TPPIDENT] = NULL;
}

/* the tokens after "define" */
static void
define(struct token *t, size_t n, const struct location *loc)
{
  struct array   params = {0};
  struct macro  *m, *old;
  size_t         i = 1, k;
  enum tokenkind name, p;
  int            q;

  if (!n || t[0].kind < TPPIDENT)
    error(loc, "expected a name after #define");
  name = t[0].kind;
  if (name == idefined)
    error(loc, "'defined' cannot be a macro");
  m  = xmalloc(sizeof(*m));
  *m = (struct macro){.kind = MOBJECT};
  if (n > 1 && t[1].kind == TLPAREN && !t[1].space) {
    m->kind = MFUNC;
    for (i = 2;; ++i) {
      if (i >= n)
        error(loc, "missing ')' after macro parameters");
      if (t[i].kind == TRPAREN && !params.len)
        break;
      if (t[i].kind == TELLIPSIS) {
        p           = T__VA_ARGS__;
        m->variadic = true;
      } else if (t[i].kind >= TPPIDENT) {
        p = t[i].kind;
        /* "name..." names the variadic ones */
        if (i + 1 < n && t[i + 1].kind == TELLIPSIS)
          m->variadic = true, ++i;
      } else {
        error(loc, "expected a macro parameter name");
      }
      arrayaddbuf(&params, &p, sizeof(p));
      ++i;
      if (i < n && t[i].kind == TRPAREN)
        break;
      if (i >= n || t[i].kind != TCOMMA || m->variadic)
        error(loc, "expected ',' or ')' after macro parameter");
    }
    ++i;
  }
  m->param  = params.val;
  m->nparam = COUNT(params, enum tokenkind);
  m->nbody  = i < n ? n - i : 0;
  m->body   = xreallocarray(NULL, m->nbody ? m->nbody : 1, sizeof(*m->body));
  m->ref    = xreallocarray(NULL, m->nbody ? m->nbody : 1, sizeof(*m->ref));
  if (m->nbody)
    memcpy(m->body, t + i, m->nbody * sizeof(*m->body));
  for (k = 0; k < m->nbody; ++k) {
    m->body[k].bol   = false;
    m->body[k].touch = k && !m->body[k].space;
    m->ref[k]        = REFNONE;
    for (q = 0; q < m->nparam; ++q) {
      if (m->body[k].kind == m->param[q])
        m->ref[k] = q;
    }
    if (m->body[k].kind == ivaopt && m->variadic)
      m->ref[k] = REFVAOPT;
  }
  if (m->nbody) {
    m->body[0].space = false;
    if (m->body[0].kind == THASHHASH || m->body[m->nbody - 1].kind == THASHHASH)
      error(loc, "'##' cannot begin or end a replacement");
  }
  for (k = 0; m->kind == MFUNC && !scanasm && k < m->nbody; ++k) {
    if (m->body[k].kind == THASH && (k + 1 == m->nbody || m->ref[k + 1] == REFNONE))
      error(loc, "'#' is not followed by a macro parameter");
  }
  old = lookup(name);
  if (old && !samemacro(m, old) && !ppsystem()) {
    diagloc(loc);
    fprintf(stderr, "warning: macro '%s' redefined\n", tokenstr(name));
  }
  undefine(name);
  arraysetptr(&macros, name - TPPIDENT, m);
}

/* "#pragma pack" keeps a stack of limits on the alignment of members. the
 * parser is told of each change by a token */
static void
pragmapack(const struct token *t, size_t n, const struct location *loc)
{
  static struct array stack;
  static unsigned     now;
  struct token       *out, from = {.loc = *loc};
  unsigned long       v    = 0;
  bool                push = false, pop = false, set = false;
  char               *lit;

  if (!n || t->kind != TLPAREN || t[n - 1].kind != TRPAREN)
    error(loc, "'#pragma pack' takes its arguments in parentheses");
  for (++t, n -= 2; n; ++t, --n) {
    if (t->kind == TNUMBER) {
      v   = strtoul(t->lit, NULL, 0);
      set = true;
      if (v & (v - 1) || v > 16)
        error(loc, "'#pragma pack' takes 1, 2, 4, 8 or 16");
    } else if (t->kind >= TPPIDENT && strcmp(tokenstr(t->kind), "push") == 0) {
      push = true;
    } else if (t->kind >= TPPIDENT && strcmp(tokenstr(t->kind), "pop") == 0) {
      pop = true;
    } else if (t->kind != TCOMMA && t->kind < TPPIDENT) {
      error(loc, "'#pragma pack' cannot take this");
    }
  }
  if (push)
    arrayaddbuf(&stack, &now, sizeof(now));
  if (pop && stack.len) {
    stack.len -= sizeof(now);
    memcpy(&now, (char *)stack.val + stack.len, sizeof(now));
  }
  /* "pack()" goes back to the usual */
  if (set || (!push && !pop))
    now = v;
  lit = xmalloc(8);
  snprintf(lit, 8, "%u", now);
  out  = xmalloc(sizeof(*out));
  *out = mktoken(TPRAGMAPACK, lit, &from);
  pppush(out, 1, false);
}

static bool
says(const struct token *t, const char *word)
{
  return t->kind >= TPPIDENT && strcmp(tokenstr(t->kind), word) == 0;
}

/* "#pragma GCC visibility" keeps a stack too, and tells the parser the same
 * way whether what follows is hidden */
static void
pragmavisibility(const struct token *t, size_t n, const struct location *loc)
{
  static struct array stack;
  static bool         now;
  struct token       *out, from = {.loc = *loc};

  if (n == 4 && says(t, "push") && t[1].kind == TLPAREN && t[3].kind == TRPAREN) {
    arrayaddbuf(&stack, &now, sizeof(now));
    now = t[2].kind >= TPPIDENT && (says(t + 2, "hidden") || says(t + 2, "internal"));
  } else if (n == 1 && says(t, "pop") && stack.len) {
    stack.len -= sizeof(now);
    memcpy(&now, (char *)stack.val + stack.len, sizeof(now));
  } else {
    error(loc, "'#pragma GCC visibility' takes push(how) or pop");
  }
  out  = xmalloc(sizeof(*out));
  *out = mktoken(TPRAGMAVISIBILITY, now ? "1" : "", &from);
  pppush(out, 1, false);
}

static void
pragma(const struct token *t, size_t n, const struct location *loc)
{
  struct token *out, from = {.loc = *loc};
  size_t        i = 0;

  if (n == 1 && t->kind >= TPPIDENT && strcmp(tokenstr(t->kind), "once") == 0) {
    pponce();
    return;
  }
  /* -E writes it for the compiler that reads the output */
  if (!(ppflags & PPNEWLINE)) {
    if (n && says(t, "pack"))
      pragmapack(t + 1, n - 1, loc);
    else if (n > 1 && says(t, "GCC") && says(t + 1, "visibility"))
      pragmavisibility(t + 2, n - 2, loc);
    return;
  }
  out          = xreallocarray(NULL, n + 3, sizeof(*out));
  out[i]       = mktoken(THASH, NULL, &from);
  out[i++].bol = true;
  out[i++]     = mktoken(TPRAGMA, NULL, &from);
  for (; n; --n, ++t, ++i) {
    out[i]       = *t;
    out[i].loc   = *loc;
    out[i].space = t->space || i == 2;
    /* what it says is not expanded */
    if (t->kind >= TPPIDENT)
      out[i].hide = hsadd(0, t->kind);
  }
  out[i++] = mktoken(TNEWLINE, NULL, &from);
  pppush(out, i, false);
}

static void
diagnostic(const char *kind, const struct location *loc, const struct array *line)
{
  const struct token *t = line->val;
  size_t              i, n = line->len / sizeof(*t);

  diagloc(loc);
  fprintf(stderr, "%s", kind);
  for (i = 0; i < n; ++i)
    fprintf(stderr, "%s%s", t[i].space || !i ? " " : "", ppspell(&t[i]));
  fputc('\n', stderr);
}

/* "#line n "file"", the file optional */
static void
lineto(const struct token *t, size_t n, const struct location *loc)
{
  struct location to = *loc;
  char           *s, *e;

  if (!n || t[0].kind != TNUMBER)
    error(loc, "expected a line number");
  to.line = strtoull(t[0].lit, NULL, 10);
  to.col  = 1;
  if (n > 1 && t[1].kind == TSTRINGLIT && (s = strchr(t[1].lit, '"'))) {
    s = copystr(s + 1);
    if ((e = strrchr(s, '"')))
      *e = '\0';
    to.file = s;
  }
  scansetloc(to);
}

char *
ppheadername(const struct token *t, size_t n, bool *angled, size_t *used)
{
  struct array joined = {0};
  char        *name;
  size_t       i;

  if (n && t->kind == TSTRINGLIT && *t->lit == '"') {
    name                   = copystr(t->lit + 1);
    name[strlen(name) - 1] = '\0';
    *angled                = false;
    *used                  = 1;
    return name;
  }
  if (!n || t->kind != TLESS)
    return NULL;
  for (i = 1; i < n && t[i].kind != TGREATER; ++i) {
    if (t[i].space && joined.len)
      addstr(&joined, " ");
    addstr(&joined, ppspell(&t[i]));
  }
  if (i == n)
    return NULL;
  arrayaddbuf(&joined, "", 1);
  *angled = true;
  *used   = i + 1;
  return joined.val;
}

static void
include(const struct location *loc, bool next)
{
  struct array line = {0}, exp = {0};
  char        *name;
  size_t       used;
  bool         angled = false;

  name = scaninclude(&angled);
  if (name) {
    skipline();
  } else {
    /* the header is named by a macro */
    ppline(&line);
    ppexpandlist(line.val, COUNT(line, struct token), &exp);
    name = ppheadername(exp.val, COUNT(exp, struct token), &angled, &used);
    if (!name)
      error(loc, "expected a file name after #include");
    free(line.val);
    free(exp.val);
  }
  if (ppinclude(name, angled, next, loc))
    *ppconds() = COUNT(conds, struct cond);
  free(name);
}

static bool
evaluate(const struct array *line, const struct location *loc)
{
  struct array exp = {0};
  bool         r;

  expandinto(line->val, line->len / sizeof(struct token), &exp, true);
  r = ppcondition(exp.val, COUNT(exp, struct token), loc);
  free(exp.val);
  return r;
}

static void
conditional(const struct token *name)
{
  struct array  line = {0};
  struct cond  *top, *c;
  struct token *t;
  int           kind = name->kind;
  bool          v    = false;

  ppline(&line);
  t = line.val;
  if (kind == TIF || kind == TIFDEF || kind == TIFNDEF) {
    if (skipping()) {
      c  = arrayadd(&conds, sizeof(*c));
      *c = (struct cond){.done = true};
    } else {
      if (kind == TIF) {
        v = evaluate(&line, &name->loc);
      } else {
        if (!line.len)
          error(&name->loc, "expected a name after #%s", tokenstr(kind));
        v = ppdefined(t->kind) == (kind == TIFDEF);
      }
      c  = arrayadd(&conds, sizeof(*c));
      *c = (struct cond){.on = v, .done = v};
    }
    free(line.val);
    return;
  }
  if (COUNT(conds, struct cond) <= *ppconds())
    error(&name->loc, "#%s without #if", tokenstr(kind));
  top = arraylast(&conds, sizeof(*top));
  if (kind == TENDIF) {
    conds.len -= sizeof(*top);
  } else {
    if (top->seenelse)
      error(&name->loc, "#%s after #else", tokenstr(kind));
    top->on = false;
    if (kind == TELSE) {
      top->seenelse = true;
      top->on       = !top->done;
      top->done     = true;
    } else if (!top->done) {
      if (kind == TELIF)
        v = evaluate(&line, &name->loc);
      else if (!line.len)
        error(&name->loc, "expected a name after #%s", tokenstr(kind));
      else
        v = ppdefined(t->kind) == (kind == TELIFDEF);
      /* evaluating may have moved the stack */
      top       = arraylast(&conds, sizeof(*top));
      top->on   = v;
      top->done = v;
    }
  }
  free(line.val);
}

/* the line that began with #, its first word already read */
static void
directive(const struct token *name)
{
  struct array line = {0}, exp = {0};
  int          kind = name->kind;

  switch (kind) {
    case TNEWLINE:
      return;
    case TIF:
    case TIFDEF:
    case TIFNDEF:
    case TELIF:
    case TELIFDEF:
    case TELIFNDEF:
    case TELSE:
    case TENDIF:
      conditional(name);
      return;
    default:
      break;
  }
  if (skipping()) {
    skipline();
    return;
  }
  switch (kind) {
    case TINCLUDE:
    case TINCLUDE_NEXT:
      include(&name->loc, kind == TINCLUDE_NEXT);
      return;
    case TEMBED:
      ppembed(name);
      return;
    case TNUMBER:
      /* a line marker, "# 12 "file" flags" */
      ppline(&line);
      arrayaddbuf(&exp, name, sizeof(*name));
      if (line.len)
        arrayaddbuf(&exp, line.val, line.len);
      lineto(exp.val, COUNT(exp, struct token), &name->loc);
      break;
    case TLINE:
      ppline(&line);
      ppexpandlist(line.val, COUNT(line, struct token), &exp);
      lineto(exp.val, COUNT(exp, struct token), &name->loc);
      break;
    case TDEFINE:
      ppline(&line);
      define(line.val, COUNT(line, struct token), &name->loc);
      break;
    case TUNDEF:
      ppline(&line);
      if (!line.len)
        error(&name->loc, "expected a name after #undef");
      if (((struct token *)line.val)->kind >= TPPIDENT)
        undefine(((struct token *)line.val)->kind);
      break;
    case TPRAGMA:
      ppline(&line);
      pragma(line.val, COUNT(line, struct token), &name->loc);
      break;
    case TERROR:
    case TWARNING:
      ppline(&line);
      diagnostic(kind == TERROR ? "error: #error" : "warning: #warning", &name->loc, &line);
      if (kind == TERROR)
        exit(1);
      break;
    default:
      if (kind >= TPPIDENT && strcmp(tokenstr(kind), "ident") == 0) {
        skipline();
        break;
      }
      error(&name->loc, "invalid preprocessing directive #%s", ppspell(name));
  }
  free(line.val);
  free(exp.val);
}

/* the macros that stand, as -dM writes them */
void
ppdumpmacros(FILE *f)
{
  struct macro *m;
  size_t        i, k;
  int           p;

  for (i = 0; i < macros.len / sizeof(m); ++i) {
    m = arraygetptr(&macros, i);
    if (!m || m->kind > MFUNC)
      continue;
    fprintf(f, "#define %s", tokenstr(TPPIDENT + (int)i));
    if (m->kind == MFUNC) {
      fputc('(', f);
      for (p = 0; p < m->nparam; ++p) {
        if (p)
          fputc(',', f);
        if (m->param[p] != T__VA_ARGS__)
          fputs(tokenstr(m->param[p]), f);
        if (m->variadic && p == m->nparam - 1)
          fputs("...", f);
      }
      fputc(')', f);
    }
    fputc(' ', f);
    for (k = 0; k < m->nbody; ++k) {
      if (m->body[k].space)
        fputc(' ', f);
      fputs(ppspell(&m->body[k]), f);
    }
    fputc('\n', f);
  }
}

static void
addbuiltin(const char *name, enum macrokind kind)
{
  struct macro *m = xmalloc(sizeof(*m));

  *m = (struct macro){.kind = kind};
  arraysetptr(&macros, tokenget(name, strlen(name)) - TPPIDENT, m);
}

void
ppinit(void)
{
  static const struct {
    const char    *name;
    enum macrokind kind;
  } builtins[] = {
      {"__LINE__", MLINE},
      {"__FILE__", MFILE},
      {"__BASE_FILE__", MBASEFILE},
      {"__FILE_NAME__", MFILENAME},
      {"__INCLUDE_LEVEL__", MLEVEL},
      {"__COUNTER__", MCOUNTER},
      {"_Pragma", MPRAGMA},
      {"__has_include", MHASINCLUDE},
      {"__has_include_next", MHASINCLUDENEXT},
      {"__has_embed", MHASEMBED},
      {"__has_attribute", MHASATTRIBUTE},
      {"__has_c_attribute", MHASCATTRIBUTE},
      {"__has_builtin", MHASBUILTIN},
  };
  size_t i;

  idefined = tokenget("defined", 7);
  ivaopt   = tokenget("__VA_OPT__", 10);
  for (i = 0; i < countof(builtins); ++i)
    addbuiltin(builtins[i].name, builtins[i].kind);
}

/* the keyword a word stands for, by the language asked for */
static int
keyword(int kind)
{
  static const struct {
    int word, kind;
    /* the first standard that reserves it, and whether the extensions do before */
    int  since;
    bool gnu;
  } words[] = {
      {WORD_ALIGNAS, TALIGNAS, 202311, false},
      {WORD_ALIGNOF, TALIGNOF, 202311, false},
      {WORD_BOOL, TBOOL, 202311, false},
      {WORD_CONSTEXPR, TCONSTEXPR, 202311, false},
      {WORD_FALSE, TFALSE, 202311, false},
      {WORD_NULLPTR, TNULLPTR, 202311, false},
      {WORD_STATIC_ASSERT, TSTATIC_ASSERT, 202311, false},
      {WORD_THREAD_LOCAL, TTHREAD_LOCAL, 202311, false},
      {WORD_TRUE, TTRUE, 202311, false},
      {WORD_TYPEOF_UNQUAL, TTYPEOF_UNQUAL, 202311, false},
      {WORD_TYPEOF, TTYPEOF, 202311, true},
      {WORD_ASM, T__ASM__, INT_MAX, true},
      {ALIAS__ALIGNOF, T__ALIGNOF__, 0, false},
      {ALIAS__ASM, T__ASM__, 0, false},
      {ALIAS__ATTRIBUTE, T__ATTRIBUTE__, 0, false},
      {ALIAS__COMPLEX__, T_COMPLEX, 0, false},
      {ALIAS__CONST, TCONST, 0, false},
      {ALIAS__CONST__, TCONST, 0, false},
      {ALIAS__IMAG, T__IMAG__, 0, false},
      {ALIAS__INLINE, TINLINE, 0, false},
      {ALIAS__INLINE__, TINLINE, 0, false},
      {ALIAS__REAL, T__REAL__, 0, false},
      {ALIAS__RESTRICT, TRESTRICT, 0, false},
      {ALIAS__RESTRICT__, TRESTRICT, 0, false},
      {ALIAS__SIGNED, TSIGNED, 0, false},
      {ALIAS__SIGNED__, TSIGNED, 0, false},
      {ALIAS__THREAD, TTHREAD_LOCAL, 0, false},
      {ALIAS__TYPEOF, TTYPEOF, 0, false},
      {ALIAS__VOLATILE, TVOLATILE, 0, false},
      {ALIAS__VOLATILE__, TVOLATILE, 0, false},
  };
  size_t i;

  for (i = 0; i < countof(words); ++i) {
    if (words[i].word == kind)
      return ppstd >= words[i].since || (words[i].gnu && ppgnu) ? words[i].kind : kind;
  }
  return kind;
}

unsigned packlimit;
bool     pragmahidden;
bool     defaulthidden;

void
next(void)
{
  struct token t;

  for (;;) {
    ppraw(&t);
    if (t.kind >= TPPIDENT && ppexpand(&t))
      continue;
    if (ppflags & PPNEWLINE)
      break;
    if (t.kind == TPRAGMAPACK) {
      packlimit = strtoul(t.lit, NULL, 10);
      continue;
    }
    if (t.kind == TPRAGMAVISIBILITY) {
      pragmahidden = *t.lit;
      continue;
    }
    /* the grammar is told of no newlines and no extension marks */
    if (t.kind != TNEWLINE && t.kind != T__EXTENSION__)
      break;
  }
  tok = t;
  if (!(ppflags & PPNEWLINE) && tok.kind >= TIDENT)
    tok.kind = keyword(tok.kind);
}

bool
peek(enum tokenkind kind)
{
  struct token old = tok;

  next();
  if (tok.kind == kind) {
    next();
    return true;
  }
  unread(&tok, 1);
  tok = old;
  return false;
}

char *
expect(enum tokenkind kind, const char *msg)
{
  char *lit;

  lit = tokencheck(&tok, kind, msg);
  next();

  return lit;
}

bool
consume(enum tokenkind kind)
{
  if (tok.kind != kind)
    return false;
  next();
  return true;
}
