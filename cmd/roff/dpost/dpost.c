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
/* dpost: draws the pages troff describes. this file reads the description and says what is asked of
 * the writer of a format */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "post.h"

struct cursor at;
struct job    job = {
       .width = 2100, .height = 2970, .linewidth = 40, .copies = 1, .up = 1, .magnify = 1
};

const char *const info_keys[NINFO] = {"Title", "Author", "Subject", "Keywords", "Creator"};
const char       *info[NINFO]      = {[INFO_CREATOR] = "troff"};

static const struct backend *backend;
/* the one of the page being read: nothing happens on a page -o passes over */
static const struct backend *out;
static const struct backend  nowhere = {.name = ""};
static int                   failed;

static const char *fontdir = ROFF_FONTS;
static char       *device; /* what x T of the input names */
static int         resolution, begun;

/* the variables of -d, set once the document has begun */
static const char **sets;
static size_t       nsets;

/* the pages of -o, all of them when there are none */
static struct range {
  int first, last;
}            *ranges;
static size_t nranges;

/* the numbers the input gives the pages written, in their order */
static int   *numbers;
static size_t npages, pages_sz;
static int    inpage;

/* what no page comes near, so that sums and products of positions and sizes stay within an int */
enum { FAR = 1 << 26, LARGE = 1 << 14 };

#if FEATURE_DPOST_LINKS
static struct places {
  struct dest *d;
  size_t       n, sz;
} names, marks;
#endif

/* how far all is moved, in units of the device */
static int    shift_h, shift_v;
static double shift_x, shift_y; /* in inches, as -x and -y take it */

void
post_failed(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  xvprintf(fmt, ap);
  va_end(ap);
  failed = 1;
}

int
post_number(const char *name, const char *value)
{
  char *end;
  long  n = strtol(value, &end, 10);

  if (end == value || *end || n < 0 || n > INT_MAX) {
    post_failed("%s takes a number, not %s\n", name, value);
    return -1;
  }
  return (int)n;
}

int
post_readfile(struct sbuf *sb, const char *path)
{
  char    buf[1 << 14];
  ssize_t n  = 0;
  int     fd = strcmp(path, "-") ? open(path, O_RDONLY) : 0;

  while (fd >= 0 && (n = read(fd, buf, sizeof(buf))) > 0)
    sbuf_mem(sb, buf, n);
  if (fd < 0 || n < 0)
    post_failed("read %s: %s\n", path, strerror(errno));
  if (fd > 0)
    close(fd);
  return fd < 0 || n < 0 ? -1 : 0;
}

void
post_string(struct sbuf *sb, const char *s)
{
  const char *p;
  char        c[GNLEN];
  char       *q = (char *)s;
  Rune        r;

  for (p = s; *p && !(*p & 0x80); p++)
    ;
  if (!*p) {
    sbuf_add(sb, '(');
    for (p = s; *p; p++) {
      if (strchr("()\\", *p))
        sbuf_add(sb, '\\');
      sbuf_add(sb, *p);
    }
    sbuf_add(sb, ')');
    return;
  }
  /* utf-16 after its byte order mark */
  sbuf_append(sb, "<FEFF");
  while (utf8read(&q, c)) {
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
  sbuf_add(sb, '>');
}

void
post_name(struct sbuf *sb, const char *s)
{
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;

    if (c > ' ' && c < 0x7f && !strchr("()<>[]{}/%#", c))
      sbuf_add(sb, c);
    else
      sbuf_printf(sb, "#%02X", c);
  }
}

/* the input: one file at a time, held whole */
static struct {
  const char *name, *p, *end;
  long        line;
} in;

static void
complain(const char *fmt, ...)
{
  char    msg[256];
  va_list ap;

  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  post_failed("%s:%ld: %s\n", in.name, in.line, msg);
}

static int
peek(void)
{
  return in.p < in.end ? (unsigned char)*in.p : EOF;
}

static int
next(void)
{
  int c = peek();

  if (c != EOF) {
    in.p++;
    in.line += c == '\n';
  }
  return c;
}

static void
blanks(void)
{
  while (peek() == ' ' || peek() == '\t')
    in.p++;
}

static void
skipline(void)
{
  int c;

  while ((c = next()) != EOF && c != '\n')
    ;
}

/* whether the line has no more to say */
static int
ended(void)
{
  blanks();
  return peek() == '\n' || peek() == EOF;
}

/* 0 and a number, or -1 when none comes next */
static int
number(int *n)
{
  long long v = 0;
  int       neg;

  blanks();
  neg = peek() == '-';
  if (peek() == '-' || peek() == '+')
    in.p++;
  if (peek() < '0' || peek() > '9') {
    *n = 0;
    return -1;
  }
  while (peek() >= '0' && peek() <= '9') {
    v = v * 10 + (next() - '0');
    if (v > FAR)
      v = FAR;
  }
  *n = (int)(neg ? -v : v);
  return 0;
}

static int
need(void)
{
  int n;

  if (number(&n))
    complain("a number is missing");
  return n;
}

/* the next word, in a buffer which lasts until the next one */
static const char *
word(void)
{
  static struct sbuf sb;

  sbuf_cut(&sb, 0);
  blanks();
  while (peek() != EOF && !isspace(peek()))
    sbuf_add(&sb, next());
  return sbuf_buf(&sb);
}

/* one character of utf-8 */
static const char *
character(void)
{
  static char c[8];
  int         lead = next(), n = 1;

  if (lead == EOF)
    return "";
  c[0] = lead;
  if ((lead & 0xe0) == 0xc0)
    n = 2;
  else if ((lead & 0xf0) == 0xe0)
    n = 3;
  else if ((lead & 0xf8) == 0xf0)
    n = 4;
  for (lead = 1; lead < n && (peek() & 0xc0) == 0x80; lead++)
    c[lead] = next();
  c[lead] = '\0';
  return c;
}

static int
within(long long n, int bound)
{
  return (int)(n > bound ? bound : n < -bound ? -bound : n);
}

static void
move(int h, int v)
{
  at.h = within((long long)at.h + h, FAR);
  at.v = within((long long)at.v + v, FAR);
}

/* a glyph no font has is said once for each name */
static void
missing(const char *name)
{
  static struct dict *said;

  if (!said)
    said = dict_make(1);
  if (dict_get(said, (char *)name) < 0) {
    dict_put(said, (char *)name, 1);
    complain("the font has no glyph %s", name);
  }
}

static void
glyph(struct glyph *g, const char *name)
{
  if (!out->glyph)
    return;
  if (!g && !out->shows_names)
    missing(name);
  else
    out->glyph(g, name);
}

static void
named(const char *name)
{
  struct glyph *g = NULL;

  if (at.font && *name)
    g = strncmp("GID=", name, 4) ? font_find(at.font, (char *)name)
                                 : font_glyph(at.font, (char *)name + 4);
  glyph(g, name);
}

static void
draw_line(void)
{
  int h, v;

  while (!number(&h) && !number(&v)) {
    if (out->line)
      out->line(h, v);
    move(h, v);
  }
}

static void
draw_arc(void)
{
  int h1, v1, h2, v2;

  if (number(&h1) || number(&v1) || number(&h2) || number(&v2))
    return;
  if (out->arc)
    out->arc(h1, v1, h2, v2);
  move(h1 + h2, v1 + v2);
}

static void
spline_piece(int h1, int v1, int h2, int v2)
{
  if (out->spline)
    out->spline(h1, v1, h2, v2);
  move(h1, v1);
}

static void
draw_spline(void)
{
  int h1, v1, h2, v2;

  if (number(&h1) || number(&v1))
    return;
  if (ended()) { /* one step is a straight line */
    if (out->line)
      out->line(h1, v1);
    move(h1, v1);
    return;
  }
  while (!number(&h2) && !number(&v2)) {
    spline_piece(h1, v1, h2, v2);
    h1 = h2;
    v1 = v2;
  }
  spline_piece(h1, v1, 0, 0);
}

/* a polygon: pieces of lines, splines after ~ and arcs after a */
static void
draw_polygon(void)
{
  int kind = 'l';

  while (!ended()) {
    if (peek() != '-' && peek() != '+' && !isdigit(peek())) {
      kind = next();
      word();
      continue;
    }
    if (kind == 'l')
      draw_line();
    else if (kind == '~')
      draw_spline();
    else if (kind == 'a')
      draw_arc();
    else
      return;
  }
}

static void
draw(void)
{
  int c = next(), w, h;

  if (c == 't') {
    w = need();
    if (out->thickness)
      out->thickness(w);
    return;
  }
  if (!c || !strchr("lLcCeEaApP~", c)) {
    complain("D%c draws nothing known", c);
    return;
  }
  if (out->path)
    out->path();
  switch (tolower(c)) {
    case 'l':
      w = need();
      h = need();
      if (out->line)
        out->line(w, h);
      move(w, h);
      break;
    case 'c':
    case 'e':
      w = need();
      h = tolower(c) == 'e' ? need() : w;
      if (out->ellipse)
        out->ellipse(w, h);
      move(w, 0);
      break;
    case 'a':
      draw_arc();
      break;
    case '~':
      draw_spline();
      break;
    case 'p':
      draw_polygon();
      break;
  }
  if (out->stroke)
    out->stroke(c == 'p' || c == 'P', c == 'E' || c == 'C' || c == 'P');
}

#if FEATURE_DPOST_PICTURES || FEATURE_DPOST_LINKS || FEATURE_DPOST_DOCINFO || FEATURE_DPOST_SETTINGS
/* the argument of a request: a word, or a string in quotes which two quotes stand for in. the
 * caller frees it */
static char *
argument(const char **s)
{
  struct sbuf *sb = sbuf_make();
  const char  *p  = *s;

  while (*p == ' ')
    p++;
  if (*p == '"') {
    for (p++; *p && (*p != '"' || p[1] == '"'); p++) {
      p += *p == '"';
      sbuf_add(sb, *p);
    }
    p += *p == '"';
  } else {
    while (*p && *p != ' ')
      sbuf_add(sb, *p++);
  }
  *s = p;
  return sbuf_take(sb);
}
#endif

static void
set(const char *name, const char *value)
{
  if (!backend->set || backend->set(name, value))
    post_failed("%s knows no %s of %s\n", backend->noun, name, value);
}

static void
x_code(const char *request, const char *arg)
{
  if (!backend->code)
    post_failed("%s cannot run PostScript\n", backend->noun);
  else if (out->code)
    out->code(request, arg);
}

#if FEATURE_DPOST_ROTATE
static void
x_rotate(const char *request, const char *arg)
{
  (void)request;
  if (out->turn)
    out->turn(atoi(arg));
}
#endif

#if FEATURE_DPOST_PICTURES
static void
x_picture(const char *request, const char *arg)
{
  char *path = argument(&arg);
  int   w = 0, h = 0, n;

  n = sscanf(arg, "%d %d", &w, &h);
  if (n < 2)
    h = 0;
  if (!*path)
    complain("\\X'%s' names no file", request);
  else if (!backend->picture)
    post_failed("%s cannot show the picture %s\n", backend->noun, path);
  else if (strcmp(request, backend->pictures))
    post_failed(
        "%s cannot hold the %s %s\n",
        backend->noun,
        strcmp(request, "eps") ? "PDF" : "PostScript",
        path
    );
  else if (out->picture)
    out->picture(path, w, h);
  free(path);
}
#endif

#if FEATURE_DPOST_LINKS
static void
x_link(const char *request, const char *arg)
{
  char *target = argument(&arg);
  int   w, h;

  (void)request;
  if (!*target || sscanf(arg, "%d %d", &w, &h) != 2)
    complain("\\X'link' takes a target, a width and a height");
  else if (out->link)
    out->link(target, w, h);
  free(target);
}

/* \X'name' and \X'mark': a text, the page it is on and how far down, and for a mark its level */
static void
x_place(const char *request, const char *arg)
{
  struct places *p = strcmp(request, "mark") ? &names : &marks;
  struct dest    d = {0};

  d.text = argument(&arg);
  if (!*d.text || sscanf(arg, "%d %d %d", &d.page, &d.off, &d.level) < 1) {
    complain("\\X'%s' takes a text and a page", request);
    free(d.text);
    return;
  }
  if (p->n == p->sz) {
    p->sz = p->sz ? 2 * p->sz : 64;
    p->d  = ereallocarray(p->d, p->sz, sizeof(p->d[0]));
  }
  p->d[p->n++] = d;
}
#endif

#if FEATURE_DPOST_DOCINFO
static void
x_info(const char *request, const char *arg)
{
  char *key = argument(&arg);
  int   i;

  (void)request;
  while (*arg == ' ')
    arg++;
  for (i = 0; i < NINFO && strcmp(key, info_keys[i]); i++)
    ;
  if (i < NINFO)
    info[i] = estrdup(arg);
  else
    weprintf("no document has a %s\n", key);
  free(key);
}
#endif

#if FEATURE_DPOST_SETTINGS
static void
x_set(const char *request, const char *arg)
{
  char *name = argument(&arg), *value = argument(&arg);

  (void)request;
  set(name, value);
  free(name);
  free(value);
}
#endif

static const struct request {
  const char *name;
  void (*run)(const char *request, const char *arg);
  int on_page; /* it puts something where the cursor is */
} requests[] = {
    {"PS", x_code, 1},
    {"ps", x_code, 1},
    {"BeginObject", x_code, 1},
    {"EndObject", x_code, 1},
#if FEATURE_DPOST_ROTATE
    {"rotate", x_rotate, 1},
#endif
#if FEATURE_DPOST_PICTURES
    {"eps", x_picture, 1},
    {"pdf", x_picture, 1},
#endif
#if FEATURE_DPOST_LINKS
    {"link", x_link, 1},
    {"name", x_place, 0},
    {"mark", x_place, 0},
#endif
#if FEATURE_DPOST_DOCINFO
    {"info", x_info, 0},
#endif
#if FEATURE_DPOST_SETTINGS
    {"set", x_set, 0},
#endif
};

/* x X request text */
static void
device_control(void)
{
  static struct sbuf line;
  char              *request = estrdup(word());
  const char        *arg;
  size_t             i;

  sbuf_cut(&line, 0);
  while (peek() != EOF && peek() != '\n')
    sbuf_add(&line, next());
  arg = sbuf_buf(&line);
  arg += *arg == ' ';
  for (i = 0; i < LEN(requests) && strcmp(request, requests[i].name); i++)
    ;
  if (i < LEN(requests) && !inpage && out == &nowhere && requests[i].on_page)
    complain("\\X'%s' comes before the first page", request);
  else if (i < LEN(requests))
    requests[i].run(request, arg);
  else if (*request && !strchr(request, ':')) /* one ending in a colon is for another device */
    weprintf("no \\X %s is known\n", request);
  free(request);
}

static void
init(void)
{
  size_t i;

  if (begun)
    return;
  if (!device)
    device = estrdup(ROFF_DEVICE);
  dev_open(fontdir, device);
  if (resolution && resolution != dev_res)
    eprintf(
        "the input counts %d units in an inch and the device %s %d\n", resolution, device, dev_res
    );
  shift_h = (int)lround(shift_x * dev_res);
  shift_v = (int)lround(shift_y * dev_res);
  begun   = 1;
  if (backend->begin)
    backend->begin();
  /* after the header, which sets what these may change */
  for (i = 0; i < nsets; i++) {
    char *name = estrdup(sets[i]), *value = strchr(name, '=');

    if (value) {
      *value++ = '\0';
      set(name, value);
    } else {
      post_failed("-d takes name=value, not %s\n", name);
    }
    free(name);
  }
}

static void
control(void)
{
  int c, n;

  c = *word();
  switch (c) {
    case 'T':
      free(device);
      device = estrdup(word());
      break;
    case 'r':
      resolution = need();
      break;
    case 'i':
      init();
      break;
    case 'f':
      n = need();
      dev_mount(n, word());
      break;
    case 'H':
      at.height = within(need(), LARGE);
      break;
    case 'S':
      at.slant = within(need(), 89);
      break;
    case 'X':
      if (!begun)
        complain("\\X comes before x init");
      else
        device_control();
      break;
    case 's': /* stop, pause and trailer end nothing that has to be done here */
    case 'p':
    case 't':
      break;
    default:
      complain("unknown command x %c", c);
  }
  skipline();
}

static void
endpage(void)
{
  if (inpage && out->pageend)
    out->pageend();
  if (inpage && out->sheetend && npages % job.up == 0)
    out->sheetend();
  inpage = 0;
}

static int
selected(int page)
{
  size_t i;

  for (i = 0; i < nranges; i++)
    if (page >= ranges[i].first && page <= ranges[i].last)
      return 1;
  return !nranges;
}

static void
newpage(int number)
{
  if (!begun)
    eprintf("%s:%ld: a page comes before x init\n", in.name, in.line);
  endpage();
  at.h   = shift_h;
  at.v   = shift_v;
  out    = selected(number) ? backend : &nowhere;
  inpage = 1;
  if (out == &nowhere)
    return;
  if (npages == pages_sz) {
    pages_sz = pages_sz ? 2 * pages_sz : 64;
    numbers  = ereallocarray(numbers, pages_sz, sizeof(numbers[0]));
  }
  numbers[npages++] = number;
  if (out->sheet && (npages - 1) % job.up == 0)
    out->sheet(number, post_sheet((int)npages));
  if (out->page)
    out->page(number, (int)npages);
}

static void
command(int c)
{
  int n;

  /* what is drawn or written needs a page to be on */
  if (!inpage && (isdigit(c) || (c && strchr("cCND", c)))) {
    complain("a page has not begun");
    skipline();
    return;
  }
  if (isdigit(c)) { /* two digits move right, and a character follows */
    n = (c - '0') * 10;
    c = next();
    if (!isdigit(c)) {
      complain("two digits and a character are cut short");
      return;
    }
    move(n + c - '0', 0);
    named(character());
    return;
  }
  switch (c) {
    case 's':
      n = need();
      if (n > 0)
        at.size = within(n, LARGE);
      break;
    case 'f':
      n = need();
      if (dev_font(n))
        at.font = dev_font(n);
      else
        complain("no font is mounted at %d", n);
      break;
    case 'H':
      at.h = need() + shift_h;
      break;
    case 'V':
      at.v = need() + shift_v;
      break;
    case 'h':
      move(need(), 0);
      break;
    case 'v':
      move(0, need());
      break;
    case 'c':
      named(character());
      break;
    case 'C':
      named(word());
      break;
    case 'N':
      n = need();
      {
        char name[16];

        snprintf(name, sizeof(name), "N %d", n);
        glyph(at.font ? font_code(at.font, n) : NULL, name);
      }
      break;
    case 'm':
#if FEATURE_DPOST_COLOR
      at.colour = clr_get(word());
#else
      complain("colours are not built in");
      word();
#endif
      break;
    case 'p':
      newpage(need());
      break;
    case 'w': /* a space between words: the move after it says how wide */
      break;
    case 'n': /* the end of a line */
      need();
      need();
      break;
    case 'D':
      draw();
      skipline();
      break;
    case 'x':
      control();
      break;
    case '#':
      skipline();
      break;
    default:
      complain("unknown command %c", c);
      skipline();
  }
}

static void
read_input(const char *path)
{
  struct sbuf sb;
  int         c;

  sbuf_init(&sb);
  if (!post_readfile(&sb, path)) {
    in.name = strcmp(path, "-") ? path : "<stdin>";
    in.p    = sbuf_buf(&sb);
    in.end  = in.p + sbuf_len(&sb);
    in.line = 1;
    while ((c = next()) != EOF)
      if (!isspace(c))
        command(c);
  }
  sbuf_done(&sb);
}

#if FEATURE_DPOST_LINKS
/* from the numbers of the input to those of the pages written */
static void
place(struct places *p, void (*write)(const struct dest *, size_t))
{
  size_t i, j;

  for (i = 0; i < p->n; i++) {
    for (j = 0; j < npages && numbers[j] != p->d[i].page; j++)
      ;
    p->d[i].page = j < npages ? (int)j + 1 : 0;
    p->d[i].off += shift_v;
  }
  if (p->n && write)
    write(p->d, p->n);
  for (i = 0; i < p->n; i++)
    free(p->d[i].text);
  free(p->d);
}
#endif

static void
finish(void)
{
  endpage();
  if (!begun)
    return;
  /* the last sheet may have room left */
  if (backend->sheetend && npages % job.up)
    backend->sheetend();
#if FEATURE_DPOST_LINKS
  place(&names, backend->names);
  place(&marks, backend->marks);
#endif
  if (backend->end)
    backend->end();
}

void
post_paper(int *width, int *height)
{
  *width  = (job.width * 72 + 127) / 254;
  *height = (job.height * 72 + 127) / 254;
}

int
post_sheet(int page)
{
  return (page - 1) / job.up + 1;
}

/* the pages of a sheet are in rows, filled from the top left, with as many across as
 * down or one more. the sheet is turned when that leaves them larger */
void
post_lay(int page, double m[6])
{
  const double edge = 5; /* room for the lines around the pages */
  int          i    = (page - 1) % job.up;
  int          w, h, across = 1, down, turned;
  double       free_w, free_h, upright, sideways, scale, x, y;

  if (job.up == 1) {
    m[0] = m[3] = 1;
    m[1] = m[2] = m[4] = m[5] = 0;
    return;
  }
  post_paper(&w, &h);
  while (across * across < job.up)
    across++;
  down = (job.up + across - 1) / across;
  if (w > h) {
    int t  = across;
    across = down;
    down   = t;
  }
  free_w   = w - 2 * edge;
  free_h   = h - 2 * edge;
  upright  = MIN(free_w / ((double)across * w), free_h / ((double)down * h));
  sideways = MIN(free_h / ((double)across * w), free_w / ((double)down * h));
  turned   = sideways > upright;
  scale    = turned ? sideways : upright;
  /* from the lower left corner of the sheet as it is read */
  x = ((turned ? free_h : free_w) - across * scale * w) / 2 + (i % across) * scale * w;
  y = ((turned ? free_w : free_h) - down * scale * h) / 2 + (down - 1 - i / across) * scale * h;
  if (turned) { /* a quarter turn, with the tops of the pages to the left of the paper */
    m[0] = m[3] = 0;
    m[1]        = scale;
    m[2]        = -scale;
    m[4]        = w - edge - y;
    m[5]        = edge + x;
  } else {
    m[0] = m[3] = scale;
    m[1] = m[2] = 0;
    m[4]        = edge + x;
    m[5]        = edge + y;
  }
}

void
post_onsheet(int page, double *x, double *y)
{
  double m[6], px = *x, py = *y;

  post_lay(page, m);
  *x = m[0] * px + m[2] * py + m[4];
  *y = m[1] * px + m[3] * py + m[5];
}

int
post_place(int page, int down, double *x, double *y)
{
  double m[6];
  int    w, h;

  post_paper(&w, &h);
  *x = 0;
  *y = h - down * job.magnify * 72 / dev_res;
  post_onsheet(page, x, y);
  /* a turned page reads across the sheet, which is then shown from its top */
  post_lay(page, m);
  if (m[1] != 0)
    *y = h;
  return post_sheet(page);
}

/* -o: pages and ranges of them, such as 1,3-5,-2,8- */
static void
page_list(const char *s)
{
  const char *arg = s;

  while (*s) {
    struct range r = {1, INT_MAX};
    char        *end;

    if (isdigit((unsigned char)*s)) {
      r.first = r.last = (int)strtol(s, &end, 10);
      s                = end;
    } else if (*s != '-') {
      eprintf("%s is no list of pages\n", arg);
    }
    if (*s == '-') {
      s++;
      r.last = INT_MAX;
      if (isdigit((unsigned char)*s)) {
        r.last = (int)strtol(s, &end, 10);
        s      = end;
      }
    }
    if (*s && *s != ',')
      eprintf("%s is no list of pages\n", arg);
    s += *s == ',';
    ranges            = ereallocarray(ranges, nranges + 1, sizeof(ranges[0]));
    ranges[nranges++] = r;
  }
}

static double
inches(const char *s)
{
  char  *end;
  double d = strtod(s, &end);

  if (end == s || *end || !(d > -1000 && d < 1000))
    eprintf("%s is no number of inches\n", s);
  return d;
}

#if FEATURE_DPOST_PAPER
static const struct {
  const char *name;
  int         w, h;
} papers[] = {
    {"letter", 2159, 2794},
    {"legal", 2159, 3556},
    {"ledger", 4318, 2794},
    {"tabloid", 2794, 4318},
};

/* a paper by name, by iso size (a4, b5, c6) or as WxH in tenths of a millimetre. -1 when it is none
 */
static int
paper(const char *s)
{
  static const struct {
    char series;
    int  w, h; /* of the size 0, in hundredths of a millimetre */
  } iso[] = {{'a', 8410, 11890}, {'b', 10000, 14140}, {'c', 9170, 12970}};
  size_t i;
  int    n, w, h;
  char   end;

  for (i = 0; i < LEN(papers); i++) {
    if (!strcmp(papers[i].name, s)) {
      job.width  = papers[i].w;
      job.height = papers[i].h;
      return 0;
    }
  }
  if (sscanf(s, "%dx%d%c", &w, &h, &end) == 2 && w > 0 && h > 0) {
    job.width  = w;
    job.height = h;
    return 0;
  }
  for (i = 0; i < LEN(iso); i++) {
    if (tolower((unsigned char)s[0]) != iso[i].series || !isdigit((unsigned char)s[1]) || s[2])
      continue;
    n          = s[1] - '0';
    w          = ((n & 1) ? iso[i].h : iso[i].w) >> ((n + 1) >> 1);
    h          = ((n & 1) ? iso[i].w : iso[i].h) >> (n >> 1);
    job.width  = w - w % 10;
    job.height = h - h % 10;
    return 0;
  }
  return -1;
}
#endif

static const struct backend *const backends[] = {
#if FEATURE_DPOST_PDF
    &pdf_backend, /* the first is what is written when -f names none */
#endif
    &ps_backend,
    &txt_backend,
};

// ?man dpost: draw the pages troff describes
// ?man Dpost reads the output of troff(1), from the files or the standard input,
// ?man and writes the document as PostScript, or as the text of a terminal, which
// ?man takes the input of a terminal device such as term. The device whose fonts
// ?man it loads is the one the input names.
// ?man
// ?man Text shows straight lines, boxes and arrow heads as the characters which
// ?man draw them, round shapes and curves as near as those allow, and no fill,
// ?man weight or turn.
// ?man
#if FEATURE_DPOST_PDF
// ?man A PDF is written too, with -f pdf, and is what is written when -f names no
// ?man format. It cannot be made from the fonts of a terminal, which name no
// ?man typeface.
// ?man
#endif
// ?man The requests of \X are these. Each format says what it cannot do.
// ?man
// ?man `ps text`, `BeginObject text`, `EndObject text`
// ?man : PostScript, as it is.
// ?man
#if FEATURE_DPOST_ROTATE
// ?man `rotate degrees`
// ?man : Turn what follows, until rotate 0.
// ?man
#endif
#if FEATURE_DPOST_PICTURES
// ?man `eps file width height`
// ?man : Put the picture of an EPS file in PostScript, its lower left corner
// ?man here, of this size in units of the device. A size of 0 follows from the
// ?man other one.
// ?man
#endif
#if FEATURE_DPOST_PDF && FEATURE_DPOST_PICTURES
// ?man `pdf file width height`
// ?man : Put the first page of a PDF into a PDF, in the same way.
// ?man
#endif
#if FEATURE_DPOST_LINKS
// ?man `link target width height`
// ?man : A link from here to an address, or to a name after #.
// ?man `mark title page offset level`, `name label page offset`
// ?man : A bookmark, and a place a link can go to.
// ?man
#endif
#if FEATURE_DPOST_DOCINFO
// ?man `info key value`
// ?man : The Title, Author, Subject, Keywords or Creator of the document.
// ?man
#endif
#if FEATURE_DPOST_SETTINGS
// ?man `set name value`
// ?man : The same as -d. PDF and PostScript know linewidth, linecap and linejoin
// ?man too.
// ?man
#endif
// ?man -c copies: Print this many copies of each sheet.
// ?man -d name=value: Set a variable of the format. Text knows style: overstrike,
// ?man the default, writes bold and underlined characters over backspaces as
// ?man less(1) reads them, sgr writes them and the colours as a terminal takes
// ?man them, and none writes the characters alone.
// ?man -F dir: Read fonts from the directory.
// ?man -f format: Write the format named, such as ps or txt.
// ?man -l: Turn the paper to landscape.
// ?man -m factor: Magnify the pages by the factor, from their top left corner.
#if FEATURE_DPOST_GLYPH_NAMES
// ?man -g: In PostScript, draw every glyph by its name.
#endif
// ?man -n pages: Put this many pages on each sheet of paper, made small enough to
// ?man fit in rows, each with a line around it. The sheet is turned when that
// ?man leaves the pages larger. Text has no sheets.
// ?man -o list: Write only the pages listed, such as 1,3-5,8-, by the numbers
// ?man troff gives them.
#if FEATURE_DPOST_PAPER
// ?man -p paper: Use the paper named: a4, which is the default, another size of
// ?man the a, b and c series, letter, legal, ledger, tabloid, or a width and height
// ?man in tenths of a millimetre, such as 2100x2970.
#endif
#if FEATURE_DPOST_DOCINFO
// ?man -t title: Set the title of the document.
#endif
// ?man -w width: Draw lines this thick, in thousandths of an em. The default is 40.
// ?man -x inches: Move what is on each page this far to the right.
// ?man -y inches: Move what is on each page this far down.
// ?man ## ENVIRONMENT
// ?man ROFF_FONTS
// ?man : The directory of the fonts, when -F does not name one.
// ?man ## SEE ALSO
// ?man eqn(1), refer(1), troff(1)
// ?man ## DIAGNOSTICS
// ?man The exit status is 1 when a file or a font cannot be read, the input holds a
// ?man command dpost does not know or a glyph its font has not, or the format
// ?man cannot do what the input asks.
// ?man ## HISTORY
// ?man Dpost descends from neatpost, by Ali Gholami Rudi.
static void
usage(void)
{
  eprintf(
      "usage: %s [-l"
#if FEATURE_DPOST_GLYPH_NAMES
      "g"
#endif
      "] [-c copies] [-d name=value] [-F fontdir] [-f format] [-m factor] [-n pages] [-o list]"
#if FEATURE_DPOST_PAPER
      " [-p paper]"
#endif
#if FEATURE_DPOST_DOCINFO
      " [-t title]"
#endif
      " [-w width] [-x inches] [-y inches] [file ...]\n",
      argv0
  );
}

int
main(int argc, char *argv[])
{
  const char *format    = backends[0]->name;
  int         landscape = 0;
  size_t      i;

  setlocale(LC_CTYPE, ""); /* the widths of characters */
  if (getenv(ROFF_FONTS_ENV))
    fontdir = getenv(ROFF_FONTS_ENV);
  ARGBEGIN
  {
    case 'c':
      job.copies = estrtonum(EARGF(usage()), 1, 9999);
      break;
    case 'F':
      fontdir = EARGF(usage());
      break;
    case 'd':
      sets          = ereallocarray(sets, nsets + 1, sizeof(sets[0]));
      sets[nsets++] = EARGF(usage());
      break;
    case 'f':
      format = EARGF(usage());
      break;
    case 'l':
      landscape = 1;
      break;
    case 'm': {
      const char *s = EARGF(usage());
      char       *end;

      job.magnify = strtod(s, &end);
      if (end == s || *end || !(job.magnify > 0 && job.magnify < 1000))
        eprintf("%s is no factor to magnify by\n", s);
      break;
    }
#if FEATURE_DPOST_GLYPH_NAMES
    case 'g':
      job.glyph_names = 1;
      break;
#endif
    case 'n':
      job.up = estrtonum(EARGF(usage()), 1, 10000);
      break;
    case 'o':
      page_list(EARGF(usage()));
      break;
#if FEATURE_DPOST_PAPER
    case 'p': {
      const char *s = EARGF(usage());

      if (paper(s))
        eprintf("no paper is called %s\n", s);
      break;
    }
#endif
#if FEATURE_DPOST_DOCINFO
    case 't':
      info[INFO_TITLE] = EARGF(usage());
      break;
#endif
    case 'w':
      job.linewidth = estrtonum(EARGF(usage()), 0, 100000);
      break;
    case 'x':
      shift_x = inches(EARGF(usage()));
      break;
    case 'y':
      shift_y = inches(EARGF(usage()));
      break;
    default:
      usage();
  }
  ARGEND
  for (i = 0; i < LEN(backends) && strcmp(format, backends[i]->name); i++)
    ;
  if (i == LEN(backends))
    eprintf("no format is called %s\n", format);
  backend = backends[i];
  if (job.up > 1 && !backend->sheet)
    eprintf("%s cannot put several pages on a sheet\n", backend->noun);
  out = &nowhere;
  if (landscape) {
    int t      = job.width;
    job.width  = job.height;
    job.height = t;
  }
  if (!argc)
    read_input("-");
  for (; argc; argc--, argv++)
    read_input(*argv);
  finish();
  dev_close();
  free(sets);
  free(ranges);
  free(numbers);
  free(device);
  return fshut(stdout, "<stdout>") || failed;
}
