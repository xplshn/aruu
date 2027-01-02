/* see LICENSE file for copyright and license details */
/* a line as the terminal shows it: overstrikes as bold and underline, controls spelled out,
 * tabs widened, and folded or cut at the last column */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "parts.h"

int wcwidth(wchar_t);

#define MATCHES 64 /* of a pattern, in one line */

enum { BOLD = 1, UNDERLINE = 2, MATCH = 4, SEQUENCE = 8, TAB = -1 };

struct range {
  size_t from, to; /* of the line as it reads */
};

/* one thing written: a character, or a colour sequence which takes no column */
struct cell {
  const char *s;
  size_t      n;
  int         width; /* columns, TAB for a tab */
  int         attr;
};

/* the bytes of the character at s, and its columns, -1 when it cannot be shown as it is */
static size_t
decode(const char *s, size_t len, int *width)
{
  mbstate_t st = {0};
  wchar_t   w;
  size_t    n;

  if ((unsigned char)*s < 0x80) {
    *width = *s >= ' ' && *s != 0x7f ? 1 : -1;
    return 1;
  }
  n = mbrtowc(&w, s, len, &st);
  if (n == (size_t)-1 || n == (size_t)-2 || !n) {
    *width = -1;
    return 1;
  }
  *width = wcwidth(w);
  return n;
}

/* the end of a colour sequence at s, 0 when there is none */
static size_t
color(const char *s, size_t len)
{
  size_t i = 2;

  if (len < 3 || s[0] != '\033' || s[1] != '[')
    return 0;
  while (i < len && strchr("0123456789;:", s[i]) && s[i])
    i++;
  return i < len && s[i] == 'm' ? i + 1 : 0;
}

/* what is at s[at], and where the next is. spelled holds a character which is written out */
static size_t
next_cell(const struct view *v, const char *s, size_t len, size_t at, struct cell *c, char *spelled)
{
  const char *x = s + at;
  size_t      n, end;
  int         width, attr = 0;

  c->attr = c->n = c->width = 0;
  if (v->color && (n = color(x, len - at))) {
    c->s    = x;
    c->n    = n;
    c->attr = SEQUENCE;
    return at + n;
  }
  if (!v->raw && *x == '\b') /* nothing to strike over */
    return at + 1;
  n   = decode(x, len - at, &width);
  end = at + n;
  while (!v->raw && end < len && s[end] == '\b') {
    const char *y;
    size_t      m, j = end;
    int         w;

    while (j < len && s[j] == '\b')
      j++;
    if (j == len) /* a backspace takes away what is before it */
      return j;
    y = s + j;
    m = decode(y, len - j, &w);
    if (n == 1 && *x == '_' && !(m == 1 && *y == '_')) {
      attr |= UNDERLINE;
      x = y, n = m, width = w;
    } else if (m == 1 && *y == '_') {
      attr |= UNDERLINE;
    } else if (m == n && !memcmp(x, y, n)) {
      attr |= BOLD;
    } else {
      attr = 0;
      x = y, n = m, width = w;
    }
    end = j + m;
  }
  c->attr = attr;
  c->s    = x;
  c->n    = n;
  if (*x == '\t') {
    c->width = TAB;
  } else if (*x == '\r' && !v->raw && end == len) {
    c->n = 0;
  } else if (width >= 0) {
    c->width = width;
  } else if ((unsigned char)*x < 0x80) {
    spelled[0] = '^';
    spelled[1] = *x ^ 0x40;
    c->s       = spelled;
    c->n = c->width = 2;
  } else { /* a byte at a time */
    snprintf(spelled, 5, "\\%03o", (unsigned char)*x);
    c->s = spelled;
    c->n = c->width = 4;
    return at + 1;
  }
  return end;
}

static void
attributes(const char *colors, size_t n, int attr, FILE *out)
{
  fputs("\033[m", out);
  fwrite(colors, 1, n, out);
  if (attr & BOLD)
    fputs("\033[1m", out);
  if (attr & UNDERLINE)
    fputs("\033[4m", out);
  if (attr & MATCH)
    fputs("\033[7m", out);
}

static int
find(const regex_t *re, const char *s, struct range *r)
{
  size_t     at = 0, len = strlen(s);
  regmatch_t m;
  int        n = 0;

  while (n < MATCHES && at <= len && !regexec(re, s + at, 1, &m, at ? REG_NOTBOL : 0)) {
    if (m.rm_eo > m.rm_so)
      r[n++] = (struct range){at + m.rm_so, at + m.rm_eo};
    at += m.rm_eo > m.rm_so ? m.rm_eo : m.rm_eo + 1;
  }
  return n;
}

static void
spaces(int n, FILE *out)
{
  while (n-- > 0)
    putc(' ', out);
}

int
view_line(const struct view *v, const char *s, size_t len, int want, FILE *out)
{
  struct range hits[MATCHES];
  struct cell  c;
  char         spelled[8], colors[128]; /* set so far, and still in force */
  size_t       at = 0, ncolors = 0, plain = 0;
  int          row = 0, col = 0, on = 0, colored = 0, nhits = 0;
  int          shown = (v->bold ? BOLD : 0) | (v->underline ? UNDERLINE : 0) | MATCH;
  int          left = v->chop ? v->left : 0, right = left + v->columns;

  if (v->chop && !out)
    return 1;
  if (out && v->matches)
    nhits = find(v->matches, view_plain(v, s, len), hits);
  while (at < len) {
    size_t from;
    int    w, start, attr, i;

    at = next_cell(v, s, len, at, &c, spelled);
    if (c.attr == SEQUENCE) {
      if (c.n <= 4 && (c.s[2] == 'm' || c.s[2] == '0')) /* a reset */
        ncolors = 0;
      else if (ncolors + c.n <= sizeof(colors)) {
        memcpy(colors + ncolors, c.s, c.n);
        ncolors += c.n;
      }
      if (out && row == want) {
        fwrite(c.s, 1, c.n, out);
        colored = 1;
      }
      continue;
    }
    from = plain;
    plain += c.n;
    w = c.width == TAB ? 8 - col % 8 : c.width;
    if (!v->chop && col && col + w > v->columns) {
      if (c.width == TAB && col < v->columns) {
        w = v->columns - col;
      } else {
        row++;
        col = 0;
        w   = c.width == TAB ? MIN(8, v->columns) : c.width;
        if (out && row > want)
          break;
        if (out && row == want && ncolors) {
          fwrite(colors, 1, ncolors, out);
          colored = 1;
        }
      }
    }
    start = col;
    col += w;
    if (!out || row != want || (!c.n && c.width != TAB))
      continue;
    if (v->chop) {
      if (col <= left)
        continue;
      /* the last column says that there is more to the right */
      if (col > right - (at < len)) {
        spaces(right - 1 - MAX(start, left), out);
        fputs("\033[7m>\033[m", out);
        on = 0;
        break;
      }
    }
    attr = c.attr;
    for (i = 0; i < nhits; i++)
      if (from < hits[i].to && plain > hits[i].from)
        attr |= MATCH;
    if ((attr & shown) != on)
      attributes(colors, ncolors, on = attr & shown, out);
    if (c.width == TAB || start < left)
      spaces(col - MAX(start, left), out);
    else
      fwrite(c.s, 1, c.n, out);
  }
  if (out && (on || colored || (ncolors && row >= want)))
    fputs("\033[m", out);
  return row + 1;
}

const char *
view_plain(const struct view *v, const char *s, size_t len)
{
  static char  *plain;
  static size_t room;
  struct cell   c;
  char          spelled[8];
  size_t        at = 0, n = 0;

  /* nothing is longer written out than four times what it was */
  if (len * 4 + 1 > room) {
    room  = len * 4 + 1;
    plain = erealloc(plain, room);
  }
  /* most lines read as their bytes are */
  while (at < len && (((unsigned char)s[at] >= ' ' && (unsigned char)s[at] < 0x7f) || s[at] == '\t')
  )
    at++;
  if (at == len) {
    memcpy(plain, s, len);
    plain[len] = '\0';
    return plain;
  }
  at = 0;
  while (at < len) {
    at = next_cell(v, s, len, at, &c, spelled);
    if (c.attr == SEQUENCE)
      continue;
    memcpy(plain + n, c.s, c.n);
    n += c.n;
  }
  plain[n] = '\0';
  return plain;
}
