/* see LICENSE file for copyright and license details */

/*
 * The list of orphans: inodes the kernel was in the middle of deleting (no links left) or
 * truncating (links, and a size to cut to) when it stopped. The head is in the superblock and each
 * inode keeps the next in its i_dtime. A deleted one is left as the passes know a deleted inode,
 * with a time of deletion, and they free what it held, its attribute block as well; a truncated one
 * has the pointers past its size dropped, and the passes free those blocks and the rest of a partly
 * cut indirect block.
 */

#include <sys/param.h>
#include <sys/time.h>
#include <ufs/ext2fs/ext2fs_dinode.h>
#include <ufs/ext2fs/ext2fs_dir.h>
#include <ufs/ext2fs/ext2fs.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "fsck.h"
#include "extern.h"
#include "fsutil.h"

/* the pointers of a file at and after block ndb are dropped: the direct ones, and the roots of the
 * trees that start there */
static void
cut(struct ext2fs_dinode *dp, uint64_t ndb)
{
  uint64_t start = EXT2FS_NDADDR, span = EXT2_NINDIR(&sblock);
  uint64_t i;

  for (i = 0; i < EXT2FS_NDADDR; i++)
    if (i >= ndb)
      dp->e2di_blocks[i] = 0;
  for (i = 0; i < EXT2FS_NIADDR; i++) {
    if (start >= ndb)
      dp->e2di_blocks[EXT2FS_NDADDR + i] = 0;
    start += span;
    span *= EXT2_NINDIR(&sblock);
  }
}

/* the list is read whole first, then the inodes are changed from the last to the first, each
 * written before the next: a changed inode no longer has the link to the one after it (a deleted
 * one has the time of deletion, a truncated one has none), so a run that stops anywhere leaves a
 * list that still reaches every inode not changed yet, and ends at one that is: a deleted inode
 * with a time of deletion between the last write of the file system and now is one that was changed
 */
void
orphans(void)
{
  struct ext2fs        *raw = sblk.b_un.b_fs;
  ino_t                 ino = fs2h32(raw->e3fs_last_orphan), next, *list;
  struct ext2fs_dinode *dp;
  char                 *seen;
  time_t                now;
  size_t                n = 0, i;

  if (ino == 0)
    return;
  if (!preen)
    printf("** Phase 0 - Check Orphan Inodes\n");
  seen = calloc(maxino + 1, 1);
  list = malloc(sizeof *list * (maxino + 1));
  if (seen == NULL || list == NULL)
    errexit("out of memory");
  (void)time(&now);
  for (; ino != 0; ino = next) {
    if (ino < EXT2_FIRSTINO || ino > maxino || seen[ino]
        || (fs2h16((dp = ginode(ino))->e2di_mode) & IFMT) == 0) {
      pfatal("ORPHAN LIST CORRUPT AT I=%llu", (unsigned long long)ino);
      printf("\n");
      if (reply("CLEAR") == 0) {
        free(seen);
        free(list);
        return;
      }
      break;
    }
    seen[ino] = 1;
    list[n++] = ino;
    next      = fs2h32(dp->e2di_dtime);
    if (dp->e2di_nlink == 0 && next > maxino && next >= fs2h32(raw->e2fs_wtime)
        && next <= (uint64_t)now)
      next = 0;
  }
  for (i = n; i-- > 0;) {
    dp = ginode(list[i]);
    if (dp->e2di_nlink == 0) {
      pwarn("ORPHAN I=%llu DELETED", (unsigned long long)list[i]);
      dp->e2di_dtime = h2fs32(now);
    } else {
      pwarn("ORPHAN I=%llu TRUNCATED", (unsigned long long)list[i]);
      if ((fs2h16(dp->e2di_mode) & IFMT) == IFREG)
        cut(dp, howmany(inosize(dp), sblock.e2fs_bsize));
      dp->e2di_dtime = 0;
    }
    if (preen)
      printf(" (CORRECTED)\n");
    else
      printf("\n");
    inodirty();
    inoflush();
  }
  free(seen);
  free(list);
  raw->e3fs_last_orphan = 0;
  sbdirty();
}
