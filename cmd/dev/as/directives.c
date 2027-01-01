/* directives and instructions */

#include "as.h"
#include "directives.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static int apple;

/* steps over a comma, 0 if there is none */
static int
comma(const char **pp)
{
  const char *p = skip_space(*pp);

  if (*p != ',')
    return 0;
  *pp = skip_space(p + 1);
  return 1;
}

static void
end(const char *p)
{
  if (*skip_space(p))
    as_error("unexpected '%s'", skip_space(p));
}

static struct Symbol *
symbol(const char **pp)
{
  const char        *p    = skip_space(*pp);
  const struct Name *name = read_name(&p);

  if (!name) {
    as_error("name expected");
    return NULL;
  }
  *pp = p;
  return symbol_get(name);
}

/* a string in quotes with its escapes, its length in n */
static char *
string(const char **pp, size_t *n)
{
  static const char from[] = "ntrfbv", to[] = "\n\t\r\f\b\v";
  const char       *p = skip_space(*pp), *k;
  char             *out;
  size_t            len = 0;

  if (*p != '"') {
    as_error("string expected");
    return NULL;
  }
  out = malloc_or_die(strlen(p) + 1);
  for (++p; *p && *p != '"'; ++p) {
    int c = (unsigned char)*p;

    if (c == '\\' && p[1]) {
      c = (unsigned char)*++p;
      if (c >= '0' && c <= '7') {
        c = 0;
        for (int i = 0; i < 3 && *p >= '0' && *p <= '7'; ++i)
          c = c * 8 + *p++ - '0';
        --p;
      } else if (c == 'x' || c == 'X') {
        for (c = 0; isxdigit((unsigned char)p[1]); ++p)
          c = c * 16 + xvalue(p[1]);
      } else if ((k = strchr(from, c))) {
        c = to[k - from];
      }
    }
    out[len++] = c;
  }
  if (*p != '"') {
    as_error("string not closed");
    free(out);
    return NULL;
  }
  out[len] = 0;
  *n       = len;
  *pp      = p + 1;
  return out;
}

/* each value of width bytes, a number now or a fixup for later */
static void
data(const char *p, int width)
{
  p = skip_space(p);
  while (*p) {
    struct Expr *e = expr_read(&p);
    int64_t      v;

    if (!e)
      return;
    if (expr_constant(e, &v)) {
      emit_value(v, width);
    } else {
      struct Fixup f = {.size = width, .zero = 1, .expr = e, .loc = source_loc()};
      struct Frag *frag;
      uint64_t     off;

      frag = frag_here(&off);
      f.at = off;
      emit(width);
      fixup_add(frag, &f);
    }
    if (!comma(&p))
      break;
  }
  end(p);
}

/* numbers of 128 bits, which no expression holds, so only as written */
static void
d_octa(const char *p, int width)
{
  (void)width;
  p = skip_space(p);
  while (*p) {
    uint64_t    half[2] = {0, 0};
    uint32_t    limb[4] = {0};
    unsigned    base = 10, d;
    const char *q;

    if (p[0] == '0' && (p[1] | 32) == 'x') {
      base = 16;
      p += 2;
    }
    for (q = p; isxdigit((unsigned char)*p); ++p) {
      uint64_t carry;

      d = isdigit((unsigned char)*p) ? *p - '0' : (*p | 32) - 'a' + 10;
      if (d >= base)
        break;
      carry = d;
      for (int i = 0; i < 4; ++i) {
        carry += (uint64_t)limb[i] * base;
        limb[i] = (uint32_t)carry;
        carry >>= 32;
      }
    }
    if (p == q) {
      as_error("number expected");
      return;
    }
    half[0] = limb[0] | (uint64_t)limb[1] << 32;
    half[1] = limb[2] | (uint64_t)limb[3] << 32;
    emit_value(half[0], 8);
    emit_value(half[1], 8);
    if (!comma(&p))
      break;
  }
  end(p);
}

static void
d_data(const char *p, int width)
{
  data(p, width ? width : arch->word);
}

static void
d_float(const char *p, int width)
{
  p = skip_space(p);
  while (*p) {
    char    *q;
    double   d;
    float    f;
    uint64_t bits = 0;
    uint32_t half;

    /* gas also writes 0d1.5 and 0f1.5 */
    if (p[0] == '0' && p[1] && strchr("dDfF", p[1]) && strchr("+-.0123456789", p[2]))
      p += 2;
    d = strtod(p, &q);
    if (q == p) {
      as_error("number expected");
      return;
    }
    if (width == 4) {
      f = d;
      memcpy(&half, &f, 4);
      bits = half;
    } else {
      memcpy(&bits, &d, 8);
    }
    emit_value(bits, width);
    p = q;
    if (!comma(&p))
      break;
  }
  end(p);
}

static void
d_leb(const char *p, int sign)
{
  p = skip_space(p);
  while (*p) {
    struct Expr *e = expr_read(&p);
    struct Frag *f;

    if (!e)
      return;
    f       = frag_new(FRAG_LEB);
    f->expr = e;
    f->sign = sign;
    if (!comma(&p))
      break;
  }
  end(p);
}

static void
d_string(const char *p, int zero)
{
  do {
    /* strings with no comma between are one string */
    do {
      size_t n;
      char  *s = string(&p, &n);

      if (!s)
        return;
      memcpy(emit(n), s, n);
      free(s);
    } while (*skip_space(p) == '"');
    if (zero)
      *emit(1) = 0;
  } while (comma(&p));
  end(p);
}

static void
space(struct Expr *count, uint32_t unit, uint64_t value)
{
  struct Frag *f;
  int64_t      n;

  if (expr_constant(count, &n)) {
    if (n < 0) {
      as_warning("negative size ignored");
      return;
    }
    uint8_t *out = emit((uint64_t)n * unit);

    for (uint64_t i = 0; i < (uint64_t)n * unit; ++i)
      out[i] = value >> (8 * (i % unit));
    return;
  }
  f        = frag_new(FRAG_FILL);
  f->expr  = count;
  f->unit  = unit;
  f->value = value;
}

/* .zero and .space: count and the byte */
static void
d_space(const char *p, int unused)
{
  struct Expr *e    = expr_read(&p);
  int64_t      fill = 0;

  UNUSED(unused);
  if (!e)
    return;
  if (comma(&p) && !expr_absolute(&p, &fill))
    return;
  end(p);
  space(e, 1, (uint8_t)fill);
}

static void
d_fill(const char *p, int unused)
{
  struct Expr *e = expr_read(&p);
  int64_t      size = 1, value = 0;

  UNUSED(unused);
  if (!e)
    return;
  if (comma(&p)) {
    if (*p != ',' && !expr_absolute(&p, &size))
      return;
    if (comma(&p) && !expr_absolute(&p, &value))
      return;
  }
  end(p);
  if (size < 0)
    size = 0;
  if (size)
    space(e, size > 8 ? 8 : size, value);
}

/* how: 0 counts bytes, 1 is a power of two, plus 2 or 4 for a wider pattern */
static void
d_align(const char *p, int power)
{
  int64_t n, value = 0, max = 0;
  int     has = 0;

  if (!expr_absolute(&p, &n))
    return;
  if (comma(&p)) {
    if (*p && *p != ',') {
      if (!expr_absolute(&p, &value))
        return;
      has = 1;
    }
    if (comma(&p) && !expr_absolute(&p, &max))
      return;
  }
  end(p);
  /* .align counts bytes on x86 elf, and is a power on mach-o and on the machines that say so */
  if (power < 0)
    power = apple || arch->align_log2;
  if (power) {
    if (n < 0 || n > 31) {
      as_error("alignment out of range");
      return;
    }
    n = (int64_t)1 << n;
  }
  emit_align(n, value, has, max);
}

/* .prefalign log2, end, fill: the alignment clang would like the function up to end to have. it is a wish,
 * so it is given whole, without working out that a short function could do with less */
static void
d_prefalign(const char *p, int unused)
{
  int64_t n;

  UNUSED(unused);
  if (!expr_absolute(&p, &n))
    return;
  if (n < 0 || n > 31) {
    as_error("alignment out of range");
    return;
  }
  emit_align((int64_t)1 << n, 0, 0, 0);
}

static void
d_org(const char *p, int unused)
{
  struct Expr *e     = expr_read(&p);
  int64_t      value = 0;
  struct Frag *f;

  UNUSED(unused);
  if (!e)
    return;
  if (comma(&p) && !expr_absolute(&p, &value))
    return;
  end(p);
  f        = frag_new(FRAG_ORG);
  f->expr  = e;
  f->value = value;
}

static void
d_binding(const char *p, int binding)
{
  do {
    struct Symbol *s = symbol(&p);

    if (!s)
      return;
    /* weak stays weak when .globl comes after it */
    if (!(s->binding == BIND_WEAK && binding == BIND_GLOBAL))
      s->binding = binding;
  } while (comma(&p));
  end(p);
}

static void
d_visibility(const char *p, int visibility)
{
  do {
    struct Symbol *s = symbol(&p);

    if (!s)
      return;
    s->visibility = visibility;
  } while (comma(&p));
  end(p);
}

/* mach-o: hidden and weak definitions are said this way */
static void
d_private_extern(const char *p, int unused)
{
  struct Symbol *s = symbol(&p);

  UNUSED(unused);
  if (!s)
    return;
  s->binding    = BIND_GLOBAL;
  s->visibility = VIS_HIDDEN;
  end(p);
}

static void
d_type(const char *p, int unused)
{
  static const struct {
    const char *name;
    int         type;
  } types[] = {
      {"function", TYPE_FUNC},
      {"object", TYPE_OBJECT},
      {"tls_object", TYPE_TLS},
      {"common", TYPE_COMMON},
      {"notype", TYPE_NONE},
      {"gnu_indirect_function", TYPE_IFUNC},
      {"gnu_unique_object", TYPE_OBJECT},
      {"STT_FUNC", TYPE_FUNC},
      {"STT_OBJECT", TYPE_OBJECT},
      {"STT_TLS", TYPE_TLS},
      {"STT_COMMON", TYPE_COMMON},
      {"STT_NOTYPE", TYPE_NONE},
      {"STT_GNU_IFUNC", TYPE_IFUNC},
  };
  struct Symbol *s = symbol(&p);
  const char    *q;

  UNUSED(unused);
  if (!s)
    return;
  comma(&p);
  p = skip_space(p);
  if (*p == '@' || *p == '%' || *p == '"')
    ++p;
  for (q = p; isalnum((unsigned char)*q) || *q == '_'; ++q)
    ;
  for (size_t i = 0; i < ARRAY_SIZE(types); ++i)
    if (strlen(types[i].name) == (size_t)(q - p) && memcmp(types[i].name, p, q - p) == 0) {
      s->type = types[i].type;
      return;
    }
  as_error("unknown symbol type");
}

static void
d_size(const char *p, int unused)
{
  struct Symbol *s = symbol(&p);

  UNUSED(unused);
  if (!s)
    return;
  if (!comma(&p)) {
    as_error(".size needs a value");
    return;
  }
  if ((s->size = expr_read(&p)))
    end(p);
}

static void
d_set(const char *p, int once)
{
  struct Symbol *s = symbol(&p);
  struct Expr   *e;

  if (!s)
    return;
  if (!comma(&p)) {
    as_error("value expected");
    return;
  }
  if (!once && symbol_alias(s, p))
    return;
  if (once && s->defined) {
    as_error("%.*s is already defined", NAMES(s->name));
    return;
  }
  if ((e = expr_read(&p))) {
    end(p);
    symbol_set(s, e);
  }
}

/* .comm and .lcomm */
static void
d_comm(const char *p, int local)
{
  struct Symbol *s = symbol(&p);
  int64_t        size, align = 0;

  if (!s)
    return;
  if (!comma(&p) || !expr_absolute(&p, &size)) {
    as_error("size expected");
    return;
  }
  if (comma(&p) && !expr_absolute(&p, &align))
    return;
  end(p);
  if (apple)
    align = (int64_t)1 << align;
  if (!align)
    for (align = 1; align < size && align < 16; align *= 2)
      ;
  if (local)
    s->binding = BIND_LOCAL;
  if (s->type == TYPE_NONE)
    s->type = TYPE_OBJECT;
  s->size = expr_number(size);
  if (s->binding == BIND_LOCAL) {
    /* a local common is only room in bss */
    struct Section *was = current;

    current = apple ? section_get("__bss", "__DATA", SEC_ALLOC | SEC_WRITE, SEC_NOBITS, 0)
                    : section_get(".bss", NULL, -1, -1, 0);
    emit_align(align, 0, 0, 0);
    symbol_label(s);
    memset(emit(size), 0, size);
    current = was;
    return;
  }
  s->common       = 1;
  s->common_size  = size;
  s->common_align = align;
  if (s->binding == BIND_DEFAULT)
    s->binding = BIND_GLOBAL;
}

/* the name of a section, which may hold dots, dashes and dollars */
static char *
section_name(const char **pp)
{
  const char *p = skip_space(*pp), *start = p;
  size_t      n;

  if (*p == '"')
    return string(pp, &n);
  while (*p && *p != ',' && *p != ' ' && *p != '\t')
    ++p;
  *pp = p;
  if (p == start) {
    as_error("section name expected");
    return NULL;
  }
  return strndup(start, p - start);
}

/* __TEXT,__text[,type[,attributes]] */
static struct Section *
macho_section(const char *p)
{
  char           *segment = section_name(&p), *name;
  struct Section *s;
  int             flags = SEC_ALLOC, type = SEC_PROGBITS;

  if (!segment || !comma(&p) || !(name = section_name(&p))) {
    as_error(".section needs a segment and a section");
    return NULL;
  }
  if (strcmp(segment, "__DATA") == 0)
    flags |= SEC_WRITE;
  if (strcmp(name, "__text") == 0)
    flags |= SEC_EXEC;
  if (strcmp(name, "__bss") == 0 || strcmp(name, "__thread_bss") == 0)
    type = SEC_NOBITS;
  s = section_get(name, segment, flags, type, 0);
  free(segment);
  free(name);
  return s;
}

/* name[,"flags"[,@type[,entsize]]], what .section and .pushsection take */
static struct Section *
section_of(const char *p)
{
  static const struct {
    const char *name;
    int         type;
  } types[] = {
      {"progbits", SEC_PROGBITS},     {"nobits", SEC_NOBITS},
      {"note", SEC_NOTE},             {"init_array", SEC_INIT_ARRAY},
      {"fini_array", SEC_FINI_ARRAY}, {"preinit_array", SEC_PREINIT_ARRAY},
  };
  char   *name;
  int     flags = -1, type = -1;
  int64_t entsize = 0, number;

  if (apple)
    return macho_section(p);
  if (!(name = section_name(&p)))
    return NULL;
  if (comma(&p)) {
    size_t n;
    char  *letters = string(&p, &n);

    if (!letters)
      return NULL;
    flags = 0;
    for (size_t i = 0; i < n; ++i) {
      static const char     known[] = "awxMSTR";
      static const uint32_t bits[]  = {SEC_ALLOC,   SEC_WRITE, SEC_EXEC,  SEC_MERGE,
                                       SEC_STRINGS, SEC_TLS,   SEC_RETAIN};
      const char           *k       = strchr(known, letters[i]);

      if (k) {
        flags |= bits[k - known];
      } else {
        as_error("section flag '%c' is not supported", letters[i]);
        break;
      }
    }
    free(letters);
    if (comma(&p)) {
      if (*p == '@' || *p == '%') {
        const char *q = ++p;

        while (isalnum((unsigned char)*q) || *q == '_')
          ++q;
        for (size_t i = 0; i < ARRAY_SIZE(types); ++i)
          if (strlen(types[i].name) == (size_t)(q - p) && memcmp(types[i].name, p, q - p) == 0)
            type = types[i].type;
        if (type < 0 && expr_absolute(&p, &number))
          type = number;
        else
          p = q;
      }
      if (comma(&p) && !expr_absolute(&p, &entsize))
        return NULL;
    }
    if ((flags & SEC_MERGE) && entsize <= 0)
      as_error("a merged section needs an entry size");
  }
  end(p);
  return section_get(name, NULL, flags, type, entsize);
}

static void
d_section(const char *p, int push)
{
  struct Section *s = section_of(p);

  if (!s)
    return;
  if (push)
    section_push(s);
  else
    section_switch(s);
}

static struct Section *
plain(int which)
{
  static const char *const elf[] = {".text", ".data", ".bss", ".rodata"};
  static const char *const macho[][2] = {
      {"__text", "__TEXT"}, {"__data", "__DATA"}, {"__bss", "__DATA"}, {"__const", "__TEXT"}};
  static const int flags[] = {SEC_ALLOC | SEC_EXEC, SEC_ALLOC | SEC_WRITE, SEC_ALLOC | SEC_WRITE,
                              SEC_ALLOC};

  if (!apple)
    return section_get(elf[which], NULL, -1, -1, 0);
  return section_get(macho[which][0], macho[which][1], flags[which],
                     which == 2 ? SEC_NOBITS : SEC_PROGBITS, 0);
}

static void
d_plain(const char *p, int which)
{
  end(p);
  section_switch(plain(which));
}

static void
d_previous(const char *p, int pop)
{
  end(p);
  if (pop)
    section_pop();
  else
    section_previous();
}

static void
d_include(const char *p, int binary)
{
  size_t  n;
  char   *path = string(&p, &n), *found;
  int64_t skip = 0, count = -1;
  FILE   *f;

  if (!path)
    return;
  if (binary && comma(&p)) {
    if (*p != ',' && !expr_absolute(&p, &skip))
      return;
    if (comma(&p) && !expr_absolute(&p, &count))
      return;
  }
  end(p);
  found = source_find(path);
  if (!found) {
    as_error("cannot find %s", path);
  } else if (!binary) {
    source_file(found);
  } else if ((f = fopen(found, "rb"))) {
    int c;

    while (skip-- > 0 && getc(f) != EOF)
      ;
    while (count-- != 0 && (c = getc(f)) != EOF)
      *emit(1) = c;
    fclose(f);
  }
  free(found);
  free(path);
}

static void
d_message(const char *p, int kind)
{
  size_t n;
  char  *s = NULL;

  p = skip_space(p);
  if (*p == '"')
    s = string(&p, &n);
  if (kind == 0)
    as_error("%s", s ? s : ".err");
  else if (kind == 1)
    as_warning("%s", s ? s : ".warning");
  else
    puts(s ? s : "");
  free(s);
}

static void
d_end(const char *p, int unused)
{
  int sep;

  UNUSED(p);
  UNUSED(unused);
  while (source_next(&sep))
    ;
}

static void
d_syntax(const char *p, int intel)
{
  if (intel || strncmp(skip_space(p), "noprefix", 8) == 0)
    as_error("only at&t syntax is supported");
}

static void
d_code(const char *p, int bits)
{
  end(p);
  if (arch != &x64_arch) {
    as_error("%s code has one width", arch->name);
    return;
  }
  /* a negative size is that of code16gcc */
  code_gcc  = bits < 0;
  code_bits = code_gcc ? -bits : bits;
}

/* a list of base64 strings, which gcc writes for long data */
static void
d_base64(const char *p, int unused)
{
  static const char set[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

  UNUSED(unused);
  do {
    size_t      n;
    char       *s = string(&p, &n);
    uint32_t    bits = 0;
    int         have = 0;
    const char *k;

    if (!s)
      return;
    for (size_t i = 0; i < n && s[i] != '='; ++i) {
      if (!s[i] || !(k = strchr(set, s[i]))) {
        as_error("bad base64");
        break;
      }
      bits = bits << 6 | (k - set);
      if ((have += 6) >= 8)
        *emit(1) = bits >> (have -= 8);
    }
    free(s);
  } while (comma(&p));
  end(p);
}

/* .ident names the compiler in .comment */
static void
d_ident(const char *p, int unused)
{
  struct Section *was = current, *comment;
  size_t          n;
  char           *s = string(&p, &n);

  UNUSED(unused);
  if (!s || apple) {
    free(s);
    return;
  }
  end(p);
  comment = section_get(".comment", NULL, SEC_MERGE | SEC_STRINGS, SEC_PROGBITS, 1);
  current = comment;
  if (!comment->first)
    emit(1);
  memcpy(emit(n + 1), s, n);
  current = was;
  free(s);
}

/* .file "name" names the source, a number first is a table of debug lines */
static void
d_file(const char *p, int unused)
{
  size_t n;
  char  *s;

  UNUSED(unused);
  p = skip_space(p);
  if (*p != '"' || !(s = string(&p, &n)))
    return;
  symbol_file(alloc_name(s, s + n, 1));
  free(s);
}

/* what only feeds debugging and unwinding tables, or another assembler */
static void
d_ignore(const char *p, int unused)
{
  UNUSED(p);
  UNUSED(unused);
}

static const struct Directive {
  const char *name;
  void (*run)(const char *, int);
  int arg;
} directives[] = {
    {"2byte", d_data, 2},
    {"4byte", d_data, 4},
    {"8byte", d_data, 8},
    {"addrsig", d_ignore, 0},
    {"addrsig_sym", d_ignore, 0},
    {"align", d_align, -1},
    {"arch", d_ignore, 0},
    {"arch_extension", d_ignore, 0},
    {"ascii", d_string, 0},
    {"asciz", d_string, 1},
    {"att_syntax", d_syntax, 0},
    {"attribute", d_ignore, 0},
    {"balign", d_align, 0},
    {"balignl", d_align, 0},
    {"balignw", d_align, 0},
    {"base64", d_base64, 0},
    {"bss", d_plain, 2},
    {"byte", d_data, 1},
    {"code16", d_code, 16},
    {"code16gcc", d_code, -16},
    {"code32", d_code, 32},
    {"code64", d_code, 64},
    {"comm", d_comm, 0},
    {"cpu", d_ignore, 0},
    {"data", d_plain, 1},
    {"double", d_float, 8},
    {"dword", d_data, 8},
    {"end", d_end, 0},
    {"equ", d_set, 0},
    {"equiv", d_set, 1},
    {"err", d_message, 0},
    {"error", d_message, 0},
    {"extern", d_ignore, 0},
    {"file", d_file, 0},
    {"fill", d_fill, 0},
    {"float", d_float, 4},
    {"global", d_binding, BIND_GLOBAL},
    {"globl", d_binding, BIND_GLOBAL},
    {"half", d_data, 2},
    {"hidden", d_visibility, VIS_HIDDEN},
    {"hword", d_data, 2},
    {"ident", d_ident, 0},
    {"incbin", d_include, 1},
    {"include", d_include, 0},
    {"int", d_data, 4},
    {"intel_syntax", d_syntax, 1},
    {"internal", d_visibility, VIS_INTERNAL},
    {"lcomm", d_comm, 1},
    {"loc", d_ignore, 0},
    {"local", d_binding, BIND_LOCAL},
    {"long", d_data, 4},
    {"no_dead_strip", d_ignore, 0},
    {"octa", d_octa, 16},
    {"org", d_org, 0},
    {"p2align", d_align, 1},
    {"popsection", d_previous, 1},
    {"prefalign", d_prefalign, 0},
    {"previous", d_previous, 0},
    {"print", d_message, 2},
    {"private_extern", d_private_extern, 0},
    {"protected", d_visibility, VIS_PROTECTED},
    {"pushsection", d_section, 1},
    {"quad", d_data, 8},
    {"section", d_section, 0},
    {"set", d_set, 0},
    {"short", d_data, 2},
    {"single", d_float, 4},
    {"size", d_size, 0},
    {"skip", d_space, 0},
    {"sleb128", d_leb, 1},
    {"space", d_space, 0},
    {"string", d_string, 1},
    {"subsections_via_symbols", d_ignore, 0},
    {"text", d_plain, 0},
    {"type", d_type, 0},
    {"uleb128", d_leb, 0},
    {"value", d_data, 2},
    {"variant_pcs", d_ignore, 0},
    {"warning", d_message, 1},
    {"weak", d_binding, BIND_WEAK},
    {"weak_definition", d_binding, BIND_WEAK},
    {"weak_reference", d_binding, BIND_WEAK},
    {"word", d_data, 0},
    {"xword", d_data, 8},
    {"zero", d_space, 0},
};

static int
compare(const void *key, const void *entry)
{
  return strcmp(key, ((const struct Directive *)entry)->name);
}

void
directive(const struct Name *name, const char *args)
{
  const struct Directive *d;
  char                    word[32];
  size_t                  n = name->bytes - 1;

  if (n < sizeof(word)) {
    memcpy(word, name->chars + 1, n);
    word[n] = 0;
    if (strncmp(word, "cfi_", 4) == 0 || (arch->directive && arch->directive(word, args)))
      return;
    if ((d = bsearch(word, directives, ARRAY_SIZE(directives), sizeof(*d), compare))) {
      d->run(skip_space(args), d->arg);
      return;
    }
  }
  as_error("unknown directive %.*s", NAMES(name));
}

void
instruction(const char *text)
{
  struct Inst *in = arch->parse(text);
  struct Code  code;
  struct Frag *f;
  uint64_t     off;

  if (!in)
    return;
  if (arch->relaxable(in)) {
    f       = frag_new(FRAG_BRANCH);
    f->inst = in;
    return;
  }
  if (!arch->encode(in, 0, &code))
    return;
  f = frag_here(&off);
  for (int i = 0; i < code.nfix; ++i) {
    code.fix[i].at += off;
    code.fix[i].loc = source_loc();
    fixup_add(f, &code.fix[i]);
  }
  memcpy(emit(code.n), code.b, code.n);
  free(in);
}

void
directives_start(int macho)
{
  apple   = macho;
  current = plain(0);
  /* gas always writes these three */
  plain(1);
  plain(2);
}

void
directives_end(void)
{
  conditionals_end();
}
