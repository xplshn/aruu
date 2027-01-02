/*
 * Copyright (C) 2012-2026 Ali Gholami Rudi <ali at rudi dot ir> et al.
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
/*
 * Most functions and variables in neatroff are prefixed with tokens
 * that indicate their purpose, such as:
 *
 * + tr_xyz: the implementation of troff request .xyz (tr.c, str.c, cond.c, chmap.c)
 * + in_xyz: input layer (in.c)
 * + cp_xyz: copy-mode interpretation layer (cp.c)
 * + ren_xyz: rendering characters into lines (ren.c)
 * + out_xyz: output layer for generating troff output (out.c)
 * + dev_xyz: output devices (dev.c)
 * + num_xyz: number registers (reg.c)
 * + str_xyz: string registers (reg.c)
 * + env_xyz: environments (reg.c)
 * + eval_xyz: integer expression evaluation (eval.c)
 * + font_xyz: fonts (font.c)
 * + sbuf_xyz: variable length string buffers (sbuf.c)
 * + dict_xyz: dictionaries (dict.c)
 * + wb_xyz: word buffers (wb.c)
 * + fmt_xyz: line formatting buffers (fmt.c)
 * + n_xyz: builtin number register xyz
 * + c_xyz: characters for requests like hc and mc
 *
 */

#include <string.h>

#include "roff.h"

/* predefined array limits */
#define NFONTS     32          /* number of fonts */
#define NFONTSPCL  4           /* number of font specials */
#define ESCLEN     (GNLEN + 8) /* a glyph name written back as an escape */
#define NMLEN      128         /* macro/register/environment name length */
#define RNLEN      NMLEN       /* register/macro name */
#define NREGS      8192        /* number of mapped names */
#define NARGS      32          /* number of macro arguments */
#define NPREV      16          /* environment stack depth */
#define NINPUTS    10000       /* macros, strings and files inside one another */
#define NTRAPS     1024        /* number of traps per page */
#define NIES       128         /* number of nested .ie commands */
#define NTABS      32          /* number of tab stops */
#define NCMAPS     512         /* number of character translations (.tr) */
#define NSSTR      32          /* number of nested sstr_push() calls */
#define NFIELDS    32          /* number of fields */
#define NCHARS     32          /* number of characters for .eos, .hydash, .hystop */
#define MAXFRAC    100000      /* maximum value of the fractional part */
#define NCDEFS     128         /* number of character definitions (.char) */
#define NHYPHS     16384       /* hyphenation dictionary/patterns (.hw) */
#define NHYPHSWORD 32          /* number of hyphenations per word */
#define NHCODES    512         /* number of .hcode characters */
/* converting scales */
#define SC_EM (n_s * SC_IN / 72)

/* escape sequences */
/* a table of troff is full: going on would drop or overwrite what was asked for */
noreturn void tr_full(const char *what, int max);

/* the letters of the escapes beyond the Unix ones, none of which a switch leaves */
#if FEATURE_TROFF_ZERO_WIDTH_STRING
#define ESC_ZERO_WIDTH "Z"
#else
#define ESC_ZERO_WIDTH ""
#endif
#if FEATURE_TROFF_CONDITION_ESCAPE
#define ESC_CONDITION "?"
#else
#define ESC_CONDITION ""
#endif
#if FEATURE_TROFF_COLOR
#define ESC_COLOR "m"
#else
#define ESC_COLOR ""
#endif
#if FEATURE_TROFF_BIDI
#define ESC_BIDI "<>"
#else
#define ESC_BIDI ""
#endif
#if FEATURE_TROFF_ITALIC_CORRECTION
#define ESC_ITALIC "/,"
#else
#define ESC_ITALIC ""
#endif
#if FEATURE_TROFF_PARAGRAPH_ADJUST
#define ESC_COST "j"
#else
#define ESC_COST ""
#endif
/* \X'ccc' quoted escape sequences */
#define ESC_Q "bCDhHjlLNoRSvwxX" ESC_ZERO_WIDTH ESC_CONDITION
/* \Xc \X(cc \X[ccc] escape sequences */
#define ESC_P "*fgkmns"

/* special characters */
extern int  c_ec;     /* escape character (\) */
extern int  c_cc;     /* basic control character (.) */
extern int  c_c2;     /* no-break control character (') */
extern char c_pc[];   /* page number character (%) */
#define c_ni 4        /* non-interpreted copy-mode escape */
#define c_hc env_hc() /* hyphenation character */
#define c_mc env_mc() /* margin character (.mc) */
#define c_tc env_tc()
#define c_lc env_lc()
#define c_bp "\\:" /* zero-width word break point */
#define c_nb "\\~" /* stretchable no-break space */

/* number registers */
#define num_get(id) (*nreg(id))
void  num_set(int id, int val);
void  num_inc(int id, int pos);
void  num_del(int id);
int   num_has(int id);
char *num_str(int id);
char *num_getfmt(int id);
void  num_setfmt(int id, char *fmt);
void  num_setinc(int id, int val);
int  *nreg(int id);
int   eval(char *s, int unit);
int   eval_up(char **s, int unit);
int   eval_re(char *s, int orig, int unit);

/* string registers */
void  str_set(int id, char *s);
void  str_dset(int id, void *d);
char *str_get(int id);
void *str_dget(int id);
void  str_rm(int id);
void  str_rn(int src, int dst);

/* saving and restoring registers before and after printing diverted lines */
void odiv_beg(void);
void odiv_end(void);

/* environments */
void        env_init(void);
void        env_done(void);
struct fmt *env_fmt(void);
struct wb  *env_wb(void);
char       *env_hc(void);
char       *env_mc(void);
char       *env_tc(void);
char       *env_lc(void);
int         tab_next(int pos);
int         tab_type(int pos);

/* output device functions */
int           dev_open(char *dir, char *dev);
void          dev_close(void);
int           dev_mnt(int pos, char *id, char *name);
int           dev_pos(char *id);
struct font  *dev_font(int pos);
int           dev_fontpos(struct font *fn);
struct glyph *dev_glyph(char *c, int fn);

/* different layers of neatroff */
int in_next(void); /* input layer */
int cp_next(void); /* copy-mode layer */
int tr_next(void); /* troff layer */

void  in_push(char *s, char **args);
void  in_so(char *path);         /* .so request */
void  in_nx(char *path);         /* .nx request */
void  in_ex(void);               /* .ex request */
void  in_lf(char *path, int ln); /* .lf request */
void  in_queue(char *path);      /* queue the given input file */
int   in_failed(void);           /* whether an input could not be read */
char *in_arg(int i);             /* look up argument */
int   in_nargs(void);            /* number of arguments */
void  in_shift(void);            /* shift the arguments */
void  in_back(int c);            /* push back input character */
int   in_top(void);              /* the first pushed-back character */
char *in_filename(void);         /* current filename */
int   in_lnum(void);             /* current line number */

void cp_blk(int skip);             /* skip or read the next line or block */
void cp_reqbeg(void);              /* beginning of a request line */
void cp_copymode(int mode);        /* do not interpret \w and \E */
#define cp_back in_back            /* cp.c is stateless */
int  tr_nextreq(void);             /* read the next troff request */
void tr_req(int reg, char **args); /* execute a built-in troff request */

/* word buffer */
struct wb {
  struct sbuf sbuf;
  int         f, s, m, cd;         /* the last output font and size */
  int         r_f, r_s, r_m, r_cd; /* current font and size; use n_f and n_s if -1 */
  int         part;                /* partial input (\c) */
  int         cost;                /* the extra cost of line break after this word */
  int         els_neg, els_pos;    /* extra line spacing */
  int         h, v;                /* buffer vertical and horizontal positions */
  int         ct, sb, st;          /* \w registers */
  int         llx, lly, urx, ury;  /* bounding box */
  int         icleft;              /* pending left italic correction */
  /* queued subword */
  int  sub_n;                 /* collected subword length */
  int  sub_collect;           /* enable subword collection */
  char sub_c[WORDLEN][GNLEN]; /* the collected subword, last as wb_reset leaves it */
};

void  wb_init(struct wb *wb);
void  wb_done(struct wb *wb);
void  wb_hmov(struct wb *wb, int n);
void  wb_vmov(struct wb *wb, int n);
void  wb_els(struct wb *wb, int els);
void  wb_shape(struct wb *wb, int which, int n);
void  wb_etc(struct wb *wb, char *x);
void  wb_put(struct wb *wb, char *c);
void  wb_putraw(struct wb *wb, char *c);
void  wb_putexpand(struct wb *wb, char *c);
int   wb_part(struct wb *wb);
void  wb_setpart(struct wb *wb);
int   wb_cost(struct wb *wb);
void  wb_setcost(struct wb *wb, int cost);
void  wb_drawl(struct wb *wb, int c, int h, int v);
void  wb_drawc(struct wb *wb, int c, int r);
void  wb_drawe(struct wb *wb, int c, int h, int v);
void  wb_drawa(struct wb *wb, int c, int h1, int v1, int h2, int v2);
void  wb_drawxbeg(struct wb *wb, int c);
void  wb_drawxdot(struct wb *wb, int h, int v);
void  wb_drawxcmd(struct wb *wb, char *cmd);
void  wb_drawxend(struct wb *wb);
void  wb_italiccorrection(struct wb *wb);
void  wb_italiccorrectionleft(struct wb *wb);
void  wb_cat(struct wb *wb, struct wb *src);
void  wb_catstr(struct wb *wb, char *beg, char *end);
int   wb_wid(struct wb *wb);
int   wb_hpos(struct wb *wb);
int   wb_vpos(struct wb *wb);
int   wb_empty(struct wb *wb);
int   wb_eos(struct wb *wb);
void  wb_wconf(struct wb *wb, int *ct, int *st, int *sb, int *llx, int *lly, int *urx, int *ury);
void  wb_reset(struct wb *wb);
char *wb_buf(struct wb *wb);
void  wb_fnszget(struct wb *wb, int *fn, int *sz, int *m, int *cd);
void  wb_fnszset(struct wb *wb, int fn, int sz, int m, int cd);
void  wb_flushdir(struct wb *wb);
void  wb_reset(struct wb *wb);
int   wb_keshideh(char *word, struct wb *dst, int wid);
int   wb_hywid(struct wb *wb);
int   wb_swid(struct wb *wb);
int   c_eossent(char *s);
int   c_eostran(char *s);
int   c_hydash(char *s);
int   c_hystop(char *s);
int   c_hymark(char *s);

/* character translation (.tr) */
void  cmap_add(char *c1, char *c2);
char *cmap_map(char *c);
/* character definition (.char) */
char *cdef_map(char *c, int fn);
int   cdef_expand(struct wb *wb, char *c, int fn);

/* hyphenation flags */
#define HY_LAST   0x02 /* do not hyphenate last lines */
#define HY_FINAL2 0x04 /* do not hyphenate the final two characters */
#define HY_FIRST2 0x08 /* do not hyphenate the first two characters */

void hyphenate(char *hyphs, char *word, int flg);
int  hy_cput(char *d, char *s);
void hyph_init(void);
void hyph_done(void);

/* adjustment flags */
#define AD_C  0x001 /* centre */
#define AD_L  0x002 /* left */
#define AD_R  0x004 /* right */
#define AD_X  0x007 /* mask for AD_C, AD_L, and AD_R */
#define AD_B  0x010 /* adjust both margins */
#define AD_P  0x020 /* adjust whole paragraphs */
#define AD_K  0x040 /* keshideh adjustment */
#define AD_Q  0x080 /* alternative filling algorithm */
#define AD_LN 0x100 /* left in no-fill mode */
#define AD_RN 0x200 /* right in no-fill mode */
#define AD_CN 0x400 /* centre in no-fill mode */
#define AD_XN 0x700 /* mask for AD_CN, AD_LN, and AD_RN */

/* line formatting */
struct fmt *fmt_alloc(void);
void        fmt_free(struct fmt *fmt);
int         fmt_wid(struct fmt *fmt);
void        fmt_space(struct fmt *fmt);
void        fmt_suppressnl(struct fmt *fmt);
int         fmt_word(struct fmt *fmt, struct wb *wb);
int         fmt_newline(struct fmt *fmt);
int         fmt_fillreq(struct fmt *f);
int         fmt_fill(struct fmt *fmt, int br);
int         fmt_morelines(struct fmt *fmt);
int         fmt_morewords(struct fmt *fmt);
char *fmt_nextline(struct fmt *fmt, int *w, int *li, int *lI, int *ll, int *els_neg, int *els_pos);

/* rendering */
int  render(void); /* the main loop */
int  ren_parse(struct wb *wb, char *c);
int  ren_char(struct wb *wb, int (*next)(void), void (*back)(int));
int  ren_wid(int (*next)(void), void (*back)(int));
void ren_tl(int (*next)(void), void (*back)(int));
void ren_hline(struct wb *wb, int l, char *c); /* horizontal line */
void ren_hlcmd(struct wb *wb, char *arg);      /* \l */
void ren_vlcmd(struct wb *wb, char *arg);      /* \L */
void ren_bcmd(struct wb *wb, char *arg);       /* \b */
void ren_ocmd(struct wb *wb, char *arg);       /* \o */
void ren_dcmd(struct wb *wb, char *arg);       /* \D */
void ren_zcmd(struct wb *wb, char *arg);       /* \Z */

/* out.c */
void out_line(char *s); /* output rendered line */
void out_x(char *s);    /* output \X requests */
void out(char *s, ...); /* output troff cmd */

/* troff commands */
void tr_ab(char **args);
void tr_bp(char **args);
void tr_br(char **args);
void tr_cf(char **args);
void tr_ex(char **args);
void tr_lf(char **args);
void tr_nx(char **args);
void tr_pi(char **args);
void tr_pm(char **args);
void tr_rd(char **args);
void tr_so(char **args);
void tr_sy(char **args);
void tr_tm(char **args);
void tr_uf(char **args);
void tr_ul(char **args);
int  io_done(void);
void str_print(int total);
void tr_ce(char **args);
void tr_ch(char **args);
void tr_cl(char **args);
void tr_di(char **args);
void tr_divbeg(char **args);
void tr_divend(char **args);
void tr_divvs(char **args);
void tr_dt(char **args);
void tr_em(char **args);
void tr_ev(char **args);
void tr_evc(char **args);
void tr_fc(char **args);
void tr_fi(char **args);
void tr_fp(char **args);
#if FEATURE_TROFF_FTR
void tr_ftr(char **args);
#endif
void tr_fspecial(char **args);
void tr_ft(char **args);
void tr_hcode(char **args);
void tr_hpf(char **args);
void tr_hpfa(char **args);
void tr_hw(char **args);
void tr_in(char **args);
void tr_ll(char **args);
void tr_mk(char **args);
void tr_ne(char **args);
void tr_nf(char **args);
void tr_ns(char **args);
void tr_os(char **args);
void tr_pn(char **args);
void tr_ps(char **args);
void tr_rs(char **args);
void tr_rt(char **args);
void tr_sp(char **args);
void tr_sv(char **args);
void tr_ta(char **args);
void tr_ti(char **args);
void tr_wh(char **args);
void tr_popren(char **args);
void tr_transparent(char **args);
int  ren_diverted(void);

void tr_in2(char **args);
void tr_ti2(char **args);
void tr_l2r(char **args);
void tr_r2l(char **args);

void tr_init(void);
void tr_done(void);

/* the requests in str.c, cond.c and chmap.c */
void tr_ds(char **args);
void tr_as(char **args);
void tr_rm(char **args);
void tr_rn(char **args);
void tr_de(char **args);
void tr_ig(char **args);
void tr_chop(char **args);
void tr_co(char **args);
void tr_coa(char **args);
void tr_coi(char **args);
void tr_coo(char **args);
void tr_if(char **args);
void tr_el(char **args);
void tr_eos(char **args);
void tr_hydash(char **args);
void tr_hystop(char **args);
void tr_tr(char **args);
void tr_char(char **args);
void tr_rchar(char **args);
void tr_ochar(char **args);
void chmap_init(void);
void chmap_done(void);

/* reading the arguments of requests and macros */
char *args_readname(int two);
void  args_skipline(void);
void  args_split(struct sbuf *sbuf, char **args);
void  args_macro(struct sbuf *sbuf);
void  args_words(struct sbuf *sbuf);
void  args_string(struct sbuf *sbuf);
void  args_ochar(struct sbuf *sbuf);
void  args_name(struct sbuf *sbuf);
void  args_none(struct sbuf *sbuf);
void  args_rest(struct sbuf *sbuf);
void  args_line(struct sbuf *sbuf);

char *tr_args(char **args, int brk, int (*next)(void), void (*back)(int));

/* helpers */
/* reading escapes and characters */
int   charnext(char *c, int (*next)(void), void (*back)(int));
int   charread(char **s, char *c);
int   charnext_delim(char *c, int (*next)(void), void (*back)(int), char *delim);
int   charread_delim(char **s, char *c, char *delim);
void  charnext_str(char *d, char *c);
char *quotednext(int (*next)(void), void (*back)(int));
char *unquotednext(int cmd, int (*next)(void), void (*back)(int));
int   escread(char **s, char **d);
/* string streams; nested next()/back() interface for string buffers */
void  sstr_push(char *s);
char *sstr_pop(void);
int   sstr_next(void);
void  sstr_back(int c);

/* internal commands */
#define TR_DIVBEG "\07<" /* diversion begins */
#define TR_DIVEND "\07>" /* diversion ends */
#define TR_DIVVS  "\07V" /* the amount of \n(.v inside diversions */
#define TR_POPREN "\07P" /* exit render_rec() */

/* mapping register, macro and environment names to indices */
#define DOTMAP(c2) (c2) /* optimized mapping for ".x" names */

int map(char *s); /* map name s to an index */

/* strcmp only when the first bytes agree: most characters are compared with many */
static inline int
streq(const char *a, const char *b)
{
  return a[0] == b[0] && !strcmp(a, b);
}

char *map_name(int id); /* return the name mapped to id */
int   map_req(char *s); // map the name a request was given
void  map_done(void);

void dir_fix(struct sbuf *sbuf, char *s);
void dir_done(void);

/* builtin number registers; n_X for .X register */
/* the registers troff keeps for itself get their numbers before any other name is seen, so
 * that reaching one, which is done for every character, is no lookup */
#define ROFF_REGS(X)                                                                               \
  X(it, ".it")                                                                                     \
  X(itn, ".itn")                                                                                   \
  X(lsn, "lsn")                                                                                    \
  X(nI, ".nI")                                                                                     \
  X(nm, ".nm")                                                                                     \
  X(nM, ".nM")                                                                                     \
  X(nn, ".nn")                                                                                     \
  X(nS, ".nS")                                                                                     \
  X(mc, ".mc")                                                                                     \
  X(mcn, ".mcn")                                                                                   \
  X(ct, "ct")                                                                                      \
  X(td, ".td")                                                                                     \
  X(cd, ".cd")                                                                                     \
  X(dl, "dl")                                                                                      \
  X(dn, "dn")                                                                                      \
  X(ln, "ln")                                                                                      \
  X(nl, "nl")                                                                                      \
  X(sb, "sb")                                                                                      \
  X(st, "st")                                                                                      \
  X(pg, "%")                                                                                       \
  X(lb, ".b0")                                                                                     \
  X(ce, ".ce")                                                                                     \
  X(ul, ".ul")                                                                                     \
  X(ulf, ".ulf")                                                                                   \
  X(f0, ".f0")                                                                                     \
  X(lg, ".lg")                                                                                     \
  X(hy, ".hy")                                                                                     \
  X(hycost, ".hycost")                                                                             \
  X(hycost2, ".hycost2")                                                                           \
  X(hycost3, ".hycost3")                                                                           \
  X(hlm, ".hlm")                                                                                   \
  X(i0, ".i0")                                                                                     \
  X(ti, ".ti")                                                                                     \
  X(kn, ".kn")                                                                                     \
  X(tI, ".tI")                                                                                     \
  X(I0, ".I0")                                                                                     \
  X(l0, ".l0")                                                                                     \
  X(L0, ".L0")                                                                                     \
  X(m0, ".m0")                                                                                     \
  X(mk, ".mk")                                                                                     \
  X(na, ".na")                                                                                     \
  X(ns, ".ns")                                                                                     \
  X(o0, ".o0")                                                                                     \
  X(pmll, ".pmll")                                                                                 \
  X(pmllcost, ".pmllcost")                                                                         \
  X(ss, ".ss")                                                                                     \
  X(sss, ".sss")                                                                                   \
  X(ssh, ".ssh")                                                                                   \
  X(s0, ".s0")                                                                                     \
  X(sv, ".sv")                                                                                     \
  X(lt, ".lt")                                                                                     \
  X(lt0, ".lt0")                                                                                   \
  X(v0, ".v0")                                                                                     \
  X(llx, ROFF_LLX)                                                                                 \
  X(lly, ROFF_LLY)                                                                                 \
  X(urx, ROFF_URX)                                                                                 \
  X(ury, ROFF_URY)

#define REG_ID(id, name) REG_##id,
enum { MAPBEG = 256, ROFF_REGS(REG_ID) }; /* .x names are below MAPBEG, as x */
#undef REG_ID

#define n_a  (*nreg(DOTMAP('a')))
#define n_cp (*nreg(DOTMAP('C')))
#define n_d  (*nreg(DOTMAP('d')))
// names are two characters, as troff had them, unless they start with ROFF_MARK
#define n_short    (!FEATURE_TROFF_LONG_NAMES || n_cp)
#define n_f        (*nreg(DOTMAP('f')))
#define n_h        (*nreg(DOTMAP('h')))
#define n_i        (*nreg(DOTMAP('i')))
#define n_it       (*nreg(REG_it))  /* .it trap macro */
#define n_itn      (*nreg(REG_itn)) /* .it lines left */
#define n_lsn      (*nreg(REG_lsn)) /* for .lsm */
#define n_nI       (*nreg(REG_nI))  /* i for .nm */
#define n_nm       (*nreg(REG_nm))  /* .nm enabled */
#define n_nM       (*nreg(REG_nM))  /* m for .nm */
#define n_nn       (*nreg(REG_nn))  /* remaining .nn */
#define n_nS       (*nreg(REG_nS))  /* s for .nm */
#define n_mc       (*nreg(REG_mc))  /* .mc enabled */
#define n_mcn      (*nreg(REG_mcn)) /* .mc distance */
#define n_ct       (*nreg(REG_ct))
#define n_td       (*nreg(REG_td)) /* text direction */
#define n_cd       (*nreg(REG_cd)) /* current direction */
#define n_dl       (*nreg(REG_dl))
#define n_dn       (*nreg(REG_dn))
#define n_ln       (*nreg(REG_ln))
#define n_nl       (*nreg(REG_nl))
#define n_sb       (*nreg(REG_sb))
#define n_st       (*nreg(REG_st))
#define n_pg       (*nreg(REG_pg))       /* % */
#define n_lb       (*nreg(REG_lb))       /* input line beg */
#define n_ce       (*nreg(REG_ce))       /* .ce remaining */
#define n_ul       (*nreg(REG_ul))       /* .ul lines left */
#define n_ulf      (*nreg(REG_ulf))      /* the font before .ul */
#define n_f0       (*nreg(REG_f0))       /* last .f */
#define n_lg       (*nreg(REG_lg))       /* .lg mode */
#define n_hy       (*nreg(REG_hy))       /* .hy mode */
#define n_hycost   (*nreg(REG_hycost))   /* hyphenation cost */
#define n_hycost2  (*nreg(REG_hycost2))  /* hyphenation cost #2 */
#define n_hycost3  (*nreg(REG_hycost3))  /* hyphenation cost #3 */
#define n_hlm      (*nreg(REG_hlm))      /* .hlm */
#define n_i0       (*nreg(REG_i0))       /* last .i */
#define n_ti       (*nreg(REG_ti))       /* pending .ti */
#define n_kn       (*nreg(REG_kn))       /* .kn mode */
#define n_tI       (*nreg(REG_tI))       /* pending .ti2 */
#define n_I0       (*nreg(REG_I0))       /* last .I */
#define n_l0       (*nreg(REG_l0))       /* last .l */
#define n_L0       (*nreg(REG_L0))       /* last .L */
#define n_m0       (*nreg(REG_m0))       /* last .m */
#define n_mk       (*nreg(REG_mk))       /* .mk internal register */
#define n_na       (*nreg(REG_na))       /* .na mode */
#define n_ns       (*nreg(REG_ns))       /* .ns mode */
#define n_o0       (*nreg(REG_o0))       /* last .o */
#define n_pmll     (*nreg(REG_pmll))     /* minimum line length (.pmll) */
#define n_pmllcost (*nreg(REG_pmllcost)) /* short line cost */
#define n_ss       (*nreg(REG_ss))       /* word space (.ss) */
#define n_sss      (*nreg(REG_sss))      /* sentence space (.ss) */
#define n_ssh      (*nreg(REG_ssh))      /* word space compression (.ssh) */
#define n_s0       (*nreg(REG_s0))       /* last .s */
#define n_sv       (*nreg(REG_sv))       /* .sv value */
#define n_lt       (*nreg(REG_lt))       /* .lt value */
#define n_lt0      (*nreg(REG_lt0))      /* previous .lt value */
#define n_v0       (*nreg(REG_v0))       /* last .v */
#define n_llx      (*nreg(REG_llx))      /* \w bounding box */
#define n_lly      (*nreg(REG_lly))      /* \w bounding box */
#define n_urx      (*nreg(REG_urx))      /* \w bounding box */
#define n_ury      (*nreg(REG_ury))      /* \w bounding box */
#define n_I        (*nreg(DOTMAP('I')))  /* base indent */
#define n_j        (*nreg(DOTMAP('j')))
#define n_l        (*nreg(DOTMAP('l')))
#define n_L        (*nreg(DOTMAP('L')))
#define n_n        (*nreg(DOTMAP('n')))
#define n_m        (*nreg(DOTMAP('m')))
#define n_o        (*nreg(DOTMAP('o')))
#define n_p        (*nreg(DOTMAP('p')))
#define n_s        (*nreg(DOTMAP('s')))
#define n_u        (*nreg(DOTMAP('u')))
#define n_v        (*nreg(DOTMAP('v')))
#define n_PG       (*nreg(DOTMAP('%'))) /* number of ejected pages */

/* functions for implementing read-only registers */
int f_nexttrap(void); /* .t */
int f_divreg(void);   /* .z */
int f_hpos(void);     /* .k */
