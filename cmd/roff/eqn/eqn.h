/*
 * NEATEQN NEATROFF PREPROCESSOR
 *
 * Copyright (C) 2014-2024 Ali Gholami Rudi <ali at rudi dot ir> et al.
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
#include <stdio.h>

#include "roff.h"

/* registers used by eqn */
#define EQNSZ   ROFF_MARK "z" /* register for surrounding point size */
#define EQNFN   ROFF_MARK "f" /* register for surrounding font */
#define EQNSZIN ROFF_MARK "Z" // those of an equation within a line
#define EQNFNIN ROFF_MARK "F"
#define EQNS    "10"          /* eqn-collected line register */
#define EQNMK   ROFF_MARK "m" /* eqn horizontal mark */
#define EQNBEG  "eb"          // the strings a document may wrap each equation in
#define EQNEND  "ee"
// the escape which no level of copy mode interprets, as eqn nests its strings to any depth
#define EQNE ROFF_OWN "E"

// the word for centring on the axis as eqn's own definitions write it, which works whether
// or not documents may
#define VCENTER_OWN ROFF_MARK "vcenter"

/* token and atom types */
#define T_TOK(t)     ((t) & 0x00ff)
#define T_ATOM(t)    ((t) & 0x00f0)
#define T_FONT(t)    ((t) & T_ITALIC)
#define T_ATOMIDX(t) ((((t) >> 4) & 15) - 1)

#define T_EOF     0x0000 /* parser-specific */
#define T_SPACE   0x0001
#define T_TAB     0x0002
#define T_KEYWORD 0x0003
#define T_ORD     0x0010 /* ordinary */
#define T_LETTER  0x0011
#define T_NUMBER  0x0012
#define T_STRING  0x0013
#define T_GAP     0x0014
#define T_BIGOP   0x0020 /* big operators */
#define T_BINOP   0x0030 /* binary operators */
#define T_RELOP   0x0040 /* relational symbol */
#define T_LEFT    0x0050 /* opening token */
#define T_RIGHT   0x0060 /* closing token */
#define T_PUNC    0x0070 /* punctuation symbol */
#define T_INNER   0x0080 /* like fractions */

#define T_ITALIC 0x0100 /* atom with italic font */

/* spaces in hundredths of em */
#define S_S1 e_thinspace   /* thin space */
#define S_S2 e_mediumspace /* medium space */
#define S_S3 e_thickspace  /* thick space */

// the words eqn knows
enum kw {
  K_NONE,
  K_FWD,
  K_DOWN,
  K_BACK,
  K_UP,
  K_BOLD,
  K_ITALIC,
  K_ROMAN,
  K_FONT,
  K_FAT,
  K_SIZE,
  K_BAR,
  K_DOT,
  K_DOTDOT,
  K_DYAD,
  K_HAT,
  K_UNDER,
  K_VEC,
  K_TILDE,
  K_SUB,
  K_SUP,
  K_FROM,
  K_TO,
  K_LEFT,
  K_RIGHT,
  K_OVER,
  K_SQRT,
  K_PILE,
  K_LPILE,
  K_CPILE,
  K_RPILE,
  K_ABOVE,
  K_MATRIX,
  K_COL,
  K_CCOL,
  K_LCOL,
  K_RCOL,
  K_DELIM,
  K_DEFINE,
  K_TDEFINE,
  K_NDEFINE,
  K_GFONT,
  K_GSIZE,
  K_MARK,
  K_LINEUP,
  K_INCLUDE,
  K_COPY,
  K_IFDEF,
  K_VCENTER,
  K_TYPE,
  K_CHARTYPE,
  K_GRFONT,
  K_GBFONT,
  K_SET,
  K_BRACKETSIZES,
  K_BRACKETPIECES,
  K_BREAKCOST,
  NKWDS
};

/* reading the source */
void        src_init(char **files); // the operands, ended by NULL
int         src_next(void);
void        src_back(int c);
void        src_define(const char *name, const char *def);
int         src_defined(const char *name);
void        src_expand(const char *name, char *const *args, int nargs); // pushes a defined macro
int         src_arg(int i); // pushes argument i of the macro being read. -1 outside one
void        src_include(const char *path);
void        src_string(const char *s); // pushes s
int         src_top(void);             // nothing but the operands is being read
int         src_lineget(void);
void        src_lineset(int n);
const char *src_newfile(void); // the name of an operand just started, else NULL
void        src_done(void);
void        eqn_error(const char *fmt, ...); // says what is wrong and where
extern int  eqn_errors;

/* tokenizer */
void        tok_init(void);
void        tok_done(void);
int         tok_eqn(void);
void        tok_eqnout(const char *s);
const char *tok_get(void); // the token being looked at, NULL at the end
enum kw     tok_kw(void);  // which word it is
const char *tok_pop(void); // the token, reading the next
const char *tok_poptext(int sep);
int         tok_word(enum kw kw); // skips the word if it is next
int         tok_punct(char c);    // the same for one of { } ~ ^ and tab
int         tok_type(void);
int         tok_chops(int soft);
void        tok_delim(void);
void        tok_delimset(const char *delim);
void        tok_macro(int keep);
void        tok_ifdef(void);
void        tok_include(void);
int         tok_inline(void);

/* default definitions and operators */
void   def_init(void);
void   def_done(void);
int    def_type(const char *s); // -1 for an ordinary token
void   def_typeput(const char *s, int type);
int    def_chopped(int c);
void   def_choppedset(const char *s);
void   def_pieces(const char *sign, char **top, char **mid, char **bot, char **cen);
char **def_sizes(const char *sign); // the glyphs of a bracket, smallest first, NULL ended
int    def_brcost(int type);
void   def_piecesput(const char *sign, const char *const piece[4]);
void   def_sizesput(const char *sign, const char *const *glyph, int n);
void   def_brcostput(int type, int cost);
void   def_set(const char *name, int val);
extern const char *const def_macros[][2];
extern const char *const def_termmacros[][2];

/* tex styles */
#define TS_D   0x00
#define TS_D0  0x01
#define TS_T   0x02
#define TS_T0  0x03
#define TS_S   0x10
#define TS_S0  0x11
#define TS_SS  0x20
#define TS_SS0 0x21

#define TS_MK(s, p) (((s) << 4) | (p))
#define TS_0(s)     ((s) & 0x01) /* primed variant */
#define TS_MK0(s)   ((s) | 0x01) /* make style primed */
#define TS_SZ(s)    ((s) >> 4)   /* character size */
#define TS_DX(s)    ((s) == TS_D || (s) == TS_D0)

int ts_sup(int style);
int ts_sub(int style);

/* equations */
struct box {
  struct sbuf raw;          /* the contents */
  int         szreg, szown; /* number register holding box size */
  int         reg;          /* register holding the contents */
  int         atoms;        /* the number of atoms inserted */
  int         tbeg, tcur;   /* type of the first and the last atoms */
  int         style;        /* tex style (TS_*) */
  const char *tomark;       /* register for saving box width */
  int         ht, dp;       /* on a terminal: lines above and below the baseline */
  int         at;           /* on a terminal: lines up and down have moved to */
};

// the entries of a pile, or of a column of a matrix
struct boxes {
  struct box **v;
  int          n, cap;
  int          adj; /* l, c or r */
};

void boxes_add(struct boxes *list, struct box *box);
void boxes_free(struct boxes *list); // and the boxes in it

struct box *box_alloc(int szreg, int at_pre, int style);
void        box_free(struct box *box);
void        box_puttext(struct box *box, int type, const char *s, ...);
void        box_putf(struct box *box, const char *s, ...);
int         box_size(struct box *box, const char *val);
void        box_merge(struct box *box, struct box *sub, int breakable);
void        box_sub(struct box *box, struct box *sub, struct box *sup);
void        box_from(struct box *box, struct box *lim, struct box *llim, struct box *ulim);
void        box_over(struct box *box, struct box *num, struct box *denom);
void        box_fat(struct box *box);
void        box_sqrt(struct box *box, struct box *sub);
void        box_bar(struct box *box);
void        box_under(struct box *box);
void        box_accent(struct box *box, const char *c);
void        box_wrap(struct box *box, struct box *sub, const char *left, const char *right);
void        box_move(struct box *box, int dy, int dx);
const char *box_toreg(struct box *box);
void        box_vertspace(struct box *box);
int         box_empty(struct box *box);
void        box_markpos(struct box *box, const char *regname);
void        box_vcenter(struct box *box, struct box *sub);
void        box_pile(struct box *box, struct boxes *pile, int adj, int rowspace);
void        box_matrix(struct box *box, struct boxes *cols, int ncols, int colspace, int rowspace);

// shared with the layout for a terminal, which dev_cell selects
void tok_dim(const char *s, int wd, int ht, int dp);
void term_move(struct box *box, int dy, int dx);
void term_text(struct box *box);
void term_gap(struct box *box, int gap, int cur, int breakable);
void term_over(struct box *box, struct box *num, struct box *den);
void term_script(struct box *box, struct box *sub, struct box *sup);
void term_limits(struct box *box, struct box *op, struct box *llim, struct box *ulim);
void term_sqrt(struct box *box, struct box *sub);
void term_bar(struct box *box);
void term_under(struct box *box);
void term_accent(struct box *box, const char *c);
void term_bracket(struct box *box, const char *sign, struct box *sub);
void term_vcenter(struct box *box, struct box *sub);
void term_vertspace(struct box *box);
void term_pile(struct box *box, struct boxes *pile, int adj, int rowspace);
void term_matrix(struct box *box, struct boxes *cols, int ncols, int colspace, int rowspace);

/* managing registers */
const char *escarg(const char *name); // as the argument of an escape which takes a name
int         sregmk(void);
void        sregrm(int id);
int         nregmk(void);
void        nregrm(int id);
int         nreg_mark(void);        // number registers taken from here on
void        nreg_release(int mark); // are all given back
const char *nreg(int id);           // reads the register
const char *sreg(int id);
const char *nregname(int id);
const char *sregname(int id);
void        reg_reset(void);
void        reg_done(void);

/* eqn global variables */
extern int e_axisheight;
extern int e_minimumsize;
extern int e_overhang;
extern int e_nulldelim;
extern int e_scriptspace;
extern int e_thinspace;
extern int e_mediumspace;
extern int e_thickspace;
extern int e_num1;
extern int e_num2;
extern int e_denom1;
extern int e_denom2;
extern int e_sup1;
extern int e_sup2;
extern int e_sup3;
extern int e_sub1;
extern int e_sub2;
extern int e_supdrop;
extern int e_subdrop;
extern int e_xheight;
extern int e_rulethickness;
extern int e_bigopspacing1;
extern int e_bigopspacing2;
extern int e_bigopspacing3;
extern int e_bigopspacing4;
extern int e_columnsep;
extern int e_baselinesep;
extern int e_bodyheight;
extern int e_bodydepth;
