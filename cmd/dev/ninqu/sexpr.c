#include "ninqu.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* track nesting so $(EXTRA_LIBS:$(BASESTEM)) does not stop at the
 * inner close paren. shared by kv_expand and subst_tmpl */
const char *
find_dollar_close(const char *inner)
{
  const char *scan  = inner;
  int         depth = 1;

  while (*scan) {
    if (scan[0] == '$' && scan[1] == '(') {
      depth++;
      scan += 2;
      continue;
    }
    if (*scan == ')') {
      if (--depth == 0)
        return scan;
    }
    scan++;
  }
  return NULL;
}

struct SNode *
snode_atom(const char *s, int line)
{
  struct SNode *n = ecalloc(1, sizeof *n);
  n->kind         = S_ATOM;
  n->atom         = estrdup(s);
  n->line         = line;
  return n;
}

struct SNode *
snode_list(int line)
{
  struct SNode *n = ecalloc(1, sizeof *n);
  n->kind         = S_LIST;
  n->line         = line;
  return n;
}

void
snode_push(struct SNode *list, struct SNode *kid)
{
  if (list->nkids == 0) {
    list->kids = emalloc(8 * sizeof *list->kids);
  } else {
    int cap = 8;
    while (cap < list->nkids)
      cap *= 2;
    if (list->nkids == cap)
      list->kids = erealloc(list->kids, (size_t)cap * 2 * sizeof *list->kids);
  }
  list->kids[list->nkids++] = kid;
}

void
snode_free(struct SNode *n)
{
  int i;
  if (!n)
    return;
  if (n->kind == S_LIST) {
    for (i = 0; i < n->nkids; i++)
      snode_free(n->kids[i]);
    free(n->kids);
  }
  free(n->atom);
  free(n);
}

/* deep copy. a template body is parsed from a file that gets freed
 * once load_manifest returns, so the stored copy cannot point back
 * into that tree */
struct SNode *
snode_clone(struct SNode *n)
{
  struct SNode *out;
  int           i;

  if (!n)
    return NULL;
  if (n->kind == S_ATOM)
    return snode_atom(n->atom, n->line);
  out = snode_list(n->line);
  for (i = 0; i < n->nkids; i++)
    snode_push(out, snode_clone(n->kids[i]));
  return out;
}

/* what an argument says when it stands inside a word: an atom is its text, a group its words
 * joined by blanks. a form in a group has no text, it can only stand where the reference is a whole node */
static char *
bind_text(struct SNode *b, const char *param)
{
  struct StrList words = {0};
  char          *out;
  int            i;

  if (b->kind == S_ATOM)
    return estrdup(b->atom);
  for (i = 0; i < b->nkids; i++) {
    if (b->kids[i]->kind != S_ATOM)
      eprintf("manifest: line %d: $(%s) holds a form, it can only stand alone\n", b->line, param);
    sl_push(&words, b->kids[i]->atom);
  }
  out = sl_join(&words);
  free(words.v);
  return out;
}

/* replace each $(PARAM) with its argument text. any other $(...) is
 * copied verbatim for the later kv_expand pass, so a template body
 * can reference $(BASESTEM) the same way a hand-written rule does */
char *
subst_tmpl(const char *s, struct StrList *params, struct SNode **bind)
{
  size_t      cap = strlen(s) * 2 + 64, len = 0;
  char       *out = emalloc(cap);
  const char *p   = s;

  while (*p) {
    if (p[0] == '$' && p[1] == '(') {
      const char *inner = p + 2;
      const char *close = find_dollar_close(inner);

      if (close) {
        char   name[256];
        size_t nl = (size_t)(close - inner);
        char  *text = NULL;
        size_t tokl;
        int    pi;

        if (nl >= sizeof name)
          nl = sizeof name - 1;
        memcpy(name, inner, nl);
        name[nl] = '\0';

        for (pi = 0; pi < params->n; pi++)
          if (strcmp(params->v[pi], name) == 0)
            break;

        if (pi < params->n)
          text = bind_text(bind[pi], name);
        tokl = text ? strlen(text) : (size_t)(close - p) + 1;
        while (len + tokl + 1 >= cap) {
          cap *= 2;
          out = erealloc(out, cap);
        }
        memcpy(out + len, text ? text : p, tokl);
        len += tokl;
        free(text);
        p = close + 1;
        continue;
      }
    }
    if (len + 2 >= cap) {
      cap *= 2;
      out = erealloc(out, cap);
    }
    out[len++] = *p++;
  }
  out[len] = '\0';
  return out;
}

/* the index of the parameter an atom is, when the atom is nothing but its reference */
static int
param_ref(const char *atom, struct StrList *params)
{
  const char *close;
  size_t      len = strlen(atom);
  int         i;

  if (atom[0] != '$' || atom[1] != '(')
    return -1;
  close = find_dollar_close(atom + 2);
  if (!close || (size_t)(close - atom) != len - 1)
    return -1;
  for (i = 0; i < params->n; i++)
    if (strlen(params->v[i]) == len - 3 && strncmp(params->v[i], atom + 2, len - 3) == 0)
      return i;
  return -1;
}

/* a copy of n with its parameters replaced by their arguments (bind, one node a parameter). an
 * argument is a word or a group, a list: the group a rest parameter makes of the arguments it takes,
 * or one written in parentheses. a reference that is a whole node in a list is the argument itself: a
 * word as it is, an empty one not at all (so a template that passes on what it was not given leaves
 * the default of the next one to say), and a group as the nodes it holds, which may be forms, so a group is how a template is given the clauses of
 * its rule. in a word an argument is its text */
struct SNode *
snode_instantiate(struct SNode *n, struct StrList *params, struct SNode **bind)
{
  struct SNode *out;
  char         *text;
  int           i, k, p;

  if (n->kind == S_ATOM) {
    text = subst_tmpl(n->atom, params, bind);
    out  = snode_atom(text, n->line);
    free(text);
    return out;
  }
  out = snode_list(n->line);
  for (i = 0; i < n->nkids; i++) {
    struct SNode *kid = n->kids[i];

    p = kid->kind == S_ATOM ? param_ref(kid->atom, params) : -1;
    if (p < 0) {
      snode_push(out, snode_instantiate(kid, params, bind));
    } else if (bind[p]->kind == S_LIST) {
      for (k = 0; k < bind[p]->nkids; k++)
        snode_push(out, snode_clone(bind[p]->kids[k]));
    } else if (bind[p]->atom[0]) {
      snode_push(out, snode_clone(bind[p]));
    }
  }
  return out;
}

/* the byte at the end of the text is always the terminator, so the room is one more than the text */
void
sbuf_addn(struct SBuf *b, const char *s, size_t n)
{
  size_t need = b->len + n + 1;

  if (need > b->cap) {
    while (b->cap < need)
      b->cap = b->cap ? b->cap * 2 : 64;
    b->s = erealloc(b->s, b->cap);
  }
  memcpy(b->s + b->len, s, n);
  b->len += n;
  b->s[b->len] = '\0';
}

void
sbuf_put(struct SBuf *b, int c)
{
  char ch = (char)c;

  sbuf_addn(b, &ch, 1);
}

void
sbuf_reset(struct SBuf *b)
{
  b->len = 0;
  if (b->s)
    b->s[0] = '\0';
}

const char *
sbuf_text(struct SBuf *b)
{
  return b->s ? b->s : "";
}

/* swallow a balanced $(...) inside a bare atom */
void
lex_swallow_dollar(struct SLex *lx, struct SBuf *b)
{
  int depth = 1;

  sbuf_put(b, '$');
  sbuf_put(b, '(');
  lx->pos += 2;
  while (depth > 0) {
    int e = lx->src[lx->pos];
    if (e == '\0')
      eprintf("manifest: unterminated $(...) on line %d\n", lx->line);
    if (e == '\n')
      lx->line++;
    if (e == '$' && lx->src[lx->pos + 1] == '(') {
      depth++;
      sbuf_put(b, e);
      sbuf_put(b, lx->src[lx->pos + 1]);
      lx->pos += 2;
      continue;
    }
    sbuf_put(b, e);
    if (e == ')')
      depth--;
    lx->pos++;
  }
}

/* \" \\ \n \t \r \$ are recognized. anything else keeps the backslash
 * so shell escapes like \( survive */
void
lex_string(struct SLex *lx, struct SBuf *b)
{
  int line = lx->line;

  lx->pos++;
  while (lx->src[lx->pos] && lx->src[lx->pos] != '"') {
    int e = lx->src[lx->pos];

    if (e == '\\' && lx->src[lx->pos + 1]) {
      int esc = lx->src[lx->pos + 1];
      switch (esc) {
        case 'n':
          e = '\n';
          break;
        case 't':
          e = '\t';
          break;
        case 'r':
          e = '\r';
          break;
        case '"':
        case '\\':
        case '$':
          e = esc;
          break;
        default:
          sbuf_put(b, '\\');
          e = esc;
          break;
      }
      lx->pos += 2;
    } else {
      lx->pos++;
    }
    if (e == '\n')
      lx->line++;
    sbuf_put(b, e);
  }
  if (lx->src[lx->pos] != '"')
    eprintf("manifest: unterminated string on line %d\n", line);
  lx->pos++;
}

struct SNode *
snode_parse(struct SLex *lx)
{
  struct SBuf    buf = {NULL, 0, 0};
  int            line;
  struct SNode  *root  = snode_list(lx->line);
  struct SNode **stack = emalloc(16 * sizeof *stack);
  int            sp = 0, scap = 16;

  stack[sp++] = root;

  for (;;) {
    int c = lx->src[lx->pos];

    if (c == '\0')
      break;
    if (c == '\n') {
      lx->line++;
      lx->pos++;
      continue;
    }
    if (isspace((unsigned char)c)) {
      lx->pos++;
      continue;
    }
    if (c == ';') {
      while (lx->src[lx->pos] && lx->src[lx->pos] != '\n')
        lx->pos++;
      continue;
    }
    if (c == '(') {
      struct SNode *lst = snode_list(lx->line);
      snode_push(stack[sp - 1], lst);
      if (sp >= scap) {
        scap *= 2;
        stack = erealloc(stack, (size_t)scap * sizeof *stack);
      }
      stack[sp++] = lst;
      lx->pos++;
      continue;
    }
    if (c == ')') {
      if (sp <= 1)
        eprintf("manifest: stray ')' on line %d\n", lx->line);
      sp--;
      lx->pos++;
      continue;
    }
    if (c == '"') {
      line = lx->line;
      sbuf_reset(&buf);
      lex_string(lx, &buf);
      snode_push(stack[sp - 1], snode_atom(sbuf_text(&buf), line));
      continue;
    }

    /* bare atom */
    line = lx->line;
    sbuf_reset(&buf);
    while (lx->src[lx->pos]) {
      int d = lx->src[lx->pos];
      if (d == '(' || d == ')' || d == '"' || d == ';' || isspace((unsigned char)d))
        break;
      if (d == '$' && lx->src[lx->pos + 1] == '(') {
        lex_swallow_dollar(lx, &buf);
        continue;
      }
      sbuf_put(&buf, d);
      lx->pos++;
    }
    snode_push(stack[sp - 1], snode_atom(sbuf_text(&buf), line));
  }

  if (sp != 1)
    eprintf("manifest: %d unclosed '(' at end of file\n", sp - 1);

  free(buf.s);
  free(stack);
  return root;
}

int
s_is_list(struct SNode *n)
{
  return n && n->kind == S_LIST;
}

const char *
s_head(struct SNode *n)
{
  if (!s_is_list(n) || n->nkids == 0 || n->kids[0]->kind != S_ATOM)
    return NULL;
  return n->kids[0]->atom;
}
