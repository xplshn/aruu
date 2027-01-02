/* see LICENSE file for copyright and license details */
/* tbl: the tables of a document become troff requests, the rest passes as it came */
#include <stdlib.h>
#include <string.h>

#include "arg.h"
#include "tbl.h"

static void
usage(void)
{
  eprintf("usage: %s [file ...]\n", argv0);
}

/* whether s is the line of the request req */
static int
isrequest(const char *s, const char *req)
{
  size_t n = strlen(req);

  return !strncmp(s, req, n) && (!s[n] || s[n] == ' ' || s[n] == '\t');
}

static void
filter(FILE *f, const char *name)
{
  struct input in = {.f = f, .name = name};

  printf(".lf 1 %s\n", name);
  while (input_line(&in)) {
    struct table t;

    puts(in.s);
    if (!isrequest(in.s, ".TS"))
      continue;
    table_read(&t, &in);
    table_write(&t);
    table_free(&t);
    puts(in.s); /* the .TE which ended it */
    printf(".lf %ld %s\n", in.line + 1, name);
  }
  free(in.s);
}

// ?man tbl: format tables for troff
// ?man arguments: [file ...]
// ?man Tbl copies the files, or the standard input, to the standard output, and
// ?man turns what lies between the lines .TS and .TE into the troff(1) requests
// ?man which set it as a table.
// ?man
// ?man A table begins with its options, in one line which ends with a semicolon:
// ?man center, expand, box, allbox, doublebox, tab(x), linesize(points) and
// ?man delim(xy), which names what is around the text of eqn(1).
#if FEATURE_TBL_SYNONYMS
// ?man Centre, frame and doubleframe are center, box and doublebox.
#endif
#if FEATURE_TBL_DECIMALPOINT
// ?man The option decimalpoint(x) names the point numbers are aligned on.
#endif
#if FEATURE_TBL_NOSPACES
// ?man The option nospaces drops the blanks around every field.
#endif
#if FEATURE_TBL_NOWARN
// ?man The option nowarn says nothing of a table wider than the line.
#endif
#if FEATURE_TBL_NOKEEP
// ?man The option nokeep asks for what is always so: a row is kept on one page.
#endif
// ?man Lines of format follow, the last of which ends with a point. Each letter of
// ?man such a line is a column, and a | draws a vertical rule.
// ?man
// ?man `l r c`
// ?man : Align left, right or in the middle.
// ?man `n`
// ?man : Align numbers on their point, which \\& may place.
// ?man `a`
// ?man : Align letters, an en in from those of l.
// ?man `s ^`
// ?man : Go on with the column before, or with the row above.
// ?man `- =`
// ?man : Draw a rule, or a double one.
// ?man
// ?man A letter may be followed by these, and by the ens between its column and
// ?man the next.
// ?man
// ?man `b i f(font)`
// ?man : Set the font.
// ?man `p(size) v(spacing)`
// ?man : Set the size, and the line spacing of filled text.
// ?man `w(width)`
// ?man : Make the column this wide at least.
// ?man `e x`
// ?man : Make the columns so marked equal, or give them what the line has left.
// ?man `t u`
// ?man : Set an entry over several rows at the top, or half a line up.
#if FEATURE_TBL_BOTTOM_SPAN
// ?man `d`
// ?man : Set an entry over several rows at the bottom.
#endif
// ?man `z`
// ?man : Do not count the entry in the width of the column.
#if FEATURE_TBL_CELL_MACRO
// ?man `m(name)`
// ?man : Call the macro before filling text.
#endif
// ?man
// ?man The data follows, a line for each row, its fields parted by tabs. A line
// ?man which ends in a backslash goes on in the next. A line of only _ or = is a
// ?man rule, .T& begins a new format, and a field written as T{ and closed by a
// ?man line which starts with T} is filled as text. A field which is _ or = is a
// ?man rule in its column, \\_ and \\= are shorter ones, \\^ goes on with the entry
// ?man above and \\Rx repeats x over the column.
// ?man
// ?man The rows before a line .TH head the table: tbl defines them as the macro
// ?man tbl.head, which a macro package calls at the top of each new page, as that
// ?man of man(1) does. The register TW holds the width of the table set last.
// ?man ## EXAMPLES
// ?man `tbl doc.1 | troff -T term -man | dpost -f txt`
// ?man : Set the tables of a manual page and show it on a terminal.
// ?man ## SEE ALSO
// ?man eqn(1), man(1), troff(1)
int
main(int argc, char *argv[])
{
  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND

  if (!argc)
    filter(stdin, "-");
  for (; argc; argc--, argv++) {
    FILE *f = strcmp(*argv, "-") ? fopen(*argv, "r") : stdin;

    if (!f)
      eprintf("open %s:", *argv);
    filter(f, *argv);
    if (f != stdin)
      fclose(f);
  }
  return fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");
}
