/* x86-64: the operands of an instruction and the forms it may take */

#ifndef AS_ARCH_X64_INST_H
#define AS_ARCH_X64_INST_H

#include "ir_asm.h" /* UNRES_ARCH_BASE */

#include <stdint.h>

struct Expr;
struct ParseInfo;

/* x64-specific unresolved relocation kinds */
enum X64UnresolvedKind {
  UNRES_X64_ABS32S = UNRES_ARCH_BASE,
  UNRES_X64_GOT_LOAD,
  UNRES_X64_TPOFF32,
  UNRES_X64_GOTTPOFF,
};

/* what an @suffix of a symbol asks of its relocation */
enum SymbolSuffix {
  SYM_PLAIN,
  SYM_GOTPCREL,
  SYM_TPOFF,
  SYM_GOTTPOFF,
  SYM_PLT,
};

enum OperandType {
  T_NONE,
  T_REG,
  T_XMM,
  T_SEG,
  T_CR,
  T_DR,
  T_IMM,
  T_MEM, /* also a bare symbol, which a branch takes as its target */
};

#define REG_NONE (-1)

struct Operand {
  uint8_t type;
  uint8_t size;    /* of a general register, in bytes */
  uint8_t reg;     /* the number of a register, 0 to 15 */
  uint8_t high;    /* ah to bh, which no rex prefix may precede */
  uint8_t wantrex; /* spl to dil, which only a rex prefix reaches */
  uint8_t star;    /* the target of an indirect jump or call */
  int8_t  base, index;
  uint8_t scale;
  uint8_t segment; /* the prefix byte, or 0 */
  uint8_t addr32;
  uint8_t rip;
  uint8_t suffix; /* enum SymbolSuffix */
  /* an immediate or a displacement, NULL for none */
  struct Expr *expr;
};

/* the classes of operand a form takes */
enum OperandClass {
  O_NONE,
  O_R, /* a general register of the operand size */
  O_M, /* memory */
  O_RM,
  O_RM8,
  O_RM16,
  O_RM32,
  O_RM64,
  O_R32,
  O_R64,
  O_I,   /* an immediate of the operand size, at most 32 bits */
  O_I8,  /* a byte that is sign extended */
  O_U8,  /* a byte */
  O_I16,
  O_I64,
  O_ONE, /* the constant 1 */
  O_CL,
  O_AX, /* al, ax, eax or rax */
  O_DX,
  O_X,   /* xmm in the reg field */
  O_XR,  /* xmm in the rm field */
  O_XM,  /* xmm or memory */
  O_REL, /* a branch target */
  O_STAR,
  O_SR,
  O_FS,
  O_GS,
  O_CR,
  O_DR,
};

/* operand sizes a mnemonic takes a suffix for */
#define F_B    (1u << 0)
#define F_W    (1u << 1)
#define F_L    (1u << 2)
#define F_Q    (1u << 3)
#define F_P66  (1u << 4)
#define F_PF2  (1u << 5)
#define F_PF3  (1u << 6)
#define F_0F   (1u << 7)
#define F_38   (1u << 8)
#define F_3A   (1u << 9)
#define F_W64  (1u << 10) /* rex.w whatever the operands */
#define F_D64  (1u << 11) /* 64 bits without rex.w, as push is */
#define F_PLUS (1u << 12) /* the register is added to the opcode */
#define F_LIT  (1u << 13) /* ext is a whole modrm byte */
#define F_DUP  (1u << 14) /* one register in both fields of modrm */
#define F_CC    (1u << 15) /* a condition is part of the name and opcode */
#define F_NOSFX (1u << 16) /* the operands give the size, the name takes no suffix */
#define F_NO66  (1u << 17) /* a word in memory that needs no prefix */

#define EXT_R 8 /* modrm.reg holds a register operand */

#define MAX_OPERANDS 3

struct Form {
  const char *name;
  uint8_t     op[MAX_OPERANDS];
  uint32_t    flags;
  uint8_t     opcode;
  uint8_t     ext;
};

extern const struct Form x64_forms[];
extern const int         x64_nforms;

/* a place in the code that a symbol decides */
struct Fixup {
  uint8_t      at, size;
  uint8_t      pcrel;
  uint8_t      branch;
  uint8_t      zero; /* the four bytes are zero extended */
  uint8_t      suffix;
  struct Expr *expr;
};

struct Inst {
  const struct Form *form;
  uint8_t            cc;   /* of a form with F_CC */
  uint8_t            size; /* operand size in bytes, 0 when it has none */
  uint8_t            nops;
  uint8_t            nprefix;
  uint8_t            rexw; /* asked for by the rex64 prefix */
  uint8_t            prefix[4];
  struct Operand     opr[MAX_OPERANDS];
  struct Fixup       fix[2];
  uint8_t            nfix;
};

/* the value of an expression with no symbol in it, 0 if it has one */
int x64_constant(const struct Expr *, int64_t *);

#endif /* AS_ARCH_X64_INST_H */
