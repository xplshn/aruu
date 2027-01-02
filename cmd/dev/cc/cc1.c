#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"

static void
usage(void)
{
  fprintf(stderr, "usage: %s [-E] [-t target] [-o out] [preprocessor options] [input]\n", argv0);
  exit(2);
}

int
main(int argc, char *argv[])
{
  const char *input = NULL, *output = NULL, *target = NULL;
  bool        pponly = false;
  int         i, n;

  argv0 = progname(argv[0], "cproc-qbe");
  for (i = 1; i < argc; i += n) {
    n = ppoption(argc - i, argv + i);
    if (n)
      continue;
    n = 1;
    if (strcmp(argv[i], "-fms-extensions") == 0) {
      msextensions = true;
    } else if (strcmp(argv[i], "-fvisibility=hidden") == 0) {
      defaulthidden = true;
    } else if (strcmp(argv[i], "-fvisibility=default") == 0) {
      defaulthidden = false;
    } else if (strcmp(argv[i], "-ffunction-sections") == 0
               || strcmp(argv[i], "-fno-function-sections") == 0) {
      functionsections = argv[i][2] != 'n';
    } else if (strcmp(argv[i], "-fdata-sections") == 0
               || strcmp(argv[i], "-fno-data-sections") == 0) {
      datasections = argv[i][2] != 'n';
    } else if (strcmp(argv[i], "-E") == 0) {
      pponly = true;
    } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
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
  if (pponly || ppdepsonly()) {
    ppflags |= PPNEWLINE;
    next();
    if (ppdepsonly()) {
      while (tok.kind != TEOF)
        next();
    } else {
      ppwrite(stdout);
    }
  } else {
    scopeinit();
    next();
    while (tok.kind != TEOF) {
      if (tok.kind == T__ASM__) {
        asmfile();
      } else if (consume(TSEMICOLON)) {
        /* an empty declaration, as a macro that ends its own leaves */
      } else if (!decl(&filescope, NULL)) {
        error(
            &tok.loc,
            "expected declaration or "
            "function definition"
        );
      }
    }
    emittentativedefns();
    emitpending();
  }
  ppdeps(stdout);

  if (fflush(stdout) != 0 || ferror(stdout))
    fatal("write failed");
  return 0;
}
