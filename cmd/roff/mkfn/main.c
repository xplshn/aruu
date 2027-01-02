#include <ctype.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "arg.h"
#include "mkfn.h"
#include "util.h"

struct options opt = {.res = 720};

int
mkfn_units(int w)
{
  int d = 72000 / opt.res;

  return (w < 0 ? w - d / 20 : w + d / 20) * 10 / d;
}

#if FEATURE_MKFN_OPENTYPE
/* whether a tag, which spaces pad, is in the list */
static int
listed(const char *list, const char *tag)
{
  char s[8];

  strlcpy(s, tag, sizeof(s));
  s[strcspn(s, " ")] = '\0';
  if (!strcmp(list, "list"))
    printf("%s\n", s);
  return strstr(list, s) != NULL;
}

/* without -S a font of one script keeps it, and another its default script or else latin */
int
mkfn_script(const char *script, int nscripts)
{
  static const char *chosen;

  if (!chosen)
    chosen = opt.scripts;
  if (!chosen) {
    if (nscripts == 1)
      return 1;
    chosen = !strcmp(script, "DFLT") ? "DFLT" : "latn";
  }
  return listed(chosen, script);
}

int
mkfn_lang(const char *lang, int nlangs)
{
  (void)nlangs;
  return !opt.langs || listed(opt.langs, lang);
}

/* the font of a collection that is wanted: by name, by its number from 1, or the first */
int
mkfn_font(const char *name)
{
  static int idx;

  idx++;
  if (!opt.font)
    return idx == 1;
  if (!strcmp(opt.font, "list"))
    printf("%s\n", name);
  if (isdigit((unsigned char)opt.font[0]) && atoi(opt.font) == idx)
    return 1;
  return !strcmp(opt.font, name);
}

/* the whole of the standard input: an opentype font is read from anywhere in it */
static struct blob
slurp(void)
{
  struct sbuf *sb = sbuf_make();
  char         buf[BUFSIZ];
  size_t       n;
  int          len;

  while ((n = fread(buf, 1, sizeof(buf), stdin)) > 0) {
    if (sbuf_len(sb) > INT_MAX / 4)
      eprintf("the font is too large\n");
    sbuf_mem(sb, buf, n);
  }
  len = sbuf_len(sb);
  return (struct blob){(unsigned char *)sbuf_take(sb), len};
}
#endif

// ?man mkfn: describe a font for troff
// ?man Mkfn reads the metrics of a font and writes the description which troff(1)
// ?man formats with and dpost(1) draws with: the width and the name of every
// ?man character, the ligatures and the kerning. An output device is a directory of
// ?man such descriptions beside a file DESC.
// ?man
#if FEATURE_MKFN_OPENTYPE
// ?man Besides AFM files it reads TrueType and OpenType fonts, whose rules of
// ?man substitution and positioning it writes too. The boxes of the glyphs of a
// ?man font with CFF outlines are not known, so a font eqn(1) is to set with wants
// ?man TrueType outlines.
// ?man
#endif
// ?man -a: Read an AFM file. This is the default.
// ?man -b: Write the bounding box of every glyph.
// ?man -c width: Read nothing and write a font of a terminal, every character of
// ?man which is a cell this many units wide.
// ?man -f path: Name the file of the font, which dpost embeds.
// ?man -k min: Leave out kerning smaller than this.
// ?man -l: Leave out the line of ligatures.
// ?man -n: Leave out the positions of the glyphs.
// ?man -p name: Use this PostScript name, not the one of the font.
// ?man -r res: Set the resolution of the device. The default is 720.
// ?man -s: Mark the font as special, searched for characters other fonts lack.
// ?man -t name: Set the name troff knows the font by.
#if FEATURE_MKFN_OPENTYPE
// ?man -F font: Describe this font of a collection, by name or by number from 1.
// ?man -g: Name glyphs in the rules of an OpenType font, never number them.
// ?man -L list: Keep the rules of these languages, separated by commas.
// ?man -o: Read a TrueType or OpenType font, or a collection of them.
// ?man -S list: Keep the rules of these scripts, separated by commas.
// ?man -w: Warn of rules which cannot be written.
// ?man
// ?man Given the word list, -F, -L and -S print what they could have been given.
#endif
// ?man ## SEE ALSO
// ?man dpost(1), eqn(1), troff(1)
// ?man ## HISTORY
// ?man Mkfn descends from neatmkfn, by Ali Gholami Rudi.
static void
usage(void)
{
#if FEATURE_MKFN_OPENTYPE
  eprintf(
      "usage: %s [-abglnosw] [-c width] [-f path] [-F font] [-k min] [-L langs] [-p name] [-r "
      "res]\n"
      "       [-S scripts] [-t name] <input >output\n",
      argv0
  );
#else
  eprintf(
      "usage: %s [-ablns] [-c width] [-f path] [-k min] [-p name] [-r res] [-t name] <input "
      ">output\n",
      argv0
  );
#endif
}

int
main(int argc, char *argv[])
{
  int cell = 0;
#if FEATURE_MKFN_OPENTYPE
  int afm = 1;
#endif

  ARGBEGIN
  {
    case 'a':
#if FEATURE_MKFN_OPENTYPE
      afm = 1;
#endif
      break;
    case 'b':
      opt.bbox = 1;
      break;
    case 'c':
      cell = estrtonum(EARGF(usage()), 1, INT_MAX);
      break;
    case 'f':
      opt.path = EARGF(usage());
      break;
    case 'k':
      opt.kmin = estrtonum(EARGF(usage()), 0, INT_MAX);
      break;
    case 'l':
      opt.noligs = 1;
      break;
    case 'n':
      opt.nopos = 1;
      break;
    case 'p':
      opt.psname = EARGF(usage());
      break;
    case 'r':
      opt.res = estrtonum(EARGF(usage()), 1, 72000);
      break;
    case 's':
      opt.special = 1;
      break;
    case 't':
      opt.name = EARGF(usage());
      break;
#if FEATURE_MKFN_OPENTYPE
    case 'o':
      afm = 0;
      break;
    case 'F':
      opt.font = EARGF(usage());
      break;
    case 'g':
      opt.byname = 1;
      break;
    case 'L':
      opt.langs = EARGF(usage());
      break;
    case 'S':
      opt.scripts = EARGF(usage());
      break;
    case 'w':
      opt.warn = 1;
      break;
#endif
    default:
      usage();
  }
  ARGEND

  if (argc)
    usage();
  opt.listing = (opt.font && !strcmp(opt.font, "list")) || (opt.langs && !strcmp(opt.langs, "list"))
                || (opt.scripts && !strcmp(opt.scripts, "list"));
  if (cell) {
    chars_cell(cell);
    return fshut(stdout, "<stdout>");
  }
#if FEATURE_MKFN_OPENTYPE
  if (!afm) {
    struct blob file = slurp();

    if (!ferror(stdin))
      otf_read(file);
    return fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");
  }
#endif
  afm_read(stdin);
  return fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");
}
