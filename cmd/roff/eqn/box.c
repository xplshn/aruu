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
/*
 * equation boxes: a box is a troff string and what is known of its ends. troff measures the
 * strings, and the rules by which parts are placed are those of appendix G of the TeXbook
 */
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "eqn.h"

// the current font, and the point size kept in a register, as arguments of \f and \s
#define CUR_FONT "\\f[" ROFF_MARK "\\n(.f]"
#define CUR_SIZE "\\s[" ROFF_MARK "\\n(.s]"

struct box *
box_alloc(int szreg, int pre, int style)
{
  struct box *box = ecalloc(1, sizeof(*box));
  sbuf_init(&box->raw);
  box->szreg = szreg;
  box->style = style;
  box->tcur  = pre;
  return box;
}

void
box_free(struct box *box)
{
  if (box->reg)
    sregrm(box->reg);
  if (box->szown)
    nregrm(box->szreg);
  sbuf_done(&box->raw);
  free(box);
}

void
boxes_add(struct boxes *list, struct box *box)
{
  if (list->n == list->cap) {
    list->cap = list->cap ? 2 * list->cap : 8;
    list->v   = ereallocarray(list->v, list->cap, sizeof(*list->v));
  }
  list->v[list->n++] = box;
}

void
boxes_free(struct boxes *list)
{
  int i;
  for (i = 0; i < list->n; i++)
    box_free(list->v[i]);
  free(list->v);
}

static void
box_put(struct box *box, const char *s)
{
  sbuf_append(&box->raw, s);
  if (box->reg)
    printf(".as %s \"%s\n", sregname(box->reg), s);
}

static void
box_vput(struct box *box, const char *fmt, va_list ap)
{
  struct sbuf sb;
  sbuf_init(&sb);
  sbuf_vprintf(&sb, fmt, ap);
  box_put(box, sbuf_buf(&sb));
  sbuf_done(&sb);
}

void
box_putf(struct box *box, const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  box_vput(box, fmt, ap);
  va_end(ap);
}

// s moved up by what the register rise reads, and down again after it
static void
raised(struct box *box, const char *rise, const char *s)
{
  box_putf(box, "\\v'-%su'%s\\v'%su'", rise, s, rise);
}

static void
lowered(struct box *box, const char *fall, const char *s)
{
  box_putf(box, "\\v'%su'%s\\v'-%su'", fall, s, fall);
}

// a horizontal move of em hundredths of the size of the box
static void
hspace(struct box *box, int em)
{
  box_putf(box, "\\h'%sp*%du/100u'", nreg(box->szreg), em);
}

// .nr reg, with the expression given
static void
nr(int reg, const char *fmt, ...)
{
  va_list ap;
  printf(".nr %s ", nregname(reg));
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  putchar('\n');
}

// reg is at least em hundredths of an em
static void
atleast(int reg, int em)
{
  printf(".if %s<(%dm/100u) ", nreg(reg), em);
  nr(reg, "(%dm/100u)", em);
}

// reg is at least what other reads
static void
largest(int reg, int other)
{
  printf(".if %s>%s ", nreg(other), nreg(reg));
  nr(reg, "0+%s", nreg(other));
}

const char *
box_toreg(struct box *box)
{
  if (!box->reg) {
    box->reg = sregmk();
    printf(".ds %s \"%s\n", sregname(box->reg), sbuf_buf(&box->raw));
  }
  return sreg(box->reg);
}

int
box_empty(struct box *box)
{
  return sbuf_empty(&box->raw);
}

/* change box's point size; return the number register storing it */
int
box_size(struct box *box, const char *val)
{
  int szreg = box->szreg;
  if (!val || !*val)
    return szreg;
  if (!box->szown) {
    box->szown = 1;
    box->szreg = nregmk();
  }
  nr(box->szreg, "%s%s", val[0] == '-' || val[0] == '+' ? nreg(szreg) : "", val);
  return box->szreg;
}

void
box_move(struct box *box, int dy, int dx)
{
  if (dev_cell) {
    term_move(box, dy, dx);
    return;
  }
  if (dy)
    box_putf(box, "\\v'%du*%sp/100u'", dy, nreg(box->szreg));
  if (dx)
    box_putf(box, "\\h'%du*%sp/100u'", dx, nreg(box->szreg));
}

/* T_ORD, T_BIGOP, T_BINOP, T_RELOP, T_LEFT, T_RIGHT, T_PUNC, T_INNER */
static const int spacing[][8] = {
    {0, 1, 2, 3, 0, 0, 0, 1},
    {1, 1, 0, 3, 0, 0, 0, 1},
    {2, 2, 0, 0, 2, 0, 0, 2},
    {3, 3, 0, 0, 3, 0, 0, 3},
    {0, 0, 0, 0, 0, 0, 0, 0},
    {0, 1, 2, 3, 0, 0, 0, 1},
    {1, 1, 0, 1, 1, 1, 1, 1},
    {1, 1, 2, 3, 1, 0, 1, 1},
};

/* return the amount of automatic spacing before adding the given token */
static int
eqn_gaps(struct box *box, int cur)
{
  int s  = 0;
  int a1 = T_ATOM(box->tcur); /* previous atom */
  int a2 = T_ATOM(cur);       /* current atom */
  if (!TS_SZ(box->style) && a1 && a2)
    s = spacing[T_ATOMIDX(a1)][T_ATOMIDX(a2)];
  if (s == 3)
    return S_S3;
  if (s == 2)
    return S_S2;
  return s ? S_S1 : 0;
}

/* call just before inserting a non-italic character */
static void
box_italiccorrection(struct box *box)
{
  if (box->atoms && (box->tcur & T_ITALIC))
    box_put(box, ROFF_OWN "/");
  box->tcur &= ~T_ITALIC;
}

static int
box_fixatom(int cur, int pre)
{
  if (cur == T_BINOP
      && (!pre || pre == T_RELOP || pre == T_BIGOP || pre == T_LEFT || pre == T_PUNC))
    return T_ORD;
  if (cur == T_RELOP && (!pre || pre == T_LEFT))
    return T_ORD;
  return cur;
}

/* call before inserting a token with box_put() and box_putf()  */
static void
box_beforeput(struct box *box, int type, int breakable)
{
  int autogaps; /* automatically inserted space before this token */
  if (box->atoms) {
    autogaps = eqn_gaps(box, T_ATOM(type));
    if (!(type & T_ITALIC))
      box_italiccorrection(box);
    if (autogaps && type != T_GAP && box->tcur != T_GAP) {
      box_italiccorrection(box);
      if (dev_cell) {
        term_gap(box, autogaps, T_ATOM(type), breakable);
      } else if (breakable) { /* enlarge a space to match autogaps */
        box_putf(
            box,
            "\\s[" ROFF_MARK EQNE "n(.s*%du*%sp/100u/\\w' 'u]" ROFF_OWN "j'%d' \\s0",
            autogaps,
            nreg(box->szreg),
            def_brcost(T_ATOM(box->tcur))
        );
      } else {
        box_putf(box, "\\h'%du*%sp/100u'", autogaps, nreg(box->szreg));
      }
    }
  }
  if (box->tomark) {
    printf(".nr %s 0\\w'%s'\n", box->tomark, box_toreg(box));
    box->tomark = NULL;
  }
}

/* call after inserting a token with box_put() and box_putf()  */
static void
box_afterput(struct box *box, int type)
{
  box->atoms++;
  box->tcur = T_FONT(type) | box_fixatom(T_TOK(type), T_TOK(box->tcur));
  if (!box->tbeg)
    box->tbeg = box->tcur;
}

/* insert s with the given type */
void
box_puttext(struct box *box, int type, const char *fmt, ...)
{
  struct sbuf sb;
  va_list     ap;
  sbuf_init(&sb);
  va_start(ap, fmt);
  sbuf_vprintf(&sb, fmt, ap);
  va_end(ap);
  box_beforeput(box, type, 0);
  if (!(box->tcur & T_ITALIC) && (type & T_ITALIC))
    box_put(box, ROFF_OWN ",");
  box_put(box, sbuf_buf(&sb));
  sbuf_done(&sb);
  box_afterput(box, type);
  if (dev_cell)
    term_text(box);
}

/* append sub to box */
void
box_merge(struct box *box, struct box *sub, int breakable)
{
  if (box_empty(sub))
    return;
  box_beforeput(box, sub->tbeg, breakable);
  box_toreg(box);
  box_put(box, box_toreg(sub));
  box->ht = MAX(box->ht, sub->ht);
  box->dp = MAX(box->dp, sub->dp);
  if (!box->tbeg)
    box->tbeg = sub->tbeg;
  /* fix atom type only if merging a single atom */
  if (sub->atoms == 1) {
    box_afterput(box, sub->tcur);
  } else {
    box->tcur = sub->tcur;
    box->atoms += sub->atoms;
  }
}

// the width of s, and the height and depth of its ink, where asked for
void
tok_dim(const char *s, int wd, int ht, int dp)
{
  nr(wd, "0\\w'%s'", s);
  if (ht)
    nr(ht, "0-\\n(" ROFF_URY);
  if (dp)
    nr(dp, "0\\n(" ROFF_LLY);
}

// the dimensions of a glyph or a string
struct len {
  int wd, len, ht, dp; /* width, height and depth, height, depth */
};

// those of a glyph, with the room left around one: registers not wanted are 0
static void
glyph_len(const char *s, struct len l)
{
  nr(l.wd, "0\\w'%s'", s);
  if (l.len)
    nr(l.len, "0\\n(" ROFF_LLY "-\\n(" ROFF_URY "-2");
  if (l.dp)
    nr(l.dp, "0\\n(" ROFF_LLY "-1");
  if (l.ht)
    nr(l.ht, "0-\\n(" ROFF_URY "-1");
}

// registers for a glyph: its width, and those of depth and height asked for, in that order
static struct len
len_regs(int dp, int ht)
{
  struct len l = {0};
  l.wd         = nregmk();
  if (dp)
    l.dp = nregmk();
  if (ht)
    l.ht = nregmk();
  return l;
}

static struct len
blen_mk(const char *s)
{
  struct len l;
  l.wd  = nregmk();
  l.len = nregmk();
  l.ht  = nregmk();
  l.dp  = nregmk();
  glyph_len(s, l);
  return l;
}

static int
sup_rise_min(struct box *box)
{
  if (TS_0(box->style))
    return e_sup3;
  return box->style == TS_D ? e_sup1 : e_sup2;
}

void
box_sub(struct box *box, struct box *sub, struct box *sup)
{
  int mark, box_wd, box_wdnoic, box_dp, box_ht, sub_wd, sup_wd, all_wd, sup_dp, sub_ht;
  int sup_rise, sub_fall, overlap, sub_cor;
  if (sub)
    box_italiccorrection(sub);
  if (sup)
    box_italiccorrection(sup);
  if (dev_cell) {
    box_italiccorrection(box);
    term_script(box, sub, sup);
    return;
  }
  mark       = nreg_mark();
  box_wd     = nregmk();
  box_wdnoic = nregmk();
  box_dp     = nregmk();
  box_ht     = nregmk();
  sub_wd     = nregmk();
  sup_wd     = nregmk();
  all_wd     = nregmk();
  sup_dp     = nregmk();
  sub_ht     = nregmk();
  sup_rise   = nregmk();
  sub_fall   = nregmk();
  overlap    = nregmk();
  sub_cor    = nregmk();
  if (sub)
    tok_dim(box_toreg(box), box_wdnoic, 0, 0);
  box_italiccorrection(box);
  printf(".ps %s\n", nreg(box->szreg));
  tok_dim(box_toreg(box), box_wd, box_ht, box_dp);
  box_putf(box, "\\h'5m/100u'");
  if (sup) {
    tok_dim(box_toreg(sup), sup_wd, 0, sup_dp);
    /* 18a */
    nr(sup_rise, "0%su-(%dm/100u)", nreg(box_ht), e_supdrop);
    /* 18c */
    atleast(sup_rise, sup_rise_min(box));
    printf(".if %s<(%s+(%dm/100u/4)) ", nreg(sup_rise), nreg(sup_dp), e_xheight);
    nr(sup_rise, "0%s+(%dm/100u/4)", nreg(sup_dp), e_xheight);
  }
  if (sub) {
    tok_dim(box_toreg(sub), sub_wd, sub_ht, 0);
    /* 18a */
    nr(sub_fall, "0%su+(%dm/100u)", nreg(box_dp), e_subdrop);
  }
  if (sub && !sup) {
    /* 18b */
    atleast(sub_fall, e_sub1);
    printf(".if %s<(%s-(%dm/100u*4/5)) ", nreg(sub_fall), nreg(sub_ht), e_xheight);
    nr(sub_fall, "0%s-(%dm/100u*4/5)", nreg(sub_ht), e_xheight);
  }
  if (sub && sup) {
    /* 18d */
    atleast(sub_fall, e_sub2);
    /* 18e */
    printf(
        ".if (%s-%s)-(%s-%s)<(%dm/100u*4) \\{\\\n",
        nreg(sup_rise),
        nreg(sup_dp),
        nreg(sub_ht),
        nreg(sub_fall),
        e_rulethickness
    );
    nr(sub_fall,
       "(%dm/100u*4)+%s-(%s-%s)",
       e_rulethickness,
       nreg(sub_ht),
       nreg(sup_rise),
       nreg(sup_dp));
    nr(overlap, "(%dm/100u*4/5)-(%s-%s)", e_xheight, nreg(sup_rise), nreg(sup_dp));
    printf(".if %s>0 ", nreg(overlap));
    nr(sup_rise, "+%s", nreg(overlap));
    printf(".if %s>0 ", nreg(overlap));
    nr(sub_fall, "-%s \\}", nreg(overlap));
  }
  /* writing the superscript */
  if (sup) {
    raised(box, nreg(sup_rise), box_toreg(sup));
    if (sub)
      box_putf(box, "\\h'-%su'", nreg(sup_wd));
  }
  /* writing the subscript */
  if (sub) {
    /* subscript correction */
    nr(sub_cor, "(%s-%s)", nreg(box_wd), nreg(box_wdnoic));
    printf(".if %s>0 ", nreg(box_ht));
    nr(sub_cor,
       "(%s+%s)*(%s-%s)/%s",
       nreg(box_ht),
       nreg(sub_fall),
       nreg(box_wd),
       nreg(box_wdnoic),
       nreg(box_ht));
    nr(sub_wd, "-%s", nreg(sub_cor));
    box_putf(box, "\\h'-%su'", nreg(sub_cor));
    lowered(box, nreg(sub_fall), box_toreg(sub));
    if (sup) {
      box_putf(box, "\\h'-%su'", nreg(sub_wd));
      nr(all_wd, "0+%s", nreg(sub_wd));
      largest(all_wd, sup_wd);
      box_putf(box, "\\h'+%su'", nreg(all_wd));
    }
  }
  box_putf(box, "\\h'%dm/100u'", e_scriptspace);
  nreg_release(mark);
}

void
box_from(struct box *box, struct box *lim, struct box *llim, struct box *ulim)
{
  int mark, lim_wd, lim_ht, lim_dp, llim_wd, ulim_wd, ulim_dp, llim_ht, ulim_rise, llim_fall;
  int all_wd;
  box_italiccorrection(lim);
  box_beforeput(box, T_BIGOP, 0);
  if (dev_cell) {
    term_limits(box, lim, llim, ulim);
    box_afterput(box, T_BIGOP);
    return;
  }
  mark      = nreg_mark();
  lim_wd    = nregmk(); /* box's width */
  lim_ht    = nregmk(); /* box's height */
  lim_dp    = nregmk(); /* box's depth */
  llim_wd   = nregmk(); /* llim's width */
  ulim_wd   = nregmk(); /* ulim's width */
  ulim_dp   = nregmk(); /* ulim's depth */
  llim_ht   = nregmk(); /* llim's height */
  ulim_rise = nregmk(); /* the position of ulim */
  llim_fall = nregmk(); /* the position of llim */
  all_wd    = nregmk(); /* the width of all */
  tok_dim(box_toreg(lim), lim_wd, lim_ht, lim_dp);
  printf(".ps %s\n", nreg(box->szreg));
  if (ulim)
    tok_dim(box_toreg(ulim), ulim_wd, 0, ulim_dp);
  if (llim)
    tok_dim(box_toreg(llim), llim_wd, llim_ht, 0);
  nr(all_wd, "0+%s", ulim ? nreg(ulim_wd) : nreg(llim_wd));
  if (ulim && llim)
    largest(all_wd, llim_wd);
  largest(all_wd, lim_wd);
  box_putf(box, "\\h'%su-%su/2u'", nreg(all_wd), nreg(lim_wd));
  box_merge(box, lim, 0);
  box_putf(box, "\\h'-%su/2u'", nreg(lim_wd));
  if (ulim) {
    /* 13a */
    nr(ulim_rise, "(%dm/100u)-%s", e_bigopspacing3, nreg(ulim_dp));
    atleast(ulim_rise, e_bigopspacing1);
    nr(ulim_rise, "+%s+%s", nreg(lim_ht), nreg(ulim_dp));
    box_putf(box, "\\h'-%su/2u'", nreg(ulim_wd));
    raised(box, nreg(ulim_rise), box_toreg(ulim));
    box_putf(box, "\\h'-%su/2u'", nreg(ulim_wd));
  }
  if (llim) {
    /* 13a */
    nr(llim_fall, "(%dm/100u)-%s", e_bigopspacing4, nreg(llim_ht));
    atleast(llim_fall, e_bigopspacing2);
    nr(llim_fall, "+%s+%s", nreg(lim_dp), nreg(llim_ht));
    box_putf(box, "\\h'-%su/2u'", nreg(llim_wd));
    lowered(box, nreg(llim_fall), box_toreg(llim));
    box_putf(box, "\\h'-%su/2u'", nreg(llim_wd));
  }
  box_putf(box, "\\h'%su/2u'", nreg(all_wd));
  box_afterput(box, T_BIGOP);
  nreg_release(mark);
}

/* build a fraction; the correct font should be set up beforehand */
void
box_over(struct box *box, struct box *num, struct box *den)
{
  int        mark, num_wd, num_dp, den_wd, den_ht, all_wd, num_rise, den_fall, bar_fall, gap;
  struct len bar;
  int        bargap = (TS_DX(box->style) ? 7 : 3) * e_rulethickness / 2;
  box_beforeput(box, T_INNER, 0);
  box_italiccorrection(num);
  box_italiccorrection(den);
  if (dev_cell) {
    term_over(box, num, den);
    box_afterput(box, T_INNER);
    return;
  }
  mark     = nreg_mark();
  num_wd   = nregmk();
  num_dp   = nregmk();
  den_wd   = nregmk();
  den_ht   = nregmk();
  all_wd   = nregmk();
  num_rise = nregmk();
  den_fall = nregmk();
  bar      = len_regs(1, 1);
  bar_fall = nregmk();
  gap      = nregmk();
  tok_dim(box_toreg(num), num_wd, 0, num_dp);
  tok_dim(box_toreg(den), den_wd, den_ht, 0);
  nr(all_wd, "0+%s", nreg(num_wd));
  largest(all_wd, den_wd);
  printf(".ps %s\n", nreg(box->szreg));
  glyph_len("\\(ru", bar);
  /* 15b */
  nr(num_rise, "0%dm/100u", TS_DX(box->style) ? e_num1 : e_num2);
  nr(den_fall, "0%dm/100u", TS_DX(box->style) ? e_denom1 : e_denom2);
  /* 15d */
  nr(gap,
     "(%s-%s)-((%dm/100u)+(%dm/100u/2))",
     nreg(num_rise),
     nreg(num_dp),
     e_axisheight,
     e_rulethickness);
  printf(".if %s<(%dm/100u) ", nreg(gap), bargap);
  nr(num_rise, "+(%dm/100u)-%s", bargap, nreg(gap));
  nr(gap,
     "((%dm/100u)-(%dm/100u/2))-(%s-%s)",
     e_axisheight,
     e_rulethickness,
     nreg(den_ht),
     nreg(den_fall));
  printf(".if %s<(%dm/100u) ", nreg(gap), bargap);
  nr(den_fall, "+(%dm/100u)-%s", bargap, nreg(gap));
  /* calculating the vertical position of the bar */
  nr(bar_fall, "0-%s+%s/2-(%dm/100u)", nreg(bar.dp), nreg(bar.ht), e_axisheight);
  /* making the bar longer */
  nr(all_wd, "+2*(%dm/100u)", e_overhang);
  /* null delimiter space */
  hspace(box, e_nulldelim);
  /* drawing the bar */
  box_putf(
      box,
      "\\v'%su'" CUR_FONT "\\s[" ROFF_MARK "%s]\\l'%su'\\v'-%su'\\h'-%su/2u'",
      nreg(bar_fall),
      nreg(box->szreg),
      nreg(all_wd),
      nreg(bar_fall),
      nreg(all_wd)
  );
  /* output the numerator */
  box_putf(box, "\\h'-%su/2u'", nreg(num_wd));
  raised(box, nreg(num_rise), box_toreg(num));
  box_putf(box, "\\h'-%su/2u'", nreg(num_wd));
  /* output the denominator */
  box_putf(box, "\\h'-%su/2u'", nreg(den_wd));
  lowered(box, nreg(den_fall), box_toreg(den));
  box_putf(box, "\\h'(-%su+%su)/2u'", nreg(den_wd), nreg(all_wd));
  hspace(box, e_nulldelim);
  box_afterput(box, T_INNER);
  box_toreg(box);
  nreg_release(mark);
}

/* choose the smallest bracket among br[], large enough for \n(ht+\n(dp */
static void
box_bracketsel(int dst, int ht, int dp, char **br, int any, int both)
{
  int i;
  for (i = 0; br[i]; i++) {
    printf(".if '%s'' ", sreg(dst));
    printf(".if \\w'%s' ", br[i]); /* is this bracket available? */
    if (both) {                    /* check both the height and the depth */
      printf(
          ".if (%s-(%dm/100)*2)<=(-\\n(" ROFF_URY "+\\n(" ROFF_LLY "+(%dm/100*2)) ",
          nreg(ht),
          e_rulethickness,
          e_axisheight
      );
      printf(
          ".if (%s*2)<=(-\\n(" ROFF_URY "+\\n(" ROFF_LLY "-(%dm/100*2)) ", nreg(dp), e_axisheight
      );
    } else {
      printf(".if (%s+%s)<=(-\\n(" ROFF_URY "+\\n(" ROFF_LLY ") ", nreg(ht), nreg(dp));
    }
    printf(".ds %s \"%s\n", sregname(dst), br[i]);
  }
  if (any) /* choose the largest bracket, if any is 1 */
    while (--i >= 0)
      printf(".if '%s'' .if \\w'%s' .ds %s \"%s\n", sreg(dst), br[i], sregname(dst), br[i]);
}

/* build a bracket using the provided pieces */
static void
box_bracketmk(int dst, int len, char *top, char *mid, char *bot, char *cen)
{
  int        mark       = nreg_mark();
  int        mid_cnt    = nregmk(); /* number of mid glyphs to insert */
  int        mid_cur    = nregmk(); /* the number of mid glyphs inserted */
  int        cen_pos    = nregmk();
  int        buildmacro = sregmk();
  struct len t, m, b, c = {0};
  t = blen_mk(top);
  m = blen_mk(mid);
  b = blen_mk(bot);
  if (cen)
    c = blen_mk(cen);
  /* the number of mid tokens necessary to cover sub */
  if (!cen) {
    nr(mid_cnt, "%s*2-%s-%s*11/10/%s", nreg(len), nreg(t.len), nreg(b.len), nreg(m.len));
    printf(".if %s<0 ", nreg(mid_cnt));
    nr(mid_cnt, "0");
  } else { /* for brackets with a center like { */
    nr(cen_pos,
       "%s-(%s+%s+%s/2)*11/10/%s",
       nreg(len),
       nreg(c.len),
       nreg(t.len),
       nreg(b.len),
       nreg(m.len));
    printf(".if %s<0 ", nreg(cen_pos));
    nr(cen_pos, "0");
    nr(mid_cnt, "0%s*2", nreg(cen_pos));
  }
  /* the macro to create the bracket; escaping backslashes */
  printf(".de %s\n", sregname(buildmacro));
  if (cen) /* inserting cen */
    printf(
        ".if \\%s=\\%s .as %s \"\\v'-\\%su'%s\\h'-\\%su'\\v'-\\%su'\n",
        nreg(mid_cur),
        nreg(cen_pos),
        sregname(dst),
        nreg(c.dp),
        cen,
        nreg(c.wd),
        nreg(c.ht)
    );
  printf(
      ".if \\%s<\\%s .as %s \"\\v'-\\%su'%s\\h'-\\%su'\\v'-\\%su'\n",
      nreg(mid_cur),
      nreg(mid_cnt),
      sregname(dst),
      nreg(m.dp),
      mid,
      nreg(m.wd),
      nreg(m.ht)
  );
  printf(".if \\\\n+%s<\\%s .%s\n", escarg(nregname(mid_cur)), nreg(mid_cnt), sregname(buildmacro));
  printf("..\n");
  /* constructing the bracket */
  printf(
      ".ds %s \"\\v'-%su'%s\\h'-%su'\\v'-%su'\n",
      sregname(dst),
      nreg(b.dp),
      bot,
      nreg(b.wd),
      nreg(b.ht)
  );
  nr(mid_cur, "0 1");
  printf(".%s\n", sregname(buildmacro));
  printf(
      ".as %s \"\\v'-%su'%s\\h'-%su'\\v'-%su'\n",
      sregname(dst),
      nreg(t.dp),
      top,
      nreg(t.wd),
      nreg(t.ht)
  );
  /* moving back vertically */
  printf(
      ".as %s \"\\v'%su*%su+%su+%su+%su'\n",
      sregname(dst),
      nreg(mid_cnt),
      nreg(m.len),
      nreg(b.len),
      nreg(t.len),
      cen ? nreg(c.len) : "0"
  );
  /* moving right */
  printf(".as %s \"\\h'%su'\n", sregname(dst), cen ? nreg(c.wd) : nreg(m.wd));
  sregrm(buildmacro);
  nreg_release(mark);
}

static void
box_bracket(struct box *box, const char *brac, int ht, int dp)
{
  char      *top = NULL, *mid = NULL, *bot = NULL, *cen = NULL;
  int        mark = nreg_mark();
  int        dst  = sregmk();
  int        len  = nregmk();
  int        fall = nregmk();
  struct len whole;
  nr(len, "0+%s", nreg(ht));
  largest(len, dp);
  printf(".ds %s \"\n", sregname(dst));
  def_pieces(brac, &top, &mid, &bot, &cen);
  box_bracketsel(dst, ht, dp, def_sizes(brac), !mid, 1);
  if (mid) {
    printf(".if '%s'' \\{\\\n", sreg(dst));
    box_bracketmk(dst, len, top, mid, bot, cen);
    printf(".  \\}\n");
  }
  /* calculating the total vertical length of the bracket */
  whole = blen_mk(sreg(dst));
  /* calculating the amount the bracket should be moved downwards */
  nr(fall,
     "0-%s+%s/2-(%sp*%du/100u)",
     nreg(whole.dp),
     nreg(whole.ht),
     nreg(box->szreg),
     e_axisheight);
  /* printing the output */
  box_putf(box, CUR_FONT CUR_SIZE);
  lowered(box, nreg(fall), sreg(dst));
  box_toreg(box);
  sregrm(dst);
  nreg_release(mark);
}

static const char *
bracsign(const char *brac, int left)
{
  if (brac[0] == 'c' && !strncmp("ceiling", brac, strlen(brac)))
    return left ? "\\(lc" : "\\(rc";
  if (brac[0] == 'f' && !strncmp("floor", brac, strlen(brac)))
    return left ? "\\(lf" : "\\(rf";
  if (brac[0] == '<' && brac[1] == '\0')
    return "\\(la";
  if (brac[0] == '>' && brac[1] == '\0')
    return "\\(ra";
  return brac;
}

// a bracket at least as tall as sub
static void
box_side(struct box *box, const char *sign, struct box *sub, struct len l)
{
  if (dev_cell)
    term_bracket(box, sign, sub);
  else
    box_bracket(box, sign, l.ht, l.dp);
}

/* build large brackets; the correct font should be set up beforehand */
void
box_wrap(struct box *box, struct box *sub, const char *left, const char *right)
{
  int        mark = nreg_mark();
  struct len l    = blen_mk(box_toreg(sub));
  printf(".ps %s\n", nreg(box->szreg));
  if (left) {
    box_beforeput(box, T_LEFT, 0);
    box_side(box, bracsign(left, 1), sub, l);
    box_afterput(box, T_LEFT);
  }
  box_merge(box, sub, 0);
  if (right) {
    box_beforeput(box, T_RIGHT, 0);
    box_side(box, bracsign(right, 0), sub, l);
    box_afterput(box, T_RIGHT);
  }
  nreg_release(mark);
}

/* construct a radical with height at least len and width wd in dst register */
static void
sqrt_rad(int dst, int len, int wd)
{
  int        mark    = nreg_mark();
  int        sr_sz   = nregmk();
  int        wd_diff = nregmk(); /* if wd is shorter than \(rn */
  int        sr_rx   = nregmk(); /* the right-most horizontal position of \(sr */
  int        rn_dx   = nregmk(); /* horizontal displacement necessary for \(rn */
  int        len2    = nregmk();
  int        rad     = sregmk();
  char      *top = NULL, *mid = NULL, *bot = NULL, *cen = NULL;
  struct len sr, rn;
  nr(len2, "0%s/2*11/10", nreg(len));
  printf(".ds %s \"\n", sregname(rad));
  /* selecting a radical of the appropriate size */
  def_pieces("\\(sr", &top, &mid, &bot, &cen);
  box_bracketsel(rad, len2, len2, def_sizes("\\(sr"), 0, 0);
  /* constructing the bracket if needed */
  if (mid) {
    printf(".if \\w'%s' ", mid);
    printf(".if '%s'' \\{\\\n", sreg(rad));
    box_bracketmk(rad, len2, top, mid, bot, NULL);
    printf(".  \\}\n");
  }
  /* enlarging \(sr if no suitable glyph was found */
  printf(".if '%s'' \\{\\\n", sreg(rad));
  sr = blen_mk("\\(sr");
  printf(".ie %s<(%s+%s) ", nreg(len), nreg(sr.ht), nreg(sr.dp));
  nr(sr_sz, "0\\n(.s");
  printf(".el ");
  nr(sr_sz, "0%s*\\n(.s/(%s+%s-(%dm/100u))+1", nreg(len), nreg(sr.ht), nreg(sr.dp), e_rulethickness
  );
  printf(".ps %s\n", nreg(sr_sz));
  printf(".ds %s \"\\(sr\n", sregname(rad));
  printf(".  \\}\n");
  /* adding the handle */
  sr = blen_mk(sreg(rad));
  nr(sr_rx, "\\n(" ROFF_URX);
  rn = blen_mk("\\(rn");
  nr(rn_dx, "0%s-\\n(" ROFF_LLX "-(%dm/100u)", nreg(sr_rx), e_rulethickness);
  nr(wd_diff, "0");
  printf(".if %s<%s ", nreg(wd), nreg(rn.wd));
  nr(wd_diff, "0%s-%s", nreg(rn.wd), nreg(wd));
  /* output the radical; align the top of the radical to the baseline */
  printf(
      ".ds %s \"" CUR_SIZE CUR_FONT "\\v'%su'\\h'%su'\\l'%su+%su\\(rn'\\h'-%su'\\v'-%su'"
      "\\h'-%su-%su'\\v'%su'%s\\v'-%su'\\h'%su+%su'\n",
      sregname(dst),
      nreg(rn.ht),
      nreg(rn_dx),
      nreg(wd),
      nreg(wd_diff),
      nreg(rn_dx),
      nreg(rn.ht),
      nreg(wd),
      nreg(wd_diff),
      nreg(sr.ht),
      sreg(rad),
      nreg(sr.ht),
      nreg(wd),
      nreg(wd_diff)
  );
  sregrm(rad);
  nreg_release(mark);
}

// printed twice, a little apart
void
box_fat(struct box *box)
{
  int mark = nreg_mark();
  int wd   = nregmk();
  tok_dim(box_toreg(box), wd, 0, 0);
  box_putf(box, "\\h'-%su+0.05m'%s", nreg(wd), box_toreg(box));
  nreg_release(mark);
}

void
box_sqrt(struct box *box, struct box *sub)
{
  struct len inner, radical;
  int        mark, rad, rad_rise, min_ht;
  box_italiccorrection(sub);
  box_beforeput(box, T_ORD, 0);
  if (dev_cell) {
    term_sqrt(box, sub);
    box_afterput(box, T_ORD);
    return;
  }
  mark     = nreg_mark();
  rad      = sregmk();
  rad_rise = nregmk();
  min_ht   = nregmk();
  inner    = blen_mk(box_toreg(sub));
  printf(".ps %s\n", nreg(box->szreg));
  /* 11 */
  nr(min_ht,
     "0%s+%s+(2*%dm/100u)+(%dm/100u/4)",
     nreg(inner.ht),
     nreg(inner.dp),
     e_rulethickness,
     TS_DX(box->style) ? e_xheight : e_rulethickness);
  sqrt_rad(rad, min_ht, inner.wd);
  radical = blen_mk(sreg(rad));
  nr(rad_rise,
     "0(%dm/100u)+(%dm/100u/4)",
     e_rulethickness,
     TS_DX(box->style) ? e_xheight : e_rulethickness);
  printf(".if %s>(%s+%s+%s) ", nreg(radical.dp), nreg(inner.ht), nreg(inner.dp), nreg(rad_rise));
  nr(rad_rise, "(%s+%s-%s-%s)/2", nreg(rad_rise), nreg(radical.dp), nreg(inner.ht), nreg(inner.dp));
  nr(rad_rise, "+%s", nreg(inner.ht));
  /* output the radical */
  raised(box, nreg(rad_rise), sreg(rad));
  box_putf(box, "\\h'-%su'%s", nreg(inner.wd), box_toreg(sub));
  box_afterput(box, T_ORD);
  box_toreg(box);
  sregrm(rad);
  nreg_release(mark);
}

// how high a bar or an accent goes: over the box, and never lower than over an x
static void
over_height(struct box *box, int wd, int ht)
{
  tok_dim(box_toreg(box), wd, ht, 0);
  printf(".if %su<(%dm/100u) ", nreg(ht), e_xheight);
  nr(ht, "0%dm/100u", e_xheight);
}

void
box_bar(struct box *box)
{
  int        mark, box_wd, box_ht, rise;
  struct len bar;
  box_italiccorrection(box);
  if (dev_cell) {
    term_bar(box);
    return;
  }
  mark   = nreg_mark();
  box_wd = nregmk();
  box_ht = nregmk();
  bar    = len_regs(1, 0);
  rise   = nregmk();
  printf(".ps %s\n", nreg(box->szreg));
  glyph_len("\\(ru", bar);
  over_height(box, box_wd, box_ht);
  nr(rise, "0%su+%su+(3*%dm/100u)", nreg(box_ht), nreg(bar.dp), e_rulethickness);
  box_putf(
      box,
      "\\v'-%su'\\s%s" CUR_FONT "\\l'-%su\\(ru'\\v'%su'",
      nreg(rise),
      escarg(nreg(box->szreg)),
      nreg(box_wd),
      nreg(rise)
  );
  nreg_release(mark);
}

void
box_accent(struct box *box, const char *c)
{
  int        mark, box_wd, box_ht, rise;
  struct len ac;
  box_italiccorrection(box);
  if (dev_cell) {
    term_accent(box, c);
    return;
  }
  mark   = nreg_mark();
  box_wd = nregmk();
  box_ht = nregmk();
  rise   = nregmk();
  ac     = len_regs(1, 0);
  printf(".ps %s\n", nreg(box->szreg));
  glyph_len(c, ac);
  over_height(box, box_wd, box_ht);
  nr(rise, "0%su+%su+(%sp*10u/100u)", nreg(box_ht), nreg(ac.dp), nreg(box->szreg));
  box_putf(
      box,
      "\\v'-%su'\\h'-%su-%su/2u'\\s%s" CUR_FONT "%s\\h'%su-%su/2u'\\v'%su'",
      nreg(rise),
      nreg(box_wd),
      nreg(ac.wd),
      escarg(nreg(box->szreg)),
      c,
      nreg(box_wd),
      nreg(ac.wd),
      nreg(rise)
  );
  nreg_release(mark);
}

void
box_under(struct box *box)
{
  int        mark, box_wd, box_dp, fall;
  struct len bar;
  box_italiccorrection(box);
  if (dev_cell) {
    term_under(box);
    return;
  }
  mark   = nreg_mark();
  box_wd = nregmk();
  box_dp = nregmk();
  bar    = len_regs(0, 1);
  fall   = nregmk();
  printf(".ps %s\n", nreg(box->szreg));
  glyph_len("\\(ul", bar);
  tok_dim(box_toreg(box), box_wd, 0, box_dp);
  printf(".if %s<0 ", nreg(box_dp));
  nr(box_dp, "0");
  nr(fall, "0%su+%su+(3*%dm/100u)", nreg(box_dp), nreg(bar.ht), e_rulethickness);
  box_putf(
      box,
      "\\v'%su'\\s%s" CUR_FONT "\\l'-%su\\(ul'\\v'-%su'",
      nreg(fall),
      escarg(nreg(box->szreg)),
      nreg(box_wd),
      nreg(fall)
  );
  nreg_release(mark);
}

void
box_vcenter(struct box *box, struct box *sub)
{
  int mark, wd, ht, dp, fall;
  box_beforeput(box, sub->tbeg, 0);
  if (dev_cell) {
    term_vcenter(box, sub);
    box_afterput(box, sub->tcur);
    return;
  }
  mark = nreg_mark();
  wd   = nregmk();
  ht   = nregmk();
  dp   = nregmk();
  fall = nregmk();
  tok_dim(box_toreg(sub), wd, ht, dp);
  nr(fall, "0-%s+%s/2-(%sp*%du/100u)", nreg(dp), nreg(ht), nreg(box->szreg), e_axisheight);
  lowered(box, nreg(fall), box_toreg(sub));
  box_toreg(box);
  box_afterput(box, sub->tcur);
  nreg_release(mark);
}

/* include line-space requests */
void
box_vertspace(struct box *box)
{
  int mark, box_wd, htroom, dproom;
  box_italiccorrection(box);
  if (dev_cell) {
    term_vertspace(box);
    return;
  }
  mark   = nreg_mark();
  box_wd = nregmk();
  htroom = nregmk();
  dproom = nregmk();
  /* amount of room available before and after this line */
  nr(htroom, "0+\\n(.vu-%sp+(%sp*%du/100u)", nreg(box->szreg), nreg(box->szreg), e_bodyheight);
  nr(dproom, "0+\\n(.vu-%sp+(%sp*%du/100u)", nreg(box->szreg), nreg(box->szreg), e_bodydepth);
  /* appending \x requests */
  tok_dim(box_toreg(box), box_wd, 0, 0);
  printf(
      ".if -\\n(" ROFF_URY ">%s .as %s \"\\x'\\n(" ROFF_URY "u+%su'\n",
      nreg(htroom),
      sregname(box->reg),
      nreg(htroom)
  );
  printf(
      ".if \\n(" ROFF_LLY ">%s .as %s \"\\x'\\n(" ROFF_LLY "u-%su'\n",
      nreg(dproom),
      sregname(box->reg),
      nreg(dproom)
  );
  nreg_release(mark);
}

/* put the current width to the given number register */
void
box_markpos(struct box *box, const char *reg)
{
  box->tomark = reg;
}

// the dimensions of the entries of a column, and the registers wd and ht left with the
// width of the widest and the distance its rows need. a row the column lacks is empty
static struct len *
col_measure(struct boxes *col, int nrows, int wd, int ht)
{
  struct len *l = ereallocarray(NULL, nrows, sizeof(*l));
  int         i;
  for (i = 0; i < col->n; i++)
    box_italiccorrection(col->v[i]);
  for (i = 0; i < nrows; i++)
    l[i] = blen_mk(i < col->n ? box_toreg(col->v[i]) : "");
  nr(wd, "0%s", nreg(l[0].wd));
  nr(ht, "0%s", nreg(l[0].ht));
  /* finding the maximum width */
  for (i = 1; i < nrows; i++)
    largest(wd, l[i].wd);
  /* finding the maximum height (vertical length) */
  for (i = 1; i < nrows; i++) {
    printf(".if %s+%s>%s ", nreg(l[i - 1].dp), nreg(l[i].ht), nreg(ht));
    nr(ht, "0+%s+%s", nreg(l[i - 1].dp), nreg(l[i].ht));
  }
  /* maximum height and the depth of the last row */
  largest(ht, l[nrows - 1].dp);
  return l;
}

/* append the given column to box */
static void
col_put(struct box *box, struct boxes *col, int nrows, struct len *l, int wd, int ht)
{
  int i;
  box_putf(box, "\\v'-%du*%su/2u'", nrows - 1, nreg(ht));
  /* adding the entries */
  for (i = 0; i < nrows; i++) {
    if (col->adj == 'c')
      box_putf(box, "\\h'%su-%su/2u'", nreg(wd), nreg(l[i].wd));
    if (col->adj == 'r')
      box_putf(box, "\\h'%su-%su'", nreg(wd), nreg(l[i].wd));
    box_putf(box, "\\v'%su'%s", i ? nreg(ht) : "0", i < col->n ? box_toreg(col->v[i]) : "");
    if (col->adj == 'l')
      box_putf(box, "\\h'-%su'", nreg(l[i].wd));
    if (col->adj == 'c')
      box_putf(box, "\\h'-%su+(%su-%su/2u)'", nreg(wd), nreg(wd), nreg(l[i].wd));
    if (col->adj == 'r')
      box_putf(box, "\\h'-%su'", nreg(wd));
  }
  box_putf(box, "\\v'-%du*%su/2u'\\h'%su'", nrows - 1, nreg(ht), nreg(wd));
}

// rows are at least a baseline apart, and rowspace more
static void
row_distance(struct box *box, int ht, int rowspace)
{
  printf(".if %s<(%sp*%du/100u) ", nreg(ht), nreg(box->szreg), e_baselinesep);
  nr(ht, "(%sp*%du/100u)", nreg(box->szreg), e_baselinesep);
  if (rowspace)
    nr(ht, "+(%sp*%du/100u)", nreg(box->szreg), rowspace);
}

void
box_pile(struct box *box, struct boxes *pile, int adj, int rowspace)
{
  struct len *l;
  int         mark, wd, ht;
  box_beforeput(box, T_INNER, 0);
  if (dev_cell) {
    term_pile(box, pile, adj, rowspace);
    box_afterput(box, T_INNER);
    return;
  }
  mark      = nreg_mark();
  wd        = nregmk();
  ht        = nregmk();
  pile->adj = adj;
  l         = col_measure(pile, pile->n, wd, ht);
  row_distance(box, ht, rowspace);
  col_put(box, pile, pile->n, l, wd, ht);
  box_afterput(box, T_INNER);
  box_toreg(box);
  free(l);
  nreg_release(mark);
}

void
box_matrix(struct box *box, struct boxes *cols, int ncols, int colspace, int rowspace)
{
  struct len **l;
  int         *wd, *ht;
  int          mark, max_wd, max_ht, nrows = 0, i;
  box_beforeput(box, T_INNER, 0);
  if (dev_cell) {
    term_matrix(box, cols, ncols, colspace, rowspace);
    box_afterput(box, T_INNER);
    return;
  }
  mark   = nreg_mark();
  max_ht = nregmk();
  max_wd = nregmk();
  for (i = 0; i < ncols; i++)
    nrows = MAX(nrows, cols[i].n);
  l  = ereallocarray(NULL, ncols, sizeof(*l));
  wd = ereallocarray(NULL, ncols, sizeof(*wd));
  ht = ereallocarray(NULL, ncols, sizeof(*ht));
  for (i = 0; i < ncols; i++)
    wd[i] = nregmk();
  for (i = 0; i < ncols; i++)
    ht[i] = nregmk();
  /* initializing the columns */
  for (i = 0; i < ncols; i++)
    l[i] = col_measure(&cols[i], nrows, wd[i], ht[i]);
  /* finding the maximum width and height */
  nr(max_wd, "0%s", nreg(wd[0]));
  nr(max_ht, "0%s", nreg(ht[0]));
  for (i = 1; i < ncols; i++)
    largest(max_wd, wd[i]);
  for (i = 1; i < ncols; i++)
    largest(max_ht, ht[i]);
  row_distance(box, max_ht, rowspace);
  /* printing the columns */
  for (i = 0; i < ncols; i++) {
    if (i) /* space between columns */
      hspace(box, e_columnsep + colspace);
    col_put(box, &cols[i], nrows, l[i], max_wd, max_ht);
  }
  box_afterput(box, T_INNER);
  box_toreg(box);
  for (i = 0; i < ncols; i++)
    free(l[i]);
  free(l);
  free(wd);
  free(ht);
  nreg_release(mark);
}
