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
/* built-in troff requests: their table, their dispatch and the settings among them */
#include "troff.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tr_nl = 1; /* just read a newline */
#if FEATURE_TROFF_BLANK_MACROS
static int tr_bm = -1; /* blank line macro */
static int tr_sm = -1; /* leading space macro */
#else
enum { tr_bm = -1, tr_sm = -1 };
#endif
char c_pc[GNLEN] = "%";  /* page number character */
int  c_ec        = '\\'; /* escape character */
int  c_cc        = '.';  /* control character */
int  c_c2        = '\''; /* no-break control character */

/* a length which without an argument goes back to what it was */
static void
setback(int *cur, int *prev, char *arg, int unit, int least)
{
  int v = arg ? eval_re(arg, *cur, unit) : *prev;

  *prev = *cur;
  *cur  = MAX(least, v);
}

/* a request which names a character, or goes back to the one it began with */
static void
setchar(char *c, char *arg, const char *def)
{
  if (!arg || charread(&arg, c) < 0)
    strcpy(c, def);
}

static struct font *
argfont(char *name)
{
  return name ? dev_font(dev_pos(name)) : NULL;
}

static void
tr_vs(char **args)
{
  if (!dev_cell) /* a terminal has one line spacing */
    setback(&n_v, &n_v0, args[1], 'p', 0);
}

static void
tr_ls(char **args)
{
  setback(&n_L, &n_L0, args[1], 0, 1);
}

static void
tr_po(char **args)
{
  setback(&n_o, &n_o0, args[1], 'm', 0);
}

static void
tr_lt(char **args)
{
  setback(&n_lt, &n_lt0, args[1], 'm', 0);
}

static void
tr_pl(char **args)
{
  n_p = MAX(0, eval_re(args[1] ? args[1] : "11i", n_p, 'v'));
}

static void
tr_nr(char **args)
{
  int id;

  if (!args[2])
    return;
  id = map(args[1]);
  num_set(id, eval_re(args[2], num_get(id), 'u'));
  if (args[3])
    num_setinc(id, eval(args[3], 'u'));
}

static void
tr_rr(char **args)
{
  int i;

  for (i = 1; args[i]; i++)
    num_del(map(args[i]));
}

static void
tr_af(char **args)
{
  if (args[2])
    num_setfmt(map(args[1]), args[2]);
}

static void
tr_na(char **args)
{
  (void)args;
  n_na = 1;
}

/* the letters of .ad beyond l, r, c and b, each with its gate */
static const struct {
  char c;
  int  mode;
} adjustments[] = {
    {'c', AD_C},
    {'l', AD_L},
    {'r', AD_R},
    {'b', AD_B},
#if FEATURE_TROFF_PARAGRAPH_ADJUST
    {'p', AD_P},
    {'q', AD_Q},
#endif
#if FEATURE_TROFF_KESHIDEH
    {'k', AD_K},
#endif
#if FEATURE_TROFF_NOFILL_ADJUST
    {'L', AD_LN},
    {'R', AD_RN},
    {'C', AD_CN},
#endif
};

static void
tr_ad(char **args)
{
  char *s     = args[1];
  int   known = 0;
  int   i, k;

  n_na = 0;
  if (!s)
    return;
  for (k = 0; k < NELEM(adjustments); k++)
    known |= adjustments[k].mode;
  if (isdigit((unsigned char)s[0])) {
    n_j = atoi(s) & known;
    return;
  }
  n_j = 0;
  for (i = 0; s[i]; i++)
    for (k = 0; k < NELEM(adjustments); k++)
      if (s[i] == adjustments[k].c)
        n_j |= adjustments[k].mode;
  /* if p is specified without l, r, and c, assume b */
  if (n_j & AD_P && !(n_j & AD_X))
    n_j |= AD_B;
}

static void
tr_tm(char **args)
{
  fprintf(stderr, "%s\n", args[1] ? args[1] : "");
}

static void
tr_so(char **args)
{
  if (args[1])
    in_so(args[1]);
}

static void
tr_nx(char **args)
{
  in_nx(args[1]);
}

#if FEATURE_TROFF_ARG_LISTS
static void
tr_shift(char **args)
{
  int n = args[1] ? atoi(args[1]) : 1;

  while (n-- >= 1)
    in_shift();
}
#endif

static void
tr_ex(char **args)
{
  (void)args;
  in_ex();
}

static void
tr_sy(char **args)
{
  if (args[1] && system(args[1]) < 0)
    weprintf("sy %s:", args[1]);
}

static void
tr_pc(char **args)
{
  setchar(c_pc, args[1], "");
}

static void
tr_tc(char **args)
{
  setchar(c_tc, args[1], "");
}

static void
tr_lc(char **args)
{
  setchar(c_lc, args[1], "");
}

static void
tr_hc(char **args)
{
  setchar(c_hc, args[1], "\\%");
}

static void
tr_tl(char **args)
{
  int c;

  (void)args;
  do {
    c = cp_next();
  } while (c == ' ' || c == '\t');
  cp_back(c);
  ren_tl(cp_next, cp_back);
  args_skipline();
}

static void
tr_ec(char **args)
{
  c_ec = args[1] ? args[1][0] : '\\';
}

static void
tr_cc(char **args)
{
  c_cc = args[1] ? args[1][0] : '.';
}

static void
tr_c2(char **args)
{
  c_c2 = args[1] ? args[1][0] : '\'';
}

static void
tr_eo(char **args)
{
  (void)args;
  c_ec = -1;
}

static void
tr_nh(char **args)
{
  (void)args;
  n_hy = 0;
}

static void
tr_hy(char **args)
{
  n_hy = args[1] ? eval_re(args[1], n_hy, '\0') : 1;
}

#if FEATURE_TROFF_HYPHEN_CODES
static void
tr_hlm(char **args)
{
  n_hlm = args[1] ? eval_re(args[1], n_hlm, '\0') : 0;
}
#endif

#if FEATURE_TROFF_HYPHEN_TUNE
static void
tr_hycost(char **args)
{
  n_hycost  = args[1] ? eval_re(args[1], n_hycost, '\0') : 0;
  n_hycost2 = args[2] ? eval_re(args[2], n_hycost2, '\0') : 0;
  n_hycost3 = args[3] ? eval_re(args[3], n_hycost3, '\0') : 0;
}

static void
tr_pmll(char **args)
{
  n_pmll     = args[1] ? eval_re(args[1], n_pmll, '\0') : 0;
  n_pmllcost = args[2] ? eval_re(args[2], n_pmllcost, '\0') : 100;
}
#endif

static void
tr_lg(char **args)
{
  if (args[1])
    n_lg = eval(args[1], '\0');
}

#if FEATURE_TROFF_KERN
static void
tr_kn(char **args)
{
  if (args[1])
    n_kn = eval(args[1], '\0');
}
#endif

#if FEATURE_TROFF_LONG_NAMES
static void
tr_cp(char **args)
{
  if (args[1])
    n_cp = atoi(args[1]);
}
#endif

static void
tr_ss(char **args)
{
  if (!args[1])
    return;
  n_ss  = eval_re(args[1], n_ss, 0);
  n_sss = n_ss;
#if FEATURE_TROFF_SENTENCE_SPACE
  if (args[2])
    n_sss = eval_re(args[2], n_sss, 0);
#endif
}

#if FEATURE_TROFF_SPACE_SHRINK
static void
tr_ssh(char **args)
{
  n_ssh = args[1] ? eval_re(args[1], n_ssh, 0) : 0;
}
#endif

static void
tr_cs(char **args)
{
  struct font *fn = argfont(args[1]);

  if (fn)
    font_setcs(fn, args[2] ? eval(args[2], 0) : 0, args[3] ? eval(args[3], 0) : 0);
}

static void
tr_bd(char **args)
{
  struct font *fn = argfont(args[1]);

  if (fn && strcmp("S", args[1]))
    font_setbd(fn, args[2] ? eval(args[2], 'u') : 0);
}

#if FEATURE_TROFF_FONT_ZOOM
static void
tr_fzoom(char **args)
{
  struct font *fn = argfont(args[1]);

  if (fn)
    font_setzoom(fn, args[2] ? eval(args[2], 0) : 0);
}
#endif

#if FEATURE_TROFF_TRACK_KERN
static void
tr_tkf(char **args)
{
  struct font *fn = argfont(args[1]);

  if (fn && args[5])
    font_track(fn, eval(args[2], 0), eval(args[3], 0), eval(args[4], 0), eval(args[5], 0));
}
#endif

#if FEATURE_TROFF_FONT_FEATURES
static void
tr_ff(char **args)
{
  struct font *fn = argfont(args[1]);
  int          i;

  for (i = 2; args[i]; i++)
    if (fn && args[i][0] && args[i][1])
      font_feat(fn, args[i] + 1, args[i][0] == '+');
}

static void
tr_ffsc(char **args)
{
  struct font *fn = argfont(args[1]);

  if (!fn)
    return;
  font_scrp(fn, args[2]);
  font_lang(fn, args[3]);
}

static void
tr_fmap(char **args)
{
  struct font *fn = argfont(args[1]);

  if (fn && args[2])
    font_map(fn, args[2], args[3]);
}
#endif

static int
nm_isnum(char *s)
{
  return strchr("0123456789+-(", *s) && strpbrk(s, "0123456789");
}

static void
tr_nm(char **args)
{
  if (!args[1]) {
    n_nm = 0;
    return;
  }
  n_nm = 1;
  if (nm_isnum(args[1]))
    n_ln = MAX(0, eval_re(args[1], n_ln, 0));
  if (args[2] && nm_isnum(args[2]))
    n_nM = MAX(1, eval(args[2], 0));
  if (args[3] && nm_isnum(args[3]))
    n_nS = MAX(0, eval(args[3], 0));
  if (args[4] && nm_isnum(args[4]))
    n_nI = MAX(0, eval(args[4], 0));
}

static void
tr_nn(char **args)
{
  n_nn = args[1] ? eval(args[1], 0) : 1;
}

static void
tr_it(char **args)
{
  if (args[2]) {
    n_it  = map(args[2]);
    n_itn = eval(args[1], 0);
  } else {
    n_it = 0;
  }
}

static void
tr_mc(char **args)
{
  char *s = args[1];

  if (s && charread(&s, c_mc) >= 0) {
    n_mc  = 1;
    n_mcn = args[2] ? eval(args[2], 'm') : SC_EM;
  } else {
    n_mc = 0;
  }
}

static void
tr_lf(char **args)
{
  if (args[1])
    in_lf(args[2], eval(args[1], 0));
}

#if FEATURE_TROFF_BLANK_MACROS
static void
tr_blm(char **args)
{
  tr_bm = args[1] ? map(args[1]) : -1;
}

static void
tr_lsm(char **args)
{
  tr_sm = args[1] ? map(args[1]) : -1;
}
#endif

#if FEATURE_TROFF_DEVICE_REQUEST
static void
tr_dv(char **args)
{
  if (args[1])
    out_x(args[1]);
}
#endif

/* a request runs f with the arguments args reads, which are words when it is NULL */
static struct cmd {
  char *id;
  void (*f)(char **args);
  void (*args)(struct sbuf *sbuf);
} cmds[] = {
    /* what diversions and rendering put into their own text */
    {TR_DIVBEG, tr_divbeg, NULL},
    {TR_DIVEND, tr_divend, NULL},
    {TR_DIVVS, tr_divvs, NULL},
    {TR_POPREN, tr_popren, NULL},

    {"ab", tr_ab, args_line},
    {"ad", tr_ad, NULL},
    {"af", tr_af, NULL},
    {"am", tr_de, args_name},
    {"as", tr_as, args_string},
    {"bd", tr_bd, NULL},
    {"bp", tr_bp, NULL},
    {"br", tr_br, NULL},
    {"c2", tr_c2, NULL},
    {"cc", tr_cc, NULL},
    {"ce", tr_ce, NULL},
    {"ch", tr_ch, NULL},
    {"cs", tr_cs, NULL},
    {"da", tr_di, NULL},
    {"de", tr_de, args_name},
    {"di", tr_di, NULL},
    {"ds", tr_ds, args_string},
    {"dt", tr_dt, NULL},
    {"ec", tr_ec, NULL},
    {"el", tr_el, args_none},
    {"em", tr_em, NULL},
    {"eo", tr_eo, NULL},
    {"ev", tr_ev, NULL},
    {"ex", tr_ex, NULL},
    {"fc", tr_fc, NULL},
    {"fi", tr_fi, NULL},
    {"fl", tr_br, NULL},
    {"fp", tr_fp, NULL},
    {"ft", tr_ft, NULL},
    {"hc", tr_hc, NULL},
    {"hw", tr_hw, NULL},
    {"hy", tr_hy, NULL},
    {"ie", tr_if, args_none},
    {"if", tr_if, args_none},
    {"ig", tr_ig, NULL},
    {"in", tr_in, NULL},
    {"it", tr_it, NULL},
    {"lc", tr_lc, NULL},
    {"lf", tr_lf, NULL},
    {"lg", tr_lg, NULL},
    {"ll", tr_ll, NULL},
    {"ls", tr_ls, NULL},
    {"lt", tr_lt, NULL},
    {"mc", tr_mc, NULL},
    {"mk", tr_mk, NULL},
    {"na", tr_na, NULL},
    {"ne", tr_ne, NULL},
    {"nf", tr_nf, NULL},
    {"nh", tr_nh, NULL},
    {"nm", tr_nm, NULL},
    {"nn", tr_nn, NULL},
    {"nr", tr_nr, args_name},
    {"ns", tr_ns, NULL},
    {"nx", tr_nx, NULL},
    {"os", tr_os, NULL},
    {"pc", tr_pc, NULL},
    {"pl", tr_pl, NULL},
    {"pn", tr_pn, NULL},
    {"po", tr_po, NULL},
    {"ps", tr_ps, NULL},
    {"rm", tr_rm, NULL},
    {"rn", tr_rn, NULL},
    {"rr", tr_rr, NULL},
    {"rs", tr_rs, NULL},
    {"rt", tr_rt, NULL},
    {"so", tr_so, NULL},
    {"sp", tr_sp, NULL},
    {"ss", tr_ss, NULL},
    {"sv", tr_sv, NULL},
    {"sy", tr_sy, args_line},
    {"ta", tr_ta, NULL},
    {"tc", tr_tc, NULL},
    {"ti", tr_ti, NULL},
    {"tl", tr_tl, args_none},
    {"tm", tr_tm, args_line},
    {"tr", tr_tr, args_line},
    {"vs", tr_vs, NULL},
    {"wh", tr_wh, NULL},

/* beyond the Unix originals */
#if FEATURE_TROFF_COMPAT_DEFINES
    {"am1", tr_de, args_name},
    {"as1", tr_as, args_string},
    {"de1", tr_de, args_name},
    {"ds1", tr_ds, args_string},
#endif
#if FEATURE_TROFF_BIDI
    {">>", tr_l2r, NULL},
    {"<<", tr_r2l, NULL},
#endif
#if FEATURE_TROFF_BLANK_MACROS
    {"blm", tr_blm, NULL},
    {"lsm", tr_lsm, NULL},
#endif
#if FEATURE_TROFF_CHAR_DEFINE
    {"char", tr_char, args_string},
    {"rchar", tr_rchar, NULL},
#endif
#if FEATURE_TROFF_FONT_CHAR_DEFINE
    {"ochar", tr_ochar, args_ochar},
#endif
#if FEATURE_TROFF_CHOP
    {"chop", tr_chop, args_name},
#endif
#if FEATURE_TROFF_COLOR
    {"cl", tr_cl, NULL},
#endif
#if FEATURE_TROFF_STRING_COPY
    {"co", tr_co, NULL},
    {"co+", tr_coa, NULL},
#endif
#if FEATURE_TROFF_STRING_FILES
    {"co<", tr_coi, args_string},
    {"co>", tr_coo, args_string},
#endif
#if FEATURE_TROFF_LONG_NAMES
    {"cp", tr_cp, NULL},
#endif
#if FEATURE_TROFF_DEVICE_REQUEST
    {"dv", tr_dv, args_line},
#endif
#if FEATURE_TROFF_SENTENCE_CHARS
    {"eos", tr_eos, NULL},
#endif
#if FEATURE_TROFF_ENV_COPY
    {"evc", tr_evc, NULL},
#endif
#if FEATURE_TROFF_FONT_FEATURES
    {"ff", tr_ff, NULL},
    {"ffsc", tr_ffsc, NULL},
    {"fmap", tr_fmap, NULL},
#endif
#if FEATURE_TROFF_FONT_SPECIAL
    {"fspecial", tr_fspecial, NULL},
#endif
#if FEATURE_TROFF_FTR
    {"ftr", tr_ftr, NULL},
#endif
#if FEATURE_TROFF_FONT_ZOOM
    {"fzoom", tr_fzoom, NULL},
#endif
#if FEATURE_TROFF_HYPHEN_CODES
    {"hcode", tr_hcode, NULL},
    {"hlm", tr_hlm, NULL},
    {"hpf", tr_hpf, NULL},
    {"hpfa", tr_hpfa, NULL},
#endif
#if FEATURE_TROFF_HYPHEN_TUNE
    {"hycost", tr_hycost, NULL},
    {"hydash", tr_hydash, NULL},
    {"hystop", tr_hystop, NULL},
    {"pmll", tr_pmll, NULL},
#endif
#if FEATURE_TROFF_INDENT_RIGHT
    {"in2", tr_in2, NULL},
    {"ti2", tr_ti2, NULL},
#endif
#if FEATURE_TROFF_KERN
    {"kn", tr_kn, NULL},
#endif
#if FEATURE_TROFF_ARG_LISTS
    {"shift", tr_shift, NULL},
#endif
#if FEATURE_TROFF_SPACE_SHRINK
    {"ssh", tr_ssh, NULL},
#endif
#if FEATURE_TROFF_TRACK_KERN
    {"tkf", tr_tkf, NULL},
#endif
};

static char *
dotted(char *name, int dot)
{
  char *out = emalloc(strlen(name) + 2);
  out[0]    = dot;
  strcpy(out + 1, name);
  return out;
}

/* execute a built-in request */
void
tr_req(int reg, char **args)
{
  struct cmd *req = str_dget(reg);
  if (req)
    req->f(args);
}

/* interpolate a macro for tr_nextreq() */
static void
tr_nextreq_exec(char *mac, char *arg0, int readargs)
{
  char       *args[NARGS + 3] = {arg0};
  struct cmd *req             = str_dget(map(mac));
  char       *str             = str_get(map(mac));
  struct sbuf sbuf;
  sbuf_init(&sbuf);
  if (readargs) {
    if (req && req->args)
      req->args(&sbuf);
    if (req && !req->args)
      args_words(&sbuf);
    if (!req)
      args_macro(&sbuf);
    args_split(&sbuf, args + 1);
  }
  if (str)
    in_push(str, args);
  if (!str && req)
    req->f(args);
  sbuf_done(&sbuf);
}

/* read the next troff request; return zero if a request was executed. */
int
tr_nextreq(void)
{
  char *mac;
  char *arg0 = NULL;
  int   c;
  if (!tr_nl)
    return 1;
  c = cp_next();
  /* transparent line indicator */
  if (c == c_ec) {
    int c2 = cp_next();
    if (c2 == '!') {
      char       *args[NARGS + 3] = {"\\!"};
      struct sbuf sbuf;
      sbuf_init(&sbuf);
      args_line(&sbuf);
      args_split(&sbuf, args + 1);
      tr_transparent(args);
      sbuf_done(&sbuf);
      return 0;
    }
    cp_back(c2);
  }
  /* not a request, a blank line, or a line with leading spaces */
  if (c < 0 || (c != c_cc && c != c_c2 && (c != '\n' || tr_bm < 0) && (c != ' ' || tr_sm < 0))) {
    cp_back(c);
    return 1;
  }
  cp_reqbeg();
  if (c == '\n') { /* blank line macro */
    mac  = estrdup(map_name(tr_bm));
    arg0 = dotted(mac, '.');
    tr_nextreq_exec(mac, arg0, 0);
  } else if (c == ' ') { /* leading space macro */
    int i;

    mac = estrdup(map_name(tr_sm));
    for (i = 0; c == ' '; i++)
      c = cp_next();
    cp_back(c);
    n_lsn = i;
    arg0  = dotted(mac, '.');
    tr_nextreq_exec(mac, arg0, 0);
  } else {
    mac  = args_readname(n_cp);
    arg0 = dotted(mac, c);
    tr_nextreq_exec(mac, arg0, 1);
  }
  free(arg0);
  free(mac);
  return 0;
}

int
tr_next(void)
{
  int c;
  while (!tr_nextreq())
    ;
  c     = cp_next();
  tr_nl = c == '\n' || c < 0;
  return c;
}

void
tr_init(void)
{
  int i;

  for (i = 0; i < NELEM(cmds); i++)
    str_dset(map(cmds[i].id), &cmds[i]);
  chmap_init();
}

void
tr_done(void)
{
  chmap_done();
}
