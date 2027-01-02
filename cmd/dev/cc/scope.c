#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"

struct scope filescope;

static struct decl builtins[] = {
    {.name = "__builtin_alloca", .kind = DECLBUILTIN, .u.builtin = BUILTINALLOCA},
    {.name = "__builtin_memcpy", .kind = DECLBUILTIN, .u.builtin = BUILTINMEMCPY},
    {.name = "__builtin_memset", .kind = DECLBUILTIN, .u.builtin = BUILTINMEMSET},
    {.name = "__builtin_frame_address", .kind = DECLBUILTIN, .u.builtin = BUILTINFRAMEADDRESS},
    {.name = "__builtin_return_address", .kind = DECLBUILTIN, .u.builtin = BUILTINRETURNADDRESS},
    {.name      = "__builtin_extract_return_addr",
     .kind      = DECLBUILTIN,
     .u.builtin = BUILTINEXTRACTRETURNADDRESS},
    {.name = "__builtin_complex", .kind = DECLBUILTIN, .u.builtin = BUILTINCOMPLEX},
    {.name = "__builtin_constant_p", .kind = DECLBUILTIN, .u.builtin = BUILTINCONSTANTP},
    {.name = "__builtin_expect", .kind = DECLBUILTIN, .u.builtin = BUILTINEXPECT},
    {.name = "__builtin_expect_with_probability", .kind = DECLBUILTIN, .u.builtin = BUILTINEXPECT},
    {.name = "__builtin_inff", .kind = DECLBUILTIN, .u.builtin = BUILTININFF},
    {.name = "__builtin_nanf", .kind = DECLBUILTIN, .u.builtin = BUILTINNANF},
    {.name = "__builtin_offsetof", .kind = DECLBUILTIN, .u.builtin = BUILTINOFFSETOF},
    {.name      = "__builtin_types_compatible_p",
     .kind      = DECLBUILTIN,
     .u.builtin = BUILTINTYPESCOMPATIBLEP},
    {.name = "__builtin_unreachable", .kind = DECLBUILTIN, .u.builtin = BUILTINUNREACHABLE},
    {.name = "__builtin_va_arg", .kind = DECLBUILTIN, .u.builtin = BUILTINVAARG},
    {.name = "__builtin_va_copy", .kind = DECLBUILTIN, .u.builtin = BUILTINVACOPY},
    {.name = "__builtin_va_end", .kind = DECLBUILTIN, .u.builtin = BUILTINVAEND},
    {.name = "__builtin_va_start", .kind = DECLBUILTIN, .u.builtin = BUILTINVASTART},
    {.name = "__builtin_c23_va_start", .kind = DECLBUILTIN, .u.builtin = BUILTINVASTART},
    {.name = "__builtin_choose_expr", .kind = DECLBUILTIN, .u.builtin = BUILTINCHOOSEEXPR},
    {.name = "__builtin_ia32_pause", .kind = DECLBUILTIN, .u.builtin = BUILTINPAUSE},
    {.name = "__builtin_ia32_pmovmskb128", .kind = DECLBUILTIN, .u.builtin = BUILTINPMOVMSKB},
    {.name = "__builtin_ia32_pmovmskb256", .kind = DECLBUILTIN, .u.builtin = BUILTINPMOVMSKB},
    {.name = "__atomic_signal_fence", .kind = DECLBUILTIN, .u.builtin = BUILTINSIGNALFENCE},
    {.name = "__atomic_thread_fence", .kind = DECLBUILTIN, .u.builtin = BUILTINTHREADFENCE},
    {.name = "__sync_synchronize", .kind = DECLBUILTIN, .u.builtin = BUILTINTHREADFENCE},
    {.name = "__atomic_fetch_nand", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHNAND},
    {.name = "__atomic_nand_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICNANDFETCH},
    {.name = "__atomic_load", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICLOADP},
    {.name = "__atomic_store", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICSTOREP},
    {.name = "__atomic_exchange", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICEXCHANGEP},
    {.name      = "__atomic_compare_exchange",
     .kind      = DECLBUILTIN,
     .u.builtin = BUILTINATOMICCOMPAREEXCHANGEP},
    {.name = "__atomic_test_and_set", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICTESTANDSET},
    {.name = "__atomic_clear", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICCLEAR},
    {.name = "__atomic_is_lock_free", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICLOCKFREE},
    {.name = "__atomic_always_lock_free", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICLOCKFREE},
    {.name = "__c11_atomic_fetch_add", .kind = DECLBUILTIN, .u.builtin = BUILTINC11FETCHADD},
    {.name = "__c11_atomic_fetch_sub", .kind = DECLBUILTIN, .u.builtin = BUILTINC11FETCHSUB},
    {.name = "__sync_fetch_and_add", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHADD},
    {.name = "__sync_fetch_and_sub", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHSUB},
    {.name = "__sync_fetch_and_and", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHAND},
    {.name = "__sync_fetch_and_or", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHOR},
    {.name = "__sync_fetch_and_xor", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHXOR},
    {.name = "__sync_fetch_and_nand", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHNAND},
    {.name = "__sync_add_and_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICADDFETCH},
    {.name = "__sync_sub_and_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICSUBFETCH},
    {.name = "__sync_and_and_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICANDFETCH},
    {.name = "__sync_or_and_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICORFETCH},
    {.name = "__sync_xor_and_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICXORFETCH},
    {.name = "__sync_nand_and_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICNANDFETCH},
    {.name = "__sync_bool_compare_and_swap", .kind = DECLBUILTIN, .u.builtin = BUILTINSYNCBOOLCAS},
    {.name = "__sync_val_compare_and_swap", .kind = DECLBUILTIN, .u.builtin = BUILTINSYNCVALCAS},
    {.name = "__sync_lock_test_and_set", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICEXCHANGE},
    {.name = "__sync_lock_release", .kind = DECLBUILTIN, .u.builtin = BUILTINSYNCRELEASE},
    {.name = "__builtin_prefetch", .kind = DECLBUILTIN, .u.builtin = BUILTINPREFETCH},
    {.name = "__builtin_object_size", .kind = DECLBUILTIN, .u.builtin = BUILTINOBJECTSIZE},
    {.name = "__builtin_dynamic_object_size", .kind = DECLBUILTIN, .u.builtin = BUILTINOBJECTSIZE},
    {.name = "__builtin_assume_aligned", .kind = DECLBUILTIN, .u.builtin = BUILTINASSUMEALIGNED},
    {.name = "__builtin_trap", .kind = DECLBUILTIN, .u.builtin = BUILTINTRAP},
    {.name = "__builtin_isnan", .kind = DECLBUILTIN, .u.builtin = BUILTINISNAN},
    {.name = "__builtin_isinf", .kind = DECLBUILTIN, .u.builtin = BUILTINISINF},
    {.name = "__builtin_isfinite", .kind = DECLBUILTIN, .u.builtin = BUILTINISFINITE},
    {.name = "__builtin_isnormal", .kind = DECLBUILTIN, .u.builtin = BUILTINISNORMAL},
    {.name = "__builtin_isinf_sign", .kind = DECLBUILTIN, .u.builtin = BUILTINISINFSIGN},
    {.name = "__builtin_fpclassify", .kind = DECLBUILTIN, .u.builtin = BUILTINFPCLASSIFY},
    {.name = "__builtin_classify_type", .kind = DECLBUILTIN, .u.builtin = BUILTINCLASSIFYTYPE},
    {.name = "__builtin_signbit", .kind = DECLBUILTIN, .u.builtin = BUILTINSIGNBIT},
    {.name      = "__builtin_signbitf",
     .kind      = DECLBUILTIN,
     .type      = &typefloat,
     .u.builtin = BUILTINSIGNBIT},
    {.name      = "__builtin_signbitl",
     .kind      = DECLBUILTIN,
     .type      = &typeldouble,
     .u.builtin = BUILTINSIGNBIT},
    {.name = "__builtin_shuffle", .kind = DECLBUILTIN, .u.builtin = BUILTINSHUFFLE},
    {.name = "__builtin___clear_cache", .kind = DECLBUILTIN, .u.builtin = BUILTINCLEARCACHE},
    {.name = "__builtin_isunordered", .kind = DECLBUILTIN, .u.builtin = BUILTINISUNORDERED},
    {.name = "__builtin_isgreater", .kind = DECLBUILTIN, .u.builtin = BUILTINISGREATER},
    {.name = "__builtin_isgreaterequal", .kind = DECLBUILTIN, .u.builtin = BUILTINISGREATEREQUAL},
    {.name = "__builtin_isless", .kind = DECLBUILTIN, .u.builtin = BUILTINISLESS},
    {.name = "__builtin_islessequal", .kind = DECLBUILTIN, .u.builtin = BUILTINISLESSEQUAL},
    {.name = "__builtin_islessgreater", .kind = DECLBUILTIN, .u.builtin = BUILTINISLESSGREATER},
    {.name = "__builtin_inf", .kind = DECLBUILTIN, .type = &typedouble, .u.builtin = BUILTININF},
    {.name = "__builtin_infl", .kind = DECLBUILTIN, .type = &typeldouble, .u.builtin = BUILTININF},
    {.name = "__builtin_huge_val", .kind = DECLBUILTIN, .type = &typedouble, .u.builtin = BUILTININF
    },
    {.name = "__builtin_huge_valf", .kind = DECLBUILTIN, .type = &typefloat, .u.builtin = BUILTININF
    },
    {.name      = "__builtin_huge_vall",
     .kind      = DECLBUILTIN,
     .type      = &typeldouble,
     .u.builtin = BUILTININF},
    {.name = "__builtin_nan", .kind = DECLBUILTIN, .type = &typedouble, .u.builtin = BUILTINNAN},
    {.name = "__builtin_nanl", .kind = DECLBUILTIN, .type = &typeldouble, .u.builtin = BUILTINNAN},
    {.name = "__builtin_infq", .kind = DECLBUILTIN, .type = &typefloat128, .u.builtin = BUILTININF},
    {.name      = "__builtin_huge_valq",
     .kind      = DECLBUILTIN,
     .type      = &typefloat128,
     .u.builtin = BUILTININF},
    {.name = "__builtin_nanq", .kind = DECLBUILTIN, .type = &typefloat128, .u.builtin = BUILTINNAN},
    {.name      = "__builtin_nansq",
     .kind      = DECLBUILTIN,
     .type      = &typefloat128,
     .u.builtin = BUILTINNANSQ},
    {.name      = "__builtin_fabsq",
     .kind      = DECLBUILTIN,
     .type      = &typefloat128,
     .u.builtin = BUILTINFABSQ},
    {.name      = "__builtin_copysignq",
     .kind      = DECLBUILTIN,
     .type      = &typefloat128,
     .u.builtin = BUILTINCOPYSIGNQ},
    {.name = "__builtin_addcb", .kind = DECLBUILTIN, .type = &typeuchar, .u.builtin = BUILTINADDC},
    {.name = "__builtin_addcs", .kind = DECLBUILTIN, .type = &typeushort, .u.builtin = BUILTINADDC},
    {.name = "__builtin_addc", .kind = DECLBUILTIN, .type = &typeuint, .u.builtin = BUILTINADDC},
    {.name = "__builtin_addcl", .kind = DECLBUILTIN, .type = &typeulong, .u.builtin = BUILTINADDC},
    {.name = "__builtin_addcll", .kind = DECLBUILTIN, .type = &typeullong, .u.builtin = BUILTINADDC
    },
    {.name = "__builtin_subcb", .kind = DECLBUILTIN, .type = &typeuchar, .u.builtin = BUILTINSUBC},
    {.name = "__builtin_subcs", .kind = DECLBUILTIN, .type = &typeushort, .u.builtin = BUILTINSUBC},
    {.name = "__builtin_subc", .kind = DECLBUILTIN, .type = &typeuint, .u.builtin = BUILTINSUBC},
    {.name = "__builtin_subcl", .kind = DECLBUILTIN, .type = &typeulong, .u.builtin = BUILTINSUBC},
    {.name = "__builtin_subcll", .kind = DECLBUILTIN, .type = &typeullong, .u.builtin = BUILTINSUBC
    },
    {.name = "__builtin_add_overflow", .kind = DECLBUILTIN, .u.builtin = BUILTINADDOVERFLOW},
    {.name = "__builtin_add_overflow_p", .kind = DECLBUILTIN, .u.builtin = BUILTINADDOVERFLOWP},
    {.name = "__builtin_sub_overflow", .kind = DECLBUILTIN, .u.builtin = BUILTINSUBOVERFLOW},
    {.name = "__builtin_sub_overflow_p", .kind = DECLBUILTIN, .u.builtin = BUILTINSUBOVERFLOWP},
    {.name = "__builtin_mul_overflow", .kind = DECLBUILTIN, .u.builtin = BUILTINMULOVERFLOW},
    {.name = "__builtin_mul_overflow_p", .kind = DECLBUILTIN, .u.builtin = BUILTINMULOVERFLOWP},
    {.name      = "__builtin_sadd_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeint,
     .u.builtin = BUILTINADDOVERFLOW},
    {.name      = "__builtin_saddl_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typelong,
     .u.builtin = BUILTINADDOVERFLOW},
    {.name      = "__builtin_saddll_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typellong,
     .u.builtin = BUILTINADDOVERFLOW},
    {.name      = "__builtin_uadd_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeuint,
     .u.builtin = BUILTINADDOVERFLOW},
    {.name      = "__builtin_uaddl_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeulong,
     .u.builtin = BUILTINADDOVERFLOW},
    {.name      = "__builtin_uaddll_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeullong,
     .u.builtin = BUILTINADDOVERFLOW},
    {.name      = "__builtin_ssub_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeint,
     .u.builtin = BUILTINSUBOVERFLOW},
    {.name      = "__builtin_ssubl_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typelong,
     .u.builtin = BUILTINSUBOVERFLOW},
    {.name      = "__builtin_ssubll_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typellong,
     .u.builtin = BUILTINSUBOVERFLOW},
    {.name      = "__builtin_usub_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeuint,
     .u.builtin = BUILTINSUBOVERFLOW},
    {.name      = "__builtin_usubl_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeulong,
     .u.builtin = BUILTINSUBOVERFLOW},
    {.name      = "__builtin_usubll_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeullong,
     .u.builtin = BUILTINSUBOVERFLOW},
    {.name      = "__builtin_smul_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeint,
     .u.builtin = BUILTINMULOVERFLOW},
    {.name      = "__builtin_smull_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typelong,
     .u.builtin = BUILTINMULOVERFLOW},
    {.name      = "__builtin_smulll_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typellong,
     .u.builtin = BUILTINMULOVERFLOW},
    {.name      = "__builtin_umul_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeuint,
     .u.builtin = BUILTINMULOVERFLOW},
    {.name      = "__builtin_umull_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeulong,
     .u.builtin = BUILTINMULOVERFLOW},
    {.name      = "__builtin_umulll_overflow",
     .kind      = DECLBUILTIN,
     .type      = &typeullong,
     .u.builtin = BUILTINMULOVERFLOW},
    {.name = "__builtin_clz", .kind = DECLBUILTIN, .type = &typeuint, .u.builtin = BUILTINCLZ},
    {.name = "__builtin_clzl", .kind = DECLBUILTIN, .type = &typeulong, .u.builtin = BUILTINCLZ},
    {.name = "__builtin_clzll", .kind = DECLBUILTIN, .type = &typeullong, .u.builtin = BUILTINCLZ},
    {.name = "__builtin_ctz", .kind = DECLBUILTIN, .type = &typeuint, .u.builtin = BUILTINCTZ},
    {.name = "__builtin_ctzl", .kind = DECLBUILTIN, .type = &typeulong, .u.builtin = BUILTINCTZ},
    {.name = "__builtin_ctzll", .kind = DECLBUILTIN, .type = &typeullong, .u.builtin = BUILTINCTZ},
    {.name = "__builtin_ffs", .kind = DECLBUILTIN, .type = &typeint, .u.builtin = BUILTINFFS},
    {.name = "__builtin_ffsl", .kind = DECLBUILTIN, .type = &typelong, .u.builtin = BUILTINFFS},
    {.name = "__builtin_ffsll", .kind = DECLBUILTIN, .type = &typellong, .u.builtin = BUILTINFFS},
    {.name = "__builtin_clrsb", .kind = DECLBUILTIN, .type = &typeint, .u.builtin = BUILTINCLRSB},
    {.name = "__builtin_clrsbl", .kind = DECLBUILTIN, .type = &typelong, .u.builtin = BUILTINCLRSB},
    {.name = "__builtin_clrsbll", .kind = DECLBUILTIN, .type = &typellong, .u.builtin = BUILTINCLRSB
    },
    {.name      = "__builtin_popcount",
     .kind      = DECLBUILTIN,
     .type      = &typeuint,
     .u.builtin = BUILTINPOPCOUNT},
    {.name      = "__builtin_popcountl",
     .kind      = DECLBUILTIN,
     .type      = &typeulong,
     .u.builtin = BUILTINPOPCOUNT},
    {.name      = "__builtin_popcountll",
     .kind      = DECLBUILTIN,
     .type      = &typeullong,
     .u.builtin = BUILTINPOPCOUNT},
    {.name = "__builtin_parity", .kind = DECLBUILTIN, .type = &typeuint, .u.builtin = BUILTINPARITY
    },
    {.name      = "__builtin_parityl",
     .kind      = DECLBUILTIN,
     .type      = &typeulong,
     .u.builtin = BUILTINPARITY},
    {.name      = "__builtin_parityll",
     .kind      = DECLBUILTIN,
     .type      = &typeullong,
     .u.builtin = BUILTINPARITY},
    {.name      = "__builtin_bswap16",
     .kind      = DECLBUILTIN,
     .type      = &typeushort,
     .u.builtin = BUILTINBSWAP},
    {.name = "__builtin_bswap32", .kind = DECLBUILTIN, .type = &typeuint, .u.builtin = BUILTINBSWAP
    },
    {.name      = "__builtin_bswap64",
     .kind      = DECLBUILTIN,
     .type      = &typeullong,
     .u.builtin = BUILTINBSWAP},
    {.name = "__atomic_load_n", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICLOAD},
    {.name = "__atomic_store_n", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICSTORE},
    {.name = "__atomic_exchange_n", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICEXCHANGE},
    {.name      = "__atomic_compare_exchange_n",
     .kind      = DECLBUILTIN,
     .u.builtin = BUILTINATOMICCOMPAREEXCHANGE},
    {.name = "__atomic_fetch_add", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHADD},
    {.name = "__atomic_fetch_sub", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHSUB},
    {.name = "__atomic_fetch_and", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHAND},
    {.name = "__atomic_fetch_or", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHOR},
    {.name = "__atomic_fetch_xor", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICFETCHXOR},
    {.name = "__atomic_add_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICADDFETCH},
    {.name = "__atomic_sub_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICSUBFETCH},
    {.name = "__atomic_and_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICANDFETCH},
    {.name = "__atomic_or_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICORFETCH},
    {.name = "__atomic_xor_fetch", .kind = DECLBUILTIN, .u.builtin = BUILTINATOMICXORFETCH},
};

/* the functions of the library that have a __builtin_ name, with what they
 * return and take: v void, p pointer, s string, i int, l long, x long long,
 * n size_t, d double, f float, e long double and . for more. P and S point at
 * what is const */
struct libfunc {
  const char *name, *type;
};

static const struct libfunc library[] = {
    {"abort", "v:"},      {"abs", "i:i"},         {"calloc", "p:nn"},   {"exit", "v:i"},
    {"free", "v:p"},      {"labs", "l:l"},        {"llabs", "x:x"},     {"malloc", "p:n"},
    {"memchr", "p:Pin"},  {"memcmp", "i:PPn"},    {"memcpy", "p:pPn"},  {"memmove", "p:pPn"},
    {"memset", "p:pin"},  {"printf", "i:S."},     {"putchar", "i:i"},   {"puts", "i:S"},
    {"realloc", "p:pn"},  {"snprintf", "i:snS."}, {"sprintf", "i:sS."}, {"stpcpy", "s:sS"},
    {"strcat", "s:sS"},   {"strchr", "s:Si"},     {"strcmp", "i:SS"},   {"strcpy", "s:sS"},
    {"strcspn", "n:SS"},  {"strdup", "s:S"},      {"strlen", "n:S"},    {"strncat", "s:sSn"},
    {"strncmp", "i:SSn"}, {"strncpy", "s:sSn"},   {"strndup", "s:Sn"},  {"strnlen", "n:Sn"},
    {"strpbrk", "s:SS"},  {"strrchr", "s:Si"},    {"strspn", "n:SS"},   {"strstr", "s:SS"},
};

/* those of math.h that also come as float and long double, with f or l after
 * the name: each is written once, for double */
static const struct libfunc mathlib[] = {
    {"acos", "d:d"},       {"asin", "d:d"},   {"atan", "d:d"},      {"atan2", "d:dd"},
    {"cbrt", "d:d"},       {"ceil", "d:d"},   {"copysign", "d:dd"}, {"cos", "d:d"},
    {"cosh", "d:d"},       {"exp", "d:d"},    {"exp2", "d:d"},      {"expm1", "d:d"},
    {"fabs", "d:d"},       {"floor", "d:d"},  {"fma", "d:ddd"},     {"fmax", "d:dd"},
    {"fmin", "d:dd"},      {"fmod", "d:dd"},  {"hypot", "d:dd"},    {"ilogb", "i:d"},
    {"ldexp", "d:di"},     {"llrint", "x:d"}, {"llround", "x:d"},   {"log", "d:d"},
    {"log10", "d:d"},      {"log1p", "d:d"},  {"log2", "d:d"},      {"logb", "d:d"},
    {"lrint", "l:d"},      {"lround", "l:d"}, {"nearbyint", "d:d"}, {"pow", "d:dd"},
    {"remainder", "d:dd"}, {"rint", "d:d"},   {"round", "d:d"},     {"roundeven", "d:d"},
    {"scalbn", "d:di"},    {"sin", "d:d"},    {"sinh", "d:d"},      {"sqrt", "d:d"},
    {"tan", "d:d"},        {"tanh", "d:d"},   {"trunc", "d:d"},
};

/* the entry of name, the part after __builtin_. *real is set to the letter that
 * stands where its double does, and i counts library first and mathlib after */
static bool
libfind(const char *name, size_t *i, const struct libfunc **f, char *real)
{
  size_t j, n = strlen(name);

  *real = 'd';
  for (j = 0; j < countof(library); ++j) {
    if (strcmp(library[j].name, name) == 0) {
      *i = j;
      *f = &library[j];
      return true;
    }
  }
  for (j = 0; j < countof(mathlib); ++j) {
    if (strcmp(mathlib[j].name, name) == 0) {
      *i = countof(library) + 3 * j;
      *f = &mathlib[j];
      return true;
    }
  }
  if (n == 0 || (name[n - 1] != 'f' && name[n - 1] != 'l'))
    return false;
  for (j = 0; j < countof(mathlib); ++j) {
    if (strncmp(mathlib[j].name, name, n - 1) == 0 && !mathlib[j].name[n - 1]) {
      *real = name[n - 1] == 'f' ? 'f' : 'e';
      *i    = countof(library) + 3 * j + (*real == 'f' ? 1 : 2);
      *f    = &mathlib[j];
      return true;
    }
  }
  return false;
}

static struct type *
libtype(char c)
{
  switch (c) {
    case 'p':
      return mkpointertype(&typevoid, QUALNONE);
    case 's':
      return mkpointertype(&typechar, QUALNONE);
    case 'P':
      return mkpointertype(&typevoid, QUALCONST);
    case 'S':
      return mkpointertype(&typechar, QUALCONST);
    case 'i':
      return &typeint;
    case 'l':
      return &typelong;
    case 'x':
      return &typellong;
    case 'n':
      return typesize;
    case 'd':
      return &typedouble;
    case 'f':
      return &typefloat;
    case 'e':
      return &typeldouble;
  }
  return &typevoid;
}

struct decl *
libbuiltin(const char *name)
{
  static struct decl   *made[countof(library) + 3 * countof(mathlib)];
  const struct libfunc *f;
  struct type          *t;
  struct decl          *d, *p, **end;
  const char           *s;
  size_t                i;
  char                  real;

  if (strncmp(name, "__builtin_", 10) != 0 || !libfind(name + 10, &i, &f, &real))
    return NULL;
  /* the program's own declaration of it wins */
  d = scopegetdecl(&filescope, name + 10, false);
  if (d && d->kind == DECLFUNC)
    return d;
  if (made[i])
    return made[i];
  s       = f->type;
  t       = mktype(TYPEFUNC, 0);
  t->base = libtype(*s == 'd' ? real : *s);
  end     = &t->u.func.params;
  for (s += 2; *s; ++s) {
    if (*s == '.') {
      t->u.func.isvararg = true;
      break;
    }
    p    = mkdecl(NULL, DECLOBJECT, libtype(*s == 'd' ? real : *s), QUALNONE, LINKNONE);
    *end = p;
    end  = &p->next;
    ++t->u.func.nparam;
  }
  /* the name outlives the source it was read from */
  made[i] =
      mkdecl(strcpy(xmalloc(strlen(name + 10) + 1), name + 10), DECLFUNC, t, QUALNONE, LINKEXTERN);
  made[i]->value = mkglobal(made[i]);
  return made[i];
}

bool
builtinknown(const char *name)
{
  const struct libfunc *f;
  size_t                i;
  char                  real;

  for (i = 0; i < countof(builtins); ++i) {
    if (strcmp(builtins[i].name, name) == 0)
      return true;
  }
  return strncmp(name, "__builtin_", 10) == 0 && libfind(name + 10, &i, &f, &real);
}

void
scopeinit(void)
{
  static struct decl valist;
  struct decl       *d;

  for (d = builtins; d < builtins + countof(builtins); ++d)
    scopeputdecl(&filescope, d);
  static struct decl int128[2] = {
      {.name = "__int128_t", .kind = DECLTYPE, .type = &typeint128},
      {.name = "__uint128_t", .kind = DECLTYPE, .type = &typeuint128},
  };

  /* a 32 bit target has no integer of 128 bits */
  if (!targ->ilp32)
    for (d = int128; d < int128 + countof(int128); ++d)
      scopeputdecl(&filescope, d);
  valist.name = "__builtin_va_list";
  valist.kind = DECLTYPE;
  valist.type = targ->typevalist;
  scopeputdecl(&filescope, &valist);
}

struct scope *
mkscope(struct scope *parent)
{
  struct scope *s;

  s                = xmalloc(sizeof(*s));
  s->decls.len     = 0;
  s->tags.len      = 0;
  s->breaklabel    = parent->breaklabel;
  s->continuelabel = parent->continuelabel;
  s->switchcases   = parent->switchcases;
  s->func          = parent->func;
  s->labels        = NULL;
  s->cleanups      = parent->cleanups;
  s->breakclean    = parent->breakclean;
  s->continueclean = parent->continueclean;
  s->parent        = parent;

  return s;
}

struct scope *
delscope(struct scope *s)
{
  struct scope *parent = s->parent;

  if (s->decls.len)
    mapfree(&s->decls, NULL);
  if (s->tags.len)
    mapfree(&s->tags, NULL);
  free(s);

  return parent;
}

struct decl *
scopegetdecl(struct scope *s, const char *name, bool recurse)
{
  struct decl  *d;
  struct mapkey k;

  mapkey(&k, name, strlen(name));
  do {
    d = s->decls.len ? mapget(&s->decls, &k, NULL) : NULL;
    s = s->parent;
  } while (!d && s && recurse);

  return d;
}

struct type *
scopegettag(struct scope *s, const char *name, bool recurse)
{
  struct type  *t;
  struct mapkey k;

  mapkey(&k, name, strlen(name));
  do {
    t = s->tags.len ? mapget(&s->tags, &k, NULL) : NULL;
    s = s->parent;
  } while (!t && s && recurse);

  return t;
}

/* a declaration found by a name that is not its own */
void
scopeputname(struct scope *s, const char *name, struct decl *d)
{
  struct mapkey k;
  size_t        i;

  if (!s->decls.len)
    mapinit(&s->decls, 32);
  mapkey(&k, name, strlen(name));
  mapput(&s->decls, &k, &i);
  s->decls.vals[i].p = d;
}

void
scopeputdecl(struct scope *s, struct decl *d)
{
  scopeputname(s, d->name, d);
}

void
scopeputtag(struct scope *s, const char *name, struct type *t)
{
  struct mapkey k;
  size_t        i;

  if (!s->tags.len)
    mapinit(&s->tags, 32);
  mapkey(&k, name, strlen(name));
  mapput(&s->tags, &k, &i);
  s->tags.vals[i].p = t;
}
