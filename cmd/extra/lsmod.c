/* see LICENSE file for copyright and license details */

#include <stdio.h>
#include <stdlib.h>

#include "module.h"
#include "util.h"

static void
usage(void)
{
  eprintf("usage: %s\n", argv0);
}

static void
show(const struct Module *m, void *arg)
{
  (void)arg;
  printf("%-20s%8zu%3ld %s\n", m->name, m->size, m->refs, m->users);
}

// ?man lsmod: show the status of modules in the kernel
// ?man Lsmod formats and displays the modules the kernel has loaded.
int
main(int argc, char *argv[])
{
  ARGBEGIN
  {
    default:
      usage();
  }
  ARGEND;

  if (argc > 0)
    usage();

  printf("%-23s Size  Used by\n", "Module");
  if (module_each(show, NULL) < 0)
    eprintf("listing the modules:");

  if (fshut(stdout, "<stdout>"))
    return 1;
  return 0;
}
