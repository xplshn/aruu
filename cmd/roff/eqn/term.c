/* see LICENSE file for copyright and license details */
/*
 * layout for a terminal: a character fills a cell and nothing moves by less than a line, so
 * every part of an equation gets whole lines of its own and troff is asked only for widths
 */
#include <stdlib.h>

#include "eqn.h"

// em/100 as the nearest whole number of steps of the given length in units. a
// terminal has one size, which its widths are given at
static int
steps(int val, int len)
{
  int units = val * (dev_uwid * SC_PT) / 100;
  return (units + (units < 0 ? -len : len) / 2) / len;
}

// the box reaches up lines above the baseline and down lines below it
static void
grow(struct box *box, int up, int down)
{
  box->ht = MAX(box->ht, up);
  box->dp = MAX(box->dp, down);
}

// a register holding the width of s
static int
width(const char *s)
{
  int wd = nregmk();
  tok_dim(s, wd, 0, 0);
  return wd;
}

// raise the register all to the width of each box of list
static void
widest(int all, struct box *const *list, int n)
{
  int i, wd;
  printf(".nr %s 0\n", nregname(all));
  for (i = 0; i < n; i++) {
    if (!list[i])
      continue;
    wd = width(box_toreg(list[i]));
    printf(".if %s>%s .nr %s 0+%s\n", nreg(wd), nreg(all), nregname(all), nreg(wd));
    nregrm(wd);
  }
}

// s, up lines above the baseline and placed in a field of all units as adj
// says, leaving the position where it was
static void
place(struct box *box, const char *s, int up, int adj, int all)
{
  // what the box has so far still names registers which may be taken again here
  box_toreg(box);
  int wd  = width(s);
  int pad = nregmk();
  if (adj == 'c')
    printf(".nr %s (%s-%s)/%d*%d\n", nregname(pad), nreg(all), nreg(wd), 2 * dev_cell, dev_cell);
  else if (adj == 'r')
    printf(".nr %s %s-%s\n", nregname(pad), nreg(all), nreg(wd));
  else
    printf(".nr %s 0\n", nregname(pad));
  box_putf(
      box, "\\h'%su'\\v'%dv'%s\\v'%dv'\\h'-%su-%su'", nreg(pad), -up, s, up, nreg(pad), nreg(wd)
  );
  nregrm(wd);
  nregrm(pad);
}

// one glyph in each line from the top to the bottom, in one column
static void
column(
    struct box *box,
    const char *top,
    const char *mid,
    const char *bot,
    const char *cen,
    int         up,
    int         down
)
{
  int         i;
  const char *g;
  for (i = up; i >= -down; i--) {
    g = i == up ? top : i == -down ? bot : cen && i == (up - down) / 2 ? cen : mid;
    box_putf(box, "\\v'%dv'%s\\h'-%du'\\v'%dv'", -i, g, dev_cell, i);
  }
  box_putf(box, "\\h'%du'", dev_cell);
}

void
term_move(struct box *box, int dy, int dx)
{
  int lines = steps(dy, dev_vert);
  int cells = steps(dx, dev_cell);
  if (lines)
    box_putf(box, "\\v'%dv'", lines);
  if (cells)
    box_putf(box, "\\h'%du'", cells * dev_cell);
  box->at += lines;
}

void
term_text(struct box *box)
{
  grow(box, -box->at, box->at);
}

// the space eqn adds between two atoms: thin ones vanish, unless two rules of
// fractions would run into one
void
term_gap(struct box *box, int gap, int cur, int breakable)
{
  if (gap == S_S1 && !(T_ATOM(box->tcur) == T_INNER && cur == T_INNER))
    return;
  if (breakable)
    box_putf(box, ROFF_OWN "j'%d' ", def_brcost(T_ATOM(box->tcur)));
  else
    box_putf(box, "\\h'%du'", dev_cell);
}

static int
is_fraction(struct box *box)
{
  return T_ATOM(box->tbeg) == T_INNER || T_ATOM(box->tcur) == T_INNER;
}

void
term_over(struct box *box, struct box *num, struct box *den)
{
  int         all     = nregmk();
  struct box *both[2] = {num, den};
  int         rise    = num->dp + 1;
  int         fall    = den->ht + 1;
  widest(all, both, 2);
  // a rule is drawn through the cells it ends in, and one cell alone is none
  printf(".if %s<%d .nr %s %d\n", nreg(all), 2 * dev_cell, nregname(all), 3 * dev_cell);
  // the rule of a fraction of fractions is longer than theirs, so it is seen to
  // be the outer one
  if (is_fraction(num) || is_fraction(den))
    printf(".nr %s +%d\n", nregname(all), 2 * dev_cell);
  box_putf(box, "\\D'l %su-%du 0'\\h'-%su+%du'", nreg(all), dev_cell, nreg(all), dev_cell);
  place(box, box_toreg(num), rise, 'c', all);
  place(box, box_toreg(den), -fall, 'c', all);
  box_putf(box, "\\h'%su'", nreg(all));
  grow(box, rise + num->ht, fall + den->dp);
  box_toreg(box);
  nregrm(all);
}

void
term_script(struct box *box, struct box *sub, struct box *sup)
{
  int         all     = nregmk();
  struct box *both[2] = {sub, sup};
  int         rise    = sup ? MAX(box->ht, 1) + sup->dp : 0;
  int         fall    = sub ? MAX(box->dp, 1) + sub->ht : 0;
  widest(all, both, 2);
  if (sup)
    place(box, box_toreg(sup), rise, 'l', all);
  if (sub)
    place(box, box_toreg(sub), -fall, 'l', all);
  box_putf(box, "\\h'%su'", nreg(all));
  grow(box, sup ? rise + sup->ht : 0, sub ? fall + sub->dp : 0);
  box_toreg(box);
  nregrm(all);
}

void
term_limits(struct box *box, struct box *op, struct box *llim, struct box *ulim)
{
  int         all     = nregmk();
  struct box *list[3] = {op, llim, ulim};
  int         rise    = ulim ? op->ht + 1 + ulim->dp : 0;
  int         fall    = llim ? op->dp + 1 + llim->ht : 0;
  widest(all, list, 3);
  place(box, box_toreg(op), 0, 'c', all);
  if (ulim)
    place(box, box_toreg(ulim), rise, 'c', all);
  if (llim)
    place(box, box_toreg(llim), -fall, 'c', all);
  // a cell more, or the operator or a limit runs into what follows
  box_putf(box, "\\h'%su+%du'", nreg(all), dev_cell);
  grow(box, MAX(op->ht, ulim ? rise + ulim->ht : 0), MAX(op->dp, llim ? fall + llim->dp : 0));
  box_toreg(box);
  nregrm(all);
}

// underscores over or under the last wd units of the box, up lines above the
// baseline. in the line above, they touch what is below them
static void
rule(struct box *box, int wd, int up)
{
  box_putf(box, "\\h'-%su'\\v'%dv'\\l'%su\\(ru'\\v'%dv'", nreg(wd), -up, nreg(wd), up);
}

void
term_sqrt(struct box *box, struct box *sub)
{
  int wd = width(box_toreg(sub));
  column(box, sub->ht + sub->dp ? "\\(bv" : "\\(sr", "\\(bv", "\\(sr", NULL, sub->ht, sub->dp);
  box_putf(box, "%s", box_toreg(sub));
  rule(box, wd, sub->ht + 1);
  grow(box, sub->ht + 1, sub->dp);
  box_toreg(box);
  nregrm(wd);
}

void
term_bar(struct box *box)
{
  int wd = width(box_toreg(box));
  rule(box, wd, box->ht + 1);
  box->ht++;
  box_toreg(box);
  nregrm(wd);
}

void
term_under(struct box *box)
{
  int wd = width(box_toreg(box));
  rule(box, wd, -(box->dp + 1));
  box->dp++;
  box_toreg(box);
  nregrm(wd);
}

void
term_accent(struct box *box, const char *c)
{
  int wd = width(box_toreg(box));
  box_putf(box, "\\h'-%su'", nreg(wd));
  place(box, c, box->ht + 1, 'c', wd);
  box_putf(box, "\\h'%su'", nreg(wd));
  box->ht++;
  box_toreg(box);
  nregrm(wd);
}

// a bracket as tall as sub: one character, or pieces of one a line each
void
term_bracket(struct box *box, const char *sign, struct box *sub)
{
  char *top = NULL, *mid = NULL, *bot = NULL, *cen = NULL;
  def_pieces(sign, &top, &mid, &bot, &cen);
  if (sub->ht + sub->dp && top && bot)
    column(box, top, mid ? mid : top, bot, cen, sub->ht, sub->dp);
  else
    box_putf(box, "%s", sign);
  grow(box, sub->ht, sub->dp);
  box_toreg(box);
}

// sub moved so that the baseline is in its middle
void
term_vcenter(struct box *box, struct box *sub)
{
  int off = (sub->ht - sub->dp) / 2;
  box_putf(box, "\\v'%dv'%s\\v'%dv'", off, box_toreg(sub), -off);
  grow(box, sub->ht - off, sub->dp + off);
  box_toreg(box);
}

void
term_vertspace(struct box *box)
{
  box_toreg(box);
  if (box->ht)
    box_putf(box, "\\x'-%dv'", box->ht);
  if (box->dp)
    box_putf(box, "\\x'%dv'", box->dp);
}

// rows of ht[] and dp[] lines, extra blank lines apart, centred on the baseline
struct rows {
  int *ht, *dp;
  int  n, extra;
  int  top, height;
};

// the rows which the entries of the columns need
static struct rows
rows_measure(struct boxes *cols, int ncols, int rowspace)
{
  struct rows r = {0};
  int         i, j;
  for (i = 0; i < ncols; i++)
    r.n = MAX(r.n, cols[i].n);
  r.ht = ecalloc(r.n, sizeof(*r.ht));
  r.dp = ecalloc(r.n, sizeof(*r.dp));
  for (i = 0; i < ncols; i++) {
    for (j = 0; j < cols[i].n; j++) {
      r.ht[j] = MAX(r.ht[j], cols[i].v[j]->ht);
      r.dp[j] = MAX(r.dp[j], cols[i].v[j]->dp);
    }
  }
  r.extra  = MAX((rowspace + 50) / 100, 0);
  r.height = (r.n - 1) * r.extra;
  for (i = 0; i < r.n; i++)
    r.height += r.ht[i] + 1 + r.dp[i];
  r.top = r.height / 2;
  return r;
}

static void
rows_free(struct rows *r)
{
  free(r->ht);
  free(r->dp);
}

static void
rows_put(struct box *box, struct boxes *col, struct rows *r, int adj)
{
  int all = nregmk();
  int up  = r->top;
  int i;
  widest(all, col->v, col->n);
  for (i = 0; i < r->n; i++) {
    if (i < col->n)
      place(box, box_toreg(col->v[i]), up - r->ht[i], adj, all);
    up -= r->ht[i] + 1 + r->dp[i] + r->extra;
  }
  box_putf(box, "\\h'%su'", nreg(all));
  grow(box, r->top, r->height - 1 - r->top);
  box_toreg(box);
  nregrm(all);
}

void
term_pile(struct box *box, struct boxes *pile, int adj, int rowspace)
{
  struct rows r = rows_measure(pile, 1, rowspace);
  rows_put(box, pile, &r, adj);
  rows_free(&r);
}

void
term_matrix(struct box *box, struct boxes *cols, int ncols, int colspace, int rowspace)
{
  struct rows r = rows_measure(cols, ncols, rowspace);
  int         i;
  for (i = 0; i < ncols; i++) {
    if (i) // columns half an em apart would read as one
      box_putf(box, "\\h'%du'", MAX((e_columnsep + colspace + 25) / 50, 1) * dev_cell);
    rows_put(box, &cols[i], &r, cols[i].adj);
  }
  rows_free(&r);
}
