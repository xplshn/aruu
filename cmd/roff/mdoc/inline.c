/* see LICENSE file for copyright and license details */
/* the macros which stand within a line and may call one another: fonts, quotes, references and
 * the names of things */
#include <stdlib.h>
#include <string.h>

#include "mdoc.h"

enum kind {
  WORD,    /* its arguments, in a font */
  ENCLOSE, /* the rest of the line, between two marks */
  OPEN,    /* a mark which the next word follows at once */
  CLOSE,   /* a mark which follows at once */
  OTHER
};

struct macro {
  const char *name;
  enum kind   kind;
  char        font;
  const char *open, *close;
};

static const struct macro macros[] = {
    {"Ac", CLOSE, 'R', NULL, "\\(ra"},      {"Ad", WORD, 'I', NULL, NULL},
    {"An", WORD, 'R', NULL, NULL},          {"Ao", OPEN, 'R', "\\(la", NULL},
    {"Ap", OTHER, 'R', NULL, NULL},         {"Aq", ENCLOSE, 'R', "\\(la", "\\(ra"},
    {"Ar", WORD, 'I', NULL, NULL},          {"At", OTHER, 'R', NULL, NULL},
    {"Bc", CLOSE, 'R', NULL, "]"},          {"Bo", OPEN, 'R', "[", NULL},
    {"Bq", ENCLOSE, 'R', "[", "]"},         {"Brc", CLOSE, 'R', NULL, "}"},
    {"Bro", OPEN, 'R', "{", NULL},          {"Brq", ENCLOSE, 'R', "{", "}"},
    {"Bsx", OTHER, 'R', "BSD/OS", NULL},    {"Bx", OTHER, 'R', NULL, NULL},
    {"Cd", WORD, 'B', NULL, NULL},          {"Cm", WORD, 'B', NULL, NULL},
    {"Dc", CLOSE, 'R', NULL, "\\(rq"},      {"Do", OPEN, 'R', "\\(lq", NULL},
    {"Dq", ENCLOSE, 'R', "\\(lq", "\\(rq"}, {"Dv", WORD, 'R', NULL, NULL},
    {"Dx", OTHER, 'R', "DragonFly", NULL},  {"Ec", OTHER, 'R', NULL, NULL},
    {"Em", WORD, 'I', NULL, NULL},          {"En", ENCLOSE, 'R', NULL, NULL},
    {"Eo", OTHER, 'R', NULL, NULL},         {"Er", WORD, 'R', NULL, NULL},
    {"Es", OTHER, 'R', NULL, NULL},         {"Ev", WORD, 'R', NULL, NULL},
    {"Fa", OTHER, 'I', NULL, NULL},         {"Fc", OTHER, 'R', NULL, NULL},
    {"Fd", OTHER, 'B', NULL, NULL},         {"Fl", WORD, 'B', NULL, NULL},
    {"Fn", OTHER, 'B', NULL, NULL},         {"Fo", OTHER, 'B', NULL, NULL},
    {"Fr", WORD, 'R', NULL, NULL},          {"Ft", OTHER, 'I', NULL, NULL},
    {"Fx", OTHER, 'R', "FreeBSD", NULL},    {"Hf", WORD, 'I', NULL, NULL},
    {"Ic", WORD, 'B', NULL, NULL},          {"In", OTHER, 'B', NULL, NULL},
    {"Lb", OTHER, 'R', NULL, NULL},         {"Li", WORD, 'R', NULL, NULL},
    {"Lk", OTHER, 'I', NULL, NULL},         {"Ms", WORD, 'B', NULL, NULL},
    {"Mt", WORD, 'I', NULL, NULL},          {"Nm", WORD, 'B', NULL, NULL},
    {"No", WORD, 'R', NULL, NULL},          {"Ns", OTHER, 'R', NULL, NULL},
    {"Nx", OTHER, 'R', "NetBSD", NULL},     {"Oc", CLOSE, 'R', NULL, "]"},
    {"Oo", OPEN, 'R', "[", NULL},           {"Op", ENCLOSE, 'R', "[", "]"},
    {"Ot", OTHER, 'I', NULL, NULL},         {"Ox", OTHER, 'R', "OpenBSD", NULL},
    {"Pa", WORD, 'I', NULL, NULL},          {"Pc", CLOSE, 'R', NULL, ")"},
    {"Pf", OTHER, 'R', NULL, NULL},         {"Po", OPEN, 'R', "(", NULL},
    {"Pq", ENCLOSE, 'R', "(", ")"},         {"Qc", CLOSE, 'R', NULL, "\\(dq"},
    {"Ql", ENCLOSE, 'R', "\\(oq", "\\(cq"}, {"Qo", OPEN, 'R', "\\(dq", NULL},
    {"Qq", ENCLOSE, 'R', "\\(dq", "\\(dq"}, {"Sc", CLOSE, 'R', NULL, "\\(cq"},
    {"So", OPEN, 'R', "\\(oq", NULL},       {"Sq", ENCLOSE, 'R', "\\(oq", "\\(cq"},
    {"St", OTHER, 'R', NULL, NULL},         {"Sx", WORD, 'R', NULL, NULL},
    {"Sy", WORD, 'B', NULL, NULL},          {"Ta", OTHER, 'R', NULL, NULL},
    {"Tn", WORD, 'R', NULL, NULL},          {"Ux", OTHER, 'R', "UNIX", NULL},
    {"Va", WORD, 'I', NULL, NULL},          {"Vt", OTHER, 'I', NULL, NULL},
    {"Xc", OTHER, 'R', NULL, NULL},         {"Xo", OTHER, 'R', NULL, NULL},
    {"Xr", OTHER, 'R', NULL, NULL},
};

/* the standards .St names */
static const struct {
  const char *key, *name;
} standards[] = {
    {"-ansiC", "ANSI X3.159-1989 (\\(lqANSI C89\\(rq)"},
    {"-ansiC-89", "ANSI X3.159-1989 (\\(lqANSI C89\\(rq)"},
    {"-isoC", "ISO/IEC 9899:1990 (\\(lqISO C90\\(rq)"},
    {"-isoC-90", "ISO/IEC 9899:1990 (\\(lqISO C90\\(rq)"},
    {"-isoC-99", "ISO/IEC 9899:1999 (\\(lqISO C99\\(rq)"},
    {"-isoC-2011", "ISO/IEC 9899:2011 (\\(lqISO C11\\(rq)"},
    {"-isoC-2023", "ISO/IEC 9899:2024 (\\(lqISO C23\\(rq)"},
    {"-p1003.1", "IEEE Std 1003.1 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.1-88", "IEEE Std 1003.1-1988 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.1-90", "ISO/IEC 9945-1:1990 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.1-96", "ISO/IEC 9945-1:1996 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.1-2001", "IEEE Std 1003.1-2001 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.1-2004", "IEEE Std 1003.1-2004 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.1-2008", "IEEE Std 1003.1-2008 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.1-2024", "IEEE Std 1003.1-2024 (\\(lqPOSIX.1\\(rq)"},
    {"-p1003.2", "IEEE Std 1003.2 (\\(lqPOSIX.2\\(rq)"},
    {"-p1003.2-92", "IEEE Std 1003.2-1992 (\\(lqPOSIX.2\\(rq)"},
    {"-susv1", "Version 1 of the Single UNIX Specification (\\(lqSUSv1\\(rq)"},
    {"-susv2", "Version 2 of the Single UNIX Specification (\\(lqSUSv2\\(rq)"},
    {"-susv3", "Version 3 of the Single UNIX Specification (\\(lqSUSv3\\(rq)"},
    {"-susv4", "Version 4 of the Single UNIX Specification (\\(lqSUSv4\\(rq)"},
    {"-svid4", "System V Interface Definition, Fourth Edition (\\(lqSVID4\\(rq)"},
    {"-xbd5", "X/Open Base Definitions Issue 5 (\\(lqXBD5\\(rq)"},
    {"-xcu5", "X/Open Commands and Utilities Issue 5 (\\(lqXCU5\\(rq)"},
    {"-xpg3", "X/Open Portability Guide Issue 3 (\\(lqXPG3\\(rq)"},
    {"-xpg4", "X/Open Portability Guide Issue 4 (\\(lqXPG4\\(rq)"},
    {"-xpg4.2", "X/Open Portability Guide Issue 4, Version 2 (\\(lqXPG4.2\\(rq)"},
    {"-xsh5", "X/Open System Interfaces and Headers Issue 5 (\\(lqXSH5\\(rq)"},
    {"-ieee754", "IEEE Std 754-1985"},
    {"-iso8601", "ISO 8601"},
};

static int
bycall(const void *key, const void *m)
{
  return strcmp(key, ((const struct macro *)m)->name);
}

static const struct macro *
lookup(const struct tok *t)
{
  if (t->quoted)
    return NULL;
  return bsearch(t->s, macros, LEN(macros), sizeof(macros[0]), bycall);
}

int
ismacro(const struct tok *t)
{
  return lookup(t) != NULL;
}

int
isclosing(const struct tok *t)
{
  return !t->quoted && *t->s && !t->s[1] && strchr(".,:;)]?!", *t->s);
}

int
isopening(const struct tok *t)
{
  return !t->quoted && (!strcmp(t->s, "(") || !strcmp(t->s, "["));
}

/* one argument: punctuation stands outside the font of the macro */
static void
argument(struct doc *d, const struct tok *t, char font, const char *prefix)
{
  if (isclosing(t))
    out_close(d, t->s);
  else if (isopening(t))
    out_open(d, t->s);
  else if (!t->quoted && !strcmp(t->s, "|"))
    out_word(d, t->s);
  else
    out_font(d, font, prefix, t->s);
}

/* whether the argument at i is a word of its own: no punctuation and no macro */
static int
isword(const struct tok *t, int i, int n)
{
  return i < n && !isclosing(&t[i]) && !lookup(&t[i]);
}

void
synopsis_break(struct doc *d, enum synopsis kind, const char *name)
{
  if (d->section != SEC_SYNOPSIS || d->tag)
    return;
  if (kind == SYN_NAME) {
    /* each command hangs: the lines which follow it are indented past its name */
    if (d->synopsis == SYN_NAME)
      out_request(d, ".PD 0");
    out_request(d, ".HP %dn", (int)strlen(name) + 1);
    if (d->synopsis == SYN_NAME)
      out_request(d, ".PD");
  } else if (d->synopsis == SYN_NAME) {
    out_request(d, ".PP"); /* which ends the hanging */
  } else if (d->synopsis != SYN_NONE) {
    if (kind == d->synopsis || (kind == SYN_FUNCTION && d->synopsis == SYN_TYPE))
      out_request(d, ".br");
    else
      out_request(d, ".sp");
  }
  d->synopsis = kind;
}

static void
words(struct doc *d, const struct macro *m, struct tok *t, int *i, int n)
{
  int fl = !strcmp(m->name, "Fl");

  while (*i < n && isopening(&t[*i]))
    out_open(d, t[(*i)++].s);
  if (!strcmp(m->name, "Nm")) {
    if (isword(t, *i, n) && !d->name)
      d->name = estrdup(t[*i].s);
    if (*i == 1 && (d->name || isword(t, *i, n))) /* it begins a line of a synopsis */
      synopsis_break(d, SYN_NAME, isword(t, *i, n) ? t[*i].s : d->name);
  }
  if (!strcmp(m->name, "An") && d->section == SEC_AUTHORS && d->split && d->authors++)
    out_request(d, ".br");
  if (!isword(t, *i, n)) {
    if (fl) {
      out_font(d, m->font, "\\-", "");
      if (*i < n && !isclosing(&t[*i]))
        out_nospace(d);
    } else if (!strcmp(m->name, "Ar")) {
      out_font(d, m->font, "", "file ...");
    } else if (!strcmp(m->name, "Nm") && d->name) {
      out_font(d, m->font, "", d->name);
    } else if (!strcmp(m->name, "Pa")) {
      out_font(d, m->font, "", "\\(ti");
    }
  }
  for (; *i < n && !lookup(&t[*i]); (*i)++)
    argument(d, &t[*i], m->font, fl ? "\\-" : "");
}

/* the trailing punctuation of a line stands outside what encloses it */
static int
beforepunct(const struct tok *t, int i, int n)
{
  while (n > i && isclosing(&t[n - 1]))
    n--;
  return n;
}

/* the arguments of a function, from i to the next macro, apart from each other by commas */
static int
arguments(struct doc *d, struct tok *t, int i, int n, int *count)
{
  for (; i < n && !isclosing(&t[i]) && !lookup(&t[i]); i++) {
    if ((*count)++) {
      out_close(d, ",");
    }
    out_font(d, 'I', "", t[i].s);
  }
  return i;
}

static void
function_open(struct doc *d, const char *name)
{
  synopsis_break(d, SYN_FUNCTION, NULL);
  out_font(d, 'B', "", name);
  out_nospace(d);
  out_open(d, "(");
}

static void
function_close(struct doc *d)
{
  out_close(d, ")");
  if (d->section == SEC_SYNOPSIS && !d->tag) {
    out_close(d, ";");
    d->ended = 1;
  }
}

/* the name of a library of C: libc is the Standard C Library, any other is said by its name */
static void
library(struct doc *d, const char *lib)
{
  struct sbuf sb;

  sbuf_init(&sb);
  if (!strcmp(lib, "libc"))
    sbuf_append(&sb, "Standard C Library (libc, \\-lc)");
  else
    sbuf_printf(
        &sb, "library \\(lq%s\\(rq (%s, \\-l%s)", lib, lib, strncmp(lib, "lib", 3) ? lib : lib + 3
    );
  out_word(d, sbuf_buf(&sb));
  sbuf_done(&sb);
}

/* the releases of the systems of AT&T */
static void
att(struct doc *d, struct tok *t, int *i, int n)
{
  const char *v = isword(t, *i, n) ? t[*i].s : NULL;

  if (v && v[0] == 'v' && v[1]) {
    out_word(d, "Version");
    out_word(d, v + 1);
    out_word(d, "AT&T UNIX");
    (*i)++;
  } else if (v && (!strcmp(v, "III") || !strncmp(v, "V", 1))) {
    out_word(d, "AT&T System");
    out_word(d, v);
    out_word(d, "UNIX");
    (*i)++;
  } else {
    out_word(d, "AT&T UNIX");
    if (v && !strcmp(v, "32v")) {
      out_word(d, "32v");
      (*i)++;
    }
  }
}

static void
berkeley(struct doc *d, struct tok *t, int *i, int n)
{
  struct sbuf sb;

  sbuf_init(&sb);
  if (isword(t, *i, n))
    sbuf_append(&sb, t[(*i)++].s);
  sbuf_append(&sb, "BSD");
  if (isword(t, *i, n))
    sbuf_printf(&sb, "\\-%s", t[(*i)++].s);
  out_word(d, sbuf_buf(&sb));
  sbuf_done(&sb);
}

static int
other(struct doc *d, const struct macro *m, struct tok *t, int i, int n)
{
  const char *name = m->name;
  size_t      k;

  if (!strcmp(name, "Ns")) {
    out_nospace(d);
  } else if (!strcmp(name, "Pf")) {
    if (i < n)
      out_open(d, t[i++].s);
  } else if (!strcmp(name, "Ap")) {
    out_nospace(d);
    out_open(d, "\\(aq");
  } else if (!strcmp(name, "Xo")) {
    d->join++;
  } else if (!strcmp(name, "Xc")) {
    d->join -= d->join > 0;
  } else if (!strcmp(name, "Es")) { /* the marks .En encloses with from here on */
    free(d->es_open);
    free(d->es_close);
    d->es_open  = estrdup(i < n ? t[i++].s : ""); /* marks, even when punctuation */
    d->es_close = estrdup(i < n ? t[i++].s : "");
  } else if (!strcmp(name, "Eo")) {
    out_open(d, i < n ? t[i++].s : "");
  } else if (!strcmp(name, "Ec")) {
    out_close(d, i < n ? t[i++].s : "");
  } else if (!strcmp(name, "Ta")) {
    column_cell(d);
  } else if (!strcmp(name, "Xr")) {
    if (isword(t, i, n)) {
      out_word(d, t[i++].s);
      if (isword(t, i, n)) {
        struct sbuf sb;

        sbuf_init(&sb);
        sbuf_printf(&sb, "(%s)", t[i++].s);
        out_nospace(d);
        out_word(d, sbuf_buf(&sb));
        sbuf_done(&sb);
      }
    }
  } else if (!strcmp(name, "Fn")) {
    int count = 0;

    if (i < n) {
      function_open(d, t[i++].s);
      i = arguments(d, t, i, n, &count);
      function_close(d);
    }
  } else if (!strcmp(name, "Fo")) {
    if (i < n) {
      function_open(d, t[i++].s);
      d->args = 1;
    }
  } else if (!strcmp(name, "Fa")) {
    if (d->args) {
      int count = d->args - 1;

      i       = arguments(d, t, i, n, &count);
      d->args = count + 1;
    } else {
      for (; i < n && !lookup(&t[i]); i++)
        argument(d, &t[i], m->font, "");
    }
  } else if (!strcmp(name, "Fc")) {
    d->args = 0;
    function_close(d);
  } else if (!strcmp(name, "Fd") || !strcmp(name, "Ft") || !strcmp(name, "Vt")
             || !strcmp(name, "Ot")) {
    if (i == 1)
      synopsis_break(
          d,
          name[0] == 'V'   ? SYN_VARIABLE
          : name[1] == 't' ? SYN_TYPE
                           : SYN_INCLUDE,
          NULL
      );
    for (; i < n && !lookup(&t[i]); i++)
      argument(d, &t[i], m->font, "");
  } else if (!strcmp(name, "In")) {
    if (isword(t, i, n)) {
      if (d->section == SEC_SYNOPSIS) {
        synopsis_break(d, SYN_INCLUDE, NULL);
        out_font(d, 'B', "", "#include");
      }
      out_open(d, "<");
      out_font(d, d->section == SEC_SYNOPSIS ? 'B' : 'I', "", t[i++].s);
      out_close(d, ">");
      d->ended |= d->section == SEC_SYNOPSIS;
    }
  } else if (!strcmp(name, "Lk")) {
    const char *url = isword(t, i, n) ? t[i++].s : NULL;
    int         e   = beforepunct(t, i, n), j;

    for (j = i; j < e; j++)
      out_font(d, 'I', "", t[j].s);
    if (url) {
      if (i < e)
        out_close(d, ":");
      out_word(d, url);
    }
    i = e;
  } else if (!strcmp(name, "Lb")) {
    if (isword(t, i, n)) {
      if (d->section == SEC_SYNOPSIS)
        out_request(d, ".br");
      library(d, t[i++].s);
    }
  } else if (!strcmp(name, "St")) {
    if (i < n) {
      for (k = 0; k < LEN(standards) && strcmp(standards[k].key, t[i].s); k++)
        ;
      out_word(d, k < LEN(standards) ? standards[k].name : t[i].s);
      i++;
    }
  } else if (!strcmp(name, "At")) {
    att(d, t, &i, n);
  } else if (!strcmp(name, "Bx")) {
    berkeley(d, t, &i, n);
  } else { /* a system and its release */
    out_word(d, m->open);
    if (isword(t, i, n))
      out_word(d, t[i++].s);
  }
  return i;
}

/* sets the words from i to n, calling the macros among them */
void
run(struct doc *d, struct tok *t, int i, int n)
{
  while (i < n) {
    const struct macro *m = lookup(&t[i]);

    if (!m) {
      argument(d, &t[i++], 'R', "");
      continue;
    }
    i++;
    switch (m->kind) {
      case WORD:
        words(d, m, t, &i, n);
        break;
      case ENCLOSE: {
        const char *open = m->open, *close = m->close;
        int         e, mail;

        if (!open) { /* .En, as .Es said */
          open  = d->es_open ? d->es_open : "";
          close = d->es_close ? d->es_close : "";
        }
        while (i < n && isopening(&t[i]))
          out_open(d, t[i++].s);
        e = beforepunct(t, i, n);
        /* an address stands in the brackets a mail program understands */
        mail = !strcmp(m->name, "Aq") && i < e && !strcmp(t[i].s, "Mt");
        out_open(d, mail ? "<" : open);
        run(d, t, i, e);
        out_close(d, mail ? ">" : close);
        for (i = e; i < n; i++)
          out_close(d, t[i].s);
        break;
      }
      case OPEN:
        out_open(d, m->open);
        break;
      case CLOSE:
        out_close(d, m->close);
        break;
      case OTHER:
        i = other(d, m, t, i, n);
        break;
    }
  }
}
