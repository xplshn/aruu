/* truetype and opentype fonts, and collections of them */
#include <stdlib.h>
#include <string.h>

#include "mkfn.h"
#include "names.h"
#include "util.h"

#if FEATURE_MKFN_OPENTYPE
struct blob
face_table(const struct face *f, const char *tag)
{
  unsigned n = u16(f->dir, 4), i;

  for (i = 0; i < n; i++) {
    struct blob rec = blob_cut(f->dir, 12 + i * 16, 16);

    /* to the end of the file: fonts are seen which say a table is shorter than it is */
    if (!memcmp(rec.p, tag, 4))
      return blob_at(f->file, u32(rec, 8));
  }
  return (struct blob){NULL, 0};
}

static struct blob
required(const struct face *f, const char *tag)
{
  struct blob t = face_table(f, tag);

  if (!t.p)
    eprintf("the font has no %s table\n", tag);
  return t;
}

struct fglyph *
face_glyph(const struct face *f, unsigned id)
{
  if (id >= f->n)
    damaged();
  return &f->g[id];
}

int
face_units(const struct face *f, int w)
{
  return mkfn_units((w < 0 ? w * 1000 - f->upm / 2 : w * 1000 + f->upm / 2) / f->upm);
}

/* the postscript name: the macintosh record, or the windows one, whose utf-16 is ascii here */
static void
read_name(struct face *f)
{
  struct blob tab = face_table(f, "name"), str;
  unsigned    n, i, j;
  int         mac = 0;

  if (!tab.p)
    return;
  n   = u16(tab, 2);
  str = blob_at(tab, u16(tab, 4));
  for (i = 0; i < n && !mac; i++) {
    struct blob rec = blob_cut(tab, 6 + 12 * i, 12);
    unsigned    pid = u16(rec, 0), eid = u16(rec, 2), lang = u16(rec, 4), nid = u16(rec, 6);
    unsigned    step = pid == 3 && eid == 1 && lang == 0x409 ? 2 : 1;
    struct blob s;

    mac = pid == 1 && eid == 0 && lang == 0;
    if (nid != 6 || (!mac && step != 2)) {
      mac = 0;
      continue;
    }
    s = blob_cut(str, u16(rec, 10), u16(rec, 8));
    for (j = 0; j + step <= s.len && j / step + 1 < sizeof(f->name); j += step)
      f->name[j / step] = s.p[j + step - 1];
    f->name[j / step] = '\0';
  }
}

/* the code points of the glyphs, from the windows table of the basic plane */
static void
read_cmap4(struct face *f, struct blob sub)
{
  unsigned nsegs   = u16(sub, 6) / 2, i;
  size_t   ends    = 14;
  size_t   begs    = ends + 2 * nsegs + 2;
  size_t   deltas  = begs + 2 * nsegs;
  size_t   offsets = deltas + 2 * nsegs;

  for (i = 0; i < nsegs; i++) {
    unsigned beg = u16(sub, begs + 2 * i), end = u16(sub, ends + 2 * i);
    unsigned delta = u16(sub, deltas + 2 * i), offset = u16(sub, offsets + 2 * i);
    unsigned c;

    for (c = beg; c <= end; c++) {
      unsigned g = c;

      if (offset)
        g = u16(sub, offsets + 2 * i + offset + (c - beg) * 2);
      if (!offset || g)
        g = (g + delta) & 0xffff;
      if (g && g < f->n)
        f->g[g].code = c;
    }
  }
}

static void
read_cmap(struct face *f)
{
  struct blob cmap = face_table(f, "cmap");
  unsigned    n, i;

  if (!cmap.p)
    return;
  n = u16(cmap, 2);
  for (i = 0; i < n; i++) {
    struct blob rec = blob_cut(cmap, 4 + i * 8, 8);
    struct blob sub = blob_at(cmap, u32(rec, 4));

    if (u16(rec, 0) == 3 && u16(rec, 2) == 1 && u16(sub, 0) == 4)
      read_cmap4(f, sub);
  }
}

/* the names version 2 of the post table gives: standard ones by number, the rest in order */
static void
read_post(struct face *f)
{
  struct blob post = face_table(f, "post"), index, names;
  unsigned    n, i, nstr = 0;
  size_t     *str = NULL, off;

  if (!post.p || u32(post, 0) != 0x20000)
    return;
  n     = u16(post, 32);
  index = blob_cut(post, 34, 2 * (size_t)n);
  names = blob_at(post, 34 + 2 * (size_t)n);
  for (i = 0; i < n; i++) {
    unsigned idx = u16(index, 2 * i);

    if (idx >= LEN(macset) && idx - LEN(macset) >= nstr)
      nstr = idx - LEN(macset) + 1;
  }
  str = ereallocarray(NULL, nstr + 1, sizeof(str[0]));
  for (i = 0, off = 0; i < nstr; i++) {
    str[i] = off;
    off += 1 + u8(names, off);
  }
  for (i = 0; i < n && i < f->n; i++) {
    unsigned idx = u16(index, 2 * i);

    if (idx < LEN(macset)) {
      strlcpy(f->g[i].name, macset[idx], PSLEN);
    } else {
      size_t      at  = str[idx - LEN(macset)];
      struct blob s   = blob_cut(names, at + 1, u8(names, at));
      size_t      len = MIN(s.len, PSLEN - 1);

      memcpy(f->g[i].name, s.p, len);
      f->g[i].name[len] = '\0';
    }
  }
  free(str);
}

static void
read_glyf(struct face *f)
{
  struct blob glyf = face_table(f, "glyf"), loca;
  unsigned    i, j;
  int         wide;

  if (!glyf.p)
    return;
  loca = required(f, "loca");
  wide = u16(required(f, "head"), 50);
  for (i = 0; i < f->n; i++) {
    size_t beg = wide ? u32(loca, 4 * i) : u16(loca, 2 * i) * 2ul;
    size_t end = wide ? u32(loca, 4 * (i + 1)) : u16(loca, 2 * (i + 1)) * 2ul;

    if (beg < end)
      for (j = 0; j < 4; j++)
        f->g[i].bbox[j] = s16(glyf, beg + 2 + 2 * j);
  }
}

/* the glyphs past the last width take it */
static void
read_hmtx(struct face *f)
{
  struct blob hmtx = required(f, "hmtx");
  unsigned    n    = u16(required(f, "hhea"), 34), i;

  if (!n)
    damaged();
  for (i = 0; i < f->n; i++)
    f->g[i].wid = u16(hmtx, 4 * MIN(i, n - 1));
}

/* the kerning of the old kern table: the horizontal subtables of pairs */
static void
write_kern(const struct face *f)
{
  struct blob kern = face_table(f, "kern");
  unsigned    n, i, j;
  size_t      off = 4;

  if (!kern.p)
    return;
  n = u16(kern, 2);
  for (i = 0; i < n; i++) {
    struct blob tab = blob_at(kern, off);
    unsigned    cov = u16(tab, 4);

    off += u16(tab, 2);
    if (cov >> 8 || !(cov & 1))
      continue;
    for (j = 0; j < u16(tab, 6); j++)
      chars_kern(
          face_glyph(f, u16(tab, 14 + 6 * j))->name,
          face_glyph(f, u16(tab, 16 + 6 * j))->name,
          face_units(f, s16(tab, 18 + 6 * j))
      );
  }
}

/* the font whose offset table is at off, when it is one that is wanted */
static void
read_face(struct blob file, size_t off)
{
  struct face   f = {.file = file, .dir = blob_at(file, off)};
  struct blob   cff;
  unsigned long version = u32(f.dir, 0);
  unsigned      i;
  int           j;

  if (version != 0x00010000 && version != 0x4f54544f)
    eprintf("not a truetype or opentype font\n");
  f.upm = u16(required(&f, "head"), 18);
  if (!f.upm)
    damaged();
  read_name(&f);
  cff = face_table(&f, "CFF ");
  if (cff.p && !f.name[0])
    cff_name(cff, f.name, sizeof(f.name));
  if (!mkfn_font(f.name))
    return;
  f.n = u16(required(&f, "maxp"), 4);
  f.g = ecalloc(f.n ? f.n : 1, sizeof(f.g[0]));
  read_cmap(&f);
  read_post(&f);
  read_glyf(&f);
  if (cff.p)
    cff_glyphs(&f, cff);
  read_hmtx(&f);
  for (i = 0; i < f.n; i++) {
    struct fglyph *g = &f.g[i];
    int            bbox[4];

    if (!g->name[0])
      snprintf(g->name, PSLEN, g->code ? "uni%04lX" : "gl%05lX", g->code ? g->code : (long)i);
    for (j = 0; j < 4; j++)
      bbox[j] = face_units(&f, g->bbox[j]);
    chars_add(g->name, -1, g->code != 0xffff ? g->code : 0, face_units(&f, g->wid), bbox);
  }
  chars_header(f.name);
  write_kern(&f);
  layout_write(&f);
  free(f.g);
}

void
otf_read(struct blob file)
{
  unsigned long tag = u32(file, 0), n, i;

  if (tag != 0x74746366) { /* ttcf */
    read_face(file, 0);
    return;
  }
  n = u32(file, 8);
  for (i = 0; i < n; i++)
    read_face(file, u32(file, 12 + i * 4));
}
#endif
