/* a parsed linker script, which layout.c carries out */

#ifndef LD_SCRIPT_H
#define LD_SCRIPT_H

#include "ld.h"

enum {
  E_NUM,
  E_SYM,
  E_DOT,
  E_NEG,
  E_NOT,
  E_COMPL,
  E_ADD,
  E_SUB,
  E_MUL,
  E_DIV,
  E_MOD,
  E_SHL,
  E_SHR,
  E_LT,
  E_GT,
  E_LE,
  E_GE,
  E_EQ,
  E_NE,
  E_AND,
  E_XOR,
  E_OR,
  E_LAND,
  E_LOR,
  E_COND,
  E_ALIGN_DOT, /* ALIGN(a) */
  E_ALIGN,     /* ALIGN(value, a) */
  E_ADDR,
  E_SIZEOF,
  E_LOADADDR,
  E_ALIGNOF,
  E_DEFINED,
  E_ABSOLUTE,
  E_MAX,
  E_MIN,
  E_HEADERS,
  E_MAXPAGE,
  E_COMMONPAGE,
  E_ORIGIN,
  E_LENGTH,
  E_SEGMENT_START,
  E_LOG2CEIL,
  E_DATA_ALIGN,
};

struct Expr {
  int          op;
  struct Expr *a, *b, *c;
  const char  *name;
  uint64_t     num;
};

enum { SORT_NONE, SORT_NAME, SORT_ALIGNMENT, SORT_PRIORITY };

struct Names {
  const char **v;
  size_t       n;
};

/* one section pattern of an input description */
struct Wanted {
  const char  *pattern;
  struct Names exclude; /* files */
  int          sort;
};

enum { ST_ASSIGN, ST_OUTPUT, ST_INPUT, ST_DATA, ST_FILL, ST_ASSERT };

struct Stmt {
  int          kind;
  struct Stmt *next;
  const char  *where; /* script name and line */
  const char  *name;  /* the symbol, or the message of an assert */
  struct Expr *expr;
  int          provide, hidden;
  int          width; /* ST_DATA */
  uint64_t     value; /* ST_DATA, what expr came to */
  uint64_t     at;    /* offset in the output section */
  /* ST_INPUT */
  const char    *file;
  struct Names   exclude_file;
  struct Wanted *wanted;
  size_t         nwanted;
  int            keep, sort_file;
  struct InSec **in;
  size_t         nin;
  struct OutSec *out; /* ST_OUTPUT */
};

#define MAX_PHDR_NAMES 4

struct OutSec {
  const char    *name;
  struct Expr   *addr, *at, *align, *subalign;
  struct Stmt   *body, **tail;
  const char    *phdr[MAX_PHDR_NAMES];
  int            nphdr;
  const char    *region, *lma_region;
  uint32_t       fill;
  int            has_fill, noload, only_if;
  /* where it came to */
  uint32_t       type, entsize, index, name_at;
  uint64_t       flags, vma, lma, size, offset, alignment;
  int            orphan, used, removed, discard, has_data;
  struct InSec  *link_order;
  struct OutSec *linked; /* what sh_link names, for the dynamic tables */
  uint32_t       info;
  struct OutSec *next; /* in the order of the file */
};

struct PhdrSpec {
  const char  *name;
  uint32_t     type;
  struct Expr *flags, *at;
  int          filehdr, phdrs;
};

struct Region {
  const char  *name;
  struct Expr *origin, *length;
  uint64_t     dot;
};

/* one node of VERSION: what a shared object offers under a name */
struct Version {
  const char  *name; /* NULL for the one that names no version */
  const char  *parent;
  struct Names global, local;
};

struct Script {
  struct Version  *version;
  size_t           nversion;
  struct Names     dynamic; /* the names of --dynamic-list */
  struct Stmt     *stmts, **tail;
  struct PhdrSpec *phdr;
  size_t           nphdr;
  struct Region   *region;
  size_t           nregion;
  int              has_sections;
};

extern struct Script script;

/* * ? and [] as the shell has them */
int matches(const char *pattern, const char *s);
/* reads the nodes of a --version-script */
void           script_versions(const char *name, const char *text);
/* reads the names of a --dynamic-list */
void           script_dynamic_list(const char *name, const char *text);
struct Stmt   *stmt_new(int kind);
struct OutSec *outsec_new(const char *name);
struct Region *region_find(const char *name);

/* the program headers of the result, filled by layout.c */
struct Segment {
  uint32_t type, flags;
  uint64_t offset, vma, lma, filesz, memsz, align;
};

#define MAX_SEGMENTS 64

extern struct OutSec *outputs; /* in the order of the file */
extern struct Segment segment[MAX_SEGMENTS];
extern size_t         nsegment;

#endif
