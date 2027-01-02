/* see LICENSE file for copyright and license details */
/* the macros which shape the page: its heading, its sections, lists, displays and references */
#include <stdlib.h>
#include <string.h>

#include "mdoc.h"

/* the indent of -offset indent and of .D1, and the width of a tag which names none */
enum { INDENT = 6, TAGWIDTH = 8 };

/* the words from i to n as they would be set, in a string of their own */
static char *
joined(const struct tok *t, int i, int n)
{
  struct sbuf sb;
  char       *s;

  sbuf_init(&sb);
  for (; i < n; i++) {
    if (sbuf_len(&sb) && !isclosing(&t[i]))
      sbuf_add(&sb, ' ');
    sbuf_append(&sb, t[i].s);
  }
  s = estrdup(sbuf_buf(&sb));
  sbuf_done(&sb);
  return s;
}

void
heading(struct doc *d)
{
  if (d->headed)
    return;
  d->headed = 1;
  out_request(
      d,
      ".TH \"%s\" \"%s\" \"%s\" \"%s\"",
      d->title ? d->title : "",
      d->sec ? d->sec : "",
      d->date ? d->date : "",
      d->os ? d->os : ""
  );
}

/* a paragraph keeps the indent of the item it is in */
static void
paragraph(struct doc *d)
{
  out_request(d, d->nlist ? ".IP" : ".PP");
}

static void
section(struct doc *d, struct tok *t, int n, const char *request)
{
  char *title = joined(t, 1, n);

  heading(d);
  out_request(d, "%s \"%s\"", request, title);
  if (request[2] == 'H') {
    d->section  = !strcmp(title, "NAME")       ? SEC_NAME
                  : !strcmp(title, "SYNOPSIS") ? SEC_SYNOPSIS
                  : !strcmp(title, "AUTHORS")  ? SEC_AUTHORS
                                               : SEC_OTHER;
    d->synopsis = SYN_NONE;
    d->split    = 1;
    d->authors  = 0;
  }
  free(title);
}

/* the widths a list takes from the name of a macro, as the language states them */
static const struct {
  const char *name;
  int         width;
} named_widths[] = {
    {"Ad", 12}, {"An", 12}, {"Ar", 12}, {"Cd", 12}, {"Cm", 10}, {"Dq", 12}, {"Dv", 12}, {"Em", 10},
    {"Er", 17}, {"Ev", 15}, {"Fa", 12}, {"Fl", 12}, {"Fn", 12}, {"Fo", 16}, {"Ic", 12}, {"Li", 16},
    {"Nm", 10}, {"No", 12}, {"Oo", 10}, {"Op", 14}, {"Pa", 32}, {"Pq", 12}, {"Ql", 16}, {"Sq", 12},
    {"Sx", 16}, {"Sy", 6},  {"Tn", 10}, {"Va", 12}, {"Vt", 12}, {"Xr", 10},
};

/* the width an argument of -width or -offset means: a number of ens, a name known, or the
 * length of a sample */
static int
width(const char *s)
{
  const char *end = s + strspn(s, "0123456789.");
  size_t      k;

  if (end != s && (!strcmp(end, "n") || !strcmp(end, "m")))
    return atoi(s);
  if (!strcmp(s, "Ds") || !strcmp(s, "indent"))
    return INDENT;
  if (!strcmp(s, "indent-two"))
    return 2 * INDENT;
  if (!strcmp(s, "left"))
    return 0;
  for (k = 0; k < LEN(named_widths); k++)
    if (!strcmp(named_widths[k].name, s + (*s == '.')))
      return named_widths[k].width;
  return (int)strlen(s);
}

static struct list *
top(struct doc *d)
{
  return d->nlist ? &d->list[d->nlist - 1] : NULL;
}

static void
list_begin(struct doc *d, struct tok *t, int n)
{
  static const struct {
    const char   *flag;
    enum listtype type;
  } types[] = {
      {"-tag", LIST_TAG},
      {"-hang", LIST_TAG},
      {"-bullet", LIST_BULLET},
      {"-dash", LIST_DASH},
      {"-hyphen", LIST_DASH},
      {"-enum", LIST_ENUM},
      {"-item", LIST_ITEM},
      {"-ohang", LIST_OHANG},
      {"-inset", LIST_INSET},
      {"-diag", LIST_DIAG},
      {"-column", LIST_COLUMN},
  };
  struct list *l;
  int          i, offset = 0;
  size_t       k;

  if (d->nlist == DEPTH)
    eprintf("more than %d lists inside one another\n", DEPTH);
  heading(d);
  l = &d->list[d->nlist];
  memset(l, 0, sizeof(*l));
  l->type  = LIST_ITEM;
  l->width = TAGWIDTH;
  for (i = 1; i < n; i++) {
    for (k = 0; k < LEN(types) && strcmp(types[k].flag, t[i].s); k++)
      ;
    if (k < LEN(types))
      l->type = types[k].type;
    else if (!strcmp(t[i].s, "-compact"))
      l->compact = 1;
    else if (!strcmp(t[i].s, "-width") && i + 1 < n)
      l->width = width(t[++i].s);
    else if (!strcmp(t[i].s, "-offset") && i + 1 < n)
      offset = width(t[++i].s);
  }
  if (d->nlist) {
    out_request(d, ".RS");
    l->indents++;
  }
  if (offset) {
    out_request(d, ".RS %dn", offset);
    l->indents++;
  }
  if (l->compact)
    out_request(d, ".PD 0");
  else if (l->type == LIST_COLUMN) /* items take the space themselves, a table does not */
    out_request(d, ".sp");
  d->nlist++;
}

/* the text written since the last cell began joins the row */
void
column_cell(struct doc *d)
{
  struct cells *row;
  size_t        len;

  if (!d->cell && d->out == stdout)
    return;
  out_flush(d);
  fclose(d->out);
  for (len = d->celllen; len && d->cell[len - 1] == '\n'; len--)
    d->cell[len - 1] = '\0';
  row                 = &d->row[d->nrow - 1];
  row->text           = ereallocarray(row->text, row->n + 1, sizeof(row->text[0]));
  row->text[row->n++] = d->cell;
  d->cell             = NULL;
  if (!(d->out = open_memstream(&d->cell, &d->celllen)))
    eprintf("open_memstream:");
}

/* ends the row being collected, if there is one */
static void
row_end(struct doc *d)
{
  if (d->out == stdout)
    return;
  column_cell(d);
  fclose(d->out);
  free(d->cell);
  d->cell = NULL;
  d->out  = stdout;
}

static void
row_begin(struct doc *d)
{
  row_end(d);
  out_flush(d);
  d->row = ereallocarray(d->row, d->nrow + 1, sizeof(d->row[0]));
  memset(&d->row[d->nrow++], 0, sizeof(d->row[0]));
  if (!(d->out = open_memstream(&d->cell, &d->celllen)))
    eprintf("open_memstream:");
}

/* the rows of a list in columns, as a table */
static void
table(struct doc *d)
{
  int i, c, ncol = 0;

  row_end(d);
  for (i = 0; i < d->nrow; i++)
    ncol = MAX(ncol, d->row[i].n);
  if (ncol) {
    out_request(d, ".TS");
    for (c = 0; c < ncol; c++)
      fputs(c ? " l" : "l", d->out);
    fputs(".\n", d->out);
    for (i = 0; i < d->nrow; i++) {
      for (c = 0; c < d->row[i].n; c++) {
        const char *s = d->row[i].text[c];

        /* a cell of several lines, or with requests, is filled as a block */
        if (strchr(s, '\n') || *s == '.')
          fprintf(d->out, "%sT{\n%s\nT}", c ? "\t" : "", s);
        else
          fprintf(d->out, "%s%s", c ? "\t" : "", s);
      }
      fputc('\n', d->out);
    }
    out_request(d, ".TE");
  }
  for (i = 0; i < d->nrow; i++) {
    for (c = 0; c < d->row[i].n; c++)
      free(d->row[i].text[c]);
    free(d->row[i].text);
  }
  free(d->row);
  d->row  = NULL;
  d->nrow = 0;
}

static void
item(struct doc *d, struct tok *t, int n)
{
  struct list *l = top(d);

  if (!l)
    return;
  d->join = 0;
  l->count++;
  switch (l->type) {
    case LIST_TAG:
      out_request(d, ".TP %dn", l->width + 2);
      d->tag = 1;
      break;
    case LIST_BULLET:
      out_request(d, ".IP \\(bu 4n");
      break;
    case LIST_DASH:
      out_request(d, ".IP \\- 4n");
      break;
    case LIST_ENUM:
      out_request(d, ".IP %d. 4n", l->count);
      break;
    case LIST_ITEM:
    case LIST_OHANG:
    case LIST_INSET:
    case LIST_DIAG:
      out_request(d, ".PP");
      d->tag = l->type == LIST_OHANG;
      break;
    case LIST_COLUMN:
      row_begin(d);
      break;
  }
  if (l->type == LIST_DIAG) {
    char *s = joined(t, 1, n);

    out_font(d, 'B', "", s);
    out_word(d, "\\ ");
    free(s);
    return;
  }
  /* a tag with nothing in it still takes its line */
  if (d->tag && n < 2)
    out_word(d, "\\&");
  run(d, t, 1, n);
}

static void
list_end(struct doc *d)
{
  struct list *l = top(d);
  int          i;

  if (!l)
    return;
  if (l->type == LIST_COLUMN)
    table(d);
  d->nlist--;
  if (l->compact)
    out_request(d, ".PD");
  for (i = 0; i < l->indents; i++)
    out_request(d, ".RE");
  if (top(d) && top(d)->compact)
    out_request(d, ".PD 0");
}

/* a display keeps what it changed, to undo it at .Ed */
enum { UNFILLED = 1, INDENTED = 2, ADJUSTED = 4 };

static void
display_begin(struct doc *d, struct tok *t, int n)
{
  int         i, offset = 0, compact = 0, what = 0;
  const char *file = NULL, *adjust = NULL;

  if (d->ndisplay == DEPTH)
    eprintf("more than %d displays inside one another\n", DEPTH);
  heading(d);
  for (i = 1; i < n; i++) {
    if (!strcmp(t[i].s, "-literal") || !strcmp(t[i].s, "-unfilled"))
      what |= UNFILLED;
    else if (!strcmp(t[i].s, "-compact"))
      compact = 1;
    else if (!strcmp(t[i].s, "-offset") && i + 1 < n)
      offset = width(t[++i].s);
    else if (!strcmp(t[i].s, "-file") && i + 1 < n)
      file = t[++i].s;
    else if (!strcmp(t[i].s, "-centered"))
      adjust = "c";
    else if (!strcmp(t[i].s, "-filled"))
      adjust = "b";
    else if (!strcmp(t[i].s, "-ragged"))
      adjust = "l";
  }
  if (!compact)
    out_request(d, ".sp");
  if (offset) {
    out_request(d, ".RS %dn", offset);
    what |= INDENTED;
  }
  if (what & UNFILLED)
    out_request(d, ".nf");
  if (adjust) {
    out_request(d, ".ad %s", adjust);
    what |= ADJUSTED;
  }
  if (file)
    out_request(d, ".so %s", file);
  d->display[d->ndisplay++] = what;
}

static void
display_end(struct doc *d)
{
  int what;

  if (!d->ndisplay)
    return;
  what = d->display[--d->ndisplay];
  if (what & ADJUSTED) {
    out_request(d, ".br");
    out_request(d, ".ad \\*(AD");
  }
  if (what & UNFILLED)
    out_request(d, ".fi");
  if (what & INDENTED)
    out_request(d, ".RE");
}

static const char *
field(const struct doc *d, char kind)
{
  int i;

  for (i = 0; i < d->nref; i++)
    if (d->ref[i].kind == kind)
      return d->ref[i].s;
  return NULL;
}

/* a reference as one sentence: the authors, the title and where it is found */
static void
reference(struct doc *d)
{
  static const char order[] = "TBIJRNVPQCDOU";
  const char       *k;
  int               i, authors = 0, seen = 0, said = 0;

  paragraph(d);
  for (i = 0; i < d->nref; i++)
    authors += d->ref[i].kind == 'A';
  for (i = 0; i < d->nref; i++) {
    if (d->ref[i].kind != 'A')
      continue;
    if (seen && seen == authors - 1)
      out_word(d, "and");
    else if (seen)
      out_close(d, ",");
    out_word(d, d->ref[i].s);
    seen++;
  }
  said = authors;
  for (k = order; *k; k++) {
    const char *s = field(d, *k);

    if (!s)
      continue;
    if (said++)
      out_close(d, ",");
    if (*k == 'T' && (field(d, 'J') || field(d, 'B'))) {
      out_open(d, "\\(lq");
      out_word(d, s);
      out_close(d, "\\(rq");
    } else if (*k == 'T' || *k == 'B' || *k == 'J') {
      out_font(d, 'I', "", s);
    } else {
      out_word(d, s);
    }
  }
  if (said)
    out_close(d, ".");
  out_flush(d);
  for (i = 0; i < d->nref; i++)
    free(d->ref[i].s);
  d->nref = 0;
}

/* the names of .Ex and .Rv as a list, and what they are */
static void
named(struct doc *d, struct tok *t, int i, int n, const char *suffix)
{
  int k;

  for (k = i; k < n; k++) {
    if (k > i)
      out_word(d, k == n - 1 ? "and" : "");
    out_font(d, 'B', "", t[k].s);
    out_nospace(d);
    out_word(d, suffix);
    if (k < n - 2) {
      out_nospace(d);
      out_word(d, ",");
    }
  }
}

static void
exits(struct doc *d, struct tok *t, int n)
{
  struct tok self;
  int        i = 1 + (n > 1 && !strcmp(t[1].s, "-std"));

  if (i == n) {
    self.s      = d->name ? d->name : "";
    self.quoted = 1;
    t           = &self;
    i           = 0;
    n           = 1;
  }
  out_word(d, "The");
  named(d, t, i, n, "");
  out_word(
      d,
      n - i > 1 ? "utilities exit\\~0 on success, and\\~>0 if an error occurs."
                : "utility exits\\~0 on success, and\\~>0 if an error occurs."
  );
}

static void
returns(struct doc *d, struct tok *t, int n)
{
  int i = 1 + (n > 1 && !strcmp(t[1].s, "-std"));

  if (i < n) {
    out_word(d, "The");
    named(d, t, i, n, "()");
    out_word(d, n - i > 1 ? "functions return" : "function returns");
    out_word(d, "the value\\~0 if successful; otherwise");
  } else {
    out_word(d, "Upon successful completion, the value\\~0 is returned; otherwise");
  }
  out_word(
      d,
      "the value\\~\\-1 is returned and the global variable \\fIerrno\\fP is set to indicate the "
      "error."
  );
}

/* the heading: the date, the title with its section and the system */
static int
prologue(struct doc *d, const char *name, struct tok *t, int n)
{
  if (!strcmp(name, "Dd")) {
    free(d->date);
    /* the keyword a version control system fills in holds the month, the day and the year */
    if (n >= 5 && !strncmp(t[1].s, "$Mdocdate", 9)) {
      struct sbuf sb;

      sbuf_init(&sb);
      sbuf_printf(&sb, "%s %s, %s", t[2].s, t[3].s, t[4].s);
      d->date = estrdup(sbuf_buf(&sb));
      sbuf_done(&sb);
    } else {
      d->date = joined(t, 1, n);
    }
  } else if (!strcmp(name, "Dt")) {
    if (n > 1)
      d->title = estrdup(t[1].s);
    if (n > 2)
      d->sec = estrdup(t[2].s);
  } else if (!strcmp(name, "Os")) {
    d->os = joined(t, 1, n);
  } else {
    return 0;
  }
  return 1;
}

int
block(struct doc *d, const char *name, struct tok *t, int n)
{
  if (prologue(d, name, t, n))
    return 1;
  if (!strcmp(name, "Sh")) {
    section(d, t, n, ".SH");
  } else if (!strcmp(name, "Ss")) {
    section(d, t, n, ".SS");
  } else if (!strcmp(name, "Pp") || !strcmp(name, "Lp")) {
    paragraph(d);
  } else if (!strcmp(name, "Bl")) {
    list_begin(d, t, n);
  } else if (!strcmp(name, "It")) {
    item(d, t, n);
  } else if (!strcmp(name, "El")) {
    list_end(d);
  } else if (!strcmp(name, "Bd")) {
    display_begin(d, t, n);
  } else if (!strcmp(name, "Ed")) {
    display_end(d);
  } else if (!strcmp(name, "D1") || !strcmp(name, "Dl")) {
    out_request(d, ".RS %dn", INDENT);
    run(d, t, 1, n);
    out_request(d, ".RE");
  } else if (!strcmp(name, "Nd")) {
    out_word(d, "\\-");
    run(d, t, 1, n);
  } else if (!strcmp(name, "Rs")) {
    d->referring = 1;
  } else if (!strcmp(name, "Re")) {
    d->referring = 0;
    reference(d);
  } else if (name[0] == '%' && name[1]) {
    if (d->referring) {
      if (d->nref < REFS) {
        d->ref[d->nref].kind = name[1];
        d->ref[d->nref++].s  = joined(t, 1, n);
      }
    } else {
      char *s = joined(t, 1, n);

      out_font(d, 'I', "", s);
      free(s);
    }
  } else if (!strcmp(name, "Sm")) {
    d->spacing = n > 1 ? !strcmp(t[1].s, "on") : !d->spacing;
    if (d->spacing && d->gap == 0 && sbuf_len(&d->line))
      d->gap = 1;
  } else if (!strcmp(name, "An") && n > 1 && !strcmp(t[1].s, "-split")) {
    d->split = 1;
  } else if (!strcmp(name, "An") && n > 1 && !strcmp(t[1].s, "-nosplit")) {
    d->split = 0;
  } else if (!strcmp(name, "Bf")) {
    const char *how = n > 1 ? t[1].s : "";

    out_request(
        d,
        ".ft %s",
        !strcmp(how, "-emphasis") || !strcmp(how, "Em")   ? "I"
        : !strcmp(how, "-symbolic") || !strcmp(how, "Sy") ? "B"
                                                          : "R"
    );
  } else if (!strcmp(name, "Ef")) {
    out_request(d, ".ft R");
  } else if (!strcmp(name, "Ex")) {
    exits(d, t, n);
  } else if (!strcmp(name, "Rv")) {
    returns(d, t, n);
  } else if (!strcmp(name, "Bt")) {
    out_word(d, "This is currently in beta test.");
  } else if (!strcmp(name, "Ud")) {
    out_word(d, "This is currently under development.");
  } else if (!strcmp(name, "Bk")) {
    d->keep = n > 1 && !strcmp(t[1].s, "-words");
  } else if (!strcmp(name, "Ek")) {
    d->keep = 0;
  } else if (strcmp(name, "Db") && strcmp(name, "Tg")) { /* a tag only marks a place to go to */
    return 0;
  }
  return 1;
}

void
finish(struct doc *d)
{
  row_end(d);
  out_flush(d);
  free(d->name);
  free(d->title);
  free(d->sec);
  free(d->date);
  free(d->os);
  free(d->es_open);
  free(d->es_close);
}
