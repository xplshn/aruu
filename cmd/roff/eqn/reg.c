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
/* the troff registers an equation takes and gives back */
#include <stdlib.h>
#include <string.h>

#include "eqn.h"

// string registers below this are the one lines are collected in and what may be near it
enum { SREG_FIRST = 12 };

struct reg {
  char name[12]; // the number, marked when troff would cut it
  char num[16];  // \n of it
  char str[16];  // \* of it
};

// numbers handed out, and those given back which go out again first
struct pool {
  int  max;
  int *free, nfree, freecap;
  int *live, nlive, livecap;
};

static struct reg **regs;
static int          nregs;
static struct pool  numbers, strings;

static void
push(int **v, int *n, int *cap, int val)
{
  if (*n == *cap) {
    *cap = *cap ? 2 * *cap : 64;
    *v   = ereallocarray(*v, *cap, sizeof(**v));
  }
  (*v)[(*n)++] = val;
}

static struct reg *
reg_get(int id)
{
  while (id >= nregs) {
    struct reg *r = emalloc(sizeof(*r));
    regs          = ereallocarray(regs, nregs + 1, sizeof(*regs));
    // troff names have two characters, so a longer number is marked
    snprintf(r->name, sizeof(r->name), "%s%02d", nregs > 99 ? ROFF_MARK : "", nregs);
    snprintf(r->num, sizeof(r->num), "\\n%s", escarg(r->name));
    snprintf(r->str, sizeof(r->str), "\\*%s", escarg(r->name));
    regs[nregs++] = r;
  }
  return regs[id];
}

static int
take(struct pool *p)
{
  int id = p->nfree ? p->free[--p->nfree] : ++p->max;
  reg_get(id);
  push(&p->live, &p->nlive, &p->livecap, id);
  return id;
}

static void
give(struct pool *p, int id)
{
  int i;
  for (i = p->nlive - 1; i >= 0; i--) {
    if (p->live[i] == id) {
      memmove(p->live + i, p->live + i + 1, (--p->nlive - i) * sizeof(*p->live));
      break;
    }
  }
  push(&p->free, &p->nfree, &p->freecap, id);
}

int
sregmk(void)
{
  return take(&strings);
}

void
sregrm(int id)
{
  give(&strings, id);
}

int
nregmk(void)
{
  return take(&numbers);
}

void
nregrm(int id)
{
  give(&numbers, id);
}

int
nreg_mark(void)
{
  return numbers.nlive;
}

// in the order they were taken, so the last taken goes out first again
void
nreg_release(int mark)
{
  int i;
  for (i = mark; i < numbers.nlive; i++)
    push(&numbers.free, &numbers.nfree, &numbers.freecap, numbers.live[i]);
  numbers.nlive = MIN(numbers.nlive, mark);
}

const char *
sregname(int id)
{
  return reg_get(id)->name;
}

const char *
sreg(int id)
{
  return reg_get(id)->str;
}

const char *
nregname(int id)
{
  return reg_get(id)->name;
}

const char *
nreg(int id)
{
  return reg_get(id)->num;
}

/* free all allocated registers */
void
reg_reset(void)
{
  numbers.max = numbers.nfree = numbers.nlive = 0;
  strings.nfree = strings.nlive = 0;
  strings.max                   = SREG_FIRST - 1;
}

void
reg_done(void)
{
  while (nregs)
    free(regs[--nregs]);
  free(regs);
  free(numbers.free);
  free(numbers.live);
  free(strings.free);
  free(strings.live);
}

const char *
escarg(const char *name)
{
  static char buf[64];
  if (!name[1])
    snprintf(buf, sizeof(buf), "%c", name[0]);
  else if (!name[2])
    snprintf(buf, sizeof(buf), "(%c%c", name[0], name[1]);
  else
    snprintf(buf, sizeof(buf), "[%s%s]", name[0] == ROFF_MARKC ? "" : ROFF_MARK, name);
  return buf;
}
