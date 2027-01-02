/*
 * NEATROFF TYPESETTING SYSTEM
 *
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
#include "troff.h"
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void
tr_full(const char *what, int max)
{
  eprintf("more than %d %s\n", max, what);
}

/* parse the argument of -r and -d options */
static void
cmddef(char *arg, int *reg, char **def)
{
  char  regname[RNLEN] = "";
  char *eq             = strchr(arg, '=');
  memcpy(regname, arg, eq ? MIN(RNLEN - 1, (int)(eq - arg)) : 1);
  *reg = map(regname);
  *def = eq ? eq + 1 : arg + 1;
}

/* find the macro specified with -m option */
static int
cmdmac(char *dir, char *arg)
{
  char path[PATHLEN];
  snprintf(path, sizeof(path), "%s/%s.tmac", dir, arg);
  if (access(path, R_OK) != 0)
    snprintf(path, sizeof(path), "%s/tmac.%s", dir, arg);
  if (access(path, R_OK) != 0)
    snprintf(path, sizeof(path), "%s/%s", dir, arg);
  if (access(path, R_OK) != 0)
    return 1;
  in_queue(path);
  return 0;
}

// ?man troff: format documents
// ?man arguments: [file ...]
// ?man Troff reads text with formatting requests from the files, or from its
// ?man standard input, and writes a description of the pages which dpost(1) draws.
// ?man The requests, escapes and registers are those of troff.
// ?man
// ?man The device term is a terminal, where every character is a cell, ten to the
// ?man inch, and six lines are an inch. A manual page is read with
// ?man `troff -T term -man page | dpost -f txt`.
// ?man
// ?man -C: Read in compatibility mode, where names have two characters.
// ?man -d name=value: Define a string.
// ?man -F dir: Read fonts from the directory.
// ?man -M dir: Read macros from the directory.
// ?man -m name: Read the macros of that name before the files. -man reads those of
// ?man a manual page, which set the line length from the register LL.
// ?man -r name=value: Set a number register.
// ?man -T device: Format for the device.
#if FEATURE_TROFF_IF_DEFINED
// ?man
// ?man The conditions d, r and c of if ask whether a name, a register or a
// ?man character is there.
#endif
#if FEATURE_TROFF_IF_COLOR_FONT
// ?man
// ?man The conditions m and F ask whether a color or a font is there.
#endif
#if FEATURE_TROFF_FTR
// ?man
// ?man The request ftr gives a font another name.
#endif
#if FEATURE_TROFF_LINE_WIDTH
// ?man
// ?man The escape `\D't n'` sets the weight of the lines drawn after it.
#endif
#if FEATURE_TROFF_MAN_LINKS
// ?man
// ?man The macros of -man take UR, UE, MT, ME, MR, URL and MTO for links and
// ?man references.
#endif
#if FEATURE_TROFF_MAN_SYNOPSIS
// ?man
// ?man The macros of -man take SY, YS, OP and TQ for synopses.
#endif
#if FEATURE_TROFF_COMPAT_DEFINES
// ?man
// ?man `de1`, `am1`, `ds1`, `as1`
// ?man : As de, am, ds and as.
#endif
#if FEATURE_TROFF_BLANK_MACROS
// ?man
// ?man `blm name`, `lsm name`
// ?man : The macro a blank line, or one which begins with blanks, calls.
#endif
#if FEATURE_TROFF_CHAR_DEFINE
// ?man
// ?man `char c text`, `rchar c ...`
// ?man : Defines what a character is drawn as, and undoes that.
#endif
#if FEATURE_TROFF_FONT_CHAR_DEFINE
// ?man
// ?man `ochar font c text`
// ?man : Defines a character in one font.
#endif
#if FEATURE_TROFF_CHOP
// ?man
// ?man `chop name`
// ?man : Takes the last character off a macro or string.
#endif
#if FEATURE_TROFF_COLOR
// ?man
// ?man `cl color`
// ?man : Sets the color of what follows. The escape `\m` does so within a line,
// ?man and the register `.m` is the color.
#endif
#if FEATURE_TROFF_STRING_COPY
// ?man
// ?man `co from to`, `co+ from to`
// ?man : Copies a macro or string, or appends it to another.
#endif
#if FEATURE_TROFF_STRING_FILES
// ?man
// ?man `co> name file`, `co< name file`
// ?man : Writes a macro or string to a file, and reads one from it.
#endif
#if FEATURE_TROFF_LONG_NAMES
// ?man
// ?man `cp n`
// ?man : Reads names of two characters, as troff did, while n is not zero.
#endif
#if FEATURE_TROFF_DEVICE_REQUEST
// ?man
// ?man `dv text`
// ?man : Gives the output device a command.
#endif
#if FEATURE_TROFF_SENTENCE_CHARS
// ?man
// ?man `eos ends after`
// ?man : The characters which end a sentence, and those which may follow them.
#endif
#if FEATURE_TROFF_ENV_COPY
// ?man
// ?man `evc name`
// ?man : Makes the environment a copy of another.
#endif
#if FEATURE_TROFF_FONT_FEATURES
// ?man
// ?man `ff font +-feature`, `ffsc font script language`, `fmap font from to`
// ?man : The features of a font, its script and language, and other glyphs for its
// ?man characters.
#endif
#if FEATURE_TROFF_FONT_SPECIAL
// ?man
// ?man `fspecial font special ...`
// ?man : The fonts searched for what a font lacks, while it is in use.
#endif
#if FEATURE_TROFF_FONT_ZOOM
// ?man
// ?man `fzoom font n`
// ?man : Draws a font larger or smaller than its size, n thousandths.
#endif
#if FEATURE_TROFF_HYPHEN_CODES
// ?man
// ?man `hcode a b ...`, `hlm n`, `hpf patterns words codes`, `hpfa patterns words codes`
// ?man : Hyphenates a character as another, limits hyphenated lines which follow one
// ?man another, and reads hyphenation patterns.
#endif
#if FEATURE_TROFF_HYPHEN_TUNE
// ?man
// ?man `hycost a b c`, `hydash chars`, `hystop chars`, `pmll n cost`
// ?man : The cost of hyphenating, the characters a line breaks after, those which stop
// ?man hyphenation, and the shortest last line of a paragraph.
#endif
#if FEATURE_TROFF_INDENT_RIGHT
// ?man
// ?man `in2 length`, `ti2 length`
// ?man : The indent from the right.
#endif
#if FEATURE_TROFF_KERN
// ?man
// ?man `kn n`
// ?man : Kerns pairs of characters while n is not zero.
#endif
#if FEATURE_TROFF_TRACK_KERN
// ?man
// ?man `tkf font s1 n1 s2 n2`
// ?man : Spaces the characters of a font by its size.
#endif
#if FEATURE_TROFF_SENTENCE_SPACE
// ?man
// ?man `ss word sentence`
// ?man : The second number is the space between sentences.
#endif
#if FEATURE_TROFF_SPACE_SHRINK
// ?man
// ?man `ssh n`
// ?man : How far the spaces of a line may shrink, in percent.
#endif
#if FEATURE_TROFF_ARG_LISTS
// ?man
// ?man `shift n`
// ?man : Drops the first arguments of a macro. The escapes `\$*`, `\$@` and `\$0`
// ?man give all the arguments and the name of a macro, which may have more than nine.
#endif
#if FEATURE_TROFF_LINE_COMMENT
// ?man
// ?man `\#`
// ?man : A comment which takes the end of its line with it.
#endif
#if FEATURE_TROFF_DEFERRED_ESCAPE
// ?man
// ?man `\E`
// ?man : The escape character, which copy mode does not interpret.
#endif
#if FEATURE_TROFF_INLINE_REGISTER
// ?man
// ?man `\R'name n'`
// ?man : Sets a register within a line, as `.nr` does.
#endif
#if FEATURE_TROFF_ITALIC_CORRECTION
// ?man
// ?man `\/`, `\,`
// ?man : The space a slanted character needs after it, and before it.
#endif
#if FEATURE_TROFF_GLYPH_BOUNDS
// ?man
// ?man `.nr bbllx`, `bblly`, `bburx`, `bbury`
// ?man : The registers `\w` leaves the bounds of the ink in.
#endif
#if FEATURE_TROFF_CONDITION_ESCAPE
// ?man
// ?man `\?'n@a@b@'`
// ?man : The text a while n is more than zero, and b otherwise.
#endif
#if FEATURE_TROFF_ZERO_WIDTH_STRING
// ?man
// ?man `\Z'text'`
// ?man : Sets the text and goes back to where it began.
#endif
#if FEATURE_TROFF_BREAK_POINT
// ?man
// ?man `\:`
// ?man : Where a word may be broken without a hyphen.
#endif
#if FEATURE_TROFF_FILE_DIRECTORY
// ?man
// ?man `.D`
// ?man : The register of the directory of the file being read.
#endif
#if FEATURE_TROFF_YEAR_REGISTER
// ?man
// ?man `.yr`
// ?man : The register of the year with its century.
#endif
#if FEATURE_TROFF_NEAT_REGISTER
// ?man
// ?man `.neat`
// ?man : The register which is one, by which macros know neatroff.
#endif
#if FEATURE_TROFF_BIDI
// ?man
// ?man `>>`, `<<`
// ?man : Sets text from the left, or from the right. After either, `\<` and `\>` do so
// ?man within a line, and before both they are the characters.
#endif
#if FEATURE_TROFF_PARAGRAPH_ADJUST
// ?man
// ?man `ad p`, `ad q`
// ?man : Breaks whole paragraphs into lines at once.
#endif
#if FEATURE_TROFF_KESHIDEH
// ?man
// ?man `ad k`
// ?man : Stretches Arabic words to fill a line.
#endif
#if FEATURE_TROFF_NOFILL_ADJUST
// ?man
// ?man `ad L`, `ad R`, `ad C`
// ?man : Sets unfilled lines left, right or centred.
#endif
#if FEATURE_TROFF_MAN_SETTINGS
// ?man ### Settings of a manual page
// ?man The macros of -man take these from -r and -d. Lengths are written with a
// ?man unit, as in `-r IN=7n`. The addresses of links are always written out.
// ?man
// ?man `-r LL=length`, `-r LT=length`, `-r PO=length`
// ?man : The line length, the length of headings and footings, and the offset of
// ?man the page.
// ?man
// ?man `-r BP=length`, `-r IN=length`, `-r SN=length`
// ?man : The inset of paragraphs, of tagged and indented ones from there, and of
// ?man subsection headings.
// ?man
// ?man `-r TS=length`
// ?man : The least room between a tag of TP and the text beside it.
// ?man
// ?man `-r CS=1`, `-r CT=1`
// ?man : Section headings, and the title in headings and footings, in capitals.
// ?man
// ?man `-d HF=font`, `-d MF=font`
// ?man : The font of headings, and of the names of pages.
// ?man
// ?man `-d AD=mode`, `-r HY=mode`
// ?man : How lines are adjusted and hyphenated, as ad and hy take it. Zero
// ?man hyphenates nothing.
// ?man
// ?man `-r cR=0`
// ?man : Cut the page of a terminal into sheets with their own headings, in place of
// ?man one as long as the text.
// ?man
// ?man `-r C1=1`, `-r P=number`, `-r X=number`
// ?man : Number sheets on from one manual page to the next, begin at this number,
// ?man and number those after this one with letters.
// ?man
// ?man `-r D1=1`, `-r FT=length`
// ?man : Lay footings out for two sided printing, and put them this far from the
// ?man foot of the sheet, a negative length.
// ?man
// ?man `-r Q=1`
// ?man : Leave the headings and footings out.
// ?man
// ?man `-r S=size`
// ?man : The point size of the text on paper.
#endif
// ?man ## ENVIRONMENT
// ?man ROFF_DEVICE
// ?man : The device, when -T does not name one.
// ?man ROFF_FONTS
// ?man : The directory of the fonts, when -F does not name one.
// ?man ROFF_MACROS
// ?man : The directory of the macros, when -M does not name one.
// ?man ## SEE ALSO
// ?man dpost(1), eqn(1), refer(1)
// ?man ## DIAGNOSTICS
// ?man The exit status is 1 when the device or a file cannot be read, and when a
// ?man document needs more of something than troff holds.
// ?man ## HISTORY
// ?man Troff was written by Joseph F. Ossanna in about 1973, in PDP-11 assembly
// ?man language, to drive the Graphic Systems CAT typesetter. It was rewritten in C
// ?man about 1975. In 1979 Brian W. Kernighan changed it to produce output for many
// ?man typesetters. This one descends from neatroff, by Ali Gholami Rudi.
static void
usage(void)
{
  eprintf(
      "usage: %s [-C] [-m macros] [-r reg=value] [-d string=value] [-T device] [-F fontdir]"
      " [-M macrodir] [file ...]\n",
      argv0
  );
}

int
main(int argc, char *argv[])
{
  char  *fdir = getenv(ROFF_FONTS_ENV);
  char  *mdir = getenv(ROFF_MACROS_ENV);
  char  *dev  = getenv(ROFF_DEVICE_ENV);
  char  *def;
  char **regs; /* the values of -r, which are in units only the device says */
  char **macs; /* the names of -m, looked for where -M says, wherever it stands */
  int    reg, ret, i, nregs = 0, nmacs = 0;

  if (!dev)
    dev = ROFF_DEVICE;
  if (!fdir)
    fdir = ROFF_FONTS;
  if (!mdir)
    mdir = ROFF_MACROS;
  regs = ecalloc(argc + 1, sizeof(regs[0]));
  macs = ecalloc(argc + 1, sizeof(macs[0]));
  ARGBEGIN
  {
    case 'C':
      n_cp = 1;
      break;
    case 'm':
      macs[nmacs++] = EARGF(usage());
      break;
    case 'r':
      regs[nregs++] = EARGF(usage());
      break;
    case 'd':
      cmddef(EARGF(usage()), &reg, &def);
      str_set(reg, def);
      break;
    case 'F':
      fdir = EARGF(usage());
      break;
    case 'M':
      mdir = EARGF(usage());
      break;
    case 'T':
      dev = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND

  setlocale(LC_CTYPE, ""); /* the widths of characters */
  /* nothing is to leave before .pi could take it, on a terminal too. opening the device writes */
  setvbuf(stdout, NULL, _IOFBF, BUFSIZ);
  if (dev_open(fdir, dev))
    eprintf("cannot open the device %s of %s\n", dev, fdir);
  hyph_init();
  env_init();
  tr_init();
  for (i = 0; i < nregs; i++) {
    cmddef(regs[i], &reg, &def);
    num_set(reg, eval_re(def, num_get(reg), 'u'));
  }
  free(regs);
  /* tmac.an reads what is built to be taken from these */
#if FEATURE_TROFF_MAN_SETTINGS
  num_set(map("}G"), 1);
#endif
#if FEATURE_TROFF_MAN_LINKS
  num_set(map("}L"), 1);
#endif
#if FEATURE_TROFF_MAN_SYNOPSIS
  num_set(map("}Y"), 1);
#endif
#if FEATURE_TROFF_MAN_QUOTES
  num_set(map("}Q"), 1);
#endif
#if FEATURE_TROFF_ARG_LISTS
  num_set(map("}R"), 1);
#endif
#if FEATURE_TROFF_LONG_NAMES
  num_set(map("}N"), 1);
#endif
  for (i = 0; i < nmacs; i++)
    if (strchr(macs[i], '/') || (cmdmac(mdir, macs[i]) && cmdmac(".", macs[i])))
      in_queue(macs[i]);
  free(macs);
  if (!argc)
    in_queue(NULL); /* standard input */
  for (i = 0; i < argc; i++)
    in_queue(!strcmp("-", argv[i]) ? NULL : argv[i]);
  out("s%d\n", n_s);
  out("f%d\n", n_f);
  ret = render();
  out("V%d\n", n_p);
  hyph_done();
  tr_done();
  env_done();
  dev_close();
  map_done();
  dir_done();
  ret |= fshut(stdout, "<stdout>"); /* closed before the program of .pi is waited for */
  return io_done() || in_failed() || ret;
}
