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
// ?man center, expand, box, allbox, doublebox, tab(x) and decimalpoint(x). Lines
// ?man of format follow, the last of which ends with a point. Each letter of such
// ?man a line is a column: l, r, c and n align it left, right, in the middle or on
// ?man the point of its numbers, a aligns letters, s goes on with the column
// ?man before, ^ with the row above, and - and = draw a rule. A letter may be
// ?man followed by b, i, f and a font, p and a size, w(width), e, t or d, and by
// ?man the ens between it and the next column. A | draws a vertical rule.
// ?man
// ?man The data follows, a line for each row, its fields parted by tabs. A line of
// ?man only _ or = is a rule, .T& begins a new format, and a field written as T{
// ?man and closed by a line which starts with T} is filled as text.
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
