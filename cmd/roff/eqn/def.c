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
/* what eqn knows of words, glyphs and brackets, and the sizes it lays them out with */
#include <stdlib.h>
#include <string.h>

#include "eqn.h"

// the word for centring on the axis as these definitions write it, which works whether or
// not documents may
#define VCENTER ROFF_MARK "vcenter "

/* null-terminated list of default macros */
const char *const def_macros[][2] = {
    {"<-", "\\(<-"},
    {"<=", "\\(<="},
    {">=", "\\(>="},
    {"==", "\\(=="},
    {"->", "\\(->"},
    {"!=", "\\(!="},
    {"+-", "\\(+-"},
    {"...", VCENTER "roman \"\\ .\\ .\\ .\\ \""},
    {",...,", "roman \",\\ .\\ .\\ .\\ ,\\|\""},
    {"DELTA", "\\(*D"},
    {"GAMMA", "\\(*G"},
    {"LAMBDA", "\\(*L"},
    {"OMEGA", "\\(*W"},
    {"PHI", "\\(*F"},
    {"PI", "\\(*P"},
    {"PSI", "\\(*Q"},
    {"SIGMA", "\\(*S"},
    {"THETA", "\\(*H"},
    {"UPSILON", "\\(*U"},
    {"XI", "\\(*C"},
    {"alpha", "\\(*a"},
    {"beta", "\\(*b"},
    {"chi", "\\(*x"},
    {"delta", "\\(*d"},
    {"epsilon", "\\(*e"},
    {"eta", "\\(*y"},
    {"gamma", "\\(*g"},
    {"iota", "\\(*i"},
    {"kappa", "\\(*k"},
    {"lambda", "\\(*l"},
    {"mu", "\\(*m"},
    {"nu", "\\(*n"},
    {"omega", "\\(*w"},
    {"omicron", "\\(*o"},
    {"phi", "\\(*f"},
    {"pi", "\\(*p"},
    {"psi", "\\(*q"},
    {"rho", "\\(*r"},
    {"sigma", "\\(*s"},
    {"tau", "\\(*t"},
    {"theta", "\\(*h"},
    {"upsilon", "\\(*u"},
    {"xi", "\\(*c"},
    {"zeta", "\\(*z"},
    {"Im", "roman \"Im\""},
    {"Re", "roman \"Re\""},
    {"and", "roman \"and\""},
    {"approx", "\"\\v'-.2m'\\z\\(ap\\v'.25m'\\(ap\\v'-.05m'\""},
    {"arc", "roman \"arc\""},
    {"cdot", "\\(c."},
    {"cos", "roman \"cos\""},
    {"cosh", "roman \"cosh\""},
    {"coth", "roman \"coth\""},
    {"del", "\\(gr"},
    {"det", "roman \"det\""},
    {"exp", "roman \"exp\""},
    {"for", "roman \"for\""},
    {"grad", "\\(gr"},
    {"half", "roman \\(12"},
    {"if", "roman \"if\""},
    {"inf", "\\(if"},
    {"int", "{" VCENTER "roman size +2 \\(is}"},
    {"inter", "roman size +2 \\(ca"},
    {"lim", "roman \"lim\""},
    {"ln", "roman \"ln\""},
    {"log", "roman \"log\""},
    {"max", "roman \"max\""},
    {"min", "roman \"min\""},
    {"nothing", ""},
    {"partial", "\\(pd"},
    {"prime", "roman \\(fm"},
    {"prod", "{" VCENTER "roman size +2 \\(pr}"},
    {"sin", "roman \"sin\""},
    {"sinh", "roman \"sinh\""},
    {"sum", "{" VCENTER "roman size +2 \\(su}"},
    {"tan", "roman \"tan\""},
    {"tanh", "roman \"tanh\""},
    {"times", "\\(mu"},
    {"union", "roman size +2 \\(cu"},
#if FEATURE_EQN_EXTRA_NAMES
    {"ALPHA", "\\(*A"},
    {"BETA", "\\(*B"},
    {"CHI", "\\(*X"},
    {"EPSILON", "\\(*E"},
    {"ETA", "\\(*Y"},
    {"IOTA", "\\(*I"},
    {"KAPPA", "\\(*K"},
    {"MU", "\\(*M"},
    {"NU", "\\(*N"},
    {"OMICRON", "\\(*O"},
    {"RHO", "\\(*R"},
    {"TAU", "\\(*T"},
    {"ZETA", "\\(*Z"},
    {"dollar", "roman $"},
    {"infinity", "\\(if"},
#endif
    {NULL, NULL}
};

// what a terminal sets otherwise: it cant set one glyph over another
const char *const def_termmacros[][2] = {{"approx", "\\(~~"}, {NULL, NULL}};

// what is a binary operator, a relation, punctuation or a bracket
static const char *const binops[] = {
    "+",     "\\(pl", "−",     "-",     "\\(mi", "÷",     "\\(-:", "\\(di", "×",
    "xx",    "\\(mu", "±",     "\\(+-", "⊗",     "\\(Ox", "⊕",     "\\(O+", "∧",
    "\\(l&", "∨",     "\\(l|", "∩",     "\\(ca", "∪",     "\\(cu", "⋅",     "\\(c.",
};
static const char *const relops[] = {
    "<",     ">", ":=",    "=", "\\(eq", "≅", "\\(cg", "≤", "\\(<=", "≥", "\\(>=", "≠",
    "\\(!=", "≡", "\\(==", "≈", "\\(~~", "⊃", "\\(sp", "⊇", "\\(ip", "⊄", "\\(!b", "⊂",
    "\\(sb", "⊆", "\\(ib", "∈", "\\(mo", "∉", "\\(!m", "↔", "\\(ab", "←", "\\(<-", "↑",
    "\\(ua", "→", "\\(->", "↓", "\\(da",
};
static const char *const puncs[]        = {".", ",", ";", ":", "!"};
static const char *const bracketleft[]  = {"(", "[", "{", "\\(lc", "\\(lf", "\\(la"};
static const char *const bracketright[] = {")", "]", "}", "\\(rc", "\\(rf", "\\(ra"};

// the type of each glyph which is not ordinary
static struct dict *types;

// the glyphs a bracket comes in, smallest first
struct sizes {
  char  *sign;
  char **glyph; // NULL ended
};

// what a bracket is built of when no glyph of it is tall enough
struct pieces {
  char *sign, *top, *mid, *bot, *cen;
};

static struct sizes  *sizes;
static int            nsizes;
static struct pieces *pieces;
static int            npieces;

#define BIG(name) "\\N'" name "big'", "\\N'" name "Big'", "\\N'" name "bigg'", "\\N'" name "Bigg'"

static const char *const defsizes[][8] = {
    {"(", "(", BIG("parenleft")},
    {")", ")", BIG("parenright")},
    {"[", "[", BIG("bracketleft")},
    {"]", "]", BIG("bracketright")},
    {"{", "{", BIG("braceleft")},
    {"}", "}", BIG("braceright")},
    {"\\(lc", "\\N'ceilingleft'", BIG("ceilingleft"), "\\(lc"},
    {"\\(rc", "\\N'ceilingright'", BIG("ceilingright"), "\\(rc"},
    {"\\(lf", "\\N'floorleft'", BIG("floorleft"), "\\(lf"},
    {"\\(rf", "\\N'floorright'", BIG("floorright"), "\\(rf"},
    {"\\(la", "\\(la", "\\N'angbracketleft'", BIG("angbracketleft")},
    {"\\(ra", "\\(ra", "\\N'angbracketright'", BIG("angbracketright")},
    {"|", "|", "|", "|", "|"},
    {"\\(sr", "\\(sr", "\\N'radical'", BIG("radical")},
};

static const char *const defpieces[][5] = {
    {"(", "\\(LT", "\\(LX", "\\(LB"},
    {")", "\\(RT", "\\(RX", "\\(RB"},
    {"[", "\\(lc", "\\(lx", "\\(lf"},
    {"]", "\\(rc", "\\(rx", "\\(rf"},
    {"{", "\\(lt", "\\(bv", "\\(lb", "\\(lk"},
    {"}", "\\(rt", "\\(bv", "\\(rb", "\\(rk"},
    {"\\(lc", "\\(lc", "\\(lx", "\\(lx"},
    {"\\(rc", "\\(rc", "\\(rx", "\\(rx"},
    {"\\(lf", "\\(lx", "\\(lx", "\\(lf"},
    {"\\(rf", "\\(rx", "\\(rx", "\\(rf"},
    {"|", "|", "|", "|"},
    {"\\(sr", "\\N'radicaltp'", "\\N'radicalvertex'", "\\N'radicalbt'"},
};

void
def_typeput(const char *s, int type)
{
  // the newest entry of a name is the one found
  dict_put(types, (char *)s, type);
}

int
def_type(const char *s)
{
  return dict_get(types, (char *)s);
}

static void
typeall(const char *const *list, int n, int type)
{
  int i;
  for (i = 0; i < n; i++)
    def_typeput(list[i], type);
}

static struct sizes *
sizes_find(const char *sign)
{
  int i;
  for (i = 0; i < nsizes; i++)
    if (!strcmp(sizes[i].sign, sign))
      return &sizes[i];
  return NULL;
}

void
def_sizesput(const char *sign, const char *const *glyph, int n)
{
  struct sizes *s = sizes_find(sign);
  int           i;
  if (!s) {
    sizes    = ereallocarray(sizes, nsizes + 1, sizeof(*sizes));
    s        = &sizes[nsizes++];
    s->sign  = estrdup(sign);
    s->glyph = NULL;
  }
  for (i = 0; s->glyph && s->glyph[i]; i++)
    free(s->glyph[i]);
  s->glyph = ereallocarray(s->glyph, n + 1, sizeof(*s->glyph));
  for (i = 0; i < n; i++)
    s->glyph[i] = estrdup(glyph[i]);
  s->glyph[n] = NULL;
}

char **
def_sizes(const char *sign)
{
  static char  *alone[2];
  struct sizes *s = sizes_find(sign);
  if (s)
    return s->glyph;
  alone[0] = (char *)sign;
  return alone;
}

static struct pieces *
pieces_find(const char *sign)
{
  int i;
  for (i = 0; i < npieces; i++)
    if (!strcmp(pieces[i].sign, sign))
      return &pieces[i];
  return NULL;
}

void
def_piecesput(const char *sign, const char *const piece[4])
{
  struct pieces *p = pieces_find(sign);
  if (!p) {
    pieces = ereallocarray(pieces, npieces + 1, sizeof(*pieces));
    p      = &pieces[npieces++];
    memset(p, 0, sizeof(*p));
    p->sign = estrdup(sign);
  }
  char **field[] = {&p->top, &p->mid, &p->bot, &p->cen};
  int    i;
  for (i = 0; i < 4; i++) {
    free(*field[i]);
    *field[i] = piece[i] && *piece[i] ? estrdup(piece[i]) : NULL;
  }
}

/* find the pieces for creating the given bracket */
void
def_pieces(const char *sign, char **top, char **mid, char **bot, char **cen)
{
  struct pieces *p = pieces_find(sign);
  if (!p)
    return;
  *top = p->top;
  *mid = p->mid;
  *bot = p->bot;
  *cen = p->cen;
}

/* global variables */
int e_axisheight    = 23; /* axis height */
int e_minimumsize   = 5;  /* minimum size */
int e_overhang      = 7;
int e_nulldelim     = 12;
int e_scriptspace   = 12;
int e_thinspace     = 17;
int e_mediumspace   = 22;
int e_thickspace    = 28;
int e_num1          = 70; /* minimum numerator rise */
int e_num2          = 40;
int e_denom1        = 70; /* minimum denominator fall */
int e_denom2        = 36;
int e_sup1          = 42;
int e_sup2          = 37;
int e_sup3          = 28;
int e_sub1          = 20;
int e_sub2          = 23;
int e_supdrop       = 38;
int e_subdrop       = 5;
int e_xheight       = 45;
int e_rulethickness = 4;
int e_bigopspacing1 = 11;
int e_bigopspacing2 = 17;
int e_bigopspacing3 = 20;
int e_bigopspacing4 = 60;
int e_columnsep     = 100;
int e_baselinesep   = 140;
int e_bodyheight    = 70;
int e_bodydepth     = 25;

#if FEATURE_EQN_PARAMETERS
static const struct gvar {
  const char *name;
  int        *ref;
} gvars[] = {
    {"axis_height", &e_axisheight},
    {"minimum_size", &e_minimumsize},
    {"over_hang", &e_overhang},
    {"null_delimiter_space", &e_nulldelim},
    {"script_space", &e_scriptspace},
    {"thin_space", &e_thinspace},
    {"medium_space", &e_mediumspace},
    {"thick_space", &e_thickspace},
    {"num1", &e_num1},
    {"num2", &e_num2},
    {"denom1", &e_denom1},
    {"denom2", &e_denom2},
    {"sup1", &e_sup1},
    {"sup2", &e_sup2},
    {"sup3", &e_sup3},
    {"sub1", &e_sub1},
    {"sub2", &e_sub2},
    {"sup_drop", &e_supdrop},
    {"sub_drop", &e_subdrop},
    {"x_height", &e_xheight},
    {"default_rule_thickness", &e_rulethickness},
    {"big_op_spacing1", &e_bigopspacing1},
    {"big_op_spacing2", &e_bigopspacing2},
    {"big_op_spacing3", &e_bigopspacing3},
    {"big_op_spacing4", &e_bigopspacing4},
    {"column_sep", &e_columnsep},
    {"baseline_sep", &e_baselinesep},
    {"body_height", &e_bodyheight},
    {"body_depth", &e_bodydepth},
};

void
def_set(const char *name, int val)
{
  int i;
  for (i = 0; i < NELEM(gvars); i++) {
    if (!strcmp(gvars[i].name, name)) {
      *gvars[i].ref = val;
      return;
    }
  }
  eqn_error("set: no parameter is called %s", name);
}
#endif

/* superscript style */
int
ts_sup(int style)
{
  int sz = MIN(2, TS_SZ(style) + 1);
  return TS_MK(sz, TS_0(style));
}

/* subscript style */
int
ts_sub(int style)
{
  int sz = MIN(2, TS_SZ(style) + 1);
  return TS_MK(sz, 1);
}

// extra line-break cost of each atom type
static int brcost[16];

int
def_brcost(int type)
{
  int cost = type ? brcost[T_ATOMIDX(type) + 1] : 0;
  return cost > 0 ? cost : 100000;
}

// a cost for no type clears them all
void
def_brcostput(int type, int cost)
{
  if (!type)
    memset(brcost, 0, sizeof(brcost));
  else
    brcost[T_ATOMIDX(type) + 1] = cost;
}

// the characters which end a word of an equation, besides blanks and braces
static char *chopped;

int
def_chopped(int c)
{
  return c > 0 && (strchr("\n {}", c) != NULL || strchr(chopped, c) != NULL);
}

void
def_choppedset(const char *c)
{
  free(chopped);
  chopped = estrdup(c);
}

void
def_init(void)
{
  int i, n;
  types = dict_make(256, 1);
  typeall(bracketright, NELEM(bracketright), T_RIGHT);
  typeall(bracketleft, NELEM(bracketleft), T_LEFT);
  typeall(relops, NELEM(relops), T_RELOP);
  typeall(binops, NELEM(binops), T_BINOP);
  typeall(puncs, NELEM(puncs), T_PUNC);
  for (i = 0; i < NELEM(defsizes); i++) {
    for (n = 1; n < NELEM(defsizes[i]) && defsizes[i][n]; n++)
      ;
    def_sizesput(defsizes[i][0], defsizes[i] + 1, n - 1);
  }
  for (i = 0; i < NELEM(defpieces); i++)
    def_piecesput(defpieces[i][0], defpieces[i] + 1);
  if (!chopped)
    def_choppedset("^~\"\t");
}

void
def_done(void)
{
  int i, j;
  for (i = 0; i < nsizes; i++) {
    for (j = 0; sizes[i].glyph[j]; j++)
      free(sizes[i].glyph[j]);
    free(sizes[i].glyph);
    free(sizes[i].sign);
  }
  for (i = 0; i < npieces; i++) {
    free(pieces[i].sign);
    free(pieces[i].top);
    free(pieces[i].mid);
    free(pieces[i].bot);
    free(pieces[i].cen);
  }
  free(sizes);
  free(pieces);
  free(chopped);
  dict_free(types);
}
