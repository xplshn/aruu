/* see LICENSE file for copyright and license details */
/* pic: the pictures of a document become drawing requests, the rest passes as it came */
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "arg.h"
#include "pic.h"

static void
usage(void)
{
  eprintf("usage: %s [-SU] [file ...]\n", argv0);
}

static int
isrequest(const char *s, const char *req)
{
  size_t n = strlen(req);

  return !strncmp(s, req, n) && (!s[n] || strchr(" \t\n", s[n]));
}

/* the width and height .PS asks for, in inches */
static void
asked(const char *s, double *width, double *height)
{
  char *end;

  *width = strtod(s, &end);
  if (end == s) {
    *width = 0;
    return;
  }
  s       = end + (*end == 'i');
  *height = strtod(s, &end);
  if (end == s)
    *height = 0;
}

/* lays out and writes the description which was pushed */
static void
emit(double width, double height)
{
  struct scope *p = picture();

  draw(p, width, height);
  picture_free(p);
}

static void
filter(FILE *f, const char *name)
{
  char   *s    = NULL;
  size_t  size = 0;
  ssize_t len;
  long    line = 0;

  printf(".lf 1 %s\n", name);
  while ((len = getline(&s, &size, f)) >= 0) {
    struct sbuf sb;
    double      width = 0, height = 0;
    char       *arg;
    const char *end;

    line++;
    if (!isrequest(s, ".PS")) {
      fputs(s, stdout);
      continue;
    }
    arg = s + 3 + strspn(s + 3, " \t");
    if (*arg == '<') { /* the whole picture is a file */
      arg += 1 + strspn(arg + 1, " \t");
      arg[strcspn(arg, " \t\n")] = '\0';
      lex_reset();
      lex_push("", 1);
      lex_file(arg);
      emit(0, 0);
      printf(".PE\n.lf %ld %s\n", line + 1, name);
      continue;
    }
    asked(arg, &width, &height);
    sbuf_init(&sb);
    while ((len = getline(&s, &size, f)) >= 0) {
      line++;
      if (isrequest(s, ".PE") || isrequest(s, ".PF"))
        break;
      sbuf_append(&sb, s);
    }
    if (len < 0)
      eprintf("%s: a picture does not end with .PE\n", name);
    end = isrequest(s, ".PF") ? ".PF" : ".PE";
    lex_reset();
    lex_push(sbuf_buf(&sb), 1);
    sbuf_done(&sb);
    emit(width, height);
    printf("%s\n.lf %ld %s\n", end, line + 1, name);
  }
  if (ferror(f))
    eprintf("read %s:", name);
  free(s);
}

// ?man pic: draw pictures for troff
// ?man arguments: [file ...]
// ?man Pic copies the files, or the standard input, to the standard output, and
// ?man turns what lies between the lines .PS and .PE into the troff(1) requests
// ?man which draw it. A width, and a height after it, may follow .PS in inches,
// ?man and .PS < file draws the picture which a file describes. A picture which
// ?man ends with .PF leaves troff where the picture began.
// ?man
// ?man A terminal shows the strings of a picture, its straight lines, boxes and
// ?man arrows, and the outlines of round shapes, as near as characters allow. It
// ?man shows no fill, colour, weight or turned string.
// ?man -S: Do not run the commands of sh, as without an option.
// ?man -U: Run the commands of sh.
// ?man ### OBJECTS
// ?man A picture is a list of statements, one on a line or apart by semicolons.
// ?man A comment runs from # to the end of its line, a backslash at the end of a
// ?man line joins the next one to it, and a line which begins with a point or a
// ?man backslash is given to troff in its place.
// ?man
// ?man `box`
// ?man : A rectangle, boxwid by boxht, with corners rounded by boxrad.
// ?man `circle`
// ?man : A circle of radius circlerad.
// ?man `ellipse`
// ?man : An ellipse, ellipsewid by ellipseht.
// ?man `arc`
// ?man : A quarter circle of radius arcrad, turning left, or right with cw.
// ?man `line`, `arrow`, `spline`
// ?man : A line of straight parts, one with a head at its end, or a smooth curve.
// ?man `move`
// ?man : A line which is not drawn.
// ?man `"string"`
// ?man : A string, which takes no room unless wid and ht say so.
// ?man `[ statements ]`
// ?man : A block, placed as one object. Its labels are reached as in B.A.n.
// ?man
// ?man Each object follows the one before it in the direction of the picture,
// ?man which right, left, up and down change. Within { } what moves is moved back.
// ?man ### ATTRIBUTES
// ?man `ht e`, `wid e`, `rad e`, `diam e`
// ?man : The height, width, radius or diameter.
// ?man `up e`, `down e`, `left e`, `right e`
// ?man : How far a line goes, or where the object is placed from here. A bare
// ?man expression goes in the direction of the picture.
// ?man `from p`, `to p`, `by x, y`, `then`
// ?man : Where a line begins, where its next part ends, how far it goes, and the
// ?man start of another part.
// ?man `at p`, `with .corner at p`
// ?man : Puts the middle of the object, or the point named, at a place.
// ?man `chop e`
// ?man : Shortens a line at both ends, circlerad when no length is given. Two of
// ?man them set one end each.
// ?man `->`, `<-`, `<->`
// ?man : The ends which have heads. A head is solid unless arrowhead is 0.
// ?man `dashed e`, `dotted e`, `solid`, `invis`
// ?man : How the lines are drawn; e is the length of a dash or of a gap.
#if FEATURE_PIC_THICKNESS
// ?man `thickness e`
// ?man : The weight of the lines in points.
#endif
// ?man `fill e`
// ?man : Fills the object with a grey from 0, white, to 1, black.
#if FEATURE_PIC_COLOR
// ?man `outline s`, `shaded s`, `color s`
// ?man : The colour of the lines, of the inside, or of both.
#endif
#if FEATURE_PIC_SLANT
// ?man `xslanted e`, `yslanted e`
// ?man : Leans a box: its top to the right, or its right side up.
#endif
// ?man `cw`, `ccw`
// ?man : The way an arc turns.
// ?man `same`
// ?man : The sizes, or the parts, of the last object of the kind.
// ?man `"string" ljust rjust above below`
// ?man : A string of the object, which stands about its middle unless a word
// ?man says which side.
#if FEATURE_PIC_ALIGNED
// ?man `aligned`
// ?man : Turns the strings of a line along it.
#endif
// ?man ### PLACES
// ?man A name which begins with a capital labels an object or a place:
// ?man `A: box`, `B: A.ne + (1, 0)`. Objects are also counted, as in `2nd last
// ?man circle`, `last []`, `last "string"` and `` `i'th box ``. The corners of an
// ?man object are .n .s .e .w .ne .nw .se .sw .c .start and .end, also written
// ?man `top of A` or `upper left of A`. .x .y .ht .wid and .rad are its numbers.
// ?man A place is also a pair x, y, the place Here, a sum or difference of places,
// ?man `e of the way between p and q`, `e <p, q>`, and `<p, q>`, which takes the x
// ?man of the first and the y of the second.
// ?man ### EXPRESSIONS
// ?man Numbers, variables and places are joined by + - * / % ^, compared by
// ?man == != < > <= >=, and joined by && || and !. Two strings may be compared by
// ?man == and !=. The functions are sin cos atan2 log exp sqrt int max min rand,
// ?man where log and exp are to base 10. `name = e` sets a variable of the block.
#if FEATURE_PIC_SRAND
// ?man The function srand seeds rand.
#endif
#if FEATURE_PIC_SCOPED_ASSIGN
// ?man The form `name := e` changes a variable where it is.
#endif
// ?man
// ?man The variables which size objects are arcrad arrowht arrowwid boxht boxwid
// ?man circlerad dashwid ellipseht ellipsewid lineht linewid moveht movewid textht
// ?man and textwid, in inches. The variable scale multiplies them all, and the
// ?man numbers of the picture are divided by it. The grey of fill is fillval, and
// ?man the largest picture is maxpswid by maxpsht.
#if FEATURE_PIC_ROUNDED_BOX
// ?man A box has round corners of the radius rad gives it, or boxrad.
#endif
#if FEATURE_PIC_THICKNESS
// ?man The weight of lines in points is linethick.
#endif
#if FEATURE_PIC_SPELLINGS
// ?man The words filled and centre are fill and center.
#endif
// ?man Variables and macros last from one picture to the next.
// ?man ### COMMANDS
// ?man `define name { body }`, `undef name`
// ?man : Makes or forgets a macro, whose body sees the arguments name(a, b) as $1
// ?man and $2. Any character may stand for each brace.
// ?man `for v = e to e by e do { body }`
// ?man : Does the body for each value; by *e multiplies.
// ?man `if e then { body } else { body }`
// ?man : Does one of the bodies.
// ?man `copy "file"`
// ?man : Reads the file here.
// ?man `copy "file" thru macro until "word"`
// ?man : Does a macro, or a body, for each line of the file, or of the lines which
// ?man follow without a file, with its words as $1 to $9.
// ?man `print args`
// ?man : Says the arguments on the standard error.
#if FEATURE_PIC_COMMAND
// ?man `command args`
// ?man : Writes the arguments as a line for troff.
#endif
// ?man `sprintf("format", e, ...)`
// ?man : A string, whose conversions are e, f and g.
#if FEATURE_PIC_PLOT
// ?man `plot e "format"`
// ?man : A string which shows a number.
#endif
#if FEATURE_PIC_FIGNAME
// ?man `figname = name;`
// ?man : Names a box of TeX. It is read and left out, as this pic writes troff.
#endif
// ?man `reset name, ...`
// ?man : Gives variables, or all of them, the values they began with.
// ?man `sh { command }`
// ?man : Runs a command of the shell, only with -U.
// ?man ## EXAMPLES
// ?man `box "in"; arrow; circle "out"`
// ?man : A box, an arrow leaving it and a circle where the arrow ends.
// ?man `A: box; move; B: box; arrow from A.n up 0.3 then right 1.25 to B.n`
// ?man : Two boxes joined over their tops.
// ?man ## SEE ALSO
// ?man eqn(1), tbl(1), troff(1)
int
main(int argc, char *argv[])
{
  ARGBEGIN
  {
    case 'S':
      unsafe = 0;
      break;
    case 'U':
      unsafe = 1;
      break;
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
