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
/* fonts: the description of a font, and the rules of substitution and positioning in it */
#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "roff.h"

int wcwidth(wchar_t);

int dir_do;

/* a width at the size the font is described at, in the size sz */
#define DEVWID(sz, wid) (((wid) * (sz) + (dev_uwid / 2)) / dev_uwid)

/* what a part of a rule is: matched and replaced, put in its place, or only looked at */
enum { PAT = 1, REP = 2, CON = 4, GRP = 8 };

struct part {
  int   g; /* a glyph, or with GRP a group of them */
  short flg;
  short x, y, xadv, yadv; /* what positioning moves */
};

struct rule {
  struct part *part;
  int          sec; /* the lookup it is of: one rule of each applies to a glyph */
  short        len, feat, scrp, lang;
};

/* a rule which may start at some glyph, with what rules it out without looking at it */
struct cand {
  int   rule;
  int   second; /* the glyph which has to follow, or -1 */
  short feat;
};

struct cands {
  struct cand *v;
  int          n, sz;
};

struct rules {
  struct rule  *v;
  int           n, sz;
  struct cands *at;   /* by the glyph a match starts with */
  int           at_n; /* glyphs there were when the font was read. a terminal gains more */
};

struct font {
  char           name[FNLEN];
  char           fontname[FNLEN];
  char           desc[PATHLEN];
  char           fontpath[PATHLEN];
  int            spacewid;
  int            special;
  int            cs, cs_ps, bd, zoom; /* of .cs, .bd and .fzoom */
  int            s1, n1, s2, n2;      /* of .tkf */
  struct glyph **gl;                  /* glyphs of the font, which stay where they are */
  int            gl_n, gl_sz;
  struct dict   *gl_dict;     /* glyph of an identifier */
  struct dict   *ch_dict;     /* glyph of a character */
  struct dict   *ch_map;      /* characters mapped elsewhere */
  int            byte[128];   /* the glyph of a name of one byte, plus one. 0: not looked up */
  char           mapped[128]; /* of such a name: 0 not looked up, 1 not mapped, 2 mapped */
  char           feat_name[NFEATS][8];
  int            feat_set[NFEATS]; /* the feature is on */
  char           scrp_name[NSCRPS][8];
  int            scrp; /* the script in use, or -1 for any */
  char           lang_name[NLANGS][8];
  int            lang;
  short          liga, rlig, kern, curs; /* the features layout turns on by itself */
  struct rules   gsub, gpos;
  struct iset   *ggrp;     /* the glyphs of a group */
  struct iset   *ggrp_rev; /* the groups of a glyph */
};

static int
font_glyphput(struct font *fn, const char *id, const char *name, int type)
{
  struct glyph *g;

  if (fn->gl_n == fn->gl_sz) {
    fn->gl_sz = fn->gl_sz ? fn->gl_sz * 2 : 256;
    fn->gl    = ereallocarray(fn->gl, fn->gl_sz, sizeof(fn->gl[0]));
  }
  g = ecalloc(1, sizeof(*g));
  snprintf(g->id, sizeof(g->id), "%s", id);
  snprintf(g->name, sizeof(g->name), "%s", name);
  g->type          = type;
  g->font          = fn;
  g->idx           = fn->gl_n;
  fn->gl[fn->gl_n] = g;
  dict_put(fn->gl_dict, g->id, fn->gl_n);
  return fn->gl_n++;
}

/* a terminal shows any character, so its fonts need not list them */
static int
font_cellput(struct font *fn, const char *name)
{
  Rune r;
  int  i, cells;

  if (!dev_cell || !utf8one(name))
    return -1;
  chartorune(&r, name);
  if (r < 0x20)
    return -1;
  cells          = wcwidth((wchar_t)r);
  i              = font_glyphput(fn, name, name, 0);
  fn->gl[i]->wid = dev_cell * (cells < 0 ? 1 : cells);
  dict_put(fn->ch_dict, fn->gl[i]->name, i);
  return i;
}

/* most text is of one byte names, and each is asked about several times as it is set */
static int
one_byte(const char *name)
{
  return name[0] && !name[1] && (unsigned char)name[0] < 128 ? name[0] : 0;
}

struct glyph *
font_find(struct font *fn, char *name)
{
  int c = one_byte(name);
  int i;

  if (c && fn->byte[c])
    return fn->gl[fn->byte[c] - 1];
  i = dict_get(fn->ch_map, name);
  if (i == -1) { /* -2 has been unmapped */
    i = dict_get(fn->ch_dict, name);
    if (i < 0)
      i = font_cellput(fn, name);
  }
  if (c && i >= 0)
    fn->byte[c] = i + 1;
  return i >= 0 ? fn->gl[i] : NULL;
}

/* the number of the glyph with this identifier, or -1 */
static int
font_id(struct font *fn, const char *id)
{
  char key[IDLEN];

  snprintf(key, sizeof(key), "%s", id);
  return dict_get(fn->gl_dict, key);
}

struct glyph *
font_glyph(struct font *fn, char *id)
{
  int i = font_id(fn, id);

  return i >= 0 ? fn->gl[i] : NULL;
}

struct glyph *
font_code(struct font *fn, int code)
{
  int i;

  for (i = 0; i < fn->gl_n; i++)
    if (fn->gl[i]->pos == code)
      return fn->gl[i];
  return NULL;
}

/* map a character to the glyph with this identifier, or take the mapping away with NULL */
int
font_map(struct font *fn, char *name, char *id)
{
  int g = -1;

  if (id)
    g = font_id(fn, id) >= 0 ? font_id(fn, id) : -2;
  dict_put(fn->ch_map, name, g);
  memset(fn->byte, 0, sizeof(fn->byte));
  memset(fn->mapped, 0, sizeof(fn->mapped));
  return 0;
}

int
font_mapped(struct font *fn, char *name)
{
  int c = one_byte(name);

  if (!c)
    return dict_get(fn->ch_map, name) != -1;
  if (!fn->mapped[c])
    fn->mapped[c] = dict_get(fn->ch_map, name) != -1 ? 2 : 1;
  return fn->mapped[c] == 2;
}

/* the number of a name in a table of them, adding it. -1 when the table is full */
static int
intern(char (*names)[8], int max, const char *name)
{
  char key[8];
  int  i;

  snprintf(key, sizeof(key), "%s", name);
  for (i = 0; i < max && names[i][0]; i++)
    if (!strcmp(key, names[i]))
      return i;
  if (i == max)
    return -1;
  memcpy(names[i], key, sizeof(key));
  return i;
}

/* layout */

static int
part_matches(struct font *fn, const struct part *p, int g)
{
  return p->flg & GRP ? iset_has(fn->ggrp_rev, g, p->g) : p->g == g;
}

/* whether the rule matches at src, with before holding the nbefore glyphs which precede it */
static int
rule_matches(
    struct font *fn, const struct rule *r, const int *src, int slen, const int *before, int nbefore
)
{
  const struct part *p = r->part;
  int                ncon, j, s = 0;

  if (fn->scrp >= 0 && fn->scrp != r->scrp)
    return 0;
  if (r->lang >= 0 && fn->lang != r->lang)
    return 0;
  /* the parts which come first and are only looked at, are looked for behind */
  for (ncon = 0; ncon < r->len && p[ncon].flg & CON; ncon++)
    ;
  if (nbefore < ncon)
    return 0;
  for (j = ncon; j < r->len; j++) {
    if (p[j].flg & REP)
      continue;
    if (s >= slen || !part_matches(fn, &p[j], src[s]))
      return 0;
    s++;
  }
  for (j = 0; j < ncon; j++)
    if (!part_matches(fn, &p[j], before[j - ncon]))
      return 0;
  return 1;
}

/* the rules which may start at a glyph */
static const struct cands *
cands_of(const struct rules *set, int g)
{
  static const struct cands none;

  return g < set->at_n ? &set->at[g] : &none;
}

/* the first candidate of a glyph whose rule is numbered from or later */
static int
cand_from(const struct cands *c, int from)
{
  int l = 0, h = c->n;

  while (l < h) {
    int m = (l + h) / 2;

    if (c->v[m].rule < from)
      l = m + 1;
    else
      h = m;
  }
  return l;
}

static int
cand_may(const struct font *fn, const struct cand *c, const int *src, int slen)
{
  return fn->feat_set[c->feat] && (c->second < 0 || (slen > 1 && src[1] == c->second));
}

/* the earliest substitution rule from the one numbered from which matches anywhere, or -1 */
static int
first_gsub(struct font *fn, int from, const int *src, int slen)
{
  int best = fn->gsub.n;
  int i, k;

  for (i = 0; i < slen; i++) {
    const struct cands *c = cands_of(&fn->gsub, src[i]);

    for (k = cand_from(c, from); k < c->n && c->v[k].rule < best; k++)
      if (cand_may(fn, &c->v[k], src + i, slen - i)
          && rule_matches(fn, &fn->gsub.v[c->v[k].rule], src + i, slen - i, src + i, i))
        best = c->v[k].rule;
  }
  return best < fn->gsub.n ? best : -1;
}

/* apply a rule wherever it matches. smap says which glyph of the word each one stands for */
static int
gsub_apply(struct font *fn, const struct rule *r, int *src, int slen, int *smap)
{
  int dst[WORDLEN], dmap[WORDLEN];
  int npat = 0, nrep = 0, dlen = 0;
  int i, j;

  for (j = 0; j < r->len; j++) {
    npat += !!(r->part[j].flg & PAT);
    nrep += !!(r->part[j].flg & REP);
  }
  for (i = 0; i < slen;) {
    /* a rule which would make the word longer than a word can be is left alone */
    if (dlen + nrep + (slen - i - npat) <= WORDLEN
        && rule_matches(fn, r, src + i, slen - i, dst + dlen, dlen)) {
      for (j = 0; j < r->len; j++)
        if (r->part[j].flg & REP) {
          dmap[dlen]  = smap[i];
          dst[dlen++] = r->part[j].g;
        }
      i += npat;
    } else {
      dmap[dlen]  = smap[i];
      dst[dlen++] = src[i++];
    }
  }
  memcpy(src, dst, dlen * sizeof(dst[0]));
  memcpy(smap, dmap, dlen * sizeof(dmap[0]));
  return dlen;
}

/* the rules apply in the order the font lists them, each over the whole word */
static int
perform_gsub(struct font *fn, int *src, int slen, int *smap)
{
  int r = 0;

  if (!fn->gsub.n)
    return slen;
  while ((r = first_gsub(fn, r, src, slen)) >= 0)
    slen = gsub_apply(fn, &fn->gsub.v[r++], src, slen, smap);
  return slen;
}

static void
perform_gpos(struct font *fn, const int *src, int slen, int *x, int *y, int *xadv, int *yadv)
{
  int curs     = dir_do ? fn->curs : -1;
  int curs_beg = -1, curs_dif = 0;
  int i, j, k;

  if (!fn->gpos.n)
    return;
  for (i = 0; i < slen; i++) {
    const struct cands *c       = cands_of(&fn->gpos, src[i]);
    int                 lastsec = -1, joined = 0;

    for (k = 0; k < c->n; k++) {
      const struct rule *r;

      if (!cand_may(fn, &c->v[k], src + i, slen - i))
        continue;
      r = &fn->gpos.v[c->v[k].rule];
      if ((r->sec > 0 && r->sec <= lastsec) || !rule_matches(fn, r, src + i, slen - i, src + i, i))
        continue;
      lastsec = r->sec;
      for (j = 0; j < r->len; j++) {
        x[i + j] += r->part[j].x;
        y[i + j] += r->part[j].y;
        xadv[i + j] += r->part[j].xadv;
        yadv[i + j] += r->part[j].yadv;
      }
      if (r->feat == curs) {
        joined = 1;
        if (curs_beg < 0)
          curs_beg = i;
        for (j = 0; j < r->len; j++)
          curs_dif += r->part[j].yadv;
      }
    }
    /* a cursive run ends: what it climbed is given back at its start */
    if (curs_beg >= 0 && !joined) {
      yadv[curs_beg] -= curs_dif;
      curs_beg = -1;
      curs_dif = 0;
    }
  }
  if (curs_beg >= 0)
    yadv[curs_beg] -= curs_dif;
}

int
font_layout(
    struct font   *fn,
    struct glyph **gsrc,
    int            nsrc,
    int            sz,
    struct glyph **gdst,
    int           *dmap,
    int           *x,
    int           *y,
    int           *xadv,
    int           *yadv,
    int            lg,
    int            kn
)
{
  int dst[WORDLEN];
  int liga = fn->feat_set[fn->liga], rlig = fn->feat_set[fn->rlig], kern = fn->feat_set[fn->kern];
  int n, i;

  (void)sz;
  for (i = 0; i < nsrc; i++) {
    dst[i]  = gsrc[i]->idx;
    dmap[i] = i;
  }
  if (lg)
    fn->feat_set[fn->liga] = fn->feat_set[fn->rlig] = 1;
  if (kn)
    fn->feat_set[fn->kern] = 1;
  n = perform_gsub(fn, dst, nsrc, dmap);
  memset(x, 0, n * sizeof(x[0]));
  memset(y, 0, n * sizeof(y[0]));
  memset(xadv, 0, n * sizeof(xadv[0]));
  memset(yadv, 0, n * sizeof(yadv[0]));
  perform_gpos(fn, dst, n, x, y, xadv, yadv);
  fn->feat_set[fn->liga] = liga;
  fn->feat_set[fn->rlig] = rlig;
  fn->feat_set[fn->kern] = kern;
  for (i = 0; i < n; i++)
    gdst[i] = fn->gl[dst[i]];
  return n;
}

/* the reading of a description */

struct reader {
  struct font *fn;
  long         line;
  char        *s;    /* what is left of the line */
  int          bad;  /* the description cannot be used */
  int          gpos; /* the rules which follow are of positioning */
  int          sec, feat, scrp, lang;
  int          last;    /* the glyph a second name goes to */
  int          charset; /* the lines which follow are characters */
  char (*ligs)[GNLEN];
  size_t nligs, ligsz;
};

static void
damaged(struct reader *r, const char *what)
{
  if (!r->bad)
    weprintf("%s:%ld: %s\n", r->fn->desc, r->line, what);
  r->bad = 1;
}

static char *
word(struct reader *r)
{
  char *s;

  while (isspace((unsigned char)*r->s))
    r->s++;
  if (!*r->s)
    return NULL;
  s = r->s;
  while (*r->s && !isspace((unsigned char)*r->s))
    r->s++;
  if (*r->s)
    *r->s++ = '\0';
  return s;
}

/* the next word, which has to be there */
static const char *
field(struct reader *r)
{
  const char *s = word(r);

  if (s)
    return s;
  damaged(r, "the line ends too soon");
  return "";
}

static int
number(struct reader *r, const char *s)
{
  char *end;
  long  v = strtol(s, &end, 10);

  if (end == s || *end || v < INT_MIN / 2 || v > INT_MAX / 2) {
    damaged(r, "a number is expected");
    return 0;
  }
  return v;
}

static void
read_char(struct reader *r, const char *name)
{
  struct font  *fn = r->fn;
  struct glyph *g;
  const char   *metrics = field(r), *pos;
  char          made[GNLEN], cut[GNLEN];
  int           type;

  if (!strcmp(name, "---")) {
    snprintf(made, sizeof(made), "c%04d", fn->gl_n);
    name = made;
  }
  snprintf(cut, sizeof(cut), "%s", name);
  if (!strcmp(metrics, "\"")) { /* another name of the glyph before */
    if (r->last < 0)
      damaged(r, "no character comes before this one");
    else
      dict_put(fn->ch_map, cut, r->last);
    return;
  }
  type    = number(r, field(r));
  r->last = font_glyphput(fn, field(r), cut, type);
  g       = fn->gl[r->last];
  if (sscanf(metrics, "%hd,%hd,%hd,%hd,%hd", &g->wid, &g->llx, &g->lly, &g->urx, &g->ury) < 1)
    damaged(r, "a width is expected");
  if ((pos = word(r)))
    g->pos = atoi(pos);
  dict_put(fn->ch_dict, cut, r->last);
}

static struct rule *
rule_new(struct rules *set, int len)
{
  struct rule *rule;

  if (set->n == set->sz) {
    set->sz = set->sz ? set->sz * 2 : 256;
    set->v  = ereallocarray(set->v, set->sz, sizeof(set->v[0]));
  }
  rule  = &set->v[set->n++];
  *rule = (struct rule){.part = ecalloc(len, sizeof(rule->part[0])), .len = len};
  return rule;
}

static void
rule_drop(struct rules *set)
{
  free(set->v[--set->n].part);
}

/* the glyph or group a part of a rule names. 0 when the font has no such glyph */
static int
read_part(struct reader *r, struct part *p, const char *s)
{
  struct font *fn = r->fn;

  if (s[0] == '@') {
    p->g = number(r, s + 1);
    if (iset_len(fn->ggrp, p->g) == 1)
      p->g = iset_get(fn->ggrp, p->g)[0];
    else
      p->flg |= GRP;
    return p->g >= 0;
  }
  if (isdigit((unsigned char)s[0])) {
    p->g = number(r, s);
    if (p->g >= fn->gl_n)
      damaged(r, "the font has not that many glyphs");
  } else {
    p->g = font_id(fn, s);
  }
  return p->g >= 0 && p->g < fn->gl_n;
}

/* the feature, script and language of the rules which follow: feat[:script[:language]] */
static void
read_feat(struct reader *r, char *tag)
{
  char *scrp = strchr(tag, ':'), *lang = NULL;

  if (scrp) {
    *scrp++ = '\0';
    if ((lang = strchr(scrp, ':')))
      *lang++ = '\0';
  }
  r->feat = intern(r->fn->feat_name, NFEATS, tag);
  r->scrp = scrp ? intern(r->fn->scrp_name, NSCRPS, scrp) : -1;
  r->lang = lang ? intern(r->fn->lang_name, NLANGS, lang) : -1;
  if (r->feat < 0 || (scrp && r->scrp < 0) || (lang && r->lang < 0)) {
    damaged(r, "too many features, scripts or languages");
    r->feat = 0;
  }
}

/* a rule of len parts. one which names a glyph the font lacks can never apply */
static void
read_rule(struct reader *r, int gpos, int len)
{
  struct rules *set = gpos ? &r->fn->gpos : &r->fn->gsub;
  struct rule  *rule;
  int           i, known = 1, pats = 0;

  if (len < 1 || len > WORDLEN) {
    damaged(r, "a rule of no possible length");
    return;
  }
  rule       = rule_new(set, len);
  rule->sec  = r->sec;
  rule->feat = r->feat;
  rule->scrp = r->scrp;
  rule->lang = r->lang;
  for (i = 0; i < len && !r->bad; i++) {
    struct part *p = &rule->part[i];
    char        *s = word(r), *move;

    if (!s) {
      damaged(r, "the rule ends too soon");
      break;
    }
    if (gpos) {
      if ((move = strchr(s, ':')))
        *move++ = '\0';
      p->flg = PAT;
      known &= read_part(r, p, s);
      if (move)
        sscanf(move, "%hd%hd%hd%hd", &p->x, &p->y, &p->xadv, &p->yadv);
    } else {
      p->flg = *s == '-' ? PAT : *s == '=' ? CON : *s == '+' ? REP : 0;
      if (!p->flg)
        damaged(r, "a part of a substitution starts with -, = or +");
      else
        known &= read_part(r, p, s + 1);
    }
    pats += !!(p->flg & PAT);
  }
  if (!pats && !r->bad)
    damaged(r, "a rule which matches nothing");
  if (!known || r->bad)
    rule_drop(set);
}

static void
read_gsec(struct reader *r, const char *unused)
{
  const char *s = field(r);
  char       *kind, *tag;

  (void)unused;
  r->sec = number(r, s);
  if ((kind = word(r))) {
    r->gpos = !strcmp(kind, "gpos");
    if ((tag = word(r)))
      read_feat(r, tag);
  }
}

static void
read_named_rule(struct reader *r, const char *kind)
{
  char *tag = word(r);

  if (!tag) {
    damaged(r, "the line ends too soon");
    return;
  }
  read_feat(r, tag);
  read_rule(r, !strcmp(kind, "gpos"), number(r, field(r)));
}

static void
read_ggrp(struct reader *r, const char *unused)
{
  struct font *fn = r->fn;
  int          id = number(r, field(r));
  int          n  = number(r, field(r));
  int          i;

  (void)unused;
  if (id < 0 || id >= 1 << 20) {
    damaged(r, "a group of no possible number");
    return;
  }
  for (i = 0; i < n && !r->bad; i++) {
    struct part p = {0};
    const char *s = field(r);

    if (*s && *s != '@' && read_part(r, &p, s)) {
      iset_put(fn->ggrp, id, p.g);
      iset_put(fn->ggrp_rev, p.g, id);
    }
  }
}

static void
read_kern(struct reader *r, const char *unused)
{
  struct rule *rule;
  int          g1 = font_id(r->fn, field(r));
  int          g2 = font_id(r->fn, field(r));
  int          v  = number(r, field(r));

  (void)unused;
  if (g1 < 0 || g2 < 0)
    return;
  rule          = rule_new(&r->fn->gpos, 2);
  rule->feat    = r->fn->kern;
  rule->scrp    = -1;
  rule->lang    = -1;
  rule->part[0] = (struct part){.g = g1, .flg = PAT, .xadv = v};
  rule->part[1] = (struct part){.g = g2, .flg = PAT};
}

/* the ligatures are made into rules once every glyph is known */
static void
read_ligatures(struct reader *r, const char *unused)
{
  const char *s;

  (void)unused;
  while ((s = word(r)) && strcmp(s, "0")) {
    if (r->nligs == r->ligsz) {
      r->ligsz = r->ligsz ? r->ligsz * 2 : 32;
      r->ligs  = ereallocarray(r->ligs, r->ligsz, sizeof(r->ligs[0]));
    }
    snprintf(r->ligs[r->nligs++], sizeof(r->ligs[0]), "%s", s);
  }
}

static void
add_ligature(struct font *fn, char *lig)
{
  char          c[GNLEN];
  int           g[GNLEN];
  struct rule  *rule;
  struct glyph *out = font_find(fn, lig), *in;
  char         *s   = lig;
  int           j, n = 0;

  if (!out)
    return;
  while (utf8read(&s, c) > 0) {
    if (!(in = font_find(fn, c)))
      return;
    g[n++] = in->idx;
  }
  if (!n)
    return;
  rule       = rule_new(&fn->gsub, n + 1);
  rule->feat = fn->liga;
  rule->scrp = -1;
  rule->lang = -1;
  for (j = 0; j < n; j++)
    rule->part[j] = (struct part){.g = g[j], .flg = PAT};
  rule->part[n] = (struct part){.g = out->idx, .flg = REP};
}

static void
read_text(struct reader *r, const char *key)
{
  struct font *fn = r->fn;
  char        *s  = word(r);

  if (!s)
    return;
  if (!strcmp(key, "spacewidth"))
    fn->spacewid = number(r, s);
  else
    snprintf(!strcmp(key, "name") ? fn->name : fn->fontname, FNLEN, "%s", s);
}

static void
read_fontpath(struct reader *r, const char *unused)
{
  size_t n;

  (void)unused;
  while (isspace((unsigned char)*r->s))
    r->s++;
  n = strcspn(r->s, "\n");
  snprintf(r->fn->fontpath, sizeof(r->fn->fontpath), "%.*s", (int)n, r->s);
}

static void
read_special(struct reader *r, const char *unused)
{
  (void)unused;
  r->fn->special = 1;
}

static void
read_charset(struct reader *r, const char *unused)
{
  (void)unused;
  r->charset = 1;
}

static void
read_named_char(struct reader *r, const char *unused)
{
  const char *name = word(r);

  (void)unused;
  if (name)
    read_char(r, name);
}

static void
read_line(struct reader *r)
{
  static const struct {
    const char *key;
    void (*read)(struct reader *, const char *key);
  } lines[] = {
      {"char", read_named_char},
      {"kern", read_kern},
      {"ligatures", read_ligatures},
      {"gsec", read_gsec},
      {"gsub", read_named_rule},
      {"gpos", read_named_rule},
      {"ggrp", read_ggrp},
      {"spacewidth", read_text},
      {"name", read_text},
      {"fontname", read_text},
      {"fontpath", read_fontpath},
      {"special", read_special},
      {"charset", read_charset},
  };
  const char *key = word(r);
  size_t      i;

  if (!key)
    return;
  if (r->charset) {
    read_char(r, key);
    return;
  }
  /* a rule without its feature is of the section it is in */
  if (isdigit((unsigned char)key[0])) {
    read_rule(r, r->gpos, number(r, key));
    return;
  }
  /* comments, and what other descriptions say which is of no use here, are passed over */
  for (i = 0; i < LEN(lines); i++)
    if (!strcmp(key, lines[i].key)) {
      lines[i].read(r, key);
      return;
    }
}

static void
cand_add(struct cands *c, struct cand cand)
{
  /* a group may list a glyph twice */
  if (c->n && c->v[c->n - 1].rule == cand.rule)
    return;
  if (c->n == c->sz) {
    c->sz = c->sz ? c->sz * 2 : 4;
    c->v  = ereallocarray(c->v, c->sz, sizeof(c->v[0]));
  }
  c->v[c->n++] = cand;
}

/* list each rule under the glyphs a match of it may start with */
static void
rules_index(struct font *fn, struct rules *set)
{
  int i, j;

  set->at_n = fn->gl_n;
  set->at   = ecalloc(fn->gl_n ? fn->gl_n : 1, sizeof(set->at[0]));
  for (i = 0; i < set->n; i++) {
    const struct rule *r      = &set->v[i];
    const struct part *seq[2] = {NULL, NULL};
    struct cand        cand   = {.rule = i, .second = -1, .feat = r->feat};
    const int         *g;
    int                n = 0;

    for (j = 0; j < r->len && r->part[j].flg & CON; j++)
      ;
    for (; j < r->len && n < 2; j++)
      if (!(r->part[j].flg & REP))
        seq[n++] = &r->part[j];
    if (!seq[0])
      continue;
    if (seq[1] && !(seq[1]->flg & GRP))
      cand.second = seq[1]->g;
    if (!(seq[0]->flg & GRP)) {
      cand_add(&set->at[seq[0]->g], cand);
      continue;
    }
    for (g = iset_get(fn->ggrp, seq[0]->g); g && *g >= 0; g++)
      cand_add(&set->at[*g], cand);
  }
}

static void
rules_free(struct rules *set)
{
  int i;

  for (i = 0; i < set->n; i++)
    free(set->v[i].part);
  for (i = 0; i < set->at_n; i++)
    free(set->at[i].v);
  free(set->at);
  free(set->v);
}

struct font *
font_open(const char *path)
{
  struct reader r = {.scrp = -1, .lang = -1, .last = -1};
  struct font  *fn;
  FILE         *in;
  char         *line = NULL;
  size_t        sz   = 0, i;

  if (!(in = fopen(path, "r")))
    return NULL;
  r.fn = fn = ecalloc(1, sizeof(*fn));
  snprintf(fn->desc, sizeof(fn->desc), "%s", path);
  fn->gl_dict  = dict_make(1);
  fn->ch_dict  = dict_make(1);
  fn->ch_map   = dict_make(1);
  fn->ggrp     = iset_make();
  fn->ggrp_rev = iset_make();
  fn->liga     = intern(fn->feat_name, NFEATS, "liga");
  fn->rlig     = intern(fn->feat_name, NFEATS, "rlig");
  fn->kern     = intern(fn->feat_name, NFEATS, "kern");
  fn->curs     = intern(fn->feat_name, NFEATS, "curs");
  r.feat       = fn->liga;
  while (!r.bad && getline(&line, &sz, in) >= 0) {
    r.line++;
    r.s = line;
    read_line(&r);
  }
  if (ferror(in))
    damaged(&r, "it cannot be read");
  fclose(in);
  free(line);
  for (i = 0; i < r.nligs; i++)
    add_ligature(fn, r.ligs[i]);
  free(r.ligs);
  rules_index(fn, &fn->gsub);
  rules_index(fn, &fn->gpos);
  fn->scrp = -1;
  fn->lang = -1;
  if (r.bad) {
    font_close(fn);
    return NULL;
  }
  return fn;
}

void
font_close(struct font *fn)
{
  int i;

  rules_free(&fn->gsub);
  rules_free(&fn->gpos);
  dict_free(fn->gl_dict);
  dict_free(fn->ch_dict);
  dict_free(fn->ch_map);
  iset_free(fn->ggrp);
  iset_free(fn->ggrp_rev);
  for (i = 0; i < fn->gl_n; i++)
    free(fn->gl[i]);
  free(fn->gl);
  free(fn);
}

int
font_special(struct font *fn)
{
  return fn->special;
}

/* return width w for the given font and size */
int
font_wid(struct font *fn, int sz, int w)
{
  if (dev_cell) /* a cell is one size */
    return w;
  sz = font_zoom(fn, sz);
  return w >= 0 ? DEVWID(sz, w) : -DEVWID(sz, -w);
}

/* return track kerning width for the given size */
static int
font_twid(struct font *fn, int sz)
{
  if (fn->s1 >= 0 && sz <= fn->s1)
    return fn->n1 * SC_PT;
  if (fn->s2 >= 0 && sz >= fn->s2)
    return fn->n2 * SC_PT;
  if (sz > fn->s1 && sz < fn->s2)
    return ((fn->s2 - sz) * fn->n1 + (sz - fn->s1) * fn->n2) * (long)SC_PT / (fn->s2 - fn->s1);
  return 0;
}

/* glyph width, where cfn is the current font and fn is glyph's font */
int
font_gwid(struct font *fn, struct font *cfn, int sz, int w)
{
  struct font *xfn = cfn ? cfn : fn;
  if (dev_cell)
    return w;
  if (xfn->cs)
    return xfn->cs * (font_zoom(fn, xfn->cs_ps ? xfn->cs_ps : sz) * SC_IN / 72) / 36;
  return font_wid(fn, sz, w) + (cfn ? font_twid(fn, sz) : 0)
         + (font_getbd(xfn) ? font_getbd(xfn) - 1 : 0);
}

/* space width for the give word space or sentence space */
int
font_swid(struct font *fn, int sz, int ss)
{
  return font_gwid(fn, NULL, sz, (fn->spacewid * ss + 6) / 12);
}

int
font_getcs(struct font *fn)
{
  return fn->cs;
}

void
font_setcs(struct font *fn, int cs, int ps)
{
  fn->cs    = cs;
  fn->cs_ps = ps;
}

int
font_getbd(struct font *fn)
{
  return fn->bd;
}

void
font_setbd(struct font *fn, int bd)
{
  fn->bd = bd;
}

void
font_track(struct font *fn, int s1, int n1, int s2, int n2)
{
  fn->s1 = s1;
  fn->n1 = n1;
  fn->s2 = s2;
  fn->n2 = n2;
}

int
font_zoom(struct font *fn, int sz)
{
  return fn->zoom ? (sz * fn->zoom + 500) / 1000 : sz;
}

void
font_setzoom(struct font *fn, int zoom)
{
  fn->zoom = zoom;
}

/* whether a feature is on, which it then is or is not as val says */
int
font_feat(struct font *fn, char *name, int val)
{
  int i   = intern(fn->feat_name, NFEATS, name);
  int old = i >= 0 ? fn->feat_set[i] : 0;

  if (i >= 0)
    fn->feat_set[i] = val != 0;
  return old;
}

void
font_scrp(struct font *fn, char *name)
{
  fn->scrp = name ? intern(fn->scrp_name, NSCRPS, name) : -1;
}

void
font_lang(struct font *fn, char *name)
{
  fn->lang = name ? intern(fn->lang_name, NLANGS, name) : -1;
}

char *
font_name(struct font *fn)
{
  return fn->fontname[0] ? fn->fontname : fn->name;
}

char *
font_path(struct font *fn)
{
  return fn->fontpath;
}

char *
font_desc(struct font *fn)
{
  return fn->desc;
}

int
font_glnum(struct font *fn, struct glyph *g)
{
  (void)fn;
  return g->idx;
}

struct glyph *
font_glget(struct font *fn, int id)
{
  return id >= 0 && id < fn->gl_n ? fn->gl[id] : NULL;
}
