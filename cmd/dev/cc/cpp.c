/* see license file for copyright and license details */
/* the preprocessor alone */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"

static void
usage(void)
{
  fprintf(
      stderr,
      "usage: %s [-D name[=value]] [-U name] [-I dir] [-isystem dir] [-iquote dir]\n"
      "\t[-idirafter dir] [-include file] [-nostdinc] [-undef] [-std=standard] [-P]\n"
      "\t[-M | -MM | -MD | -MMD] [-MP] [-MF file] [-MT target] [-lang-asm]\n"
      "\t[-t target] [-o out] [file]\n",
      argv0
  );
  exit(2);
}

int
main(int argc, char *argv[])
{
  const char *input = NULL, *output = NULL, *target = NULL;
  int         i, n;

  argv0 = progname(argv[0], "cpp");
  for (i = 1; i < argc; i += n) {
    n = ppoption(argc - i, argv + i);
    if (n)
      continue;
    n = 1;
    if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
      output = argv[i + 1];
      n      = 2;
    } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
      target = argv[i + 1];
      n      = 2;
    } else if ((argv[i][0] != '-' || !argv[i][1]) && !input) {
      input = argv[i];
    } else {
      usage();
    }
  }

  targinit(target);
  if (output && strcmp(output, "-") != 0 && !freopen(output, "w", stdout))
    fatal("open %s:", output);
  ppopen(input);
  ppflags |= PPNEWLINE;
  next();
  if (ppdepsonly() || ppdumpsmacros()) {
    while (tok.kind != TEOF)
      next();
    if (ppdumpsmacros())
      ppdumpmacros(stdout);
  } else {
    ppwrite(stdout);
  }
  ppdeps(stdout);

  if (fflush(stdout) != 0 || ferror(stdout))
    fatal("write failed");
  return 0;
}
