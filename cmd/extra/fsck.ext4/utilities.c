/*	$NetBSD: utilities.c,v 1.23 2013/06/23 02:06:04 dholland Exp $	*/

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
__RCSID("$NetBSD: utilities.c,v 1.23 2013/06/23 02:06:04 dholland Exp $");
#endif /* not lint */

#include <sys/param.h>
#include <sys/time.h>
#include <ufs/ext2fs/ext2fs_dinode.h>
#include <ufs/ext2fs/ext2fs_dir.h>
#include <ufs/ext2fs/ext2fs.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <signal.h>

#include "fsutil.h"
#include "fsck.h"
#include "extern.h"
#include "exitvalues.h"

extern int unresolved;
extern int fatalpending;

long diskreads, totalreads; /* Disk cache statistics */

int
ftypeok(struct ext2fs_dinode *dp)
{
  switch (fs2h16(dp->e2di_mode) & IFMT) {
    case IFDIR:
    case IFREG:
    case IFBLK:
    case IFCHR:
    case IFLNK:
    case IFSOCK:
    case IFIFO:
      return (1);

    default:
      if (debug)
        printf("bad file type 0%o\n", fs2h16(dp->e2di_mode));
      return (0);
  }
}

int
reply(const char *question)
{
  int  persevere;
  char c;

  if (preen)
    pfatal("INTERNAL ERROR: GOT TO reply()");
  persevere = !strcmp(question, "CONTINUE");
  printf("\n");
  if (!persevere && (nflag || fswritefd < 0)) {
    unresolved = 1;
    printf("%s? no\n\n", question);
    return (0);
  }
  if (yflag || (persevere && nflag)) {
    printf("%s? yes\n\n", question);
    if (!persevere)
      fatalpending = 0;
    return (1);
  }
  do {
    printf("%s? [yn] ", question);
    (void)fflush(stdout);
    c = getc(stdin);
    while (c != '\n' && getc(stdin) != '\n')
      if (feof(stdin))
        return (0);
  } while (c != 'y' && c != 'Y' && c != 'n' && c != 'N');
  printf("\n");
  if (c == 'y' || c == 'Y') {
    if (!persevere)
      fatalpending = 0;
    return (1);
  }
  return (0);
}

/*
 * Malloc buffers and set up cache.
 */
void
bufinit(void)
{
  struct bufarea *bp;
  long            bufcnt, i;
  char           *bufp;

  diskreads = totalreads = 0;
  pbp = pdirbp   = (struct bufarea *)0;
  bufhead.b_next = bufhead.b_prev = &bufhead;
  bufcnt                          = MAXBUFSPACE / sblock.e2fs_bsize;
  if (bufcnt < MINBUFS)
    bufcnt = MINBUFS;
  for (i = 0; i < bufcnt; i++) {
    bp   = malloc(sizeof(struct bufarea));
    bufp = malloc((size_t)sblock.e2fs_bsize);
    if (bp == NULL || bufp == NULL) {
      free(bp);
      free(bufp);
      if (i >= MINBUFS)
        break;
      errexit("cannot allocate buffer pool");
    }
    bp->b_un.b_buf         = bufp;
    bp->b_prev             = &bufhead;
    bp->b_next             = bufhead.b_next;
    bufhead.b_next->b_prev = bp;
    bufhead.b_next         = bp;
    initbarea(bp);
  }
  bufhead.b_size = i; /* save number of buffers */
}

/*
 * Manage a cache of directory blocks.
 */
struct bufarea *
getdatablk(daddr_t blkno, long size)
{
  struct bufarea *bp;

  for (bp = bufhead.b_next; bp != &bufhead; bp = bp->b_next)
    if (bp->b_bno == EXT2_FSBTODB(&sblock, blkno))
      goto foundit;
  for (bp = bufhead.b_prev; bp != &bufhead; bp = bp->b_prev)
    if ((bp->b_flags & B_INUSE) == 0)
      break;
  if (bp == &bufhead)
    errexit("deadlocked buffer pool");
  getblk(bp, blkno, size);
  diskreads++;
  /* fall through */
foundit:
  totalreads++;
  bp->b_prev->b_next     = bp->b_next;
  bp->b_next->b_prev     = bp->b_prev;
  bp->b_prev             = &bufhead;
  bp->b_next             = bufhead.b_next;
  bufhead.b_next->b_prev = bp;
  bufhead.b_next         = bp;
  bp->b_flags |= B_INUSE;
  return (bp);
}

void
getblk(struct bufarea *bp, daddr_t blk, long size)
{
  daddr_t dblk;

  dblk = EXT2_FSBTODB(&sblock, blk);
  if (bp->b_bno != dblk) {
    flush(fswritefd, bp);
    bp->b_errs = bread(fsreadfd, bp->b_un.b_buf, dblk, size);
    bp->b_bno  = dblk;
    bp->b_size = size;
  }
}

void
flush(int fd, struct bufarea *bp)
{
  int   i, j, perblock;
  char *gdbuf;

  if (!bp->b_dirty)
    return;
  if (bp->b_errs != 0)
    pfatal(
        "WRITING %sZERO'ED BLOCK %lld TO DISK\n",
        (bp->b_errs == bp->b_size / dev_bsize) ? "" : "PARTIALLY ",
        (long long)bp->b_bno
    );
  bp->b_dirty = 0;
  bp->b_errs  = 0;
  bwrite(fd, bp->b_un.b_buf, bp->b_bno, (long)bp->b_size);
  if (bp != &sblk)
    return;
  /* a descriptor is twice the size in memory that it is on disk: setup reads them so */
  perblock = sblock.e2fs_bsize / E2FS_REV0_GD_SIZE;
  gdbuf    = calloc(1, sblock.e2fs_bsize);
  if (gdbuf == NULL)
    errexit("out of memory");
  for (i = 0; i < sblock.e2fs_ngdb; i++) {
    memset(gdbuf, 0, sblock.e2fs_bsize);
    for (j = 0; j < perblock && i * perblock + j < sblock.e2fs_ncg; j++)
      memcpy(gdbuf + j * E2FS_REV0_GD_SIZE, &sblock.e2fs_gd[i * perblock + j], E2FS_REV0_GD_SIZE);
    bwrite(
        fswritefd,
        gdbuf,
        EXT2_FSBTODB(&sblock, ((sblock.e2fs_bsize > 1024) ? 0 : 1) + i + 1),
        sblock.e2fs_bsize
    );
  }
  free(gdbuf);
}

void
ckfini(int markclean)
{
  struct bufarea *bp, *nbp;
  int             cnt = 0;

  if (fswritefd < 0) {
    (void)close(fsreadfd);
    return;
  }
  flush(fswritefd, &sblk);
  if (havesb && sblk.b_bno != SBOFF / dev_bsize && !preen && reply("UPDATE STANDARD SUPERBLOCKS")) {
    sblk.b_bno = SBOFF / dev_bsize;
    sbdirty();
    flush(fswritefd, &sblk);
    copyback_sb(&asblk);
    asblk.b_dirty = 1;
    flush(fswritefd, &asblk);
  }
  for (bp = bufhead.b_prev; bp && bp != &bufhead; bp = nbp) {
    cnt++;
    flush(fswritefd, bp);
    nbp = bp->b_prev;
    free(bp->b_un.b_buf);
    free(bp);
  }
  if (bufhead.b_size != cnt)
    errexit("Panic: lost %d buffers", bufhead.b_size - cnt);
  pbp = pdirbp = (struct bufarea *)0;
  if (markclean && (sblock.e2fs.e2fs_state & E2FS_ISCLEAN) == 0) {
    /*
     * Mark the file system as clean, and sync the superblock.
     */
    if (preen)
      pwarn("MARKING FILE SYSTEM CLEAN\n");
    else if (!reply("MARK FILE SYSTEM CLEAN"))
      markclean = 0;
    if (markclean) {
      sblock.e2fs.e2fs_state = E2FS_ISCLEAN;
      /* a change like any other: a kernel that has it mounted still sees it unclean */
      fsmodified = 1;
      sbdirty();
      flush(fswritefd, &sblk);
    }
  }
  if (debug)
    printf(
        "cache missed %ld of %ld (%d%%)\n",
        diskreads,
        totalreads,
        (int)(diskreads * 100 / totalreads)
    );
  (void)close(fsreadfd);
  (void)close(fswritefd);
}

int
bread(int fd, char *buf, daddr_t blk, long size)
{
  off_t offset;

  offset = blk;
  offset *= dev_bsize;
  if (blk < 0 || pread(fd, buf, size, offset) != size)
    errexit("cannot read block %lld", (long long)blk);
  return 0;
}

void
bwrite(int fd, char *buf, daddr_t blk, long size)
{
  off_t offset;

  /* a failed write is not repaired by going on: what the file system has then is not what was
   * checked */
  offset = blk;
  offset *= dev_bsize;
  if (fd < 0 || blk < 0 || pwrite(fd, buf, size, offset) != size)
    errexit("cannot write block %lld: %s", (long long)blk, strerror(errno));
}

/*
 * allocate a data block
 */
int
allocblk(void)
{
  int i;

  for (i = 0; i < maxfsblock - 1; i++) {
    if (testbmap(i))
      continue;
    setbmap(i);
    n_blks++;
    return (i);
  }
  return (0);
}

/*
 * Free a previously allocated block
 */
void
freeblk(daddr_t blkno)
{
  struct inodesc idesc;

  idesc.id_blkno    = blkno;
  idesc.id_numfrags = 1;
  (void)pass4check(&idesc);
}

/*
 * Find a pathname
 */
void
getpathname(char *namebuf, size_t namebuflen, ino_t curdir, ino_t ino)
{
  int            len;
  char          *cp;
  struct inodesc idesc;
  static int     busy = 0;

  if (curdir == ino && ino == EXT2_ROOTINO) {
    (void)strlcpy(namebuf, "/", namebuflen);
    return;
  }
  if (busy || (statemap[curdir] != DSTATE && statemap[curdir] != DFOUND)) {
    (void)strlcpy(namebuf, "?", namebuflen);
    return;
  }
  busy = 1;
  memset(&idesc, 0, sizeof(struct inodesc));
  idesc.id_type = DATA;
  idesc.id_fix  = IGNORE;
  cp            = &namebuf[MAXPATHLEN - 1];
  *cp           = '\0';
  if (curdir != ino) {
    idesc.id_parent = curdir;
    goto namelookup;
  }
  while (ino != EXT2_ROOTINO) {
    idesc.id_number = ino;
    idesc.id_func   = findino;
    idesc.id_name   = "..";
    if ((ckinode(ginode(ino), &idesc) & FOUND) == 0)
      break;
  namelookup:
    idesc.id_number = idesc.id_parent;
    idesc.id_parent = ino;
    idesc.id_func   = findname;
    idesc.id_name   = namebuf;
    if ((ckinode(ginode(idesc.id_number), &idesc) & FOUND) == 0)
      break;
    len = strlen(namebuf);
    cp -= len;
    memcpy(cp, namebuf, (size_t)len);
    *--cp = '/';
    if (cp < &namebuf[EXT2FS_MAXNAMLEN])
      break;
    ino = idesc.id_number;
  }
  busy = 0;
  if (ino != EXT2_ROOTINO)
    *--cp = '?';
  memcpy(namebuf, cp, (size_t)(&namebuf[MAXPATHLEN] - cp));
}

/*
 * determine whether an inode should be fixed.
 */
int
dofix(struct inodesc *idesc, const char *msg)
{
  switch (idesc->id_fix) {
    case DONTKNOW:
      if (idesc->id_type == DATA)
        direrror(idesc->id_number, msg);
      else
        pwarn("%s", msg);
      if (preen) {
        printf(" (SALVAGED)\n");
        idesc->id_fix = FIX;
        return (ALTERED);
      }
      if (reply("SALVAGE") == 0) {
        idesc->id_fix = NOFIX;
        return (0);
      }
      idesc->id_fix = FIX;
      return (ALTERED);

    case FIX:
      return (ALTERED);

    case NOFIX:
    case IGNORE:
      return (0);

    default:
      errexit("UNKNOWN INODESC FIX MODE %d", idesc->id_fix);
  }
  return (0);
}
