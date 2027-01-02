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
/* PDF */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "post.h"

#if FEATURE_DPOST_PDF

/* numbers which grow */
struct list {
  int *a;
  int  n, sz;
};

static int  width, height; /* of the paper, in points */
static long written;       /* bytes of the file so far */
static int *offsets;       /* of the objects, 0 being none */
static int  noffsets, offsets_sz;
static int  pages_object, root_object;

static struct list page_objects, annotations;
static int         npages;
static int         part; /* the page of the output being written, from 1 */
static int         outline_object, dests_object;

static struct sbuf pg; /* the content of the page */
static struct sbuf tmp;

/* what the content stream has in force */
static int in_text, queued; /* a text object is open, and an array of text in it */
static int text_h, text_v, text_slant, text_scale, text_font, text_size, colour;
static int font = -1; /* of the last glyph, as an index into fonts */
static int line_page, line_size, line_width, line_cap, line_join, line_thick;
static int thick = -1, linewidth, linecap = 1, linejoin = 1;
static int turned;

/* the fonts of the document */
static struct pfont {
  char *name; /* its PostScript name */
  char *path; /* of the font file, or "" */
  char *desc; /* of its description */
  int   sub;  /* Type 1 fonts show 256 glyphs each */
  int   first, last;
  int   object, descriptor;
  int   cid;  /* glyphs are shown by their number */
  int   used; /* on this page */
}         *fonts;
static int nfonts, fonts_sz;

static void
add(struct list *l, int n)
{
  if (l->n == l->sz) {
    l->sz = l->sz ? 2 * l->sz : 64;
    l->a  = ereallocarray(l->a, l->sz, sizeof(l->a[0]));
  }
  l->a[l->n++] = n;
}

static void
out(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  written += vprintf(fmt, ap);
  va_end(ap);
}

static void
outmem(const char *s, size_t n)
{
  fwrite(s, 1, n, stdout);
  written += n;
}

/* the string or the name of s, in a buffer which lasts until the next one */
static const char *
string(const char *s)
{
  sbuf_cut(&tmp, 0);
  post_string(&tmp, s);
  return sbuf_buf(&tmp);
}

static const char *
name(const char *s)
{
  sbuf_cut(&tmp, 0);
  post_name(&tmp, s);
  return sbuf_buf(&tmp);
}

static int
newobject(void)
{
  if (noffsets == offsets_sz) {
    int sz = offsets_sz + 1024;

    offsets    = erecallocarray(offsets, offsets_sz, sz, sizeof(offsets[0]));
    offsets_sz = sz;
  }
  return noffsets++;
}

/* starts the object n, or one of a new number when n is 0 */
static int
beginobject(int n)
{
  if (!n)
    n = newobject();
  offsets[n] = written;
  out("%d 0 obj\n", n);
  return n;
}

static void
endobject(void)
{
  out("endobj\n\n");
}

/* the object of the page i, counted from 0, which may be linked to before it is written */
static int
pageobject(int i)
{
  while (page_objects.n <= i)
    add(&page_objects, newobject());
  return page_objects.a[i];
}

/* a position in hundredths of units, as points from the bottom left corner */
static void
position(struct sbuf *sb, long long h, long long v)
{
  long long x = h * 72 / dev_res;
  long long y = (long long)height * 100 - v * 72 / dev_res;

  sbuf_printf(
      sb,
      "%s%lld.%02lld %s%lld.%02lld",
      x < 0 ? "-" : "",
      llabs(x) / 100,
      llabs(x) % 100,
      y < 0 ? "-" : "",
      llabs(y) / 100,
      llabs(y) % 100
  );
}

static void
point(int h, int v)
{
  position(&pg, h * 100LL, v * 100LL);
}

static void
set_colour(const char *op)
{
  int r = CLR_R(at.colour) * 1000 / 255;
  int g = CLR_G(at.colour) * 1000 / 255;
  int b = CLR_B(at.colour) * 1000 / 255;

  sbuf_printf(
      &pg,
      "%d.%03d %d.%03d %d.%03d %s\n",
      r / 1000,
      r % 1000,
      g / 1000,
      g % 1000,
      b / 1000,
      b % 1000,
      op
  );
}

static void
flush(void)
{
  if (queued)
    sbuf_append(&pg, ">] TJ\n");
  queued = 0;
}

/* text is written inside a text object and paths are not, so one is opened only for text */
static void
textbegin(void)
{
  if (in_text)
    return;
  sbuf_append(&pg, "BT\n");
  in_text = 1;
  text_h = text_v = -1; /* a new object starts at the corner of the page */
}

static void
textend(void)
{
  flush();
  if (in_text)
    sbuf_append(&pg, "ET\n");
  in_text = 0;
}

/* sets the colour and the font of the last glyph, as far as they are not in force */
static void
use(void)
{
  if (at.colour != colour) {
    flush();
    set_colour("rg");
    colour = at.colour;
  }
  if (font >= 0 && (font != text_font || at.size != text_size)) {
    struct pfont *f = &fonts[font];

    flush();
    if (f->cid)
      sbuf_printf(&pg, "/%s %d Tf\n", name(f->name), at.size);
    else
      sbuf_printf(&pg, "/%s.%d %d Tf\n", name(f->name), f->sub, at.size);
    text_font = font;
    text_size = at.size;
  }
}

enum kind { TYPE1, TRUETYPE };

static enum kind
kind_of(const char *path)
{
  const char *ext = strrchr(path, '.');

  return ext
                 && (!strcmp(".ttf", ext) || !strcmp(".otf", ext) || !strcmp(".ttc", ext)
                     || !strcmp(".otc", ext))
             ? TRUETYPE
             : TYPE1;
}

/* the clear and the encrypted part of a Type 1 font, as PDF takes them, into s, without the zeros
 * which end it. -1 when it is none. a file in segments (PFB) is taken out of them */
static int
type1_parts(struct sbuf *s, const char *file, int len, int *clear, int *coded)
{
  int i, begin = -1, end;

  if (len > 6 && (unsigned char)file[0] == 0x80) {
    for (i = 0; i + 6 <= len && (unsigned char)file[i] == 0x80 && file[i + 1] != 3;) {
      const unsigned char *h = (const unsigned char *)file + i;
      unsigned long n = h[2] | h[3] << 8 | (unsigned long)h[4] << 16 | (unsigned long)h[5] << 24;

      if (n > (unsigned long)(len - i - 6))
        return -1;
      sbuf_mem(s, file + i + 6, n);
      i += 6 + n;
    }
  } else {
    sbuf_mem(s, file, len);
  }
  file = sbuf_buf(s);
  len  = sbuf_len(s);
  for (i = 0; i + 5 < len && begin < 0; i++)
    if (!memcmp("eexec", file + i, 5))
      begin = i + 5;
  if (begin < 0)
    return -1;
  while (begin < len && (file[begin] == '\r' || file[begin] == '\n' || file[begin] == ' '))
    begin++;
  for (end = len, i = begin; i + 64 < len; i++) {
    if (strspn(file + i, "0\r\n") >= 64) {
      end = i;
      break;
    }
  }
  /* the encrypted part may be written in hex, which PDF does not take */
  for (i = 0; i < 4 && begin + i < end && isxdigit((unsigned char)file[begin + i]); i++)
    ;
  if (i == 4) {
    char *b   = sbuf_buf(s);
    int   out = begin, half = -1;

    for (i = begin; i < end; i++) {
      if (!isxdigit((unsigned char)b[i]))
        continue;
      if (half < 0) {
        half = hexval(b[i]);
      } else {
        b[out++] = (char)(half << 4 | hexval(b[i]));
        half     = -1;
      }
    }
    end = out;
  }
  sbuf_cut(s, end);
  *clear = begin;
  *coded = end - begin;
  return 0;
}

static void
hex(struct sbuf *d, const char *s, int n)
{
  static const char digits[] = "0123456789ABCDEF";
  int               i;

  for (i = 0; i < n; i++) {
    sbuf_add(d, digits[(unsigned char)s[i] >> 4]);
    sbuf_add(d, digits[(unsigned char)s[i] & 0x0f]);
    if (i % 40 == 39 && i + 1 < n)
      sbuf_add(d, '\n');
  }
  sbuf_append(d, ">\n");
}

/* the file of a font, as an object. 0 when there is none to embed */
static int
write_file(struct font *fn)
{
  struct sbuf  file, parts, encoded;
  struct sbuf *data = &file;
  int          n = 0, l1, l2 = 0;
  int          kind = kind_of(font_path(fn));

  sbuf_init(&file);
  sbuf_init(&parts);
  sbuf_init(&encoded);
  if (post_readfile(&file, font_path(fn)))
    goto done;
  l1 = sbuf_len(&file);
  if (kind == TYPE1) {
    if (type1_parts(&parts, sbuf_buf(&file), sbuf_len(&file), &l1, &l2)) {
      post_failed("%s is no Type 1 font\n", font_path(fn));
      goto done;
    }
    data = &parts;
  }
  hex(&encoded, sbuf_buf(data), sbuf_len(data));
  n = beginobject(0);
  out("<<\n  /Filter /ASCIIHexDecode\n  /Length %d\n  /Length1 %d\n", sbuf_len(&encoded), l1);
  if (kind == TYPE1)
    out("  /Length2 %d\n  /Length3 0\n", l2);
  out(">>\nstream\n");
  outmem(sbuf_buf(&encoded), sbuf_len(&encoded));
  out("endstream\n");
  endobject();
done:
  sbuf_done(&file);
  sbuf_done(&parts);
  sbuf_done(&encoded);
  return n;
}

static int
write_descriptor(struct font *fn)
{
  /* a font with no file is one every reader has: nothing to embed */
  int file = font_path(fn)[0] ? write_file(fn) : 0;
  int n    = beginobject(0);

  out("<<\n  /Type /FontDescriptor\n  /FontName /%s\n", name(font_name(fn)));
  /* a font of symbols has an encoding of its own, which a reader must not take for latin */
  out("  /Flags %d\n", font_special(fn) ? 4 : 32);
  out("  /FontBBox [-1000 -1000 1000 1000]\n  /MissingWidth 1000\n  /StemV 100\n");
  out("  /ItalicAngle 0\n  /CapHeight 100\n  /Ascent 100\n  /Descent 100\n");
  if (file)
    out("  /FontFile%s %d 0 R\n", kind_of(font_path(fn)) == TRUETYPE ? "2" : "", file);
  out(">>\n");
  endobject();
  return n;
}

static int
find_font(struct glyph *g)
{
  struct font *fn   = g->font;
  const char  *path = font_path(fn);
  int          cid  = kind_of(path) == TRUETYPE;
  int          sub  = cid ? 0 : font_glnum(fn, g) / 256;
  int          i, same = -1;

  for (i = 0; i < nfonts; i++) {
    if (strcmp(font_name(fn), fonts[i].name))
      continue;
    if (fonts[i].sub == sub)
      return i;
    same = i;
  }
  if (nfonts == fonts_sz) {
    fonts_sz += 16;
    fonts = erecallocarray(fonts, nfonts, fonts_sz, sizeof(fonts[0]));
  }
  fonts[nfonts] = (struct pfont){
      .name   = estrdup(font_name(fn)),
      .path   = estrdup(path),
      .desc   = estrdup(font_desc(fn)),
      .sub    = sub,
      .first  = 1 << 20,
      .cid    = cid,
      .object = newobject(),
  };
  fonts[nfonts].descriptor = same < 0 ? write_descriptor(fn) : fonts[same].descriptor;
  return nfonts++;
}

/* the width of a glyph in thousandths of an em */
static int
glyph_width(struct font *fn, int i)
{
  struct glyph *g = font_glget(fn, i);

  return g ? (long long)g->wid * 1000 * 72 / ((long long)dev_uwid * dev_res) : 0;
}

/* a character as UTF-16 in hex, and 0, or -1 when the name of a glyph is none */
static int
unicode_of(const char *s, struct sbuf *sb)
{
  static const char *const joined[] = {"ff", "fi", "fl", "ffi", "ffl", "st"};
  char                     c[GNLEN];
  char                    *p = (char *)s;
  size_t                   i;
  Rune                     r;

  for (i = 0; i < LEN(joined) && strcmp(joined[i], s); i++)
    ;
  if (i == LEN(joined) && !utf8one(s))
    return -1;
  while (utf8read(&p, c)) {
    chartorune(&r, c);
    if (r > 0xffff)
      sbuf_printf(
          sb,
          "%04X%04X",
          (unsigned)(0xd800 + ((r - 0x10000) >> 10)),
          (unsigned)(0xdc00 + ((r - 0x10000) & 0x3ff))
      );
    else
      sbuf_printf(sb, "%04X", (unsigned)r);
  }
  return 0;
}

/* which characters the numbers of the glyphs stand for, so that text can be found and copied */
static int
write_unicode(const struct pfont *f, struct font *fn)
{
  struct sbuf map, chars;
  int         i, n = 0, object;

  sbuf_init(&map);
  sbuf_init(&chars);
  for (i = f->first; i <= f->last; i++) {
    struct glyph *g   = font_glget(fn, i);
    int           len = sbuf_len(&chars);

    if (!g)
      continue;
    sbuf_printf(&chars, "<%04x> <", i);
    if (unicode_of(g->name, &chars)) {
      sbuf_cut(&chars, len);
      continue;
    }
    sbuf_append(&chars, ">\n");
    if (++n == 100) { /* as many as one block takes */
      sbuf_printf(&map, "%d beginbfchar\n%sendbfchar\n", n, sbuf_buf(&chars));
      sbuf_cut(&chars, 0);
      n = 0;
    }
  }
  if (n)
    sbuf_printf(&map, "%d beginbfchar\n%sendbfchar\n", n, sbuf_buf(&chars));
  sbuf_cut(&chars, 0);
  sbuf_append(
      &chars,
      "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
      "/CIDSystemInfo <</Registry(Adobe)/Ordering(UCS)/Supplement 0>> def\n"
      "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n"
      "1 begincodespacerange\n<0000> <ffff>\nendcodespacerange\n"
  );
  sbuf_mem(&chars, sbuf_buf(&map), sbuf_len(&map));
  sbuf_append(&chars, "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n");
  object = beginobject(0);
  out("<<\n  /Length %d\n>>\nstream\n", sbuf_len(&chars));
  outmem(sbuf_buf(&chars), sbuf_len(&chars));
  out("endstream\n");
  endobject();
  sbuf_done(&map);
  sbuf_done(&chars);
  return object;
}

static void
write_encoded(const struct pfont *f, struct font *fn)
{
  int encoding, i;

  encoding = beginobject(0);
  out("<<\n  /Type /Encoding\n  /Differences [ %d", f->first % 256);
  for (i = f->first; i <= f->last; i++) {
    struct glyph *g = font_glget(fn, i);

    out(" /%s", g ? name(g->id) : ".notdef");
  }
  out(" ]\n>>\n");
  endobject();
  beginobject(f->object);
  out("<<\n  /Type /Font\n  /Subtype /%s\n", kind_of(f->path) == TRUETYPE ? "TrueType" : "Type1");
  out("  /BaseFont /%s\n", name(f->name));
  out("  /FirstChar %d\n  /LastChar %d\n  /Widths [", f->first % 256, f->last % 256);
  for (i = f->first; i <= f->last; i++)
    out(" %d", glyph_width(fn, i));
  out(" ]\n  /FontDescriptor %d 0 R\n  /Encoding %d 0 R\n>>\n", f->descriptor, encoding);
  endobject();
}

static void
write_cid(const struct pfont *f, struct font *fn)
{
  int descendant, unicode, i;

  descendant = beginobject(0);
  out("<<\n  /Type /Font\n  /Subtype /CIDFontType2\n  /BaseFont /%s\n", name(f->name));
  out("  /CIDSystemInfo <</Ordering(Identity)/Registry(Adobe)/Supplement 0>>\n");
  out("  /FontDescriptor %d 0 R\n  /DW 1000\n  /W [ %d [", f->descriptor, f->first);
  for (i = f->first; i <= f->last; i++)
    out(" %d", glyph_width(fn, i));
  out(" ] ]\n>>\n");
  endobject();
  unicode = write_unicode(f, fn);
  beginobject(f->object);
  out("<<\n  /Type /Font\n  /Subtype /Type0\n  /BaseFont /%s\n", name(f->name));
  out("  /Encoding /Identity-H\n  /ToUnicode %d 0 R\n", unicode);
  out("  /DescendantFonts [%d 0 R]\n>>\n", descendant);
  endobject();
}

static void
write_fonts(void)
{
  int i;

  for (i = 0; i < nfonts; i++) {
    struct font *fn = dev_fontopen(fonts[i].desc);

    if (!fn)
      post_failed("cannot read the font %s again\n", fonts[i].desc);
    else if (fonts[i].cid)
      write_cid(&fonts[i], fn);
    else
      write_encoded(&fonts[i], fn);
    if (fn)
      font_close(fn);
    free(fonts[i].name);
    free(fonts[i].path);
    free(fonts[i].desc);
  }
  free(fonts);
}

static void
pdf_glyph(struct glyph *g, const char *unused)
{
  struct pfont *f;
  int           gid, scale, slant;

  (void)unused;
  font    = find_font(g);
  f       = &fonts[font];
  f->used = 1;
  use();
  textbegin();
  /* the height and the slant, in thousandths of the size the font is set in */
  scale = at.height > 0 && at.size > 0 ? at.height * 1000 / at.size : 1000;
  slant = at.slant ? lround(tan(at.slant * PI / 180) * scale) : 0;
  if (at.v != text_v || slant != text_slant || scale != text_scale) {
    flush();
    if (slant || scale != 1000)
      sbuf_printf(&pg, "1 0 %.3f %.3f ", slant / 1000.0, scale / 1000.0);
    else
      sbuf_append(&pg, "1 0 0 1 ");
    point(at.h, at.v);
    sbuf_append(&pg, " Tm\n");
    text_h     = at.h;
    text_v     = at.v;
    text_slant = slant;
    text_scale = scale;
  }
  if (!queued)
    sbuf_append(&pg, "[<");
  queued = 1;
  if (at.h != text_h)
    sbuf_printf(
        &pg,
        "> %d <",
        (int)((long long)(text_h - at.h) * 1000 * 72 / (at.size > 0 ? at.size : 1) / dev_res)
    );
  gid = font_glnum(g->font, g);
  sbuf_printf(&pg, f->cid ? "%04x" : "%02x", f->cid ? gid : gid % 256);
  f->first = MIN(f->first, gid);
  f->last  = MAX(f->last, gid);
  text_h   = at.h + font_wid(g->font, at.size, g->wid);
}

static void
pdf_path(void)
{
  textend();
  use();
  point(at.h, at.v);
  sbuf_append(&pg, " m\n");
}

static void
pdf_line(int h, int v)
{
  point(at.h + h, at.v + v);
  sbuf_append(&pg, " l\n");
}

/* a curve through three points, in thousandths of units */
static void
curve(const long long p[6])
{
  int i;

  for (i = 0; i < 6; i += 2) {
    position(&pg, p[i] / 10, p[i + 1] / 10);
    sbuf_add(&pg, ' ');
  }
  sbuf_append(&pg, "c\n");
}

static void
pdf_ellipse(int w, int h)
{
  static const signed char turns[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};
  const long long          k           = 551915; /* of a quarter circle, in millionths */
  int                      x = at.h, y = at.v, i;

  for (i = 0; i < 4; i++) {
    int       cw = turns[i][0] * w, ch = turns[i][1] * h;
    long long x0 = x * 1000LL, y0 = y * 1000LL;
    long long x3 = x0 + cw * 1000LL / 2, y3 = y0 + ch * 1000LL / 2;
    long long p[6] = {x0, y0 + ch * k / 1000 / 2, x3 - cw * k / 1000 / 2, y3, x3, y3};

    if ((cw > 0 && ch < 0) || (cw < 0 && ch > 0)) {
      p[0] = x0 + cw * k / 1000 / 2;
      p[1] = y0;
      p[2] = x3;
      p[3] = y3 - ch * k / 1000 / 2;
    }
    curve(p);
    x += cw / 2;
    y += ch / 2;
  }
}

/* an arc about the centre (h1, v1) from here, anticlockwise to (h2, v2) from the centre, as curves
 * of no more than a quarter turn each */
static void
pdf_arc(int h1, int v1, int h2, int v2)
{
  double cx = at.h + h1, cy = at.v + v1, r = hypot(h1, v1);
  double a     = atan2(v1, -h1);
  double sweep = atan2(-v2, h2) - a, step, k;
  int    n, i;

  while (sweep <= 0)
    sweep += 2 * PI;
  n    = (int)ceil(sweep / (PI / 2) - 1e-9);
  step = sweep / n;
  k    = 4.0 / 3 * tan(step / 4) * r;
  for (i = 0; i < n; i++, a += step) {
    double    b    = a + step;
    long long p[6] = {/* positions in thousandths of units, y downwards */
                      llround(100 * (cx + r * cos(a) - k * sin(a))) * 10,
                      llround(100 * (cy - r * sin(a) - k * cos(a))) * 10,
                      llround(100 * (cx + r * cos(b) + k * sin(b))) * 10,
                      llround(100 * (cy - r * sin(b) + k * cos(b))) * 10,
                      llround(100 * (cx + r * cos(b))) * 10,
                      llround(100 * (cy - r * sin(b))) * 10
    };

    curve(p);
  }
}

static void
pdf_spline(int h1, int v1, int h2, int v2)
{
  int x0 = at.h, y0 = at.v;
  int x1 = x0 + h1, y1 = y0 + v1;
  int x2 = x1 + h2, y2 = y1 + v2;

  point((x0 + 5 * x1) / 6, (y0 + 5 * y1) / 6);
  sbuf_add(&pg, ' ');
  point((x2 + 5 * x1) / 6, (y2 + 5 * y1) / 6);
  sbuf_add(&pg, ' ');
  point((x1 + x2) / 2, (y1 + y2) / 2);
  sbuf_append(&pg, " c\n");
}

static void
pdf_stroke(int close, int fill)
{
  if (line_page != npages || line_size != at.size || line_width != linewidth || line_cap != linecap
      || line_join != linejoin || line_thick != thick) {
    /* thousandths of a point */
    long long w = thick >= 0 ? (long long)thick * 72000 / dev_res : (long long)linewidth * at.size;

    sbuf_printf(&pg, "%lld.%03lld w\n%d J %d j\n", w / 1000, w % 1000, linecap, linejoin);
    line_page  = npages;
    line_size  = at.size;
    line_width = linewidth;
    line_cap   = linecap;
    line_join  = linejoin;
    line_thick = thick;
  }
  if (!fill)
    set_colour("RG");
  sbuf_append(&pg, fill ? "f\n" : close ? "s\n" : "S\n");
  text_h = text_v = 0;
}

static void
pdf_thickness(int units)
{
  thick = units;
}

/* turns what follows about the current point, anticlockwise, until the next turn */
static void
pdf_turn(int degrees)
{
  double a = degrees * PI / 180, co = cos(a), si = sin(a);
  double x = at.h * 72.0 / dev_res, y = height - at.v * 72.0 / dev_res;

  textend();
  if (turned)
    sbuf_append(&pg, "Q\n");
  if (degrees)
    sbuf_printf(
        &pg,
        "q %.5f %.5f %.5f %.5f %.3f %.3f cm\n",
        co,
        si,
        -si,
        co,
        x - x * co + y * si,
        y - x * si - y * co
    );
  turned = degrees;
  /* a restored state holds none of what was set */
  colour = text_font = text_size = text_v = text_h = -1;
  line_page                                        = 0;
}

#if FEATURE_DPOST_PICTURES
static struct list forms; /* of this page */

static void
write_object(int n, const char *body, size_t len)
{
  beginobject(n);
  outmem(body, len);
  out("\n");
  endobject();
}

static void
pdf_picture(const char *path, int w, int h)
{
  static const struct sink sink = {newobject, write_object};
  struct sbuf              file;
  struct form              f = {0};
  const char              *why;
  double                   bw, bh, sx, sy, x, y, m[6];
  int                      n, side;

  sbuf_init(&file);
  sbuf_init(&f.dict);
  sbuf_init(&f.content);
  if (post_readfile(&file, path))
    goto done;
  why = form_read(&f, (unsigned char *)sbuf_buf(&file), sbuf_len(&file), &sink);
  if (why) {
    post_failed("cannot embed %s: %s\n", path, why);
    goto done;
  }
  /* the size of the box as the page is turned, and what brings it to the size asked for */
  side = f.turn == 90 || f.turn == 270;
  bw   = f.box[2] - f.box[0];
  bh   = f.box[3] - f.box[1];
  sx   = w > 0 ? w * 72.0 / dev_res / (side ? bh : bw) : 0;
  sy   = h > 0 ? h * 72.0 / dev_res / (side ? bw : bh) : 0;
  sx   = sx ? sx : sy ? sy : 1;
  sy   = sy ? sy : sx;
  switch (f.turn) {
    case 90:
      memcpy(m, (double[]){0, -1, 1, 0, -f.box[1], f.box[2]}, sizeof(m));
      break;
    case 180:
      memcpy(m, (double[]){-1, 0, 0, -1, f.box[2], f.box[3]}, sizeof(m));
      break;
    case 270:
      memcpy(m, (double[]){0, 1, -1, 0, f.box[3], -f.box[0]}, sizeof(m));
      break;
    default:
      memcpy(m, (double[]){1, 0, 0, 1, -f.box[0], -f.box[1]}, sizeof(m));
  }
  x = at.h * 72.0 / dev_res;
  y = height - at.v * 72.0 / dev_res;
  n = beginobject(0);
  out("<<\n  /Type /XObject\n  /Subtype /Form\n  /FormType 1\n");
  out("  /BBox [%.3f %.3f %.3f %.3f]\n", f.box[0], f.box[1], f.box[2], f.box[3]);
  out("  /Matrix [%.5f %.5f %.5f %.5f %.3f %.3f]\n",
      m[0] * sx,
      m[1] * sy,
      m[2] * sx,
      m[3] * sy,
      m[4] * sx + x,
      m[5] * sy + y);
  outmem(sbuf_buf(&f.dict), sbuf_len(&f.dict));
  out("  /Length %d\n>>\nstream\n", sbuf_len(&f.content));
  outmem(sbuf_buf(&f.content), sbuf_len(&f.content));
  out("\nendstream\n");
  endobject();
  textend();
  use();
  sbuf_printf(&pg, "/FO%d Do\n", forms.n);
  add(&forms, n);
  text_h = text_v = -1;
done:
  sbuf_done(&file);
  sbuf_done(&f.dict);
  sbuf_done(&f.content);
}
#endif

/* a position on the page as the reader of the file has it, which -m moves */
static void
absolute(int h, int v)
{
  double x = h * job.magnify * 72 / dev_res, y = height - v * job.magnify * 72 / dev_res;

  post_onsheet(part, &x, &y);
  out("%.2f %.2f", x, y);
}

#if FEATURE_DPOST_LINKS
static void
pdf_link(const char *target, int w, int h)
{
  flush();
  add(&annotations, beginobject(0));
  out("<<\n  /Type /Annot\n  /Subtype /Link\n  /Rect [");
  absolute(at.h, at.v);
  out(" ");
  absolute(at.h + w, at.v + h);
  out("]\n");
  if (*target == '#')
    out("  /A << /S /GoTo /D /%s >>\n", name(target + 1));
  else if (isdigit((unsigned char)*target) && atoi(target) > 0)
    out("  /Dest [ %d 0 R /XYZ null null null ]\n", pageobject(post_sheet(atoi(target)) - 1));
  else
    out("  /A << /S /URI /URI %s >>\n", string(target));
  out(">>\n");
  endobject();
}

/* the page and the view of a place, as the end of a destination */
static void
view(const struct dest *d)
{
  double x, y;
  int    sheet = post_place(d->page, d->off, &x, &y);

  out("[ %d 0 R /XYZ %.0f %.0f 0 ]\n", pageobject(sheet - 1), x, y);
}

static void
pdf_names(const struct dest *d, size_t n)
{
  size_t i;

  dests_object = beginobject(0);
  out("<<\n");
  for (i = 0; i < n; i++) {
    if (d[i].page) {
      out("  /%s ", name(d[i].text));
      view(&d[i]);
    }
  }
  out(">>\n");
  endobject();
}

/* the bookmarks form a tree by their levels */
static void
pdf_marks(const struct dest *d, size_t n)
{
  int   *object = ereallocarray(NULL, n, sizeof(object[0]));
  size_t i, j, top = 0, last = 0;

  outline_object = newobject();
  for (i = 0; i < n; i++)
    object[i] = newobject();
  for (i = 0; i < n; i++) {
    if (d[i].level <= d[0].level) {
      top++;
      last = i;
    }
  }
  beginobject(outline_object);
  out("<<\n  /Count %zu\n  /First %d 0 R\n  /Last %d 0 R\n>>\n", top, object[0], object[last]);
  endobject();
  for (i = 0; i < n; i++) {
    size_t below = 0, child = 0, k;

    for (j = i + 1; j < n && d[j].level > d[i].level; j++) {
      if (d[j].level == d[i].level + 1) {
        below++;
        child = j;
      }
    }
    beginobject(object[i]);
    out("<<\n  /Title %s\n", string(d[i].text));
    for (k = i; k > 0 && d[k - 1].level >= d[i].level; k--)
      ;
    out("  /Parent %d 0 R\n", k ? object[k - 1] : outline_object);
    if (j < n && d[j].level == d[i].level)
      out("  /Next %d 0 R\n", object[j]);
    for (k = i; k > 0 && d[k - 1].level > d[i].level; k--)
      ;
    if (k && d[k - 1].level == d[i].level)
      out("  /Prev %d 0 R\n", object[k - 1]);
    if (below)
      out("  /Count %zu\n  /First %d 0 R\n  /Last %d 0 R\n", below, object[i + 1], object[child]);
    if (d[i].page) {
      out("  /Dest ");
      view(&d[i]);
    }
    out(">>\n");
    endobject();
  }
  free(object);
}
#endif

static int
pdf_set(const char *var, const char *value)
{
  int *set = NULL;
  int  n;

#if FEATURE_DPOST_SETTINGS
  set = !strcmp("linewidth", var)  ? &linewidth
        : !strcmp("linecap", var)  ? &linecap
        : !strcmp("linejoin", var) ? &linejoin
                                   : NULL;
#else
  (void)value;
  (void)var;
#endif
  if (!set)
    return -1;
  if ((n = post_number(var, value)) >= 0)
    *set = n;
  return 0;
}

static void
pdf_begin(void)
{
  if (dev_cell)
    eprintf("the fonts of a terminal have no shapes for a PDF, -f txt writes text\n");
  sbuf_init(&pg);
  sbuf_init(&tmp);
  newobject(); /* the first number stands for no object */
  root_object  = newobject();
  pages_object = newobject();
  post_paper(&width, &height);
  linewidth = job.linewidth;
  out("%%PDF-1.6\n\n");
}

static void
pdf_sheet(int number, int ordinal)
{
  (void)number;
  (void)ordinal;
  sbuf_cut(&pg, 0);
}

static void
pdf_page(int number, int ordinal)
{
  (void)number;
  part   = ordinal;
  text_h = text_v = text_font = text_size = colour = 0;
  font = line_page = -1; /* what a page sets is not there on the next */
  if (job.up > 1) {      /* onto its part of the sheet, with a line around it */
    double m[6];

    post_lay(ordinal, m);
    sbuf_printf(&pg, "q %.5f %.5f %.5f %.5f %.3f %.3f cm\n", m[0], m[1], m[2], m[3], m[4], m[5]);
    sbuf_printf(&pg, "q %.3f w 0 0 %d %d re S Q\n", 0.1 / (fabs(m[0]) + fabs(m[1])), width, height);
  }
  if (job.magnify != 1) /* about the top left corner */
    sbuf_printf(
        &pg, "q %.5f 0 0 %.5f 0 %.3f cm\n", job.magnify, job.magnify, height * (1 - job.magnify)
    );
}

static void
pdf_pageend(void)
{
  textend();
  if (turned) /* a turn ends with its page */
    sbuf_append(&pg, "Q\n");
  turned = 0;
  if (job.magnify != 1)
    sbuf_append(&pg, "Q\n");
  if (job.up > 1)
    sbuf_append(&pg, "Q\n");
}

static void
pdf_sheetend(void)
{
  int content, i;

  content = beginobject(0);
  out("<<\n  /Length %d\n>>\nstream\n", MAX(0, sbuf_len(&pg) - 1));
  outmem(sbuf_buf(&pg), sbuf_len(&pg));
  out("endstream\n");
  endobject();
  beginobject(pageobject(npages++));
  out("<<\n  /Type /Page\n  /Parent %d 0 R\n  /Resources <<\n    /Font <<", pages_object);
  for (i = 0; i < nfonts; i++) {
    if (!fonts[i].used)
      continue;
    if (fonts[i].cid)
      out(" /%s %d 0 R", name(fonts[i].name), fonts[i].object);
    else
      out(" /%s.%d %d 0 R", name(fonts[i].name), fonts[i].sub, fonts[i].object);
    fonts[i].used = 0;
  }
  out(" >>\n");
#if FEATURE_DPOST_PICTURES
  if (forms.n) {
    out("    /XObject <<");
    for (i = 0; i < forms.n; i++)
      out(" /FO%d %d 0 R", i, forms.a[i]);
    out(" >>\n");
    forms.n = 0;
  }
#endif
  out("  >>\n  /Contents %d 0 R\n", content);
  if (annotations.n) {
    out("  /Annots [");
    for (i = 0; i < annotations.n; i++)
      out(" %d 0 R", annotations.a[i]);
    out(" ]\n");
    annotations.n = 0;
  }
  out(">>\n");
  endobject();
}

static void
pdf_end(void)
{
  int  i, information;
  long xref;

  /* a link to a page there is none of leads to the last one */
  for (i = npages; i < page_objects.n; i++) {
    beginobject(page_objects.a[i]);
    out("null\n");
    endobject();
  }
  beginobject(pages_object);
  out("<<\n  /Type /Pages\n  /MediaBox [ 0 0 %d %d ]\n", width, height);
  out("  /Count %d\n  /Kids [", npages);
  for (i = 0; i < npages; i++)
    out(" %d 0 R", page_objects.a[i]);
  out(" ]\n>>\n");
  endobject();
  beginobject(root_object);
  out("<<\n  /Type /Catalog\n  /Pages %d 0 R\n", pages_object);
  if (dests_object)
    out("  /Dests %d 0 R\n", dests_object);
  if (outline_object)
    out("  /Outlines %d 0 R\n", outline_object);
  if (job.copies > 1)
    out("  /ViewerPreferences << /NumCopies %d >>\n", job.copies);
  out(">>\n");
  endobject();
  write_fonts();
  information = beginobject(0);
  out("<<\n");
  for (i = 0; i < NINFO; i++)
    if (info[i])
      out("  /%s %s\n", info_keys[i], string(info[i]));
  out("  /Producer (dpost)\n>>\n");
  endobject();
  xref = written;
  out("xref\n0 %d\n0000000000 65535 f \n", noffsets);
  for (i = 1; i < noffsets; i++)
    out("%010d 00000 n \n", offsets[i]);
  out("trailer\n<<\n  /Size %d\n  /Root %d 0 R\n  /Info %d 0 R\n>>\n",
      noffsets,
      root_object,
      information);
  out("startxref\n%ld\n%%%%EOF\n", xref);
  free(offsets);
  free(page_objects.a);
  free(annotations.a);
#if FEATURE_DPOST_PICTURES
  free(forms.a);
#endif
  sbuf_done(&pg);
  sbuf_done(&tmp);
}

const struct backend pdf_backend = {
    .name      = "pdf",
    .noun      = "a PDF",
    .begin     = pdf_begin,
    .end       = pdf_end,
    .page      = pdf_page,
    .pageend   = pdf_pageend,
    .sheet     = pdf_sheet,
    .sheetend  = pdf_sheetend,
    .glyph     = pdf_glyph,
    .path      = pdf_path,
    .line      = pdf_line,
    .ellipse   = pdf_ellipse,
    .arc       = pdf_arc,
    .spline    = pdf_spline,
    .stroke    = pdf_stroke,
    .thickness = pdf_thickness,
    .turn      = pdf_turn,
#if FEATURE_DPOST_PICTURES
    .pictures = "pdf",
    .picture  = pdf_picture,
#endif
#if FEATURE_DPOST_LINKS
    .link  = pdf_link,
    .names = pdf_names,
    .marks = pdf_marks,
#endif
    .set = pdf_set,
};
#endif
