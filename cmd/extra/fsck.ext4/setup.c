/*	$NetBSD: setup.c,v 1.39 2019/03/31 13:16:52 mlelstv Exp $	*/

/*
 * Copyright (c) 1980, 1986, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *	notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *	notice, this list of conditions and the following disclaimer in the
 *	documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *	may be used to endorse or promote products derived from this software
 *	without specific prior written permission.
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
 *	notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *	notice, this list of conditions and the following disclaimer in the
 *	documentation and/or other materials provided with the distribution.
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
#if 0
static char sccsid[] = "@(#)setup.c	8.5 (Berkeley) 11/23/94";
#else
__RCSID("$NetBSD: setup.c,v 1.39 2019/03/31 13:16:52 mlelstv Exp $");
#endif
#endif /* not lint */

#define FSTYPENAMES
#include <sys/param.h>
#include <sys/time.h>
#include <ufs/ext2fs/ext2fs_dinode.h>
#include <ufs/ext2fs/ext2fs.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/file.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>

#include "fsck.h"
#include "extern.h"
#include "fsutil.h"
#include "diskutil.h"
#include "exitvalues.h"

void       badsb(int, const char *);
static int readsb(int);

static uint64_t volume_bytes;
int
setup(const char *dev)
{
  long            cg, i;
  long            bmapsize;
  struct stat     statb;
  struct BlockDev target = {0};
  off_t           sizepb;
  uint64_t        maxfilesize;
  int             flags = O_RDONLY | O_NONBLOCK | O_NOCTTY;

  flags |= blockdev_claim_flags();
  /* one descriptor, two uses: the claim of the device is exclusive, so it cannot be opened a second time to write */
  if (!nflag)
    flags = (flags & ~O_RDONLY) | O_RDWR;
  havesb    = 0;
  fswritefd = -1;
  if ((fsreadfd = open(dev, flags)) < 0 || fstat(fsreadfd, &statb) < 0)
    enprintf(FSCK_EXIT_CHECK_FAILED, "%s:", dev);
  if (!nflag && (fswritefd = dup(fsreadfd)) < 0)
    enprintf(FSCK_EXIT_CHECK_FAILED, "%s:", dev);
  if (S_ISREG(statb.st_mode))
    volume_bytes = statb.st_size;
  else if (S_ISBLK(statb.st_mode) || S_ISCHR(statb.st_mode)) {
    target.fd = fsreadfd;
    blockdev_sys_size(&target);
    volume_bytes = target.size;
  }
  if (!volume_bytes)
    errexit("%s: cannot determine volume size", dev);
  printf("** %s%s\n", dev, nflag ? " (NO WRITE)" : "");
  fsmodified = 0;
  lfdir      = 0;
  initbarea(&sblk);
  initbarea(&asblk);
  sblk.b_un.b_buf  = malloc(SBSIZE);
  asblk.b_un.b_buf = malloc(SBSIZE);
  if (sblk.b_un.b_buf == NULL || asblk.b_un.b_buf == NULL)
    errexit("cannot allocate space for superblock");
  dev_bsize = secsize = DEV_BSIZE;
  if (!readsb(1))
    return 0;
  if (sblock.e2fs.e2fs_features_incompat & EXT2F_INCOMPAT_REPLAY_JOURNAL) {
    /* what the replay wrote is the file system: the superblock is read again, and the whole is checked, whatever it says of itself */
    journal_replay();
    journal_done();
    skipclean = 0;
    if (!readsb(1))
      return 0;
  }
  maxfsblock  = sblock.e2fs.e2fs_bcount;
  maxino      = sblock.e2fs_ncg * sblock.e2fs.e2fs_ipg;
  sizepb      = sblock.e2fs_bsize;
  maxfilesize = sblock.e2fs_bsize * EXT2FS_NDADDR - 1;
  for (i = 0; i < EXT2FS_NIADDR; i++) {
    sizepb *= EXT2_NINDIR(&sblock);
    maxfilesize += sizepb;
  }
  /*
   * Check and potentially fix certain fields in the super block.
   */
  if (/* (sblock.e2fs.e2fs_rbcount < 0) || */
      (sblock.e2fs.e2fs_rbcount > sblock.e2fs.e2fs_bcount)
  ) {
    pfatal("IMPOSSIBLE RESERVED BLOCK COUNT=%d IN SUPERBLOCK", sblock.e2fs.e2fs_rbcount);
    if (reply("SET TO DEFAULT") == 1) {
      sblock.e2fs.e2fs_rbcount = sblock.e2fs.e2fs_bcount * MINFREE / 100;
      sbdirty();
      dirty(&asblk);
    }
  }
  if (sblock.e2fs.e2fs_bpg != sblock.e2fs.e2fs_fpg) {
    pfatal("WRONG FPG=%d (BPG=%d) IN SUPERBLOCK", sblock.e2fs.e2fs_fpg, sblock.e2fs.e2fs_bpg);
    return 0;
  }
  if (asblk.b_dirty && !bflag) {
    copyback_sb(&asblk);
    flush(fswritefd, &asblk);
  }
  /*
   * read in the summary info.
   */

  sblock.e2fs_gd = ecalloc(sblock.e2fs_ncg, sizeof(*sblock.e2fs_gd));
  for (i = 0; i < sblock.e2fs_ngdb; i++) {
    char buf[4096];
    int  j;
    int  perblock = sblock.e2fs_bsize / E2FS_REV0_GD_SIZE;

    bread(
        fsreadfd,
        buf,
        EXT2_FSBTODB(&sblock, sblock.e2fs.e2fs_first_dblock + i + 1),
        sblock.e2fs_bsize
    );
    for (j = 0; j < perblock && i * perblock + j < sblock.e2fs_ncg; j++)
      memcpy(&sblock.e2fs_gd[i * perblock + j], buf + j * E2FS_REV0_GD_SIZE, E2FS_REV0_GD_SIZE);
  }
  for (cg = 0; cg < sblock.e2fs_ncg; cg++) {
    const struct ext2_gd *gd = &sblock.e2fs_gd[cg];
    uint64_t first           = (uint64_t)cg * sblock.e2fs.e2fs_bpg + sblock.e2fs.e2fs_first_dblock;
    uint64_t end             = MIN(first + sblock.e2fs.e2fs_bpg, maxfsblock);
    uint32_t blockmap        = fs2h32(gd->ext2bgd_b_bitmap);
    uint32_t inodemap        = fs2h32(gd->ext2bgd_i_bitmap);
    uint32_t table           = fs2h32(gd->ext2bgd_i_tables);

    if (cgoverhead(cg) > end - first || (fs2h16(gd->ext2bgd_flags) & ~E2FS_BG_INODE_ZEROED)
        || blockmap < first || blockmap >= end || inodemap < first || inodemap >= end
        || table < first || table >= end || sblock.e2fs_itpg > end - table)
      errexit("invalid or unsupported group %ld", cg);
  }
  /*
   * allocate and initialize the necessary maps
   */
  bmapsize = roundup(howmany(maxfsblock, NBBY), sizeof(int16_t));
  blockmap = calloc((size_t)bmapsize, sizeof(char));
  if (blockmap == NULL) {
    printf("cannot alloc %u bytes for blockmap\n", (unsigned int)bmapsize);
    goto badsblabel;
  }
  statemap = calloc((size_t)(maxino + 2), sizeof(char));
  if (statemap == NULL) {
    printf("cannot alloc %u bytes for statemap\n", (unsigned int)(maxino + 1));
    goto badsblabel;
  }
  typemap = calloc((size_t)(maxino + 1), sizeof(char));
  if (typemap == NULL) {
    printf("cannot alloc %u bytes for typemap\n", (unsigned int)(maxino + 1));
    goto badsblabel;
  }
  lncntp = calloc((size_t)(maxino + 1), sizeof(int16_t));
  if (lncntp == NULL) {
    printf("cannot alloc %u bytes for lncntp\n", (unsigned int)((maxino + 1) * sizeof(int16_t)));
    goto badsblabel;
  }
  for (numdirs = 0, cg = 0; cg < sblock.e2fs_ncg; cg++) {
    numdirs += fs2h16(sblock.e2fs_gd[cg].ext2bgd_ndirs);
  }
  inplast = 0;
  numdirs = MAX(numdirs, 1);
  listmax = numdirs + 10;
  inpsort = calloc((unsigned int)listmax, sizeof(struct inoinfo *));
  inphead = calloc((unsigned int)numdirs, sizeof(struct inoinfo *));
  if (inpsort == NULL || inphead == NULL) {
    printf(
        "cannot alloc %u bytes for inphead\n", (unsigned int)(numdirs * sizeof(struct inoinfo *))
    );
    goto badsblabel;
  }
  bufinit();
  return 1;

badsblabel:
  ckfini(0);
  return 0;
}

/*
 * Read in the super block and its summary info, convert to host byte order.
 */
static int
readsb(int listerr)
{
  daddr_t super = bflag ? bflag : SBOFF / dev_bsize;

  if (bread(fsreadfd, (char *)sblk.b_un.b_fs, super, (long)SBSIZE) != 0)
    return 0;
  sblk.b_bno  = super;
  sblk.b_size = SBSIZE;

  /* Copy the superblock in memory */
  e2fs_sbload(sblk.b_un.b_fs, &sblock.e2fs);

  /*
   * run a few consistency checks of the super block
   */
  if (sblock.e2fs.e2fs_magic != E2FS_MAGIC) {
    badsb(listerr, "MAGIC NUMBER WRONG");
    return 0;
  }
  if (sblock.e2fs.e2fs_log_bsize > 2) {
    badsb(listerr, "BAD LOG_BSIZE");
    return 0;
  }
  if (sblock.e2fs.e2fs_rev > E2FS_REV0
      && (!powerof2(sblock.e2fs.e2fs_inode_size)
          || sblock.e2fs.e2fs_inode_size < EXT2_REV0_DINODE_SIZE
          || sblock.e2fs.e2fs_inode_size > (1024 << sblock.e2fs.e2fs_log_bsize))) {
    badsb(listerr, "BAD INODE_SIZE");
    return 0;
  }

  if ((sblock.e2fs.e2fs_features_incompat & ~EXT2F_INCOMPAT_SUPP_FSCK)
      || (sblock.e2fs.e2fs_features_rocompat & ~EXT2F_ROCOMPAT_SUPP_FSCK)
      || (sblock.e2fs.e2fs_features_compat & ~EXT2F_COMPAT_SUPP_FSCK))
    errexit("unsupported ext layout");
  if ((sblock.e2fs.e2fs_features_compat & EXT2F_COMPAT_HASJOURNAL)
      && (fs2h32(sblk.b_un.b_fs->e3fs_journal_inum) != 8 || sblk.b_un.b_fs->e3fs_journal_dev != 0))
    errexit("unsupported journal layout");
  /* what the kernel left half done is for this program to repair, but only when it may write; the orphan list it cannot */
  if ((sblk.b_un.b_fs->e3fs_last_orphan && !(sblock.e2fs.e2fs_features_incompat & EXT2F_INCOMPAT_REPLAY_JOURNAL))
      || (nflag && sblock.e2fs.e2fs_state != E2FS_ISCLEAN))
    errexit("filesystem requires recovery");
  if (sblock.e2fs.e2fs_rev > E2FS_REV1
      || sblock.e2fs.e2fs_first_dblock != (sblock.e2fs.e2fs_log_bsize == 0)
      || sblock.e2fs.e2fs_bcount <= sblock.e2fs.e2fs_first_dblock || !sblock.e2fs.e2fs_bpg
      || !sblock.e2fs.e2fs_ipg || sblock.e2fs.e2fs_bpg > (8192U << sblock.e2fs.e2fs_log_bsize)
      || sblock.e2fs.e2fs_ipg > (8192U << sblock.e2fs.e2fs_log_bsize) || sblock.e2fs.e2fs_ipg % 8
      || (uint64_t)sblock.e2fs.e2fs_bcount * (1024U << sblock.e2fs.e2fs_log_bsize) > volume_bytes)
    errexit("invalid ext geometry");
  sblock.e2fs_ncg = howmany(
      (uint64_t)sblock.e2fs.e2fs_bcount - sblock.e2fs.e2fs_first_dblock, sblock.e2fs.e2fs_bpg
  );
  sblock.e2fs_fsbtodb = sblock.e2fs.e2fs_log_bsize + 1;
  sblock.e2fs_bsize   = 1024 << sblock.e2fs.e2fs_log_bsize;
  sblock.e2fs_bshift  = LOG_MINBSIZE + sblock.e2fs.e2fs_log_bsize;
  sblock.e2fs_qbmask  = sblock.e2fs_bsize - 1;
  sblock.e2fs_bmask   = ~sblock.e2fs_qbmask;
  sblock.e2fs_ngdb    = howmany(sblock.e2fs_ncg, sblock.e2fs_bsize / E2FS_REV0_GD_SIZE);
  sblock.e2fs_ipb     = sblock.e2fs_bsize / EXT2_DINODE_SIZE(&sblock);
  sblock.e2fs_itpg    = howmany(sblock.e2fs.e2fs_ipg, sblock.e2fs_ipb);

  if ((uint64_t)sblock.e2fs_ncg * sblock.e2fs.e2fs_ipg != sblock.e2fs.e2fs_icount
      || sblock.e2fs.e2fs_icount < EXT2_FIRSTINO || sblock.e2fs.e2fs_icount >= UINT32_MAX - 2
      || 1 + sblock.e2fs_ngdb > sblock.e2fs.e2fs_bpg)
    errexit("invalid ext group or inode count");
  havesb = 1;
  return 1;
}

void
copyback_sb(struct bufarea *bp)
{
  /* Copy the in-memory superblock back to buffer */
  bp->b_un.b_fs->e2fs_icount            = h2fs32(sblock.e2fs.e2fs_icount);
  bp->b_un.b_fs->e2fs_bcount            = h2fs32(sblock.e2fs.e2fs_bcount);
  bp->b_un.b_fs->e2fs_rbcount           = h2fs32(sblock.e2fs.e2fs_rbcount);
  bp->b_un.b_fs->e2fs_fbcount           = h2fs32(sblock.e2fs.e2fs_fbcount);
  bp->b_un.b_fs->e2fs_ficount           = h2fs32(sblock.e2fs.e2fs_ficount);
  bp->b_un.b_fs->e2fs_first_dblock      = h2fs32(sblock.e2fs.e2fs_first_dblock);
  bp->b_un.b_fs->e2fs_log_bsize         = h2fs32(sblock.e2fs.e2fs_log_bsize);
  bp->b_un.b_fs->e2fs_fsize             = h2fs32(sblock.e2fs.e2fs_fsize);
  bp->b_un.b_fs->e2fs_bpg               = h2fs32(sblock.e2fs.e2fs_bpg);
  bp->b_un.b_fs->e2fs_fpg               = h2fs32(sblock.e2fs.e2fs_fpg);
  bp->b_un.b_fs->e2fs_ipg               = h2fs32(sblock.e2fs.e2fs_ipg);
  bp->b_un.b_fs->e2fs_mtime             = h2fs32(sblock.e2fs.e2fs_mtime);
  bp->b_un.b_fs->e2fs_wtime             = h2fs32(sblock.e2fs.e2fs_wtime);
  bp->b_un.b_fs->e2fs_lastfsck          = h2fs32(sblock.e2fs.e2fs_lastfsck);
  bp->b_un.b_fs->e2fs_fsckintv          = h2fs32(sblock.e2fs.e2fs_fsckintv);
  bp->b_un.b_fs->e2fs_creator           = h2fs32(sblock.e2fs.e2fs_creator);
  bp->b_un.b_fs->e2fs_rev               = h2fs32(sblock.e2fs.e2fs_rev);
  bp->b_un.b_fs->e2fs_features_compat   = h2fs32(sblock.e2fs.e2fs_features_compat);
  bp->b_un.b_fs->e2fs_features_incompat = h2fs32(sblock.e2fs.e2fs_features_incompat);
  bp->b_un.b_fs->e2fs_features_rocompat = h2fs32(sblock.e2fs.e2fs_features_rocompat);
  bp->b_un.b_fs->e2fs_mnt_count         = h2fs16(sblock.e2fs.e2fs_mnt_count);
  bp->b_un.b_fs->e2fs_max_mnt_count     = h2fs16(sblock.e2fs.e2fs_max_mnt_count);
  bp->b_un.b_fs->e2fs_magic             = h2fs16(sblock.e2fs.e2fs_magic);
  bp->b_un.b_fs->e2fs_state             = h2fs16(sblock.e2fs.e2fs_state);
  bp->b_un.b_fs->e2fs_beh               = h2fs16(sblock.e2fs.e2fs_beh);
  bp->b_un.b_fs->e2fs_ruid              = h2fs16(sblock.e2fs.e2fs_ruid);
  bp->b_un.b_fs->e2fs_rgid              = h2fs16(sblock.e2fs.e2fs_rgid);
}

void
badsb(int listerr, const char *s)
{
  if (!listerr)
    return;
  if (preen)
    printf("%s: ", cdevname());
  pfatal("BAD SUPER BLOCK: %s\n", s);
}

/*
 * Calculate a prototype superblock based on information in the disk label.
 * When done the cgsblock macro can be calculated and the fs_ncg field
 * can be used. Do NOT attempt to use other macros without verifying that
 * their needed information is available!
 */

daddr_t
cgoverhead(int c)
{
  int overh;
  overh = 1 /* block bitmap */ + 1 /* inode bitmap */ + sblock.e2fs_itpg;
  if (sblock.e2fs.e2fs_rev > E2FS_REV0
      && sblock.e2fs.e2fs_features_rocompat & EXT2F_ROCOMPAT_SPARSESUPER) {
    if (cg_has_sb(c) == 0)
      return overh;
  }
  overh += 1 /* superblock */ + sblock.e2fs_ngdb;
  return overh;
}
