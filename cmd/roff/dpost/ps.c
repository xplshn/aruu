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
/* PostScript */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "post.h"

static const char prolog[] =
    "/setup {\n"
    "	counttomark 2 idiv {def} repeat pop\n"
    "	/scaling 72 resolution div def\n"
    "	linewidth setlinewidth\n"
    "	1 setlinecap\n"
    "	0 pagesize 1 get translate\n"
    "	scaling scaling scale\n"
    "	0 0 moveto\n"
    "} def\n"
    "\n"
    "/pagesetup {\n"
    "	/page exch def\n"
    "	currentdict /pagedict known currentdict page known and {\n"
    "		page load pagedict exch get cvx exec\n"
    "	} if\n"
    "} def\n"
    "\n"
    "/pdfmark where\n"
    "	{ pop globaldict /?pdfmark /exec load put }\n"
    "	{ globaldict begin\n"
    "		/?pdfmark /pop load def\n"
    "		/pdfmark /cleartomark load def\n"
    "		end }\n"
    "	ifelse\n"
    "\n"
    "/t {neg} bind def\n"
    "/w {neg moveto show} bind def\n"
    "/m {neg moveto} bind def\n"
    "/g {neg moveto {glyphshow} forall} bind def\n"
    "/rgb {255 div 3 1 roll 255 div 3 1 roll 255 div 3 1 roll setrgbcolor} bind def\n"
    "/rot {/y exch def /x exch def x y neg translate rotate x neg y translate} bind def\n"
    "/done {/lastpage where {pop lastpage} if} def\n"
    "\n"
    "% caching fonts, as selectfont is supposed to be doing\n"
    "/fncache 16 dict def\n"
    "/selectfont_append { fncache exch dup findfont put } bind def\n"
    "/selectfont_cached {\n"
    "	exch dup fncache exch known not { dup selectfont_append } if\n"
    "	fncache exch get exch scalefont setfont\n"
    "} bind def\n"
    "/f {\n"
    "	exch dup 3 1 roll scaling div selectfont_cached\n"
    "	linewidth mul scaling 10 mul div setlinewidth\n"
    "} bind def\n"
    "\n"
    "/savedmatrix matrix def\n"
    "/drawl {\n"
    "	neg lineto\n"
    "} bind def\n"
    "/drawe {\n"
    "	savedmatrix currentmatrix pop scale\n"
    "	.5 0 rmoveto currentpoint .5 0 rmoveto .5 0 360 arc\n"
    "	savedmatrix setmatrix\n"
    "} bind def\n"
    "/drawa {\n"
    "	/dy2 exch def\n"
    "	/dx2 exch def\n"
    "	/dy1 exch def\n"
    "	/dx1 exch def\n"
    "	currentpoint dy1 neg add exch dx1 add exch\n"
    "	dx1 dx1 mul dy1 dy1 mul add sqrt\n"
    "	dy1 dx1 neg atan\n"
    "	dy2 neg dx2 atan\n"
    "	arc\n"
    "} bind def\n"
    "/draws {\n"
    "	/y2 exch def\n"
    "	/x2 exch def\n"
    "	/y1 exch def\n"
    "	/x1 exch def\n"
    "	/y0 exch def\n"
    "	/x0 exch def\n"
    "	x0 5 x1 mul add 6 div\n"
    "	y0 5 y1 mul add -6 div\n"
    "	x2 5 x1 mul add 6 div\n"
    "	y2 5 y1 mul add -6 div\n"
    "	x1 x2 add 2 div\n"
    "	y1 y2 add -2 div\n"
    "	curveto\n"
    "} bind def\n"
    "% including EPS files\n"
    "/EPSFBEG {\n"
    "	/epsf_state save def\n"
    "	neg translate\n"
    "	div 3 1 roll div exch scale\n"
    "	neg exch neg exch translate\n"
    "	/dict_count countdictstack def\n"
    "	/op_count count 1 sub def\n"
    "	userdict begin\n"
    "	/showpage { } def\n"
    "	0 setgray 0 setlinecap 1 setlinewidth 0 setlinejoin\n"
    "	10 setmiterlimit [ ] 0 setdash newpath\n"
    "} bind def\n"
    "/EPSFEND {\n"
    "	count op_count sub {pop} repeat\n"
    "	countdictstack dict_count sub {end} repeat\n"
    "	epsf_state restore\n"
    "} bind def\n";

/* text waiting to be shown: a string in one font, or glyphs by their names */
static enum { NOTHING, STRING, NAMES } queued;
static int qh, qv, qend;

/* what is in force */
static char set_font[FNLEN];
static int  set_size, set_height, set_slant, set_colour;
static int  turned, turn_h, turn_v;

static int in_object; /* between BeginObject and EndObject, which make one path */
static int at_point;  /* the path has its first point */
static int thick = -1;

static int    height; /* of the paper in units of the device */
static char **fonts;  /* those used */
static size_t nfonts;

static void
flush(void)
{
  if (queued == STRING)
    printf(") %d %d w\n", qh, qv);
  if (queued == NAMES)
    printf("] %d %d g\n", qh, qv);
  queued = NOTHING;
}

/* sets the colour and the font, as far as they are not in force */
static void
use(struct font *fn)
{
  const char *name;
  size_t      i;

  if (at.colour != set_colour) {
    flush();
    printf("%d %d %d rgb\n", CLR_R(at.colour), CLR_G(at.colour), CLR_B(at.colour));
    set_colour = at.colour;
  }
  if (!fn)
    return;
  name = font_name(fn);
  if (!strcmp(name, set_font) && at.size == set_size && at.height == set_height
      && at.slant == set_slant)
    return;
  flush();
  printf("%d /%s f\n", at.size, name);
  if (at.height || at.slant) {
    double d = at.height > 0 && at.size > 0 ? (double)at.height / at.size : 1;
    double c = tan(at.slant * PI / 180) * d;

    printf("currentfont [1 0 %.3f %.3f 0 0] makefont setfont\n", c, d);
  }
  snprintf(set_font, sizeof(set_font), "%s", name);
  set_size   = at.size;
  set_height = at.height;
  set_slant  = at.slant;
  for (i = 0; i < nfonts && strcmp(fonts[i], name); i++)
    ;
  if (i == nfonts) {
    fonts           = ereallocarray(fonts, nfonts + 1, sizeof(fonts[0]));
    fonts[nfonts++] = estrdup(name);
  }
}

static void
ps_glyph(struct glyph *g, const char *name)
{
  int kind = g->pos <= 0 || job.glyph_names ? NAMES : STRING;

  (void)name;
  use(g->font);
  if (queued != (unsigned)kind || qend != at.h || qv != at.v) {
    flush();
    qh     = at.h;
    qv     = at.v;
    queued = kind;
    putchar(kind == STRING ? '(' : '[');
  }
  if (kind == NAMES)
    printf("/%s", g->id);
  else if (g->pos >= ' ' && g->pos <= '~')
    printf("%s%c", strchr("()\\", g->pos) ? "\\" : "", g->pos);
  else
    printf("\\%d%d%d", (g->pos >> 6) & 7, (g->pos >> 3) & 7, g->pos & 7);
  qend = at.h + font_wid(g->font, at.size, g->wid);
}

static void
ps_path(void)
{
  flush();
  use(at.font);
  if (!in_object)
    printf("newpath ");
}

static void
from_here(void)
{
  if (!at_point)
    printf("%d %d m ", at.h, at.v);
  at_point = 1;
}

static void
ps_line(int h, int v)
{
  from_here();
  printf("%d %d drawl ", at.h + h, at.v + v);
}

static void
ps_ellipse(int w, int h)
{
  from_here();
  printf("%d %d drawe ", w, h);
}

static void
ps_arc(int h1, int v1, int h2, int v2)
{
  from_here();
  printf("%d %d %d %d drawa ", h1, v1, h2, v2);
}

static void
ps_spline(int h1, int v1, int h2, int v2)
{
  from_here();
  printf(
      "%d %d %d %d %d %d draws ", at.h, at.v, at.h + h1, at.v + v1, at.h + h1 + h2, at.v + v1 + v2
  );
}

static void
ps_stroke(int close, int fill)
{
  if (in_object)
    return;
  at_point = 0;
  if (close)
    printf("closepath ");
  if (fill)
    printf("fill\n");
  else if (thick >= 0) /* in a group, so that the width of the font comes back */
    printf("gsave %d setlinewidth stroke grestore newpath\n", thick);
  else
    printf("stroke\n");
}

static void
ps_thickness(int units)
{
  thick = units;
}

static void
ps_turn(int degrees)
{
  flush();
  use(at.font);
  if (turned)
    printf("%d %d %d rot\n", -turned, turn_h, turn_v);
  turned = degrees;
  turn_h = at.h;
  turn_v = at.v;
  printf("%d %d %d rot\n", degrees, at.h, at.v);
}

static void
ps_code(const char *request, const char *text)
{
  flush();
  if (!strcmp(request, "BeginObject")) {
    use(at.font);
    in_object = 1;
    printf("gsave newpath %s\n", text);
  } else if (!strcmp(request, "EndObject")) {
    in_object = at_point = 0;
    printf("%s grestore\n", text);
  } else {
    printf("%s\n", text);
  }
}

#if FEATURE_DPOST_PICTURES
/* an EPS file, moved and scaled to where it is asked for */
static void
ps_picture(const char *path, int w, int h)
{
  struct sbuf sb;
  const char *s, *line;
  int         llx = 0, lly = 0, urx = 0, ury = 0, boxed = 0, ver;

  sbuf_init(&sb);
  if (post_readfile(&sb, path))
    goto out;
  s = sbuf_buf(&sb);
  if (sscanf(s, "%%!PS-Adobe-%d.%d EPSF-%d.%d", &ver, &ver, &ver, &ver) != 4) {
    post_failed("cannot embed %s: it does not begin as an EPS file does\n", path);
    goto out;
  }
  /* the one at the end counts when the one at the start only says so */
  for (line = s; line && !boxed; line = strchr(line, '\n'), line += !!line)
    if (!strncmp(line, "%%BoundingBox: ", 15))
      boxed = sscanf(line + 15, "%d %d %d %d", &llx, &lly, &urx, &ury) == 4;
  if (!boxed || urx <= llx || ury <= lly) {
    post_failed("cannot embed %s: it has no bounding box\n", path);
    goto out;
  }
  if (w <= 0 && h <= 0)
    w = (urx - llx) * dev_res / 72;
  if (h <= 0)
    h = (ury - lly) * w / (urx - llx);
  if (w <= 0)
    w = (urx - llx) * h / (ury - lly);
  flush();
  use(at.font);
  printf("%d %d %d %d %d %d %d %d EPSFBEG\n", llx, lly, w, urx - llx, h, ury - lly, at.h, at.v);
  printf("%%%%BeginDocument: %s\n", path);
  fwrite(s, 1, sbuf_len(&sb), stdout);
  printf("%%%%EndDocument\nEPSFEND\n");
out:
  sbuf_done(&sb);
}
#endif

static void
print_string(const char *s)
{
  struct sbuf sb;

  sbuf_init(&sb);
  post_string(&sb, s);
  fputs(sbuf_buf(&sb), stdout);
  sbuf_done(&sb);
}

#if FEATURE_DPOST_LINKS
/* a name, which a string stands in for when it holds what a name cannot */
static void
name_of(const char *s)
{
  const char *p;

  for (p = s; *p > ' ' && *p < 0x7f && !strchr("()<>[]{}/%", *p); p++)
    ;
  if (!*p && p > s) {
    printf("/%s", s);
  } else {
    struct sbuf sb;

    sbuf_init(&sb);
    post_string(&sb, s);
    printf("%s cvn", sbuf_buf(&sb));
    sbuf_done(&sb);
  }
}

static void
ps_link(const char *target, int w, int h)
{
  flush();
  printf("[ /Rect [ %d %d t %d %d t ] ", at.h, at.v, at.h + w, at.v + h);
  if (*target == '#') {
    printf("/Dest ");
    name_of(target + 1);
  } else if (isdigit((unsigned char)*target)) {
    printf("/Page %d", post_sheet(atoi(target)));
  } else {
    printf("/Action << /Subtype /URI /URI ");
    print_string(target);
    printf(" >> /Open true");
  }
  printf(" /Subtype /Link /LNK pdfmark\n");
}

/* /Page and /View of a place */
static void
view(const struct dest *d)
{
  double x, y;

  printf(" /Page %d", post_place(d->page, d->off, &x, &y));
  if (d->off <= 0)
    return;
  /* across the sheet is as it was when one page fills it */
  if (job.up > 1)
    printf(" /View [/XYZ %.0f %.0f null]", x, y);
  else
    printf(" /View [/XYZ null %.0f null]", y);
}

static void
ps_names(const struct dest *d, size_t n)
{
  size_t i;

  for (i = 0; i < n; i++) {
    if (!d[i].page)
      continue;
    printf("[ /Dest ");
    name_of(d[i].text);
    view(&d[i]);
    printf(" /DEST pdfmark\n");
  }
}

static void
ps_marks(const struct dest *d, size_t n)
{
  size_t i, j;

  for (i = 0; i < n; i++) {
    int below = 0;

    for (j = i + 1; j < n && d[j].level > d[i].level; j++)
      below += d[j].level == d[i].level + 1;
    printf("[ /Title ");
    print_string(d[i].text);
    if (below)
      printf(" /Count %d", below);
    if (d[i].page)
      view(&d[i]);
    printf(" /OUT pdfmark\n");
  }
}
#endif

#if FEATURE_DPOST_SETTINGS
/* the variables set, which the restore at the end of a page forgets. -1 when not set */
static int linewidth = -1, linecap = -1, linejoin = -1;
static int in_page;

static void
apply_settings(void)
{
  flush();
  if (linewidth >= 0) {
    printf("/linewidth %d.%02d def\n", linewidth / 100, linewidth % 100);
    set_size = 0; /* the width of a line goes with the font, which is chosen again */
  }
  if (linecap >= 0)
    printf("%d setlinecap\n", linecap);
  if (linejoin >= 0)
    printf("%d setlinejoin\n", linejoin);
}

static int
ps_set(const char *name, const char *value)
{
  int *var = !strcmp("linewidth", name)  ? &linewidth
             : !strcmp("linecap", name)  ? &linecap
             : !strcmp("linejoin", name) ? &linejoin
                                         : NULL;
  int  n;

  if (!var)
    return -1;
  if ((n = post_number(name, value)) >= 0) {
    *var = n;
    if (in_page)
      apply_settings();
  }
  return 0;
}
#endif

static int npages;

/* the page onto its part of the sheet, with a line around it. the matrix is between points,
 * while what is in force has its origin at the top left and the units of the device */
static void
onto_part(int page)
{
  double m[6], unit = 72.0 / dev_res, scale;
  int    w, h;

  post_paper(&w, &h);
  post_lay(page, m);
  printf(
      "[%.5f %.5f %.5f %.5f %.2f %.2f] concat\n",
      m[0],
      m[1],
      m[2],
      m[3],
      (m[2] * h + m[4]) / unit,
      (m[3] * h + m[5] - h) / unit
  );
  scale = fabs(m[0]) + fabs(m[1]);
  printf(
      "gsave %.2f setlinewidth 0 0 moveto %.0f 0 rlineto 0 %.0f rlineto %.0f 0 rlineto"
      " closepath stroke grestore newpath\n",
      0.1 / scale / unit,
      w / unit,
      -h / unit,
      -w / unit
  );
}

static void
ps_sheet(int number, int ordinal)
{
  npages = ordinal;
  printf("%%%%Page: %d %d\n", job.up > 1 ? ordinal : number, ordinal);
}

static void
ps_sheetend(void)
{
  printf("showpage\n");
}

static void
ps_page(int number, int ordinal)
{
  printf("/saveobj save def\nmark\n%d pagesetup\n", number);
  if (job.up > 1)
    onto_part(ordinal);
  if (job.magnify != 1)
    printf("%.4f dup scale\n", job.magnify);
  /* a restored state holds none of what was set */
  set_font[0] = '\0';
  set_colour = turned = 0;
#if FEATURE_DPOST_SETTINGS
  in_page = 1;
  apply_settings();
#endif
}

static void
ps_pageend(void)
{
  flush();
#if FEATURE_DPOST_SETTINGS
  in_page = 0;
#endif
  printf("cleartomark\nsaveobj restore\n");
}

static void
ps_begin(void)
{
  int w, h;

  height = job.height * dev_res / 254;
  printf("%%!PS-Adobe-2.0\n%%%%Version: 1.0\n");
  if (info[INFO_TITLE])
    printf("%%%%Title: %.*s\n", (int)strcspn(info[INFO_TITLE], "\r\n"), info[INFO_TITLE]);
  printf("%%%%Creator: troff\n%%%%DocumentFonts: (atend)\n%%%%Pages: (atend)\n%%%%EndComments\n");
  printf("%%%%BeginProlog\n/resolution %d def\n", dev_res);
  post_paper(&w, &h);
  printf("/pagesize [%d %d] def\n", w, h);
  printf("/linewidth %d.%02d def\n\n%s", job.linewidth / 100, job.linewidth % 100, prolog);
  printf("%%%%EndProlog\n%%%%BeginSetup\n");
  printf("<< /PageSize pagesize /ImagingBBox null >> setpagedevice\n");
  if (job.copies > 1)
    printf("<< /NumCopies %d >> setpagedevice\n", job.copies);
  printf("mark\nsetup\n%%%%EndSetup\n");
}

static void
ps_end(void)
{
  size_t i;
  int    k;

  printf("[");
  for (k = 0; k < NINFO; k++) {
    if (info[k]) {
      printf(" /%s ", info_keys[k]);
      print_string(info[k]);
    }
  }
  printf(" /DOCINFO pdfmark\n%%%%Trailer\ndone\n%%%%DocumentFonts: ");
  for (i = 0; i < nfonts; i++) {
    printf("%s%s", i ? " " : "", fonts[i]);
    free(fonts[i]);
  }
  free(fonts);
  printf("\n%%%%Pages: %d\n%%%%EOF\n", npages);
}

const struct backend ps_backend = {
    .name      = "ps",
    .noun      = "PostScript",
    .begin     = ps_begin,
    .end       = ps_end,
    .page      = ps_page,
    .pageend   = ps_pageend,
    .sheet     = ps_sheet,
    .sheetend  = ps_sheetend,
    .glyph     = ps_glyph,
    .path      = ps_path,
    .line      = ps_line,
    .ellipse   = ps_ellipse,
    .arc       = ps_arc,
    .spline    = ps_spline,
    .stroke    = ps_stroke,
    .thickness = ps_thickness,
    .turn      = ps_turn,
    .code      = ps_code,
#if FEATURE_DPOST_PICTURES
    .pictures = "eps",
    .picture  = ps_picture,
#endif
#if FEATURE_DPOST_LINKS
    .link  = ps_link,
    .names = ps_names,
    .marks = ps_marks,
#endif
#if FEATURE_DPOST_SETTINGS
    .set = ps_set,
#endif
};
