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
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE *pipe_out; /* the program .pi gave the output to */
static int   failed;   /* a file or program of a request did not work */

void
tr_tm(char **args)
{
  fprintf(stderr, "%s\n", args[1] ? args[1] : "");
}

void
tr_so(char **args)
{
  if (args[1])
    in_so(args[1]);
}

void
tr_nx(char **args)
{
  in_nx(args[1]);
}

void
tr_ex(char **args)
{
  (void)args;
  in_ex();
}

void
tr_lf(char **args)
{
  if (args[1])
    in_lf(args[2], eval(args[1], 0));
}

void
tr_sy(char **args)
{
  if (args[1] && system(args[1]) < 0)
    weprintf("sy %s:", args[1]);
}

/* the text up to a blank line on the standard input is read as a macro with the arguments */
void
tr_rd(char **args)
{
  struct sbuf sb;
  int         c, last = '\n';
  if (isatty(STDIN_FILENO)) /* a bell when there is nothing to ask */
    fputs(args[1] ? args[1] : "\a", stderr);
  sbuf_init(&sb);
  while ((c = getchar()) != EOF && (c != '\n' || last != '\n')) {
    sbuf_add(&sb, c);
    last = c;
  }
  in_push(sbuf_buf(&sb), args + 1);
  sbuf_done(&sb);
}

/* what is still buffered goes to the program too, so nothing is flushed first */
void
tr_pi(char **args)
{
  if (!args[1])
    return;
  if (pipe_out || n_pg) {
    weprintf("pi: the output has already begun\n");
    failed = 1;
    return;
  }
  if (!(pipe_out = popen(args[1], "w"))) {
    weprintf("popen %s:", args[1]);
    failed = 1;
    return;
  }
  if (dup2(fileno(pipe_out), STDOUT_FILENO) < 0) {
    weprintf("dup2 %s:", args[1]);
    failed = 1;
  }
}

/* wait for the program of .pi, once the output is closed */
int
io_done(void)
{
  int status = pipe_out ? pclose(pipe_out) : 0;
  if (status)
    weprintf("pi: the program failed\n");
  return failed || status != 0;
}

/* a line of a file goes to the output as it is, and into a diversion so that it stays so */
static void
copyline(struct sbuf *line)
{
  struct sbuf sb;
  char       *args[] = {"\\!", sbuf_buf(line)};
  const char *s;
  if (!ren_diverted()) {
    tr_transparent(args);
    return;
  }
  sbuf_init(&sb);
  sbuf_add(&sb, c_ec);
  sbuf_add(&sb, '!');
  for (s = args[1]; *s; s++) {
    if ((unsigned char)*s == c_ec)
      sbuf_add(&sb, c_ec);
    sbuf_add(&sb, (unsigned char)*s);
  }
  args[1] = sbuf_buf(&sb);
  tr_transparent(args);
  sbuf_done(&sb);
}

void
tr_cf(char **args)
{
  struct sbuf line;
  FILE       *fp;
  int         c;
  if (!args[1])
    return;
  if (!(fp = fopen(args[1], "r"))) {
    weprintf("open %s:", args[1]);
    failed = 1;
    return;
  }
  sbuf_init(&line);
  while ((c = getc(fp)) != EOF) {
    if (c != '\n') {
      sbuf_add(&line, c);
      continue;
    }
    copyline(&line);
    sbuf_cut(&line, 0);
  }
  if (sbuf_len(&line))
    copyline(&line);
  if (ferror(fp)) {
    weprintf("read %s:", args[1]);
    failed = 1;
  }
  sbuf_done(&line);
  fclose(fp);
}

#if FEATURE_TROFF_STRING_FILES
void
tr_coo(char **args)
{
  char *reg  = args[1];
  char *path = args[2];
  FILE *fp;
  if (!reg || !reg[0] || !path || !path[0])
    return;
  if (!(fp = fopen(path, "w"))) {
    weprintf("open %s:", path);
    return;
  }
  if (str_get(map(reg)))
    fputs(str_get(map(reg)), fp);
  if (fshut(fp, path))
    weprintf("%s is not whole\n", path);
}

void
tr_coi(char **args)
{
  char *reg  = args[1];
  char *path = args[2];
  char  buf[1024];
  FILE *fp;
  if (!reg || !reg[0] || !path || !path[0])
    return;
  if (!(fp = fopen(path, "r"))) {
    weprintf("open %s:", path);
    return;
  }
  struct sbuf sb;

  sbuf_init(&sb);
  while (fgets(buf, sizeof(buf), fp))
    sbuf_append(&sb, buf);
  str_set(map(reg), sbuf_buf(&sb));
  sbuf_done(&sb);
  fclose(fp);
}
#endif
