#include <stdbool.h>
#include <string.h>
#include "util.h"
#include "cc.h"
/* the triplet the toolchain was configured for */
#include "config.h"

const struct target *targ;
int                  charsign = -1;
bool                 direct;
bool                 fixedaddr;
int                  piclevel;
bool                 pieflag;
bool                 autozero;
bool                 shortwchar;
int                  regwords;
const char          *targosmacros, *targobjmacros;

/* every target is little endian and lp64 */
/* what says a target has __float128 */
#define FLOAT128MACROS "#define __SIZEOF_FLOAT128__ 16\n#define __FLOAT128__ 1\n"

#define LP64MACROS                                                                                 \
  "#define __LP64__ 1\n#define _LP64 1\n#define __CHAR_BIT__ 8\n"                                  \
  "#define __SIZEOF_SHORT__ 2\n#define __SIZEOF_INT__ 4\n"                                         \
  "#define __SIZEOF_LONG__ 8\n#define __SIZEOF_LONG_LONG__ 8\n"                                    \
  "#define __SIZEOF_POINTER__ 8\n#define __SIZEOF_SIZE_T__ 8\n"                                    \
  "#define __SIZEOF_PTRDIFF_T__ 8\n#define __SIZEOF_FLOAT__ 4\n"                                   \
  "#define __SIZEOF_DOUBLE__ 8\n#define __SIZEOF_INT128__ 16\n"                                    \
  "#define __SIZE_TYPE__ unsigned long\n"                                                          \
  "#define __PTRDIFF_TYPE__ long\n#define __WINT_TYPE__ unsigned int\n"                            \
  "#define __INTMAX_TYPE__ long\n#define __UINTMAX_TYPE__ unsigned long\n"                         \
  "#define __INTPTR_TYPE__ long\n#define __UINTPTR_TYPE__ unsigned long\n"                         \
  "#define __SCHAR_MAX__ 0x7f\n#define __SHRT_MAX__ 0x7fff\n"                                      \
  "#define __INT_MAX__ 0x7fffffff\n"                                                               \
  "#define __LONG_MAX__ 0x7fffffffffffffffL\n"                                                     \
  "#define __LONG_LONG_MAX__ 0x7fffffffffffffffLL\n"                                               \
  "#define __ORDER_LITTLE_ENDIAN__ 1234\n#define __ORDER_BIG_ENDIAN__ 4321\n"                      \
  "#define __BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__\n"                                               \
  "#define __FLOAT_WORD_ORDER__ __ORDER_LITTLE_ENDIAN__\n"                                         \
  "#define __STDC_ENDIAN_LITTLE__ 1234\n#define __STDC_ENDIAN_BIG__ 4321\n"                        \
  "#define __STDC_ENDIAN_NATIVE__ __STDC_ENDIAN_LITTLE__\n"                                        \
  "#define __FLT_EVAL_METHOD__ 0\n#define __BITINT_MAXWIDTH__ 64\n"                                \
  "#define __INT8_TYPE__ signed char\n#define __UINT8_TYPE__ unsigned char\n"                      \
  "#define __INT16_TYPE__ short\n#define __UINT16_TYPE__ unsigned short\n"                         \
  "#define __INT32_TYPE__ int\n#define __UINT32_TYPE__ unsigned int\n"                             \
  "#define __INT64_TYPE__ long\n#define __UINT64_TYPE__ unsigned long\n"                           \
  "#define __CHAR16_TYPE__ unsigned short\n"                                                       \
  "#define __CHAR32_TYPE__ unsigned int\n"                                                         \
  "#define __SIG_ATOMIC_TYPE__ int\n"                                                              \
  "#define __SIZE_MAX__ 0xffffffffffffffffUL\n"                                                    \
  "#define __PTRDIFF_MAX__ __LONG_MAX__\n"                                                         \
  "#define __INTPTR_MAX__ __LONG_MAX__\n"                                                          \
  "#define __SIZEOF_WINT_T__ 4\n"                                                                  \
  "#define __BIGGEST_ALIGNMENT__ 16\n"                                                             \
  "#define __STDC_NO_ATOMICS__ 1\n#define __STDC_NO_COMPLEX__ 1\n"

/* i386 has a word of 32 bits */
#define I386MACROS                                                                                 \
  "#define __i386__ 1\n#define __i386 1\n#define i386 1\n"                                         \
  "#define _ILP32 1\n#define __ILP32__ 1\n#define __CHAR_BIT__ 8\n"                                \
  "#define __SIZEOF_SHORT__ 2\n#define __SIZEOF_INT__ 4\n"                                         \
  "#define __SIZEOF_LONG__ 4\n#define __SIZEOF_LONG_LONG__ 8\n"                                    \
  "#define __SIZEOF_POINTER__ 4\n#define __SIZEOF_SIZE_T__ 4\n"                                    \
  "#define __SIZEOF_PTRDIFF_T__ 4\n#define __SIZEOF_FLOAT__ 4\n"                                   \
  "#define __SIZEOF_DOUBLE__ 8\n#define __SIZEOF_LONG_DOUBLE__ 12\n"                               \
  "#define __SIZE_TYPE__ unsigned int\n"                                                           \
  "#define __PTRDIFF_TYPE__ int\n#define __WINT_TYPE__ unsigned int\n"                             \
  "#define __WCHAR_TYPE__ int\n"                                                                   \
  "#define __INTMAX_TYPE__ long long\n"                                                            \
  "#define __UINTMAX_TYPE__ unsigned long long\n"                                                  \
  "#define __INTPTR_TYPE__ int\n#define __UINTPTR_TYPE__ unsigned int\n"                           \
  "#define __SCHAR_MAX__ 0x7f\n#define __SHRT_MAX__ 0x7fff\n"                                      \
  "#define __INT_MAX__ 0x7fffffff\n"                                                               \
  "#define __LONG_MAX__ 0x7fffffffL\n"                                                             \
  "#define __LONG_LONG_MAX__ 0x7fffffffffffffffLL\n"                                               \
  "#define __ORDER_LITTLE_ENDIAN__ 1234\n#define __ORDER_BIG_ENDIAN__ 4321\n"                      \
  "#define __BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__\n"                                               \
  "#define __FLOAT_WORD_ORDER__ __ORDER_LITTLE_ENDIAN__\n"                                         \
  "#define __STDC_ENDIAN_LITTLE__ 1234\n#define __STDC_ENDIAN_BIG__ 4321\n"                        \
  "#define __STDC_ENDIAN_NATIVE__ __STDC_ENDIAN_LITTLE__\n"                                        \
  "#define __FLT_EVAL_METHOD__ 0\n#define __BITINT_MAXWIDTH__ 64\n"                                \
  "#define __INT8_TYPE__ signed char\n#define __UINT8_TYPE__ unsigned char\n"                      \
  "#define __INT16_TYPE__ short\n#define __UINT16_TYPE__ unsigned short\n"                         \
  "#define __INT32_TYPE__ int\n#define __UINT32_TYPE__ unsigned int\n"                             \
  "#define __INT64_TYPE__ long long\n"                                                             \
  "#define __UINT64_TYPE__ unsigned long long\n"                                                   \
  "#define __CHAR16_TYPE__ unsigned short\n"                                                       \
  "#define __CHAR32_TYPE__ unsigned int\n"                                                         \
  "#define __SIG_ATOMIC_TYPE__ int\n"                                                              \
  "#define __SIZE_MAX__ 0xffffffffU\n"                                                             \
  "#define __PTRDIFF_MAX__ __INT_MAX__\n"                                                          \
  "#define __INTPTR_MAX__ __INT_MAX__\n"                                                           \
  "#define __SIZEOF_WINT_T__ 4\n"                                                                  \
  "#define __BIGGEST_ALIGNMENT__ 16\n"                                                             \
  "#define __STDC_NO_ATOMICS__ 1\n#define __STDC_NO_COMPLEX__ 1\n"

static const struct target alltargs[] = {
    {
        .name           = "x86_64-sysv",
        .stackpointer   = "rsp",
        .countsvec      = true,
        .x87            = true,
        .float128       = true,
        .coherenticache = true,
        .pause          = "pause",
        .fence          = "mfence",
        .typewchar      = &typeint,
        .typevalist =
            &(struct type){
                .kind  = TYPEARRAY,
                .align = 8,
                .size  = 24,
                .base =
                    &(struct type){
                        .kind  = TYPESTRUCT,
                        .align = 8,
                        .size  = 24,
                    },
            },
        .signedchar = 1,
        .macros     = LP64MACROS FLOAT128MACROS "#define __x86_64__ 1\n#define __x86_64 1\n"
                                                "#define __amd64__ 1\n#define __amd64 1\n"
                                                "#define __SSE__ 1\n#define __SSE2__ 1\n"
                                                "#define __SSE_MATH__ 1\n#define __SSE2_MATH__ 1\n",
        .headers    = "x86",
    },
    {
        .name           = "i386",
        .stackpointer   = "esp",
        .x87            = true,
        .float128       = true,
        .coherenticache = true,
        .ilp32          = true,
        .maxregparm     = 3,
        .pause          = "pause",
        .fence          = "lock addl $0, (%%esp)",
        .typewchar      = &typeint,
        .typevalist =
            &(struct type){
                .kind  = TYPEPOINTER,
                .prop  = PROPSCALAR,
                .align = 4,
                .size  = 4,
                .base  = &typevoid,
            },
        .signedchar = 1,
        .macros     = I386MACROS FLOAT128MACROS,
        .headers    = "x86",
    },
    {
        .name         = "aarch64",
        .stackpointer = "sp",
        .floatregs    = "wxy",
        .fence        = "dmb ish",
        .typevalist =
            &(struct type){
                .kind              = TYPESTRUCT,
                .align             = 8,
                .size              = 32,
                .u.structunion.tag = "va_list",
            },
        .typewchar = &typeuint,
        .macros    = LP64MACROS "#define __aarch64__ 1\n",
    },
    {
        .name         = "riscv64",
        .stackpointer = "sp",
        .floatregs    = "f",
        .fence        = "fence",
        .typevalist =
            &(struct type){
                .kind  = TYPEPOINTER,
                .prop  = PROPSCALAR,
                .align = 8,
                .size  = 8,
                .base  = &typevoid,
            },
        .typewchar = &typeint,
        .macros    = LP64MACROS
        "#define __riscv 1\n#define __riscv_i 2001000\n#define __riscv_m 2000000\n"
        "#define __riscv_a 2001000\n#define __riscv_f 2002000\n#define __riscv_d 2002000\n"
        "#define __riscv_c 2000000\n#define __riscv_xlen 64\n#define __riscv_flen 64\n"
        "#define __riscv_float_abi_double 1\n",
    },
};

/* what tells a program its system, by the words of the triplet. a program of
   the mice target is told no kernel, since one file runs on each */
static const struct {
  const char *word, *macros;
} systems[] = {
    {"-mice-", "#define __MICE__ 1\n"},
    {"linux", "#define __linux__ 1\n#define __linux 1\n#define __unix__ 1\n#define __unix 1\n"},
    {"freebsd", "#define __FreeBSD__ 1\n#define __unix__ 1\n#define __unix 1\n"},
    {"netbsd", "#define __NetBSD__ 1\n#define __unix__ 1\n#define __unix 1\n"},
    {"openbsd", "#define __OpenBSD__ 1\n#define __unix__ 1\n#define __unix 1\n"},
    {"apple", "#define __APPLE__ 1\n#define __unix__ 1\n"},
    /* a system with no line of its own is taken for some unix */
    {"", "#define __unix__ 1\n"},
};

bool
stackpointer(const char *reg)
{
  return strcmp(reg + (*reg == '%'), targ->stackpointer) == 0;
}

/* the target named, or with no name the one of the configured triplet */
void
targinit(const char *name)
{
  size_t        i;
  enum typequal qual;
  /* the target named, as the options change it */
  static struct target chosen;

  if (!name) {
    name = strncmp(target, "aarch64-", 8) == 0                      ? "aarch64"
           : strncmp(target, "riscv64-", 8) == 0                    ? "riscv64"
           : target[0] == 'i' && strncmp(target + 2, "86-", 3) == 0 ? "i386"
                                                                    : "x86_64-sysv";
  }
  for (i = 0; i < countof(alltargs) && !targ; ++i) {
    if (strcmp(alltargs[i].name, name) == 0) {
      chosen = alltargs[i];
      targ   = &chosen;
    }
  }
  if (!targ)
    fatal("unknown target '%s'", name);
  for (i = 0; !strstr(target, systems[i].word); ++i)
    ;
  targosmacros = systems[i].macros;
  /* apple names its symbols and its objects its own way */
  targobjmacros = strstr(target, "apple") ? "#define __USER_LABEL_PREFIX__ _\n"
                                          : "#define __USER_LABEL_PREFIX__\n#define __ELF__ 1\n";
  if (targ->ilp32)
    typeilp32();
  /* without an x87, long double is binary128, which is compiled as __float128 is */
  if (!targ->x87)
    typeldouble.kind = TYPEFLOAT128;
  typechar.u.arith.issigned = charsign >= 0 ? charsign : targ->signedchar;
  if (shortwchar)
    chosen.typewchar = &typeushort;
  qual          = QUALNONE;
  typeadjvalist = typeadjust(targ->typevalist, &qual);
}
