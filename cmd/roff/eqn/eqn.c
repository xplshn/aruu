/*
 * NEATEQN NEATROFF PREPROCESSOR
 *
 * Copyright (C) 2014-2024 Ali Gholami Rudi <ali at rudi dot ir> et al.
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
/* the language of equations */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "arg.h"
#include "eqn.h"

/* flags passed to eqn_box() */
#define EQN_TSMASK 0x00ffff /* style mask */
#define EQN_SUB    0x020000 /* this is a subscript */
#define EQN_FROM   0x040000 /* this is a from block */

static const char  *gfont  = "2";  // of letters
static const char  *grfont = "1";  // of everything else
static const char  *gbfont = "3";  // of bold
static char        *gsize;         /* the point size of an equation */
static struct dict *fonts;         // the font names, each kept once
static struct sbuf  eqn_lineup;    /* the lineup horizontal request */
static int          eqn_lineupreg; /* the number register holding lineup width */
static int          eqn_mk;        /* the value of MK */
static int          subreduce;     // points scripts are smaller by, 0: in proportion

static struct box *eqn_box(int flg, struct box *pre, int sz0, const char *fn0);
static struct box *eqn_left(int flg, struct box *pre, int sz0, const char *fn0);
static int         eqn_commands(void);

// why reading a run of boxes ended
enum stop { STOP_FOUND, STOP_BRACE, STOP_END };

static const char *
intern(const char *s)
{
  int i = *s ? dict_idx(fonts, (char *)s) : -1;
  if (!*s)
    return "";
  if (i < 0) {
    dict_put(fonts, (char *)s, 0);
    i = dict_idx(fonts, (char *)s);
  }
  return dict_key(fonts, i);
}

// the next word as a copy, without the quotes around it
static char *
word(int sep)
{
  const char *s = tok_poptext(sep);
  size_t      n;
  if (!s)
    return estrdup("");
  n = strlen(s);
  if (s[0] == '"')
    return estrndup(s + 1, n > 1 ? n - 2 : 0);
  return estrdup(s);
}

static int
number(void)
{
  char *s = word(1);
  int   n = atoi(s);
  free(s);
  return n;
}

static void
set_font(const char **font)
{
  char *s = word(1);
  *font   = intern(s);
  free(s);
}

static void
set_size(const char *val)
{
  struct sbuf sb;
  sbuf_init(&sb);
  if (!*val || val[0] == '-' || val[0] == '+') // from that of the text around
    sbuf_printf(&sb, "\\n%s", escarg(EQNSZ));
  sbuf_append(&sb, val);
  free(gsize);
  gsize = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
}

// stops the reading of a run: at the word given, or at the brace for stop K_NONE
static int
stops(enum kw stop)
{
  return stop == K_NONE ? tok_punct('}') : tok_word(stop);
}

// a word which only means something after another, met where an equation goes on
static int
stray(int nested)
{
  enum kw kw = tok_kw();
  switch (kw) {
    case K_RIGHT:
    case K_ABOVE:
    case K_COL:
    case K_CCOL:
    case K_LCOL:
    case K_RCOL:
      eqn_error("%s has nothing to belong to", tok_get());
      break;
    case K_MARK:
    case K_LINEUP:
      if (!nested)
        return 0;
      eqn_error("%s only works outside braces", tok_get());
      break;
    default:
      if (!tok_get() || strcmp(tok_get(), "}"))
        return 0;
      eqn_error("} has no { before it");
  }
  tok_pop();
  return 1;
}

/* read equations until stop is read */
static enum stop
eqn_boxuntil(struct box *box, int sz0, const char *fn0, enum kw stop)
{
  struct box *sub = NULL;
  for (;;) {
    while (eqn_commands())
      ;
    if (!tok_get())
      return STOP_END;
    if (stops(stop))
      return STOP_FOUND;
    if (!strcmp("}", tok_get()))
      return STOP_BRACE;
    if (stray(1))
      continue;
    sub = eqn_box(box->style, sub ? box : NULL, sz0, fn0);
    box_merge(box, sub, 0);
    box_free(sub);
  }
}

/* subscript size */
static void
sizesub(int dst, int src, int style, int src_style)
{
  if (TS_SZ(style) > TS_SZ(src_style)) {
    if (subreduce)
      printf(".nr %s %s-%d\n", nregname(dst), nreg(src), subreduce);
    else
      printf(".nr %s %s*7/10\n", nregname(dst), nreg(src));
    printf(".if %s<%d .nr %s %d\n", nreg(dst), e_minimumsize, nregname(dst), e_minimumsize);
  } else {
    printf(".nr %s %s\n", nregname(dst), nreg(src));
  }
}

#if FEATURE_EQN_ATOM_TYPE || FEATURE_EQN_BREAK_COST
// the atom type of a name, or -1
static int
typenum(const char *s)
{
  static const struct {
    const char *brief, *full;
    int         type;
  } types[] = {
      {"ord", "ordinary", T_ORD},
      {"op", "operator", T_BIGOP},
      {"bin", "binary", T_BINOP},
      {"rel", "relation", T_RELOP},
      {"open", "opening", T_LEFT},
      {"close", "closing", T_RIGHT},
      {"punct", "punctuation", T_PUNC},
      {"inner", "inner", T_INNER},
  };
  int i;
  for (i = 0; i < NELEM(types); i++)
    if (!strcmp(types[i].brief, s) || !strcmp(types[i].full, s))
      return types[i].type;
  eqn_error("%s is no type of atom", s);
  return -1;
}

// the type named next
static int
type_word(void)
{
  char *s    = word(1);
  int   type = typenum(s);
  free(s);
  return type;
}
#endif

#if FEATURE_EQN_ATOM_TYPE
/* read chartype command arguments and perform it */
static void
eqn_chartype(void)
{
  int   type = type_word();
  char *gl   = word(1);
  if (type >= 0 && *gl)
    def_typeput(gl, type);
  free(gl);
}
#endif

#if FEATURE_EQN_BREAK_COST
/* read breakcost command arguments and perform it */
static void
eqn_breakcost(void)
{
  char *name = word(1);
  int   type = strcmp("any", name) ? typenum(name) : 0;
  int   cost = number();
  if (type >= 0)
    def_brcostput(type, cost);
  free(name);
}
#endif

#if FEATURE_EQN_BRACKET_GLYPHS
static void
eqn_bracketsizes(void)
{
  char  *sign = word(1);
  int    n    = number();
  char **size = n > 0 ? ecalloc(n, sizeof(*size)) : NULL;
  int    i;
  for (i = 0; i < n; i++)
    size[i] = word(1);
  def_sizesput(sign, (const char *const *)size, MAX(n, 0));
  for (i = 0; i < n; i++)
    free(size[i]);
  free(size);
  free(sign);
}

static void
eqn_bracketpieces(void)
{
  char *sign = word(1);
  char *piece[4];
  int   i;
  for (i = 0; i < 4; i++)
    piece[i] = word(1);
  def_piecesput(sign, (const char *const *)piece);
  for (i = 0; i < 4; i++)
    free(piece[i]);
  free(sign);
}
#endif

/* read general eqn commands */
static int
eqn_commands(void)
{
  switch (tok_kw()) {
    case K_DELIM:
      tok_pop();
      tok_delim();
      break;
    case K_DEFINE:
      tok_pop();
      tok_macro(1);
      break;
    case K_TDEFINE:
      tok_pop();
      tok_macro(!dev_cell);
      break;
    case K_NDEFINE:
      tok_pop();
      tok_macro(dev_cell != 0);
      break;
#if FEATURE_EQN_INCLUDE
    case K_INCLUDE:
    case K_COPY:
      tok_pop();
      tok_include();
      tok_pop();
      break;
#endif
#if FEATURE_EQN_IFDEF
    case K_IFDEF:
      tok_pop();
      tok_ifdef();
      break;
#endif
    case K_GFONT:
      tok_pop();
      set_font(&gfont);
      break;
#if FEATURE_EQN_CLASS_FONTS
    case K_GRFONT:
      tok_pop();
      set_font(&grfont);
      break;
    case K_GBFONT:
      tok_pop();
      set_font(&gbfont);
      break;
#endif
    case K_GSIZE: {
      tok_pop();
      char *s = word(1);
      set_size(s);
      free(s);
      break;
    }
#if FEATURE_EQN_PARAMETERS
    case K_SET: {
      tok_pop();
      char *name = word(1);
      def_set(name, number());
      free(name);
      break;
    }
#endif
#if FEATURE_EQN_BRACKET_GLYPHS
    case K_BRACKETSIZES:
      tok_pop();
      eqn_bracketsizes();
      break;
    case K_BRACKETPIECES:
      tok_pop();
      eqn_bracketpieces();
      break;
#endif
#if FEATURE_EQN_ATOM_TYPE
    case K_CHARTYPE:
      tok_pop();
      eqn_chartype();
      break;
#endif
#if FEATURE_EQN_BREAK_COST
    case K_BREAKCOST:
      tok_pop();
      eqn_breakcost();
      break;
#endif
    default:
      return 0;
  }
  return 1;
}

// a space of wd hundredths of an em, which a terminal has as whole cells
static void
eqn_space(struct box *box, int szreg, int wd, int cells)
{
  if (dev_cell)
    box_puttext(box, T_GAP, "\\h'%du'", cells * dev_cell);
  else
    box_puttext(box, T_GAP, "\\h'%du*%sp/100u'", wd, nreg(szreg));
}

/* read user-specified spaces */
static int
eqn_gaps(struct box *box, int szreg)
{
  if (tok_punct('~'))
    eqn_space(box, szreg, S_S3, 1);
  else if (tok_punct('^'))
    eqn_space(box, szreg, S_S1, 0);
  else if (tok_punct('\t'))
    box_puttext(box, T_GAP, "\t");
  else
    return 0;
  return 1;
}

/* return the font of the given token type */
static const char *
tok_font(int type, const char *fn)
{
  if (fn && fn[0])
    return fn;
  if (type == T_LETTER || type == T_STRING)
    return gfont;
  return grfont;
}

// the brace which opens a pile or a column, and the spacing asked for before it
static int
eqn_open(void)
{
  int space = 0;
  if (tok_punct('{'))
    return 0;
#if FEATURE_EQN_ROW_SPACING
  space = number();
  if (tok_punct('{'))
    return space;
#endif
  eqn_error("a { is expected");
  return space;
}

// the entries between the braces of a pile or a column, which above separates
static void
eqn_entries(struct boxes *list, int sz0, const char *fn0, int style)
{
  enum stop stop;
  do {
    boxes_add(list, box_alloc(sz0, 0, style));
    stop = eqn_boxuntil(list->v[list->n - 1], sz0, fn0, K_ABOVE);
  } while (stop == STOP_FOUND);
  if (!tok_punct('}'))
    eqn_error("a pile or a column is not ended");
}

/* read pile command */
static void
eqn_pile(struct box *box, int sz0, const char *fn0, int adj)
{
  struct boxes pile     = {.adj = adj};
  int          rowspace = eqn_open();
  eqn_entries(&pile, sz0, fn0, box->style);
  box_pile(box, &pile, adj, rowspace);
  boxes_free(&pile);
}

// the alignment of the column which starts here, or 0
static int
eqn_col(void)
{
  if (tok_word(K_COL) || tok_word(K_CCOL))
    return 'c';
  if (tok_word(K_LCOL))
    return 'l';
  return tok_word(K_RCOL) ? 'r' : 0;
}

/* read matrix command */
static void
eqn_matrix(struct box *box, int sz0, const char *fn0)
{
  struct boxes *cols  = NULL;
  int           ncols = 0, rowspace = 0;
  int           colspace = eqn_open();
  int           adj, i;
  while ((adj = eqn_col())) {
    cols        = ereallocarray(cols, ncols + 1, sizeof(*cols));
    cols[ncols] = (struct boxes){.adj = adj};
    i           = eqn_open();
    rowspace    = MAX(rowspace, i);
    eqn_entries(&cols[ncols++], sz0, fn0, box->style);
  }
  if (!tok_punct('}'))
    eqn_error("a matrix is not ended");
  if (ncols)
    box_matrix(box, cols, ncols, colspace, rowspace);
  for (i = 0; i < ncols; i++)
    boxes_free(&cols[i]);
  free(cols);
}

/* return nonzero if fn is italic */
static int
italic(const char *fn)
{
  return (!strcmp("I", fn) || !strcmp("2", fn) || !strcmp(gfont, fn)) ? T_ITALIC : 0;
}

// a left bracket, what it opens, and the right one if there is one
static void
eqn_brackets(struct box *box, int sz, const char *fn, int style)
{
  struct box *inner = box_alloc(sz, 0, style);
  char       *left  = word(0);
  char       *right;
  right = eqn_boxuntil(inner, sz, fn, K_RIGHT) == STOP_FOUND ? word(0) : estrdup("");
  printf(".ft %s\n", grfont);
  box_wrap(box, inner, *left ? left : NULL, *right ? right : NULL);
  box_free(inner);
  free(left);
  free(right);
}

// the text up to what splits it, as one box
static void
eqn_run(struct box *box, int sz, const char *fn)
{
  int chops;
  box_putf(box, "\\s%s", escarg(nreg(sz)));
  do {
    const char *cfn = tok_font(tok_type(), fn);
    const char *s   = tok_get();
    int         len = strlen(s);
    if (!strcmp(s, "-")) {
      s = "\\(mi", len = 4;
    } else if (!strcmp(s, "+")) {
      s = "\\(pl", len = 4;
    } else if (!strcmp(s, "'")) {
      s = "\\(fm", len = 4;
    } else if (s[0] == '"' && len > 1) {
      s++, len -= 2;
    }
    box_puttext(box, tok_type() | italic(cfn), "\\f%s%.*s", escarg(cfn), len, s);
    chops = tok_chops(0);
    tok_pop();
    if (chops) /* what we read was a splitting */
      break;
  } while (!tok_chops(0)); /* the next token is splitting */
}

// the mark over a box which a word asks for, or NULL
static const char *
accent(enum kw kw)
{
  switch (kw) {
    case K_DYAD:
      return "\\(ab";
    case K_VEC:
      return "\\s[" ROFF_MARK "\\n(.s/2u]\\(->\\s0";
    case K_TILDE:
      return "\\s[" ROFF_MARK "\\n(.s*3u/4u]\\(ap\\s0";
    case K_HAT:
      return "ˆ";
    case K_DOT:
      return ".";
    case K_DOTDOT:
      return "..";
    default:
      return NULL;
  }
}

// bars and marks over and under what was read
static void
eqn_accents(struct box *box)
{
  for (;;) {
    enum kw     kw   = tok_kw();
    const char *mark = accent(kw);
    if (!mark && kw != K_BAR && kw != K_UNDER)
      return;
    tok_pop();
    printf(".ft %s\n", grfont);
    if (mark)
      box_accent(box, mark);
    else if (kw == K_BAR)
      box_bar(box);
    else
      box_under(box);
  }
}

// what an equation is made of, after the words which say how it is set
static void
eqn_primary(int flg, struct box *box, struct box *pre, int sz, const char *fn, int dy, int dx)
{
  struct box *inner;
  int         style = EQN_TSMASK & flg;
  switch (tok_kw()) {
    case K_SQRT:
      tok_pop();
      inner = eqn_left(TS_MK0(style), NULL, sz, fn);
      printf(".ft %s\n", grfont);
      box_sqrt(box, inner);
      box_free(inner);
      break;
#if FEATURE_EQN_ATOM_TYPE
    case K_TYPE: {
      tok_pop();
      int type = type_word();
      inner    = eqn_left(flg, pre, sz, fn);
      if (type >= 0)
        inner->tbeg = inner->tcur = type;
      box_merge(box, inner, 1);
      box->tcur = inner->tcur;
      box_free(inner);
      break;
    }
#endif
    case K_PILE:
    case K_CPILE:
      tok_pop();
      eqn_pile(box, sz, fn, 'c');
      break;
    case K_LPILE:
      tok_pop();
      eqn_pile(box, sz, fn, 'l');
      break;
    case K_RPILE:
      tok_pop();
      eqn_pile(box, sz, fn, 'r');
      break;
    case K_MATRIX:
      tok_pop();
      eqn_matrix(box, sz, fn);
      break;
    case K_VCENTER:
      tok_pop();
      inner = eqn_left(flg, pre, sz, fn);
      box_vcenter(box, inner);
      box_free(inner);
      break;
    case K_LEFT:
      tok_pop();
      eqn_brackets(box, sz, fn, style);
      break;
    case K_NONE:
      if (tok_punct('{')) {
        if (eqn_boxuntil(box, sz, fn, K_NONE) == STOP_END)
          eqn_error("a { is not ended");
      } else if (tok_get()) {
        if (dx || dy)
          box_move(box, dy, dx);
        eqn_run(box, sz, fn);
        if (dx || dy)
          box_move(box, -dy, -dx);
      }
      break;
    default:
      // a word which applies to what is before it
      break;
  }
}

/* read a box without fractions */
static struct box *
eqn_left(int flg, struct box *pre, int sz0, const char *fn0)
{
  struct box *box     = NULL;
  struct box *sub_sub = NULL, *sub_sup = NULL;
  struct box *sub_from = NULL, *sub_to = NULL;
  struct box *inner;
  const char *fn = fn0 ? fn0 : "";
  int         sz = sz0;
  int         subsz;
  int         dx = 0, dy = 0;
  int         fat   = 0;
  int         style = EQN_TSMASK & flg;
  while (eqn_commands())
    ;
  box = box_alloc(sz, pre ? pre->tcur : 0, style);
  if (eqn_gaps(box, sz)) {
    while (eqn_gaps(box, sz))
      ;
    return box;
  }
  if (!tok_get())
    eqn_error("the equation ends where more of it is expected");
  for (;;) {
    enum kw kw = tok_kw();
    if (kw == K_FAT) {
      tok_pop();
      fat = 1;
    } else if (kw == K_ROMAN || kw == K_ITALIC || kw == K_BOLD) {
      tok_pop();
      fn = kw == K_ROMAN ? grfont : kw == K_ITALIC ? gfont : gbfont;
    } else if (kw == K_FONT) {
      tok_pop();
      set_font(&fn);
    } else if (kw == K_SIZE) {
      tok_pop();
      char *s = word(1);
      sz      = box_size(box, s);
      free(s);
    } else if (kw == K_FWD || kw == K_BACK) {
      tok_pop();
      dx += (kw == K_FWD ? 1 : -1) * number();
    } else if (kw == K_DOWN || kw == K_UP) {
      tok_pop();
      dy += (kw == K_DOWN ? 1 : -1) * number();
    } else {
      break;
    }
  }
  if (fat && dev_cell) // a terminal has bold to be fat with
    fn = gbfont;
  eqn_primary(flg, box, pre, sz, fn, dy, dx);
  if (fat && !dev_cell && !box_empty(box))
    box_fat(box);
  eqn_accents(box);
  subsz = nregmk();
  if (tok_word(K_SUB)) {
    sizesub(subsz, sz0, ts_sup(style), style);
    sub_sub = eqn_left(ts_sup(style) | EQN_SUB, NULL, subsz, fn0);
  }
  if ((sub_sub || !(flg & EQN_SUB)) && tok_word(K_SUP)) {
    sizesub(subsz, sz0, ts_sub(style), style);
    sub_sup = eqn_left(ts_sub(style), NULL, subsz, fn0);
  }
  if (sub_sub || sub_sup)
    box_sub(box, sub_sub, sub_sup);
  if (tok_word(K_FROM)) {
    sizesub(subsz, sz0, ts_sub(style), style);
    sub_from = eqn_left(ts_sub(style) | EQN_FROM, NULL, subsz, fn0);
  }
  if ((sub_from || !(flg & EQN_FROM)) && tok_word(K_TO)) {
    sizesub(subsz, sz0, ts_sup(style), style);
    sub_to = eqn_left(ts_sup(style), NULL, subsz, fn0);
  }
  if (sub_from || sub_to) {
    inner = box_alloc(sz0, 0, style);
    box_from(inner, box, sub_from, sub_to);
    box_free(box);
    box = inner;
  }
  nregrm(subsz);
  if (sub_sub)
    box_free(sub_sub);
  if (sub_sup)
    box_free(sub_sup);
  if (sub_from)
    box_free(sub_from);
  if (sub_to)
    box_free(sub_to);
  return box;
}

/* read a box */
static struct box *
eqn_box(int flg, struct box *pre, int sz0, const char *fn0)
{
  struct box *box;
  struct box *sub_num = NULL, *sub_den = NULL;
  int         style = flg & EQN_TSMASK;
  box               = eqn_left(flg, pre, sz0, fn0);
  while (tok_word(K_OVER)) {
    sub_num = box;
    sub_den = eqn_left(TS_MK0(style), NULL, sz0, fn0);
    box     = box_alloc(sz0, pre ? pre->tcur : 0, style);
    printf(".ft %s\n", grfont);
    box_over(box, sub_num, sub_den);
    box_free(sub_num);
    box_free(sub_den);
  }
  return box;
}

/* read an equation, either inline or block */
static struct box *
eqn_read(int style)
{
  struct box *box, *sub;
  int         szreg = nregmk();
  printf(".nr %s %s\n", nregname(szreg), gsize);
  box = box_alloc(szreg, 0, style);
  for (;;) {
    while (eqn_commands())
      ;
    if (!tok_get())
      break;
    if (tok_word(K_MARK)) {
      eqn_mk = !eqn_mk ? 1 : eqn_mk;
      box_markpos(box, EQNMK);
      continue;
    }
    if (tok_word(K_LINEUP)) {
      eqn_mk = 2;
      box_markpos(box, nregname(eqn_lineupreg));
      sbuf_cut(&eqn_lineup, 0);
      sbuf_printf(&eqn_lineup, "\\h'\\n%su", escarg(EQNMK));
      sbuf_printf(&eqn_lineup, "-%su'", nreg(eqn_lineupreg));
      continue;
    }
    if (stray(0))
      continue;
    sub = eqn_box(style, box, szreg, NULL);
    box_merge(box, sub, 1);
    box_free(sub);
  }
  box_vertspace(box);
  nregrm(szreg);
  return box;
}

// sets the mathematics of the input, until its end
static void
eqn_run_input(void)
{
  struct box *box;
  struct sbuf line;
  while (!tok_eqn()) {
    reg_reset();
    eqn_mk = 0;
    tok_pop();
    printf(".nr %s \\n(.s\n", EQNSZ);
    printf(".nr %s \\n(.f\n", EQNFN);
    eqn_lineupreg = nregmk();
    box           = eqn_read(tok_inline() ? TS_T : TS_D);
    printf(".nr MK %d\n", eqn_mk);
    if (!box_empty(box)) {
      sbuf_init(&line);
      sbuf_append(&line, sbuf_buf(&eqn_lineup));
      sbuf_append(&line, box_toreg(box));
      tok_eqnout(sbuf_buf(&line));
      sbuf_done(&line);
      printf(".ps \\n%s\n", escarg(EQNSZ));
      printf(".ft \\n%s\n", escarg(EQNFN));
    }
    printf(".lf %d\n", src_lineget());
    sbuf_cut(&eqn_lineup, 0);
    nregrm(eqn_lineupreg);
    box_free(box);
  }
}

// ?man eqn: set mathematics for troff
// ?man Eqn copies its operands, or the standard input for none or for -, replacing the
// ?man equations between .EQ and .EN, or between the delimiters a document declares, with
// ?man the requests which make troff(1) set them.
// ?man
// ?man A terminal cannot move by less than a line, so there eqn gives every part of a
// ?man fraction, a script, a limit or a pile lines of its own, and builds brackets and
// ?man roots of characters.
// ?man
// ?man A document which defines the strings eb and ee has them set around every equation.
// ?man
// ?man Mistakes are reported with the file and line, what can be set is still set, and the
// ?man exit status is 1.
// ?man
#if FEATURE_EQN_WORD_CHARS
// ?man -c chars: Let these characters end a word of an equation, as punctuation does.
#endif
// ?man -d xy: Start equations within a line at x and end them at y, as delim does.
// ?man -f font: Set letters in this font, as gfont does.
// ?man -F fontdir: Find the devices here, as the ROFF_FONTS environment variable says
// ?man otherwise.
// ?man -p points: Make subscripts and superscripts this many points smaller, in place of
// ?man seven tenths of the size.
// ?man -s size: Set equations in this point size, as gsize does.
// ?man -T device: Set the mathematics for this device, which is the one troff is given.
// ?man Without it the ROFF_DEVICE environment variable names one.
// ?man ### Words and spacing
// ?man Spaces, tabs and newlines split words and are not set. Braces make one part of
// ?man several, and text between double quotes is set as written. A ~ is a space, a ^ half
// ?man of one, and a tab goes to the next tab stop.
// ?man ### Layout
// ?man `x sub a`, `x sup b`
// ?man : A subscript and a superscript.
// ?man `a over b`
// ?man : A fraction.
// ?man `sqrt a`
// ?man : A square root.
// ?man `x from a to b`
// ?man : Limits under and over x.
// ?man `left x a right y`
// ?man : Brackets as tall as what they hold. Each of x and y is one of ( ) [ ] { } | floor ceiling
// ?man < > or "" for none, and the right one may be left out.
// ?man `pile { a above b }`
// ?man : Parts one over the other. The words lpile, cpile and rpile say how they are aligned.
// ?man `matrix { col { a above b } col { c above d } }`
// ?man : Columns side by side. The words ccol, lcol and rcol say how one is aligned.
// ?man `x bar`, `under`, `dot`, `dotdot`, `hat`, `tilde`, `vec`, `dyad`
// ?man : A mark over or under x.
// ?man `mark`, `lineup`
// ?man : Mark a place in one equation and put a place of a later one under it. Both work
// ?man only outside braces.
// ?man ### Type
// ?man `roman a`, `italic a`, `bold a`, `font name a`
// ?man : The font of a part.
// ?man `fat a`
// ?man : A part printed twice, a little apart, and in bold on a terminal.
// ?man `size n a`, `size +n a`
// ?man : The point size of a part.
// ?man `fwd n`, `back n`, `up n`, `down n`
// ?man : A part moved by hundredths of an em.
// ?man `gfont name`, `gsize n`
// ?man : The font of letters and the size of equations from here on.
#if FEATURE_EQN_CLASS_FONTS
// ?man `grfont name`, `gbfont name`
// ?man : The fonts of roman and of bold from here on.
#endif
// ?man ### Definitions and input
// ?man `delim xy`, `delim off`
// ?man : The characters which start and end an equation within a line.
// ?man `define name %body%`
// ?man : Name stands for body from here on. Any character may stand for %.
// ?man `tdefine name %body%`, `ndefine name %body%`
// ?man : A definition for a typesetter only, or for a terminal only.
#if FEATURE_EQN_MACRO_ARGUMENTS
// ?man `name(a, b)`
// ?man : A call with arguments, which the definition reads as $1 to $9.
#endif
#if FEATURE_EQN_INCLUDE
// ?man `include file`, `copy file`
// ?man : Read a file here.
#endif
#if FEATURE_EQN_IFDEF
// ?man `ifdef name %body%`
// ?man : Read body if name is defined.
#endif
// ?man ### Further words
#if FEATURE_EQN_ROW_SPACING
// ?man A number before the brace of a pile, a column or a matrix sets its parts further
// ?man apart, in hundredths of an em.
#endif
#if FEATURE_EQN_VCENTER
// ?man `vcenter a`
// ?man : A part centred on the axis.
#endif
#if FEATURE_EQN_ATOM_TYPE
// ?man `type t a`, `chartype t glyph`
// ?man : How a part, or a glyph, is spaced: as ord, op, bin, rel, open, close, punct or inner.
#endif
#if FEATURE_EQN_PARAMETERS
// ?man `set name value`
// ?man : A distance of the layout, such as axis_height or num1.
#endif
#if FEATURE_EQN_BRACKET_GLYPHS
// ?man `bracketsizes sign n glyphs`, `bracketpieces sign top middle bottom centre`
// ?man : What a bracket is drawn with.
#endif
#if FEATURE_EQN_BREAK_COST
// ?man `breakcost t cost`
// ?man : How readily a line breaks before an atom of a type.
#endif
// ?man ### Names
// ?man The Greek letters are named in lower case, and in capitals those which differ from
// ?man Latin ones, as alpha and GAMMA. The signs are >= <= == != += -> <- +- inf partial
// ?man half prime approx nothing cdot times del grad ... and ,..., and the large ones sum
// ?man int prod union inter. Set in roman are sin cos tan sinh cosh tanh coth arc det exp
// ?man ln log lim max min Im Re and if for.
#if FEATURE_EQN_EXTRA_NAMES
// ?man
// ?man Every Greek capital has a name, and so have dollar and infinity.
#endif
// ?man ## ENVIRONMENT
// ?man `ROFF_DEVICE`
// ?man : The device, when no -T names one.
// ?man
// ?man `ROFF_FONTS`
// ?man : The directory of the devices, when no -F names one.
// ?man ## SEE ALSO
// ?man dpost(1), refer(1), troff(1)
// ?man ## HISTORY
// ?man Eqn was written by Brian W. Kernighan and Lorinda L. Cherry, who described it in
// ?man Typesetting Mathematics. This one descends from neateqn, by Ali Gholami Rudi.
static void
usage(void)
{
  eprintf(
      "usage: %s [-T device] [-F fontdir] [-d xy] [-f font] [-s size] [-p points]%s [file ...]\n",
      argv0,
      FEATURE_EQN_WORD_CHARS ? " [-c chars]" : ""
  );
}

int
main(int argc, char *argv[])
{
  char *fdir  = getenv(ROFF_FONTS_ENV);
  char *dev   = getenv(ROFF_DEVICE_ENV);
  char *delim = NULL;
  int   i;

  if (!dev)
    dev = ROFF_DEVICE;
  if (!fdir)
    fdir = ROFF_FONTS;
  fonts = dict_make(64, 1);
  set_size("");

  ARGBEGIN
  {
#if FEATURE_EQN_WORD_CHARS
    case 'c':
      def_choppedset(EARGF(usage()));
      break;
#endif
    case 'T':
      dev = EARGF(usage());
      break;
    case 'F':
      fdir = EARGF(usage());
      break;
    case 'd':
      delim = EARGF(usage());
      break;
    case 'f':
      gfont = EARGF(usage());
      break;
    case 's':
      set_size(EARGF(usage()));
      break;
    case 'p':
      subreduce = estrtonum(EARGF(usage()), 0, 100);
      break;
    default:
      usage();
  }
  ARGEND
  if (desc_read(fdir, dev, NULL, 0, NULL) < 0)
    eprintf("cannot open the device %s of %s\n", dev, fdir);
  def_init();
  src_init(argv);
  tok_init();
  sbuf_init(&eqn_lineup);
  if (delim)
    tok_delimset(delim);
  for (i = 0; def_macros[i][0]; i++)
    src_define(def_macros[i][0], def_macros[i][1]);
  for (i = 0; dev_cell && def_termmacros[i][0]; i++)
    src_define(def_termmacros[i][0], def_termmacros[i][1]);
  eqn_run_input();
  src_done();
  tok_done();
  def_done();
  reg_done();
  sbuf_done(&eqn_lineup);
  dict_free(fonts);
  free(gsize);
  return fshut(stdout, "<stdout>") || eqn_errors;
}
