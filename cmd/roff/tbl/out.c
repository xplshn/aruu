/* see LICENSE file for copyright and license details */
/*
 * writes the requests which set a table. troff knows how wide the entries are and tbl does not,
 * so what depends on a width is left as an expression over registers:
 *
 *   c0 g0 ..   the width of each column and the space after it
 *   x0 ..      where each column begins
 *   b0 ..      where the rules between columns stand
 *   w l h R.C  the width, the part left of the point and the height of the entry in row R
 *   s0 ..      what is left of a filled entry which flows into the rows below
 *
 * a row is a band of one or more lines and draws its own piece of the vertical rules, so a table
 * which is broken over pages needs nothing to be remembered. a terminal draws rules with the
 * characters of boxes, on lines of their own, and other devices draw lines between the rows
 */
#include <string.h>

#include "tbl.h"

/* the delimiter of \w, which no entry holds */
#define DELIM "\a"

/* between the two lines of a double rule, where lines are drawn */
#define TWIN "2p"

/* which sides of a joint have a rule */
enum { LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8 };

/* the joints of a terminal, by whether the horizontal and the vertical rule are double, and by
 * the sides which have one */
static const char *const joints[2][2][16] = {
    {{"",
      "\u2500",
      "\u2500",
      "\u2500",
      "\u2502",
      "\u2518",
      "\u2514",
      "\u2534",
      "\u2502",
      "\u2510",
      "\u250c",
      "\u252c",
      "\u2502",
      "\u2524",
      "\u251c",
      "\u253c"},
     {"",
      "\u2500",
      "\u2500",
      "\u2500",
      "\u2551",
      "\u255c",
      "\u2559",
      "\u2568",
      "\u2551",
      "\u2556",
      "\u2553",
      "\u2565",
      "\u2551",
      "\u2562",
      "\u255f",
      "\u256b"}},
    {{"",
      "\u2550",
      "\u2550",
      "\u2550",
      "\u2502",
      "\u255b",
      "\u2558",
      "\u2567",
      "\u2502",
      "\u2555",
      "\u2552",
      "\u2564",
      "\u2502",
      "\u2561",
      "\u255e",
      "\u256a"},
     {"",
      "\u2550",
      "\u2550",
      "\u2550",
      "\u2551",
      "\u255d",
      "\u255a",
      "\u2569",
      "\u2551",
      "\u2557",
      "\u2554",
      "\u2566",
      "\u2551",
      "\u2563",
      "\u2560",
      "\u256c"}},
};

static int
isdata(const struct table *t, int i)
{
  return i >= 0 && i < t->nrow && t->row[i].type == ROW_DATA;
}

/* the data row nearest to row i on the side of step, -1 when there is none */
static int
nearest(const struct table *t, int i, int step)
{
  for (i += step; i >= 0 && i < t->nrow; i += step)
    if (isdata(t, i))
      return i;
  return -1;
}

static int
boxed(const struct table *t)
{
  return t->box || t->allbox || t->doublebox;
}

/* the vertical rule left of column b in row r: 0, 1 or 2 for a double one. with r < 0 only the
 * sides of a box are meant */
static int
bar(const struct table *t, int r, int b)
{
  int edge = !b || b == t->ncol;
  int n    = r < 0 ? 0 : t->row[r].bar[b];

  if (!edge && r >= 0 && t->row[r].cell[b].type == CELL_LEFT)
    return 0;
  if (!n && (t->allbox ? r >= 0 || edge : boxed(t) && edge))
    n = 1;
  if (t->doublebox && edge)
    n = 2;
  return n > 2 ? 2 : n;
}

/* whether any row has a rule left of column b */
static int
anybar(const struct table *t, int b)
{
  int i;

  for (i = 0; i < t->nrow; i++)
    if (isdata(t, i) && bar(t, i, b))
      return 1;
  return bar(t, -1, b) != 0;
}

/* the columns an entry covers, itself included */
static int
span(const struct table *t, int r, int c)
{
  int n = 1;

  while (c + n < t->ncol && t->row[r].cell[c + n].type == CELL_LEFT)
    n++;
  return n;
}

/* whether the entry of column c in row r goes on in the next row of data */
static int
goeson(const struct table *t, int r, int c)
{
  int n = nearest(t, r, 1);

  return n >= 0 && t->row[n].cell[c].joined;
}

static int
istext(const struct cell *c)
{
  return c->type == CELL_TEXT || c->type == CELL_BLOCK;
}

static int
issplit(const struct cell *c)
{
  return c->type == CELL_TEXT && c->key.type == 'n' && c->split >= 0;
}

/* n bytes of an entry, in the font and size of its column */
static void
entry(const struct cell *c, const char *s, size_t n)
{
  if (*c->key.font)
    printf("\\f[%s]", c->key.font);
  if (*c->key.size)
    printf("\\s[%s]", c->key.size);
  fwrite(s, 1, n, stdout);
  fputs("\\f[\\n[tbl.f]]\\s[\\n[tbl.s]]", stdout);
}

static void
measure(char reg, int r, int c, const struct cell *cell, const char *s, size_t n)
{
  printf(".nr tbl.%c%d.%d \\w" DELIM, reg, r, c);
  entry(cell, s, n);
  puts(DELIM);
}

/* makes register tbl.to hold at least what tbl.from does */
static void
atleast(const char *to, int c, const char *from, int r, int k)
{
  printf(
      ".if \\n[tbl.%s%d.%d]>\\n[tbl.%s%d] .nr tbl.%s%d \\n[tbl.%s%d.%d]\n",
      from,
      r,
      k,
      to,
      c,
      to,
      c,
      from,
      r,
      k
  );
}

static void
prologue(const struct table *t)
{
  int c;

  fputs(
      ".nr tbl.u \\n(.u\n"
      ".nr tbl.s \\n(.s\n"
      ".nr tbl.v \\n(.v\n"
      ".nr tbl.f \\n(.f\n"
      ".nr tbl.i \\n(.i\n"
      /* q: positions are whole cells of a terminal. k: what a rule takes of a line. o: how far
       * below the top of a row its rules begin. rh: the height of a rule */
      ".ie n .nr tbl.q 1n\n"
      ".el .nr tbl.q 1u\n"
      ".ie n .nr tbl.k 1n\n"
      ".el .nr tbl.k 0\n"
      ".ie n .nr tbl.o 0\n"
      ".el .nr tbl.o \\n(.v*2u/5u\n"
      ".ie n .nr tbl.rh \\n(.v\n"
      ".el .nr tbl.rh \\n(.v/2u\n"
      ".ie n .ds tbl.1 \u2500\n"
      ".el .ds tbl.1 \\(ru\n"
      ".ie n .ds tbl.2 \u2550\n"
      ".el .ds tbl.2 \\(eq\n"
      ".rs\n"
      ".nf\n",
      stdout
  );
  for (c = 0; c < t->ncol; c++)
    printf(".nr tbl.g%d %dn\n", c, t->col[c].sep);
}

/* filled entries become diversions, as wide as the column asks or as a share of the line */
static void
blocks(const struct table *t)
{
  int r, c;

  for (r = 0; r < t->nrow; r++) {
    for (c = 0; isdata(t, r) && c < t->ncol; c++) {
      const struct cell *cell = &t->row[r].cell[c];
      const char        *w    = t->col[c].width;
      int                n;

      if (cell->type != CELL_BLOCK)
        continue;
      n = span(t, r, c);
      if (*w && n == 1)
        printf(".nr tbl.bw %s%s\n", w, strchr("0123456789.", w[strlen(w) - 1]) ? "n" : "");
      else
        printf(".nr tbl.bw \\n(.l-\\n(.i*%d/%d\n", n, t->ncol + 1);
      printf(
          ".ev tbl.ev\n.ll \\n[tbl.bw]u\n.in 0\n.ft \\n[tbl.f]\n.ps \\n[tbl.s]\n"
          ".vs \\n[tbl.v]u\n.fi\n.ad %c\n",
          cell->key.type == 'r' || cell->key.type == 'c' ? cell->key.type : 'l'
      );
      if (*cell->key.font)
        printf(".ft %s\n", cell->key.font);
      if (*cell->key.size)
        printf(".ps %s\n", cell->key.size);
      printf(".di tbl.d%d.%d\n%s.br\n.di\n.ev\n", r, c, cell->text);
      printf(".nr tbl.w%d.%d \\n(dl\n.nr tbl.h%d.%d \\n(dn\n", r, c, r, c);
    }
  }
}

static void
measures(const struct table *t)
{
  int r, c;

  for (r = 0; r < t->nrow; r++) {
    for (c = 0; isdata(t, r) && c < t->ncol; c++) {
      const struct cell *cell = &t->row[r].cell[c];

      if (cell->type != CELL_TEXT)
        continue;
      measure('w', r, c, cell, cell->text, strlen(cell->text));
      if (issplit(cell)) {
        measure('l', r, c, cell, cell->text, cell->split);
        measure('m', r, c, cell, cell->text + cell->split, strlen(cell->text + cell->split));
      }
    }
  }
}

/* the widths of the columns: c of a column, nl and nr of its numbers, a of its letters */
static void
widths(const struct table *t)
{
  int r, c, k, equal = 0;

  for (c = 0; c < t->ncol; c++)
    printf(".nr tbl.c%d 0\n.nr tbl.nl%d 0\n.nr tbl.nr%d 0\n.nr tbl.a%d 0\n", c, c, c, c);
  for (r = 0; r < t->nrow; r++) {
    for (c = 0; isdata(t, r) && c < t->ncol; c++) {
      const struct cell *cell = &t->row[r].cell[c];

      if (!istext(cell) || span(t, r, c) > 1)
        continue;
      if (issplit(cell)) {
        atleast("nl", c, "l", r, c);
        atleast("nr", c, "m", r, c);
      } else if (cell->key.type == 'a') {
        atleast("a", c, "w", r, c);
      } else {
        atleast("c", c, "w", r, c);
      }
    }
  }
  for (c = 0; c < t->ncol; c++) {
    const char *w = t->col[c].width;

    printf(".nr tbl.t \\n[tbl.nl%d]+\\n[tbl.nr%d]\n", c, c);
    printf(".if \\n[tbl.t]>\\n[tbl.c%d] .nr tbl.c%d \\n[tbl.t]\n", c, c);
    printf(".if \\n[tbl.a%d]>\\n[tbl.c%d] .nr tbl.c%d \\n[tbl.a%d]\n", c, c, c, c);
    if (*w) {
      const char *unit = strchr("0123456789.", w[strlen(w) - 1]) ? "n" : "";

      printf(".nr tbl.t %s%s\n", w, unit);
      printf(".if \\n[tbl.t]>\\n[tbl.c%d] .nr tbl.c%d \\n[tbl.t]\n", c, c);
    }
  }
  /* what an entry over several columns lacks is shared among them, the narrow spans first */
  for (k = 2; k <= t->ncol; k++) {
    for (r = 0; r < t->nrow; r++) {
      for (c = 0; isdata(t, r) && c < t->ncol; c++) {
        int i;

        if (!istext(&t->row[r].cell[c]) || span(t, r, c) != k)
          continue;
        printf(".nr tbl.t \\n[tbl.c%d]", c);
        for (i = c + 1; i < c + k; i++)
          printf("+\\n[tbl.g%d]+\\n[tbl.c%d]", i - 1, i);
        printf("\n.nr tbl.t \\n[tbl.w%d.%d]-\\n[tbl.t]\n", r, c);
        printf(".if \\n[tbl.t]<0 .nr tbl.t 0\n");
        printf(".nr tbl.t \\n[tbl.q]*%d+\\n[tbl.t]-1/(\\n[tbl.q]*%d)*\\n[tbl.q]\n", k, k);
        for (i = c; i < c + k; i++)
          printf(".nr tbl.c%d +\\n[tbl.t]\n", i);
      }
    }
  }
  for (c = 0; c < t->ncol; c++) {
    if (!t->col[c].equal)
      continue;
    if (!equal++)
      puts(".nr tbl.e 0");
    printf(".if \\n[tbl.c%d]>\\n[tbl.e] .nr tbl.e \\n[tbl.c%d]\n", c, c);
  }
  for (c = 0; equal && c < t->ncol; c++)
    if (t->col[c].equal)
      printf(".nr tbl.c%d \\n[tbl.e]\n", c);
}

static void
total(const struct table *t)
{
  int c;

  printf(".nr tbl.t \\n[tbl.pl]+\\n[tbl.pr]");
  for (c = 0; c < t->ncol; c++) {
    printf("+\\n[tbl.c%d]", c);
    if (c < t->ncol - 1)
      printf("+\\n[tbl.g%d]", c);
  }
  putchar('\n');
}

/* places the columns and the rules between them, and indents the table */
static void
positions(const struct table *t)
{
  int c, n = t->ncol;

  if (anybar(t, 0))
    puts(".nr tbl.pl 1n+\\n[tbl.k]");
  else
    puts(".nr tbl.pl 0");
  if (anybar(t, n))
    puts(".nr tbl.pr 1n+\\n[tbl.k]");
  else
    puts(".nr tbl.pr 0");
  total(t);
  if (t->expand) {
    puts(".nr tbl.e \\n(.l-\\n(.i-\\n[tbl.t]\n.if \\n[tbl.e]<0 .nr tbl.e 0");
    for (c = 0; c < n - 1; c++)
      printf(".nr tbl.g%d +\\n[tbl.e]/%d/\\n[tbl.q]*\\n[tbl.q]\n", c, n - 1);
    if (n == 1)
      puts(".nr tbl.c0 +\\n[tbl.e]");
    total(t);
  }
  puts(".nr tbl.x0 \\n[tbl.pl]");
  for (c = 1; c < n; c++)
    printf(".nr tbl.x%d \\n[tbl.x%d]+\\n[tbl.c%d]+\\n[tbl.g%d]\n", c, c - 1, c - 1, c - 1);
  puts(".nr tbl.b0 0");
  for (c = 1; c < n; c++)
    printf(".nr tbl.b%d 0-\\n[tbl.g%d]/2+\\n[tbl.x%d]/\\n[tbl.q]*\\n[tbl.q]\n", c, c - 1, c);
  printf(".nr tbl.b%d \\n[tbl.t]-\\n[tbl.k]\n", n);
  if (t->center) {
    puts(".nr tbl.e \\n(.l-\\n(.i-\\n[tbl.t]/2/\\n[tbl.q]*\\n[tbl.q]");
    puts(".if \\n[tbl.e]<0 .nr tbl.e 0");
    puts(".in +\\n[tbl.e]u");
  }
  puts(".nr tbl.in \\n(.i");
}

static void
move_to_bar(int b)
{
  printf("\\h'|\\n[tbl.b%d]u'", b);
}

/* moves to where the entry of row r and column c begins */
static void
move_to_entry(const struct table *t, int r, int c)
{
  const struct cell *cell = &t->row[r].cell[c];
  int                d    = c + span(t, r, c) - 1;

  printf("\\h'|\\n[tbl.x%d]u", c);
  /* the room of the entry, less what it takes, shared as its kind of column says */
  if (cell->type == CELL_TEXT || cell->type == CELL_BLOCK) {
    char type = cell->key.type;

    if (type == 'n' && !issplit(cell))
      type = 'c';
    if (type == 'r' || type == 'c' || type == 'n' || (type == 'a' && d == c)) {
      printf("+(\\n[tbl.x%d]u+\\n[tbl.c%d]u-\\n[tbl.x%d]u", d, d, c);
      if (type == 'n')
        printf("-\\n[tbl.nl%d]u-\\n[tbl.nr%d]u", c, c);
      else if (type == 'a')
        printf("-\\n[tbl.a%d]u", c);
      else
        printf("-\\n[tbl.w%d.%d]u", r, c);
      if (type != 'r')
        printf("/2u/\\n[tbl.q]u*\\n[tbl.q]u");
      if (type == 'n')
        printf("+\\n[tbl.nl%d]u-\\n[tbl.l%d.%d]u", c, r, c);
      putchar(')');
    }
  }
  putchar('\'');
}

/* whether column c of the rule before row next has it: not under an entry which goes on */
static int
drawn(const struct table *t, int next, int c)
{
  return c >= 0 && c < t->ncol && (next < 0 || !t->row[next].cell[c].joined);
}

/* a rule across the table, where rows prev and next are the data around it */
static void
rule(const struct table *t, int prev, int next, int weight, int top, int bottom)
{
  int b, c, n = t->ncol;

  puts(".ne \\n[tbl.rh]u\n.mk tbl.y");

  fputs(".if n \\h'|0'\\&", stdout);
  for (c = 0; c < n; c++) {
    if (!drawn(t, next, c))
      continue;
    printf("\\h'|\\n[tbl.b%d]u+\\n[tbl.k]u'", c);
    printf("\\l'(\\n[tbl.b%d]u-\\n[tbl.b%d]u-\\n[tbl.k]u)\\*[tbl.%d]'", c + 1, c, weight);
  }
  for (b = 0; b <= n; b++) {
    int up    = top ? 0 : bar(t, prev, b);
    int down  = bottom ? 0 : bar(t, next, b);
    int sides = (drawn(t, next, b - 1) ? LEFT : 0) | (drawn(t, next, b) ? RIGHT : 0) | (up ? UP : 0)
                | (down ? DOWN : 0);

    if (!sides)
      continue;
    move_to_bar(b);
    fputs(joints[weight == 2][up == 2 || down == 2][sides], stdout);
  }
  putchar('\n');

  fputs(".if t \\h'|0'\\&\\v'(\\n[tbl.o]u-\\n(.vu)'", stdout);
  for (c = 0; c < n; c++) {
    int k;

    if (!drawn(t, next, c))
      continue;
    for (k = 0; k < weight; k++) {
      move_to_bar(c);
      printf(
          "%s\\D'l (\\n[tbl.b%d]u-\\n[tbl.b%d]u) 0'%s",
          k ? "\\v'" TWIN "'" : "",
          c + 1,
          c,
          k ? "\\v'-" TWIN "'" : ""
      );
    }
  }
  for (b = 0; b <= n && !bottom; b++) {
    int k, lines = bar(t, next, b);

    for (k = 0; k < lines; k++) {
      move_to_bar(b);
      printf("%s\\D'l 0 \\n[tbl.rh]u'\\v'-\\n[tbl.rh]u'", k ? "\\h'" TWIN "'" : "");
    }
  }
  puts("\n.sp |(\\n[tbl.y]u+\\n[tbl.rh]u)");
  for (c = 0; c < n; c++)
    if (!drawn(t, next, c))
      printf(".nr tbl.s%d -\\n[tbl.rh]\n", c);
}

/* the sides of the joint of bar b with the rules of the cells of row r */
static int
cellrules(const struct table *t, int r, int b, int *weight)
{
  const struct cell *cell  = t->row[r].cell;
  int                sides = 0;

  if (b > 0 && cell[b - 1].type == CELL_RULE) {
    sides |= LEFT;
    *weight = cell[b - 1].rule;
  }
  if (b < t->ncol && cell[b].type == CELL_RULE) {
    sides |= RIGHT;
    *weight = cell[b].rule;
  }
  return sides;
}

/* the piece of the vertical rules beside a data row, which is tbl.h high */
static void
bars(const struct table *t, int r, int tall)
{
  int b;

  fputs(".if n \\h'|0'\\&\\v'-1v'", stdout);
  for (b = 0; b <= t->ncol; b++) {
    int n = bar(t, r, b), weight = 1, sides;

    if (!n)
      continue;
    sides = cellrules(t, r, b, &weight);
    move_to_bar(b);
    if (sides && !tall)
      printf("\\v'1v'%s\\v'-1v'", joints[weight == 2][n == 2][sides | UP | DOWN]);
    else
      printf("\\L'\\n[tbl.h]u%s'\\v'-\\n[tbl.h]u'", joints[0][n == 2][UP | DOWN]);
  }
  puts("\n.sp |\\n[tbl.y]u");

  fputs(".if t \\h'|0'\\&\\v'(\\n[tbl.o]u-\\n(.vu)'", stdout);
  for (b = 0; b <= t->ncol; b++) {
    int k, n = bar(t, r, b);

    for (k = 0; k < n; k++) {
      move_to_bar(b);
      printf("%s\\D'l 0 \\n[tbl.h]u'\\v'-\\n[tbl.h]u'", k ? "\\h'" TWIN "'" : "");
    }
  }
  puts("\n.sp |\\n[tbl.y]u");
}

static void
datarow(const struct table *t, int r)
{
  const struct row *row  = &t->row[r];
  int               tall = 0, ruled = 0, c, n = t->ncol;

  /* a row is as high as its highest entry. a filled one over several rows asks the last of
   * them for what the others did not give it */
  puts(".nr tbl.h \\n(.v");
  for (c = 0; c < n; c++) {
    int on = goeson(t, r, c), block = row->cell[c].type == CELL_BLOCK;

    if (on && !row->cell[c].joined) {
      if (block)
        printf(".ne \\n[tbl.h%d.%d]u\n.nr tbl.s%d \\n[tbl.h%d.%d]\n", r, c, c, r, c);
      else
        printf(".nr tbl.s%d 0\n", c);
    } else if (!on && row->cell[c].joined) {
      tall = 1;
      printf(".if \\n[tbl.s%d]>\\n[tbl.h] .nr tbl.h \\n[tbl.s%d]\n", c, c);
    } else if (block) {
      printf(".if \\n[tbl.h%d.%d]>\\n[tbl.h] .nr tbl.h \\n[tbl.h%d.%d]\n", r, c, r, c);
    }
    tall |= block;
  }
  for (c = 0; c <= n; c++)
    ruled |= bar(t, r, c);
  puts(".ne \\n[tbl.h]u\n.mk tbl.y");
  if (ruled)
    bars(t, r, tall);
  for (c = 0; c < n; c++) {
    if (row->cell[c].type != CELL_BLOCK)
      continue;
    /* the indent places a diversion, as motions would move only its first line */
    printf(".nr tbl.e \\w" DELIM);
    move_to_entry(t, r, c);
    puts(DELIM);
    printf(".in +\\n[tbl.e]u\n.tbl.d%d.%d\n.in \\n[tbl.in]u\n.sp |\\n[tbl.y]u\n", r, c);
  }

  fputs("\\h'|0'\\&", stdout);
  for (c = 0; c < n; c++) {
    const struct cell *cell = &row->cell[c];

    switch (cell->type) {
      case CELL_TEXT:
        move_to_entry(t, r, c);
        entry(cell, cell->text, strlen(cell->text));
        break;
      case CELL_SHORT:
        move_to_entry(t, r, c);
        printf("\\l'\\n[tbl.c%d]u\\*[tbl.%d]'", c, cell->rule);
        break;
      case CELL_FILL:
        move_to_entry(t, r, c);
        printf("\\l'\\n[tbl.c%d]u\\&%s'", c, cell->text);
        break;
      case CELL_RULE: {
        const char *from = bar(t, r, c) ? "+\\n[tbl.k]u" : "";
        const char *to   = c == n - 1 && !bar(t, r, n) ? "+\\n[tbl.k]u" : "";

        printf("\\h'|\\n[tbl.b%d]u%s'", c, from);
        printf("\\l'(\\n[tbl.b%d]u%s-\\n[tbl.b%d]u", c + 1, to, c);
        if (*from)
          printf("-\\n[tbl.k]u");
        printf(")\\*[tbl.%d]'", cell->rule);
        break;
      }
    }
  }
  puts("\n.sp |(\\n[tbl.y]u+\\n[tbl.h]u)");
  for (c = 0; c < n; c++)
    if (goeson(t, r, c))
      printf(".nr tbl.s%d -\\n[tbl.h]\n", c);
}

static void
rows(const struct table *t)
{
  int r, first = 1, last = t->nrow - 1, after = 0;

  if (boxed(t))
    rule(t, -1, nearest(t, -1, 1), t->doublebox ? 2 : 1, 1, 0);
  for (r = 0; r <= last; r++) {
    const struct row *row  = &t->row[r];
    int               prev = nearest(t, r, -1), next = nearest(t, r, 1);

    switch (row->type) {
      case ROW_REQUEST:
        puts(row->request);
        break;
      case ROW_RULE:
        rule(t, prev, next, row->rule, first && !boxed(t), r == last && !boxed(t));
        first = after = 0;
        break;
      case ROW_DATA:
        if (t->allbox && after)
          rule(t, prev, r, 1, 0, 0);
        datarow(t, r);
        first = 0;
        after = 1;
        break;
    }
  }
  if (boxed(t))
    rule(t, nearest(t, t->nrow, -1), -1, t->doublebox ? 2 : 1, 0, 1);
}

static void
epilogue(const struct table *t)
{
  int r, c;

  puts(".in \\n[tbl.i]u\n.ft \\n[tbl.f]\n.ps \\n[tbl.s]\n.if \\n[tbl.u] .fi");
  for (r = 0; r < t->nrow; r++)
    for (c = 0; isdata(t, r) && c < t->ncol; c++)
      if (t->row[r].cell[c].type == CELL_BLOCK)
        printf(".rm tbl.d%d.%d\n", r, c);
}

void
table_write(const struct table *t)
{
  prologue(t);
  blocks(t);
  measures(t);
  widths(t);
  positions(t);
  rows(t);
  epilogue(t);
}
