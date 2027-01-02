#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "noreturn.h"
#include "../../../shared/libccrt/quad.h"

struct func;

enum tokenkind {
#define TOKEN(t, s) t,
#include "tokens.h"
#undef TOKEN

  TPPIDENT = TALIGNAS,
  TIDENT   = TDEFINE
};

struct location {
  const char *file;
  size_t      line, col;
};

struct token {
  enum tokenkind kind;
  /* whether or not the token was preceeded by a space */
  bool space;
  /* whether or not it is the first of its line */
  bool bol;
  /* it stood right after the one before it in the body of a macro */
  bool touch;
  /* the macros that made it, which may not expand it again */
  unsigned        hide;
  struct location loc;
  char           *lit;
};

enum typequal {
  QUALNONE,

  QUALCONST    = 1 << 1,
  QUALRESTRICT = 1 << 2,
  QUALVOLATILE = 1 << 3,
  QUALATOMIC   = 1 << 4
};

enum typekind {
  TYPENONE,

  TYPEVOID,
  TYPEBOOL,
  TYPECHAR,
  TYPESHORT,
  TYPEINT,
  TYPEENUM,
  TYPELONG,
  TYPELLONG,
  TYPEFLOAT,
  TYPEDOUBLE,
  TYPELDOUBLE,
  /* ieee binary128: __float128 */
  TYPEFLOAT128,
  TYPEPOINTER,
  TYPEARRAY,
  TYPEFUNC,
  TYPESTRUCT,
  TYPEUNION,
  TYPENULLPTR,
  TYPEBITINT,
  TYPEINT128,
  TYPECOMPLEX,
  TYPEVECTOR,
};

enum typeprop {
  PROPNONE,

  PROPCHAR   = 1 << 0,
  PROPINT    = 1 << 1,
  PROPREAL   = 1 << 2,
  PROPARITH  = 1 << 3,
  PROPSCALAR = 1 << 4,
  PROPFLOAT  = 1 << 5,
  PROPVM     = 1 << 6, /* variably-modified type */
};

struct bitfield {
  short before; /* number of bits in the storage unit before the bit-field
                 */
  short after;  /* number of bits in the storage unit after the bit-field
                 */
};

struct member {
  char              *name;
  struct type       *type;
  enum typequal      qual;
  unsigned long long offset;
  struct bitfield    bits;
  struct member     *next;
};

struct type {
  enum typekind      kind;
  enum typeprop      prop;
  int                align;
  unsigned long long size;
  struct value      *value; /* used by the backend */
  struct type       *base;
  struct list        link; /* used only during construction of type */
  /* qualifiers of the base type */
  enum typequal qual;
  bool          incomplete;
  union {
    struct {
      bool issigned, iscomplex;
      int  width;
    } arith;
    struct {
      struct expr  *length;
      enum typequal ptrqual;
      struct value *size;
    } array;
    struct {
      bool isvararg;
      /* declared with empty parentheses before c23: what it takes is not said */
      bool noproto;
      /* of the convention of the other system, which is not compiled */
      bool msabi;
      /* one more than the words the attribute says go in registers, or 0 */
      unsigned char regparm;
      struct decl  *params;
      size_t        nparam;
    } func;
    struct {
      char          *tag;
      struct member *members;
      /* a parameter of this union takes what any member takes */
      bool transparent;
    } structunion;
    /* the number of elements of a vector, whose base is the element type */
    struct {
      unsigned long long lanes;
    } vec;
  } u;
};

enum declkind {
  DECLTYPE,
  DECLOBJECT,
  DECLFUNC,
  DECLCONST,
  DECLBUILTIN,
};

enum linkage {
  LINKNONE,
  LINKINTERN,
  LINKEXTERN,
};

enum storageduration {
  SDSTATIC,
  SDTHREAD,
  SDAUTO,
};

enum builtinkind {
  BUILTINALLOCA,
  BUILTINFRAMEADDRESS,
  BUILTINRETURNADDRESS,
  BUILTINEXTRACTRETURNADDRESS,
  BUILTINCOMPLEX,
  BUILTINCONSTANTP,
  BUILTINEXPECT,
  BUILTININFF,
  BUILTINNANF,
  BUILTINOFFSETOF,
  BUILTINTYPESCOMPATIBLEP,
  BUILTINUNREACHABLE,
  BUILTINVAARG,
  BUILTINVACOPY,
  BUILTINVAEND,
  BUILTINVALIST,
  BUILTINVASTART,
  /* x + y + carry and x - y - borrow of one unsigned type, which give the carry or borrow out */
  BUILTINADDC,
  BUILTINSUBC,
  BUILTINADDOVERFLOW,
  BUILTINSUBOVERFLOW,
  BUILTINMULOVERFLOW,
  BUILTINADDOVERFLOWP,
  BUILTINSUBOVERFLOWP,
  BUILTINMULOVERFLOWP,
  BUILTINCHOOSEEXPR,
  BUILTINPAUSE,
  BUILTINPMOVMSKB,
  BUILTINPREFETCH,
  BUILTINSIGNALFENCE,
  BUILTINTHREADFENCE,
  BUILTINOBJECTSIZE,
  BUILTINMEMCPY,
  BUILTINMEMSET,
  BUILTINASSUMEALIGNED,
  BUILTINTRAP,
  BUILTINISNAN,
  BUILTINISINF,
  BUILTINISFINITE,
  BUILTINSIGNBIT,
  BUILTINISNORMAL,
  BUILTINISINFSIGN,
  BUILTINFPCLASSIFY,
  BUILTINCLASSIFYTYPE,
  BUILTINSHUFFLE,
  BUILTINCLEARCACHE,
  /* the comparisons that are quiet on a nan, from BUILTINISUNORDERED to BUILTINISLESSGREATER */
  BUILTINISUNORDERED,
  BUILTINISGREATER,
  BUILTINISGREATEREQUAL,
  BUILTINISLESS,
  BUILTINISLESSEQUAL,
  BUILTINISLESSGREATER,
  BUILTININF,
  BUILTININFL,
  BUILTINNAN,
  /* of __float128, which no libm this compiler links has: a signaling nan, and the sign taken from
   * nothing or from another */
  BUILTINNANSQ,
  BUILTINFABSQ,
  BUILTINCOPYSIGNQ,
  /* bit operations, from BUILTINCLZ to BUILTINBSWAP */
  BUILTINCLZ,
  BUILTINCTZ,
  BUILTINFFS,
  BUILTINCLRSB,
  BUILTINPOPCOUNT,
  BUILTINPARITY,
  BUILTINBSWAP,
  BUILTINATOMICLOAD,
  BUILTINATOMICSTORE,
  BUILTINATOMICEXCHANGE,
  BUILTINATOMICCOMPAREEXCHANGE,
  BUILTINATOMICFETCHADD,
  BUILTINATOMICFETCHSUB,
  BUILTINATOMICFETCHAND,
  BUILTINATOMICFETCHOR,
  BUILTINATOMICFETCHXOR,
  BUILTINATOMICFETCHNAND,
  /* E1 op= E2 and ++ that no one instruction does: val is the new value made of val2, the old one
   */
  BUILTINATOMICUPDATE,
  BUILTINATOMICUPDATEPOST,
  /* the same six in the same order, which give the new value: lowered to the ones above as they are
     read */
  BUILTINATOMICADDFETCH,
  BUILTINATOMICSUBFETCH,
  BUILTINATOMICANDFETCH,
  BUILTINATOMICORFETCH,
  BUILTINATOMICXORFETCH,
  BUILTINATOMICNANDFETCH,
  /* the ones below are lowered to those above as they are read. the forms that take their values by
     pointer */
  BUILTINATOMICLOADP,
  BUILTINATOMICSTOREP,
  BUILTINATOMICEXCHANGEP,
  BUILTINATOMICCOMPAREEXCHANGEP,
  BUILTINATOMICTESTANDSET,
  BUILTINATOMICCLEAR,
  BUILTINATOMICLOCKFREE,
  /* the fetch of c11, whose step on a pointer is in objects and not in bytes */
  BUILTINC11FETCHADD,
  BUILTINC11FETCHSUB,
  BUILTINSYNCRELEASE,
  /* the two of __sync that take the old value as a value, which are lowered with the code */
  BUILTINSYNCBOOLCAS,
  BUILTINSYNCVALCAS,
};

struct decl {
  char         *name;
  enum declkind kind;
  enum linkage  linkage;
  struct type  *type;
  enum typequal qual;
  struct value *value;
  char         *asmname;
  bool          defined;
  bool          tentative;
  struct decl  *next;
  /* a register variable: asmname names the register it is in an operand of
   * inline assembly */
  bool reg;
  /* the enum attrkind of what its declarations asked of the symbol */
  unsigned attrs;
  char    *section, *alias;
  /* of a constructor or destructor, -1 for none */
  int priority;

  union {
    struct {
      /* alignment of object storage (may be stricter than
       * type requires) */
      int                  align;
      enum storageduration storage;
      /* what a const scalar of static storage was initialized with, or null */
      struct expr *fixed;
      /* declared constexpr, so that fixed is its value in a constant expression too */
      bool isconstexpr;
      /* the expressions that name it for its value or itself */
      int uses;
    } obj;
    struct {
      /* the function might have an "inline definition"
       * (C11 6.7.4p7) */
      bool inlinedefn;
      bool isnoreturn;
      /* one of its declarations said "inline" */
      bool isinline;
      /* defined with nothing in it and not replaceable, so a call does
       * nothing but work out its arguments */
      bool isempty;
      /* of the first 64 parameters, those that its body never names and that no other definition
       * can take its place to read */
      uint64_t ignored;
    } func;
    /* what a typedef asks of the objects and members it names */
    int                typealign;
    unsigned long long enumconst;
    enum builtinkind   builtin;
  } u;
};

struct scope {
  struct map          tags;
  struct map          decls;
  struct block       *breaklabel;
  struct block       *continuelabel;
  struct switchcases *switchcases;
  struct scope       *parent;
  /* whose body this scope is in, NULL outside one */
  struct func       *func;
  struct locallabel *labels;
  /* what runs on the way out: all that is pending here, and what of it was
   * already when the loop or switch to break or continue began */
  struct cleanup *cleanups, *breakclean, *continueclean;
};

enum exprkind {
  /* primary expression */
  EXPRIDENT,
  EXPRCONST,
  EXPRSTRING,

  /* postfix expression */
  EXPRCALL,
  /* member E.M gets transformed to *(typeof(e.m) *)((char *)e +
   * offsetof(typeof(e), m)) */
  EXPRBITFIELD,
  EXPRINCDEC,
  EXPRCOMPOUND,
  /* subscript E1[E2] gets transformed to *((E1)+(E2)) */

  EXPRUNARY,
  EXPRCAST,
  EXPRBINARY,
  EXPRCOND,
  EXPRASSIGN,
  EXPRCOMMA,

  EXPRBUILTIN,
  EXPRTEMP,
  EXPRSTMT,
  EXPRSIZEOF,
};

struct stringlit {
  size_t size;
  void  *data;
};

/* the two words of an __int128 constant. the compilers that build this one need not have the type
 */
struct wide {
  unsigned long long u, hi;
};

struct expr {
  enum exprkind kind;
  /* whether this expression is an lvalue */
  bool lvalue;
  /* whether this expression is a pointer decayed from an array or
   * function designator */
  bool decayed;
  /* the unqualified type of the expression */
  struct type *type;
  /* the type qualifiers of the object this expression refers to (ignored
   * for non-lvalues) */
  enum typequal  qual;
  enum tokenkind op;
  struct expr   *base;
  struct expr   *next;
  struct expr   *toeval;
  union {
    struct {
      struct decl *decl;
    } ident;
    union {
      unsigned long long u;
      long long          i;
      long double        f;
      struct wide        w; /* an __int128, whose low word is where u is */
      struct quad        q; /* a __float128 */
    } constant;
    struct stringlit string;
    struct {
      struct expr *args;
      size_t       nargs;
    } call;
    struct {
      struct bitfield bits;
    } bitfield;
    struct {
      struct decl *decl;
      struct init *init;
    } compound;
    struct {
      bool post;
    } incdec;
    struct {
      struct expr *l, *r;
    } binary;
    struct {
      struct expr *t, *f;
    } cond;
    struct {
      struct expr *l, *r;
    } assign;
    struct {
      enum builtinkind kind;
      struct expr     *val, *val2;
    } builtin;
    struct {
      struct type *type;
    } szof;
    struct value *temp;
    /* the blocks of a statement expression, until they are put where the
     * expression is evaluated */
    struct {
      struct block *start, *end;
      struct value *value;
    } stmt;
  } u;
};

struct init {
  unsigned long long start, end;
  struct expr       *expr;
  struct bitfield    bits;
  struct init       *next;
  /* a copy made by a range designator takes the value of what it copies */
  struct init  *of;
  struct value *value;
};

/* token */

extern struct token tok;
/* the most a member is aligned to by "#pragma pack", 0 for no limit */
extern unsigned packlimit;
/* whether "#pragma GCC visibility" hides what is declared now */
extern bool pragmahidden;
/* whether -fvisibility=hidden hides every external declaration that does not say default */
extern bool defaulthidden;
/* -ffunction-sections and -fdata-sections: a section for each definition, which --gc-sections can
 * leave out */
extern bool functionsections, datasections;

void          tokeninit(void);
int           tokenget(const void *, size_t);
void          tokenprint(const struct token *, FILE *);
char         *tokenstr(enum tokenkind);
char         *tokencheck(const struct token *, enum tokenkind, const char *);
void          diagloc(const struct location *);
noreturn void error(const struct location *, const char *, ...);
void          warnat(const struct location *, const char *, ...);

/* scan */

extern bool scanasm;

void  scanfrom(const char *, FILE *);
void  scanmem(const char *, const char *, size_t);
void  scanpop(void);
void  scansetloc(struct location loc);
void  scan(struct token *);
char *scaninclude(bool *);

/* preprocessor */

enum ppflags {
  /* preserve newlines in preprocessor output */
  PPNEWLINE = 1 << 0,
};

extern enum ppflags ppflags;

/* takes one option off the arguments and says how many words it was, or none */
int ppoption(int, char **);
/* reads the input, after what the command line and the system define */
void ppopen(const char *);
void ppinit(void);
void ppwrite(FILE *);
bool ppdepsonly(void);
bool ppdumpsmacros(void);
/* the macros that stand, as -dM writes them */
void ppdumpmacros(FILE *);
void ppdeps(FILE *);

void  next(void);
bool  peek(enum tokenkind);
char *expect(enum tokenkind, const char *);
bool  consume(enum tokenkind);

/* type */

struct type *mktype(enum typekind, enum typeprop);
struct type *mkpointertype(struct type *, enum typequal);
bool         isvla(const struct type *);
struct type *mkarraytype(struct type *, enum typequal, unsigned long long);
struct type *mkvectortype(struct type *, unsigned long long bytes, const struct location *);
/* an array of unknown length as one object declares it, whose initializer
 * gives the length to it and not to the type it was named by */
struct type *ownarray(struct type *);
struct type *mkbitinttype(int width, bool sign);

bool typecompatible(struct type *, struct type *);
/* whether two types that are arrays differ at most in the qualifiers of their elements, which are
 * gathered */
bool           typearraysagree(struct type *, struct type *, enum typequal *, enum typequal *);
bool           typesame(struct type *, struct type *);
struct type   *typecomposite(struct type *, struct type *);
struct type   *typeunqual(struct type *, enum typequal *);
struct type   *typecommonreal(struct type *, unsigned, struct type *, unsigned);
struct type   *typepromote(struct type *, unsigned);
struct type   *typeadjust(struct type *, enum typequal *);
enum typeprop  typeprop(struct type *);
struct member *typemember(struct type *, const char *, unsigned long long *);
bool           typehasint(struct type *, unsigned long long, bool);

extern struct type  typevoid;
extern struct type  typebool;
extern struct type  typechar, typeschar, typeuchar;
extern struct type  typeshort, typeushort;
extern struct type  typeint, typeuint;
extern struct type  typelong, typeulong;
extern struct type *typesize, *typeptrdiff;
void                typeilp32(void);
extern struct type  typellong, typeullong;
extern struct type  typeint128, typeuint128;
extern struct type  typefloat, typedouble, typeldouble;
extern struct type  typefloatcomplex, typedoublecomplex, typeldoublecomplex;
extern struct type  typefloat128, typefloat128complex;
extern struct type  typenullptr;
extern struct type *typeadjvalist;

/* targ */

struct target {
  const char *name;
  /* a call without a prototype may reach a variadic function, which is told
   * how many vector registers it was passed */
  bool countsvec;
  /* long double is that of the x87 */
  bool x87;
  /* __float128 is a type of its own beside long double */
  bool float128;
  /* the instruction cache follows what is written to memory */
  bool coherenticache;
  /* long and pointers are of 32 bits */
  bool ilp32;
  /* the constraint letters of floating and vector registers, null where x says them */
  const char *floatregs;
  /* the constraint letters beside m, o and V that are an operand in memory here, whatever they are
   * on the x86 */
  const char *memregs;
  /* a template may be given the symbol of an operand in memory, which elsewhere goes through a
   * register */
  bool symbolmem;
  /* < and the other relations raise nothing on a quiet nan, as ucomi does */
  bool quietrelations;
  /* the most words of arguments regparm can ask registers for, 0 where there is no regparm */
  int maxregparm;
  /* what __builtin_ia32_pause is, null where the machine is not an x86 */
  const char *pause;
  /* what a full barrier of memory is */
  const char *fence;
  /* the register an assembler name of which is the stack */
  const char  *stackpointer;
  struct type *typevalist;
  struct type *typewchar;
  int          signedchar;
  /* the lines that predefine its macros */
  const char *macros;
  /* the directory of the headers that are of this machine alone, below include, null for none */
  const char *headers;
};

extern const struct target *targ;

/* whether an assembler name of a register is that of the stack pointer */
bool stackpointer(const char *);

/* what a pointer is on the target */
#define ptrclass (targ->ilp32 ? 'w' : 'l')
#define ptrload  (targ->ilp32 ? ILOADW : ILOADL)
#define ptrstore (targ->ilp32 ? ISTOREW : ISTOREL)
#define ptrbytes (targ->ilp32 ? 4 : 8)
/* what "-fsigned-char" or "-funsigned-char" asked for, -1 for the target */
extern int charsign;
/* "-fno-pie" and "-fpie": symbols are reached directly, not through the got */
extern bool direct;
/* "-fno-pie" and "-fno-pic": no address is left for a loader to write */
extern bool fixedaddr;
/* what __PIC__ says: 0 without "-fpic" or "-fpie", 2 with their capital forms */
extern int piclevel;
/* "-fpie" rather than "-fpic": what is compiled goes into a program */
extern bool pieflag;
/* "-ftrivial-auto-var-init=zero": what has no initializer is zeroed */
extern bool autozero;
/* "-fshort-wchar": wchar_t is of two bytes */
extern bool shortwchar;
/* -mregparm: the words of arguments in registers where no attribute says */
extern int regwords;
/* the lines that name the system */
extern const char *targosmacros, *targobjmacros;

void targinit(const char *);

/* escapes */

size_t decodechar(const char *, uint_least32_t *, bool *, const char *, struct location *);

/* the value of a bit operation on an operand of the width */
unsigned long long bitop(enum builtinkind, int width, unsigned long long);

/* the libc function a __builtin_ name stands for, or NULL */
struct decl *libbuiltin(const char *);

/* what __has_attribute and __has_builtin ask */
bool attrknown(const char *);
bool builtinknown(const char *);

/* attr */

/* the attributes that change what is made. the ones a compiler may decline are
 * taken and set nothing */
enum attrkind {
  ATTRNORETURN     = 1 << 0,
  ATTRALIGNED      = 1 << 1,
  ATTRPACKED       = 1 << 2,
  ATTRSECTION      = 1 << 3,
  ATTRCONSTRUCTOR  = 1 << 4,
  ATTRDESTRUCTOR   = 1 << 5,
  ATTRWEAK         = 1 << 6,
  ATTRHIDDEN       = 1 << 7,
  ATTRALIAS        = 1 << 8,
  ATTRUSED         = 1 << 9,
  ATTRCLEANUP      = 1 << 10,
  ATTRMODE         = 1 << 11,
  ATTRGNUINLINE    = 1 << 12,
  ATTRTRANSPARENT  = 1 << 13,
  ATTRALWAYSINLINE = 1 << 14,
  ATTRNOINLINE     = 1 << 15,
  ATTRMSABI        = 1 << 16,
  ATTRNOGUARD      = 1 << 17,
  /* visibility("default") was said, which the pragma and -fvisibility=hidden do not override */
  ATTRVISDEFAULT = 1 << 18,
  ATTRVECTOR     = 1 << 19,
  ATTRRETAIN     = 1 << 20,
  ATTRREGPARM    = 1 << 21,
  /* visibility("protected"): seen outside, and never taken over from there */
  ATTRPROTECTED = 1 << 22,
};

/* requests about a function, which mean nothing on anything else */
#define ATTRADVICE (ATTRNOINLINE | ATTRALWAYSINLINE | ATTRNOGUARD)

struct attr {
  unsigned kind;
  int      align;
  /* bytes, and what kind of type the mode names: of a complex one the bytes of a part */
  int mode;
  enum {
    MODEINT,
    MODEFLOAT,
    MODECOMPLEX,
  } modekind;
  /* bytes of a vector_size */
  int vector;
  /* of a constructor or destructor, -1 for none */
  int priority;
  /* of regparm, one more than its words */
  int             regparm;
  char           *section, *alias, *cleanup;
  struct location loc;
};

struct scope;

/* takes the [[...]] and __attribute__ lists that are next */
bool attributes(struct scope *, struct attr *);
/* takes [[...]] lists where nothing may apply */
void stdattributes(struct scope *);
void stdattrlist(struct scope *, struct attr *);
void attrmerge(struct attr *, const struct attr *);
/* fails for an attribute that the place cannot honour */
void attrallow(const struct attr *, unsigned, const char *);

/* the attributes that the symbol carries past its declaration */
enum { ATTRSYMBOL = ATTRWEAK | ATTRHIDDEN | ATTRALIAS };

/* decl */

/* -fms-extensions: a tagged struct with no name is a member */
extern bool msextensions;

struct decl *mkdecl(char *name, enum declkind, struct type *, enum typequal, enum linkage);
bool         decl(struct scope *, struct func *);
struct type *typename(struct scope *, enum typequal *, struct expr **);

struct expr *mkexpr(enum exprkind, struct type *, struct expr *);
struct decl *stringdecl(struct expr *);

void emittentativedefns(void);

/* scope */

void          scopeinit(void);
struct scope *mkscope(struct scope *);
struct scope *delscope(struct scope *);

void         scopeputdecl(struct scope *, struct decl *);
void         scopeputname(struct scope *, const char *, struct decl *);
struct decl *scopegetdecl(struct scope *, const char *, bool);

void         scopeputtag(struct scope *, const char *, struct type *);
struct type *scopegettag(struct scope *, const char *, bool);

extern struct scope filescope;

/* expr */

struct type *stringconcat(struct stringlit *, bool);

struct expr       *expr(struct scope *);
struct expr       *assignexpr(struct scope *);
struct expr       *condexpr(struct scope *);
unsigned long long intconstexpr(struct scope *, bool);
unsigned long long caseconstexpr(struct scope *, struct type *);
/* the same of an expression of which only whether it is zero is asked */
bool truthconstexpr(struct scope *);
void delexpr(struct expr *);

struct expr *exprassign(struct expr *, struct type *);
struct expr *exprconvert(struct expr *, struct type *);
bool         nullpointer(struct expr *);
bool         isscalar(const struct type *);
struct expr *exprpromote(struct expr *);

/* eval */

struct expr *eval(struct expr *);
/* a complex constant is __builtin_complex of two real ones */
bool iscomplexconst(const struct expr *);
/* whether a constant is zero, is below zero, and is a value of 64 bits */
bool constzero(const struct expr *);
/* of a floating constant: whether it is not zero, and whether its sign is set */
bool constnonzero(const struct expr *);
bool constsign(const struct expr *);
bool constnegative(const struct expr *);
bool constfits(const struct expr *);
/* v as an object of the integer type t holds it */
unsigned long long converted(unsigned long long v, const struct type *t);

/* quadconst.c */
struct quad quadliteral(const char *);
struct quad quadfromlong(long double);
long double quadtolong(struct quad, const struct quadformat *);
/* eval() of a static initializer */
struct expr *evalstatic(struct expr *);

/* init */

struct init *mkinit(unsigned long long, unsigned long long, struct bitfield, struct expr *);
struct init *parseinit(struct scope *, struct type *);
struct init *initmember(const struct type *, struct expr *);

/* stmt */

void stmt(struct func *, struct scope *);
/* the label that name means here */
struct gotolabel *scopelabel(struct scope *, char *);
/* the { } of a ({ }) */
struct expr *stmtexpr(struct scope *);

/* backend */

/* a variable whose function is called when its scope is left, the newest of
 * those pending first */
struct cleanup {
  struct decl    *object, *function;
  struct cleanup *next;
};

struct gotolabel {
  struct block   *label;
  bool            defined;
  struct cleanup *cleanups; /* pending where the label is */
  /* the object that stands for its address, once one was asked for */
  struct decl      *addr;
  struct gotolabel *nexttaken;
};

/* a name that __label__ keeps to its block */
struct locallabel {
  const char        *name;
  struct gotolabel  *label;
  struct locallabel *next;
};

struct switchcases {
  struct cleanup *cleanups; /* pending where the switch is */
  void           *root;
  struct type    *type;
  struct block   *defaultlabel;
};

/* the values from lo to hi, both of them, go to the block */
void switchcase(struct switchcases *, unsigned long long lo, unsigned long long hi, struct block *);

struct block *mkblock(char *);

struct value *mkglobal(struct decl *);

struct value *mkintconst(unsigned long long);

struct func  *mkfunc(struct decl *, char *, struct type *, struct scope *);
void          delfunc(struct func *);
struct type  *functype(struct func *);
void          funclabel(struct func *, struct block *);
struct value *funcbranch(struct func *, struct expr *, struct block *, struct block *);
struct value *funcexpr(struct func *, struct expr *);
void          funcjmp(struct func *, struct block *);
void          funcjnz(struct func *, struct value *, struct type *, struct block *, struct block *);
void          funcret(struct func *, struct value *);
void          funchlt(struct func *);
struct gotolabel *funcgoto(struct func *, char *);
struct gotolabel *mklabel(char *);
/* the object whose address is that of the label */
struct decl *funclabeladdr(struct func *, struct gotolabel *);
/* goto *v */
void funccomputedgoto(struct func *, struct cleanup *, struct value *);
/* what follows is compiled apart from the function, until funcattach gives
 * the blocks it made and goes back */
struct block *funcdetach(struct func *, struct block **);
struct block *funcattach(struct func *, struct block *);
/* calls what is pending from the first and not yet at the second */
void funccleanup(struct func *, struct cleanup *, struct cleanup *);
/* a value that outlives the cleanups run after it was made */
struct value *funckeep(struct func *, struct type *, struct value *);
/* around a statement or a declaration: the temporaries it takes are free again after it */
void funchold(struct func *);
void funcrelease(struct func *);
/* where to jump for a goto made with those cleanups pending */
struct block *funcgotoblock(struct func *, struct cleanup *, struct gotolabel *);
/* fills the blocks of the gotos, now that every label is known */
void funcgotos(struct func *);
void funcswitch(struct func *, struct value *, struct switchcases *, struct block *);
void funcalloc(struct func *, struct decl *);
/* whether the address of a global comes from the got */
void valueextern(struct value *, bool);
void funcinit(struct func *, struct decl *, struct init *, bool);

/* inline assembly */

struct asmoperand {
  char        *name, *cons, *imm;
  struct expr *expr;
  bool         out, in, mem, flag;
  /* in memory, to be loaded on the x87 stack and stored back */
  bool x87;
  /* its immediate is told to qbe by an instruction */
  bool defer;
  int  size;
};

struct asmstmt {
  char              *tmpl, *spec, *clobbers;
  struct asmoperand *op;
  size_t             nop;
  struct block     **label;
  size_t             nlabel;
};

void asmstmt(struct func *, struct scope *);
void asmfile(void);
void funcasm(struct func *, const struct asmstmt *);
void emitasmfile(const char *);
/* a constant as an assembler operand writes it, or NULL when it is none */
char *asmconst(const struct expr *);
char *asmmemory(struct expr *);

/* writes a function that is defined, or keeps it until something names it */
void defunc(struct func *);
/* a declaration that asks a weak, hidden or alias symbol of the assembler */
void addsymbol(struct decl *);
/* writes what waited for the end of the input */
void emitpending(void);
void emitdata(struct decl *, struct init *, struct func *);
