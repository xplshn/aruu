#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"
#include "cc.h"
#include "pp.h"

/* 6.8.1 labeled statements */
static struct scope *
leave(struct func *f, struct scope *s)
{
  funccleanup(f, s->cleanups, s->parent->cleanups);
  return delscope(s);
}

static void
incase(struct scope *s)
{
  if (s->cleanups != s->switchcases->cleanups)
    error(&tok.loc, "a case in the scope of a variable with a cleanup");
}

struct gotolabel *
scopelabel(struct scope *s, char *name)
{
  struct scope      *p;
  struct locallabel *l;

  for (p = s; p && p->func == s->func; p = p->parent)
    for (l = p->labels; l; l = l->next)
      if (strcmp(l->name, name) == 0)
        return l->label;
  return funcgoto(s->func, name);
}

/* __label__ a, b; */
static bool
locallabels(struct scope *s)
{
  struct locallabel *l;

  if (!consume(T__LABEL__))
    return false;
  do {
    l         = xmalloc(sizeof(*l));
    l->name   = expect(TIDENT, "after '__label__'");
    l->label  = mklabel((char *)l->name);
    l->next   = s->labels;
    s->labels = l;
  } while (consume(TCOMMA));
  expect(TSEMICOLON, "after the labels");
  return true;
}

static bool
label(struct func *f, struct scope *s)
{
  char              *name;
  struct gotolabel  *g;
  struct block      *b;
  unsigned long long i, hi;

  stdattributes(s);
  switch (tok.kind) {
    case TCASE:
      next();
      if (!s->switchcases)
        error(&tok.loc, "'case' label must be in switch");
      incase(s);
      b = mkblock("switch_case");
      funclabel(f, b);
      i = hi = caseconstexpr(s, s->switchcases->type);
      if (consume(TELLIPSIS))
        hi = caseconstexpr(s, s->switchcases->type);
      switchcase(s->switchcases, i, hi, b);
      expect(TCOLON, "after case expression");
      break;
    case TDEFAULT:
      next();
      if (!s->switchcases)
        error(&tok.loc, "'default' label must be in switch");
      if (s->switchcases->defaultlabel)
        error(&tok.loc, "multiple 'default' labels");
      incase(s);
      expect(TCOLON, "after 'default'");
      s->switchcases->defaultlabel = mkblock("switch_default");
      funclabel(f, s->switchcases->defaultlabel);
      break;
    default:
      if (tok.kind < TIDENT)
        return false;
      name = tokenstr(tok.kind);
      if (!peek(TCOLON))
        return false;
      g = scopelabel(s, name);
      if (g->defined)
        error(&tok.loc, "label '%s' is defined twice", name);
      g->defined  = true;
      g->cleanups = s->cleanups;
      funclabel(f, g->label);
      break;
  }
  return true;
}

static void
labelstmt(struct func *f, struct scope *s)
{
  while (label(f, s))
    ;
  stmt(f, s);
}

static bool
startsstatement(enum tokenkind kind)
{
  switch (kind) {
    case TLBRACE:
    case TSEMICOLON:
    case TIF:
    case TSWITCH:
    case TWHILE:
    case TDO:
    case TFOR:
    case TGOTO:
    case TCONTINUE:
    case TBREAK:
    case TRETURN:
    case T__ASM__:
    case TCASE:
    case TDEFAULT:
      return true;
    default:
      return false;
  }
}

/* a declaration among statements, whose initializer takes temporaries as a statement does */
static bool
declaration(struct func *f, struct scope *s)
{
  bool was;

  funchold(f);
  was = decl(s, f);
  funcrelease(f);
  return was;
}

/* a block whose value is that of the expression it ends with */
struct expr *
stmtexpr(struct scope *s)
{
  struct func  *f = s->func;
  struct block *start, *end;
  struct value *v = NULL;
  struct type  *t = &typevoid;
  struct expr  *e;

  if (!f)
    error(&tok.loc, "a statement expression outside a function");
  end = funcdetach(f, &start);
  next();
  s = mkscope(s);
  while (tok.kind != TRBRACE) {
    if (locallabels(s) || label(f, s) || declaration(f, s))
      continue;
    stdattributes(s);
    if (startsstatement(tok.kind)) {
      stmt(f, s);
      continue;
    }
    e = expr(s);
    expect(TSEMICOLON, "after expression");
    if (tok.kind == TRBRACE) {
      if (e->kind == EXPRBITFIELD)
        e = exprpromote(e);
      t = e->type;
      v = funcexpr(f, e);
    } else {
      funcexpr(f, e);
    }
    delexpr(e);
  }
  if (v && s->cleanups != s->parent->cleanups)
    v = funckeep(f, t, v);
  s = leave(f, s);
  next();

  e               = xmalloc(sizeof(*e));
  *e              = (struct expr){.kind = EXPRSTMT, .type = t};
  e->u.stmt.value = v;
  e->u.stmt.end   = funcattach(f, end);
  e->u.stmt.start = start;
  return e;
}

static void statement(struct func *, struct scope *);

void
stmt(struct func *f, struct scope *s)
{
  funchold(f);
  statement(f, s);
  funcrelease(f);
}

/* 6.8 statements and blocks */
static void
statement(struct func *f, struct scope *s)
{
  char              *name;
  struct expr       *e;
  struct type       *t;
  struct value      *v;
  struct block      *b[4];
  struct switchcases swtch;

  stdattributes(s);
  switch (tok.kind) {
    /* 6.8.2 compound statement */
    case TLBRACE:
      next();
      s = mkscope(s);
      while (tok.kind != TRBRACE) {
        if (!locallabels(s) && !label(f, s) && !declaration(f, s))
          stmt(f, s);
      }
      s = leave(f, s);
      next();
      break;

    /* 6.8.3 expression statement */
    case TSEMICOLON:
      next();
      break;
    default:
      e = expr(s);
      v = funcexpr(f, e);
      delexpr(e);
      expect(TSEMICOLON, "after expression statement");
      break;

    /* 6.8.4 selection statement */
    case TIF:
      next();
      s = mkscope(s);
      expect(TLPAREN, "after 'if'");
      e = expr(s);
      t = e->type;
      if (!(t->prop & PROPSCALAR))
        error(
            &tok.loc,
            "controlling expression of if "
            "statement must have scalar type"
        );
      b[0] = mkblock("if_true");
      b[1] = mkblock("if_false");
      funcbranch(f, e, b[0], b[1]);
      delexpr(e);
      expect(TRPAREN, "after expression");

      funclabel(f, b[0]);
      s = mkscope(s);
      labelstmt(f, s);
      s = leave(f, s);

      if (consume(TELSE)) {
        b[2] = mkblock("if_join");
        funcjmp(f, b[2]);
        funclabel(f, b[1]);
        s = mkscope(s);
        labelstmt(f, s);
        s = leave(f, s);
        funclabel(f, b[2]);
      } else {
        funclabel(f, b[1]);
      }
      s = leave(f, s);
      break;
    case TSWITCH:
      next();

      s = mkscope(s);
      expect(TLPAREN, "after 'switch'");
      e = expr(s);
      expect(TRPAREN, "after expression");

      if (!(e->type->prop & PROPINT))
        error(
            &tok.loc,
            "controlling expression of switch "
            "statement must have integer type"
        );
      e = exprpromote(e);

      swtch.root         = NULL;
      swtch.type         = e->type;
      swtch.defaultlabel = NULL;

      b[0] = mkblock("switch_cond");
      b[1] = mkblock("switch_join");

      v = funcexpr(f, e);
      funcjmp(f, b[0]);
      s              = mkscope(s);
      s->breaklabel  = b[1];
      s->breakclean  = s->cleanups;
      s->switchcases = &swtch;
      swtch.cleanups = s->cleanups;
      labelstmt(f, s);
      funcjmp(f, b[1]);

      funclabel(f, b[0]);
      funcswitch(f, v, &swtch, swtch.defaultlabel ? swtch.defaultlabel : b[1]);
      s = leave(f, s);

      funclabel(f, b[1]);
      s = leave(f, s);
      break;

    /* 6.8.5 iteration statements */
    case TWHILE:
      next();
      s = mkscope(s);
      expect(TLPAREN, "after 'while'");
      e = expr(s);
      t = e->type;
      if (!(t->prop & PROPSCALAR))
        error(
            &tok.loc,
            "controlling expression of loop must "
            "have scalar type"
        );
      expect(TRPAREN, "after expression");

      b[0] = mkblock("while_cond");
      b[1] = mkblock("while_body");
      b[2] = mkblock("while_join");

      funclabel(f, b[0]);
      funcbranch(f, e, b[1], b[2]);
      funclabel(f, b[1]);
      s                = mkscope(s);
      s->continuelabel = b[0];
      s->continueclean = s->cleanups;
      s->breaklabel    = b[2];
      s->breakclean    = s->cleanups;
      labelstmt(f, s);
      s = leave(f, s);
      funcjmp(f, b[0]);
      funclabel(f, b[2]);
      s = leave(f, s);
      break;
    case TDO:
      next();

      b[0] = mkblock("do_body");
      b[1] = mkblock("do_cond");
      b[2] = mkblock("do_join");

      s                = mkscope(s);
      s                = mkscope(s);
      s->continuelabel = b[1];
      s->continueclean = s->cleanups;
      s->breaklabel    = b[2];
      s->breakclean    = s->cleanups;
      funclabel(f, b[0]);
      labelstmt(f, s);
      s = leave(f, s);

      expect(TWHILE, "after 'do' statement");
      expect(TLPAREN, "after 'while'");
      funclabel(f, b[1]);
      e = expr(s);
      t = e->type;
      if (!(t->prop & PROPSCALAR))
        error(
            &tok.loc,
            "controlling expression of loop must "
            "have scalar type"
        );
      expect(TRPAREN, "after expression");

      funcbranch(f, e, b[0], b[2]);
      funclabel(f, b[2]);
      s = leave(f, s);
      expect(TSEMICOLON, "after 'do' statement");
      break;
    case TFOR:
      next();
      expect(TLPAREN, "after 'for'");
      s = mkscope(s);
      if (!decl(s, f)) {
        if (tok.kind != TSEMICOLON) {
          e = expr(s);
          funcexpr(f, e);
          delexpr(e);
        }
        expect(TSEMICOLON, NULL);
      }

      b[0] = mkblock("for_cond");
      b[1] = mkblock("for_body");
      b[2] = mkblock("for_cont");
      b[3] = mkblock("for_join");

      funclabel(f, b[0]);
      if (tok.kind != TSEMICOLON) {
        e = expr(s);
        t = e->type;
        if (!(t->prop & PROPSCALAR))
          error(
              &tok.loc,
              "controlling expression of "
              "loop must have scalar type"
          );
        funcbranch(f, e, b[1], b[3]);
        delexpr(e);
      }
      expect(TSEMICOLON, NULL);
      e = tok.kind == TRPAREN ? NULL : expr(s);
      expect(TRPAREN, NULL);

      funclabel(f, b[1]);
      s                = mkscope(s);
      s->breaklabel    = b[3];
      s->breakclean    = s->cleanups;
      s->continuelabel = b[2];
      s->continueclean = s->cleanups;
      labelstmt(f, s);
      s = leave(f, s);

      funclabel(f, b[2]);
      if (e) {
        funcexpr(f, e);
        delexpr(e);
      }
      funcjmp(f, b[0]);
      funclabel(f, b[3]);
      s = leave(f, s);
      break;

    /* 6.8.6 jump statements */
    case TGOTO:
      next();
      if (consume(TMUL)) {
        e = expr(s);
        if (e->type->kind != TYPEPOINTER)
          error(&tok.loc, "goto * needs a pointer");
        funccomputedgoto(f, s->cleanups, funcexpr(f, e));
        delexpr(e);
      } else {
        name = expect(TIDENT, "after 'goto'");
        funcjmp(f, funcgotoblock(f, s->cleanups, scopelabel(s, name)));
      }
      expect(TSEMICOLON, "after 'goto' statement");
      break;
    case TCONTINUE:
      next();
      if (!s->continuelabel)
        error(&tok.loc, "'continue' statement must be in loop");
      funccleanup(f, s->cleanups, s->continueclean);
      funcjmp(f, s->continuelabel);
      expect(TSEMICOLON, "after 'continue' statement");
      break;
    case TBREAK:
      next();
      if (!s->breaklabel)
        error(&tok.loc, "'break' statement must be in loop or switch");
      funccleanup(f, s->cleanups, s->breakclean);
      funcjmp(f, s->breaklabel);
      expect(TSEMICOLON, "after 'break' statement");
      break;
    case TRETURN:
      next();
      t = functype(f);
      if (t->base != &typevoid) {
        e = exprassign(expr(s), t->base);
        v = funcexpr(f, e);
        delexpr(e);
        if (s->cleanups)
          v = funckeep(f, t->base, v);
      } else {
        v = NULL;
        /* not of the language, but every compiler takes the return of a call that returns nothing
         */
        if (tok.kind != TSEMICOLON) {
          e = expr(s);
          if (e->type != &typevoid)
            error(&tok.loc, "a function that returns nothing returns a value");
          ppextension(
              &tok.loc,
              "returning an expression from a function that returns nothing is not in ISO C"
          );
          funcexpr(f, e);
          delexpr(e);
        }
      }
      funccleanup(f, s->cleanups, NULL);
      funcret(f, v);
      expect(TSEMICOLON, "after 'return' statement");
      break;

    case T__ASM__:
      asmstmt(f, s);
      break;
  }
}
