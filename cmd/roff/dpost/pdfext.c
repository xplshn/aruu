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
/* reads the first page of a PDF and copies what it needs into another one */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "inflate.h"
#include "post.h"

#if FEATURE_DPOST_PDF && FEATURE_DPOST_PICTURES

enum {
  NESTED  = 64,      /* values, page trees and references inside one another */
  OBJECTS = 1 << 22, /* as many as a file may number */
  DECODED = 1 << 28  /* bytes of a stream */
};

typedef const unsigned char *P;

/* a value: where it begins, and where what it is part of ends */
struct span {
  P p, e;
};

struct pdf {
  P data, end;
  /* where each object is */
  struct entry {
    enum { UNKNOWN, NONE, AT, PACKED } how;
    long where; /* in the file, or the number of the stream it is packed in */
    int  index; /* in that stream */
  }          *entries;
  long        nentries;
  struct span trailer;
  /* the object streams decoded so far */
  struct packed {
    long        number, first, n;
    struct sbuf data;
  }    **packed;
  size_t npacked;
  /* the numbers the objects copied have in the file written, and those still to copy */
  int               *renumbered;
  long              *queue;
  size_t             nqueue, queue_sz;
  const struct sink *sink;
};

static int
white(int c)
{
  return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0';
}

static int
delimiter(int c)
{
  return c && strchr("()<>[]{}/%", c);
}

static P
space(P p, P e)
{
  for (;;) {
    while (p < e && white(*p))
      p++;
    if (p >= e || *p != '%')
      return p;
    while (p < e && *p != '\n' && *p != '\r')
      p++;
  }
}

static int
at_mark(P p, P e, const char *mark)
{
  size_t n = strlen(mark);

  return (size_t)(e - p) >= n && !memcmp(p, mark, n);
}

/* the end of the token at p, which is past p as long as there is something left */
static P
token(P p, P e)
{
  if (p >= e)
    return e;
  if (*p == '(') {
    int depth = 0;

    do {
      if (*p == '\\')
        p++;
      else if (*p == '(')
        depth++;
      else if (*p == ')')
        depth--;
      p++;
    } while (p < e && depth);
    return p < e ? p : e;
  }
  if (at_mark(p, e, "<<") || at_mark(p, e, ">>"))
    return p + 2;
  if (*p == '<') {
    while (p < e && *p != '>')
      p++;
    return p < e ? p + 1 : e;
  }
  if (*p != '/' && delimiter(*p))
    return p + 1;
  for (p++; p < e && !white(*p) && !delimiter(*p); p++)
    ;
  return p;
}

/* the number at p, and where it ends, or NULL */
static P
integer(P p, P e, long *n)
{
  P end;

  p   = space(p, e);
  end = token(p, e);
  if (p >= end)
    return NULL;
  for (*n = 0; p < end; p++) {
    if (!isdigit(*p) || *n > (1L << 40))
      return NULL;
    *n = *n * 10 + *p - '0';
  }
  return end;
}

/* the end of "N G R" at p, and N, or NULL */
static P
reference(P p, P e, long *number)
{
  long generation;

  if (!(p = integer(p, e, number)) || !(p = integer(p, e, &generation)))
    return NULL;
  p = space(p, e);
  return token(p, e) == p + 1 && *p == 'R' ? p + 1 : NULL;
}

/* the end of the whole value at p */
static P
value(P p, P e, int depth)
{
  long n;
  P    q;
  int  dict;

  p = space(p, e);
  if (p >= e || depth > NESTED)
    return e;
  dict = at_mark(p, e, "<<");
  if (dict || *p == '[') {
    for (p += dict ? 2 : 1;;) {
      p = space(p, e);
      if (p >= e)
        return e;
      if (dict ? at_mark(p, e, ">>") : *p == ']')
        return p + (dict ? 2 : 1);
      p = value(p, e, depth + 1);
    }
  }
  return (q = reference(p, e, &n)) ? q : token(p, e);
}

/* the next key of the dictionary after p, its value, and where to go on. 0 at its end */
static int
entry(P *p, P e, struct span *key, P *val)
{
  P q = space(*p, e);

  if (q >= e || at_mark(q, e, ">>"))
    return 0;
  key->p = q;
  key->e = token(q, e);
  *val   = space(key->e, e);
  *p     = value(*val, e, 0);
  return 1;
}

static int
is(struct span token_, const char *word)
{
  return (size_t)(token_.e - token_.p) == strlen(word) && !memcmp(token_.p, word, strlen(word));
}

/* the value of key in the dictionary d, not followed when it is a reference. -1 when it has none */
static int
lookup(struct span d, const char *key, struct span *v)
{
  struct span k;
  P           p = space(d.p, d.e), val;

  if (!at_mark(p, d.e, "<<"))
    return -1;
  p += 2;
  while (entry(&p, d.e, &k, &val)) {
    if (is(k, key)) {
      v->p = val;
      v->e = d.e;
      return 0;
    }
  }
  return -1;
}

static int object(struct pdf *, long number, struct span *);

/* follows v while it is a reference. -1 when that leads nowhere */
static int
resolve(struct pdf *pdf, struct span *v)
{
  long n;
  int  i;

  for (i = 0; i < NESTED && reference(v->p, v->e, &n); i++)
    if (object(pdf, n, v))
      return -1;
  return i < NESTED ? 0 : -1;
}

static int
get(struct pdf *pdf, struct span d, const char *key, struct span *v)
{
  return lookup(d, key, v) || resolve(pdf, v) ? -1 : 0;
}

static long
get_number(struct pdf *pdf, struct span d, const char *key, long otherwise)
{
  struct span v;
  long        n;

  return !get(pdf, d, key, &v) && integer(v.p, v.e, &n) ? n : otherwise;
}

/* the bytes of the stream whose dictionary is d. -1 when d has none */
static int
stream(struct pdf *pdf, struct span d, struct span *raw)
{
  long n = get_number(pdf, d, "/Length", -1);
  P    p = space(value(d.p, d.e, 0), d.e);

  if (!at_mark(p, d.e, "stream"))
    return -1;
  p += 6;
  p += p < d.e && *p == '\r';
  p += p < d.e && *p == '\n';
  if (n < 0 || n > d.e - p)
    return -1;
  raw->p = p;
  raw->e = p + n;
  return 0;
}

static int
paeth(int a, int b, int c)
{
  int pa = abs(b - c), pb = abs(a - c), pc = abs(a + b - 2 * c);

  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/* takes the filters of PNG off rows of n bytes, each of which is led by the one it had */
static int
unpredict(struct sbuf *out, const unsigned char *in, size_t len, size_t n, size_t pixel)
{
  unsigned char *above = ecalloc(2, n), *row = above + n;
  size_t         i;
  int            ok = 0;

  for (; len >= n + 1; in += n + 1, len -= n + 1) {
    for (i = 0; i < n; i++) {
      int left = i >= pixel ? row[i - pixel] : 0, up = above[i];
      int corner = i >= pixel ? above[i - pixel] : 0;
      int add    = in[0] == 1   ? left
                   : in[0] == 2 ? up
                   : in[0] == 3 ? (left + up) / 2
                   : in[0] == 4 ? paeth(left, up, corner)
                                : 0;

      if (in[0] > 4)
        ok = -1;
      row[i] = in[1 + i] + add;
    }
    sbuf_mem(out, (char *)row, n);
    memcpy(above, row, n);
  }
  free(above);
  return ok;
}

/* the contents of the stream whose dictionary is d, when it is stored or deflated. -1 else */
static int
decode(struct pdf *pdf, struct span d, struct sbuf *out)
{
  struct span    raw, filter, parms;
  unsigned long  len, used;
  unsigned char *plain;
  long           predictor, columns, colours, bits;
  int            ok = -1;

  if (stream(pdf, d, &raw))
    return -1;
  if (get(pdf, d, "/Filter", &filter) || at_mark(filter.p, filter.e, "null")) {
    sbuf_mem(out, (const char *)raw.p, raw.e - raw.p);
    return 0;
  }
  if (*filter.p == '[') { /* a list of one is as good as that one */
    P only = space(filter.p + 1, filter.e), after = space(value(only, filter.e, 0), filter.e);

    if (after >= filter.e || *after != ']')
      return -1;
    filter.p = only;
    if (resolve(pdf, &filter))
      return -1;
  }
  filter.e = token(filter.p, filter.e);
  if (!is(filter, "/FlateDecode") || raw.e - raw.p < 2 || (raw.p[0] & 0x0f) != 8)
    return -1;
  raw.p += 2; /* past the header of zlib */
  used = raw.e - raw.p;
  if (inflate_raw(NULL, &len, raw.p, &used) || len > DECODED)
    return -1;
  plain = emalloc(len + 1);
  used  = raw.e - raw.p;
  if (inflate_raw(plain, &len, raw.p, &used))
    goto done;
  if (get(pdf, d, "/DecodeParms", &parms)) {
    parms.p = parms.e = d.e;
  } else if (parms.p < parms.e && *parms.p == '[') {
    parms.p = space(parms.p + 1, parms.e);
    if (resolve(pdf, &parms))
      goto done;
  }
  predictor = get_number(pdf, parms, "/Predictor", 1);
  columns   = get_number(pdf, parms, "/Columns", 1);
  colours   = get_number(pdf, parms, "/Colors", 1);
  bits      = get_number(pdf, parms, "/BitsPerComponent", 8);
  if (predictor < 2) {
    sbuf_mem(out, (char *)plain, len);
    ok = 0;
  } else if (predictor >= 10 && columns > 0 && colours > 0 && colours <= 32 && bits > 0
             && bits <= 16 && columns < 1 << 20) {
    ok = unpredict(out, plain, len, (columns * colours * bits + 7) / 8, MAX(1, colours * bits / 8));
  }
done:
  free(plain);
  return ok;
}

/* the stream n, which packs other objects */
static struct packed *
unpack(struct pdf *pdf, long n)
{
  struct packed *s;
  struct span    d;
  size_t         i;

  for (i = 0; i < pdf->npacked; i++)
    if (pdf->packed[i]->number == n)
      return pdf->packed[i];
  if (n < 0 || n >= pdf->nentries || pdf->entries[n].how != AT || object(pdf, n, &d))
    return NULL;
  s         = emalloc(sizeof(*s));
  s->number = n;
  s->first  = get_number(pdf, d, "/First", -1);
  s->n      = get_number(pdf, d, "/N", -1);
  sbuf_init(&s->data);
  if (s->first < 0 || s->n < 0 || decode(pdf, d, &s->data) || s->first > sbuf_len(&s->data)) {
    sbuf_done(&s->data);
    free(s);
    return NULL;
  }
  pdf->packed = ereallocarray(pdf->packed, pdf->npacked + 1, sizeof(pdf->packed[0]));
  return pdf->packed[pdf->npacked++] = s;
}

static int
object(struct pdf *pdf, long number, struct span *v)
{
  struct entry *e;

  if (number < 0 || number >= pdf->nentries)
    return -1;
  e = &pdf->entries[number];
  if (e->how == AT) {
    long n, generation;
    P    p;

    if (e->where < 0 || e->where >= pdf->end - pdf->data)
      return -1;
    p = integer(pdf->data + e->where, pdf->end, &n);
    if (!p || !(p = integer(p, pdf->end, &generation)))
      return -1;
    p = space(p, pdf->end);
    if (!at_mark(p, pdf->end, "obj"))
      return -1;
    v->p = space(p + 3, pdf->end);
    v->e = pdf->end;
    return 0;
  }
  if (e->how == PACKED) {
    struct packed *s = unpack(pdf, e->where);
    P              p, end;
    long           i, n, offset = -1;

    if (!s || e->index < 0 || e->index >= s->n)
      return -1;
    p   = (P)sbuf_buf(&s->data);
    end = p + sbuf_len(&s->data);
    for (i = 0; i <= e->index; i++)
      if (!(p = integer(p, end, &n)) || !(p = integer(p, end, &offset)))
        return -1;
    if (offset < 0 || offset > sbuf_len(&s->data) - s->first)
      return -1;
    v->p = space((P)sbuf_buf(&s->data) + s->first + offset, end);
    v->e = end;
    return 0;
  }
  return -1;
}

/* notes where an object is, unless a newer table has */
static void
locate(struct pdf *pdf, long number, int how, long where, int index)
{
  if (number < 0 || number >= OBJECTS)
    return;
  if (number >= pdf->nentries) {
    long n = MIN((number + 64) * 2, OBJECTS);

    pdf->entries  = erecallocarray(pdf->entries, pdf->nentries, n, sizeof(pdf->entries[0]));
    pdf->nentries = n;
  }
  if (pdf->entries[number].how == UNKNOWN)
    pdf->entries[number] = (struct entry){how, where, index};
}

/* a table of numbers of the file, and the trailer after it, or NULL */
static P
table(struct pdf *pdf, P p)
{
  long first, count, i, offset, generation;
  P    q;

  while ((q = integer(p, pdf->end, &first)) && (q = integer(q, pdf->end, &count))) {
    p = q;
    for (i = 0; i < count; i++) {
      if (!(p = integer(p, pdf->end, &offset)) || !(p = integer(p, pdf->end, &generation)))
        return NULL;
      p = space(p, pdf->end);
      if (p >= pdf->end)
        return NULL;
      locate(pdf, first + i, *p == 'n' ? AT : NONE, offset, 0);
      p++;
    }
  }
  p = space(p, pdf->end);
  return at_mark(p, pdf->end, "trailer") ? space(p + 7, pdf->end) : NULL;
}

/* a table of numbers which is a stream of its own, its dictionary being the trailer */
static int
packed_table(struct pdf *pdf, P p, struct span *trailer)
{
  struct sbuf          data;
  struct span          d, w, index;
  const unsigned char *s, *end;
  long                 n, width[3], first = 0, count, i;
  int                  k;

  if (!(p = integer(p, pdf->end, &n)) || !(p = integer(p, pdf->end, &n)))
    return -1;
  p = space(p, pdf->end);
  if (!at_mark(p, pdf->end, "obj"))
    return -1;
  d = (struct span){space(p + 3, pdf->end), pdf->end};
  if (lookup(d, "/W", &w) || *w.p != '[')
    return -1;
  for (p = w.p + 1, k = 0; k < 3; k++)
    if (!(p = integer(p, w.e, &width[k])) || width[k] > 8)
      return -1;
  if (!lookup(d, "/Index", &index) && *index.p == '[')
    index.p++;
  else
    index.p = NULL;
  count = get_number(pdf, d, "/Size", 0);
  sbuf_init(&data);
  if (decode(pdf, d, &data)) {
    sbuf_done(&data);
    return -1;
  }
  s   = (P)sbuf_buf(&data);
  end = s + sbuf_len(&data);
  for (;;) {
    if (index.p) { /* pairs of the first number and how many */
      P q = integer(index.p, index.e, &first);

      if (!q || !(q = integer(q, index.e, &count)))
        break;
      index.p = q;
    }
    for (i = 0; i < count && end - s >= width[0] + width[1] + width[2]; i++) {
      long field[3] = {1, 0, 0}; /* the kind when it is left out */

      for (k = 0; k < 3; k++) {
        long v = 0, j;

        for (j = 0; j < width[k]; j++)
          v = (v << 8) | *s++;
        if (width[k])
          field[k] = v;
      }
      locate(
          pdf,
          first + i,
          field[0] == 1   ? AT
          : field[0] == 2 ? PACKED
                          : NONE,
          field[1],
          field[2]
      );
    }
    if (!index.p)
      break;
  }
  sbuf_done(&data);
  *trailer = d;
  return 0;
}

/* reads every table of the file, the newest first. NULL, or what is wrong */
static const char *
tables(struct pdf *pdf)
{
  long offset = -1, n;
  P    p;
  int  sections;

  for (p = pdf->end - 9; p >= pdf->data && !at_mark(p, pdf->end, "startxref"); p--)
    ;
  if (p < pdf->data || !integer(p + 9, pdf->end, &offset))
    return "it is no PDF, or is cut short";
  for (sections = 0; offset >= 0 && sections < NESTED; sections++) {
    struct span trailer, v;

    if (offset >= pdf->end - pdf->data)
      return "its table of objects is damaged";
    p = space(pdf->data + offset, pdf->end);
    if (at_mark(p, pdf->end, "xref")) {
      if (!(p = table(pdf, p + 4)))
        return "its table of objects is damaged";
      trailer = (struct span){p, pdf->end};
      /* a file for old readers too has the rest in a stream */
      if (!lookup(trailer, "/XRefStm", &v) && integer(v.p, v.e, &n) && n < pdf->end - pdf->data) {
        struct span other;

        if (packed_table(pdf, pdf->data + n, &other))
          return "its table of objects cannot be read";
      }
    } else if (packed_table(pdf, p, &trailer)) {
      return "its table of objects cannot be read";
    }
    if (!pdf->trailer.p)
      pdf->trailer = trailer;
    offset = !lookup(trailer, "/Prev", &v) && integer(v.p, v.e, &n) ? n : -1;
  }
  return NULL;
}

/* the number the object has in the file written, which is queued to be copied */
static int
renumber(struct pdf *pdf, long number)
{
  if (number < 0 || number >= pdf->nentries)
    return 0;
  if (!pdf->renumbered[number]) {
    pdf->renumbered[number] = pdf->sink->number();
    if (pdf->nqueue == pdf->queue_sz) {
      pdf->queue_sz = pdf->queue_sz ? 2 * pdf->queue_sz : 64;
      pdf->queue    = ereallocarray(pdf->queue, pdf->queue_sz, sizeof(pdf->queue[0]));
    }
    pdf->queue[pdf->nqueue++] = number;
  }
  return pdf->renumbered[number];
}

/* the value at v, its references given the numbers of the file written */
static void
copy(struct pdf *pdf, struct span v, struct sbuf *out)
{
  P end = value(v.p, v.e, 0), p = space(v.p, end), q;

  while (p < end) {
    long n;

    if ((q = reference(p, end, &n))) {
      int to = renumber(pdf, n);

      if (to)
        sbuf_printf(out, "%d 0 R ", to);
      else
        sbuf_append(out, "null ");
    } else {
      q = token(p, end);
      sbuf_mem(out, (const char *)p, q - p);
      sbuf_add(out, ' ');
    }
    p = space(q, end);
  }
}

/* copies what is queued, and what that refers to */
static void
copy_queued(struct pdf *pdf)
{
  struct sbuf body;
  size_t      i;

  sbuf_init(&body);
  for (i = 0; i < pdf->nqueue; i++) {
    long        n = pdf->queue[i];
    struct span v, raw, type, key;
    P           p, val;

    sbuf_cut(&body, 0);
    /* a page named by what is copied would bring the whole document along */
    if (object(pdf, n, &v)
        || (!lookup(v, "/Type", &type)
            && (type.e = token(type.p, type.e), is(type, "/Page") || is(type, "/Pages")))) {
      sbuf_append(&body, "null");
    } else if (!stream(pdf, v, &raw)) {
      sbuf_append(&body, "<< ");
      p = space(v.p, v.e) + 2;
      while (entry(&p, v.e, &key, &val)) {
        if (is(key, "/Length"))
          continue;
        sbuf_mem(&body, (const char *)key.p, key.e - key.p);
        sbuf_add(&body, ' ');
        copy(pdf, (struct span){val, v.e}, &body);
      }
      sbuf_printf(&body, "/Length %d >>\nstream\n", (int)(raw.e - raw.p));
      sbuf_mem(&body, (const char *)raw.p, raw.e - raw.p);
      sbuf_append(&body, "\nendstream");
    } else {
      copy(pdf, v, &body);
    }
    pdf->sink->object(pdf->renumbered[n], sbuf_buf(&body), sbuf_len(&body));
  }
  sbuf_done(&body);
}

/* the rectangle at v */
static int
rectangle(struct pdf *pdf, struct span v, double box[4])
{
  P   p;
  int i;

  if (v.p >= v.e || *v.p != '[')
    return -1;
  for (p = v.p + 1, i = 0; i < 4; i++) {
    struct span n = {space(p, v.e), v.e};
    char        buf[32];
    size_t      len;

    p = value(n.p, v.e, 0);
    if (resolve(pdf, &n))
      return -1;
    len = MIN((size_t)(token(n.p, n.e) - n.p), sizeof(buf) - 1);
    memcpy(buf, n.p, len);
    buf[len] = '\0';
    box[i]   = strtod(buf, NULL);
  }
  for (i = 0; i < 2; i++) { /* any two opposite corners */
    if (box[i] > box[i + 2]) {
      double t   = box[i];
      box[i]     = box[i + 2];
      box[i + 2] = t;
    }
  }
  return box[2] > box[0] && box[3] > box[1] ? 0 : -1;
}

/* fills the form from the first page. NULL, or what is wrong */
static const char *
first_page(struct pdf *pdf, struct form *f)
{
  struct span node, v, media = {0}, crop = {0}, resources = {0}, contents;
  long        turn = 0;
  int         depth;

  if (!lookup(pdf->trailer, "/Encrypt", &v))
    return "it is encrypted";
  if (get(pdf, pdf->trailer, "/Root", &node) || get(pdf, node, "/Pages", &node))
    return "it has no pages";
  /* down the first branch of the tree of pages, which hands down what it says */
  for (depth = 0;; depth++) {
    if (!get(pdf, node, "/MediaBox", &v))
      media = v;
    if (!get(pdf, node, "/CropBox", &v))
      crop = v;
    if (!get(pdf, node, "/Resources", &v))
      resources = v;
    if (!get(pdf, node, "/Rotate", &v)) {
      int neg = v.p < v.e && *v.p == '-';

      if (integer(v.p + neg, v.e, &turn) && neg)
        turn = -turn;
    }
    if (get(pdf, node, "/Kids", &v))
      break;
    if (depth >= NESTED || *v.p != '[')
      return "its tree of pages is damaged";
    node.p = space(v.p + 1, v.e);
    node.e = v.e;
    if (node.p >= node.e || *node.p == ']' || resolve(pdf, &node))
      return "it has no pages";
  }
  if (rectangle(pdf, crop.p ? crop : media, f->box))
    return "its page has no size";
  f->turn = (int)(((turn % 360) + 360) % 360);
  if (resources.p) {
    sbuf_append(&f->dict, "  /Resources ");
    copy(pdf, resources, &f->dict);
    sbuf_add(&f->dict, '\n');
  }
  if (lookup(node, "/Contents", &contents))
    return NULL; /* an empty page */
  v = contents;
  if (resolve(pdf, &v))
    return "its page is damaged";
  if (v.p < v.e && *v.p == '[') { /* several streams, which are joined */
    P p = space(v.p + 1, v.e);

    while (p < v.e && *p != ']') {
      struct span part = {p, v.e};

      p = space(value(p, v.e, 0), v.e);
      if (resolve(pdf, &part) || decode(pdf, part, &f->content))
        return "its page is packed in a way not read here";
      sbuf_add(&f->content, '\n');
    }
  } else { /* one stream is taken as it is packed */
    static const char *const kept[] = {"/Filter", "/DecodeParms"};
    struct span              raw, k;
    size_t                   i;

    if (stream(pdf, v, &raw))
      return "its page is damaged";
    sbuf_mem(&f->content, (const char *)raw.p, raw.e - raw.p);
    for (i = 0; i < LEN(kept); i++) {
      if (!get(pdf, v, kept[i], &k)) {
        sbuf_printf(&f->dict, "  %s ", kept[i]);
        copy(pdf, k, &f->dict);
        sbuf_add(&f->dict, '\n');
      }
    }
  }
  return NULL;
}

const char *
form_read(struct form *f, const unsigned char *data, size_t len, const struct sink *sink)
{
  struct pdf  pdf = {.data = data, .end = data + len, .sink = sink};
  const char *why = tables(&pdf);
  size_t      i;

  if (!why) {
    pdf.renumbered = ecalloc(pdf.nentries + 1, sizeof(pdf.renumbered[0]));
    why            = first_page(&pdf, f);
    copy_queued(&pdf);
  }
  for (i = 0; i < pdf.npacked; i++) {
    sbuf_done(&pdf.packed[i]->data);
    free(pdf.packed[i]);
  }
  free(pdf.packed);
  free(pdf.entries);
  free(pdf.renumbered);
  free(pdf.queue);
  return why;
}
#endif
