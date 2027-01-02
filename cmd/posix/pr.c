/* see LICENSE file for copyright and license details */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "util.h"

#define PAGE_LINES 66
#define HEAD_LINES 5
#define FOOT_LINES 5
#define WIDTH      72
/* the width when columns are separated by a character and none was asked for */
#define WIDTH_SEP 512
#define NUM_WIDTH 5
#define TAB_GAP   8

struct text {
  char  *s;
  size_t n, cap;
};

struct input {
  FILE       *fp;
  const char *name;
  time_t      when;
};

static struct {
  int         columns, across, merge, dbl, formfeed, quiet, bare;
  int         length, width, offset;
  int         etab, itab, num, sep;
  char        echar, ichar, nchar, schar;
  int         egap, igap, nwidth;
  const char *header;
  long        first;
} opt = {
    .columns = 1,
    .length  = PAGE_LINES,
    .echar   = '\t',
    .ichar   = '\t',
    .nchar   = '\t',
    .schar   = '\t',
    .egap    = TAB_GAP,
    .igap    = TAB_GAP,
    .nwidth  = NUM_WIDTH,
    .first   = 1
};

static unsigned long lineno;
static int           status;

static void
usage(void)
{
  eprintf(
      "usage: %s [+page] [-column] [-adFfmrt] [-e[char][gap]] [-h header] [-i[char][gap]]\n"
      "          [-l lines] [-n[char][width]] [-o offset] [-s[char]] [-w width] [file ...]\n",
      argv0
  );
}

static void
add(struct text *t, char c)
{
  if (t->n + 1 >= t->cap) {
    t->cap = t->cap ? t->cap * 2 : 128;
    t->s   = erealloc(t->s, t->cap);
  }
  t->s[t->n++] = c;
  t->s[t->n]   = '\0';
}

static void
pad(struct text *t, size_t n)
{
  while (n--)
    add(t, ' ');
}

/* the next line of in. 0 at the end, 1 for a line, 2 for what a form feed ends the page after */
static int
get(struct input *in, struct text *t)
{
  size_t col = 0;
  int    c;

  t->n = 0;
  add(t, '\0');
  t->n = 0;
  while ((c = getc(in->fp)) != EOF) {
    if (c == '\n')
      return 1;
    if (c == '\f')
      return 2;
    if (opt.etab && c == opt.echar) {
      do {
        add(t, ' ');
      } while (++col % (size_t)opt.egap);
      continue;
    }
    add(t, (char)c);
    col += (c & 0xC0) != 0x80;
  }
  if (ferror(in->fp)) {
    weprintf("%s:", in->name);
    status = 1;
    return 0;
  }
  return t->n ? 1 : 0;
}

/* s up to width characters, and how many it took */
static size_t
put(struct text *out, const char *s, size_t width)
{
  size_t col = 0;

  for (; *s; s++) {
    if ((*s & 0xC0) != 0x80) {
      if (col == width)
        break;
      col++;
    }
    add(out, *s);
  }
  return col;
}

/* the columns a number and what follows it fill */
static size_t
numwidth(void)
{
  if (opt.nchar == '\t')
    return ((size_t)opt.nwidth / TAB_GAP + 1) * TAB_GAP;
  return (size_t)opt.nwidth + 1;
}

/* the number before a line. in columns a tab counts from where its column starts, so it is
 * written as the spaces it stands for */
static void
number(struct text *out, unsigned long n, int columns)
{
  char buf[32];

  snprintf(buf, sizeof(buf), "%*lu", opt.nwidth, n);
  put(out, buf + strlen(buf) - (size_t)opt.nwidth, (size_t)opt.nwidth);
  if (opt.nchar == '\t' && columns > 1)
    pad(out, numwidth() - (size_t)opt.nwidth);
  else
    add(out, opt.nchar);
}

/* runs of spaces up to a tab stop written as the tab of -i */
static void
emit(const struct text *line)
{
  size_t i, col = 0, spaces = 0;

  for (i = 0; i < line->n; i++) {
    char c = line->s[i];

    if (opt.itab && c == ' ') {
      spaces++;
      if (++col % (size_t)opt.igap == 0) {
        putchar(spaces > 1 ? opt.ichar : ' ');
        spaces = 0;
      }
      continue;
    }
    for (; spaces; spaces--)
      putchar(' ');
    putchar(c);
    col += (c & 0xC0) != 0x80;
  }
  for (; spaces; spaces--)
    putchar(' ');
  putchar('\n');
}

static void
header(const struct input *in, long page)
{
  char       date[64];
  struct tm *tm = localtime(&in->when);

  if (!tm || !strftime(date, sizeof(date), "%b %e %H:%M %Y", tm))
    date[0] = '\0';
  printf(
      "\n\n%*s%s %s Page %ld\n\n\n", opt.offset, "", date, opt.header ? opt.header : in->name, page
  );
}

/* one row: cell[c] is NULL where a column has nothing */
static void
row(char *const *cell, const unsigned long *no, int ncells)
{
  static struct text out;
  size_t             width = 0, used;
  int                c, last = -1;

  for (c = 0; c < ncells; c++)
    if (cell[c])
      last = c;
  out.n = 0;
  pad(&out, (size_t)opt.offset);
  if (ncells > 1 && (!opt.sep || opt.width != WIDTH_SEP)) {
    /* merged columns share one number, which takes its room from all of them */
    long all = (long)opt.width - (opt.merge && opt.num ? (long)numwidth() : 0);
    long w   = (all - (ncells - 1)) / ncells;
    width    = w > 0 ? (size_t)w : 1;
  }
  if (opt.merge && opt.num && last >= 0)
    number(&out, no[0], ncells);
  for (c = 0; c <= last; c++) {
    used = 0;
    if (cell[c]) {
      if (opt.num && !opt.merge) {
        number(&out, no[c], ncells);
        used = numwidth();
      }
      used += put(&out, cell[c], width ? (width > used ? width - used : 0) : (size_t)-1);
    }
    if (c == last)
      break;
    if (opt.sep)
      add(&out, opt.schar);
    else
      pad(&out, (width > used ? width - used : 0) + 1);
  }
  emit(&out);
}

/* the pages of n inputs side by side, or of one input in opt.columns */
static void
paginate(struct input *in, int n)
{
  int    ncells = opt.merge ? n : opt.columns;
  int    body   = opt.length - (opt.bare ? 0 : HEAD_LINES + FOOT_LINES);
  int    rows   = opt.dbl ? (body + 1) / 2 : body;
  size_t max    = (size_t)rows * (size_t)ncells, got, i;
  char **line = ecalloc(max, sizeof(*line)), **cell = ecalloc((size_t)ncells, sizeof(*cell));
  unsigned long *no   = ecalloc((size_t)ncells, sizeof(*no));
  unsigned long *lno  = ecalloc(max, sizeof(*lno));
  char          *done = ecalloc((size_t)(n ? n : 1), 1);
  struct text    t    = {0};
  long           page;
  int            r, c, brk, more = 1, k, used, kind;

  for (page = 1; more; page++) {
    got = 0;
    brk = 0;
    if (opt.merge) {
      int live = 0;

      for (r = 0; r < rows; r++) {
        int any = 0;

        for (c = 0; c < n; c++) {
          line[r * n + c] = NULL;
          if (done[c])
            continue;
          if (!(kind = get(&in[c], &t))) {
            done[c] = 1;
            continue;
          }
          line[r * n + c] = estrdup(t.s);
          any             = 1;
          brk |= kind == 2;
        }
        if (!any)
          break;
        lno[r * n] = ++lineno;
        got        = (size_t)(r + 1) * (size_t)n;
        if (brk) {
          r++;
          break;
        }
      }
      for (c = 0; c < n; c++)
        live |= !done[c];
      more = live;
    } else {
      while (got < max) {
        if (!(kind = get(&in[0], &t))) {
          more = 0;
          break;
        }
        if (kind == 2 && !t.n) {
          brk = 1;
          break;
        }
        line[got]  = estrdup(t.s);
        lno[got++] = ++lineno;
        if (kind == 2) {
          brk = 1;
          break;
        }
      }
    }
    if (!got && !brk)
      break;
    if (page >= opt.first) {
      /* down the columns, the last page is balanced across them: the first ones take the
       * lines left over */
      k    = (int)((got + (size_t)ncells - 1) / (size_t)ncells);
      used = 0;
      if (!opt.bare)
        header(&in[0], page);
      for (r = 0; r < k; r++) {
        for (c = 0; c < ncells; c++) {
          if (opt.merge || opt.across) {
            i = (size_t)r * (size_t)ncells + (size_t)c;
          } else {
            size_t base = got / (size_t)ncells, over = got % (size_t)ncells;
            size_t here = base + ((size_t)c < over);

            i = (size_t)r < here
                    ? (size_t)c * base + ((size_t)c < over ? (size_t)c : over) + (size_t)r
                    : got;
          }
          cell[c] = i < got ? line[i] : NULL;
          no[c]   = i < got ? lno[opt.merge ? (size_t)r * (size_t)ncells : i] : 0;
        }
        row(cell, no, ncells);
        used++;
        if (opt.dbl && used < body) {
          putchar('\n');
          used++;
        }
      }
      if (!opt.bare) {
        if (opt.formfeed)
          putchar('\f');
        else
          for (r = used; r < body + FOOT_LINES; r++)
            putchar('\n');
      }
    }
    for (i = 0; i < got; i++) {
      free(line[i]);
      line[i] = NULL;
    }
  }
  free(line);
  free(cell);
  free(no);
  free(lno);
  free(done);
  free(t.s);
}

static int
count(const char *s)
{
  return (int)estrtonum(s, 1, 1 << 20);
}

/* the [char][number] of -e, -i, -n */
static void
charnum(const char *s, char *ch, int *num)
{
  if (*s && !isdigit((unsigned char)*s))
    *ch = *s++;
  if (*s)
    *num = count(s);
}

static int
open_input(struct input *in, const char *name)
{
  struct stat st;

  if (!strcmp(name, "-")) {
    in->fp   = stdin;
    in->name = "";
    in->when = time(NULL);
    return 1;
  }
  if (!(in->fp = fopen(name, "r"))) {
    if (!opt.quiet)
      weprintf("%s:", name);
    status = 1;
    return 0;
  }
  in->name = name;
  in->when = fstat(fileno(in->fp), &st) < 0 ? time(NULL) : st.st_mtime;
  return 1;
}

// ?man pr: print files in pages
// ?man arguments: [+page] [file ...]
// ?man Write files in pages of 66 lines with a header of the date, the name and the page
// ?man number, in one column or several. +page starts at that page and a number after a
// ?man dash prints that many columns.
int
main(int argc, char *argv[])
{
  struct input *in;
  char        **names;
  int           i, n = 0, nin = 0, width = 0, files = 0;

  argv0 = *argv;
  names = ecalloc((size_t)argc + 1, sizeof(*names));
  for (i = 1; i < argc; i++) {
    char *a = argv[i], *v;

    if (files || (a[0] != '-' && a[0] != '+') || !a[1]) {
      names[n++] = a;
      continue;
    }
    if (a[0] == '+') {
      opt.first = count(a + 1);
      continue;
    }
    if (!strcmp(a, "--")) {
      files = 1;
      continue;
    }
    if (isdigit((unsigned char)a[1])) {
      opt.columns = count(a + 1);
      continue;
    }
    for (a++; *a; a++) {
      /* the value of -h, -l, -o and -w: the rest of the word, or the next */
      v = NULL;
      if (strchr("hlow", *a)) {
        if (!(v = a[1] ? a + 1 : argv[++i]))
          usage();
      }
      switch (*a) {
        // ?man -num: Write num columns, as in -2.
        // ?man -a: Fill the columns across the page.
        case 'a':
          opt.across = 1;
          break;
        // ?man -d: Leave a blank line between lines.
        case 'd':
          opt.dbl = 1;
          break;
        // ?man -F: End pages with a form feed.
        case 'F':
        // ?man -f: End pages with a form feed.
        case 'f':
          opt.formfeed = 1;
          break;
        // ?man -m: Print one file in each column.
        case 'm':
          opt.merge = 1;
          break;
        // ?man -r: Say nothing of files that cannot be opened.
        case 'r':
          opt.quiet = 1;
          break;
        // ?man -t: Leave out header and trailer.
        case 't':
          opt.bare = 1;
          break;
        // ?man -h str: Name in the header.
        case 'h':
          opt.header = v;
          break;
        // ?man -l num: Lines in a page.
        case 'l':
          opt.length = count(v);
          break;
        // ?man -o num: Indent by this many columns.
        case 'o':
          opt.offset = (int)estrtonum(v, 0, 1 << 20);
          break;
        // ?man -w num: Width of several columns.
        case 'w':
          width = count(v);
          break;
        // ?man -e: Read tabs as spaces. A character and a number in the same word name the tab and its width.
        case 'e':
          opt.etab = 1;
          charnum(a + 1, &opt.echar, &opt.egap);
          break;
        // ?man -i: Write spaces as tabs. A character and a number in the same word name the tab and its width.
        case 'i':
          opt.itab = 1;
          charnum(a + 1, &opt.ichar, &opt.igap);
          break;
        // ?man -n: Number the lines. A character and a number in the same word follow the number and set its width.
        case 'n':
          opt.num = 1;
          charnum(a + 1, &opt.nchar, &opt.nwidth);
          break;
        // ?man -s: Separate columns by a tab, or by the character in the same word.
        case 's':
          opt.sep = 1;
          if (a[1])
            opt.schar = a[1];
          break;
        default:
          usage();
      }
      if (v || strchr("eins", *a))
        break;
    }
  }
  if (opt.merge && (opt.columns > 1 || opt.across))
    usage();
  opt.width = width ? width : opt.sep ? WIDTH_SEP : WIDTH;
  if (opt.columns > 1 || opt.merge)
    opt.etab = opt.itab = 1;
  /* a page too short to hold a header and a line is all body */
  if (opt.length <= HEAD_LINES + FOOT_LINES)
    opt.bare = 1;
  if (!n)
    names[n++] = "-";

  in = ecalloc((size_t)n, sizeof(*in));
  for (i = 0; i < n; i++) {
    if (!open_input(&in[nin], names[i]))
      continue;
    if (opt.merge) {
      nin++;
      continue;
    }
    lineno = 0;
    paginate(&in[nin], 1);
    if (in[nin].fp != stdin)
      fclose(in[nin].fp);
  }
  if (opt.merge && nin) {
    /* merged pages belong to no one file */
    in[0].name = "";
    in[0].when = time(NULL);
    paginate(in, nin);
  }
  free(in);
  free(names);
  return fshut(stdout, "<stdout>") || status;
}
