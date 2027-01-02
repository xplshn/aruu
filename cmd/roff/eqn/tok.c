/*
 * Copyright (C) 2012-2026 Ali Gholami Rudi <ali at rudi dot ir> et al.
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
/* the preprocessor and tokenizer */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "eqn.h"

#define T_BIN(c1, c2) (((c1) << 8) | (c2))
#define T_SOFTSEP     ("^~{}(),\"\n\t =:|.+-*/\\,()[]<>!")
// the font and size around an equation are saved and put back where its string lands
#define ESAVE                                                                                      \
  EQNE "*(" EQNBEG ROFF_OWN "R'" EQNFNIN " " EQNE "n(.f'" ROFF_OWN "R'" EQNSZIN " " EQNE "n(.s'"
#define ELOAD                                                                                      \
  "\\f[" ROFF_MARK EQNE "n(" EQNFNIN "]\\s[" ROFF_MARK EQNE "n(" EQNSZIN "]" EQNE "*(" EQNEND

// a word switched off has no name here and is set as any other
static const char *const kwds[NKWDS] = {
    [K_FWD]     = "fwd",
    [K_DOWN]    = "down",
    [K_BACK]    = "back",
    [K_UP]      = "up",
    [K_BOLD]    = "bold",
    [K_ITALIC]  = "italic",
    [K_ROMAN]   = "roman",
    [K_FONT]    = "font",
    [K_FAT]     = "fat",
    [K_SIZE]    = "size",
    [K_BAR]     = "bar",
    [K_DOT]     = "dot",
    [K_DOTDOT]  = "dotdot",
    [K_DYAD]    = "dyad",
    [K_HAT]     = "hat",
    [K_UNDER]   = "under",
    [K_VEC]     = "vec",
    [K_TILDE]   = "tilde",
    [K_SUB]     = "sub",
    [K_SUP]     = "sup",
    [K_FROM]    = "from",
    [K_TO]      = "to",
    [K_LEFT]    = "left",
    [K_RIGHT]   = "right",
    [K_OVER]    = "over",
    [K_SQRT]    = "sqrt",
    [K_PILE]    = "pile",
    [K_LPILE]   = "lpile",
    [K_CPILE]   = "cpile",
    [K_RPILE]   = "rpile",
    [K_ABOVE]   = "above",
    [K_MATRIX]  = "matrix",
    [K_COL]     = "col",
    [K_CCOL]    = "ccol",
    [K_LCOL]    = "lcol",
    [K_RCOL]    = "rcol",
    [K_DELIM]   = "delim",
    [K_DEFINE]  = "define",
    [K_TDEFINE] = "tdefine",
    [K_NDEFINE] = "ndefine",
    [K_GFONT]   = "gfont",
    [K_GSIZE]   = "gsize",
    [K_MARK]    = "mark",
    [K_LINEUP]  = "lineup",
#if FEATURE_EQN_INCLUDE
    [K_INCLUDE] = "include",
    [K_COPY]    = "copy",
#endif
#if FEATURE_EQN_IFDEF
    [K_IFDEF] = "ifdef",
#endif
#if FEATURE_EQN_VCENTER
    [K_VCENTER] = "vcenter",
#endif
#if FEATURE_EQN_ATOM_TYPE
    [K_TYPE]     = "type",
    [K_CHARTYPE] = "chartype",
#endif
#if FEATURE_EQN_CLASS_FONTS
    [K_GRFONT] = "grfont",
    [K_GBFONT] = "gbfont",
#endif
#if FEATURE_EQN_PARAMETERS
    [K_SET] = "set",
#endif
#if FEATURE_EQN_BRACKET_GLYPHS
    [K_BRACKETSIZES]  = "bracketsizes",
    [K_BRACKETPIECES] = "bracketpieces",
#endif
#if FEATURE_EQN_BREAK_COST
    [K_BREAKCOST] = "breakcost",
#endif
};

static struct dict *kwdict;
static int          tok_eqen;    /* non-zero if inside .EQ/.EN */
static int          tok_line;    /* inside inline eqn block */
static int          tok_part;    /* partial line with inline eqn blocks */
static struct sbuf  cur;         /* the token being looked at */
static struct sbuf  prev;        /* the one before it, or text collected */
static int          tok_curtype; /* type of current token */
static enum kw      tok_curkw;
static int          tok_cursep;       /* current character is a separator */
static int          tok_prevsep;      /* previous character was a separator */
static int          eqn_beg, eqn_end; /* inline eqn delimiters */

void
tok_init(void)
{
  int i;
  kwdict = dict_make(256, 0);
  for (i = 0; i < NKWDS; i++)
    if (kwds[i])
      dict_put(kwdict, (char *)kwds[i], i);
  dict_put(kwdict, VCENTER_OWN, K_VCENTER);
  sbuf_init(&cur);
  sbuf_init(&prev);
}

void
tok_done(void)
{
  dict_free(kwdict);
  sbuf_done(&cur);
  sbuf_done(&prev);
}

// reads a byte into line, to be pushed back with the rest of it
static int
peek(struct sbuf *line)
{
  int c = src_next();
  if (c > 0)
    sbuf_add(line, c);
  return c;
}

// whether the line being read is the request ab. nothing is consumed
static int
tok_req(int a, int b)
{
  struct sbuf line;
  const char *s;
  int         c, n, ret = 0;
  sbuf_init(&line);
  if (peek(&line) == '.') {
    do {
      c = peek(&line);
    } while (c == ' ');
    if (c == a)
      ret = peek(&line) == b;
  }
  s = sbuf_buf(&line);
  for (n = sbuf_len(&line); n > 0; n--)
    src_back((unsigned char)s[n - 1]);
  sbuf_done(&line);
  return ret;
}

/* read .EN */
static int
tok_en(void)
{
  return tok_req('E', 'N');
}

// what follows the request name on a line, or NULL when the line is another
static const char *
request(const char *s, const char *name)
{
  if (*s++ != '.')
    return NULL;
  while (isspace((unsigned char)*s))
    s++;
  if (s[0] != name[0] || s[1] != name[1])
    return NULL;
  return s + 2;
}

/* read an lf request */
static void
tok_lf(const char *s)
{
  if (!(s = request(s, "lf")))
    return;
  while (isspace((unsigned char)*s))
    s++;
  if (isdigit((unsigned char)*s))
    src_lineset(atoi(s));
}

/* read the next input character */
static int
tok_next(void)
{
  int c;
  if (!tok_eqen && !tok_line)
    return 0;
  c = src_next();
  if (tok_eqen && c == '\n' && tok_en())
    tok_eqen = 0;
  if (tok_line && (src_top() && c == eqn_end)) {
    tok_line = 0;
    return 0;
  }
  if (c < 0) {
    eqn_error("the equation is not ended");
    tok_eqen = tok_line = 0;
  }
  return c;
}

/* push back the last character read */
static void
tok_back(int c)
{
  if (tok_eqen || tok_line)
    src_back(c);
}

// one character or escape sequence
static void
readchar(struct sbuf *dst)
{
  int c = peek(dst);
  if (c != '\\')
    return;
  c = peek(dst);
  if (c == '(') {
    peek(dst);
    peek(dst);
  } else if (c == '[') {
    while (c > 0 && c != ']')
      c = peek(dst);
  }
}

/* read the next word; if opstop, stop at open parenthesis */
static void
tok_preview(struct sbuf *s, int opstop)
{
  int c = src_next();
  sbuf_cut(s, 0);
  if (c > 0 && def_chopped(c)) {
    src_back(c);
    readchar(s);
    return;
  }
  while (c > 0 && (!def_chopped(c) && (!opstop || c != '('))
         && (!tok_line || (!src_top() || c != eqn_end))) {
    src_back(c);
    readchar(s);
    c = src_next();
  }
  src_back(c);
}

/* push back the given word */
static void
tok_unpreview(struct sbuf *s)
{
  const char *text = sbuf_buf(s);
  int         n    = sbuf_len(s);
  while (n > 0)
    src_back((unsigned char)text[--n]);
  sbuf_cut(s, 0);
}

/* read a keyword; return zero if the next word is none */
static int
tok_keyword(void)
{
  int i;
  tok_preview(&cur, 0);
  i = sbuf_empty(&cur) ? -1 : dict_get(kwdict, sbuf_buf(&cur));
  if (i >= 0) {
    tok_curkw = i;
    return 1;
  }
  tok_unpreview(&cur);
  return 0;
}

#if FEATURE_EQN_MACRO_ARGUMENTS
/* read the next argument of a macro call; return zero if read a ',' */
static int
tok_readarg(struct sbuf *sbuf)
{
  int c      = src_next();
  int pdepth = 0; /* number of nested parenthesis */
  int quotes = 0; /* inside double quotes */
  while (c > 0 && (pdepth || quotes || (c != ',' && c != ')'))) {
    sbuf_add(sbuf, c);
    if (!quotes && c == ')')
      pdepth++;
    if (!quotes && c == '(')
      pdepth--;
    if (c == '"')
      quotes = 1 - quotes;
    if (c == '\\') {
      c = peek(sbuf);
      if (c == '*' || c == 'n')
        c = peek(sbuf);
      if (c == '(') {
        peek(sbuf);
        peek(sbuf);
      } else if (c == '[') {
        while (c > 0 && c != ']')
          c = peek(sbuf);
      }
    }
    c = src_next();
  }
  if (c <= 0)
    eqn_error("the arguments of a macro are not ended");
  return c == ',' ? 0 : 1;
}
#endif

// expands the macro call which is next, if one is
static int
tok_expand(void)
{
  enum { NARGS = 9 }; // $1 to $9
  char       *args[NARGS];
  struct sbuf sbufs[NARGS];
  int         i, n = 0;
  tok_preview(&cur, 1);
  if (!src_defined(sbuf_buf(&cur))) {
    tok_unpreview(&cur);
    return 0;
  }
#if FEATURE_EQN_MACRO_ARGUMENTS
  int c = src_next();
  src_back(c);
  if (c == '(') { /* macro arguments follow */
    src_next();
    while (n < NARGS) {
      sbuf_init(&sbufs[n]);
      if (tok_readarg(&sbufs[n++]))
        break;
    }
  }
#endif
  for (i = 0; i < n; i++)
    args[i] = sbuf_buf(&sbufs[i]);
  src_expand(sbuf_buf(&cur), args, n);
  for (i = 0; i < n; i++)
    sbuf_done(&sbufs[i]);
  return 1;
}

/* read until .EQ or eqn_beg */
int
tok_eqn(void)
{
  struct sbuf ln;
  const char *name;
  int         c;
  tok_cursep = 1;
  sbuf_init(&ln);
  while ((c = src_next()) > 0) {
    if ((name = src_newfile()))
      printf(".lf 1 %s\n", name);
    if (c == eqn_beg) {
      printf(".eo\n");
      printf(".%s %s \"%s\n", tok_part ? "as" : "ds", EQNS, sbuf_buf(&ln));
      sbuf_done(&ln);
      printf(".ec\n");
      tok_part = 1;
      tok_line = 1;
      return 0;
    }
    sbuf_add(&ln, c);
    if (c == '\n' && !tok_part) {
      fputs(sbuf_buf(&ln), stdout);
      tok_lf(sbuf_buf(&ln));
      if (request(sbuf_buf(&ln), "EQ") && !tok_en()) {
        tok_eqen = 1;
        sbuf_done(&ln);
        return 0;
      }
    }
    if (c == '\n' && tok_part) {
      printf(".lf %d\n", src_lineget());
      printf("\\*%s%s", escarg(EQNS), sbuf_buf(&ln));
      tok_part = 0;
    }
    if (c == '\n')
      sbuf_cut(&ln, 0);
  }
  // a last line which no newline ends
  if (!tok_part)
    fputs(sbuf_buf(&ln), stdout);
  else
    printf("\\*%s%s", escarg(EQNS), sbuf_buf(&ln));
  tok_part = 0;
  sbuf_done(&ln);
  return 1;
}

/* collect the output of this eqn block */
void
tok_eqnout(const char *s)
{
  if (!tok_part) {
    printf(".ds %s \"%s%s%s\n", EQNS, ESAVE, s, ELOAD);
    printf(".lf %d\n", src_lineget() - 1);
    printf("\\&\\*%s\n", escarg(EQNS));
  } else {
    printf(".as %s \"%s%s%s\n", EQNS, ESAVE, s, ELOAD);
  }
}

/* return the type of a token */
static int
char_type(const char *s)
{
  int c = (unsigned char)s[0];
  int t;
  if (isdigit(c))
    return T_NUMBER;
  if (c == '"')
    return T_STRING;
  if (c && (t = def_type(s)) >= 0)
    return t;
  if (c == '~' || c == '^')
    return T_GAP;
  if (ispunct(c) && (c != '\\' || !s[1]))
    return T_ORD;
  return T_LETTER;
}

// an escape, a quoted string or an operator, which end the word before them
static void
read_separator(int c)
{
  int c2;
  sbuf_add(&cur, c);
  if (c == '\\') {
    c = tok_next();
    if (c == '(') {
      sbuf_add(&cur, c);
      sbuf_add(&cur, tok_next());
      sbuf_add(&cur, tok_next());
    } else if (c == '[') {
      while (c > 0 && c != ']') {
        sbuf_add(&cur, c);
        c = tok_next();
      }
      sbuf_add(&cur, ']');
    }
  } else if (c == '"') {
    c = tok_next();
    while (c > 0 && c != '"') {
      if (c == '\\') {
        c2 = tok_next();
        if (c2 == '"')
          c = '"';
        else
          tok_back(c2);
      }
      sbuf_add(&cur, c);
      c = tok_next();
    }
    if (c != '"')
      eqn_error("a quoted string is not ended");
    sbuf_add(&cur, '"');
  } else {
    /* two-character operators */
    c2 = tok_next();
    switch (T_BIN(c, c2)) {
      case T_BIN('<', '='):
      case T_BIN('>', '='):
      case T_BIN('=', '='):
      case T_BIN('!', '='):
      case T_BIN('>', '>'):
      case T_BIN('<', '<'):
      case T_BIN(':', '='):
      case T_BIN('-', '>'):
      case T_BIN('<', '-'):
      case T_BIN('-', '+'):
        sbuf_add(&cur, c2);
        break;
      default:
        tok_back(c2);
    }
  }
}

int
tok_type(void)
{
  return sbuf_empty(&cur) ? 0 : tok_curtype;
}

/* read the next token */
static void
tok_read(void)
{
  int  c, i, n;
  char rune[UTFmax + 1];
  for (;;) {
    sbuf_cut(&cur, 0);
    tok_curkw = K_NONE;
    c         = tok_next();
    if (c <= 0)
      return;
    tok_prevsep = tok_cursep;
    tok_cursep  = def_chopped(c);
    if (tok_cursep)
      tok_prevsep = 1;
    if (c == ' ' || c == '\n') {
      while (c > 0 && (c == ' ' || c == '\n'))
        c = tok_next();
      tok_back(c);
      sbuf_add(&cur, ' ');
      tok_curtype = T_SPACE;
      return;
    }
    if (c == '\t') {
      sbuf_add(&cur, '\t');
      tok_curtype = T_TAB;
      return;
    }
    if (!tok_prevsep)
      break;
#if FEATURE_EQN_MACRO_ARGUMENTS
    if (c == '$') {
      int c2 = tok_next();
      if (c2 >= '1' && c2 <= '9' && !src_arg(c2 - '0')) {
        tok_cursep = 1;
        continue;
      }
      tok_back(c2);
    }
#endif
    tok_back(c);
    if (tok_keyword()) {
      tok_curtype = T_KEYWORD;
      tok_cursep  = 1;
      return;
    }
    if (tok_expand()) {
      tok_cursep = 1;
      continue;
    }
    c = tok_next();
    break;
  }
  if (c && strchr(T_SOFTSEP, c)) {
    read_separator(c);
  } else {
    rune[0] = c;
    for (n = 1; !fullrune(rune, n) && n < UTFmax; n++)
      rune[n] = tok_next();
    for (i = 0; i < n; i++)
      sbuf_add(&cur, rune[i]);
  }
  tok_curtype = char_type(sbuf_buf(&cur));
}

const char *
tok_get(void)
{
  return sbuf_empty(&cur) ? NULL : sbuf_buf(&cur);
}

/* skip spaces */
static void
tok_blanks(void)
{
  while (tok_type() == T_SPACE)
    tok_read();
}

enum kw
tok_kw(void)
{
  tok_blanks();
  return tok_get() && tok_curtype == T_KEYWORD ? tok_curkw : K_NONE;
}

/* return nonzero if current token chops the equation */
int
tok_chops(int soft)
{
  int c;
  if (!tok_get() || tok_curtype == T_KEYWORD)
    return 1;
  c = (unsigned char)*tok_get();
  return soft ? strchr(T_SOFTSEP, c) != NULL : def_chopped(c);
}

/* read the next token, return the previous */
const char *
tok_pop(void)
{
  sbuf_cut(&prev, 0);
  sbuf_append(&prev, sbuf_buf(&cur));
  tok_read();
  return sbuf_empty(&prev) ? NULL : sbuf_buf(&prev);
}

/* like tok_pop() but ignore T_SPACE tokens; if sep, read until chopped */
const char *
tok_poptext(int sep)
{
  tok_blanks();
  sbuf_cut(&prev, 0);
  do {
    sbuf_append(&prev, sbuf_buf(&cur));
    tok_read();
  } while (tok_get() && !tok_chops(!sep));
  return sbuf_empty(&prev) ? NULL : sbuf_buf(&prev);
}

int
tok_word(enum kw kw)
{
  if (tok_kw() != kw)
    return 0;
  tok_pop();
  return 1;
}

int
tok_punct(char c)
{
  tok_blanks();
  if (!tok_get() || tok_get()[0] != c || tok_get()[1])
    return 0;
  tok_pop();
  return 1;
}

void
tok_delimset(const char *delim)
{
  if (!strcmp("off", delim)) {
    eqn_beg = 0;
    eqn_end = 0;
  } else if (delim[0] && delim[1]) {
    eqn_beg = (unsigned char)delim[0];
    eqn_end = (unsigned char)delim[1];
  } else {
    eqn_error("delim wants two characters, or off");
  }
}

/* read delim command */
void
tok_delim(void)
{
  struct sbuf delim;
  sbuf_init(&delim);
  tok_preview(&delim, 0);
  tok_delimset(sbuf_buf(&delim));
  sbuf_done(&delim);
}

// a name and the text between the next character and the one which matches it
static void
tok_definition(struct sbuf *name, struct sbuf *def)
{
  int c, delim;
  sbuf_init(name);
  sbuf_init(def);
  tok_preview(name, 0);
  do {
    c = src_next();
  } while (c > 0 && isspace(c));
  delim = c;
  while ((c = src_next()) > 0 && c != delim)
    sbuf_add(def, c);
  if (c != delim || delim <= 0)
    eqn_error("a definition is not ended");
}

// a definition, which is read and dropped unless keep
void
tok_macro(int keep)
{
  struct sbuf name, def;
  tok_definition(&name, &def);
  if (sbuf_empty(&name))
    eqn_error("a definition needs a name");
  else if (keep)
    src_define(sbuf_buf(&name), sbuf_buf(&def));
  sbuf_done(&name);
  sbuf_done(&def);
}

#if FEATURE_EQN_INCLUDE
// include "file", or copy: the file is read here
void
tok_include(void)
{
  struct sbuf path;
  int         c = tok_next();
  sbuf_init(&path);
  if (c == '"') {
    while ((c = tok_next()) > 0 && c != '"' && c != '\n')
      sbuf_add(&path, c);
  } else {
    for (; c > 0 && !isspace(c); c = tok_next())
      sbuf_add(&path, c);
    tok_back(c);
  }
  src_include(sbuf_buf(&path));
  sbuf_done(&path);
}
#endif

#if FEATURE_EQN_IFDEF
// ifdef name %body%: the body is read if name is defined
void
tok_ifdef(void)
{
  struct sbuf name, def;
  tok_definition(&name, &def);
  if (src_defined(sbuf_buf(&name)))
    src_string(sbuf_buf(&def));
  sbuf_done(&name);
  sbuf_done(&def);
}
#endif

/* return 1 if inside inline equations */
int
tok_inline(void)
{
  return tok_line;
}
