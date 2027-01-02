/* the compact font format, for what an opentype font with its outlines does not say elsewhere */
#include <string.h>

#include "mkfn.h"
#include "names.h"
#include "util.h"

#if FEATURE_MKFN_OPENTYPE
/* the operators of the top dictionary which are looked for. two byte ones are 1200 and up */
enum { OP_CHARSET = 15, OP_CHARSTRINGS = 17, OP_ESCAPE = 12, OP_ROS = 1230 };

/* an index: a count, the size of an offset, count + 1 offsets from one, and what they point into */
struct cffidx {
  struct blob b;
  unsigned    count, offsize;
};

static struct cffidx
cffidx(struct blob b)
{
  struct cffidx x = {b, u16(b, 0), 0};

  if (x.count) {
    x.offsize = u8(b, 2);
    if (x.offsize < 1 || x.offsize > 4)
      damaged();
  }
  return x;
}

static size_t
cffidx_offset(struct cffidx x, unsigned i)
{
  size_t   at = 3 + (size_t)i * x.offsize, v = 0;
  unsigned k;

  for (k = 0; k < x.offsize; k++)
    v = v << 8 | u8(x.b, at + k);
  return v;
}

/* what precedes the data, less one as offsets count from one */
static size_t
cffidx_base(struct cffidx x)
{
  return 2 + ((size_t)x.count + 1) * x.offsize;
}

static struct blob
cffidx_get(struct cffidx x, unsigned i)
{
  size_t beg, end;

  if (i >= x.count)
    damaged();
  beg = cffidx_offset(x, i);
  end = cffidx_offset(x, i + 1);
  if (end < beg)
    damaged();
  return blob_cut(x.b, cffidx_base(x) + beg, end - beg);
}

/* what follows the index */
static struct blob
cffidx_next(struct cffidx x)
{
  return blob_at(x.b, x.count ? cffidx_base(x) + cffidx_offset(x, x.count) : 2);
}

/* the operand before the operator key in a dictionary, or def when it is not there */
static long
dict_value(struct blob d, int key, long def)
{
  size_t off = 0;
  long   val = 0;

  while (off < d.len) {
    unsigned b = u8(d, off++);

    if (b >= 32 && b <= 246) {
      val = (long)b - 139;
    } else if (b >= 247 && b <= 250) {
      val = (long)(b - 247) * 256 + u8(d, off++) + 108;
    } else if (b >= 251 && b <= 254) {
      val = -(long)(b - 251) * 256 - u8(d, off++) - 108;
    } else if (b == 28) {
      val = s16(d, off);
      off += 2;
    } else if (b == 29) {
      val = u32(d, off);
      off += 4;
    } else if (b == 30) { /* a real number, which nothing looked for is */
      unsigned n;

      do
        n = u8(d, off++);
      while ((n >> 4) != 0xf && (n & 0xf) != 0xf);
    } else {
      if (b == OP_ESCAPE)
        b = 1200 + u8(d, off++);
      if ((int)b == key)
        return val;
      val = 0;
    }
  }
  return def;
}

static void
copy_name(char *dst, size_t sz, struct blob s)
{
  size_t len = MIN(s.len, sz - 1);

  memcpy(dst, s.p, len);
  dst[len] = '\0';
}

void
cff_name(struct blob cff, char *name, size_t sz)
{
  struct cffidx names = cffidx(blob_at(cff, u8(cff, 2)));

  if (u8(cff, 0) == 1 && names.count)
    copy_name(name, sz, cffidx_get(names, 0));
}

/* name the glyph by its string identifier: a standard string, or one of the font */
static void
set_name(struct face *f, unsigned gid, unsigned sid, struct cffidx strings)
{
  struct blob s;

  if (gid >= f->n)
    return;
  if (sid < LEN(stdset)) {
    strlcpy(f->g[gid].name, stdset[sid], PSLEN);
  } else if (sid - LEN(stdset) < strings.count) {
    s = cffidx_get(strings, sid - LEN(stdset));
    if (opt.warn && s.len >= PSLEN)
      weprintf("a glyph name is cut to %d characters\n", PSLEN - 1);
    copy_name(f->g[gid].name, PSLEN, s);
  }
}

void
cff_glyphs(struct face *f, struct blob cff)
{
  struct cffidx names, tops, strings;
  struct blob   top, set;
  long          charset;
  unsigned      n, gid, fmt, left, sid;
  size_t        off;

  if (u8(cff, 0) != 1)
    return;
  names = cffidx(blob_at(cff, u8(cff, 2)));
  tops  = cffidx(cffidx_next(names));
  if (!names.count || !tops.count)
    return;
  strings = cffidx(cffidx_next(tops));
  top     = cffidx_get(tops, 0);
  n       = u16(blob_at(cff, dict_value(top, OP_CHARSTRINGS, 0)), 0);
  n       = MIN(n, f->n);
  if (n)
    strlcpy(f->g[0].name, ".notdef", PSLEN);
  /* a font keyed by character identifiers has no glyph names */
  if (dict_value(top, OP_ROS, -1) >= 0)
    return;
  charset = dict_value(top, OP_CHARSET, 0);
  /* 0 is the standard set, whose identifiers are the glyph numbers. 1 and 2 are the expert ones */
  if (charset == 0) {
    for (gid = 1; gid < n && gid <= 228; gid++)
      set_name(f, gid, gid, strings);
    return;
  }
  if (charset < 3)
    return;
  set = blob_at(cff, charset);
  fmt = u8(set, 0);
  if (fmt == 0) {
    for (gid = 1; gid < n; gid++)
      set_name(f, gid, u16(set, 1 + (gid - 1) * 2), strings);
  } else if (fmt == 1 || fmt == 2) {
    for (gid = 1, off = 1; gid < n; off += fmt == 1 ? 3 : 4) {
      sid  = u16(set, off);
      left = fmt == 1 ? u8(set, off + 2) : u16(set, off + 2);
      do
        set_name(f, gid++, sid++, strings);
      while (left-- && gid < n);
    }
  }
}
#endif
