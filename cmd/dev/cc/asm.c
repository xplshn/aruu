/* inline assembly: what is read of the statement and said to qbe, which
 * chooses the registers. an operand is its value or its address in a block
 * that qbe.c fills before and reads after */
#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"

/* what a constraint may be satisfied by */
#define ANYREG "rqQRlgabcdSDxXA{"
#define ANYMEM "moV"
/* the two at the top of the x87 stack, which are reached through memory */
#define ANYX87 "tu"
#define ANYIMM "ineNIJKLMZOsEFg"

/* whether the constraint takes an operand in memory */
static bool
inmemory(const char *cons)
{
  return strpbrk(cons, ANYMEM) || (targ->memregs && strpbrk(cons, targ->memregs));
}

/* whether the constraint takes an operand in a register */
static bool
inregister(const char *cons)
{
  for (; *cons; cons++)
    if ((strchr(ANYREG, *cons) && !(targ->memregs && strchr(targ->memregs, *cons)))
        || (targ->floatregs && strchr(targ->floatregs, *cons)))
      return true;
  return false;
}

static void
add(struct array *a, const char *s)
{
  arrayaddbuf(a, s, strlen(s));
}

static char *
finish(struct array *a)
{
  arrayaddbuf(a, "", 1);
  return a->val;
}

static char *
string(const char *context)
{
  struct stringlit lit;

  tokencheck(&tok, TSTRINGLIT, context);
  if (stringconcat(&lit, true)->size != 1)
    error(&tok.loc, "%s is not a plain string", context);
  return lit.data;
}

/* whether an integer constant is one the letters of a constraint take */
static bool
fits(const char *cons, struct expr *e)
{
  unsigned long long u = e->u.constant.u;
  long long          v;
  int                shift;

  shift = 64 - 8 * (int)e->type->size;
  v     = (long long)(u << shift) >> shift;
  u     = u << shift >> shift;
  return strpbrk(cons, "insEF") || (strpbrk(cons, "ge") && v >= INT32_MIN && v <= INT32_MAX)
         || (strchr(cons, 'Z') && u <= UINT32_MAX) || (strchr(cons, 'N') && u <= 255)
         || (strchr(cons, 'I') && u <= 31) || (strchr(cons, 'J') && u <= 63)
         || (strchr(cons, 'K') && v >= -128 && v <= 127)
         || (strchr(cons, 'L') && (u == 0xff || u == 0xffff)) || (strchr(cons, 'M') && u <= 3)
         || (strchr(cons, 'O') && u <= 127);
}

/* the constant an input stands for, when its constraint takes it */
static char *
immediate(const char *cons, struct expr **e)
{
  struct expr *c;

  if (!strpbrk(cons, ANYIMM))
    return NULL;
  c = *e = eval(*e);
  if (c->kind == EXPRCONST)
    return c->type->prop & PROPFLOAT || !fits(cons, c) ? NULL : asmconst(c);
  /* an address is not known to fit where only a number is sure to */
  return strpbrk(cons, "is") ? asmconst(c) : NULL;
}

static size_t
named(struct asmstmt *a, const char *name, size_t len)
{
  size_t i;

  for (i = 0; i < a->nop; i++)
    if (a->op[i].name && strlen(a->op[i].name) == len && memcmp(a->op[i].name, name, len) == 0)
      return i;
  error(&tok.loc, "no assembly operand is named '%.*s'", (int)len, name);
  /* error does not return */
  return 0;
}

/* [name] "constraint" (expression) */
static void
operand(struct scope *s, struct asmstmt *a, bool output)
{
  struct asmoperand *op;
  struct decl       *d;
  struct array       cons = {0};
  char              *p, num[24], mods[4];
  int                nmods;

  a->op = xreallocarray(a->op, a->nop + 1, sizeof(*a->op));
  op    = &a->op[a->nop];
  memset(op, 0, sizeof(*op));
  if (consume(TLBRACK)) {
    op->name = expect(TIDENT, "as the name of an operand");
    expect(TRBRACK, "after the name of an operand");
  }
  p = string("a constraint");
  for (nmods = 0; *p && strchr("=+&%*?!#", *p); p++)
    if (strchr("=+&", *p) && nmods < 3)
      mods[nmods++] = *p;
  mods[nmods] = '\0';
  /* of several alternatives the first is taken */
  p[strcspn(p, ",")] = '\0';

  expect(TLPAREN, "before an operand");
  op->expr = expr(s);
  expect(TRPAREN, "after an operand");
  op->out = strpbrk(mods, "=+") != NULL;
  op->in  = !output || strchr(mods, '+');
  if (output != op->out)
    error(
        &tok.loc,
        output ? "an output constraint begins with '=' or '+'"
               : "an input constraint has no '=' or '+'"
    );
  if (output && !op->expr->lvalue && !op->expr->decayed)
    error(&tok.loc, "an output operand is not an object that can be written");

  if (*p == '[') {
    size_t len = strcspn(p + 1, "]");

    snprintf(num, sizeof(num), "%zu", named(a, p + 1, len));
    p = num;
  }
  d = op->expr->kind == EXPRIDENT ? op->expr->u.ident.decl : NULL;
  if (d && d->kind == DECLOBJECT && d->reg && inregister(p)) {
    const char *reg = d->asmname + (*d->asmname == '%');

    add(&cons, "{");
    add(&cons, reg);
    add(&cons, "}");
    p = finish(&cons);
    /* a variable named twice is still one value in one register */
    for (size_t i = 0; op->in && i < a->nop; i++) {
      struct asmoperand *o = &a->op[i];

      if (o->in && o->expr->kind == EXPRIDENT && o->expr->u.ident.decl == d) {
        snprintf(num, sizeof(num), "%zu", i);
        p = num;
        break;
      }
    }
  } else if (!output) {
    op->imm = immediate(p, &op->expr);
    /* what only takes a constant may have one once copied into a caller */
    if (!op->imm && strpbrk(p, ANYIMM) && !inregister(p) && !inmemory(p) && s != &filescope
        && op->expr->type->size <= 8
        && (op->expr->type->prop & PROPINT || op->expr->type->kind == TYPEPOINTER)) {
      op->imm   = "?";
      op->defer = true;
    }
  }
  /* a register does not hold two words of 32 bits: what may stay in memory does */
  if (!op->imm && targ->ilp32 && op->expr->type->size > 4 && !strchr(p, 'A')
      && (inmemory(p) || strchr(p, 'g')))
    p = "m";
  if (*p == '@') {
    op->flag = true;
  } else if (!op->imm && !isdigit((unsigned char)*p) && !inregister(p)) {
    op->x87 = strpbrk(p, ANYX87) != NULL;
    if (!inmemory(p) && !op->x87)
      error(
          &tok.loc,
          strpbrk(p, ANYIMM) ? "operand of constraint '%s' is not a constant it takes"
                             : "constraint '%s' is not supported",
          p
      );
    op->mem = true;
    /* qbe knows memory as m */
    if (!op->x87)
      p = "m";
    if (!op->x87 && targ->symbolmem && op->expr->lvalue && !op->expr->decayed)
      op->imm = asmmemory(op->expr);
  }
  op->cons = xmalloc(nmods + strlen(p) + 1);
  strcpy(op->cons, mods);
  strcat(op->cons, p);

  /* one that goes where an x87 operand is goes there too */
  if (isdigit((unsigned char)*p)) {
    size_t n = strtoul(p, NULL, 10);

    if (n < a->nop && a->op[n].x87)
      op->mem = op->x87 = true;
  }
  /* an array is written through memory, as *(int (*)[4])p is, and never as a value */
  if (output && op->expr->decayed && !op->mem)
    error(&tok.loc, "an output operand is not an object that can be written");

  op->size = op->expr->type->size;
  if (!op->x87 && op->size != 1 && op->size != 2 && op->size != 4 && op->size != 8) {
    if (!op->mem)
      error(&tok.loc, "an operand in a register is of 1, 2, 4 or 8 bytes");
    op->size = 8;
  }
  a->nop++;
}

/* the template with names and labels as the numbers qbe counts by. a
 * statement with no operand list is taken as it is written */
static char *template(const char *s, struct asmstmt *a, char **labels, bool basic)
{
  struct array out = {0};
  char         num[32];
  const char  *p;
  size_t       i, n, len, inout;
  int          mod;

  for (i = inout = 0; i < a->nop; i++)
    inout += a->op[i].out && a->op[i].in;
  while (*s) {
    if (basic && strchr("%{|}", *s))
      add(&out, "%");
    if (basic || *s != '%') {
      arrayaddbuf(&out, s++, 1);
      continue;
    }
    p   = s + 1;
    mod = isalpha((unsigned char)*p) ? *p++ : 0;
    if (*p == '[') {
      len = strcspn(++p, "]");
      if (mod == 'l') {
        for (n = 0; n < a->nlabel; n++)
          if (strlen(labels[n]) == len && memcmp(labels[n], p, len) == 0)
            break;
        if (n == a->nlabel)
          error(&tok.loc, "no assembly label is named '%.*s'", (int)len, p);
        n += a->nop;
      } else {
        n = named(a, p, len);
      }
      p += len + (p[len] == ']');
    } else if (isdigit((unsigned char)*p)) {
      n = strtoul(p, (char **)&p, 10);
      /* gcc counts an operand that is read and written twice */
      if (mod == 'l')
        n -= inout;
    } else {
      /* %% and the like, both bytes of it */
      len = *p ? 2 : 1;
      arrayaddbuf(&out, s, len);
      s += len;
      continue;
    }
    if (mod)
      snprintf(num, sizeof(num), "%%%c%zu", mod, n);
    else
      snprintf(num, sizeof(num), "%%%zu", n);
    add(&out, num);
    s = p;
  }
  return finish(&out);
}

/* asm [qualifiers] ( "template" : outputs : inputs : clobbers : labels ) ; */
void
asmstmt(struct func *f, struct scope *s)
{
  struct asmstmt a       = {0};
  struct array   clobber = {0}, spec = {0};
  char         **labels = NULL, *tmpl, num[32];
  size_t         i;
  int            section;

  next();
  while (consume(TVOLATILE) || consume(TINLINE) || consume(TGOTO))
    ;
  expect(TLPAREN, "after 'asm'");
  tmpl = string("an assembly template");
  for (section = 0;;) {
    if (consume(TCOLON))
      section += 1;
    else if (consume(TCOLONCOLON))
      section += 2;
    else
      break;
    while (tok.kind != TCOLON && tok.kind != TCOLONCOLON && tok.kind != TRPAREN) {
      switch (section) {
        case 1:
        case 2:
          operand(s, &a, section == 1);
          break;
        case 3:
          if (clobber.len)
            add(&clobber, ",");
          add(&clobber, string("a clobber"));
          break;
        case 4:
          labels            = xreallocarray(labels, a.nlabel + 1, sizeof(*labels));
          a.label           = xreallocarray(a.label, a.nlabel + 1, sizeof(*a.label));
          labels[a.nlabel]  = expect(TIDENT, "as a label of 'asm goto'");
          a.label[a.nlabel] = funcgotoblock(f, s->cleanups, scopelabel(s, labels[a.nlabel]));
          a.nlabel++;
          break;
        default:
          error(&tok.loc, "too many ':' in an assembly statement");
      }
      if (!consume(TCOMMA))
        break;
    }
  }
  expect(TRPAREN, "after an assembly statement");
  expect(TSEMICOLON, "after an assembly statement");

  a.tmpl = template(tmpl, &a, labels, section == 0);
  for (i = 0; i < a.nop; i++) {
    if (i)
      add(&spec, ";");
    add(&spec, a.op[i].cons);
    snprintf(num, sizeof(num), ":%d", a.op[i].size);
    add(&spec, num);
    if (a.op[i].imm) {
      add(&spec, ":");
      add(&spec, a.op[i].imm);
    }
  }
  a.spec     = finish(&spec);
  a.clobbers = finish(&clobber);
  funcasm(f, &a);
}

/* asm ( "text" ) ; between declarations */
void
asmfile(void)
{
  char *text;

  next();
  expect(TLPAREN, "after 'asm'");
  text = string("assembly at file scope");
  expect(TRPAREN, "after assembly at file scope");
  expect(TSEMICOLON, "after assembly at file scope");
  emitasmfile(text);
}
