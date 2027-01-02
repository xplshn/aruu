/* see LICENSE file for copyright and license details */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kvar.h"
#include "text.h"
#include "util.h"

static int
parsepair(char *pair)
{
  char *p;
  char *variable;
  char *value;

  for (p = pair; *p; p++) {
    if (p[0] == '.' && p[1] == '.') {
      weprintf("malformed input: %s\n", pair);
      return -1;
    }
  }
  p = strchr(pair, '=');
  if (p) {
    if (p[1] == '\0') {
      weprintf("malformed input: %s\n", pair);
      return -1;
    }
    *p    = '\0';
    value = &p[1];
  } else {
    value = NULL;
  }
  variable = pair;
  if (value) {
    if (kvar_set(variable, value) < 0) {
      weprintf("failed to set %s:", variable);
      return -1;
    }
  } else {
    if (kvar_get(variable, &value) < 0) {
      weprintf("failed to get %s:", variable);
      return -1;
    }
    printf("%s = %s\n", variable, value);
    free(value);
  }

  return 0;
}

static void
usage(void)
{
  eprintf("usage: %s [-p file] variable[=value]...\n", argv0);
}

// ?man sysctl: configure kernel parameters
// ?man arguments: variable[=value]...
// ?man View and modify kernel parameters at runtime.
int
main(int argc, char *argv[])
{
  FILE  *fp;
  char  *buf  = NULL, *p;
  char  *file = NULL;
  size_t size = 0;
  int    i;
  int    r = 0;

  ARGBEGIN
  {
    // ?man -p file: Read settings from the file.
    case 'p':
      file = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND;

  if (!file && argc < 1)
    usage();

  if (!file) {
    for (i = 0; i < argc; i++)
      if (parsepair(argv[i]) < 0)
        r = 1;
  } else {
    fp = fopen(file, "r");
    if (!fp)
      eprintf("fopen %s:", file);
    while (agetline(&buf, &size, fp) != -1) {
      p = buf;
      for (p = buf; *p == ' ' || *p == '\t'; p++)
        ;
      if (*p == '#' || *p == '\n')
        continue;
      for (p = buf; *p; p++) {
        if (*p == '\n') {
          *p = '\0';
          break;
        }
      }
      p = buf;
      if (parsepair(p) < 0)
        r = 1;
    }
    if (ferror(fp))
      eprintf("%s: read error:", file);
    free(buf);
    fclose(fp);
  }

  return r;
}
