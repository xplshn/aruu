#include "mkfn.h"
#include "util.h"

#if FEATURE_MKFN_OPENTYPE
void
damaged(void)
{
  eprintf("the font is cut short or damaged\n");
}

static void
need(struct blob b, size_t off, size_t n)
{
  if (off > b.len || n > b.len - off)
    damaged();
}

struct blob
blob_at(struct blob b, size_t off)
{
  need(b, off, 0);
  return (struct blob){b.p + off, b.len - off};
}

struct blob
blob_cut(struct blob b, size_t off, size_t len)
{
  need(b, off, len);
  return (struct blob){b.p + off, len};
}

unsigned
u8(struct blob b, size_t off)
{
  need(b, off, 1);
  return b.p[off];
}

unsigned
u16(struct blob b, size_t off)
{
  need(b, off, 2);
  return (unsigned)b.p[off] << 8 | b.p[off + 1];
}

int
s16(struct blob b, size_t off)
{
  unsigned v = u16(b, off);

  return v < 0x8000 ? (int)v : (int)v - 0x10000;
}

unsigned long
u32(struct blob b, size_t off)
{
  return (unsigned long)u16(b, off) << 16 | u16(b, off + 2);
}
#endif
