/* see LICENSE file for copyright and license details */
/* mdoc: a page in the mdoc macros becomes one in the macros of man(7) */
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "arg.h"
#include "mdoc.h"

/* more words than a macro line can sensibly hold */
enum { WORDS = 512 };

static void
usage(void)
{
  eprintf("usage: %s [file ...]\n", argv0);
}

/* parts s at blanks into words, in place. a quoted one keeps its blanks, and two quotes in it
 * mean one */
static int
split(char *s, struct tok *t, int max)
{
  int n = 0;

  while (n < max) {
    char *w, *to;

    s += strspn(s, " \t");
    if (!*s || (s[0] == '\\' && s[1] == '"'))
      break;
    t[n].quoted = *s == '"';
    if (t[n].quoted) {
      for (w = to = ++s; *s && (*s != '"' || s[1] == '"'); s++) {
        s += *s == '"';
        *to++ = *s;
      }
      s += *s == '"';
      *to = '\0';
    } else {
      for (w = s; *s && *s != ' ' && *s != '\t'; s++)
        if (*s == '\\' && s[1])
          s++;
      if (*s)
        *s++ = '\0';
    }
    t[n++].s = w;
  }
  return n;
}

/* a copy of a macro line. a tab parts the columns of a list, so there it is the macro Ta */
static char *
untab(const char *s, int columns)
{
  struct sbuf sb;
  char       *copy;

  sbuf_init(&sb);
  for (; *s; s++)
    if (*s == '\t' && columns)
      sbuf_append(&sb, " Ta ");
    else
      sbuf_add(&sb, *s);
  copy = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  return copy;
}

static void
line(struct doc *d, char *s)
{
  struct tok t[WORDS];
  char      *copy;
  int        n;

  if (*s != '.') {
    if (d->headed || *s)
      heading(d);
    out_text(d, s);
    return;
  }
  /* comments and empty requests are kept, as a page may define things before its heading */
  if (!strncmp(s, ".\\\"", 3) || !s[1]) {
    out_request(d, "%s", s);
    return;
  }
  copy = untab(s + 1, d->nlist && d->list[d->nlist - 1].type == LIST_COLUMN);
  n    = split(copy, t, WORDS);
  if (n && !block(d, t[0].s, t, n)) {
    /* a macro of a line, else a request of troff which passes as it came */
    if (ismacro(&t[0])) {
      heading(d);
      run(d, t, 0, n);
    } else {
      out_request(d, "%s", s);
    }
  }
  if (!d->join) {
    out_endline(d);
    if (d->tag) { /* the tag of an item is one line */
      out_flush(d);
      d->tag = 0;
    }
    if (d->ended) {
      out_request(d, ".br");
      d->ended = 0;
    }
  }
  free(copy);
}

static void
convert(FILE *f, const char *name)
{
  struct doc d    = {.spacing = 1, .split = 1};
  char      *s    = NULL;
  size_t     size = 0;
  ssize_t    len;

  d.out = stdout;
  sbuf_init(&d.line);
  /* the strings pages written in these macros expect */
  puts(".ds Lt <\n.ds Gt >\n.ds Le \\(<=\n.ds Ge \\(>=\n.ds Ne \\(!=\n.ds q \\(dq");
  while ((len = getline(&s, &size, f)) >= 0) {
    if (len && s[len - 1] == '\n')
      s[len - 1] = '\0';
    line(&d, s);
  }
  if (ferror(f))
    eprintf("read %s:", name);
  finish(&d);
  sbuf_done(&d.line);
  free(s);
}

// ?man mdoc: turn a page in the mdoc macros into one in the man macros
// ?man arguments: [file ...]
// ?man Mdoc reads a manual page written in the macros of mdoc(7), from the files or
// ?man the standard input, and writes it on the standard output in the macros of
// ?man man(7), for troff(1) to set. A list in columns is written as a table for
// ?man tbl(1). Requests of troff in the page pass as they are. Man runs it on the
// ?man pages which begin with .Dd.
// ?man ## EXAMPLES
// ?man `mdoc page.1 | tbl | troff -T term -man | dpost -f txt`
// ?man : Show a page on a terminal.
// ?man ## SEE ALSO
// ?man man(1), tbl(1), troff(1)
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
    convert(stdin, "<stdin>");
  for (; argc; argc--, argv++) {
    FILE *f = strcmp(*argv, "-") ? fopen(*argv, "r") : stdin;

    if (!f)
      eprintf("open %s:", *argv);
    convert(f, *argv);
    if (f != stdin)
      fclose(f);
  }
  return fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");
}
