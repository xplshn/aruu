/* xops.h: the shapes the x86 intrinsics are built on */
#ifndef _XOPS_H
#define _XOPS_H

#define __intrin static __inline__ __attribute__((__always_inline__, __unused__))

/* cc takes no xmm operand in asm, so each goes through memory. a is the destination of insn */
#define __X2(insn, r, a, b)                                                                        \
  __asm__("movdqu %1, %%xmm0\n\tmovdqu %2, %%xmm1\n\t" insn " %%xmm1, %%xmm0\n\t"                  \
          "movdqu %%xmm0, %0"                                                                      \
          : "=m"(r)                                                                                \
          : "m"(a), "m"(b)                                                                         \
          : "xmm0", "xmm1")
#define __X1(insn, r, a)                                                                           \
  __asm__("movdqu %1, %%xmm0\n\t" insn " %%xmm0, %%xmm0\n\tmovdqu %%xmm0, %0"                      \
          : "=m"(r)                                                                                \
          : "m"(a)                                                                                 \
          : "xmm0")

#define __BINARY(name, type, insn)                                                                 \
  __intrin type name(type __a, type __b)                                                           \
  {                                                                                                \
    type __r;                                                                                      \
    __X2(insn, __r, __a, __b);                                                                     \
    return __r;                                                                                    \
  }
#define __UNARY(name, to, from, insn)                                                              \
  __intrin to name(from __a)                                                                       \
  {                                                                                                \
    to __r;                                                                                        \
    __X1(insn, __r, __a);                                                                          \
    return __r;                                                                                    \
  }
/* the count is a number in the instruction, so these are macros and not functions */
#define __IMM2(insn, type, a, b, imm)                                                              \
  __extension__({                                                                                  \
    type __x = (a), __y = (b), __r;                                                                \
    __asm__("movdqu %1, %%xmm0\n\tmovdqu %2, %%xmm1\n\t" insn " %3, %%xmm1, %%xmm0\n\t"            \
            "movdqu %%xmm0, %0"                                                                    \
            : "=m"(__r)                                                                            \
            : "m"(__x), "m"(__y), "i"(imm)                                                         \
            : "xmm0", "xmm1");                                                                     \
    __r;                                                                                           \
  })
/* the lowest element as the instruction makes it, the rest from a */
#define __SWAPPED_SS(name, type, insn)                                                             \
  __intrin type name(type __a, type __b)                                                           \
  {                                                                                                \
    type __r;                                                                                      \
    __X2(insn, __r, __b, __a);                                                                     \
    __a[0] = __r[0];                                                                               \
    return __a;                                                                                    \
  }

#endif
