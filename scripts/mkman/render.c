/* see LICENSE file for copyright and license details */
/* a page walked in its order, with the words every page shares. what it is written
 * in is the writer */
#include "mkman.h"

#include <ctype.h>
#include <string.h>

static const struct writer *w;
static const char          *locale;

static void blocks(const blocks_t *b);

static void
block(const struct block *b)
{
  switch (b->kind) {
    case BLK_PARAGRAPH:
      w->paragraph(&b->text);
      break;
    case BLK_TAGS:
      w->tags(b);
      break;
    case BLK_CHECKS:
      w->checks(b);
      break;
    case BLK_SEE_ALSO:
      w->refs(b);
      break;
    case BLK_SUBSECTION:
      w->part(b->title);
      blocks(&b->sub);
      break;
    case BLK_MANDATES: {
      struct buf title = {0};

      putf(&title, "%s %s", b->title, msg_words("man_mandates", "mandates:", locale));
      w->words(title.s);
      blocks(&b->sub);
      break;
    }
    case BLK_CODE:
      w->code(b->title);
      break;
    case BLK_IMAGE:
      w->image(&b->text, b->title);
      break;
  }
}

static void
blocks(const blocks_t *b)
{
  for (size_t i = 0; i < b->n; i++)
    block(&b->v[i]);
}

// the description names the program in italics where it opens a paragraph
static void
said_of(const struct block *b, const char *name)
{
  struct block named = *b;
  struct inl   first = {INL_EMPH, NULL, NULL, {0}}, word = {INL_TEXT, NULL, NULL, {0}}, rest;
  inls_t       text  = {0};
  size_t       n     = strlen(name);
  const char  *s;

  if (b->kind != BLK_PARAGRAPH || !b->text.n || b->text.v[0].kind != INL_TEXT) {
    block(b);
    return;
  }
  s = b->text.v[0].text;
  if (tolower((unsigned char)*s) != *name || strncmp(s + 1, name + 1, n - 1) || s[n] != ' ') {
    block(b);
    return;
  }
  word.text = copyn(s, n);
  PUSH(first.kids, word);
  PUSH(text, first);
  rest      = b->text.v[0];
  rest.text = rest.text + n;
  PUSH(text, rest);
  for (size_t i = 1; i < b->text.n; i++)
    PUSH(text, b->text.v[i]);
  named.text = text;
  block(&named);
}

static void
description(const struct page *page)
{
  const blocks_t *d = &page->description;

  if (!d->n && !page->options.n)
    return;
  w->heading(msg_heading("DESCRIPTION", locale));
  for (size_t i = 0; i < d->n; i++)
    if (d->v[i].kind != BLK_SUBSECTION)
      said_of(&d->v[i], page->name);
  if (page->options.n) {
    w->words(msg_words("man_options_lead", "The options are:", locale));
    for (size_t i = 0; i < page->options.n; i++) {
      w->option(&page->options.v[i].spec);
      blocks(&page->options.v[i].body);
      w->option_end();
    }
  }
  // the parts of a description follow what is said of the whole
  for (size_t i = 0; i < d->n; i++)
    if (d->v[i].kind == BLK_SUBSECTION)
      block(&d->v[i]);
}

void
render(
    const struct writer *writer,
    struct buf *out,
    const struct page *page,
    const char *date,
    const char *in_locale,
    const char *source
)
{
  w      = writer;
  locale = in_locale;

  w->begin(out, page, date);
  w->heading(msg_heading("NAME", locale));
  w->name(page->name, &page->summary);
  w->heading(msg_heading("SYNOPSIS", locale));
  w->synopsis(page);
  description(page);
  for (size_t i = 0; i < section_count; i++) {
    if (!section_titles[i]) {
      w->heading(msg_heading("SOURCE", locale));
      w->path(source);
      continue;
    }
    for (size_t k = 0; k < page->sections.n; k++) {
      if (page->sections.v[k].title != section_titles[i])
        continue;
      w->heading(msg_heading(section_titles[i], locale));
      blocks(&page->sections.v[k].blocks);
    }
  }
}
