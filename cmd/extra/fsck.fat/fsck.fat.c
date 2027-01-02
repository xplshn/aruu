/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (C) 1995 Wolfgang Solfrank
 * Copyright (c) 1995 Martin Husemann
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHORS ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "littleendian.h"
#if defined(__RCSID) && !defined(lint)
__RCSID("$NetBSD: main.c,v 1.10 1997/10/01 02:18:14 enami Exp $");
#endif /* not lint */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <stdarg.h>

#include "fsutil.h"
#include "ext.h"
#include "util.h"
#include "noreturn.h"

int alwaysno;   /* assume "no" for all questions */
int alwaysyes;  /* assume "yes" for all questions */
int preen;      /* set when preening */
int rdonly;     /* device is opened read only (supersedes above) */
int skipclean;  /* skip clean file systems if preening */
int allow_mmap; /* Allow the use of mmap(), if possible */

static noreturn void usage(void);

static void
usage(void)
{
  weprintf("usage: %s [-fMnpy] filesystem ...\n", argv0);
  exit(FSCK_USAGE);
}

// ?man fsck.fat: check and repair FAT12, FAT16, and FAT32 filesystems
// ?man arguments: filesystem ...
// ?man Fsck.fat checks the FAT file system of each device or image given, and repairs what it finds, asking first.
// ?man -f: Check even a clean filesystem in preen mode.
// ?man -M: Read the FAT without mapping it into memory.
// ?man -n: Check read-only and answer no to all repair questions.
// ?man -p: Automatically fix problems that can be repaired safely.
// ?man -y: Answer yes to all repair questions.
int
main(int argc, char **argv)
{
  int ret = 0, erg;

  skipclean  = 1;
  allow_mmap = 1;
  ARGBEGIN
  {
    // ?man -C: Accepted for fsck_ffs, and does nothing.
    case 'C': /* for fsck_ffs compatibility */
      break;
    case 'f':
      skipclean = 0;
      break;
    // ?man -F: Exit at once with status 5: fsck asks so for a check in the background, and there is none.
    case 'F':
      /*
       * We can never run in the background.  We must exit
       * silently with a nonzero exit code so that fsck(8)
       * can probe our support for -F.  The exit code
       * doesn't really matter, but we use an unusual one
       * in case someone tries -F directly.  The -F flag
       * is intentionally left out of the usage message.
       */
      exit(5);
    case 'n':
      alwaysno  = 1;
      alwaysyes = 0;
      break;
    case 'y':
      alwaysyes = 1;
      alwaysno  = 0;
      break;

    case 'p':
      preen = 1;
      break;

    case 'M':
      allow_mmap = 0;
      break;

    default:
      usage();
      break;
  }
  ARGEND

  if (!argc)
    usage();

  while (--argc >= 0) {
    setcdevname(*argv, preen);
    erg = checkfilesys(*argv++);
    ret |= erg;
  }

  if (fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>"))
    ret |= FSCK_FAILED;
  return ret;
}

/*VARARGS*/
int
ask(int def, const char *fmt, ...)
{
  va_list ap;

  char prompt[256];
  int  c;

  if (alwaysyes || alwaysno || rdonly)
    def = (alwaysyes && !rdonly && !alwaysno);

  if (preen) {
    if (def)
      printf("FIXED\n");
    return def;
  }

  va_start(ap, fmt);
  vsnprintf(prompt, sizeof(prompt), fmt, ap);
  va_end(ap);
  if (alwaysyes || alwaysno || rdonly) {
    printf("%s? %s\n", prompt, def ? "yes" : "no");
    return def;
  }
  do {
    printf("%s? [yn] ", prompt);
    fflush(stdout);
    c = getchar();
    while (c != '\n' && getchar() != '\n')
      if (feof(stdin))
        return 0;
  } while (c != 'y' && c != 'Y' && c != 'n' && c != 'N');
  return c == 'y' || c == 'Y';
}
