/* see LICENSE file for copyright and license details */

/*
 * Replay of the journal (JBD2) that is the file of inode 8: what the kernel committed and had not
 * yet written to its place. The log is read as the kernel's recovery reads it, in three walks: to
 * the end of the committed transactions, for the blocks they revoke, and for the blocks to write.
 * What the walk cannot trust, the features it does not know (checksums, fast commits) and a log
 * that is not whole, is refused: a guess would write over metadata.
 */

#include <sys/param.h>
#include <sys/time.h>
#include <ufs/ext2fs/ext2fs_dinode.h>
#include <ufs/ext2fs/ext2fs_dir.h>
#include <ufs/ext2fs/ext2fs.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "fsck.h"
#include "extern.h"
#include "fsutil.h"

#define JBD_MAGIC 0xc03b3998U

/* what a block of the log is */
enum { JBD_DESCRIPTOR = 1, JBD_COMMIT, JBD_SUPER_V1, JBD_SUPER_V2, JBD_REVOKE };

/* in the tag of a block of a descriptor */
#define JBD_FLAG_ESCAPE    1 /* the first word of the block was the magic, and is 0 in the log */
#define JBD_FLAG_SAME_UUID 2 /* no uuid follows the tag */
#define JBD_FLAG_LAST_TAG  8

#define JBD_INCOMPAT_REVOKE 1
#define JBD_INCOMPAT_64BIT  2
#define JBD_INCOMPAT_KNOWN  (JBD_INCOMPAT_REVOKE | JBD_INCOMPAT_64BIT)

/* offsets in a block of the log; all of the journal is big endian */
#define JBD_HEADER       12
#define JBD_SB_BSIZE     12
#define JBD_SB_MAXLEN    16
#define JBD_SB_FIRST     20
#define JBD_SB_SEQ       24
#define JBD_SB_START     28
#define JBD_SB_COMPAT    36
#define JBD_SB_INCOMPAT  40
#define JBD_SB_ROCOMPAT  44
#define JBD_SB_NUSERS    64
#define JBD_TAG_FLAGS    6
#define JBD_UUID         16
#define JBD_REVOKE_COUNT 12
#define JBD_REVOKE_FIRST 16

struct revoke {
  uint32_t blk;
  uint32_t tid;
};

static struct {
  uint32_t first, maxlen, sequence, start, incompat;
  uint32_t end;      /* the first transaction that is not committed */
  uint32_t ntrans;   /* how many are */
  int      tagbytes; /* of one tag of a descriptor */
  int      revbytes; /* of one number in a block of revokes */
} jsb;

static struct ext2fs_dinode jino;
static char                *jbuf;
static struct revoke       *revokes;
static size_t               nrevokes, caprevokes;

static uint32_t
be32(const char *p)
{
  const unsigned char *u = (const unsigned char *)p;

  return (uint32_t)u[0] << 24 | (uint32_t)u[1] << 16 | (uint32_t)u[2] << 8 | u[3];
}

static uint32_t
be16(const char *p)
{
  const unsigned char *u = (const unsigned char *)p;

  return (uint32_t)u[0] << 8 | u[1];
}

static void
putbe32(char *p, uint32_t v)
{
  p[0] = v >> 24;
  p[1] = v >> 16;
  p[2] = v >> 8;
  p[3] = v;
}

/* the order of transaction numbers goes round: a is before b when the distance is less than half of
 * it */
static int
tidlt(uint32_t a, uint32_t b)
{
  return (int32_t)(a - b) < 0;
}

static void
readfsblk(daddr_t blk, char *buf)
{
  (void)bread(fsreadfd, buf, EXT2_FSBTODB(&sblock, blk), sblock.e2fs_bsize);
}

static void
syncfs(void)
{
  if (fsync(fswritefd) < 0)
    errexit("cannot sync the file system: %s", strerror(errno));
}

/* the inode of the journal is in the first group: its table is found by the descriptor on the disk,
 * as no map is read yet */
static void
readjournalinode(void)
{
  char     *buf = malloc(sblock.e2fs_bsize);
  daddr_t   table;
  size_t    at;
  const int gdoff = 8; /* the block of the inode table, in a descriptor */

  if (buf == NULL)
    errexit("out of memory");
  readfsblk(sblock.e2fs.e2fs_first_dblock + 1, buf);
  table = fs2h32(*(uint32_t *)(buf + gdoff));
  if (table <= sblock.e2fs.e2fs_first_dblock || table + sblock.e2fs_itpg > sblock.e2fs.e2fs_bcount)
    errexit("the inode table of the journal is not on the disk");
  readfsblk(table + (EXT2_JOURNALINO - 1) / sblock.e2fs_ipb, buf);
  at = ((EXT2_JOURNALINO - 1) % sblock.e2fs_ipb) * EXT2_DINODE_SIZE(&sblock);
  memcpy(&jino, buf + at, sizeof jino);
  free(buf);
  if ((fs2h16(jino.e2di_mode) & IFMT) != IFREG)
    errexit("the journal is not a file");
}

/* the block of the disk of block n of the journal: only direct and indirect blocks are read, as the
 * file system has no extents */
static daddr_t
jmap(uint32_t n)
{
  uint32_t per = sblock.e2fs_bsize / sizeof(uint32_t), blk = 0;
  char    *ind;
  int      level;

  if (n < EXT2FS_NDADDR)
    blk = fs2h32(jino.e2di_blocks[n]);
  else {
    n -= EXT2FS_NDADDR;
    for (level = 1; level <= EXT2FS_NIADDR; level++) {
      uint64_t span = 1;
      int      i;
      for (i = 0; i < level; i++)
        span *= per;
      if (n < span) {
        blk = fs2h32(jino.e2di_blocks[EXT2FS_NDADDR + level - 1]);
        if ((ind = malloc(sblock.e2fs_bsize)) == NULL)
          errexit("out of memory");
        for (; level > 0 && blk != 0; level--) {
          if (blk >= sblock.e2fs.e2fs_bcount)
            errexit("the journal has a block out of the file system");
          readfsblk(blk, ind);
          span /= per;
          blk = fs2h32(((uint32_t *)ind)[n / span]);
          n %= span;
        }
        free(ind);
        break;
      }
      n -= span;
    }
  }
  if (blk == 0 || blk >= sblock.e2fs.e2fs_bcount)
    errexit("the journal has a hole, or a block out of the file system");
  return blk;
}

static void
readjournal(uint32_t n, char *buf)
{
  readfsblk(jmap(n), buf);
}

static uint32_t
wrap(uint32_t n)
{
  return n >= jsb.maxlen ? n - (jsb.maxlen - jsb.first) : n;
}

/* what a descriptor lists: the tags of the blocks that follow it, up to the last. Returns their
 * number, or -1 when it is not whole */
static int
tags(const char *buf, void (*each)(const char *tag, uint32_t blk, int flags, void *arg), void *arg)
{
  size_t off = JBD_HEADER;
  int    n   = 0, flags;

  do {
    if (off + jsb.tagbytes > (size_t)sblock.e2fs_bsize)
      return -1;
    flags = be16(buf + off + JBD_TAG_FLAGS);
    if (jsb.tagbytes > 8 && be32(buf + off + 8) != 0)
      errexit("the journal has a block above 32 bits");
    if (each != NULL)
      each(buf + off, be32(buf + off), flags, arg);
    off += jsb.tagbytes;
    if (!(flags & JBD_FLAG_SAME_UUID))
      off += JBD_UUID;
    n++;
  } while (!(flags & JBD_FLAG_LAST_TAG));
  return n;
}

static void
addrevoke(uint32_t blk, uint32_t tid)
{
  size_t i;

  for (i = 0; i < nrevokes; i++)
    if (revokes[i].blk == blk) {
      if (tidlt(revokes[i].tid, tid))
        revokes[i].tid = tid;
      return;
    }
  if (nrevokes == caprevokes) {
    caprevokes = caprevokes ? caprevokes * 2 : 64;
    revokes    = realloc(revokes, caprevokes * sizeof *revokes);
    if (revokes == NULL)
      errexit("out of memory");
  }
  revokes[nrevokes].blk = blk;
  revokes[nrevokes].tid = tid;
  nrevokes++;
}

/* a block revoked by this transaction or a later one is not written */
static int
revoked(uint32_t blk, uint32_t tid)
{
  size_t i;

  for (i = 0; i < nrevokes; i++)
    if (revokes[i].blk == blk)
      return !tidlt(revokes[i].tid, tid);
  return 0;
}

struct replaying {
  uint32_t tid, next;
  char    *data;
  int      stored;
};

static void
store(const char *tag, uint32_t blk, int flags, void *arg)
{
  struct replaying *r = arg;

  (void)tag;
  if (!revoked(blk, r->tid)) {
    if (blk == 0 || blk >= sblock.e2fs.e2fs_bcount)
      errexit("the journal has block %u, which is not in the file system", blk);
    readjournal(r->next, r->data);
    if (flags & JBD_FLAG_ESCAPE)
      putbe32(r->data, JBD_MAGIC);
    bwrite(fswritefd, r->data, EXT2_FSBTODB(&sblock, blk), sblock.e2fs_bsize);
    r->stored++;
  }
  r->next = wrap(r->next + 1);
}

enum { SCAN, REVOKE, REPLAY };

/* one walk of the log from its start; the first only finds where the committed transactions end */
static void
walk(int pass)
{
  uint32_t         tid = jsb.sequence, next = jsb.start, count, at, used;
  int              n;
  struct replaying r;

  r.data = malloc(sblock.e2fs_bsize);
  if (r.data == NULL)
    errexit("out of memory");
  /* a log is no longer than the journal: one that goes round with no end is not one */
  for (used = 0; used < jsb.maxlen - jsb.first; used++) {
    if (pass != SCAN && !tidlt(tid, jsb.end))
      break;
    readjournal(next, jbuf);
    next = wrap(next + 1);
    if (be32(jbuf) != JBD_MAGIC || be32(jbuf + 8) != tid)
      break;
    switch (be32(jbuf + 4)) {
      case JBD_DESCRIPTOR:
        r.tid  = tid;
        r.next = next;
        n      = tags(jbuf, pass == REPLAY ? store : NULL, &r);
        if (n < 0)
          goto done;
        next = pass == REPLAY ? r.next : wrap(next + n);
        used += n;
        if (pass == SCAN && n > (int)(jsb.maxlen - jsb.first))
          goto done;
        break;
      case JBD_COMMIT:
        tid++;
        if (pass == SCAN)
          jsb.ntrans++;
        break;
      case JBD_REVOKE:
        count = be32(jbuf + JBD_REVOKE_COUNT);
        if (count < JBD_REVOKE_FIRST || count > (uint32_t)sblock.e2fs_bsize
            || (count - JBD_REVOKE_FIRST) % jsb.revbytes)
          goto done;
        if (pass == REVOKE)
          for (at = JBD_REVOKE_FIRST; at < count; at += jsb.revbytes) {
            if (jsb.revbytes > 4 && be32(jbuf + at) != 0)
              errexit("the journal revokes a block above 32 bits");
            addrevoke(be32(jbuf + at + jsb.revbytes - 4), tid);
          }
        break;
      default:
        goto done;
    }
  }
done:
  free(r.data);
  if (pass == SCAN)
    jsb.end = tid;
}

/* the journal superblock is put right to say the log is empty: the next transaction is the one
 * after the last seen */
static void
emptyjournal(char *sb)
{
  putbe32(sb + JBD_SB_SEQ, jsb.end + 1);
  putbe32(sb + JBD_SB_START, 0);
  bwrite(fswritefd, sb, EXT2_FSBTODB(&sblock, jmap(0)), sblock.e2fs_bsize);
  syncfs();
}

/*
 * The file system has the bit that says the journal was not emptied. What is committed in it is
 * written to its place and synced, then the journal is said to be empty and synced, and only then
 * the bit is cleared: a stop anywhere before the last leaves what replays again to the same result.
 */
void
journal_replay(void)
{
  char    *sb;
  uint32_t bsize, nblocks, users;
  uint64_t size;

  if (!(sblock.e2fs.e2fs_features_compat & EXT2F_COMPAT_HASJOURNAL))
    errexit("the file system needs its journal replayed and has none");
  if (nflag)
    errexit("journal replay required");
  fsmodified = 1;
  readjournalinode();
  size    = (uint64_t)fs2h32(jino.e2di_size) | (uint64_t)fs2h32(jino.e2di_size_high) << 32;
  nblocks = size / sblock.e2fs_bsize;
  sb      = malloc(sblock.e2fs_bsize);
  jbuf    = malloc(sblock.e2fs_bsize);
  if (sb == NULL || jbuf == NULL)
    errexit("out of memory");
  readjournal(0, sb);
  if (be32(sb) != JBD_MAGIC)
    errexit("the journal has no superblock");
  switch (be32(sb + 4)) {
    case JBD_SUPER_V1:
      jsb.incompat = 0;
      break;
    case JBD_SUPER_V2:
      jsb.incompat = be32(sb + JBD_SB_INCOMPAT);
      if (be32(sb + JBD_SB_COMPAT) != 0 || be32(sb + JBD_SB_ROCOMPAT) != 0
          || (jsb.incompat & ~JBD_INCOMPAT_KNOWN))
        errexit("the journal has features that cannot be replayed here (checksums, fast commits)");
      users = be32(sb + JBD_SB_NUSERS);
      if (users > 1)
        errexit("the journal is shared");
      break;
    default:
      errexit("the journal has a superblock of a kind this cannot read");
  }
  bsize        = be32(sb + JBD_SB_BSIZE);
  jsb.maxlen   = be32(sb + JBD_SB_MAXLEN);
  jsb.first    = be32(sb + JBD_SB_FIRST);
  jsb.sequence = be32(sb + JBD_SB_SEQ);
  jsb.start    = be32(sb + JBD_SB_START);
  jsb.tagbytes = (jsb.incompat & JBD_INCOMPAT_64BIT) ? 12 : 8;
  jsb.revbytes = (jsb.incompat & JBD_INCOMPAT_64BIT) ? 8 : 4;
  if (bsize != (uint32_t)sblock.e2fs_bsize || jsb.maxlen > nblocks || jsb.first < 1
      || jsb.first >= jsb.maxlen || jsb.start >= jsb.maxlen)
    errexit("the superblock of the journal does not fit it");
  jsb.end    = jsb.sequence;
  jsb.ntrans = 0;
  if (jsb.start != 0) {
    walk(SCAN);
    walk(REVOKE);
    walk(REPLAY);
    syncfs();
    if (!preen)
      printf("** Replayed %u transactions of the journal\n", jsb.ntrans);
    else
      pwarn("REPLAYED %u TRANSACTIONS OF THE JOURNAL\n", jsb.ntrans);
  }
  /* an empty one too gets the next number, as the kernel leaves it */
  emptyjournal(sb);
  free(sb);
  free(jbuf);
  free(revokes);
  revokes  = NULL;
  nrevokes = caprevokes = 0;
}

/* after the replay the superblock is the one that was written: the journal is not to be replayed
 * again */
void
journal_done(void)
{
  struct ext2fs *raw = sblk.b_un.b_fs;

  (void)bread(fsreadfd, (char *)raw, SBOFF / dev_bsize, (long)SBSIZE);
  raw->e2fs_features_incompat =
      h2fs32(fs2h32(raw->e2fs_features_incompat) & ~EXT2F_INCOMPAT_REPLAY_JOURNAL);
  bwrite(fswritefd, (char *)raw, SBOFF / dev_bsize, (long)SBSIZE);
  syncfs();
}
