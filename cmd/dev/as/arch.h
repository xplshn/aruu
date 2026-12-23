/* arch dispatch: selects the target architecture backend at compile time
 * a new target adds its inst.h below and its arch directory under arch/
 * core code includes this header instead of reaching into arch/ directly */

#ifndef AS_ARCH_H
#define AS_ARCH_H

#include "../config.h"

/* arch-specific type definitions: struct inst, struct operand, enum opcode
 * each inst.h may include ir_asm.h for UNRES_ARCH_BASE to define
 * arch-specific unresolved kinds */
#if TC_TARGET_ARCH == TC_ARCH_X64
#include "arch/x64/inst.h"
#elif TC_TARGET_ARCH == TC_ARCH_AARCH64
#include "arch/aarch64/inst.h"
#elif TC_TARGET_ARCH == TC_ARCH_RISCV64
#include "arch/riscv64/inst.h"
#else
#error "unsupported architecture"
#endif

#include "asm_code.h" /* struct code */

struct ParseInfo;
struct SectionInfo;
struct Table;
struct Vector;

/* per-arch hooks called from arch-neutral core code. each arch backend
 * implements these and exports a single arch struct */
struct arch_backend {
  /* reads the instruction at info->p, NULL after saying why it cannot */
  struct Inst *(*parse_inst)(struct ParseInfo *info);

  /* encode a parsed instruction into binary. fills code->buf and code->len,
   * keeping code->flag */
  void (*assemble_inst)(struct Inst *inst, struct ParseInfo *info, struct Code *code);

  /* whether a relocation of this kind names a thread local */
  int (*tls_reloc)(int kind);

  /* resolve arch-specific relocations for an IR_CODE node. core calls
   * this for every code IR during the resolution pass. sets
   * size_upgraded if a branch was promoted to long form and the
   * fixpoint needs another iteration */
  void (*resolve_code_reloc)(
      struct IR          *ir,
      struct SectionInfo *section,
      uint64_t            address,
      uint64_t            start_address,
      struct Table       *label_table,
      struct Vector      *unresolved,
      int                *size_upgraded
  );
};

extern const struct arch_backend arch;

#endif /* AS_ARCH_H */
