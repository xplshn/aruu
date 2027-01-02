/* see LICENSE file for copyright and license details */
/* djot, for dejot to make web pages of, with the images shown */
#include "mkman.h"

#include <string.h>

static struct buf *out;
// what an option says is set in under its term
static const char *indent = "";

// any punctuation may follow a backslash, and much of it would be markup or be
// turned into other punctuation
static void
text(struct buf *b, const char *s)
{
  for (; *s; s++) {
    if (strchr("\\`*_[](){}<>|~^$!-.\"'#:+=", *s))
      put(b, "\\", 1);
    put(b, s, 1);
  }
}

// as it is, between more backticks than it has
static void
verbatim(struct buf *b, const char *s)
{
  size_t run = 0, longest = 0;
  char   fence[8] = "```````";

  for (const char *p = s; *p; p++) {
    run = *p == '`' ? run + 1 : 0;
    if (run > longest)
      longest = run;
  }
  fence[longest < sizeof fence - 2 ? longest + 1 : sizeof fence - 1] = '\0';
  putf(b, "%s%s%s%s%s", fence, *s == '`' ? " " : "", s, *s == '`' ? " " : "", fence);
}

static void
link_to(struct buf *b, const char *name, const char *section)
{
  struct buf label = {0};

  putf(&label, "%s(%s)", name, section);
  put(b, "[", 1);
  text(b, label.s);
  putf(b, "](%s.%s.html)", name, section);
}

static void
inlines(struct buf *b, const inls_t *in)
{
  for (size_t i = 0; i < in->n; i++) {
    const struct inl *v = &in->v[i];

    switch (v->kind) {
      case INL_TEXT:
        text(b, v->text);
        break;
      case INL_EMPH:
        puts_buf(b, "{_");
        inlines(b, &v->kids);
        puts_buf(b, "_}");
        break;
      case INL_LITERAL:
      case INL_PATH:
        verbatim(b, v->text);
        break;
      case INL_XREF:
        link_to(b, v->text, v->section);
        break;
      case INL_FLAG: {
        struct buf flag = {0};

        putf(&flag, "-%s", v->text);
        verbatim(b, flag.s);
        break;
      }
    }
  }
}

// a synopsis as it is typed
static void
phrase(struct buf *b, const syns_t *v)
{
  for (size_t i = 0; i < v->n; i++) {
    const struct syn *s = &v->v[i];

    if (i)
      put(b, " ", 1);
    switch (s->kind) {
      case SYN_OPTIONAL:
      case SYN_REQUIRED:
        put(b, s->kind == SYN_OPTIONAL ? "[" : "{", 1);
        phrase(b, &s->kids);
        put(b, s->kind == SYN_OPTIONAL ? "]" : "}", 1);
        break;
      default:
        puts_buf(b, s->text);
        break;
    }
  }
}

static void
end_block(void)
{
  puts_buf(out, "\n\n");
}

static void
head(const char *mark, const char *title)
{
  putf(out, "%s ", mark);
  text(out, title);
  end_block();
}

static void
begin(struct buf *to, const struct page *page, const char *date)
{
  struct buf title = {0};

  (void)date;
  out = to;
  putf(&title, "%s(%d)", page->name, page->section);
  head("#", title.s);
}

static void
heading(const char *title)
{
  head("##", title);
}

static void
part(const char *title)
{
  head("###", title);
}

static void
name(const char *program, const inls_t *summary)
{
  text(out, program);
  puts_buf(out, " \\- ");
  inlines(out, summary);
  end_block();
}

static void
code(const char *s)
{
  putf(out, "%s```\n", indent);
  while (*s) {
    putf(out, "%s%s\n", indent, take_until(&s, "\n"));
    skip(&s, "\n");
  }
  putf(out, "%s```", indent);
  end_block();
}

static void
synopsis(const struct page *page)
{
  struct buf forms = {0};

  put(&forms, "", 0);
  for (size_t i = 0; i < page->synopsis.n; i++) {
    const struct form *f = &page->synopsis.v[i];

    if (f->code) {
      puts_buf(&forms, f->code);
      continue;
    }
    puts_buf(&forms, page->name);
    if (f->items.n)
      put(&forms, " ", 1);
    phrase(&forms, &f->items);
    put(&forms, "\n", 1);
  }
  code(forms.s);
}

static void
paragraph(const inls_t *in)
{
  puts_buf(out, indent);
  inlines(out, in);
  end_block();
}

static void
words(const char *s)
{
  puts_buf(out, indent);
  text(out, s);
  end_block();
}

static void
option(const syns_t *spec)
{
  struct buf line = {0};

  put(&line, "", 0);
  phrase(&line, spec);
  puts_buf(out, ": ");
  verbatim(out, line.s);
  end_block();
  indent = "  ";
}

static void
option_end(void)
{
  indent = "";
}

static void
tags(const struct block *b)
{
  for (size_t i = 0; i < b->items.n; i++) {
    putf(out, "%s: ", indent);
    inlines(out, &b->items.v[i].label);
    end_block();
    putf(out, "%s  ", indent);
    inlines(out, &b->items.v[i].body);
    end_block();
  }
}

// djot draws these as boxes, ticked or not
static void
checks(const struct block *b)
{
  for (size_t i = 0; i < b->items.n; i++) {
    putf(out, "%s- [%c] ", indent, b->items.v[i].built ? 'x' : ' ');
    inlines(out, &b->items.v[i].body);
    put(out, "\n", 1);
  }
  put(out, "\n", 1);
}

static void
refs(const struct block *b)
{
  puts_buf(out, indent);
  for (size_t i = 0; i < b->refs.n; i++) {
    if (i)
      puts_buf(out, ", ");
    link_to(out, b->refs.v[i].name, b->refs.v[i].section);
  }
  end_block();
}

static void
image(const inls_t *caption, const char *path)
{
  struct buf alt = {0};

  put(&alt, "", 0);
  inlines(&alt, caption);
  putf(out, "%s![%s](%s)", indent, alt.s, path);
  end_block();
  paragraph(caption);
}

static void
path_of(const char *path)
{
  puts_buf(out, indent);
  verbatim(out, path);
  end_block();
}

const struct writer djot_writer = {
    begin, heading, part, name,   synopsis, paragraph, words, option,
    option_end, tags, checks, refs, code,    image,     path_of
};
