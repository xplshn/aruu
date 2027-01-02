/* see LICENSE file for copyright and license details */
/* the man macros, as 9front writes its manual: any troff with them formats it.
 * a line is built of text and fonts, and only here is anything escaped */
#include "mkman.h"

#include <ctype.h>
#include <string.h>

static struct buf *out;
// a heading leaves the page at the start of a paragraph already
static int at_start;

/* the parts of a line */

// troff must not read text as its own. minus keeps a flag as it is typed
static void
text(struct buf *line, const char *s, int minus)
{
  for (; *s; s++) {
    if (*s == '\\')
      puts_buf(line, "\\e");
    else if (*s == '-' && minus)
      puts_buf(line, "\\-");
    else
      put(line, s, 1);
  }
}

static void
font(struct buf *line, char f, const char *s, int minus)
{
  putf(line, "\\f%c", f);
  text(line, s, minus);
  puts_buf(line, "\\fR");
}

static void
inlines(struct buf *line, const inls_t *in)
{
  for (size_t i = 0; i < in->n; i++) {
    const struct inl *v = &in->v[i];

    switch (v->kind) {
      case INL_TEXT:
        text(line, v->text, 0);
        break;
      case INL_EMPH:
        puts_buf(line, "\\fI");
        inlines(line, &v->kids);
        puts_buf(line, "\\fR");
        break;
      case INL_LITERAL:
      case INL_PATH:
        font(line, 'B', v->text, 1);
        break;
      case INL_XREF: {
        struct buf section = {0};

        putf(&section, "(%s)", v->section);
        font(line, 'I', v->text, 1);
        text(line, section.s, 0);
        break;
      }
      case INL_FLAG: {
        struct buf flag = {0};

        putf(&flag, "-%s", v->text);
        font(line, 'B', flag.s, 1);
        break;
      }
    }
  }
}

// a flag is in bold and what it takes in italic
static void
phrase(struct buf *line, const syns_t *v)
{
  for (size_t i = 0; i < v->n; i++) {
    const struct syn *s = &v->v[i];

    if (i)
      put(line, " ", 1);
    switch (s->kind) {
      case SYN_FLAG:
      case SYN_COMMAND:
        font(line, 'B', s->text, 1);
        break;
      case SYN_ARG:
        font(line, 'I', s->text, 1);
        break;
      case SYN_PIPE:
      case SYN_LITERAL:
        text(line, s->text, 1);
        break;
      case SYN_OPTIONAL:
      case SYN_REQUIRED:
        puts_buf(line, s->kind == SYN_OPTIONAL ? "[ " : "{ ");
        phrase(line, &s->kids);
        puts_buf(line, s->kind == SYN_OPTIONAL ? " ]" : " }");
        break;
    }
  }
}

/* lines and requests */

// a full stop or a quote at the start of a line would make a request of it
static void
end_line(const struct buf *line)
{
  const char *s = line->s ? line->s : "";

  if (*s == '.' || *s == '\'')
    puts_buf(out, "\\&");
  putf(out, "%s\n", s);
}

// a request with one argument, quoted as it may hold spaces
static void
request(const char *name, const char *arg)
{
  struct buf quoted = {0};

  put(&quoted, "", 0);
  text(&quoted, arg, 0);
  putf(out, ".%s \"%s\"\n", name, quoted.s);
}

static void
bare(const char *name)
{
  putf(out, ".%s\n", name);
}

static void
line_of(const inls_t *in)
{
  struct buf line = {0};

  inlines(&line, in);
  end_line(&line);
}

static void
path_line(const char *path)
{
  struct buf line = {0};

  font(&line, 'B', path, 1);
  end_line(&line);
}

static void
paragraph_break(void)
{
  if (!at_start)
    bare("PP");
  at_start = 0;
}

/* the writer */

static void
begin(struct buf *to, const struct page *page, const char *date)
{
  struct buf upper = {0};

  out = to;
  put(&upper, "", 0);
  for (const char *p = page->name; *p; p++) {
    char c = (char)toupper((unsigned char)*p);

    put(&upper, &c, 1);
  }
  putf(out, ".TH %s %d \"%s\" aruu\n", upper.s, page->section, date);
}

static void
heading(const char *title)
{
  request("SH", title);
  at_start = 1;
}

static void
part(const char *title)
{
  request("SS", title);
  at_start = 1;
}

static void
name(const char *program, const inls_t *summary)
{
  struct buf line = {0};

  text(&line, program, 1);
  puts_buf(&line, " \\- ");
  inlines(&line, summary);
  end_line(&line);
}

static void
code(const char *s)
{
  paragraph_break();
  bare("EX");
  while (*s) {
    struct buf line = {0};

    put(&line, "", 0);
    text(&line, take_until(&s, "\n"), 0);
    end_line(&line);
    skip(&s, "\n");
  }
  bare("EE");
}

static void
synopsis(const struct page *page)
{
  for (size_t i = 0; i < page->synopsis.n; i++) {
    const struct form *f    = &page->synopsis.v[i];
    struct buf         line = {0};

    if (i)
      bare("br");
    if (f->code) {
      at_start = 1;
      code(f->code);
      continue;
    }
    font(&line, 'B', page->name, 1);
    if (f->items.n) {
      put(&line, " ", 1);
      phrase(&line, &f->items);
    }
    end_line(&line);
  }
}

static void
paragraph(const inls_t *in)
{
  paragraph_break();
  line_of(in);
}

static void
words(const char *s)
{
  struct buf line = {0};

  paragraph_break();
  text(&line, s, 0);
  end_line(&line);
}

static void
option(const syns_t *spec)
{
  struct buf line = {0};

  bare("TP");
  phrase(&line, spec);
  end_line(&line);
  at_start = 1;
}

static void
option_end(void)
{
  at_start = 0;
}

static void
tags(const struct block *b)
{
  for (size_t i = 0; i < b->items.n; i++) {
    bare("TP");
    line_of(&b->items.v[i].label);
    line_of(&b->items.v[i].body);
  }
  at_start = 0;
}

static void
checks(const struct block *b)
{
  for (size_t i = 0; i < b->items.n; i++) {
    putf(out, ".TP 5\n[%c]\n", b->items.v[i].built ? 'x' : '-');
    line_of(&b->items.v[i].body);
  }
  at_start = 0;
}

static void
refs(const struct block *b)
{
  for (size_t i = 0; i < b->refs.n; i++) {
    struct buf line = {0};

    puts_buf(&line, ".IR ");
    text(&line, b->refs.v[i].name, 1);
    putf(&line, " (%s)%s\n", b->refs.v[i].section, i + 1 < b->refs.n ? "," : "");
    puts_buf(out, line.s);
  }
  at_start = 0;
}

// a terminal shows no picture: what it shows and where it is
static void
image(const inls_t *caption, const char *path)
{
  paragraph(caption);
  bare("br");
  path_line(path);
}

const struct writer man_writer = {
    begin, heading, part, name,   synopsis, paragraph, words, option,
    option_end, tags, checks, refs, code,    image,     path_line
};
