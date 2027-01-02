/* x86-64: the operands of an instruction and the forms it may take */

#ifndef AS_ARCH_X64_INST_H
#define AS_ARCH_X64_INST_H

#include "as.h"

/* what an @suffix of a symbol asks of its relocation */
enum SymbolSuffix {
  SYM_PLAIN,
  SYM_GOTPCREL,
  SYM_TPOFF,
  SYM_GOTTPOFF,
  SYM_PLT,
  SYM_TLVP, /* mach-o thread local variables */
  /* of i386 alone */
  SYM_GOT,
  SYM_GOTOFF,
  SYM_NTPOFF,
  SYM_INDNTPOFF,
  SYM_GOTNTPOFF,
  SYM_DTPOFF,
  SYM_TLSGD,
  SYM_TLSLDM,
  SYM_TLSLD,
  SYM_GOTPC, /* no suffix: the name of the table says it */
};

enum OperandType {
  T_NONE,
  T_REG,
  T_XMM,
  T_MM, /* of mmx */
  T_K,  /* a mask of avx-512 */
  T_SEG,
  T_CR,
  T_DR,
  T_ST, /* of the x87 stack */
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
  uint8_t asize;   /* of the registers of an address, 0 when it has none */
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
  O_G32, /* a general register in the rm field */
  O_G64,
  O_I,  /* an immediate of the operand size, at most 32 bits */
  O_I8, /* a byte that is sign extended */
  O_U8, /* a byte */
  O_I16,
  O_I64,
  O_ONE, /* the constant 1 */
  O_CL,
  O_AX, /* al, ax, eax or rax */
  O_DX,
  O_MM,   /* mm in the reg field */
  O_MMM,  /* mm or memory in the rm field */
  O_K,    /* a mask in the reg field */
  O_KM,   /* a mask or memory in the rm field */
  O_KR,   /* a mask in the rm field */
  O_X,    /* xmm in the reg field */
  O_XR,   /* xmm in the rm field */
  O_XM,   /* xmm or memory */
  O_XMM0, /* %xmm0, where an instruction has it as a fixed operand */
  O_IS4,  /* xmm or ymm in the high bits of an immediate */
  O_V,    /* xmm or ymm in vex.vvvv */
  O_VR,   /* a general register in vex.vvvv */
  O_SEG,  /* es, cs, ss or ds, whose number is in the opcode */
  O_MOFF, /* memory at an address with no register */
  O_REL,  /* a branch target */
  O_STAR,
  O_ST0, /* the top of the x87 stack */
  O_STI, /* any of its eight */
  O_SR,
  O_FS,
  O_GS,
  O_CR,
  O_DR,
};

/* operand sizes a mnemonic takes a suffix for */
#define F_B     (1u << 0)
#define F_W     (1u << 1)
#define F_L     (1u << 2)
#define F_Q     (1u << 3)
#define F_P66   (1u << 4)
#define F_PF2   (1u << 5)
#define F_PF3   (1u << 6)
#define F_0F    (1u << 7)
#define F_38    (1u << 8)
#define F_3A    (1u << 9)
#define F_W64   (1u << 10) /* rex.w whatever the operands */
#define F_D64   (1u << 11) /* 64 bits without rex.w, as push is */
#define F_PLUS  (1u << 12) /* the register is added to the opcode */
#define F_LIT   (1u << 13) /* ext is a whole modrm byte */
#define F_DUP   (1u << 14) /* one register in both fields of modrm */
#define F_CC    (1u << 15) /* a condition is part of the name and opcode */
#define F_NOSFX (1u << 16) /* the operands give the size, the name takes no suffix */
#define F_NO66  (1u << 17) /* a word in memory that needs no prefix */

#define F_VEX  (1u << 18)
#define F_EVEX (1u << 19)
#define F_I64  (1u << 20) /* not of 64 bit code */
#define F_DEF  (1u << 21) /* no suffix means the size of the code, 32 bits in 64 */
#define F_FAR  (1u << 22) /* a selector and an offset, stored the other way round */
#define F_L1   (1u << 23) /* a vector of 256 bits whatever the operands */
#define F_N16  (1u << 24) /* an evex memory operand of 16 bytes, not of the vector */
#define F_N4   (1u << 25) /* an evex memory operand of 4 bytes, a broadcast of one dword */
#define F_N8   (1u << 26) /* an evex memory operand of 8 bytes, a broadcast of one qword */
#define F_N1   (1u << 27) /* an evex memory operand of one byte */
#define F_CNT  (1u << 28) /* counts in cx, ecx or rcx: ext is its bytes */

#define EXT_R 8 /* modrm.reg holds a register operand */

#define MAX_OPERANDS 4

struct Form {
  const char *name;
  uint8_t     op[MAX_OPERANDS];
  uint32_t    flags;
  uint8_t     opcode;
  uint8_t     ext;
};

extern const struct Form x64_forms[];
extern const int         x64_nforms;

struct Inst {
  const struct Form *form;
  uint8_t            cc;   /* of a form with F_CC */
  uint8_t            size; /* operand size in bytes, 0 when it has none */
  uint8_t            nops;
  uint8_t            nprefix;
  uint8_t            rexw; /* asked for by the rex64 prefix */
  uint8_t            mode; /* the bits of the code it is in */
  uint8_t            wide; /* 16 bit code with stack and branches of 32 */
  uint8_t            mask; /* the register {%k} names, 0 for none */
  uint8_t            zero; /* {z}: what the mask leaves out becomes zero */
  uint8_t            prefix[4];
  struct Operand     opr[MAX_OPERANDS];
};

struct Inst *x64_parse(const char *);
int          x64_encode(const struct Inst *, int longform, struct Code *);

#endif /* AS_ARCH_X64_INST_H */
