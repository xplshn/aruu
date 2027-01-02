#include <stddef.h>
#include <time.h>

#include "config.h"
#include "util.h"
#include "wexec.h"
#include "noreturn.h"

typedef struct target Target;

enum {
  NOEXPORT,
  EXPORT,
};

enum {
  UNDEF,
  ENVIRON,
  CMDLINE,
  INTERNAL,
  MAKEFILE,
  MAKEFLAGS,
};

struct loc {
  char *fname;
  int   lineno;
};

struct action {
  char      *line;
  struct loc loc;
};

#if FEATURE_MAKE_GMAKE
// a "target: NAME = value" line, in force while the target and what it needs are made
struct tvar {
  char *name, *value;
  int   op;
  // what it hid, while in force
  char *saved;
  int   where;
};
#endif

struct target {
  char  *name;
  char  *target;
  char  *req;
  time_t stamp;
  int    defined;

  int             ndeps;
  struct target **deps;

  int            nactions;
  struct action *actions;

  struct target *next;

#if FEATURE_MAKE_GMAKE
  int          nvars;
  struct tvar *vars;
#endif
};

void dumprules(void);
void dumpmacros(void);

char         *expandstring(char *, Target *, struct loc *);
void          addtarget(char *, int);
void          inject(char *);
int           build(char *);
int           hash(char *);
int           parse(char *);
void          debug(char *, ...);
noreturn void error(char *, ...);
void          warning(char *, ...);
void          adddep(char *, char *);
void          addrule(char *, struct action *, int);
void          freeloc(struct loc *);
#if FEATURE_MAKE_GMAKE
Target *gettarget(char *);
void    pushvars(Target *);
void    popvars(Target *);
#endif

char *getmacro(char *);
void  setmacro(char *, char *, int, int);

/* system depdendant */
void   killchild(void);
time_t stamp(char *);
int    launch(char *, int);
int    putenv(char *);
void   exportvar(char *, char *);
int    is_dir(char *);

/* main.c */
extern int kflag, dflag, nflag, iflag, sflag;
extern int eflag, pflag, tflag, qflag;
extern int exitstatus;

#ifdef SIGABRT
extern volatile sig_atomic_t stop;
#endif

/* defaults.c */
extern char defaults[];

/* what both bmake and gmake do and POSIX does not say: either gate lets it in */
#define MAKE_SHARED (FEATURE_MAKE_BMAKE || FEATURE_MAKE_GMAKE)
