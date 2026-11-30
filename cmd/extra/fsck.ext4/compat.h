/* aruu replacements for NetBSD userspace interfaces. */
#include "util.h"

#include <dirent.h>
#include <stdint.h>
#include <sys/param.h>
#include <sys/stat.h>

#define daddr_t int64_t
#define IFMT    S_IFMT
#define IFIFO   S_IFIFO
#define IFCHR   S_IFCHR
#define IFDIR   S_IFDIR
#define IFBLK   S_IFBLK
#define IFREG   S_IFREG
#define IFLNK   S_IFLNK
#define IFSOCK  S_IFSOCK

#ifndef __RCSID
#define __RCSID(s) typedef char rcsid[sizeof(s)]
#endif
#ifndef __KERNEL_RCSID
#define __KERNEL_RCSID(n, s) __RCSID(s)
#endif
#ifndef __dead
#define __dead __attribute__((__noreturn__))
#endif
#ifndef __unused
#define __unused __attribute__((__unused__))
#endif
#ifndef __printflike
#define __printflike(f, a) __attribute__((__format__(__printf__, f, a)))
#endif
#ifndef __UNCONST
#define __UNCONST(p) ((void *)(uintptr_t)(const void *)(p))
#endif

#define getprogname() argv0

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define fsck_little_endian 1
#else
#define bswap16 __builtin_bswap16
#define bswap32 __builtin_bswap32
#define bswap64 __builtin_bswap64
#endif

#ifndef __COPYRIGHT
#define __COPYRIGHT(s) typedef char upstream_copyright[sizeof(s)]
#endif
#ifndef roundup2
#define roundup2(x, y) (((x) + (y) - 1) & ~((y) - 1))
#endif
#ifndef btodb
#define btodb(bytes) ((bytes) / DEV_BSIZE)
#endif
#define UFS_DIRBLKSIZ 512
