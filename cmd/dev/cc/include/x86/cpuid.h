/* cpuid.h: the cpuid instruction of x86 and the names of what it tells */
#ifndef _CPUID_H
#define _CPUID_H

/* leaf 1, ecx */
#define bit_SSE3        0x00000001
#define bit_PCLMULQDQ   0x00000002
#define bit_PCLMUL      0x00000002
#define bit_DTES64      0x00000004
#define bit_MONITOR     0x00000008
#define bit_DSCPL       0x00000010
#define bit_VMX         0x00000020
#define bit_SMX         0x00000040
#define bit_EIST        0x00000080
#define bit_TM2         0x00000100
#define bit_SSSE3       0x00000200
#define bit_CNXTID      0x00000400
#define bit_FMA         0x00001000
#define bit_CMPXCHG16B  0x00002000
#define bit_xTPR        0x00004000
#define bit_PDCM        0x00008000
#define bit_PCID        0x00020000
#define bit_DCA         0x00040000
#define bit_SSE41       0x00080000
#define bit_SSE4_1      0x00080000
#define bit_SSE42       0x00100000
#define bit_SSE4_2      0x00100000
#define bit_x2APIC      0x00200000
#define bit_MOVBE       0x00400000
#define bit_POPCNT      0x00800000
#define bit_TSCDeadline 0x01000000
#define bit_AESNI       0x02000000
#define bit_AES         0x02000000
#define bit_XSAVE       0x04000000
#define bit_OSXSAVE     0x08000000
#define bit_AVX         0x10000000
#define bit_F16C        0x20000000
#define bit_RDRND       0x40000000

/* leaf 1, edx */
#define bit_FPU       0x00000001
#define bit_VME       0x00000002
#define bit_DE        0x00000004
#define bit_PSE       0x00000008
#define bit_TSC       0x00000010
#define bit_MSR       0x00000020
#define bit_PAE       0x00000040
#define bit_MCE       0x00000080
#define bit_CX8       0x00000100
#define bit_CMPXCHG8B 0x00000100
#define bit_APIC      0x00000200
#define bit_SEP       0x00000800
#define bit_MTRR      0x00001000
#define bit_PGE       0x00002000
#define bit_MCA       0x00004000
#define bit_CMOV      0x00008000
#define bit_PAT       0x00010000
#define bit_PSE36     0x00020000
#define bit_PSN       0x00040000
#define bit_CLFSH     0x00080000
#define bit_DS        0x00200000
#define bit_ACPI      0x00400000
#define bit_MMX       0x00800000
#define bit_FXSR      0x01000000
#define bit_FXSAVE    0x01000000
#define bit_SSE       0x02000000
#define bit_SSE2      0x04000000
#define bit_SS        0x08000000
#define bit_HTT       0x10000000
#define bit_TM        0x20000000
#define bit_PBE       0x80000000

/* leaf 7, ebx */
#define bit_FSGSBASE   0x00000001
#define bit_SGX        0x00000004
#define bit_BMI        0x00000008
#define bit_HLE        0x00000010
#define bit_AVX2       0x00000020
#define bit_SMEP       0x00000080
#define bit_BMI2       0x00000100
#define bit_ENH_MOVSB  0x00000200
#define bit_INVPCID    0x00000400
#define bit_RTM        0x00000800
#define bit_MPX        0x00004000
#define bit_AVX512F    0x00010000
#define bit_AVX512DQ   0x00020000
#define bit_RDSEED     0x00040000
#define bit_ADX        0x00080000
#define bit_AVX512IFMA 0x00200000
#define bit_CLFLUSHOPT 0x00800000
#define bit_CLWB       0x01000000
#define bit_AVX512PF   0x04000000
#define bit_AVX512ER   0x08000000
#define bit_AVX512CD   0x10000000
#define bit_SHA        0x20000000
#define bit_AVX512BW   0x40000000
#define bit_AVX512VL   0x80000000

/* leaf 7, ecx */
#define bit_PREFTCHWT1      0x00000001
#define bit_AVX512VBMI      0x00000002
#define bit_PKU             0x00000008
#define bit_OSPKE           0x00000010
#define bit_WAITPKG         0x00000020
#define bit_AVX512VBMI2     0x00000040
#define bit_SHSTK           0x00000080
#define bit_GFNI            0x00000100
#define bit_VAES            0x00000200
#define bit_VPCLMULQDQ      0x00000400
#define bit_AVX512VNNI      0x00000800
#define bit_AVX512BITALG    0x00001000
#define bit_AVX512VPOPCNTDQ 0x00004000
#define bit_RDPID           0x00400000
#define bit_KL              0x00800000
#define bit_CLDEMOTE        0x02000000
#define bit_MOVDIRI         0x08000000
#define bit_MOVDIR64B       0x10000000
#define bit_ENQCMD          0x20000000
#define bit_PKS             0x80000000

/* leaf 7, edx */
#define bit_AVX5124VNNIW       0x00000004
#define bit_AVX5124FMAPS       0x00000008
#define bit_UINTR              0x00000020
#define bit_AVX512VP2INTERSECT 0x00000100
#define bit_SERIALIZE          0x00004000
#define bit_TSXLDTRK           0x00010000
#define bit_PCONFIG            0x00040000
#define bit_IBT                0x00100000
#define bit_AMXBF16            0x00400000
#define bit_AVX512FP16         0x00800000
#define bit_AMXTILE            0x01000000
#define bit_AMXINT8            0x02000000

/* leaf 0x80000001, ecx */
#define bit_LAHF_LM 0x00000001
#define bit_ABM     0x00000020
#define bit_LZCNT   0x00000020
#define bit_SSE4a   0x00000040
#define bit_PRFCHW  0x00000100
#define bit_XOP     0x00000800
#define bit_LWP     0x00008000
#define bit_FMA4    0x00010000
#define bit_TBM     0x00200000
#define bit_MWAITX  0x20000000

/* leaf 0x80000001, edx */
#define bit_MMXEXT 0x00400000
#define bit_LM     0x20000000
#define bit_3DNOWP 0x40000000
#define bit_3DNOW  0x80000000

/* leaf 7 subleaf 1, eax */
#define bit_SHA512     0x00000001
#define bit_SM3        0x00000002
#define bit_SM4        0x00000004
#define bit_RAOINT     0x00000008
#define bit_AVXVNNI    0x00000010
#define bit_AVX512BF16 0x00000020
#define bit_CMPCCXADD  0x00000080
#define bit_AMXFP16    0x00200000
#define bit_HRESET     0x00400000
#define bit_AVXIFMA    0x00800000

/* leaf 7 subleaf 1, edx */
#define bit_AVXVNNIINT8  0x00000010
#define bit_AVXNECONVERT 0x00000020
#define bit_AMXCOMPLEX   0x00000100
#define bit_AVXVNNIINT16 0x00000400
#define bit_PREFETCHI    0x00004000
#define bit_USERMSR      0x00008000
#define bit_AVX10        0x00080000
#define bit_APXF         0x00200000

/* leaf 0xd subleaf 1, eax */
#define bit_XSAVEOPT 0x00000001
#define bit_XSAVEC   0x00000002
#define bit_XSAVES   0x00000008

/* leaf 0x14, ebx */
#define bit_PTWRITE 0x00000010

/* leaf 0x80000008, ebx */
#define bit_CLZERO   0x00000001
#define bit_RDPRU    0x00000010
#define bit_WBNOINVD 0x00000200

/* what leaf 0 tells of the maker, in ebx, edx and ecx */
#define signature_INTEL_ebx   0x756e6547
#define signature_INTEL_edx   0x49656e69
#define signature_INTEL_ecx   0x6c65746e
#define signature_AMD_ebx     0x68747541
#define signature_AMD_edx     0x69746e65
#define signature_AMD_ecx     0x444d4163
#define signature_CENTAUR_ebx 0x746e6543
#define signature_CENTAUR_edx 0x48727561
#define signature_CENTAUR_ecx 0x736c7561
#define signature_CYRIX_ebx   0x69727943
#define signature_CYRIX_edx   0x736e4978
#define signature_CYRIX_ecx   0x64616574
#define signature_HYGON_ebx   0x6f677948
#define signature_HYGON_edx   0x6e65476e
#define signature_HYGON_ecx   0x656e6975
#define signature_NEXGEN_ebx  0x4778654e
#define signature_NEXGEN_edx  0x72446e65
#define signature_NEXGEN_ecx  0x6e657669
#define signature_NSC_ebx     0x646f6547
#define signature_NSC_edx     0x79622065
#define signature_NSC_ecx     0x43534e20
#define signature_RISE_ebx    0x65736952
#define signature_RISE_edx    0x65736952
#define signature_RISE_ecx    0x65736952
#define signature_SIS_ebx     0x20536953
#define signature_SIS_edx     0x20536953
#define signature_SIS_ecx     0x20536953
#define signature_TM1_ebx     0x6e617254
#define signature_TM1_edx     0x74656d73
#define signature_TM1_ecx     0x55504361
#define signature_TM2_ebx     0x756e6547
#define signature_TM2_edx     0x54656e69
#define signature_TM2_ecx     0x3638784d
#define signature_UMC_ebx     0x20434d55
#define signature_UMC_edx     0x20434d55
#define signature_UMC_ecx     0x20434d55
#define signature_VIA_ebx     0x20414956
#define signature_VIA_edx     0x20414956
#define signature_VIA_ecx     0x20414956
#define signature_VORTEX_ebx  0x74726f56
#define signature_VORTEX_edx  0x36387865
#define signature_VORTEX_ecx  0x436f5320

#define __cpuid(leaf, a, b, c, d)                                                                  \
  __asm__ __volatile__("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "0"(leaf))
#define __cpuid_count(leaf, sub, a, b, c, d)                                                       \
  __asm__ __volatile__("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "0"(leaf), "2"(sub))

/* the highest leaf of the basic or the extended range, and in *sig what ebx gave with it */
static __inline unsigned int
__get_cpuid_max(unsigned int range, unsigned int *sig)
{
  unsigned int a, b, c, d;

  __cpuid(range, a, b, c, d);
  if (sig)
    *sig = b;
  return a;
}

/* these two give 0 for a leaf the processor does not have, which it would answer with another */
static __inline int
__get_cpuid_count(
    unsigned int  leaf,
    unsigned int  sub,
    unsigned int *a,
    unsigned int *b,
    unsigned int *c,
    unsigned int *d
)
{
  unsigned int max = __get_cpuid_max(leaf & 0x80000000u, 0);

  if (!max || max < leaf)
    return 0;
  __cpuid_count(leaf, sub, *a, *b, *c, *d);
  return 1;
}

static __inline int
__get_cpuid(unsigned int leaf, unsigned int *a, unsigned int *b, unsigned int *c, unsigned int *d)
{
  return __get_cpuid_count(leaf, 0, a, b, c, d);
}

#endif
