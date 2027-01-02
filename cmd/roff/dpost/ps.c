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
#include "post.h"
#include <ctype.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void ps_out(char *s, ...);
static void ps_outc(char *s);
static void ps_outh(int h);
static void ps_outv(int v);
static void ps_outrel(int h, int v);
static void ps_outfont(int f);
static void ps_outsize(int s);
static void ps_outheight(int h);
static void ps_outslant(int deg);
static void ps_outcolor(int c);
static void ps_outrotate(int deg);
static void ps_outeps(char *eps, int hwid, int vwid);
static void ps_outpdf(char *pdf, int hwid, int vwid);
static void ps_outlink(char *dst, int hwid, int vwid);
static void ps_outmark(int n, char (*desc)[256], int *page, int *off, int *level);
static void ps_outname(int n, char (*desc)[64], int *page, int *off);
static void ps_outset(char *var, char *val);
static void ps_outpage(void);
static void ps_outmnt(int f);
static void ps_outgname(int g);
static void ps_drawt(int n);
static void ps_drawbeg(void);
static void ps_drawend(int close, int fill);
static void ps_drawmbeg(char *s);
static void ps_drawmend(char *s);
static void ps_drawl(int h, int v);
static void ps_drawc(int c);
static void ps_drawe(int h, int v);
static void ps_drawa(int h1, int v1, int h2, int v2);
static void ps_draws(int h1, int v1, int h2, int v2);
static void ps_docheader(char *title, int pagewidth, int pageheight, int linewidth);
static void ps_doctrailer(int pages);
static void ps_docpagebeg(int n);
static void ps_docpageend(int n);

static int ps_height;          /* document height in basic units */
static int o_f, o_s, o_m;      /* font and size */
static int o_h, o_v;           /* current user position */
static int p_f, p_s, p_m;      /* output postscript font */
static int o_qtype;            /* queued character type */
static int o_qv, o_qh, o_qend; /* queued character position */
static int o_rh, o_rv, o_rdeg; /* previous rotation position and degree */
static int o_gname;            /* use glyphshow for all glyphs */

static char o_fonts[FNLEN * NFONTS] = " ";

static void
outvf(char *s, va_list ap)
{
  vfprintf(stdout, s, ap);
}

static void
outf(char *s, ...)
{
  va_list ap;
  va_start(ap, s);
  outvf(s, ap);
  va_end(ap);
}

static void
o_flush(void)
{
  if (o_qtype == 1)
    outf(") %d %d w\n", o_qh, o_qv);
  if (o_qtype == 2)
    outf("] %d %d g\n", o_qh, o_qv);
  o_qtype = 0;
}

static void
ps_outgname(int g)
{
  o_gname = g;
}

static void
ps_outpage(void)
{
  o_flush();
  o_v    = 0;
  o_h    = 0;
  p_s    = 0;
  p_f    = 0;
  p_m    = 0;
  o_rdeg = 0;
}

static void
o_queue(struct glyph *g)
{
  int type = 1 + (g->pos <= 0 || o_gname);
  if (o_qtype != type || o_qend != o_h || o_qv != o_v) {
    o_flush();
    o_qh    = o_h;
    o_qv    = o_v;
    o_qtype = type;
    outf(type == 1 ? "(" : "[");
  }
  if (o_qtype == 1) {
    if (g->pos >= ' ' && g->pos <= '~')
      outf("%s%c", strchr("()\\", g->pos) ? "\\" : "", g->pos);
    else
      outf("\\%d%d%d", (g->pos >> 6) & 7, (g->pos >> 3) & 7, g->pos & 7);
  } else {
    outf("/%s", g->id);
  }
  o_qend = o_h + font_wid(g->font, o_s, g->wid);
}

/* calls o_flush() if necessary */
static void
ps_out(char *s, ...)
{
  va_list ap;
  o_flush();
  va_start(ap, s);
  outvf(s, ap);
  va_end(ap);
}

static int o_ht, o_slant; /* the height and slant of characters */
static int p_ht, p_slant; /* those the font was last set with */

static void
out_fontup(int fid)
{
  char         fnname[FNLEN];
  struct font *fn;
  if (o_m != p_m) {
    ps_out("%d %d %d rgb\n", CLR_R(o_m), CLR_G(o_m), CLR_B(o_m));
    p_m = o_m;
  }
  if (fid != p_f || o_s != p_s || o_ht != p_ht || o_slant != p_slant) {
    fn = dev_font(fid);
    ps_out("%d /%s f\n", o_s, font_name(fn));
    if (o_ht || o_slant) {
      double d = o_ht > 0 && o_s > 0 ? (double)o_ht / o_s : 1;
      double c = tan(o_slant * 3.14159265358979323846 / 180) * d;
      ps_out("currentfont [1 0 %.3f %.3f 0 0] makefont setfont\n", c, d);
    }
    p_ht    = o_ht;
    p_slant = o_slant;
    p_f     = fid;
    p_s     = o_s;
    sprintf(fnname, " %s ", font_name(fn));
    if (!strstr(o_fonts, fnname))
      sprintf(strchr(o_fonts, '\0'), "%s ", font_name(fn));
  }
}

static void
ps_outc(char *c)
{
  struct glyph *g;
  struct font  *fn;
  g  = dev_glyph(c, o_f);
  fn = g ? g->font : dev_font(o_f);
  if (!g) {
    ps_outrel(*c == ' ' && fn ? font_swid(fn, o_s, 12) : 1, 0);
    return;
  }
  out_fontup(dev_fontid(fn));
  o_queue(g);
}

static void
ps_outh(int h)
{
  o_h = h;
}

static void
ps_outv(int v)
{
  o_v = v;
}

static void
ps_outrel(int h, int v)
{
  o_h += h;
  o_v += v;
}

static void
ps_outfont(int f)
{
  if (dev_font(f))
    o_f = f;
}

/* a font was mounted at pos f */
static void
ps_outmnt(int f)
{
  if (p_f == f)
    p_f = -1;
}

static void
ps_outsize(int s)
{
  if (s > 0)
    o_s = s;
}

static void
ps_outheight(int h)
{
  o_ht = h;
}

static void
ps_outslant(int deg)
{
  o_slant = deg;
}

static void
ps_outcolor(int c)
{
  o_m = c;
}

static void
ps_outrotate(int deg)
{
  o_flush();
  out_fontup(o_f);
  if (o_rdeg)
    outf("%d %d %d rot\n", -o_rdeg, o_rh, o_rv);
  o_rdeg = deg;
  o_rh   = o_h;
  o_rv   = o_v;
  outf("%d %d %d rot\n", deg, o_h, o_v);
}

static int draw_path;  /* number of path segments */
static int draw_point; /* point was set for postscript newpath */
static int draw_thick = -1;

static void
ps_drawt(int n)
{
  draw_thick = n;
}

static void
drawmv(void)
{
  if (!draw_point)
    outf("%d %d m ", o_h, o_v);
  draw_point = 1;
}

/* start a multi-segment path */
static void
ps_drawmbeg(char *s)
{
  o_flush();
  out_fontup(o_f);
  draw_path = 1;
  outf("gsave newpath %s\n", s);
}

/* end a multi-segment path */
static void
ps_drawmend(char *s)
{
  draw_path  = 0;
  draw_point = 0;
  outf("%s grestore\n", s);
}

static void
ps_drawbeg(void)
{
  o_flush();
  out_fontup(o_f);
  if (draw_path)
    return;
  outf("newpath ");
}

static void
ps_drawend(int close, int fill)
{
  if (draw_path)
    return;
  draw_point = 0;
  if (close)
    outf("closepath ");
  if (fill)
    outf("fill\n");
  else if (draw_thick >= 0) /* in a group, so that the width of the font comes back */
    outf("gsave %d setlinewidth stroke grestore newpath\n", draw_thick);
  else
    outf("stroke\n");
}

static void
ps_drawl(int h, int v)
{
  drawmv();
  ps_outrel(h, v);
  outf("%d %d drawl ", o_h, o_v);
}

static void
ps_drawc(int c)
{
  drawmv();
  ps_outrel(c, 0);
  outf("%d %d drawe ", c, c);
}

static void
ps_drawe(int h, int v)
{
  drawmv();
  ps_outrel(h, 0);
  outf("%d %d drawe ", h, v);
}

static void
ps_drawa(int h1, int v1, int h2, int v2)
{
  drawmv();
  outf("%d %d %d %d drawa ", h1, v1, h2, v2);
  ps_outrel(h1 + h2, v1 + v2);
}

static void
ps_draws(int h1, int v1, int h2, int v2)
{
  drawmv();
  outf("%d %d %d %d %d %d draws ", o_h, o_v, o_h + h1, o_v + v1, o_h + h1 + h2, o_v + v1 + v2);
  ps_outrel(h1, v1);
}

static void
ps_outeps(char *eps, int hwid, int vwid)
{
  char  buf[1 << 12];
  int   llx, lly, urx, ury;
  FILE *filp;
  int   nbb, ver;
  if (!(filp = fopen(eps, "r"))) {
    post_failed("cannot embed %s\n", eps);
    return;
  }
  if (!fgets(buf, sizeof(buf), filp)) {
    post_failed("cannot embed %s: it is empty\n", eps);
    fclose(filp);
    return;
  }
  if (sscanf(buf, "%%!PS-Adobe-%d.%d EPSF-%d.%d", &ver, &ver, &ver, &ver) != 4) {
    post_failed("cannot embed %s: not an EPS header\n", eps);
    fclose(filp);
    return;
  }
  nbb = 0;
  while (fgets(buf, sizeof(buf), filp))
    if (!strncmp(buf, "%%BoundingBox: ", 15))
      if ((nbb = sscanf(buf + 15, "%d %d %d %d", &llx, &lly, &urx, &ury)) == 4)
        break;
  fclose(filp);
  if (nbb < 4) /* no BoundingBox comment */
    return;
  if (hwid <= 0 && vwid <= 0)
    hwid = (urx - llx) * dev_res / 72;
  if (vwid <= 0)
    vwid = (ury - lly) * hwid / (urx - llx);
  if (hwid <= 0)
    hwid = (urx - llx) * vwid / (ury - lly);
  /* output the EPS file */
  o_flush();
  out_fontup(o_f);
  outf("%d %d %d %d %d %d %d %d EPSFBEG\n", llx, lly, hwid, urx - llx, vwid, ury - lly, o_h, o_v);
  outf("%%%%BeginDocument: %s\n", eps);
  filp = fopen(eps, "r");
  while (fgets(buf, sizeof(buf), filp))
    ps_out("%s", buf);
  fclose(filp);
  outf("%%%%EndDocument\n");
  outf("EPSFEND\n");
}

static void
ps_outpdf(char *pdf, int hwid, int vwid)
{
  post_failed("PostScript cannot hold the PDF %s\n", pdf);
  (void)hwid;
  (void)vwid;
}

static void
ps_outlink(char *lnk, int hwid, int vwid)
{
  o_flush();
  if (lnk[0] == '#' || isdigit((unsigned char)lnk[0])) {
    outf(
        "[ /Rect [ %d %d t %d %d t ] %s%s "
        "/Subtype /Link /LNK pdfmark\n",
        o_h,
        o_v,
        o_h + hwid,
        o_v + vwid,
        lnk[0] == '#' ? "/Dest /" : "/Page ",
        lnk[0] == '#' ? lnk + 1 : lnk
    );
  } else {
    outf(
        "[ /Rect [ %d %d t %d %d t ] "
        "/Action << /Subtype /URI /URI %s >> /Open true "
        "/Subtype /Link /LNK pdfmark\n",
        o_h,
        o_v,
        o_h + hwid,
        o_v + vwid,
        pdftext_static(lnk)
    );
  }
}

static void
ps_outname(int n, char (*desc)[64], int *page, int *off)
{
  int i;
  o_flush();
  for (i = 0; i < n; i++) {
    outf("[ /Dest /%s", desc[i]);
    outf(" /Page %d", page[i]);
    if (off[i] > 0)
      outf(" /View [/XYZ null %d null]", (ps_height - off[i]) * 72 / dev_res);
    outf(" /DEST pdfmark\n");
  }
}

static void
ps_outmark(int n, char (*desc)[256], int *page, int *off, int *level)
{
  int i, j;
  o_flush();
  for (i = 0; i < n; i++) {
    int cnt = 0;
    for (j = i + 1; j < n && level[j] > level[i]; j++)
      if (level[j] == level[i] + 1)
        cnt++;
    outf("[ /Title %s", pdftext_static(desc[i]));
    if (page[i] > 0)
      outf(" /Page %d", page[i]);
    if (cnt > 0)
      outf(" /Count %d", cnt);
    if (off[i] > 0)
      outf(" /View [/XYZ null %d null]", (ps_height - off[i]) * 72 / dev_res);
    outf(" /OUT pdfmark\n");
  }
}

/* the variables set, which the restore at the end of a page forgets. -1 when not set */
static int ps_setwidth = -1, ps_setcap = -1, ps_setjoin = -1;
static int ps_inpage;

static void
ps_applyset(void)
{
  if (ps_setwidth >= 0) {
    ps_out("/linewidth %d.%02d def\n", ps_setwidth / 100, ps_setwidth % 100);
    p_s = 0; /* the width of a line goes with the font, which is chosen again */
  }
  if (ps_setcap >= 0)
    ps_out("%d setlinecap\n", ps_setcap);
  if (ps_setjoin >= 0)
    ps_out("%d setlinejoin\n", ps_setjoin);
}

static void
ps_outset(char *var, char *val)
{
  int *set = !strcmp("linewidth", var)  ? &ps_setwidth
             : !strcmp("linecap", var)  ? &ps_setcap
             : !strcmp("linejoin", var) ? &ps_setjoin
                                        : NULL;
  int  n;

  if (!set) {
    post_failed("PostScript knows no %s\n", var);
  } else if ((n = post_number(var, val)) >= 0) {
    *set = n;
    if (ps_inpage)
      ps_applyset();
  }
}

static void
ps_docpagebeg(int n)
{
  ps_out("%%%%Page: %d %d\n", n, n);
  ps_out("/saveobj save def\n");
  ps_out("mark\n");
  ps_out("%d pagesetup\n", n);
  ps_inpage = 1;
  ps_applyset();
}

static void
ps_docpageend(int n)
{
  (void)n;
  ps_inpage = 0;
  ps_out("cleartomark\n");
  ps_out("showpage\n");
  ps_out("saveobj restore\n");
}

static void
ps_doctrailer(int pages)
{
  ps_out("[");
  for (int i = 0; i < NINFO; i++)
    if (*post_info[i])
      ps_out(" /%s %s", post_infokeys[i], pdftext_static(post_info[i]));
  ps_out(" /DOCINFO pdfmark\n");
  ps_out("%%%%Trailer\n");
  ps_out("done\n");
  ps_out("%%%%DocumentFonts: %s\n", o_fonts);
  ps_out("%%%%Pages: %d\n", pages);
  ps_out("%%%%EOF\n");
}

static char *prolog =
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

/* pagewidth and pageheight are in tenths of a millimetre */
static void
ps_docheader(char *title, int pagewidth, int pageheight, int linewidth)
{
  ps_height = pageheight * dev_res / 254;
  ps_out("%%!PS-Adobe-2.0\n");
  ps_out("%%%%Version: 1.0\n");
  if (title)
    ps_out("%%%%Title: %s\n", title);
  ps_out("%%%%Creator: Neatroff\n");
  ps_out("%%%%DocumentFonts: (atend)\n");
  ps_out("%%%%Pages: (atend)\n");
  ps_out("%%%%EndComments\n");

  ps_out("%%%%BeginProlog\n");
  ps_out("/resolution %d def\n", dev_res);
  ps_out("/pagesize [%d %d] def\n", (pagewidth * 72 + 127) / 254, (pageheight * 72 + 127) / 254);
  ps_out("/linewidth %d.%02d def\n\n", linewidth / 100, linewidth % 100);
  ps_out("%s", prolog);
  ps_out("%%%%EndProlog\n");
  ps_out("%%%%BeginSetup\n");
  ps_out("<< /PageSize pagesize /ImagingBBox null >> setpagedevice\n");
  ps_out("mark\n");
  ps_out("setup\n");
  ps_out("%%%%EndSetup\n");
}

const struct backend ps_backend = {
    "ps",
    .out        = ps_out,
    .outc       = ps_outc,
    .outh       = ps_outh,
    .outv       = ps_outv,
    .outrel     = ps_outrel,
    .outfont    = ps_outfont,
    .outsize    = ps_outsize,
    .outheight  = ps_outheight,
    .outslant   = ps_outslant,
    .outcolor   = ps_outcolor,
    .outrotate  = ps_outrotate,
    .outeps     = ps_outeps,
    .outpdf     = ps_outpdf,
    .outlink    = ps_outlink,
    .outmark    = ps_outmark,
    .outname    = ps_outname,
    .outset     = ps_outset,
    .outpage    = ps_outpage,
    .outmnt     = ps_outmnt,
    .outgname   = ps_outgname,
    .drawt      = ps_drawt,
    .drawbeg    = ps_drawbeg,
    .drawend    = ps_drawend,
    .drawmbeg   = ps_drawmbeg,
    .drawmend   = ps_drawmend,
    .drawl      = ps_drawl,
    .drawc      = ps_drawc,
    .drawe      = ps_drawe,
    .drawa      = ps_drawa,
    .draws      = ps_draws,
    .docheader  = ps_docheader,
    .doctrailer = ps_doctrailer,
    .docpagebeg = ps_docpagebeg,
    .docpageend = ps_docpageend,
};
