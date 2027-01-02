/*	$NetBSD: main.c,v 1.41 2020/04/05 15:25:39 joerg Exp $	*/

/*
 * Copyright (c) 1980, 1986, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * Copyright (c) 1997 Manuel Bouyer.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef lint
__COPYRIGHT("@(#) Copyright (c) 1980, 1986, 1993\
 The Regents of the University of California.  All rights reserved.");
#endif /* not lint */

#ifndef lint
__RCSID("$NetBSD: main.c,v 1.41 2020/04/05 15:25:39 joerg Exp $");
#endif /* not lint */

#include <sys/param.h>
#include <sys/time.h>
#include <ufs/ext2fs/ext2fs_dinode.h>
#include <ufs/ext2fs/ext2fs.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <signal.h>

#include "fsck.h"
#include "extern.h"
#include "fsutil.h"
#include "exitvalues.h"
#include "noreturn.h"

struct bufarea       bufhead;
struct bufarea       sblk;
struct bufarea       asblk;
struct bufarea      *pdirbp;
struct bufarea      *pbp;
struct bufarea      *getdatablk(daddr_t, long);
struct m_ext2fs      sblock;
struct dups         *duplist;
struct dups         *muldup;
struct zlncnt       *zlnhead;
struct inoinfo     **inphead, **inpsort;
long                 numdirs, listmax, inplast;
long                 dev_bsize;
long                 secsize;
char                 nflag;
char                 yflag;
int                  bflag;
int                  Uflag;
int                  debug;
int                  preen;
char                 havesb;
char                 skipclean;
int                  fsmodified;
int                  fsreadfd;
int                  fswritefd;
int                  rerun;
daddr_t              maxfsblock;
char                *blockmap;
ino_t                maxino;
ino_t                lastino;
char                *statemap;
u_char              *typemap;
int16_t             *lncntp;
ino_t                lfdir;
daddr_t              n_blks;
daddr_t              n_files;
struct ext2fs_dinode zino;

static int           checkfilesys(const char *, char *, long, int);
static noreturn void usage(void);
int                  unresolved;   /* a repair was refused */
int                  fatalpending; /* a fault was said and no repair has said yes since */

// ?man fsck.ext4: check and repair an ext file system, on a block device or an image file
// ?man synopsis: [-fnpy] filesystem
// ?man The check runs in five phases: blocks and sizes, path names, connectivity, reference counts and cylinder group
// ?man summaries. Without -p each phase is said as it starts. The last lines count the files, the used blocks and the free blocks.
// ?man Without -p or -y nothing is written: the header says (NO WRITE), every question about a repair is answered no, and the
// ?man file system is left as it is.
// ?man -f: Accepted and change nothing: the check is always made.
// ?man -n: Accepted and change nothing: a check that writes needs -p or -y, and -n with -y still writes.
// ?man -p preen: Make the repairs that are safe without a question, and say each one. A problem that needs a question stops
// ?man the check with UNEXPECTED INCONSISTENCY, which says to run the check by hand.
// ?man -y: Answer yes to every question, so every repair is made.
// ?man ## DIAGNOSTICS
// ?man
// ?man 0
// ?man : The file system is clean, or it was checked and nothing was repaired.
// ?man
// ?man 1
// ?man : Repairs were made and no problem is left.
// ?man
// ?man 4
// ?man : A repair was refused, or a problem is left.
// ?man
// ?man 8
// ?man : The check could not be made: the file cannot be opened or is not an ext file system, its layout is not supported,
// ?man it needs recovery and neither -p nor -y is given, or -p stopped at a problem that needs a question.
// ?man
// ?man 16
// ?man : The usage was wrong.
// ?man
// ?man 32
// ?man : The check was stopped by a signal.
// ?man
// ?man 1 and 4 are or-ed, so a repair with a problem left is 5.
int
main(int argc, char *argv[])
{
  int result;

  ARGBEGIN
  {
    case 'n':
    case 'f':
      break;
    case 'p':
      preen = 1;
      break;
    case 'y':
      yflag = 1;
      break;
    default:
      usage();
  }
  ARGEND
  if (argc != 1)
    usage();
  /* a check that may not write is the default: what repairs asks to (-p for what is safe, -y for
   * all) */
  nflag  = !(preen || yflag);
  result = checkfilesys(argv[0], NULL, 0, 0);
  return fshut(stdout, "<stdout>") ? FSCK_EXIT_CHECK_FAILED : result;
}

/*
 * Check the specified filesystem.
 */
/* the signature is the one the caller of checkfilesys is written against */
static int
checkfilesys(const char *filesys, char *mntpt, long auxdata, int child)
{
  (void)mntpt;
  (void)auxdata;
  daddr_t        n_bfree;
  struct dups   *dp;
  struct zlncnt *zlnp;
  int            i, left, modified;

  if (preen && child)
    (void)signal(SIGQUIT, voidquit);
  setcdevname(filesys, preen);
  if (debug && preen)
    pwarn("starting\n");
  switch (setup(filesys)) {
    case 0:
      return FSCK_EXIT_CHECK_FAILED;
    case -1:
      return FSCK_EXIT_OK;
  }
  orphans();

  /*
   * 1: scan inodes tallying blocks used
   */
  if (preen == 0) {
    if (sblock.e2fs.e2fs_rev > E2FS_REV0) {
      printf("** Last Mounted on %.64s\n", sblock.e2fs.e2fs_fsmnt);
    }
    printf("** Phase 1 - Check Blocks and Sizes\n");
  }
  pass1();

  /*
   * 1b: locate first references to duplicates, if any
   */
  if (duplist) {
    if (preen)
      pfatal("INTERNAL ERROR: dups with -p");
    printf("** Phase 1b - Rescan For More DUPS\n");
    pass1b();
  }

  /*
   * 2: traverse directories from root to mark all connected directories
   */
  if (preen == 0)
    printf("** Phase 2 - Check Pathnames\n");
  pass2();

  /*
   * 3: scan inodes looking for disconnected directories
   */
  if (preen == 0)
    printf("** Phase 3 - Check Connectivity\n");
  pass3();

  /*
   * 4: scan inodes looking for disconnected files; check reference counts
   */
  if (preen == 0)
    printf("** Phase 4 - Check Reference Counts\n");
  pass4();

  /*
   * 5: check and repair resource counts in cylinder groups
   */
  if (preen == 0)
    printf("** Phase 5 - Check Cyl groups\n");
  pass5();

  /*
   * print out summary statistics
   */
  n_bfree = sblock.e2fs.e2fs_fbcount;

  pwarn(
      "%lld files, %lld used, %lld free\n",
      (long long)n_files,
      (long long)n_blks,
      (long long)n_bfree
  );
  if (debug &&
      /* 9 reserved and unused inodes in FS */
      (n_files -= maxino - 9 - sblock.e2fs.e2fs_ficount))
    printf("%lld files missing\n", (long long)n_files);
  if (debug) {
    for (i = 0; i < sblock.e2fs_ncg; i++)
      n_blks += cgoverhead(i);
    n_blks += sblock.e2fs.e2fs_first_dblock;
    if (n_blks -= maxfsblock - n_bfree)
      printf("%lld blocks missing\n", (long long)n_blks);
    if (duplist != NULL) {
      printf("The following duplicate blocks remain:");
      for (dp = duplist; dp; dp = dp->next)
        printf(" %lld,", (long long)dp->dup);
      printf("\n");
    }
    if (zlnhead != NULL) {
      printf("The following zero link count inodes remain:");
      for (zlnp = zlnhead; zlnp; zlnp = zlnp->next)
        printf(" %llu,", (unsigned long long)zlnp->zlncnt);
      printf("\n");
    }
  }
  zlnhead = (struct zlncnt *)0;
  duplist = (struct dups *)0;
  muldup  = (struct dups *)0;
  inocleanup();
  if (fsmodified) {
    time_t t;
    (void)time(&t);
    sblock.e2fs.e2fs_wtime    = t;
    sblock.e2fs.e2fs_lastfsck = t;
    sbdirty();
  }
  left = unresolved || fatalpending;
  ckfini(!left);
  modified = fsmodified;
  free(blockmap);
  free(statemap);
  free((char *)lncntp);
  if (modified && !preen)
    printf("\n***** FILE SYSTEM WAS MODIFIED *****\n");
  if (modified && rerun)
    printf("\n***** PLEASE RERUN FSCK *****\n");
  /* as fsck(8) says: what was repaired, and what is left, both when both */
  return (modified ? FSCK_EXIT_CORRECTED : FSCK_EXIT_OK)
         | (left ? FSCK_EXIT_UNRESOLVED : FSCK_EXIT_OK);
}

static void
usage(void)
{
  (void)fprintf(stderr, "usage: %s [-fnpy] filesystem\n", argv0);
  exit(FSCK_EXIT_USAGE);
}
