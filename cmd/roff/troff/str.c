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
/* the requests on macros and strings */
#include "troff.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void
tr_ds(char **args)
{
  if (args[1])
    str_set(map(args[1]), args[2] ? args[2] : "");
}

void
tr_as(char **args)
{
  int   reg;
  char *s1, *s2, *s;
  reg = map(args[1]);
  s1  = str_get(reg) ? str_get(reg) : "";
  s2  = args[2] ? args[2] : "";
  s   = emalloc(strlen(s1) + strlen(s2) + 1);
  strcpy(s, s1);
  strcat(s, s2);
  str_set(reg, s);
  free(s);
}

void
tr_rm(char **args)
{
  int i;
  for (i = 1; args[i]; i++)
    str_rm(map(args[i]));
}

void
tr_rn(char **args)
{
  if (!args[2])
    return;
  str_rn(map(args[1]), map(args[2]));
}

static void
macrobody(struct sbuf *sbuf, char *end)
{
  int   first = 1;
  int   c;
  char *req = NULL;
  cp_back('\n');
  cp_copymode(1);
  while ((c = cp_next()) >= 0) {
    if (sbuf && !first)
      sbuf_add(sbuf, c);
    first = 0;
    if (c == '\n') {
      if ((c = cp_next()) != c_cc) {
        cp_back(c);
        continue;
      }
      req = args_readname(n_cp);
      if (!strcmp(end, req)) {
        in_push(end, NULL);
        cp_back(c_cc);
        break;
      }
      if (sbuf) {
        sbuf_add(sbuf, c_cc);
        sbuf_append(sbuf, req);
      }
      free(req);
      req = NULL;
    }
  }
  free(req);
  cp_copymode(0);
}

void
tr_de(char **args)
{
  struct sbuf sbuf;
  int         id;
  if (!args[1])
    return;
  id = map(args[1]);
  sbuf_init(&sbuf);
  if (args[0][1] == 'a' && args[0][2] == 'm' && str_get(id))
    sbuf_append(&sbuf, str_get(id));
  macrobody(&sbuf, args[2] ? args[2] : ".");
  str_set(id, sbuf_buf(&sbuf));
  sbuf_done(&sbuf);
  if (!n_cp && args[3]) /* parse the arguments as request argv[3] */
    str_dset(id, str_dget(map(args[3])));
}

void
tr_ig(char **args)
{
  macrobody(NULL, args[1] ? args[1] : ".");
}

#if FEATURE_TROFF_CHOP
void
tr_chop(char **args)
{
  struct sbuf sbuf;
  int         id;
  id = map(args[1]);
  if (str_get(id)) {
    sbuf_init(&sbuf);
    sbuf_append(&sbuf, str_get(id));
    if (!sbuf_empty(&sbuf)) {
      sbuf_cut(&sbuf, sbuf_len(&sbuf) - 1);
      str_set(id, sbuf_buf(&sbuf));
    }
    sbuf_done(&sbuf);
  }
}

void
tr_co(char **args)
{
  char *src = args[1];
  char *dst = args[2];
  if (src && dst && str_get(map(src)))
    str_set(map(dst), str_get(map(src)));
}

void
tr_coa(char **args)
{
  char *src = args[1];
  char *dst = args[2];
  if (src && dst && str_get(map(src))) {
    struct sbuf sb;
    sbuf_init(&sb);
    if (str_get(map(dst)))
      sbuf_append(&sb, str_get(map(dst)));
    sbuf_append(&sb, str_get(map(src)));
    str_set(map(dst), sbuf_buf(&sb));
    sbuf_done(&sb);
  }
}
#endif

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
