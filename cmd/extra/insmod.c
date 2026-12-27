/* see LICENSE file for copyright and license details */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "module.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s filename [args...]\n", argv0);
}

// ?man insmod: insert a module into the kernel
// ?man arguments: filename [args ...]
// ?man insmod inserts a kernel module from filename into the running kernel
// ?man Where the kernel finds modules by name, the name does for the file, and it loads what the module needs. Args are refused by a kernel whose modules take their settings from its environment.
int
main(int argc, char *argv[])
{
  char  *opts = NULL;
  size_t len  = 0, used = 0;
  int    i;

  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND;

  if (argc < 1)
    usage();

  for (i = 1; i < argc; i++)
    len += strlen(argv[i]) + 1;
  if (len) {
    opts = ecalloc(1, len);
    for (i = 1; i < argc; i++)
      used += snprintf(opts + used, len - used, "%s%s", i > 1 ? " " : "", argv[i]);
  }

  if (module_load(argv[0], opts) < 0)
    eprintf("loading %s:", argv[0]);

  free(opts);
  return 0;
}
