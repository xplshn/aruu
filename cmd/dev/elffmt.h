/* the numbers of the elf format that the assembler, linker and archiver use.
 * <elf.h> is not on every system they are built on */

#ifndef ARUU_DEV_ELFFMT_H
#define ARUU_DEV_ELFFMT_H

#define ELFCLASS32       1
#define ELFCLASS64       2
#define ELFDATA2LSB      1
#define EV_CURRENT       1
#define ELFOSABI_NONE    0
#define ELFOSABI_GNU     3
#define ELFOSABI_FREEBSD 9

#define ET_REL  1
#define ET_EXEC 2
#define ET_DYN  3

#define EM_386     3
#define EM_ARM     40
#define EM_X86_64  62
#define EM_AARCH64 183
#define EM_RISCV   243

#define SHT_NULL          0
#define SHT_PROGBITS      1
#define SHT_SYMTAB        2
#define SHT_STRTAB        3
#define SHT_RELA          4
#define SHT_DYNAMIC       6
#define SHT_NOTE          7
#define SHT_NOBITS        8
#define SHT_REL           9
#define SHT_DYNSYM        11
#define SHT_INIT_ARRAY    14
#define SHT_FINI_ARRAY    15
#define SHT_PREINIT_ARRAY 16
#define SHT_GROUP         17
#define SHT_SYMTAB_SHNDX  18
#define SHT_HASH          5
#define SHT_GNU_HASH      0x6ffffff6u
#define SHT_GNU_VERDEF    0x6ffffffdu
#define SHT_GNU_VERSYM    0x6fffffffu
#define SHT_LLVM_ADDRSIG  0x6fff4c03u
#define SHT_X86_64_UNWIND 0x70000001u

#define SHF_WRITE      0x1
#define SHF_ALLOC      0x2
#define SHF_EXECINSTR  0x4
#define SHF_MERGE      0x10
#define SHF_STRINGS    0x20
#define SHF_INFO_LINK  0x40
#define SHF_LINK_ORDER 0x80
#define SHF_GROUP      0x200
#define SHF_TLS        0x400
#define SHF_EXCLUDE    0x80000000u
#define SHF_COMPRESSED 0x800

#define ELFCOMPRESS_ZLIB 1
#define SHF_GNU_RETAIN   0x200000

#define GRP_COMDAT 1

#define SHN_UNDEF     0
#define SHN_LORESERVE 0xff00
#define SHN_ABS       0xfff1
#define SHN_COMMON    0xfff2
#define SHN_XINDEX    0xffff

#define STB_LOCAL      0
#define STB_GLOBAL     1
#define STB_WEAK       2
#define STB_GNU_UNIQUE 10

#define STT_NOTYPE    0
#define STT_OBJECT    1
#define STT_FUNC      2
#define STT_SECTION   3
#define STT_FILE      4
#define STT_COMMON    5
#define STT_TLS       6
#define STT_GNU_IFUNC 10

#define STV_DEFAULT   0
#define STV_INTERNAL  1
#define STV_HIDDEN    2
#define STV_PROTECTED 3

#define PT_LOAD      1
#define PT_DYNAMIC   2
#define PT_INTERP    3
#define PT_NOTE      4
#define PT_PHDR      6
#define PT_TLS       7
#define PT_GNU_STACK 0x6474e551
#define PT_GNU_RELRO 0x6474e552

#define DT_NULL            0
#define DT_NEEDED          1
#define DT_INIT            12
#define DT_FINI            13
#define DT_DEBUG           21
#define DT_RUNPATH         29
#define DT_INIT_ARRAY      25
#define DT_FINI_ARRAY      26
#define DT_INIT_ARRAYSZ    27
#define DT_FINI_ARRAYSZ    28
#define DT_PREINIT_ARRAY   32
#define DT_PREINIT_ARRAYSZ 33
#define DT_HASH            4
#define DT_STRTAB          5
#define DT_SYMTAB          6
#define DT_RELA            7
#define DT_RELASZ          8
#define DT_RELAENT         9
#define DT_STRSZ           10
#define DT_SYMENT          11
#define DT_SONAME          14
#define DT_REL             17
#define DT_RELSZ           18
#define DT_RELENT          19
#define DT_FLAGS           30
#define DT_GNU_HASH        0x6ffffef5
#define DT_VERSYM          0x6ffffff0
#define DT_FLAGS_1         0x6ffffffb
#define DF_1_PIE           0x08000000
#define DT_VERDEF          0x6ffffffc
#define DT_VERDEFNUM       0x6ffffffd
#define DF_SYMBOLIC        2
#define DF_STATIC_TLS      0x10

#define PF_X 1
#define PF_W 2
#define PF_R 4

#endif
