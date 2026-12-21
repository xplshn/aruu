/* see LICENSE file for copyright and license details */

/*
 * Extended attributes: the block an inode points to, which inodes share and its header
 * counts, and the area behind an inode's fixed fields. The layout rules are the Linux
 * kernel's (ext4_xattr_check_entries), the hashes are its ext4_xattr_hash_entry and
 * ext4_xattr_rehash. A value kept in an inode of its own is refused by its feature.
 */

#include <sys/param.h>
#include <sys/time.h>
#include <ufs/ext2fs/ext2fs_dinode.h>
#include <ufs/ext2fs/ext2fs_dir.h>
#include <ufs/ext2fs/ext2fs.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fsck.h"
#include "extern.h"
#include "fsutil.h"

extern int unresolved;

#define EA_MAGIC      0xEA020000U
#define EA_PAD        4 /* names and values are padded to it */
#define EA_NAMESHIFT  5
#define EA_VALUESHIFT 16
#define EA_BLOCKSHIFT 16
#define EA_MINEXTRA   4 /* i_extra_isize and i_checksum_hi */
#define EA_LEN(n)     (((n) + sizeof(struct eaent) + EA_PAD - 1) & ~(size_t)(EA_PAD - 1))
#define EA_SIZE(n)    (((uint64_t)(n) + EA_PAD - 1) & ~(uint64_t)(EA_PAD - 1))

struct eahdr {
  uint32_t h_magic;
  uint32_t h_refcount;
  uint32_t h_blocks;
  uint32_t h_hash;
  uint32_t h_checksum;
  uint32_t h_reserved[3];
};

/* the name follows */
struct eaent {
  uint8_t  e_name_len;
  uint8_t  e_name_index;
  uint16_t e_value_offs;
  uint32_t e_value_inum;
  uint32_t e_value_size;
  uint32_t e_hash;
};

/* what a block is, once looked at */
enum { EA_OK, EA_BAD, EA_CONFLICT, EA_OWNED };

struct eablk {
  daddr_t  blk;
  uint32_t found; /* references of inodes that are in use */
  uint32_t disk;  /* h_refcount as it was written */
  int      state;
};

static struct eablk *eatab;
static size_t        eanum, eacap;
static char         *eamap; /* a byte for each byte of the area looked at: set where something is */

static uint32_t
rol(uint32_t h, int n)
{
  return (h << n) | (h >> (32 - n));
}

/* the kernel hashes name bytes as char: on a machine where it is signed that is not the same as
 * unsigned */
static uint32_t
eahash(const struct eaent *e, const char *val, int sign)
{
  const unsigned char *name = (const unsigned char *)(e + 1);
  uint32_t             h    = 0, w;
  size_t               i, words = EA_SIZE(fs2h32(e->e_value_size)) / EA_PAD;

  for (i = 0; i < e->e_name_len; i++)
    h = rol(h, EA_NAMESHIFT) ^ (sign ? (uint32_t)(int32_t)(signed char)name[i] : name[i]);
  for (i = 0; i < words; i++) {
    memcpy(&w, val + i * EA_PAD, sizeof w);
    h = rol(h, EA_VALUESHIFT) ^ fs2h32(w);
  }
  return h;
}

/* marks len bytes at p, and says whether any was marked already */
static int
eamark(const char *lo, const char *p, size_t len)
{
  size_t i, at = p - lo;
  int    taken = 0;

  for (i = 0; i < len; i++) {
    taken |= eamap[at + i];
    eamap[at + i] = 1;
  }
  return taken;
}

/*
 * The entries from first, each followed by its name, up to a zero word before end; their
 * values lie at offsets from vbase and nothing lies on another. The hash of the block
 * of what is found goes to *blockhash. Returns 0, or what is wrong.
 */
static const char *
eaentries(
    const char *lo, const char *first, const char *vbase, const char *end, uint32_t *blockhash
)
{
  const struct eaent *e;
  const char         *p, *val;
  uint32_t            bh = 0, h;
  uint64_t            size, vlen;
  size_t              avail;
  int                 shared = 1;

  memset(eamap, 0, end - lo);
  memset(eamap, 1, first - lo);
  for (p = first;; p += EA_LEN(e->e_name_len)) {
    if (end - p < (long)EA_PAD)
      return "no end to the entries";
    if (*(const uint32_t *)p == 0)
      break;
    if (end - p < (long)sizeof *e)
      return "entry past the end";
    e = (const struct eaent *)p;
    if (end - p < (long)EA_LEN(e->e_name_len))
      return "name past the end";
    if (memchr(e + 1, 0, e->e_name_len))
      return "name with a zero in it";
    (void)eamark(lo, p, EA_LEN(e->e_name_len));
  }
  (void)eamark(lo, p, EA_PAD);

  avail = end - vbase;
  for (p = first; *(const uint32_t *)p != 0; p += EA_LEN(e->e_name_len)) {
    e    = (const struct eaent *)p;
    size = fs2h32(e->e_value_size);
    vlen = EA_SIZE(size);
    if (e->e_value_inum)
      return "value in an inode of its own";
    val = vbase;
    if (size) {
      size_t off = fs2h16(e->e_value_offs);
      if (off > avail || vlen > avail - off)
        return "value past the end";
      val += off;
      if (eamark(lo, val, vlen))
        return "value on another";
    }
    h = fs2h32(e->e_hash);
    if (h && h != eahash(e, val, 0) && h != eahash(e, val, 1))
      return "wrong hash of an entry";
    /* a block is shared only when every entry has a hash, so one without makes the hash of the
     * block 0 */
    if (h == 0)
      shared = 0;
    bh = shared ? rol(bh, EA_BLOCKSHIFT) ^ h : 0;
  }
  *blockhash = bh;
  return NULL;
}

static const char *
eablockcheck(const char *buf, uint32_t *refs)
{
  const struct eahdr *hdr = (const struct eahdr *)buf;
  const char         *why;
  uint32_t            bh;

  if (fs2h32(hdr->h_magic) != EA_MAGIC)
    return "wrong magic";
  if (fs2h32(hdr->h_blocks) != 1)
    return "more than one block";
  if ((why = eaentries(buf, buf + sizeof *hdr, buf, buf + sblock.e2fs_bsize, &bh)))
    return why;
  /* libext2fs leaves it 0, the kernel only uses it to find a block to share */
  if (hdr->h_hash && fs2h32(hdr->h_hash) != bh)
    return "wrong hash of the block";
  *refs = fs2h32(hdr->h_refcount);
  return NULL;
}

static struct eablk *
ealookup(daddr_t blk, size_t *at)
{
  size_t lo = 0, hi = eanum, mid;

  while (lo < hi) {
    mid = (lo + hi) / 2;
    if (eatab[mid].blk < blk)
      lo = mid + 1;
    else
      hi = mid;
  }
  if (at)
    *at = lo;
  return lo < eanum && eatab[lo].blk == blk ? &eatab[lo] : NULL;
}

static struct eablk *
eainsert(size_t at, daddr_t blk)
{
  if (eanum == eacap) {
    eacap = eacap ? eacap * 2 : 64;
    eatab = realloc(eatab, eacap * sizeof *eatab);
    if (eatab == NULL)
      errexit("out of memory");
  }
  memmove(&eatab[at + 1], &eatab[at], (eanum - at) * sizeof *eatab);
  eanum++;
  memset(&eatab[at], 0, sizeof *eatab);
  eatab[at].blk = blk;
  return &eatab[at];
}

static void
setextattr(void)
{
  if (sblock.e2fs.e2fs_features_compat & EXT2F_COMPAT_EXTATTR)
    return;
  if (preen)
    pwarn("SETTING EXTENDED ATTRIBUTE FEATURE\n");
  else if (!reply("SET EXTENDED ATTRIBUTE FEATURE"))
    return;
  sblock.e2fs.e2fs_features_compat |= EXT2F_COMPAT_EXTATTR;
  sbdirty();
}

/*
 * Says what is wrong with the reference of an inode and clears it when allowed. Returns
 * 1 when it stays: the block is then part of what the inode holds. adjust is for an inode
 * whose block count was checked already.
 */
static int
eadrop(ino_t inumber, daddr_t blk, const char *what, int adjust)
{
  struct ext2fs_dinode *dp;
  uint64_t              nblock;
  int                   was = unresolved;

  pfatal(
      "EXTENDED ATTRIBUTE BLOCK %lld %s I=%llu", (long long)blk, what, (unsigned long long)inumber
  );
  printf("\n");
  if (reply("CLEAR") == 0)
    return 1;
  unresolved         = was;
  dp                 = ginode(inumber);
  dp->e2di_facl      = 0;
  dp->e2di_facl_high = 0;
  nblock             = inonblock(dp);
  if (adjust && nblock >= (uint64_t)btodb(sblock.e2fs_bsize))
    inosnblock(dp, nblock - btodb(sblock.e2fs_bsize));
  inodirty();
  return 0;
}

/* the area behind the fixed fields: what the kernel does not accept is dropped whole */
static void
eaarea(ino_t inumber, const struct ext2fs_dinode *dp)
{
  struct ext2fs_dinode *wp;
  const char           *area, *why;
  size_t                isize = EXT2_DINODE_SIZE(&sblock), extra = fs2h16(dp->e2di_extra_isize);
  uint32_t              bh;
  int                   was = unresolved;

  if (isize <= EXT2_REV0_DINODE_SIZE)
    return;
  if (extra && (extra < EA_MINEXTRA || extra % EA_PAD || EXT2_REV0_DINODE_SIZE + extra > isize)) {
    pfatal("BAD EXTRA INODE SIZE %zu I=%llu", extra, (unsigned long long)inumber);
    printf("\n");
    if (reply("CORRECT") == 1) {
      unresolved           = was;
      wp                   = ginode(inumber);
      extra                = sizeof *dp - EXT2_REV0_DINODE_SIZE;
      wp->e2di_extra_isize = h2fs16(extra);
      memset((char *)wp + EXT2_REV0_DINODE_SIZE + extra, 0, isize - EXT2_REV0_DINODE_SIZE - extra);
      inodirty();
    }
    return;
  }
  area = (const char *)dp + EXT2_REV0_DINODE_SIZE + extra;
  if ((const char *)dp + isize - area < (long)(sizeof(uint32_t) + EA_PAD)
      || fs2h32(*(const uint32_t *)area) != EA_MAGIC)
    return;
  why = eaentries(
      area, area + sizeof(uint32_t), area + sizeof(uint32_t), (const char *)dp + isize, &bh
  );
  if (why == NULL)
    return;
  if (debug)
    printf("attributes of inode %llu: %s\n", (unsigned long long)inumber, why);
  pfatal("BAD EXTENDED ATTRIBUTES I=%llu", (unsigned long long)inumber);
  printf("\n");
  if (reply("CLEAR") == 1) {
    unresolved = was;
    wp         = ginode(inumber);
    memset((char *)wp + EXT2_REV0_DINODE_SIZE + extra, 0, isize - EXT2_REV0_DINODE_SIZE - extra);
    inodirty();
  }
}

/*
 * Looks at the attributes of an inode in use, and counts its reference to a block. Returns
 * 1 when it holds one, which is then in its block count.
 */
int
xattr_inode(ino_t inumber, const struct ext2fs_dinode *dp)
{
  struct bufarea *bp;
  struct eablk   *e;
  const char     *why;
  size_t          at;
  daddr_t         blk = fs2h32(dp->e2di_facl);

  if (eamap == NULL && (eamap = malloc(sblock.e2fs_bsize)) == NULL)
    errexit("out of memory");
  eaarea(inumber, dp);
  if (blk == 0 && dp->e2di_facl_high == 0)
    return 0;
  if (dp->e2di_facl_high || chkrange(blk, 1))
    return eadrop(inumber, blk, "BAD", 0);
  if ((e = ealookup(blk, &at)) == NULL) {
    e   = eainsert(at, blk);
    bp  = getdatablk(blk, sblock.e2fs_bsize);
    why = eablockcheck(bp->b_un.b_buf, &e->disk);
    bp->b_flags &= ~B_INUSE;
    e->state = why ? EA_BAD : EA_OK;
    if (why && debug)
      printf("attribute block %lld: %s\n", (long long)blk, why);
  }
  if (e->state == EA_BAD)
    return eadrop(inumber, blk, "BAD", 0);
  setextattr();
  e->found++;
  return 1;
}

/*
 * The end of phase 1: a block of attributes is taken when nothing else has it. An inode
 * that points to one that is used otherwise loses the reference, whichever came first.
 */
void
xattr_blocks(void)
{
  struct ext2fs_dinode *dp;
  struct eablk         *e;
  size_t                i;
  ino_t                 inumber;
  int                   conflict = 0;

  for (i = 0; i < eanum; i++) {
    e = &eatab[i];
    if (e->state != EA_OK)
      continue;
    if (testbmap(e->blk)) {
      e->state = EA_CONFLICT;
      conflict = 1;
    } else {
      setbmap(e->blk);
      n_blks++;
      e->state = EA_OWNED;
    }
  }
  if (!conflict)
    return;
  for (inumber = EXT2_ROOTINO; inumber <= sblock.e2fs.e2fs_icount; inumber++) {
    if (inumber == EXT2_ROOTINO + 1)
      inumber = EXT2_FIRSTINO;
    if (statemap[inumber] == USTATE)
      continue;
    dp = ginode(inumber);
    e  = ealookup(fs2h32(dp->e2di_facl), NULL);
    if (e != NULL && e->state == EA_CONFLICT)
      (void)eadrop(inumber, e->blk, "DUP", 1);
  }
}

/* an inode that held a reference is cleared: the block goes with the last of them */
void
xattr_release(const struct ext2fs_dinode *dp)
{
  struct eablk *e;

  if (dp->e2di_facl_high || dp->e2di_facl == 0)
    return;
  e = ealookup(fs2h32(dp->e2di_facl), NULL);
  if (e == NULL || e->state != EA_OWNED || e->found == 0)
    return;
  if (--e->found == 0) {
    clrbmap(e->blk);
    n_blks--;
  }
}

/* the end of phase 4: every reference of an inode in use is counted, so the headers can be made
 * right */
void
xattr_refcounts(void)
{
  struct bufarea *bp;
  struct eablk   *e;
  size_t          i;

  for (i = 0; i < eanum; i++) {
    e = &eatab[i];
    if (e->state != EA_OWNED || e->found == 0 || e->found == e->disk)
      continue;
    pwarn(
        "INCORRECT REFERENCE COUNT OF EXTENDED ATTRIBUTE BLOCK %lld (%u should be %u)",
        (long long)e->blk,
        e->disk,
        e->found
    );
    if (preen)
      printf(" (CORRECTED)\n");
    else if (reply("CORRECT") == 0)
      continue;
    bp                                           = getdatablk(e->blk, sblock.e2fs_bsize);
    ((struct eahdr *)bp->b_un.b_buf)->h_refcount = h2fs32(e->found);
    dirty(bp);
    bp->b_flags &= ~B_INUSE;
  }
  free(eatab);
  free(eamap);
  eatab = NULL;
  eamap = NULL;
  eanum = eacap = 0;
}
