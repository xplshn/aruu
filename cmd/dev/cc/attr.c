#include <limits.h>
#include <stdbool.h>
#include <string.h>
#include "util.h"
#include "cc.h"

enum attrarg {
  ARGNONE,
  ARGALIGN,
  ARGPRIORITY,
  ARGSTRING,
  ARGIDENT,
  ARGMODE,
  ARGVISIBILITY,
  ARGVECTOR,
  ARGREGPARM,
};

/* the ones that change what is made */
static const struct attrinfo {
  const char  *name;
  unsigned     kind;
  enum attrarg arg;
} semantic[] = {
    {"aligned", ATTRALIGNED, ARGALIGN},
    {"always_inline", ATTRALWAYSINLINE, ARGNONE},
    {"alias", ATTRALIAS, ARGSTRING},
    {"cleanup", ATTRCLEANUP, ARGIDENT},
    {"constructor", ATTRCONSTRUCTOR, ARGPRIORITY},
    {"destructor", ATTRDESTRUCTOR, ARGPRIORITY},
    {"gnu_inline", ATTRGNUINLINE, ARGNONE},
    {"mode", ATTRMODE, ARGMODE},
    {"ms_abi", ATTRMSABI, ARGNONE},
    {"no_stack_protector", ATTRNOGUARD, ARGNONE},
    {"noinline", ATTRNOINLINE, ARGNONE},
    {"noreturn", ATTRNORETURN, ARGNONE},
    {"packed", ATTRPACKED, ARGNONE},
    {"regparm", ATTRREGPARM, ARGREGPARM},
    {"retain", ATTRRETAIN, ARGNONE},
    {"section", ATTRSECTION, ARGSTRING},
    {"transparent_union", ATTRTRANSPARENT, ARGNONE},
    {"used", ATTRUSED, ARGNONE},
    {"vector_size", ATTRVECTOR, ARGVECTOR},
    {"visibility", ATTRHIDDEN, ARGVISIBILITY},
    {"weak", ATTRWEAK, ARGNONE},
};

/* requests a compiler may decline and notes for other tools: taken, and
 * they change nothing */
static const char *const advisory[] = {
    "access",
    "alloc_align",
    "alloc_size",
    "artificial",
    "assume_aligned",
    "btf_decl_tag",
    "btf_type_tag",
    "cold",
    "const",
    "copy",
    "counted_by",
    "deprecated",
    "designated_init",
    "error",
    "externally_visible",
    "fallthrough",
    "fd_arg",
    "flatten",
    "format",
    "format_arg",
    "hot",
    "leaf",
    "malloc",
    "may_alias",
    "no_address_safety_analysis",
    "no_instrument_function",
    "no_profile_instrument_function",
    "no_randomize_layout",
    "no_reorder",
    "no_sanitize",
    "no_sanitize_address",
    "no_sanitize_coverage",
    "no_sanitize_thread",
    "no_sanitize_undefined",
    "no_split_stack",
    "no_stack_protector",
    "noclone",
    "noipa",
    "nonnull",
    "nonstring",
    "nothrow",
    "null_terminated_string_arg",
    "optimize",
    "patchable_function_entry",
    "pure",
    "randomize_layout",
    "returns_nonnull",
    "returns_twice",
    "sentinel",
    "tls_model",
    "unused",
    "uninitialized",
    "warn_unused_result",
    "warning",
    "zero_call_used_regs",
};

/* ones that would change the code and are not done, so taking them would be
 * a wrong program */
static const char *const unsupported[] = {
    "dllexport",
    "dllimport",
    "fastcall",
    "force_align_arg_pointer",
    "function_return",
    "gcc_struct",
    "ifunc",
    "indirect_branch",
    "interrupt",
    "ms_struct",
    "naked",
    "no_caller_saved_registers",
    "scalar_storage_order",
    "shared",
    "sseregparm",
    "stdcall",
    "symver",
    "target",
    "target_clones",
    "thiscall",
    "weakref",
};

/* __x__ is x, so that a macro named x changes neither */
static const char *
strip(const char *name, char *buf, size_t buflen)
{
  size_t len;

  len = strlen(name);
  if (len >= 4 && name[0] == '_' && name[1] == '_' && name[len - 2] == '_'
      && name[len - 1] == '_') {
    if (len - 4 >= buflen)
      return "";
    memcpy(buf, name + 2, len - 4);
    buf[len - 4] = '\0';
    return buf;
  }
  return name;
}

static const struct attrinfo *
findsemantic(const char *name)
{
  size_t i;

  for (i = 0; i < countof(semantic); ++i) {
    if (strcmp(semantic[i].name, name) == 0)
      return &semantic[i];
  }
  return NULL;
}

static bool
listed(const char *name, const char *const *list, size_t n)
{
  size_t i;

  for (i = 0; i < n; ++i) {
    if (strcmp(list[i], name) == 0)
      return true;
  }
  return false;
}

bool
attrknown(const char *name)
{
  char buf[64];

  name = strip(name, buf, sizeof buf);
  /* the gnu:: spelling names the same ones */
  if (strncmp(name, "gnu::", 5) == 0)
    name = strip(name + 5, buf, sizeof buf);
  return findsemantic(name) || listed(name, advisory, countof(advisory))
         || strcmp(name, "_Noreturn") == 0;
}

/* a keyword names an attribute as well as an identifier does */
static const char *
word(char *buf, size_t len)
{
  const char *name;

  if (tok.kind == TNUMBER || tok.kind == TCHARCONST || tok.kind == TSTRINGLIT)
    return NULL;
  name = tokenstr(tok.kind);
  if (!name || !(*name == '_' || (*name >= 'a' && *name <= 'z') || (*name >= 'A' && *name <= 'Z')))
    return NULL;
  return strip(name, buf, len);
}

static void
skipargs(void)
{
  int depth;

  if (!consume(TLPAREN))
    return;
  for (depth = 1; depth > 0; next()) {
    if (tok.kind == TLPAREN)
      ++depth;
    else if (tok.kind == TRPAREN)
      --depth;
    else if (tok.kind == TEOF)
      error(&tok.loc, "unterminated attribute arguments");
  }
}

static char *
stringarg(const char *name)
{
  struct stringlit lit;

  expect(TLPAREN, "after attribute name");
  if (tok.kind != TSTRINGLIT)
    error(&tok.loc, "attribute '%s' takes a string", name);
  stringconcat(&lit, true);
  expect(TRPAREN, "after attribute argument");
  return lit.data;
}

static void
argument(struct scope *s, struct attr *a, const struct attrinfo *info)
{
  static const struct {
    const char *name;
    int         size, kind;
  } modes[] = {
      {"QI", 1, MODEINT},
      {"byte", 1, MODEINT},
      {"HI", 2, MODEINT},
      {"SI", 4, MODEINT},
      {"DI", 8, MODEINT},
      {"word", 8, MODEINT},
      {"pointer", 8, MODEINT},
      {"TI", 16, MODEINT},
      {"SF", 4, MODEFLOAT},
      {"DF", 8, MODEFLOAT},
      {"XF", 10, MODEFLOAT},
      {"TF", 16, MODEFLOAT},
      {"SC", 4, MODECOMPLEX},
      {"DC", 8, MODECOMPLEX},
      {"XC", 10, MODECOMPLEX},
      {"TC", 16, MODECOMPLEX},
  };
  unsigned long long n;
  const char        *name;
  char               buf[32], *str;
  size_t             i;

  switch (info->arg) {
    case ARGNONE:
      skipargs();
      break;
    case ARGALIGN:
      n = 16;
      if (consume(TLPAREN)) {
        n = intconstexpr(s, false);
        if (!n || (n & (n - 1)) || n > 1 << 30)
          error(&tok.loc, "invalid alignment %llu", n);
        expect(TRPAREN, "after alignment");
      }
      if ((int)n > a->align)
        a->align = n;
      break;
    case ARGREGPARM:
      expect(TLPAREN, "after regparm");
      n = intconstexpr(s, false);
      expect(TRPAREN, "after the number of words");
      if (!targ->maxregparm) {
        warnat(&tok.loc, "regparm means nothing on this target");
        return;
      }
      if (n > (unsigned)targ->maxregparm)
        error(&tok.loc, "regparm is of 0 to %d words", targ->maxregparm);
      a->regparm = n + 1;
      break;
    case ARGPRIORITY:
      a->priority = -1;
      if (consume(TLPAREN)) {
        n = intconstexpr(s, false);
        if (n > 65535)
          error(&tok.loc, "invalid priority %llu", n);
        a->priority = n;
        expect(TRPAREN, "after priority");
      }
      break;
    case ARGSTRING:
      str = stringarg(info->name);
      if (info->kind == ATTRSECTION)
        a->section = str;
      else
        a->alias = str;
      break;
    case ARGIDENT:
      expect(TLPAREN, "after attribute name");
      a->cleanup = expect(TIDENT, "naming the cleanup function");
      expect(TRPAREN, "after attribute argument");
      break;
    case ARGMODE:
      expect(TLPAREN, "after 'mode'");
      name = word(buf, sizeof buf);
      for (i = 0; name && i < countof(modes) && strcmp(modes[i].name, name) != 0; ++i)
        ;
      if (!name || i == countof(modes))
        error(&tok.loc, "unsupported mode");
      a->mode     = modes[i].size;
      a->modekind = modes[i].kind;
      next();
      expect(TRPAREN, "after mode");
      break;
    case ARGVECTOR:
      expect(TLPAREN, "after 'vector_size'");
      n = intconstexpr(s, false);
      if (!n || n > 1 << 30)
        error(&tok.loc, "invalid vector_size %llu", n);
      expect(TRPAREN, "after vector_size");
      a->vector = n;
      break;
    case ARGVISIBILITY:
      str = stringarg(info->name);
      if (strcmp(str, "default") == 0)
        a->kind = (a->kind & ~(ATTRHIDDEN | ATTRPROTECTED)) | ATTRVISDEFAULT;
      else if (strcmp(str, "protected") == 0)
        a->kind |= ATTRPROTECTED;
      else if (strcmp(str, "hidden") != 0 && strcmp(str, "internal") != 0)
        error(&tok.loc, "unsupported visibility '%s'", str);
      else
        a->kind |= ATTRHIDDEN;
      return;
  }
  a->kind |= info->kind;
}

/* one attribute of a list, in the extension form when __attribute__ or gnu:: names it */
static bool
oneattr(struct scope *s, struct attr *a, bool gnu)
{
  const struct attrinfo *info;
  struct location        loc;
  const char            *name;
  char                   buf[64];
  bool                   known = true;

  name = word(buf, sizeof buf);
  if (!name)
    return false;
  loc = tok.loc;
  next();
  if (!gnu && consume(TCOLONCOLON)) {
    gnu  = strcmp(name, "gnu") == 0;
    name = word(buf, sizeof buf);
    if (!name)
      error(&tok.loc, "expected an attribute name after the prefix");
    next();
    /* another vendor says nothing to us */
    known = gnu;
  }
  info = NULL;
  if (gnu) {
    info = findsemantic(name);
    if (!info && listed(name, unsupported, countof(unsupported)))
      error(&loc, "attribute '%s' is not supported", name);
    if (!info && known && !listed(name, advisory, countof(advisory)))
      warnat(&loc, "unknown attribute '%s' ignored", name);
  } else if (known && (strcmp(name, "noreturn") == 0 || strcmp(name, "_Noreturn") == 0)) {
    info = findsemantic("noreturn");
  }
  if (info) {
    if (!a->kind)
      a->loc = loc;
    argument(s, a, info);
  } else {
    skipargs();
  }
  return true;
}

/* what follows the [[ of a c23 attribute specifier */
void
stdattrlist(struct scope *s, struct attr *a)
{
  while (oneattr(s, a, false) || consume(TCOMMA))
    ;
  expect(TRBRACK, "to end attribute specifier");
  expect(TRBRACK, "to end attribute specifier");
}

static bool
stdspec(struct scope *s, struct attr *a)
{
  /* a peek that finds the second bracket takes both */
  if (tok.kind != TLBRACK || !peek(TLBRACK))
    return false;
  stdattrlist(s, a);
  return true;
}

static bool
gnuspec(struct scope *s, struct attr *a)
{
  if (!consume(T__ATTRIBUTE__))
    return false;
  expect(TLPAREN, "after '__attribute__' to begin attribute specifier");
  expect(TLPAREN, "after '__attribute__' to begin attribute specifier");
  while (oneattr(s, a, true) || consume(TCOMMA))
    ;
  expect(TRPAREN, "to end attribute specifier");
  expect(TRPAREN, "to end attribute specifier");
  return true;
}

bool
attributes(struct scope *s, struct attr *a)
{
  bool any = false;

  while (stdspec(s, a) || gnuspec(s, a))
    any = true;
  return any;
}

void
stdattributes(struct scope *s)
{
  struct attr a = {0};

  while (stdspec(s, &a))
    ;
  attrallow(&a, 0, "here");
}

void
attrmerge(struct attr *a, const struct attr *b)
{
  if (!a->kind)
    a->loc = b->loc;
  a->kind |= b->kind;
  if (b->align > a->align)
    a->align = b->align;
  if (b->mode) {
    a->mode     = b->mode;
    a->modekind = b->modekind;
  }
  if (b->vector)
    a->vector = b->vector;
  if (b->regparm)
    a->regparm = b->regparm;
  if (b->kind & (ATTRCONSTRUCTOR | ATTRDESTRUCTOR))
    a->priority = b->priority;
  if (b->section)
    a->section = b->section;
  if (b->alias)
    a->alias = b->alias;
  if (b->cleanup)
    a->cleanup = b->cleanup;
}

void
attrallow(const struct attr *a, unsigned allowed, const char *what)
{
  size_t   i;
  unsigned bad;

  bad = a->kind & ~allowed & ~ATTRADVICE;
  if (!bad)
    return;
  for (i = 0; i < countof(semantic); ++i) {
    if (bad & semantic[i].kind)
      error(&a->loc, "attribute '%s' is not supported %s", semantic[i].name, what);
  }
}
