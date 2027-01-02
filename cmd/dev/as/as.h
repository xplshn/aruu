/* the parts of the assembler and what passes between them.
 *
 * source.c reads statements from files and expansions
 * statement.c takes labels, conditionals, macros and repeats
 * expr.c keeps the symbols and reads expressions
 * directives.c handles the statements that start with a dot
 * section.c holds the code and data, lays them out and settles symbols
 * elf.c and macho.c write the object
 * arch/ turns one instruction into bytes and says what a symbol needs, a directory for each machine */

#ifndef AS_H
#define AS_H

#include "../config.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "table.h"
#include "tcutil.h"

/* where a statement came from, for diagnostics */
struct Loc {
  const char *file;
  int         line;
};

void as_error(const char *, ...);
void as_error_at(struct Loc, const char *, ...);
void as_warning(const char *, ...);
int  as_errors(void);

/* source.c */
void        source_file(const char *path);
void        source_text(char *text, const char *name, int line);
/* the next statement without its comments, NULL at the end. sep gets what
 * ended it, a newline or a semicolon */
char       *source_next(int *sep);
/* leaves the innermost macro expansion */
void        source_exit(void);
struct Loc  source_loc(void);
void        source_include_dir(const char *);
char       *source_find(const char *);
/* runs one statement */
void statement(char *);

/* expr.c */
enum ExprOp {
  E_NUM,
  E_SYM,
  E_ADD,
  E_SUB,
  E_MUL,
  E_DIV,
  E_MOD,
  E_SHL,
  E_SHR,
  E_AND,
  E_OR,
  E_XOR,
  E_ORNOT,
  E_NEG,
  E_NOT,
  E_LNOT,
  E_EQ,
  E_NE,
  E_LT,
  E_GT,
  E_LE,
  E_GE,
  E_LAND,
  E_LOR,
};

struct Expr {
  enum ExprOp    op;
  int64_t        num;
  struct Symbol *sym;
  struct Expr   *l, *r;
};

/* what an expression comes to: add - sub + num */
struct Value {
  struct Symbol *add, *sub;
  int64_t        num;
};

/* the values elf gives them */
enum Binding {
  BIND_DEFAULT = -1,
  BIND_LOCAL   = 0,
  BIND_GLOBAL  = 1,
  BIND_WEAK    = 2,
};
enum SymbolType {
  TYPE_NONE,
  TYPE_OBJECT,
  TYPE_FUNC,
  TYPE_SECTION,
  TYPE_FILE,
  TYPE_COMMON,
  TYPE_TLS,
  TYPE_IFUNC = 10,
};
enum Visibility {
  VIS_DEFAULT,
  VIS_INTERNAL,
  VIS_HIDDEN,
  VIS_PROTECTED,
};

struct Symbol {
  const struct Name *name;
  struct Section    *section; /* NULL until a label defines it */
  struct Frag       *frag;
  uint64_t           off;
  struct Expr       *equ; /* the value .set gave it */
  const char        *reg; /* the register it was set to stand for, or null */
  struct Expr       *size;
  uint64_t           common_size, common_align;
  int                binding, type, visibility;
  unsigned           defined : 1, referenced : 1, common : 1, keep : 1;
  uint32_t           index; /* in the object */
  struct Symbol     *next;
};

extern struct Symbol *symbols; /* in the order they appeared */

struct Symbol *symbol_get(const struct Name *);
struct Symbol *symbol_find(const struct Name *);
/* the name of the source, kept apart from the symbols that can be named */
void           symbol_file(const struct Name *);
/* a label at the current position that no source can name */
struct Symbol *symbol_here(void);
void           symbol_set(struct Symbol *, struct Expr *);
/* makes the symbol stand for the register the text names, or 0 */
int            symbol_alias(struct Symbol *, const char *);
/* the symbol a numbered local label defines, or 1b and 1f refer to */
struct Symbol *symbol_numbered(long, int which);
#define NUMBERED_DEFINE 0
#define NUMBERED_BEFORE (-1)
#define NUMBERED_AFTER  1

int          is_name_start(int);
int          is_name_char(int);
/* reads a name, quoted or not, NULL if there is none */
const struct Name *read_name(const char **);
const char  *skip_space(const char *);
/* NULL after saying why */
struct Expr *expr_read(const char **);
struct Expr *expr_new(enum ExprOp, struct Expr *, struct Expr *);
struct Expr *expr_number(int64_t);
/* the value of a symbol, which it counts as used */
struct Expr *expr_symbol(struct Symbol *);
/* 0 if the value has no add - sub + num form. laid_out says that addresses
 * are final, so differences within a section are numbers */
int expr_value(const struct Expr *, struct Value *, int laid_out);
/* the value of an expression with no symbol in it, 0 if it has one */
int expr_constant(const struct Expr *, int64_t *);
/* set while a condition is read, where a register is a value of its own, so
 * that a macro can ask which one it was given */
extern int expr_registers;
/* reads an expression that must be a number now */
int expr_absolute(const char **, int64_t *);

/* section.c */

/* the values elf gives them */
#define SEC_WRITE   0x1u
#define SEC_ALLOC   0x2u
#define SEC_EXEC    0x4u
#define SEC_MERGE   0x10u
#define SEC_STRINGS 0x20u
#define SEC_TLS     0x400u
/* a section the linker keeps though nothing names it */
#define SEC_RETAIN  0x200000u

#define SEC_PROGBITS      1
#define SEC_NOTE          7
#define SEC_NOBITS        8
#define SEC_INIT_ARRAY    14
#define SEC_FINI_ARRAY    15
#define SEC_PREINIT_ARRAY 16

/* a place whose bytes a symbol decides */
struct Fixup {
  uint32_t     at; /* in the fragment */
  uint8_t      size;
  uint8_t      pcrel; /* relative to the end of the instruction */
  uint8_t      end;   /* from the field to that end */
  uint8_t      branch;
  uint8_t      zero; /* four bytes that are zero extended */
  uint8_t      suffix; /* the modifier written with the symbol, numbered by the arch */
  uint8_t      relax; // a load through the got that a linker may rewrite, 2 when it has a rex prefix
  uint8_t      field; /* 0 for bytes of size, or bits of an instruction that the arch fills */
  uint8_t      skew; /* bytes the addend counts beside what is written */
  struct Expr *expr;
  struct Loc   loc;
};

enum FragKind {
  FRAG_BYTES,
  FRAG_ALIGN,
  FRAG_BRANCH,
  FRAG_ORG,
  FRAG_FILL,
  FRAG_LEB,
};

struct Inst;

struct Frag {
  enum FragKind kind;
  uint64_t      addr, len;
  uint8_t      *b;
  size_t        n, cap;
  struct Fixup *fix;
  size_t        nfix, fixcap;
  struct Inst  *inst;     /* FRAG_BRANCH */
  int           longform; /* FRAG_BRANCH */
  int           atom;     /* the named labels before it in the section */
  int           pass;     /* the last pass of layout that placed it */
  int           region;   /* the alignments that come before it */
  int           sign;     /* FRAG_LEB */
  struct Expr  *expr;     /* FRAG_ORG, FRAG_FILL, FRAG_LEB */
  uint64_t      align, max;
  uint64_t      value; /* what pads or repeats */
  int           has_value;
  int           bits; /* FRAG_ALIGN: of the code it pads */
  uint32_t      unit;
  struct Loc    loc;
  struct Frag  *next;
};

/* a relocation only mach-o has, above every elf number */
#define RELOC_TLVP 0x100

struct Reloc {
  uint64_t       at;
  struct Symbol *sym;
  int64_t        addend;
  int            type; /* what the arch calls it, the elf number */
  int            trail; /* bytes of the instruction after the field */
};

struct Section {
  const struct Name *name;
  const char        *segment; /* mach-o */
  uint32_t           flags, type, entsize;
  uint64_t           align, size;
  struct Frag       *first, *last;
  uint8_t           *data; /* NULL if it occupies no file */
  struct Reloc      *reloc;
  size_t             nreloc, reloccap;
  int                atoms;  /* named labels so far */
  struct Symbol      sym; /* stands for the section in relocations */
  uint32_t           index;
  struct Section    *next;
};

extern struct Section *sections, *current;

/* the flags and type a name implies are taken where the caller passes -1 */
struct Section *section_get(const char *name, const char *segment, int flags, int type,
                            uint32_t entsize);
void            section_switch(struct Section *);
void            section_previous(void);
void            section_push(struct Section *);
void            section_pop(void);

/* room for n bytes at the current position */
uint8_t     *emit(size_t n);
void         emit_value(uint64_t, int);
struct Frag *frag_new(enum FragKind);
/* the fragment a label at the current position belongs to */
struct Frag *frag_here(uint64_t *off);
void         fixup_add(struct Frag *, const struct Fixup *);
void         emit_align(uint64_t align, uint64_t value, int has_value, uint64_t max);
void         symbol_label(struct Symbol *);
uint64_t     symbol_address(const struct Symbol *);
/* lays out the sections, then fills their bytes and relocations */
/* for_elf settles what gas would in an elf object, where a section may stand
 * for its local symbols */
void layout(int for_elf);

/* elf.c, macho.c */
int write_elf(FILE *);
int write_macho(FILE *);

/* arch/: the longest encoding of one instruction and the fields in it */
#define CODE_MAX 32

struct Code {
  uint8_t      n;
  uint8_t      b[CODE_MAX];
  uint8_t      nfix;
  struct Fixup fix[2];
};

struct Arch {
  const char *name;
  int         machine; /* the elf number */
  uint32_t    eflags;
  uint8_t     word;         /* the bytes of .word */
  uint8_t     align_log2;   /* .align takes a power of two */
  uint8_t     hash_comment; /* # starts a comment anywhere, else only where a statement may start */
  uint8_t     binds_globals; /* a jump to a global of the same section is settled here */
  /* NULL after saying why */
  struct Inst *(*parse)(const char *);
  /* 0 after saying why. longform asks a branch for its long form */
  int (*encode)(const struct Inst *, int longform, struct Code *);
  /* whether the instruction is a branch with a short and a long form */
  int (*relaxable)(const struct Inst *);
  /* the relocation a fixup needs, -1 if there is none */
  int (*reloc)(const struct Fixup *);
  int (*tls_reloc)(int type);
  /* the bytes a relocation of i386 covers */
  int (*width)(int type);
  /* whether the addend may move from a local symbol to its section */
  int (*sectionable)(int type);
  void (*nops)(uint8_t *, size_t, int bits);
  /* whether a relative fixup on a label of the same section is settled here */
  int (*settles)(const struct Fixup *);
  /* writes a value into the field of a fixup that has one, 0 if it does not fit */
  int (*patch)(uint8_t *, int64_t, const struct Fixup *);
  /* a directive that only this machine has, 0 if the name is none of them */
  int (*directive)(const char *name, const char *args);
};

extern const struct Arch *arch; /* the one being assembled for */
extern const struct Arch  x64_arch, aarch64_arch, riscv64_arch;

/* the bits of the code being read, as .code16, .code32 and .code64 say */
extern int code_bits;
/* 16 bit code whose stack and branches are of 32 bits, as -m16 writes */
extern int code_gcc;
/* the object is elf32, for i386 */
extern int elf32;

#endif /* AS_H */
