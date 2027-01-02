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
#include "eqn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NREGS 2048

static int  sreg_max;         /* maximum allocated string register */
static int  sreg_free[NREGS]; /* free string registers */
static int  sreg_n;           /* number of items in sreg_free[] */
static char sreg_name[NREGS][RLEN];
static char sreg_read[NREGS][RLEN];

static int  nreg_max;
static int  nreg_free[NREGS];
static int  nreg_n;
static char nreg_name[NREGS][RLEN];
static char nreg_read[NREGS][RLEN];

// troff names have two characters, so a longer number is marked
static void
regname(char *name, int id)
{
  snprintf(name, RLEN, "%s%02d", id > 99 ? ROFF_MARK : "", id);
}

/* allocate a troff string register */
int
sregmk(void)
{
  int id = sreg_n ? sreg_free[--sreg_n] : ++sreg_max;
  regname(sreg_name[id], id);
  snprintf(sreg_read[id], RLEN, "\\*%s", escarg(sreg_name[id]));
  return id;
}

/* free a troff string register */
void
sregrm(int id)
{
  sreg_free[sreg_n++] = id;
}

char *
sregname(int id)
{
  return sreg_name[id];
}

char *
sreg(int id)
{
  return sreg_read[id];
}

/* allocate a troff number register */
int
nregmk(void)
{
  int id = nreg_n ? nreg_free[--nreg_n] : ++nreg_max;
  regname(nreg_name[id], id);
  snprintf(nreg_read[id], RLEN, "\\n%s", escarg(nreg_name[id]));
  return id;
}

/* free a troff number register */
void
nregrm(int id)
{
  nreg_free[nreg_n++] = id;
}

char *
nregname(int id)
{
  return nreg_name[id];
}

char *
nreg(int id)
{
  return nreg_read[id];
}

/* free all allocated registers */
void
reg_reset(void)
{
  nreg_max = 0;
  nreg_n   = 0;
  sreg_max = 11;
  sreg_n   = 0;
}

/* format the argument of a troff escape like \s or \f */
char *
escarg(char *arg)
{
  static char buf[256];
  if (!arg[1])
    sprintf(buf, "%c", arg[0]);
  else if (!arg[2])
    sprintf(buf, "(%c%c", arg[0], arg[1]);
  else
    sprintf(buf, "[%s%s]", arg[0] == ROFF_MARKC ? "" : ROFF_MARK, arg);
  return buf;
}
