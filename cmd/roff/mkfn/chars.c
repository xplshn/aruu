#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "agl.h"
#include "chars.h"
#include "mkfn.h"
#include "util.h"

/* what has been read of the font, kept until the lines which come before it are known */
static struct {
  struct sbuf chars, ligs, ligs2; /* ligs2 are the ligatures of two characters, listed last */
  int         asc, desc;          /* the height of an ascender and the depth of a descender */
  int         space;              /* the width of a space */
} out;

static void
put_rune(struct sbuf *sb, long c)
{
  char buf[UTFmax];
  Rune r = c;

  if (c <= 0)
    sbuf_add(sb, ' ');
  else
    sbuf_mem(sb, buf, runetochar(buf, &r));
}

/* the value of the hexadecimal digits at s, at most max of them, or -1 with fewer than four */
static long
hexrun(const char *s, int max)
{
  static const char digits[] = "0123456789ABCDEF";
  long              n        = 0;
  int               i;

  for (i = 0; i < max && s[i] && strchr(digits, s[i]); i++)
    n = n * 16 + (strchr(digits, s[i]) - digits);
  return i < 4 ? -1 : n;
}

static int
agl_cmp(const void *key, const void *entry)
{
  return strcmp(key, ((const struct agl *)entry)->name);
}

static int
agl_map(struct sbuf *sb, const char *name)
{
  const struct agl *a = bsearch(name, agl, LEN(agl), sizeof(agl[0]), agl_cmp);
  const char       *u;

  if (!a)
    return -1;
  for (u = a->code; u; u = strchr(u, ' ')) {
    u += strspn(u, " ");
    put_rune(sb, hexrun(u, 6));
  }
  return 0;
}

/* an arabic letter by name, with the place in the word the name may end in */
static int
achar_map(const char *name)
{
  size_t i;

  for (i = 0; i < LEN(achars); i++) {
    const struct achar *a = &achars[i];
    const char         *place;

    if (strncmp(a->name, name, strlen(a->name)))
      continue;
    place = name + strlen(a->name);
    if (!*place)
      return a->c;
    if (!strcmp(place, "isolated"))
      return a->s ? a->s : a->c;
    if (!strcmp(place, "initial"))
      return a->i ? a->i : a->c;
    if (!strcmp(place, "medial"))
      return a->m ? a->m : a->c;
    if (!strcmp(place, "final"))
      return a->f ? a->f : a->c;
  }
  return 0;
}

/* the form of the letter c joined to the one before it, after it, both or neither */
static int
achar_shape(int c, int pjoin, int njoin)
{
  size_t i;

  for (i = 0; i < LEN(achars); i++) {
    const struct achar *a = &achars[i];
    int                 form;

    if (a->c != c)
      continue;
    form = pjoin ? (njoin ? a->m : a->f) : (njoin ? a->i : 0);
    return form ? form : a->c;
  }
  return c;
}

/* give the letters of name the forms their places in it and in the word ask for */
static void
shape(struct sbuf *name, const char *ext)
{
  int         bjoin = !strcmp(ext, ".medi") || !strcmp(ext, ".fina");
  int         ejoin = !strcmp(ext, ".medi") || !strcmp(ext, ".init");
  char       *s     = estrdup(sbuf_buf(name));
  int         n     = utflen(s), i;
  const char *p     = s;
  Rune        r;

  sbuf_cut(name, 0);
  for (i = 0; i < n; i++) {
    p += chartorune(&r, p);
    put_rune(name, achar_shape(r, i > 0 || bjoin, i < n - 1 || ejoin));
  }
  free(s);
}

/* the characters a postscript name stands for, as the adobe glyph list says. -1 when none */
static int
unicode_name(struct sbuf *d, const char *src, long code)
{
  struct sbuf part;
  int         bad = 0;

  if (code) {
    put_rune(d, code);
    return 0;
  }
  if (!src[0] || src[0] == '.')
    return -1;
  sbuf_init(&part);
  while (*src && *src != '.' && !bad) {
    const char *s;
    size_t      n;

    if (*src == '_')
      src++;
    n = strcspn(src, "_.");
    sbuf_cut(&part, 0);
    sbuf_mem(&part, src, n);
    src += n;
    s = sbuf_buf(&part);
    if (!agl_map(d, s))
      continue;
    if (!strncmp(s, "uni", 3) && hexrun(s + 3, 4) > 0) {
      for (s += 3; strlen(s) >= 4; s += 4)
        put_rune(d, hexrun(s, 4));
    } else if (s[0] == 'u' && hexrun(s + 1, 4) > 0) {
      put_rune(d, hexrun(s + 1, 6));
    } else if (achar_map(s)) {
      put_rune(d, achar_map(s));
    } else {
      bad = 1;
    }
  }
  sbuf_done(&part);
  if (bad)
    return -1;
  shape(d, src);
  return *src && strcmp(src, ".medi") && strcmp(src, ".fina") && strcmp(src, ".init")
                 && strcmp(src, ".isol")
             ? -1
             : 0;
}

/* note a glyph which is a ligature, by what it stands for */
static void
ligature(const char *c)
{
  const char *put = NULL;
  Rune        r;
  size_t      i;

  for (i = 0; i < LEN(agl_exceptions); i++)
    if (!strcmp(agl_exceptions[i][1], c))
      return;
  if (c[0] && c[chartorune(&r, c)])
    put = c;
  else
    for (i = 0; i < LEN(ligs_utf8); i++)
      if (!strcmp(ligs_utf8[i][0], c))
        put = ligs_utf8[i][1];
  if (put)
    sbuf_printf(strlen(put) == 2 ? &out.ligs2 : &out.ligs, "%s ", put);
}

/* whether a glyph descends, ascends or both, against the t and the descenders seen so far */
static int
height_type(const char *s, int lly, int ury)
{
  int c    = !s[0] || s[1] ? 0 : (unsigned char)s[0];
  int type = 0;

  if (c == 't' && !out.asc)
    out.asc = ury;
  if (c && strchr("gjpqy", c) && (!out.desc || out.desc < lly))
    out.desc = lly;
  if (!out.desc || !out.asc)
    return c > 0 && c < 128 ? ctype_ascii[c] : 3;
  if (lly <= out.desc)
    type |= 1;
  if (ury >= out.asc)
    type |= 2;
  return type;
}

/* n is the position of the glyph in the font and code its code point, -1 and 0 when unknown */
void
chars_add(const char *psname, int n, long code, int wid, const int bbox[4])
{
  struct sbuf name;
  char        pos[16] = "";
  const char *uc;
  size_t      i;
  int         j, type;

  sbuf_init(&name);
  if (unicode_name(&name, psname, code)) {
    sbuf_cut(&name, 0);
    sbuf_append(&name, "---");
  }
  uc = sbuf_buf(&name);
  for (i = 0; i < LEN(agl_exceptions); i++)
    if (!strcmp(agl_exceptions[i][0], uc)) {
      sbuf_cut(&name, 0);
      sbuf_append(&name, agl_exceptions[i][1]);
      uc = sbuf_buf(&name);
    }
  if (!opt.nopos && n >= 0 && n < 256)
    snprintf(pos, sizeof(pos), "%d", n);
  if (!opt.nopos && n < 0 && !uc[1] && uc[0] >= 32 && uc[0] <= 125 && !strchr(psname, '.'))
    snprintf(pos, sizeof(pos), "%d", uc[0]);
  type = height_type(!strchr(psname, '.') ? uc : "", bbox[1], bbox[3]);
  if (!out.space && (!strcmp(uc, " ") || !strcmp(uc, "\xc2\xa0")))
    out.space = wid;
  /* a name of a character holds no space */
  if (isspace((unsigned char)uc[0]) || strchr(uc, ' '))
    uc = "---";
  if (strcmp(uc, "---"))
    ligature(uc);
  sbuf_printf(&out.chars, "char %s\t%d", uc, wid);
  if (opt.bbox && (bbox[0] || bbox[1] || bbox[2] || bbox[3]))
    sbuf_printf(&out.chars, ",%d,%d,%d,%d", bbox[0], bbox[1], bbox[2], bbox[3]);
  sbuf_printf(&out.chars, "\t%d\t%s\t%s\n", type, psname, pos);
  for (i = 0; i < LEN(alts); i++)
    if (!strcmp(alts[i][0], uc))
      for (j = 1; j < (int)LEN(alts[i]) && alts[i][j]; j++)
        sbuf_printf(&out.chars, "char %s\t\"\n", alts[i][j]);
  sbuf_done(&name);
}

/* the font of a terminal: it has every character, so only the names are listed */
void
chars_cell(int width)
{
  struct {
    const char *c, *const *names;
    int n;
  } e;
  size_t i;
  int    j;
  Rune   r;

  printf("spacewidth %d\n", width);
  for (i = 0; i < LEN(alts) + LEN(agl_exceptions); i++) {
    if (i < LEN(alts)) {
      e.c     = alts[i][0];
      e.names = alts[i] + 1;
      e.n     = LEN(alts[i]) - 1;
    } else {
      e.c     = agl_exceptions[i - LEN(alts)][0];
      e.names = &agl_exceptions[i - LEN(alts)][1];
      e.n     = 1;
    }
    chartorune(&r, e.c);
    if (r >= 0xe000 && r <= 0xf8ff) /* private use: only a font of adobe has them */
      continue;
    printf("char %s\t%d\t0\t%s\n", e.c, width, e.c);
    for (j = 0; j < e.n && e.names[j]; j++)
      /* what is typed in ascii stays as it was typed, and so does \- */
      if (e.names[j][1] && strcmp(e.names[j], "\\-"))
        printf("char %s\t\"\n", e.names[j]);
  }
  printf("char -\t%d\t0\t-\nchar \\-\t\"\n", width);
}

void
chars_kern(const char *c1, const char *c2, int x)
{
  if (x && abs(x) >= opt.kmin && !opt.listing)
    printf("kern %s\t%s\t%d\n", c1, c2, x);
}

void
chars_header(const char *fontname)
{
  if (opt.listing)
    return;
  if (opt.name)
    printf("name %s\n", opt.name);
  if (opt.psname || fontname[0])
    printf("fontname %s\n", opt.psname ? opt.psname : fontname);
  if (opt.path)
    printf("fontpath %s\n", opt.path);
  printf("spacewidth %d\n", out.space);
  if (!opt.noligs)
    printf(
        "ligatures %s%s0\n",
        out.ligs.s ? sbuf_buf(&out.ligs) : "",
        out.ligs2.s ? sbuf_buf(&out.ligs2) : ""
    );
  if (opt.special)
    printf("special\n");
  if (out.chars.s)
    fputs(sbuf_buf(&out.chars), stdout);
}
