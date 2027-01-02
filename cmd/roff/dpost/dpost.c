/*
 * NEATPOST: NEATROFF'S POSTSCRIPT/PDF POSTPROCESSOR
 *
 * Copyright (C) 2013-2026 Ali Gholami Rudi <ali at rudi dot ir> et al.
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
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "post.h"

static const struct backend *backend;
static int                   failed;

#define ILNLEN 1024 /* line limit of input files */

static int ps_pagewidth  = 2100; /* of a4, in tenths of a millimetre */
static int ps_pageheight = 2970;
static int ps_linewidth  = 40; /* drawing line thickness in thousandths of an em */
static int o_pages;            /* output pages */

const char *const post_infokeys[NINFO]  = {"Title", "Author", "Subject", "Keywords", "Creator"};
char              post_info[NINFO][256] = {[INFO_CREATOR] = "Neatroff"};

/* the variables of -d, set once the document has begun */
static char **sets;
static size_t nsets;

/* bookmarks */
static char (*mark_desc)[256]; /* bookmark description */
static int *mark_page;         /* bookmark page */
static int *mark_offset;       /* bookmark offset */
static int *mark_level;        /* bookmark level */
static int  mark_n;            /* number of bookmarks */
static int  mark_sz;           /* allocated size of bookmark arrays */

/* named destinations */
static char (*name_desc)[64]; /* reference name */
static int *name_page;        /* reference page */
static int *name_offset;      /* reference offset */
static int  name_n;           /* number of references */
static int  name_sz;          /* allocated size of name arrays */

static int
next(void)
{
  return getc(stdin);
}

static void
back(int c)
{
  ungetc(c, stdin);
}

static int
utf8len(int c)
{
  if (~c & 0xc0) /* ASCII or invalid */
    return c > 0;
  if (~c & 0x20)
    return 2;
  if (~c & 0x10)
    return 3;
  if (~c & 0x08)
    return 4;
  return 1;
}

static int
nextutf8(char *s)
{
  int c = next();
  int l = utf8len(c);
  int i;
  if (c < 0)
    return 0;
  s[0] = c;
  for (i = 1; i < l; i++)
    s[i] = next();
  s[l] = '\0';
  return l;
}

/* skip blanks */
static void
nextskip(void)
{
  int c;
  do {
    c = next();
  } while (isspace(c));
  back(c);
}

static int
nextnum(void)
{
  int c;
  int n   = 0;
  int neg = 0;
  nextskip();
  while (1) {
    c = next();
    if (!n && (c == '-' || c == '+')) {
      neg = c == '-';
      continue;
    }
    if (!isdigit(c))
      back(c);
    if (c < 0 || !isdigit(c))
      break;
    n = n * 10 + c - '0';
  }
  return neg ? -n : n;
}

static int
readnum(int *n)
{
  int c;
  do {
    c = next();
  } while (c == ' ');
  back(c);
  if (c == '-' || c == '+' || (c >= '0' && c <= '9')) {
    *n = nextnum();
    return 0;
  }
  return 1;
}

static int
iseol(void)
{
  int c;
  do {
    c = next();
  } while (c == ' ');
  back(c);
  return c == '\n';
}

/* skip until the end of line */
static void
nexteol(void)
{
  int c;
  do {
    c = next();
  } while (c >= 0 && c != '\n');
}

static int
nextword(char *s, long sz)
{
  char *e = s + sz - 1;
  int   c;
  nextskip();
  c = next();
  while (c >= 0 && !isspace(c)) {
    if (s < e)
      *s++ = c;
    c = next();
  }
  if (c >= 0)
    back(c);
  *s = '\0';
  return s >= e;
}

/* read until eol */
static int
readln(char *s, long sz)
{
  char *e = s + sz - 1;
  int   c;
  c = next();
  while (c > 0 && c != '\n') {
    if (s < e)
      *s++ = c;
    c = next();
  }
  if (c == '\n')
    back(c);
  *s = '\0';
  return s >= e;
}

static void
postline(void)
{
  int h, v;
  while (!readnum(&h) && !readnum(&v))
    backend->drawl(h, v);
}

static void
postarc(void)
{
  int h1, v1, h2, v2;
  if (!readnum(&h1) && !readnum(&v1) && !readnum(&h2) && !readnum(&v2))
    backend->drawa(h1, v1, h2, v2);
}

static void
postspline(void)
{
  int h2, v2;
  int h1 = nextnum();
  int v1 = nextnum();
  if (iseol()) {
    backend->drawl(h1, v1);
    return;
  }
  while (!readnum(&h2) && !readnum(&v2)) {
    backend->draws(h1, v1, h2, v2);
    h1 = h2;
    v1 = v2;
  }
  backend->draws(h1, v1, 0, 0);
}

static void
postpoly(void)
{
  int l = 'l';
  int c;
  while (!iseol() && (l == 'l' || l == '~' || l == 'a')) {
    do {
      c = next();
    } while (c == ' ');
    back(c);
    if (c != '-' && c != '+' && (c < '0' || c > '9')) {
      l = c;
      while (c >= 0 && !isspace(c))
        c = next();
      continue;
    }
    if (l == 'l')
      postline();
    if (l == '~')
      postspline();
    if (l == 'a')
      postarc();
  }
}

static void
postdraw(void)
{
  int h1, v1;
  int c = next();
  if (c == 't') {
    backend->drawt(nextnum());
    nexteol();
    return;
  }
  backend->drawbeg();
  switch (tolower(c)) {
    case 'l':
      h1 = nextnum();
      v1 = nextnum();
      backend->drawl(h1, v1);
      break;
    case 'c':
      backend->drawc(nextnum());
      break;
    case 'e':
      h1 = nextnum();
      v1 = nextnum();
      backend->drawe(h1, v1);
      break;
    case 'a':
      postarc();
      break;
    case '~':
      postspline();
      break;
    case 'p':
      postpoly();
      break;
  }
  backend->drawend(c == 'p' || c == 'P', c == 'E' || c == 'C' || c == 'P');
  nexteol();
}

static int
strcut(char *dst, char **srcptr, long dstlen)
{
  char *dstend = dst + dstlen - 1;
  char *src    = *srcptr;
  while (*src == ' ' || *src == '\n')
    src++;
  if (src[0] == '"') {
    src++;
    while (*src && (src[0] != '"' || src[1] == '"')) {
      if (*src == '"')
        src++;
      *(dst < dstend ? dst++ : dst) = *src++;
    }
    if (*src == '"')
      src++;
  } else {
    while (*src && *src != ' ' && *src != '\n')
      *(dst < dstend ? dst++ : dst) = *src++;
  }
  *dst    = '\0';
  *srcptr = src;
  return dst >= dstend;
}

static void
postps(void)
{
  char cmd[ILNLEN];
  char arg[ILNLEN];
  if (nextword(cmd, sizeof(cmd)) || readln(arg, sizeof(arg)))
    return;
  if (!strcmp("PS", cmd) || !strcmp("ps", cmd)) {
    if (backend->out)
      backend->out("%s\n", arg);
    else
      post_failed("%s cannot run PostScript\n", backend->name);
  } else if (!strcmp("BeginObject", cmd) || !strcmp("EndObject", cmd)) {
    if (!backend->drawmbeg)
      post_failed("%s cannot run PostScript\n", backend->name);
    else if (*cmd == 'B')
      backend->drawmbeg(arg);
    else
      backend->drawmend(arg);
  } else if (!strchr(cmd, ':') /* a word ending in one names the device it is for, not this */
             && strcmp("rotate", cmd) && strcmp("eps", cmd) && strcmp("pdf", cmd)
             && strcmp("name", cmd) && strcmp("mark", cmd) && strcmp("link", cmd)
             && strcmp("info", cmd) && strcmp("set", cmd)) {
    weprintf("no \\X %s is known\n", cmd);
  }
  if (!strcmp("rotate", cmd))
    backend->outrotate(atoi(arg));
  if (!strcmp("eps", cmd) || !strcmp("pdf", cmd)) {
    char  path[1 << 12];
    int   hwid, vwid;
    char *spec = arg;
    if (!strcut(path, &spec, sizeof(path))) {
      int nspec = sscanf(spec, "%d %d", &hwid, &vwid);
      if (nspec < 1)
        hwid = 0;
      if (nspec < 2)
        vwid = 0;
      if (path[0] && !strcmp("eps", cmd))
        backend->outeps(path, hwid, vwid);
      if (path[0] && !strcmp("pdf", cmd))
        backend->outpdf(path, hwid, vwid);
    }
  }
  if (!strcmp("name", cmd)) {
    char *spec = arg;
    if (name_n == name_sz) {
      name_sz     = name_sz == 0 ? 128 : name_sz * 2;
      name_desc   = erecallocarray(name_desc, name_n, name_sz, sizeof(name_desc[0]));
      name_page   = erecallocarray(name_page, name_n, name_sz, sizeof(name_page[0]));
      name_offset = erecallocarray(name_offset, name_n, name_sz, sizeof(name_offset[0]));
    }
    if (!strcut(name_desc[name_n], &spec, sizeof(name_desc[name_n]))) {
      int nspec = sscanf(spec, "%d %d", &name_page[name_n], &name_offset[name_n]);
      if (name_desc[name_n][0] && nspec > 0)
        name_n++;
    } else {
      post_failed("the name %s is too long\n", name_desc[name_n]);
    }
  }
  if (!strcmp("mark", cmd)) {
    char *spec = arg;
    if (mark_n == mark_sz) {
      mark_sz     = mark_sz == 0 ? 128 : mark_sz * 2;
      mark_desc   = erecallocarray(mark_desc, mark_n, mark_sz, sizeof(mark_desc[0]));
      mark_page   = erecallocarray(mark_page, mark_n, mark_sz, sizeof(mark_page[0]));
      mark_offset = erecallocarray(mark_offset, mark_n, mark_sz, sizeof(mark_offset[0]));
      mark_level  = erecallocarray(mark_level, mark_n, mark_sz, sizeof(mark_level[0]));
    }
    if (!strcut(mark_desc[mark_n], &spec, sizeof(mark_desc[mark_n]))) {
      int nspec =
          sscanf(spec, "%d %d %d", &mark_page[mark_n], &mark_offset[mark_n], &mark_level[mark_n]);
      if (mark_desc[mark_n][0] && nspec > 0)
        mark_n++;
    } else {
      post_failed("the bookmark %s is too long\n", mark_desc[mark_n]);
    }
  }
  if (!strcmp("link", cmd)) {
    char  link[1 << 12];
    int   hwid, vwid;
    char *spec = arg;
    if (!strcut(link, &spec, sizeof(link))) {
      int nspec = sscanf(spec, "%d %d", &hwid, &vwid);
      if (link[0] && nspec == 2)
        backend->outlink(link, hwid, vwid);
    } else {
      post_failed("the link %s is too long\n", link);
    }
  }
  if (!strcmp("info", cmd)) {
    char *spec = arg;
    char  kwd[128];
    int   i = 0;
    while (*spec == ' ')
      spec++;
    while (*spec && *spec != ' ') {
      if (i < (int)sizeof(kwd) - 1)
        kwd[i++] = *spec;
      spec++;
    }
    kwd[i] = '\0';
    while (*spec == ' ')
      spec++;
    for (i = 0; i < NINFO && strcmp(kwd, post_infokeys[i]); i++)
      ;
    if (i < NINFO)
      snprintf(post_info[i], sizeof(post_info[i]), "%.*s", (int)strcspn(spec, "\n"), spec);
    else
      weprintf("no document has a %s\n", kwd);
  }
  if (!strcmp("set", cmd)) {
    char var[128];
    char val[128];
    if (sscanf(arg, "%127s %127s", var, val) == 2)
      backend->outset(var, val);
  }
}

static const char *postdir          = ROFF_FONTS;
static char        postdev[PATHLEN] = ROFF_DEVICE; /* what "x T" of the input names */

static void
cmdset(const char *arg)
{
  char  var[128];
  char *eq;

  snprintf(var, sizeof(var), "%s", arg);
  if ((eq = strchr(var, '='))) {
    *eq = '\0';
    backend->outset(var, eq + 1);
  } else {
    post_failed("-d takes name=value, not %s\n", var);
  }
}

static void
postx(void)
{
  char cmd[128];
  char font[128];
  int  pos;
  nextword(cmd, sizeof(cmd));
  switch (cmd[0]) {
    case 'f':
      pos = nextnum();
      nextword(font, sizeof(font));
      if (dev_mnt(pos, font, font) >= 0)
        backend->outmnt(pos);
      break;
    case 'i':
      if (dev_open(postdir, postdev)) {
        eprintf("cannot open the device %s of %s\n", postdev, postdir);
      }
      /* its glyphs name no typeface, and are made up as they are met */
      if (dev_cell && backend == &pdf_backend)
        eprintf(
            "the fonts of the terminal %s have no shapes for a PDF, -f txt writes text\n", postdev
        );
      backend->docheader(
          *post_info[INFO_TITLE] ? post_info[INFO_TITLE] : NULL,
          ps_pagewidth,
          ps_pageheight,
          ps_linewidth
      );
      /* after the header, which sets what these may change */
      for (size_t i = 0; i < nsets; i++)
        cmdset(sets[i]);
      break;
    case 'T':
      nextword(postdev, sizeof(postdev));
      break;
    case 's':
      break;
    case 'H':
      backend->outheight(nextnum());
      break;
    case 'S':
      backend->outslant(nextnum());
      break;
    case 'X':
      postps();
      break;
  }
  nexteol();
}

static void
postcmd(int c)
{
  char cs[GNLEN];
  if (isdigit(c)) {
    backend->outrel((c - '0') * 10 + next() - '0', 0);
    nextutf8(cs);
    backend->outc(cs);
    return;
  }
  switch (c) {
    case 's':
      backend->outsize(nextnum());
      break;
    case 'f':
      backend->outfont(nextnum());
      break;
    case 'H':
      backend->outh(nextnum());
      break;
    case 'V':
      backend->outv(nextnum());
      break;
    case 'h':
      backend->outrel(nextnum(), 0);
      break;
    case 'v':
      backend->outrel(0, nextnum());
      break;
    case 'c':
      nextutf8(cs);
      backend->outc(cs);
      break;
    case 'm':
      nextword(cs, sizeof(cs));
      backend->outcolor(clr_get(cs));
      break;
    case 'N':
      nextnum();
      break;
    case 'C':
      nextword(cs, sizeof(cs));
      backend->outc(cs);
      break;
    case 'p':
      if (o_pages)
        backend->docpageend(o_pages);
      o_pages = nextnum();
      backend->docpagebeg(o_pages);
      backend->outpage();
      break;
    case 'w':
      break;
    case 'n':
      nextnum();
      nextnum();
      break;
    case 'D':
      postdraw();
      break;
    case 'x':
      postx();
      break;
    case '#':
      nexteol();
      break;
    default:
      post_failed("unknown command %c\n", c);
      nexteol();
  }
}

static void
post(void)
{
  int c;
  while ((c = next()) >= 0)
    if (!isspace(c))
      postcmd(c);
  if (o_pages)
    backend->docpageend(o_pages);
  if (name_n)
    backend->outname(name_n, name_desc, name_page, name_offset);
  if (mark_n)
    backend->outmark(mark_n, mark_desc, mark_page, mark_offset, mark_level);
}

static struct paper {
  char *name;
  int   w, h;
} papers[] = {
    {"letter", 2159, 2794},
    {"legal", 2159, 3556},
    {"ledger", 4318, 2794},
    {"tabloid", 2794, 4318},
};

/* a paper by name, by iso size (a4, b5, c6) or as WxH in tenths of a millimetre. -1 when it is none
 */
static int
setpagesize(const char *s)
{
  static const struct {
    char series;
    int  w, h; /* of the size 0 */
  } iso[] = {{'a', 8410, 11890}, {'b', 10000, 14140}, {'c', 9170, 12970}};
  size_t i;
  int    n, w, h;
  char   end;

  for (i = 0; i < LEN(papers); i++) {
    if (!strcmp(papers[i].name, s)) {
      ps_pagewidth  = papers[i].w;
      ps_pageheight = papers[i].h;
      return 0;
    }
  }
  if (sscanf(s, "%dx%d%c", &w, &h, &end) == 2 && w > 0 && h > 0) {
    ps_pagewidth  = w;
    ps_pageheight = h;
    return 0;
  }
  for (i = 0; i < LEN(iso); i++) {
    if (tolower((unsigned char)s[0]) != iso[i].series || !isdigit((unsigned char)s[1]) || s[2])
      continue;
    n             = s[1] - '0';
    w             = ((n & 1) ? iso[i].h : iso[i].w) >> ((n + 1) >> 1);
    h             = ((n & 1) ? iso[i].w : iso[i].h) >> (n >> 1);
    ps_pagewidth  = w - w % 10;
    ps_pageheight = h - h % 10;
    return 0;
  }
  return -1;
}

/* the code point of the utf-8 character at s */
static int
utf8code(char *s)
{
  Rune r;

  chartorune(&r, s);
  return r;
}

static int
pdftext_ascii(char *s)
{
  for (; *s; s++)
    if (((unsigned char)*s) & 0x80 || *s == '(' || *s == ')')
      return 0;
  return 1;
}

/* encode s as pdf text string */
static char *
pdftext(char *s)
{
  struct sbuf *sb = sbuf_make();
  if (pdftext_ascii(s)) {
    sbuf_add(sb, '(');
    sbuf_append(sb, s);
    sbuf_add(sb, ')');
    return sbuf_take(sb);
  }
  /* read utf-8 and write utf-16 */
  sbuf_append(sb, "<FEFF"); /* unicode byte order marker */
  while (*s) {
    int c = utf8code(s);
    if ((c >= 0 && c <= 0xd7ff) || (c >= 0xe000 && c <= 0xffff)) {
      sbuf_printf(sb, "%02X%02X", c >> 8, c & 0xff);
    }
    if (c >= 0x010000 && c <= 0x10ffff) {
      int c1 = 0xd800 + ((c - 0x10000) >> 10);
      int c2 = 0xdc00 + ((c - 0x10000) & 0x3ff);
      sbuf_printf(sb, "%02X%02X", c1 >> 8, c1 & 0xff);
      sbuf_printf(sb, "%02X%02X", c2 >> 8, c2 & 0xff);
    }
    s += utf8len((unsigned char)*s);
  }
  sbuf_add(sb, '>');
  return sbuf_take(sb);
}

/* encode s as pdf text string; returns a static buffer */
char *
pdftext_static(char *s)
{
  static char buf[1024];
  char       *r = pdftext(s);
  snprintf(buf, sizeof(buf), "%s", r);
  free(r);
  return buf;
}

static const struct backend *const backends[] = {&pdf_backend, &ps_backend, &txt_backend};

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
post_number(const char *var, const char *val)
{
  char *end;
  long  n = strtol(val, &end, 10);

  if (end == val || (*end && *end != '\n') || n < 0 || n > INT_MAX) {
    post_failed("%s takes a number, not %s\n", var, val);
    return -1;
  }
  return (int)n;
}

int
post_readfile(struct sbuf *sb, const char *path)
{
  char    buf[1 << 12];
  ssize_t n;
  int     fd = open(path, O_RDONLY);

  while (fd >= 0 && (n = read(fd, buf, sizeof(buf))) > 0)
    sbuf_mem(sb, buf, n);
  if (fd < 0 || n < 0) {
    post_failed("read %s: %s\n", path, strerror(errno));
    if (fd >= 0)
      close(fd);
    return -1;
  }
  close(fd);
  return 0;
}

// ?man dpost: draw the pages troff describes
// ?man Dpost reads the output of troff(1) and writes the document as PDF or
// ?man PostScript, or as the text of a terminal, which takes the input of a
// ?man terminal device such as term. The device whose fonts it loads is the one
// ?man the input names.
// ?man
// ?man Text shows straight lines, boxes and arrow heads as the characters which
// ?man draw them, round shapes and curves as near as those allow, and no fill,
// ?man weight or turn. Colour needs the style sgr. A PDF cannot be made from the
// ?man fonts of a terminal, which name no typeface.
// ?man
// ?man The requests of \X are these. Each format says what it cannot do.
// ?man
// ?man `eps file width height`, `pdf file width height`
// ?man : Put a picture in PostScript or a page of a PDF here.
// ?man `info key value`
// ?man : The Title, Author, Subject, Keywords or Creator of the document.
// ?man `link target width height`
// ?man : A link from here to an address, or to a name after #.
// ?man `mark title page offset level`, `name label page offset`
// ?man : A bookmark, and a place a link can go to.
// ?man `ps text`, `BeginObject text`, `EndObject text`
// ?man : PostScript, as it is.
// ?man `rotate degrees`
// ?man : Turn what follows, until rotate 0.
// ?man `set name value`
// ?man : The same as -d.
// ?man
// ?man -d name=value: Set a variable of the format. PDF and PostScript know
// ?man linewidth, linecap and linejoin. Text knows style: overstrike, the default,
// ?man writes bold and underlined characters over backspaces as less(1) reads them,
// ?man sgr writes them and the colours as a terminal takes them, and none writes
// ?man the characters alone.
// ?man -f format: Write pdf, which is the default, ps or txt.
// ?man -F dir: Read fonts from the directory.
// ?man -l: Turn the paper to landscape.
// ?man -n: In PostScript, draw every glyph by its name.
// ?man -p paper: Use the paper named: a4, which is the default, another size of
// ?man the a, b and c series, letter, legal, ledger, tabloid, or a width and height
// ?man in tenths of a millimetre, such as 2100x2970.
// ?man -t title: Set the title of the document.
// ?man -w width: Draw lines this thick, in thousandths of an em. The default is 40.
// ?man ## ENVIRONMENT
// ?man ROFF_FONTS
// ?man : The directory of the fonts, when -F does not name one.
// ?man ## SEE ALSO
// ?man eqn(1), refer(1), troff(1)
// ?man ## DIAGNOSTICS
// ?man The exit status is 1 when a font or an embedded file cannot be read, the
// ?man input holds a command dpost does not know, or the format cannot do what the
// ?man input asks.
// ?man ## HISTORY
// ?man Dpost descends from neatpost, by Ali Gholami Rudi.
static void
usage(void)
{
  eprintf(
      "usage: %s [-ln] [-f pdf|ps|txt] [-F fontdir] [-p paper] [-t title] [-w linewidth]"
      " [-d name=value] <input >output\n",
      argv0
  );
}

int
main(int argc, char *argv[])
{
  const char *format    = "pdf";
  char       *paper     = NULL;
  int         landscape = 0, gname = 0;
  size_t      i;

  setlocale(LC_CTYPE, ""); /* the widths of characters */
  if (getenv(ROFF_FONTS_ENV))
    postdir = getenv(ROFF_FONTS_ENV);
  ARGBEGIN
  {
    case 'F':
      postdir = EARGF(usage());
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
    case 'n':
      gname = 1;
      break;
    case 'p':
      paper = EARGF(usage());
      break;
    case 't':
      snprintf(post_info[INFO_TITLE], sizeof(post_info[INFO_TITLE]), "%s", EARGF(usage()));
      break;
    case 'w':
      ps_linewidth = estrtonum(EARGF(usage()), 0, INT_MAX);
      break;
    default:
      usage();
  }
  ARGEND
  if (argc)
    usage();
  for (i = 0; i < LEN(backends) && strcmp(format, backends[i]->name); i++)
    ;
  if (i == LEN(backends))
    usage();
  backend = backends[i];
  backend->outgname(gname);
  if (paper && setpagesize(paper) < 0)
    eprintf("no paper is called %s\n", paper);
  if (landscape) {
    int t         = ps_pagewidth;
    ps_pagewidth  = ps_pageheight;
    ps_pageheight = t;
  }
  post();
  backend->doctrailer(o_pages);
  dev_close();
  free(mark_desc);
  free(mark_page);
  free(mark_offset);
  free(mark_level);
  free(name_desc);
  free(name_page);
  free(name_offset);
  free(sets);
  return fshut(stdout, "<stdout>") || failed;
}
