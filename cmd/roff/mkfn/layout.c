/* the gsub and gpos tables of an opentype font, written as the rules troff applies */
#include <stdlib.h>
#include <string.h>

#include "mkfn.h"
#include "util.h"

#if FEATURE_MKFN_OPENTYPE
/* a list of glyph numbers, with the class of each for the tables which give one */
struct ids {
  unsigned *g, *cls;
  size_t    n, sz;
};

static void
ids_put(const struct face *f, struct ids *s, unsigned id, unsigned cls)
{
  face_glyph(f, id);
  /* a table which lists more glyphs than the font has is repeating them without end */
  if (s->n >= f->n)
    damaged();
  if (s->n == s->sz) {
    s->sz  = s->sz ? s->sz * 2 : 64;
    s->g   = ereallocarray(s->g, s->sz, sizeof(s->g[0]));
    s->cls = ereallocarray(s->cls, s->sz, sizeof(s->cls[0]));
  }
  s->g[s->n]     = id;
  s->cls[s->n++] = cls;
}

static void
ids_free(struct ids *s)
{
  free(s->g);
  free(s->cls);
  memset(s, 0, sizeof(*s));
}

/* the glyphs of a coverage table, in the order of their coverage indices */
static struct ids
coverage(const struct face *f, struct blob cov)
{
  struct ids s   = {0};
  unsigned   fmt = u16(cov, 0), n = u16(cov, 2), i, j;

  for (i = 0; i < n; i++) {
    if (fmt == 1) {
      ids_put(f, &s, u16(cov, 4 + 2 * i), 0);
    } else if (fmt == 2) {
      for (j = u16(cov, 4 + 6 * i); j <= u16(cov, 6 + 6 * i); j++)
        ids_put(f, &s, j, 0);
    }
  }
  return s;
}

static struct ids
classdef(const struct face *f, struct blob tab)
{
  struct ids s   = {0};
  unsigned   fmt = u16(tab, 0), i, j;

  if (fmt == 1) {
    unsigned beg = u16(tab, 2), n = u16(tab, 4);

    for (i = 0; i < n; i++)
      ids_put(f, &s, beg + i, u16(tab, 6 + 2 * i));
  } else if (fmt == 2) {
    unsigned n = u16(tab, 2);

    for (i = 0; i < n; i++)
      for (j = u16(tab, 4 + 6 * i); j <= u16(tab, 6 + 6 * i); j++)
        ids_put(f, &s, j, u16(tab, 8 + 6 * i));
  }
  return s;
}

/* a glyph in a rule: its name when that is short, its number otherwise */
static const char *
gname(const struct face *f, unsigned id)
{
  static char str[16];
  const char *name = face_glyph(f, id)->name;

  if (opt.byname || strlen(name) < 4)
    return name;
  snprintf(str, sizeof(str), "%u", id);
  return str;
}

/* the groups of glyphs written so far, which rules name by number */
static struct {
  struct group {
    unsigned *g;
    size_t    n;
  }     *v;
  size_t n, sz;
} groups;

static int
cmp_unsigned(const void *a, const void *b)
{
  unsigned x = *(const unsigned *)a, y = *(const unsigned *)b;

  return (x > y) - (x < y);
}

/* the number of the group of these glyphs, writing it when it is new */
static int
group(const struct face *f, const unsigned *g, size_t n)
{
  unsigned *s = ereallocarray(NULL, n ? n : 1, sizeof(s[0]));
  size_t    i;

  if (n) {
    memcpy(s, g, n * sizeof(s[0]));
    qsort(s, n, sizeof(s[0]), cmp_unsigned);
  }
  for (i = 0; i < groups.n; i++)
    if (groups.v[i].n == n && (!n || !memcmp(groups.v[i].g, s, n * sizeof(s[0])))) {
      free(s);
      return i;
    }
  if (groups.n == groups.sz) {
    groups.sz = groups.sz ? groups.sz * 2 : 64;
    groups.v  = ereallocarray(groups.v, groups.sz, sizeof(groups.v[0]));
  }
  groups.v[groups.n] = (struct group){s, n};
  printf("ggrp %zu %zu", groups.n, n);
  for (i = 0; i < n; i++)
    printf(" %s", gname(f, s[i]));
  printf("\n");
  return groups.n++;
}

static void
unsupported(const char *table, unsigned type, int fmt)
{
  if (!opt.warn)
    return;
  if (fmt > 0)
    weprintf("unsupported %s lookup %u format %d\n", table, type, fmt);
  else
    weprintf("unsupported %s lookup %u\n", table, type);
}

/* what a value record moves: x, y, x advance and y advance, then four offsets to tables */
enum { NVALS = 4 };

static unsigned
value_len(unsigned fmt)
{
  unsigned len = 0, i;

  for (i = 0; i < 2 * NVALS; i++)
    if (fmt & (1u << i))
      len += 2;
  return len;
}

static void
value_read(const struct face *f, unsigned fmt, struct blob rec, int v[NVALS])
{
  size_t off = 0;
  int    i;

  for (i = 0; i < NVALS; i++) {
    v[i] = 0;
    if (fmt & (1u << i)) {
      v[i] = face_units(f, s16(rec, off));
      off += 2;
    }
  }
}

static int
value_small(const struct face *f, unsigned fmt, struct blob rec)
{
  int v[NVALS], i;

  value_read(f, fmt, rec, v);
  for (i = 0; i < NVALS; i++)
    if (abs(v[i]) >= MAX(1, opt.kmin))
      return 0;
  return 1;
}

static void
value_print(const struct face *f, unsigned fmt, struct blob rec)
{
  int v[NVALS];

  if (!fmt)
    return;
  value_read(f, fmt, rec, v);
  printf(":%+d%+d%+d%+d", v[0], v[1], v[2], v[3]);
}

/* the movement of one glyph */
static void
print_move(int dx, int dy, int ax, int ay)
{
  printf(":%+d%+d%+d%+d", dx, dy, ax, ay);
}

/* the place of an anchor, in the units of the device */
static void
anchor(const struct face *f, struct blob a, int *x, int *y)
{
  *x = face_units(f, s16(a, 2));
  *y = face_units(f, s16(a, 4));
}

static int
advance(const struct face *f, unsigned id)
{
  return face_units(f, face_glyph(f, id)->wid);
}

/* what a positioning lookup is read for */
struct pos {
  const struct face *f;
  const char        *tag;
  int                sec;
  int                r2l; /* the script is written right to left */
};

static void
gsec(const struct pos *p, int sec)
{
  printf("gsec %d gpos %s\n", sec, p->tag);
}

/* single adjustment */
static void
gpos1(const struct pos *p, struct blob sub)
{
  unsigned   fmt = u16(sub, 0), vfmt = u16(sub, 4), n, i;
  struct ids cov = coverage(p->f, blob_at(sub, u16(sub, 2)));

  n = fmt == 1 ? cov.n : fmt == 2 ? MIN(u16(sub, 6), cov.n) : 0;
  for (i = 0; i < n; i++) {
    struct blob rec = blob_at(sub, fmt == 1 ? 6 : 8 + (size_t)i * value_len(vfmt));

    if (value_small(p->f, vfmt, rec))
      continue;
    printf("1 %s", gname(p->f, cov.g[i]));
    value_print(p->f, vfmt, rec);
    printf("\n");
  }
  ids_free(&cov);
}

/* the rule for a pair, when it moves either glyph enough */
static void
pair(const struct pos *p, const char *g1, const char *g2, unsigned f1, unsigned f2, struct blob rec)
{
  struct blob second = blob_at(rec, value_len(f1));

  if (value_small(p->f, f1, rec) && value_small(p->f, f2, second))
    return;
  printf("2 %s", g1);
  value_print(p->f, f1, rec);
  printf(" %s", g2);
  value_print(p->f, f2, second);
  printf("\n");
}

/* pairs listed one by one */
static void
gpos2_pairs(const struct pos *p, struct blob sub)
{
  unsigned   f1 = u16(sub, 4), f2 = u16(sub, 6);
  size_t     step = 2 + value_len(f1) + value_len(f2);
  struct ids cov  = coverage(p->f, blob_at(sub, u16(sub, 2)));
  unsigned   i, j;

  for (i = 0; i < MIN(u16(sub, 8), cov.n); i++) {
    struct blob set = blob_at(sub, u16(sub, 10 + 2 * i));

    for (j = 0; j < u16(set, 0); j++) {
      struct blob rec = blob_at(set, 2 + step * j);
      char        first[PSLEN];

      strlcpy(first, gname(p->f, cov.g[i]), sizeof(first));
      pair(p, first, gname(p->f, u16(rec, 0)), f1, f2, blob_at(rec, 2));
    }
  }
  ids_free(&cov);
}

/* a group for each of the first n classes */
static int *
class_groups(const struct face *f, struct ids s, unsigned n)
{
  int      *grp  = ereallocarray(NULL, n ? n : 1, sizeof(grp[0]));
  unsigned *some = ereallocarray(NULL, s.n ? s.n : 1, sizeof(some[0]));
  unsigned  c;
  size_t    i, m;

  for (c = 0; c < n; c++) {
    for (i = 0, m = 0; i < s.n; i++)
      if (s.cls[i] == c)
        some[m++] = s.g[i];
    grp[c] = group(f, some, m);
  }
  free(some);
  return grp;
}

/* pairs of classes of glyphs */
static void
gpos2_classes(const struct pos *p, struct blob sub)
{
  unsigned   f1 = u16(sub, 4), f2 = u16(sub, 6), n1 = u16(sub, 12), n2 = u16(sub, 14);
  size_t     step = value_len(f1) + value_len(f2);
  struct ids c1   = classdef(p->f, blob_at(sub, u16(sub, 8)));
  struct ids c2   = classdef(p->f, blob_at(sub, u16(sub, 10)));
  int       *g1   = class_groups(p->f, c1, n1);
  int       *g2   = class_groups(p->f, c2, n2);
  unsigned   i, j;

  /* records of no size move nothing, and could be counted without end */
  for (i = 0; step && i < n1; i++) {
    for (j = 0; j < n2; j++) {
      char a[16], b[16];

      snprintf(a, sizeof(a), "@%d", g1[i]);
      snprintf(b, sizeof(b), "@%d", g2[j]);
      pair(p, a, b, f1, f2, blob_at(sub, 16 + ((size_t)i * n2 + j) * step));
    }
  }
  free(g1);
  free(g2);
  ids_free(&c1);
  ids_free(&c2);
}

/* cursive attachment: one section joins a glyph to where the one before it left, one where it
 * leaves */
static void
gpos3(const struct pos *p, struct blob sub)
{
  struct ids cov, in = {0}, out = {0};
  unsigned   n, i;
  int        igrp, ogrp, x, y;

  if (u16(sub, 0) != 1)
    return;
  cov = coverage(p->f, blob_at(sub, u16(sub, 2)));
  n   = MIN(u16(sub, 4), cov.n);
  for (i = 0; i < n; i++)
    if (u16(sub, 6 + 4 * i))
      ids_put(p->f, &out, cov.g[i], 0);
  for (i = 0; i < n; i++)
    if (u16(sub, 8 + 4 * i))
      ids_put(p->f, &in, cov.g[i], 0);
  igrp = group(p->f, in.g, in.n);
  ogrp = group(p->f, out.g, out.n);
  gsec(p, p->sec);
  for (i = 0; i < n; i++) {
    unsigned off = u16(sub, 6 + 4 * i);

    if (!off)
      continue;
    anchor(p->f, blob_at(sub, off), &x, &y);
    printf("2 @%d %s", igrp, gname(p->f, cov.g[i]));
    print_move(0, 0, -x + (p->r2l ? advance(p->f, cov.g[i]) : 0), -y);
    printf("\n");
  }
  gsec(p, p->sec + 1);
  for (i = 0; i < n; i++) {
    unsigned off = u16(sub, 8 + 4 * i);

    if (!off)
      continue;
    anchor(p->f, blob_at(sub, off), &x, &y);
    printf("2 %s @%d", gname(p->f, cov.g[i]), ogrp);
    print_move(0, 0, x - (p->r2l ? 0 : advance(p->f, cov.g[i])), y);
    printf("\n");
  }
  ids_free(&cov);
  ids_free(&in);
  ids_free(&out);
}

/* the marks of an attachment table: a group for each class, and where each mark goes */
struct marks {
  struct ids  cov;
  struct blob array;
  int        *grp;
  unsigned    nclass, n;
};

static struct marks
marks_read(const struct pos *p, struct blob sub)
{
  struct marks m = {0};
  unsigned     c, i, k;
  unsigned    *some;

  m.cov    = coverage(p->f, blob_at(sub, u16(sub, 2)));
  m.nclass = u16(sub, 6);
  m.array  = blob_at(sub, u16(sub, 8));
  m.n      = MIN(u16(m.array, 0), m.cov.n);
  m.grp    = ereallocarray(NULL, m.nclass ? m.nclass : 1, sizeof(m.grp[0]));
  some     = ereallocarray(NULL, m.n ? m.n : 1, sizeof(some[0]));
  for (c = 0; c < m.nclass; c++) {
    for (i = 0, k = 0; i < m.n; i++)
      if (u16(m.array, 2 + 4 * i) == c)
        some[k++] = m.cov.g[i];
    m.grp[c] = group(p->f, some, k);
  }
  free(some);
  return m;
}

/* each mark, after any glyph of the group base */
static void
marks_write(const struct pos *p, const struct marks *m, int base)
{
  unsigned i;

  gsec(p, p->sec);
  for (i = 0; i < m->n; i++) {
    int x, y;

    anchor(p->f, blob_at(m->array, u16(m->array, 4 + 4 * i)), &x, &y);
    printf("2 @%d %s", base, gname(p->f, m->cov.g[i]));
    print_move(-x + (p->r2l ? advance(p->f, m->cov.g[i]) : 0), p->r2l ? y : -y, 0, 0);
    printf("\n");
  }
}

static void
marks_free(struct marks *m)
{
  ids_free(&m->cov);
  free(m->grp);
}

/* a base before each class of mark, at the anchor the offset at off of tab points to */
static void
base_write(const struct pos *p, unsigned base, int grp, struct blob tab, size_t off)
{
  unsigned at = u16(tab, off);
  int      x, y;

  if (!at)
    return;
  anchor(p->f, blob_at(tab, at), &x, &y);
  printf("2 %s @%d", gname(p->f, base), grp);
  print_move(x - (p->r2l ? 0 : advance(p->f, base)), p->r2l ? -y : y, 0, 0);
  printf("\n");
}

/* marks on base glyphs */
static void
gpos4(const struct pos *p, struct blob sub)
{
  struct marks m;
  struct ids   cov;
  struct blob  bases;
  unsigned     i, j, n;
  int          grp;

  if (u16(sub, 0) != 1)
    return;
  cov   = coverage(p->f, blob_at(sub, u16(sub, 4)));
  bases = blob_at(sub, u16(sub, 10));
  grp   = group(p->f, cov.g, cov.n);
  m     = marks_read(p, sub);
  marks_write(p, &m, grp);
  gsec(p, p->sec + 1);
  n = MIN(u16(bases, 0), cov.n);
  for (i = 0; i < n; i++)
    for (j = 0; j < m.nclass; j++)
      base_write(p, cov.g[i], m.grp[j], bases, 2 + ((size_t)m.nclass * i + j) * 2);
  marks_free(&m);
  ids_free(&cov);
}

/* marks on ligatures: only those after the last of the letters a ligature joins */
static void
gpos5(const struct pos *p, struct blob sub)
{
  struct marks m;
  struct ids   cov;
  struct blob  ligas;
  unsigned     i, j, n;
  int          grp;

  if (u16(sub, 0) != 1)
    return;
  cov   = coverage(p->f, blob_at(sub, u16(sub, 4)));
  ligas = blob_at(sub, u16(sub, 10));
  grp   = group(p->f, cov.g, cov.n);
  m     = marks_read(p, sub);
  marks_write(p, &m, grp);
  gsec(p, p->sec + 1);
  n = MIN(u16(ligas, 0), cov.n);
  for (i = 0; i < n; i++) {
    struct blob lig   = blob_at(ligas, u16(ligas, 2 + 2 * i));
    unsigned    parts = u16(lig, 0);

    for (j = 0; parts && j < m.nclass; j++)
      base_write(p, cov.g[i], m.grp[j], lig, 2 + ((size_t)m.nclass * (parts - 1) + j) * 2);
  }
  marks_free(&m);
  ids_free(&cov);
}

/* what surrounds a contextual substitution: groups of glyphs before, at and after it */
struct context {
  int     *grp; /* nb backtrack, nearest first, then ni input, then na lookahead */
  unsigned nb, ni, na;
  unsigned at; /* the input glyph the substitution starts at */
};

static unsigned
context_len(const struct context *c, unsigned len)
{
  if (!c)
    return 0;
  if (len > c->ni - MIN(c->at, c->ni))
    len = c->ni - MIN(c->at, c->ni);
  return c->nb + c->ni + c->na - len;
}

static void
context_before(const struct context *c)
{
  unsigned i;

  if (!c)
    return;
  /* the font lists the backtrack from the glyph backwards, a rule reads forwards */
  for (i = c->nb; i-- > 0;)
    printf(" =@%d", c->grp[i]);
  for (i = 0; i < c->at && i < c->ni; i++)
    printf(" =@%d", c->grp[c->nb + i]);
}

static void
context_after(const struct context *c, unsigned len)
{
  unsigned i;

  if (!c)
    return;
  for (i = c->at + len; i < c->ni; i++)
    printf(" =@%d", c->grp[c->nb + i]);
  for (i = 0; i < c->na; i++)
    printf(" =@%d", c->grp[c->nb + c->ni + i]);
}

/* one glyph for another, in its context */
static void
replace(const struct face *f, const struct context *c, unsigned from, unsigned to)
{
  printf("%u", 2 + context_len(c, 1));
  context_before(c);
  printf(" -%s", gname(f, from));
  printf(" +%s", gname(f, to));
  context_after(c, 1);
  printf("\n");
}

/* single substitution */
static void
gsub1(const struct face *f, struct blob sub, const struct context *c)
{
  unsigned   fmt = u16(sub, 0), i;
  struct ids cov = coverage(f, blob_at(sub, u16(sub, 2)));

  if (fmt == 1) {
    for (i = 0; i < cov.n; i++) {
      unsigned to = (cov.g[i] + u16(sub, 4)) & 0xffff;

      if (to < f->n)
        replace(f, c, cov.g[i], to);
    }
  } else if (fmt == 2) {
    for (i = 0; i < MIN(u16(sub, 4), cov.n); i++)
      replace(f, c, cov.g[i], u16(sub, 6 + 2 * i));
  }
  ids_free(&cov);
}

/* alternate substitution */
static void
gsub3(const struct face *f, struct blob sub, const struct context *c)
{
  struct ids cov;
  unsigned   i, j;

  if (u16(sub, 0) != 1)
    return;
  cov = coverage(f, blob_at(sub, u16(sub, 2)));
  for (i = 0; i < MIN(u16(sub, 4), cov.n); i++) {
    struct blob alt = blob_at(sub, u16(sub, 6 + 2 * i));

    for (j = 0; j < u16(alt, 0); j++)
      replace(f, c, cov.g[i], u16(alt, 2 + 2 * j));
  }
  ids_free(&cov);
}

/* ligature substitution */
static void
gsub4(const struct face *f, struct blob sub, const struct context *c)
{
  struct ids cov;
  unsigned   i, j, k;

  if (u16(sub, 0) != 1)
    return;
  cov = coverage(f, blob_at(sub, u16(sub, 2)));
  for (i = 0; i < MIN(u16(sub, 4), cov.n); i++) {
    struct blob set = blob_at(sub, u16(sub, 6 + 2 * i));

    for (j = 0; j < u16(set, 0); j++) {
      struct blob lig   = blob_at(set, u16(set, 2 + 2 * j));
      unsigned    parts = u16(lig, 2);

      printf("%u", parts + 1 + context_len(c, parts));
      context_before(c);
      printf(" -%s", gname(f, cov.g[i]));
      for (k = 0; k + 1 < parts; k++)
        printf(" -%s", gname(f, u16(lig, 4 + 2 * k)));
      printf(" +%s", gname(f, u16(lig, 0)));
      context_after(c, parts);
      printf("\n");
    }
  }
  ids_free(&cov);
}

/* a subtable of a lookup, following the extension type which holds one further off */
static struct blob
subtable(struct blob lookup, unsigned i, unsigned *type, unsigned extension)
{
  struct blob tab = blob_at(lookup, u16(lookup, 6 + 2 * i));

  *type = u16(lookup, 0);
  if (*type == extension) {
    *type = u16(tab, 2);
    tab   = blob_at(tab, u32(tab, 4));
  }
  return tab;
}

static void
gsub_simple(const struct face *f, struct blob tab, unsigned type, const struct context *c)
{
  if (type == 1)
    gsub1(f, tab, c);
  else if (type == 3)
    gsub3(f, tab, c);
  else if (type == 4)
    gsub4(f, tab, c);
}

/* the lookup i of a table */
static struct blob
lookup_at(struct blob tab, unsigned i)
{
  struct blob list = blob_at(tab, u16(tab, 8));

  if (i >= u16(list, 0))
    damaged();
  return blob_at(list, u16(list, 2 + 2 * i));
}

/* chaining contextual substitution by coverage. only the first substitution of a rule is written */
static void
gsub6(const struct face *f, struct blob sub, struct blob gsub)
{
  struct context c = {0};
  struct blob    lookup;
  unsigned      *count[] = {&c.nb, &c.ni, &c.na};
  unsigned       type, i, k, ngrp = 0;
  size_t         off = 2;

  if (u16(sub, 0) != 3) {
    unsupported("GSUB", 6, u16(sub, 0));
    return;
  }
  for (k = 0; k < LEN(count); k++) {
    *count[k] = u16(sub, off);
    c.grp     = ereallocarray(c.grp, ngrp + *count[k] + 1, sizeof(c.grp[0]));
    for (i = 0; i < *count[k]; i++) {
      struct ids cov = coverage(f, blob_at(sub, u16(sub, off + 2 + 2 * i)));

      c.grp[ngrp++] = group(f, cov.g, cov.n);
      ids_free(&cov);
    }
    off += 2 + 2 * (size_t)*count[k];
  }
  if (u16(sub, off)) {
    c.at   = u16(sub, off + 2);
    lookup = lookup_at(gsub, u16(sub, off + 4));
    for (i = 0; i < u16(lookup, 4); i++) {
      struct blob tab = subtable(lookup, i, &type, 7);

      gsub_simple(f, tab, type, &c);
    }
  }
  free(c.grp);
}

/* of features of scripts and languages: each new one is compared with all before it */
enum { MAX_LOOKUPS = 1 << 14 };

/* a feature of a script, maybe of one language only, and the lookup it applies */
struct lookup {
  char     script[5], lang[5], feat[5];
  unsigned index;
};

static struct {
  struct lookup *v;
  size_t         n, sz;
} lookups;

/* the order the opentype specification applies features in, for each script */
static const struct {
  const char *script, *order;
} scriptorder[] = {
#define EUROPEAN "ccmp,liga,clig,dist,kern,mark,mkmk"
#define INDIC                                                                                      \
  "locl,nukt,akhn,rphf,blwf,half,pstf,vatu,cjct,init,pres,abvs,blws,psts,haln,calt,kern,dist,"     \
  "abvm,"                                                                                          \
  "blwm"
    {"latn", EUROPEAN},
    {"cyrl", EUROPEAN},
    {"grek", EUROPEAN},
    {"armn", EUROPEAN},
    {"geor", EUROPEAN},
    {"runr", EUROPEAN},
    {"ogam", EUROPEAN},
    {"arab", "ccmp,isol,fina,medi,init,rlig,calt,liga,dlig,cswh,mset,curs,kern,mark,mkmk"},
    {"bugi", "locl,ccmp,rlig,liga,clig,calt,kern,dist,mark,mkmk"},
    {"hang", "ccmp,ljmo,vjmo,tjmo"},
    {"hebr", "ccmp,dlig,kern,mark"},
    {"bng2", INDIC},
    {"dev2", INDIC},
    {"gjr2", INDIC},
    {"gur2", INDIC},
    {"knd2", INDIC},
    {"mlym", INDIC},
    {"ory2", INDIC},
    {"tml2", INDIC},
    {"telu", INDIC},
    {"java",
     "locl,pref,abvf,blwf,pstf,pres,abvs,blws,psts,ccmp,rlig,liga,clig,calt,kern,dist,mark,mkmk"},
    {"khmr", "pref,blwf,abvf,pstf,pres,blws,abvs,psts,clig,dist,blwm,abvm,mkmk"},
    {"lao", "ccmp,kern,mark,mkmk"},
    {"mym2", "locl,rphf,pref,blwf,pstf,pres,abvs,blws,psts,kern,dist,mark,mkmk"},
    {"sinh", "locl,ccmp,akhn,rphf,vatu,pstf,pres,abvs,blws,psts,kern,dist,abvm,blwm"},
    {"syrc", "stch,ccmp,isol,fina,fin2,fin3,medi,med2,init,rlig,calt,liga,dlig,kern,mark,mkmk"},
    {"thaa", "kern,mark"},
    {"thai", "ccmp,kern,mark,mkmk"},
    {"tibt", "ccmp,abvs,blws,calt,liga,kern,abvm,blwm,mkmk"},
};

static int
featrank(const char *script, const char *feat)
{
  size_t i;

  for (i = 0; i < LEN(scriptorder); i++) {
    const char *at;

    if (strncmp(script, scriptorder[i].script, strlen(scriptorder[i].script)))
      continue;
    at = strstr(scriptorder[i].order, feat);
    return at ? (int)(at - scriptorder[i].order) : 1000;
  }
  return 1000;
}

static int
lookup_cmp(const void *a, const void *b)
{
  const struct lookup *x = a, *y = b;
  int                  r = strcmp(x->script, y->script);

  if (!r)
    r = featrank(x->script, x->feat) - featrank(x->script, y->feat);
  return r ? r : (x->index > y->index) - (x->index < y->index);
}

static void
tag_read(char tag[5], struct blob b, size_t off)
{
  struct blob s = blob_cut(b, off, 4);

  memcpy(tag, s.p, 4);
  tag[4] = '\0';
}

/* the lookups of one feature, leaving out what the script already applies in every language */
static void
add_feature(struct blob tab, unsigned i, const char *script, const char *lang)
{
  struct blob   list = blob_at(tab, u16(tab, 6)), feat;
  struct lookup l;
  unsigned      k;
  size_t        j;

  if (i >= u16(list, 0))
    damaged();
  strlcpy(l.script, script, sizeof(l.script));
  strlcpy(l.lang, lang, sizeof(l.lang));
  tag_read(l.feat, list, 2 + 6 * i);
  feat = blob_at(list, u16(list, 6 + 6 * i));
  for (k = 0; k < u16(feat, 2); k++) {
    l.index = u16(feat, 4 + 2 * k);
    for (j = 0; j < lookups.n; j++) {
      const struct lookup *o = &lookups.v[j];

      if (o->index == l.index && !o->lang[0] && !strcmp(o->script, l.script)
          && !strcmp(o->feat, l.feat))
        break;
    }
    if (j < lookups.n)
      continue;
    if (lookups.n == lookups.sz) {
      if (lookups.sz >= MAX_LOOKUPS)
        eprintf("the font has more than %d rules of scripts\n", MAX_LOOKUPS);
      lookups.sz = lookups.sz ? lookups.sz * 2 : 64;
      lookups.v  = ereallocarray(lookups.v, lookups.sz, sizeof(lookups.v[0]));
    }
    lookups.v[lookups.n++] = l;
  }
}

/* the features of one language of a script, the one it requires first */
static void
add_lang(struct blob tab, struct blob sys, const char *script, const char *lang)
{
  unsigned required = u16(sys, 2), n = u16(sys, 4), i;

  if (required != 0xffff)
    add_feature(tab, required, script, lang);
  for (i = 0; i < n; i++)
    add_feature(tab, u16(sys, 6 + 2 * i), script, lang);
}

/* the lookups of the scripts and languages that are kept, in the order they apply */
static void
gather(struct blob tab)
{
  struct blob scripts  = blob_at(tab, u16(tab, 4));
  unsigned    nscripts = u16(scripts, 0), i, j;

  lookups.n = 0;
  for (i = 0; i < nscripts; i++) {
    struct blob script;
    char        stag[5], ltag[5];
    unsigned    nlangs, def;

    tag_read(stag, scripts, 2 + 6 * i);
    if (!mkfn_script(stag, nscripts))
      continue;
    script = blob_at(scripts, u16(scripts, 6 + 6 * i));
    def    = u16(script, 0);
    nlangs = u16(script, 2);
    if (def && mkfn_lang("", nlangs + 1))
      add_lang(tab, blob_at(script, def), stag, "");
    for (j = 0; j < nlangs; j++) {
      tag_read(ltag, script, 4 + 6 * j);
      if (mkfn_lang(ltag, nlangs + (def != 0)))
        add_lang(tab, blob_at(script, u16(script, 8 + 6 * j)), stag, ltag);
    }
  }
  if (lookups.n)
    qsort(lookups.v, lookups.n, sizeof(lookups.v[0]), lookup_cmp);
}

static void
write_table(const struct face *f, struct blob tab, int positioning)
{
  size_t   i;
  unsigned j, type;

  gather(tab);
  if (opt.listing)
    return;
  for (i = 0; i < lookups.n; i++) {
    const struct lookup *l      = &lookups.v[i];
    struct blob          lookup = lookup_at(tab, l->index);
    char                 tag[16];
    struct pos           p = {f, tag, (i + 1) * 10, 0};

    p.r2l = !strcmp(l->script, "arab") || !strcmp(l->script, "hebr");
    snprintf(tag, sizeof(tag), "%s:%s%s%s", l->feat, l->script, l->lang[0] ? ":" : "", l->lang);
    printf("gsec %d %s %s\n", p.sec, positioning ? "gpos" : "gsub", tag);
    for (j = 0; j < u16(lookup, 4); j++) {
      struct blob sub = subtable(lookup, j, &type, positioning ? 9 : 7);

      if (!positioning) {
        if (type == 6)
          gsub6(f, sub, tab);
        else if (type == 1 || type == 3 || type == 4)
          gsub_simple(f, sub, type, NULL);
        else
          unsupported("GSUB", type, 0);
      } else if (type == 1) {
        gpos1(&p, sub);
      } else if (type == 2) {
        if (u16(sub, 0) == 1)
          gpos2_pairs(&p, sub);
        else if (u16(sub, 0) == 2)
          gpos2_classes(&p, sub);
      } else if (type == 3) {
        gpos3(&p, sub);
      } else if (type == 4) {
        gpos4(&p, sub);
      } else if (type == 5) {
        gpos5(&p, sub);
      } else {
        unsupported("GPOS", type, 0);
      }
    }
  }
}

void
layout_write(const struct face *f)
{
  struct blob gsub = face_table(f, "GSUB"), gpos = face_table(f, "GPOS");

  if (gsub.p)
    write_table(f, gsub, 0);
  if (gpos.p)
    write_table(f, gpos, 1);
  while (groups.n)
    free(groups.v[--groups.n].g);
}
#endif
