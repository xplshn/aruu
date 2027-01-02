/* see LICENSE file for copyright and license details */
/* reads a table: its options, the format lines and the data */
#include <ctype.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdnoreturn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "tbl.h"

/* says what is wrong and in which line, and ends */
static noreturn void
bad(const struct input *in, const char *fmt, ...)
{
  char    why[256];
  va_list ap;

  va_start(ap, fmt);
  vsnprintf(why, sizeof(why), fmt, ap);
  va_end(ap);
  eprintf("%s:%ld: %s", in->name, in->line, why);
}

int
input_line(struct input *in)
{
  ssize_t n = getline(&in->s, &in->size, in->f);

  if (n < 0) {
    if (ferror(in->f))
      eprintf("read %s:", in->name);
    return 0;
  }
  if (n && in->s[n - 1] == '\n')
    in->s[n - 1] = '\0';
  in->line++;
  return 1;
}

static void
need_line(struct input *in)
{
  if (!input_line(in))
    bad(in, "the table does not end with .TE\n");
}

/* the words of the first line when it ends in a semicolon */
static void
options(struct table *t, struct input *in, char *s)
{
  static const struct {
    const char *name;
    size_t      flag;
  } flags[] = {
      {"center", offsetof(struct table, center)},
#if FEATURE_TBL_SYNONYMS
      {"centre", offsetof(struct table, center)},
#endif
      {"expand", offsetof(struct table, expand)},
      {"box", offsetof(struct table, box)},
#if FEATURE_TBL_SYNONYMS
      {"frame", offsetof(struct table, box)},
#endif
      {"allbox", offsetof(struct table, allbox)},
      {"doublebox", offsetof(struct table, doublebox)},
#if FEATURE_TBL_SYNONYMS
      {"doubleframe", offsetof(struct table, doublebox)},
#endif
  };
  while (*s) {
    char  *name, *arg = NULL;
    size_t i, n;

    s += strspn(s, " \t,;");
    if (!*s)
      break;
    name = s;
    n    = strcspn(s, " \t,;(");
    s += n;
    s += strspn(s, " \t");
    if (*s == '(') {
      arg = ++s;
      s += strcspn(s, ")");
      if (!*s)
        bad(in, "an option lacks its )\n");
      *s++ = '\0';
    }
    name[n] = '\0';
    for (i = 0; i < n; i++)
      name[i] = tolower((unsigned char)name[i]);
    for (i = 0; i < LEN(flags) && strcmp(flags[i].name, name); i++)
      ;
    if (i < LEN(flags)) {
      *(int *)((char *)t + flags[i].flag) = 1;
    } else if (!strcmp(name, "tab") && arg && *arg) {
      t->tab = (unsigned char)*arg;
#if FEATURE_TBL_DECIMALPOINT
    } else if (!strcmp(name, "decimalpoint") && arg && *arg) {
      t->point = (unsigned char)*arg;
#endif
    } else if (!strcmp(name, "linesize") && arg && *arg && strlen(arg) < sizeof(t->linesize)
               && strspn(arg, "0123456789.") == strlen(arg)) {
      strlcpy(t->linesize, arg, sizeof(t->linesize));
    } else if (!strcmp(name, "delim") && arg && strlen(arg) == 2) {
      strlcpy(t->delim, arg, sizeof(t->delim));
#if FEATURE_TBL_NOSPACES
    } else if (!strcmp(name, "nospaces")) {
      t->nospaces = 1;
#endif
#if FEATURE_TBL_NOWARN
    } else if (!strcmp(name, "nowarn")) {
      t->nowarn = 1;
#endif
#if FEATURE_TBL_NOKEEP
    } else if (!strcmp(name, "nokeep")) { /* rows are kept whole without diversions as it is */
#endif
    } else {
      bad(in, "no table option is called %s, or its argument is wrong\n", name);
    }
  }
}

static void
widen(struct table *t, int n)
{
  int i;

  if (n <= t->ncol)
    return;
  t->col = ereallocarray(t->col, n, sizeof(t->col[0]));
  for (i = t->ncol; i < n; i++) {
    memset(&t->col[i], 0, sizeof(t->col[i]));
    t->col[i].sep = 3;
  }
  t->ncol = n;
}

static struct format *
new_format(struct table *t)
{
  struct format *f;

  t->fmt = ereallocarray(t->fmt, t->nfmt + 1, sizeof(t->fmt[0]));
  f      = &t->fmt[t->nfmt++];
  f->n   = 0;
  f->key = NULL;
  f->bar = ecalloc(1, sizeof(f->bar[0]));
  return f;
}

/* the argument of a modifier: in parentheses, or up to max characters which ok takes */
static void
modarg(struct input *in, const char **s, char *dst, size_t size, size_t max, const char *ok)
{
  const char *p = *s;
  size_t      n;

  while (*p == ' ')
    p++;
  if (*p == '(') {
    n = strcspn(++p, ")");
    if (!p[n])
      bad(in, "a modifier lacks its )\n");
    *s = p + n + 1;
  } else {
    n = strspn(p, ok);
    // a point which ends what was taken ends the format, and is no part of a number
    if (n && p[n - 1] == '.')
      n--;
    if (n > max)
      n = max;
    *s = p + n;
  }
  if (n >= size)
    bad(in, "the argument of a modifier is too long\n");
  memcpy(dst, p, n);
  dst[n] = '\0';
}

/* reads format lines up to the one which ends in a point */
static void
formats(struct table *t, struct input *in, const char *s)
{
  static const char digits[] = "+-0123456789";
  static const char names[]  = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  struct format    *f        = new_format(t);

  for (;;) {
    struct key *k = f->n ? &f->key[f->n - 1] : NULL;
    int         c = (unsigned char)*s;

    if (!c || c == ',' || c == '.') {
      if (f->n) {
        widen(t, f->n);
        if (c != '.')
          f = new_format(t);
      }
      if (c == '.')
        break;
      if (!c) {
        need_line(in);
        s = in->s;
      } else {
        s++;
      }
      continue;
    }
    s++;
    if (c == ' ' || c == '\t')
      continue;
    if (c == '|') {
      f->bar[f->n]++;
      continue;
    }
    if (strchr("lLrRcCnNaAsS^-_=", c)) {
      f->key = ereallocarray(f->key, f->n + 1, sizeof(f->key[0]));
      f->bar = ereallocarray(f->bar, f->n + 2, sizeof(f->bar[0]));
      memset(&f->key[f->n], 0, sizeof(f->key[0]));
      f->key[f->n].type = c == '_' ? '-' : tolower(c);
      f->bar[++f->n]    = 0;
      continue;
    }
    if (!k)
      bad(in, "a format starts with %c, which is no kind of column\n", c);
    if (isdigit(c)) {
      int n = c - '0';

      while (isdigit((unsigned char)*s))
        n = n * 10 + *s++ - '0';
      widen(t, f->n);
      t->col[f->n - 1].sep = n;
      continue;
    }
    widen(t, f->n);
    switch (tolower(c)) {
      case 'b':
        strlcpy(k->font, "B", sizeof(k->font));
        break;
      case 'i':
        strlcpy(k->font, "I", sizeof(k->font));
        break;
      case 'f':
        modarg(in, &s, k->font, sizeof(k->font), 2, names);
        break;
      case 'p':
        modarg(in, &s, k->size, sizeof(k->size), 3, digits);
        break;
      case 'w':
        modarg(in, &s, t->col[f->n - 1].width, sizeof(t->col[0].width), 31, "0123456789.icpPnmv");
        t->col[f->n - 1].expand = 0;
        break;
      case 'v':
        modarg(in, &s, k->vs, sizeof(k->vs), 3, digits);
        break;
#if FEATURE_TBL_CELL_MACRO
      case 'm':
        modarg(in, &s, k->macro, sizeof(k->macro), 2, names);
        break;
#endif
      case 'e':
        t->col[f->n - 1].equal  = 1;
        t->col[f->n - 1].expand = 0;
        break;
      case 'x':
        t->col[f->n - 1].expand = 1;
        t->col[f->n - 1].equal  = 0;
        *t->col[f->n - 1].width = '\0';
        break;
      case 't':
        k->top = 1;
        break;
#if FEATURE_TBL_BOTTOM_SPAN
      case 'd':
        k->bottom = 1;
        break;
#endif
      case 'u':
        k->up = 1;
        break;
      case 'z':
        k->zero = 1;
        break;
      default:
        bad(in, "no column modifier is called %c\n", c);
    }
  }
  if (!t->ncol)
    bad(in, "the format names no column\n");
}

/* the number of characters of the escape at s, which holds no point */
static size_t
escape(const char *s)
{
  size_t n = 2;

  if (!s[1])
    return 1;
  if (strchr("fs*n", s[1])) {
    if (s[1] == 's' && s[n] && strchr("+-", s[n]))
      n++;
    if (s[n] == '(')
      return n + strnlen(s + n, 3);
    if (s[n] == '[')
      return n + strcspn(s + n, "]") + (s[n + strcspn(s + n, "]")] != '\0');
    return s[n] ? n + 1 : n;
  }
  if (s[1] == '(')
    return strnlen(s, 4);
  return 2;
}

/* where a number has its point: after \&, before the last point beside a digit, or after its last
 * digit. -1 when it has none */
static int
numsplit(const char *s, const struct table *t)
{
  int dot = -1, end = -1;
  int i;

  for (i = 0; s[i]; i++) {
    if (*t->delim && s[i] == t->delim[0]) {
      const char *close = strchr(s + i + 1, t->delim[1]);

      if (close) {
        i = (int)(close - s);
        continue;
      }
    }
    if (s[i] == '\\') {
      if (s[i + 1] == '&')
        return i;
      i += escape(s + i) - 1;
      continue;
    }
    if ((unsigned char)s[i] == t->point
        && (isdigit((unsigned char)s[i + 1]) || (i && isdigit((unsigned char)s[i - 1]))))
      dot = i;
    if (isdigit((unsigned char)s[i]))
      end = i + 1;
  }
  return dot >= 0 ? dot : end;
}

static void
set_cell(struct table *t, struct cell *c, char *text)
{
  c->split = -1;
  if (!strcmp(text, "_") || !strcmp(text, "=")) {
    c->type = CELL_RULE;
    c->rule = *text == '=' ? 2 : 1;
  } else if (!strcmp(text, "\\_") || !strcmp(text, "\\=")) {
    c->type = CELL_SHORT;
    c->rule = text[1] == '=' ? 2 : 1;
  } else if (!strcmp(text, "\\^")) {
    c->type = CELL_ABOVE;
  } else if (!strncmp(text, "\\R", 2) && text[2]) {
    c->type = CELL_FILL;
    c->text = estrdup(text + 2);
  } else if (*text) {
    c->type = CELL_TEXT;
    c->text = estrdup(text);
    if (c->key.type == 'n')
      c->split = numsplit(text, t);
  }
}

static struct row *
new_row(struct table *t, int type)
{
  struct row *r;

  if (t->nrow == t->rowsz) {
    t->rowsz = t->rowsz ? 2 * t->rowsz : 32;
    t->row   = ereallocarray(t->row, t->rowsz, sizeof(t->row[0]));
  }
  r = &t->row[t->nrow++];
  memset(r, 0, sizeof(*r));
  r->type = type;
  return r;
}

/* whether a format line draws a rule and takes no data: 1, 2 for a double one, 0 else */
static int
rule_format(const struct format *f)
{
  int i, rule = 1;

  for (i = 0; i < f->n; i++) {
    if (f->key[i].type != '-' && f->key[i].type != '=')
      return 0;
    if (f->key[i].type == '=')
      rule = 2;
  }
  return f->n ? rule : 0;
}

/* a line of data which ends in a backslash goes on in the next one */
static void
continued(struct input *in)
{
  for (;;) {
    size_t n = strlen(in->s), slashes = 0, more;
    char  *head;

    while (slashes < n && in->s[n - 1 - slashes] == '\\')
      slashes++;
    if (!(slashes & 1))
      return;
    head = estrndup(in->s, n - 1);
    need_line(in);
    more = strlen(in->s);
    head = ereallocarray(head, n + more, 1);
    memcpy(head + n - 1, in->s, more + 1);
    free(in->s);
    in->s    = head;
    in->size = n + more;
  }
}

/* the text of a block, from the line after T{ to the line which starts with T}. what follows T}
 * there is left at *rest */
static char *
block(struct input *in, char **rest)
{
  struct sbuf sb;

  sbuf_init(&sb);
  for (;;) {
    need_line(in);
    if (!strncmp(in->s, "T}", 2))
      break;
    sbuf_append(&sb, in->s);
    sbuf_add(&sb, '\n');
  }
  continued(in); /* the fields after it are a line of data as any */
  *rest = in->s + 2;
  sbuf_add(&sb, '\0');
  return sbuf_buf(&sb);
}

static char *
trim(char *s)
{
  size_t n;

  s += strspn(s, " ");
  for (n = strlen(s); n && s[n - 1] == ' '; n--)
    s[n - 1] = '\0';
  return s;
}

/* whether the row read last is the first of data */
static int
first_data(const struct table *t)
{
  int i;

  for (i = 0; i < t->nrow - 1; i++)
    if (t->row[i].type == ROW_DATA)
      return 0;
  return 1;
}

/* a line of data: its fields, by the format line f */
static void
data(struct table *t, struct input *in, const struct format *f)
{
  struct row *r    = new_row(t, ROW_DATA);
  char       *copy = estrdup(in->s), *s = copy;
  int         i;

  r->cell = ecalloc(t->ncol, sizeof(r->cell[0]));
  r->bar  = ecalloc(t->ncol + 1, sizeof(r->bar[0]));
  for (i = 0; i <= f->n; i++)
    r->bar[i < f->n ? i : t->ncol] = f->bar[i];
  for (i = 0; i < t->ncol; i++) {
    struct cell *c = &r->cell[i];
    char        *field;

    if (i < f->n)
      c->key = f->key[i];
    else
      c->key.type = 'l';
    if (c->key.type == 's') {
      if (!i)
        bad(in, "the first column goes on with none\n");
      c->type = CELL_LEFT;
      continue;
    }
    field = s ? s : "";
    if (s) {
      char *end = strchr(s, t->tab);

      if (end)
        *end = '\0';
      s = end ? end + 1 : NULL;
    }
    if (t->nospaces)
      field = trim(field);
    if (!strcmp(field, "T{")) {
      char *rest;

      c->type  = CELL_BLOCK;
      c->split = -1;
      c->text  = block(in, &rest);
      if (*rest && (unsigned char)*rest != t->tab)
        bad(in, "T} is followed by something other than the next field\n");
      free(copy);
      copy = estrdup(rest + (*rest != '\0'));
      s    = *rest ? copy : NULL;
    } else if (c->key.type == '-' || c->key.type == '=') {
      if (*field)
        weprintf("%s:%ld: %s is in the place of a rule, and left out\n", in->name, in->line, field);
      c->type = CELL_RULE;
      c->rule = c->key.type == '=' ? 2 : 1;
    } else {
      set_cell(t, c, field);
    }
    if (c->key.type == '^') {
      if (c->type != CELL_EMPTY && c->type != CELL_ABOVE)
        weprintf("%s:%ld: the entry above goes on, %s is left out\n", in->name, in->line, field);
      c->type = CELL_ABOVE;
    }
    if (c->type == CELL_ABOVE && first_data(t))
      bad(in, "the first row has no entry above it\n");
  }
  if (s && *s)
    weprintf("%s:%ld: no column is left for %s\n", in->name, in->line, s);
  free(copy);
}

/* entries over several rows are counted at their first one and moved to where they stand */
static void
spans(struct table *t)
{
  int i, j, c;

  for (c = 0; c < t->ncol; c++) {
    for (i = 0; i < t->nrow; i++) {
      struct cell *top, tmp;
      int          last = i, to;

      if (t->row[i].type != ROW_DATA || t->row[i].cell[c].type == CELL_ABOVE)
        continue;
      for (j = i + 1; j < t->nrow; j++) {
        if (t->row[j].type != ROW_DATA)
          continue;
        if (t->row[j].cell[c].type != CELL_ABOVE)
          break;
        last = j;
      }
      if (last == i)
        continue;
      top = &t->row[i].cell[c];
      /* filled lines stay at the top and flow into the rows below */
      to = top->type == CELL_BLOCK || top->key.top ? i
           : top->key.bottom                       ? last
                                                   : i + (last - i) / 2;
      while (to > i && t->row[to].type != ROW_DATA)
        to--;
      if (to != i) { /* the entry trades places with one of the empty cells below it */
        tmp                = t->row[to].cell[c];
        t->row[to].cell[c] = *top;
        *top               = tmp;
        top->type          = CELL_EMPTY;
      }
      for (j = i + 1; j <= last; j++)
        if (t->row[j].type == ROW_DATA)
          t->row[j].cell[c].joined = 1;
      i = last; /* past the rows of this entry, wherever it went */
    }
  }
}

/* reads from the line after .TS to .TE */
void
table_read(struct table *t, struct input *in)
{
  int base, used = 0;

  memset(t, 0, sizeof(*t));
  t->tab   = '\t';
  t->point = '.';
  t->file  = in->name;
  t->at    = in->line;
  need_line(in);
  if (*in->s && in->s[strlen(in->s) - 1] == ';') {
    options(t, in, in->s);
    need_line(in);
  }
  formats(t, in, in->s);
  base = 0;
  for (;;) {
    int rule;

    need_line(in);
    if (!strncmp(in->s, ".TE", 3))
      break;
    if (!strncmp(in->s, ".T&", 3)) {
      int ncol = t->ncol;

      base = t->nfmt;
      used = 0;
      need_line(in);
      formats(t, in, in->s);
      if (t->ncol > ncol)
        bad(in, ".T& cannot add columns\n");
      continue;
    }
    if (!strncmp(in->s, ".TH", 3)) { /* the end of the heading */
      t->head = t->nrow;
      continue;
    }
    if ((*in->s == '.' || *in->s == '\'') && !isdigit((unsigned char)in->s[1])) {
      new_row(t, ROW_REQUEST)->request = estrdup(in->s);
      continue;
    }
    if (!strcmp(in->s, "_") || !strcmp(in->s, "=")) {
      new_row(t, ROW_RULE)->rule = *in->s == '=' ? 2 : 1;
      continue;
    }
    /* format lines which only draw a rule come before the data, which takes the next one */
    while (base + used < t->nfmt - 1 && (rule = rule_format(&t->fmt[base + used]))) {
      new_row(t, ROW_RULE)->rule = rule;
      used++;
    }
    continued(in);
    data(t, in, &t->fmt[base + used < t->nfmt ? base + used : t->nfmt - 1]);
    if (base + used < t->nfmt - 1)
      used++;
  }
  if (t->col[t->ncol - 1].sep != 3)
    weprintf(
        "%s:%ld: no column follows the last, to be %d ens off\n",
        t->file,
        t->at,
        t->col[t->ncol - 1].sep
    );
  spans(t);
}

void
table_free(struct table *t)
{
  int i, c;

  for (i = 0; i < t->nrow; i++) {
    for (c = 0; t->row[i].cell && c < t->ncol; c++)
      free(t->row[i].cell[c].text);
    free(t->row[i].cell);
    free(t->row[i].bar);
    free(t->row[i].request);
  }
  for (i = 0; i < t->nfmt; i++) {
    free(t->fmt[i].key);
    free(t->fmt[i].bar);
  }
  free(t->row);
  free(t->fmt);
  free(t->col);
}
