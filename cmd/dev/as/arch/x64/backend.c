/* the x86-64 backend as the core sees it */

#include "../../../config.h"
#include "arch.h"

extern struct Inst *x64_parse_inst(struct ParseInfo *info);
extern void         x64_assemble(struct Inst *inst, struct ParseInfo *info, struct Code *code);
extern void         x64_resolve(
    struct IR          *ir,
    struct SectionInfo *section,
    uint64_t            address,
    uint64_t            start_address,
    struct Table       *label_table,
    struct Vector      *unresolved,
    int                *size_upgraded
);

static int
x64_tls_reloc(int kind)
{
  return kind == UNRES_X64_TPOFF32 || kind == UNRES_X64_GOTTPOFF;
}

const struct arch_backend arch = {
    .tls_reloc          = x64_tls_reloc,
    .parse_inst         = x64_parse_inst,
    .assemble_inst      = x64_assemble,
    .resolve_code_reloc = x64_resolve,
};
