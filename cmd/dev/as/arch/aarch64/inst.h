/* one aarch64 instruction: a word, and the field of it that a symbol decides */

#ifndef AS_AARCH64_INST_H
#define AS_AARCH64_INST_H

#include "as.h"

struct Inst {
  uint32_t     word;
  int          fixed; /* the fixup is used */
  struct Fixup fix;
};

/* the fields of a fixup. FIELD_LDST keeps in size the power of two its offset counts */
enum {
  FIELD_DATA,
  FIELD_JUMP,  /* b */
  FIELD_CALL,  /* bl */
  FIELD_COND,  /* b.cond, cbz and cbnz */
  FIELD_TEST,  /* tbz and tbnz */
  FIELD_LOAD,  /* ldr of a literal */
  FIELD_ADR,   /* adr */
  FIELD_ADRP,  /* adrp */
  FIELD_ADD,   /* the immediate of add */
  FIELD_LDST,  /* the offset of a load or a store */
};

/* what is written before a symbol, between colons */
enum {
  MOD_NONE,
  MOD_LO12,
  MOD_GOT,
  MOD_GOT_LO12,
  MOD_GOTTPREL,
  MOD_GOTTPREL_LO12,
  MOD_TPREL_HI12,
  MOD_TPREL_LO12,
  MOD_TPREL_LO12_NC,
  MOD_TLSDESC,
  MOD_TLSDESC_LO12,
};

struct Inst *aarch64_parse(const char *);

#endif /* AS_AARCH64_INST_H */
