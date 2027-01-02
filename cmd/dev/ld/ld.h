/* a static linker: objects and archives become one elf file, laid out by a
 * linker script. input.c reads, symbols.c resolves, script.c parses the
 * script, layout.c places, reloc.c relocates, output.c writes. arch holds
 * what differs between machines */

#ifndef LD_H
#define LD_H

#include "../elffmt.h"
#include "arch.h"
#include "util.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "noreturn.h"

struct Archive;
struct OutSec;

struct Rel {
  uint64_t offset;
  uint32_t type, sym;
  int64_t  addend;
};

struct Piece {
  uint64_t from, to;
};

/* a section of an input, or one the linker makes itself */
struct InSec {
  struct Object *obj;
  const char    *name;
  uint32_t       type, link, info, entsize;
  uint64_t       flags, size, align;
  uint8_t       *data; /* NULL if it has no bytes in the file */
  struct Rel    *rel;
  uint32_t       nrel;
  uint8_t        rela; /* the addends are in rel, not in data */
  struct OutSec *out;
  uint64_t       offset; /* within out */
  struct InSec  *merged; /* where its pieces went */
  struct Piece  *piece;  /* sorted by the offset they had */
  uint32_t       npiece;
  struct InSec  *group;     /* the next member of its group */
  uint32_t       group_sig; /* symbol that names the group, on its first */
  uint32_t       live : 1, discarded : 1, keep : 1;
};

struct Object {
  const char     *name;   /* file, or archive(member) */
  const char     *file;   /* what patterns match: the file or archive */
  const char     *member; /* NULL outside an archive */
  const uint8_t  *mem;
  size_t          size;
  struct InSec   *sec;
  uint32_t        nsec;
  struct Symbol **sym; /* by index in the symbol table of the object */
  uint32_t        nsym, first_global;
  struct Object  *next;
};

enum {
  SYM_UNDEF,
  SYM_LAZY, /* an archive member defines it */
  SYM_COMMON,
  SYM_DEFINED,
  SYM_SHARED, /* a shared object defines it, where the loader finds it */
};

struct Symbol {
  const char     *name;
  struct Object  *obj;  /* that defines it, or first referred to it */
  struct InSec   *sec;  /* NULL for absolute and script symbols */
  struct OutSec  *osec; /* the section a script symbol is in */
  uint64_t        value, size, align;
  uint8_t         kind, binding, type, visibility;
  uint8_t         strong_ref, ref, script, used;
  uint8_t         preemptible;      /* a name a program may define in its place */
  uint32_t        got, gottp, iplt; /* index + 1 */
  uint32_t        tlsgd, tlsdesc;   /* index + 1, of a got pair */
  uint32_t        stub;             /* index + 1, to call what is bound at load */
  uint32_t        dynindex;         /* in the dynamic symbols */
  uint32_t        out;              /* index in the output symbol table */
  struct Archive *archive;
  size_t          member; /* offset in the archive */
  struct Symbol  *next;   /* in the order first seen */
};

/* whether only the loader knows what this name is: another object has it, or
 * may take its place */
static inline int
bound_at_load(const struct Symbol *s)
{
  return s->kind == SYM_SHARED || s->preemptible;
}

enum { HASH_SYSV = 1, HASH_GNU = 2 };

struct Options {
  const char *output, *entry, *map, *soname, *interp, *rpath;
  int         shared, bsymbolic, hash_style;
  int         exclude_libs; /* what archives define is not offered */
  int         pie;          /* a program that may be put anywhere */
  int         dynamic;      /* a loader adjusts what is made, and binds its names */
  int         export_dynamic, no_undefined;
  int         machine; /* 0 until an input or -m says */
  int         relocatable, emit_relocs, gc, strip, strip_debug, build_id, merge;
  int         whole_archive, allow_multiple, nmagic, omagic, exec_stack;
  /* a partial link puts the members of its groups with the rest, and temporary labels stay */
  int          force_groups, discard_none;
  int          static_libs; /* -l takes no shared object */
  uint32_t     eflags;
  uint64_t     maxpage, commonpage, image_base;
  const char **libdir;
  size_t       nlibdir;
};

extern struct Options     opt;
extern struct Object     *objects, *internal;
extern struct Symbol     *symbols; /* in the order first seen */
extern int                errors;
extern const struct Arch *arch;

void          error(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
noreturn void fatal(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* input.c */
extern const char **needed; /* the shared objects the loader is asked for */
extern size_t       nneeded;
void                input_file(const char *path, int searched);
void                input_library(const char *name);
void                input_member(struct Archive *, size_t offset);
/* one section of the linker itself, placed by the script like any other */
struct InSec *internal_section(const char *name, uint32_t type, uint64_t flags, uint64_t align);

/* symbols.c */
struct Symbol *symbol_get(const char *name);
struct Symbol *symbol_find(const char *name);
/* a global of an object. shndx is what the object says */
struct Symbol *symbol_add(
    struct Object *,
    const char *name,
    int         binding,
    int         type,
    int         visibility,
    uint32_t    shndx,
    uint64_t    value,
    uint64_t    size
);
void symbol_lazy(const char *name, struct Archive *, size_t member);
void symbol_require(struct Symbol *, struct Object *);
void symbol_shared(const char *name, int type);
/* takes the archive members that are asked for until none is */
void     symbols_resolve(void);
uint64_t symbol_address(const struct Symbol *, int64_t addend);
/* where an offset of an input section ends up */
uint64_t section_address(const struct InSec *, uint64_t offset);

/* script.c */
struct Script;
struct Script *script_parse(const char *name, const char *text);
const char    *script_default(void);

/* layout.c */
/* marks the sections that the script says KEEP of */
void           layout_keep(void);
struct OutSec *output_named(const char *name);
uint64_t       layout_address(const struct InSec *);
void           layout_prepare(void);
void           layout(void);
void           layout_map(const char *path);

/* reloc.c */
void relocs_scan(void);
/* sizes what a shared object has moved when it is loaded, once the script has named its symbols */
void          relocs_relative(void);
struct InSec *relative_section(void);
/* drops the sections that nothing reaches */
void relocs_gc(void);
void relocate_section(struct InSec *, uint8_t *at);
/* what the linker makes: common symbols, merged constants, got and the
 * procedure table of ifunc */
void     merge_sections(void);
void     merge_properties(void);
void     allocate_common(void);
void     synthetic_fill(void);
uint64_t target_address(const struct Symbol *, int64_t addend);
int      relocs_static_tls(void);
uint64_t tls_start(void);
uint64_t tls_size(void);
uint64_t tls_align(void);
uint64_t got_address(void);

/* dynamic.c: what a loader finds and binds by */
void dynamic_asked(const char *name);
void dynamic_leave(void);
/* before anything is dropped: marks the names of a shared object that a program
 * may take the place of */
void dynamic_names(void);
/* whether a loader may be asked for a definition by name */
int           dynamic_offers(const struct Symbol *);
struct InSec *interp_section(void);
void          dynamic_prepare(void);
void          dynamic_fill(void);
struct InSec *dynamic_section(void);

/* output.c */
void output_write(void);
/* the section index and value of a symbol, 0 if it goes nowhere */
int symbol_place(const struct Symbol *, uint32_t *shndx, uint64_t *value);

#endif
