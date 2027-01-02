/* see LICENSE file for copyright and license details */
/*
 * the output line being built. words join it with a space or without one, and it is written when
 * the next word wants a line of its own or a request is due. troff fills the lines, so where one
 * ends matters only for the end of a sentence and in displays
 */
#include <stdarg.h>

#include "mdoc.h"

void
out_flush(struct doc *d)
{
  if (sbuf_len(&d->line)) {
    fprintf(d->out, "%s\n", sbuf_buf(&d->line));
    sbuf_cut(&d->line, 0);
  }
  d->gap = 0;
}

static void
put(struct doc *d, const char *s)
{
  if (d->gap == 2)
    out_flush(d);
  if (sbuf_len(&d->line) && d->gap == 1)
    sbuf_append(&d->line, d->keep ? "\\ " : " ");
  /* a line of text which began so would be taken for a request */
  if (!sbuf_len(&d->line) && (*s == '.' || *s == '\''))
    sbuf_append(&d->line, "\\&");
  sbuf_append(&d->line, s);
}

void
out_word(struct doc *d, const char *s)
{
  put(d, s);
  d->gap = d->spacing;
}

void
out_font(struct doc *d, char font, const char *prefix, const char *s)
{
  struct sbuf sb;

  sbuf_init(&sb);
  if (font != 'R')
    sbuf_printf(&sb, "\\f%c", font);
  sbuf_append(&sb, prefix);
  sbuf_append(&sb, s);
  if (font != 'R')
    sbuf_append(&sb, "\\fP");
  out_word(d, sbuf_buf(&sb));
  sbuf_done(&sb);
}

void
out_nospace(struct doc *d)
{
  d->gap = 0;
}

void
out_open(struct doc *d, const char *s)
{
  put(d, s);
  d->gap = 0;
}

void
out_close(struct doc *d, const char *s)
{
  d->gap = 0;
  put(d, s);
  d->gap = d->spacing;
}

void
out_endline(struct doc *d)
{
  if (d->gap == 1 && !d->join)
    d->gap = 2;
}

void
out_text(struct doc *d, const char *line)
{
  if (d->gap == 1)
    d->gap = 2;
  if (d->gap == 2 || !sbuf_len(&d->line)) {
    out_flush(d);
    sbuf_append(&d->line, line);
  } else { /* it goes on from a macro which wants no space */
    sbuf_append(&d->line, line);
  }
  d->gap = d->join ? 1 : 2;
}

void
out_request(struct doc *d, const char *fmt, ...)
{
  va_list ap;

  out_flush(d);
  va_start(ap, fmt);
  vfprintf(d->out, fmt, ap);
  va_end(ap);
  fputc('\n', d->out);
}
