/* one riscv64 statement, which may be several words, and the fields that symbols decide */

#ifndef AS_RISCV64_INST_H
#define AS_RISCV64_INST_H

#include "as.h"

/* li of any 64 bit number */
#define WORDS_MAX (CODE_MAX / 4)

struct Inst {
  uint32_t     word[WORDS_MAX];
  int          n;
  struct Fixup fix[2];
  int          nfix;
  int          pic; /* la goes through the got */
};

/* the fields of a fixup */
enum {
  FIELD_DATA,
  FIELD_BRANCH, /* the b format */
  FIELD_JUMP,   /* the j format */
  FIELD_CALL,   /* auipc and jalr */
  FIELD_HI,     /* the u format */
  FIELD_I,      /* the immediate of the i format */
  FIELD_S,      /* and of the s format */
  FIELD_ADD,    /* add of tp, which only the linker reads */
};

/* what is written with a %, and the pseudo instructions that imply it */
enum {
  MOD_NONE,
  MOD_HI,
  MOD_LO,
  MOD_PCREL_HI,
  MOD_PCREL_LO,
  MOD_GOT_HI,
  MOD_TPREL_HI,
  MOD_TPREL_LO,
  MOD_TPREL_ADD,
  MOD_TLS_IE_HI,
  MOD_TLS_GD_HI,
};

#define NOP   0x00000013
#define JAL   0x6f
#define AUIPC 0x17

/* whether .option pic is on */
extern int riscv64_pic;

struct Inst *riscv64_parse(const char *);

#endif /* AS_RISCV64_INST_H */
