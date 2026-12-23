/* x86-64: fills in what a symbol decides, or records it for the linker */

#include "../../../config.h"
#include "arch.h"

#include <stdint.h>

#include "inst.h"
#include "parse_asm.h"
#include "table.h"
#include "tcutil.h"

static void
put_value(unsigned char *p, int64_t value, int size)
{
  for (int i = 0; i < size; ++i) {
    *p++ = value;
    value >>= 8;
  }
}

static int
kind_of(const struct Fixup *f)
{
  switch (f->suffix) {
    case SYM_GOTPCREL:
      return UNRES_X64_GOT_LOAD;
    case SYM_GOTTPOFF:
      return UNRES_X64_GOTTPOFF;
    case SYM_TPOFF:
      return UNRES_X64_TPOFF32;
    default:
      break;
  }
  if (f->pcrel)
    return f->branch || f->suffix == SYM_PLT ? UNRES_CALL : UNRES_EXTERN_PC32;
  if (f->size == 8)
    return UNRES_ABS64;
  if (f->size == 4)
    return f->zero ? UNRES_ABS32 : UNRES_X64_ABS32S;
  return -1;
}

/* rebuilds a short branch with a 32 bit offset */
static void
lengthen(struct IR *ir)
{
  ir->u.code.flag |= INST_LONG_OFFSET;
  arch.assemble_inst(ir->u.code.inst, NULL, &ir->u.code);
}

void
x64_resolve(
    struct IR          *ir,
    struct SectionInfo *section,
    uint64_t            address,
    uint64_t            start_address,
    struct Table       *label_table,
    struct Vector      *unresolved,
    int                *size_upgraded
)
{
  struct Inst *in = ir->u.code.inst;

  for (int i = 0; i < in->nfix; ++i) {
    struct Fixup     *f   = &in->fix[i];
    struct Value      v   = calc_expr(label_table, f->expr);
    int               len = ir->u.code.len;
    struct LabelInfo *label;
    int64_t           off;
    int               local, kind;

    label = v.label ? table_get(label_table, v.label) : NULL;
    /* a global or weak symbol may be replaced, so the linker decides */
    local = label && (label->flag & LF_DEFINED) && !(label->flag & (LF_GLOBAL | LF_WEAK))
            && label->section == section
            && (f->suffix == SYM_PLAIN || f->suffix == SYM_PLT);
    if (!v.label || (f->pcrel && local)) {
      off = v.offset;
      if (v.label)
        off += label->address;
      if (v.label ? f->pcrel : f->branch)
        off -= address + len;
      if (f->size == 1 ? !is_im8(off) : f->size == 4 && f->pcrel && !is_im32(off)) {
        if (!f->branch || f->size != 1)
          error("value out of range");
        lengthen(ir);
        *size_upgraded = 1;
        return;
      }
      put_value(ir->u.code.buf + f->at, off, f->size);
      continue;
    }
    if (f->branch && f->size == 1) {
      lengthen(ir);
      *size_upgraded = 1;
      return;
    }
    if ((kind = kind_of(f)) < 0)
      error("no relocation of this width");

    struct UnresolvedInfo *u = malloc_or_die(sizeof(*u));
    u->kind                  = kind;
    u->label                 = v.label;
    u->src_section           = section;
    u->offset                = address + f->at - start_address;
    /* relative to the end of the instruction, whatever follows the field */
    u->add = v.offset - (f->pcrel ? len - f->at : 0);
    vec_push(unresolved, u);
#if TC_TARGET_PLATFORM == TC_PLATFORM_APPLE
    /* mach-o keeps the addend in the field */
    put_value(ir->u.code.buf + f->at, v.offset, f->size);
#endif
  }
}
