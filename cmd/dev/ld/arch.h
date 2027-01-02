/* what a machine says about its relocations. the linker works out a value from
 * the kind of a relocation and the machine writes it into the place */

#ifndef LD_ARCH_H
#define LD_ARCH_H

#include <stdint.h>

/* S is the symbol, A the addend, P the place, G its got slot, GOT the got,
 * T its offset from the thread pointer, and page() drops the low 12 bits */
enum {
  R_UNKNOWN,
  R_SKIP,       /* nothing to do */
  R_ABS,        /* S + A */
  R_PART,       /* the same, as a term of a difference, which no load changes */
  R_LOW,        /* S + A, of which only the bits below a page are kept */
  R_PC,         /* S + A - P */
  R_PAGE_PC,    /* page(S + A) - page(P) */
  R_GOT_PC,     /* G + A - P */
  R_GOT_ABS,    /* G + A */
  R_GOT_LOW,    /* the same, of which only the bits below a page are kept */
  R_GOT_PAGE,   /* page(G + A) - page(P) */
  R_GOT_OFF,    /* G + A - GOT */
  R_GOT_REL,    /* S + A - GOT */
  R_GOTBASE_PC, /* GOT + A - P */
  R_TP,         /* T + A */
  R_TP_NEG,     /* -T + A */
  R_GOTTP_PC,   /* address of a slot holding T, - P */
  R_GOTTP_ABS,  /* its address */
  R_GOTTP_LOW,  /* the same, below a page */
  R_GOTTP_PAGE, /* page of its address - page(P) */
  R_GOTTP_OFF,  /* its address - GOT */
  R_DTP,        /* S + A - start of the tls block */
  R_SIZE,       /* size of S + A */
  R_TLSGD,      /* general dynamic: a got pair, or turned into a fixed offset */
  R_TLSLD,      /* local dynamic, the same */
  /* a descriptor, which a call turns into T: a got pair the loader fills */
  R_TLSDESC_PAGE, /* page(its address) - page(P) */
  R_TLSDESC_LOW,  /* its address, below a page */
  R_TLSDESC_CALL, /* the call itself */
  R_PCREL_LO,     /* S names the place of a R_PC whose low part goes here */
};

struct Arch {
  int      machine;
  int      wordsize;
  uint32_t irelative;   /* relocation that runs an ifunc resolver */
  uint32_t relative;    /* adds where a shared object is loaded to an address */
  uint32_t absolute[2]; /* the word sized address relocations, which that can follow */
  /* what asks the loader for the module of a thread local, its offset there and
   * its offset from the thread pointer. 0 where shared objects have none yet */
  uint32_t dtpmod, dtpoff, tpoff, tlsdesc;
  uint32_t dtv_offset; /* what the loader takes off an offset in a module */
  int      tls_pc;     /* a dynamic sequence names its got pair from the place, not from the got */
  unsigned iplt_size;
  /* the call whose caller keeps the got where the stub of a position
   * independent output looks, 0 where the stub needs no register */
  uint32_t stub_call;
  int      got_base_at_end; /* the got symbol points past its start */
  int (*kind)(uint32_t type);
  /* the kind as the instruction has it, whose bytes come before the place. null where the type says
   * it all */
  int (*coded)(int kind, const uint8_t *place);
  /* writes v into the place, 0 if it does not fit */
  int (*put)(uint8_t *at, uint32_t type, uint64_t v);
  /* the addend that a section without addends keeps in the place */
  int64_t (*addend)(const uint8_t *at, uint32_t type);
  /* code at address that jumps to the address the slot holds. got is where the
   * got of a position independent output is, 0 in a fixed one */
  void (*iplt)(uint8_t *code, uint64_t address, uint64_t slot, uint64_t got);
  /* offset from the thread pointer of the byte at off in the tls block */
  int64_t (*tp_offset)(uint64_t off, uint64_t size, uint64_t align);
  /* rewrites a dynamic tls sequence at rel offset to use T directly,
   * returning how many relocations it took, 0 if it cannot */
  int (*relax_tls)(uint8_t *at, uint32_t type, uint32_t next, int64_t tp);
  /* rewrites one instruction of a descriptor sequence for a program, which
   * knows T or has it in a got slot. returns what is then to be relocated */
  uint32_t (*relax_desc)(uint8_t *at, uint32_t type, int local);
};

const struct Arch       *arch_find(int machine);
extern const struct Arch arch_x64, arch_x86, arch_arm, arch_aarch64, arch_riscv64;

/* little endian access, which all of these machines are */
static inline uint32_t
rd32(const uint8_t *p)
{
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline uint64_t
rd64(const uint8_t *p)
{
  return rd32(p) | (uint64_t)rd32(p + 4) << 32;
}

static inline uint16_t
rd16(const uint8_t *p)
{
  return p[0] | p[1] << 8;
}

static inline void
wr(uint8_t *p, uint64_t v, int n)
{
  for (int i = 0; i < n; ++i, v >>= 8)
    p[i] = v;
}

static inline int
fits_signed(uint64_t v, int bits)
{
  return bits >= 64 || (int64_t)v >> (bits - 1) == 0 || (int64_t)v >> (bits - 1) == -1;
}

static inline int
fits_unsigned(uint64_t v, int bits)
{
  return bits >= 64 || v >> bits == 0;
}

/* either sign, for a field that may hold both */
static inline int
fits_any(uint64_t v, int bits)
{
  return fits_signed(v, bits) || fits_unsigned(v, bits);
}

#endif
