/* see LICENSE file for copyright and license details */
#ifndef UTIL_H
#define UTIL_H

#include <sys/types.h>

#include <regex.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "arg.h"
#include "compat.h"
#include "sysinfo.h"
#include "noreturn.h"

#define UTF8_POINT(c) (((c) & 0xc0) != 0x80)

#undef MIN
#define MIN(x, y) ((x) < (y) ? (x) : (y))
#undef MAX
#define MAX(x, y) ((x) > (y) ? (x) : (y))
#undef LIMIT
#define LIMIT(x, a, b) (x) = (x)<(a) ? (a) : (x)>(b) ? (b) : (x)

#define LEN(x) (sizeof(x) / sizeof *(x))

extern char *argv0;

void *ecalloc(size_t, size_t);
void *emalloc(size_t);
void *erealloc(void *, size_t);
#undef reallocarray
void *reallocarray(void *, size_t, size_t);
void *ereallocarray(void *, size_t, size_t);
/* an array grown from oldn to n members, the new ones zeroed */
void *erecallocarray(void *, size_t, size_t, size_t);
int   termcolumns(int);
int   termrows(int);
char *estrdup(const char *);
char *estrndup(const char *, size_t);
void *encalloc(int, size_t, size_t);
void *enmalloc(int, size_t);
void *enrealloc(int, void *, size_t);
void *enreallocarray(int, void *, size_t, size_t);
char *enstrdup(int, const char *);
char *enstrndup(int, const char *, size_t);

void enfshut(int, FILE *, const char *);
void efshut(FILE *, const char *);
int  fshut(FILE *, const char *);

noreturn void enprintf(int, const char *, ...);
noreturn void eprintf(const char *, ...);
void          weprintf(const char *, ...);
void          xvprintf(const char *, va_list);

int confirm(const char *, ...);

double estrtod(const char *);

#undef strcasestr
#define strcasestr xstrcasestr
char *strcasestr(const char *, const char *);

#undef strlcat
#define strlcat xstrlcat
size_t strlcat(char *, const char *, size_t);
size_t estrlcat(char *, const char *, size_t);
#undef strlcpy
#define strlcpy xstrlcpy
size_t strlcpy(char *, const char *, size_t);
size_t estrlcpy(char *, const char *, size_t);

#undef strsep
#define strsep xstrsep
char *strsep(char **, const char *);

void strnsubst(char **, const char *, const char *, size_t);

/* regex */
int enregcomp(int, regex_t *, const char *, int);
int eregcomp(regex_t *, const char *, int);

/* io */
ssize_t writeall(int, const void *, size_t);
int     copyall(int, int);
int     concat(int, const char *, int, const char *);

/* misc */
void   enmasse(int, char **, int (*)(const char *, const char *, int));
void   fnck(const char *, const char *, int (*)(const char *, const char *, int), int);
mode_t getumask(void);
int    hexval(int);
char  *humansize(off_t);
mode_t parsemode(const char *, mode_t, mode_t);
off_t  parseoffset(const char *);
void   putword(FILE *, const char *);
#undef strtonum
#define strtonum xstrtonum
long long strtonum(const char *, long long, long long, const char **);
long long enstrtonum(int, const char *, long long, long long);
long long estrtonum(const char *, long long, long long);
size_t    unescape(char *);
int       mkdirp(const char *, mode_t, mode_t);
int       fill_random(void *, size_t);
#undef memmem
#define memmem xmemmem
void *memmem(const void *, size_t, const void *, size_t);

/* ubase functions */
char         *agetcwd(void);
void          apathmax(char **, long *);
long          estrtol(const char *, int);
unsigned long estrtoul(const char *, int);
#undef explicit_bzero
void        explicit_bzero(void *, size_t);
void        recurse_dir(const char *, void (*)(const char *));
void        devtotty(int, int *, int *);
int         ttytostr(int, int, char *, size_t);
const char *ttyconsole(void);
const char *ttyconsterm(void);
/* every earlier session loses the line named. 0, or -1 with errno */
int ttyhangup(const char *);
/* the terminal on fd becomes the one of the session, from another session when steal is 1 */
int takectty(int, int);

/* getopt starts over on a new argument list, the way each system's libc
 * is told to: a getopt_<os>.c per system */
void getopt_reset(void);

#if FEATURE_NOEXEC || FEATURE_NOFORK
#include "wexec.h"
#define exit(code)  wexec_exit(code)
#define _exit(code) wexec_exit(code)
#endif

#endif
