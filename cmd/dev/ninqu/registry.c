#include "ninqu.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Rule     *rules;
int              nrules, rulescap;
struct Group    *groups;
int              ngroups, groupscap;
struct Meta     *metas;
int              nmetas, metascap;
struct Template *templates;
int              ntemplates, templatescap;
struct Inst     *insts;
int              ninsts, instscap;
int              nwanted;

/* a lookup by name or by output scanned every rule, and a kernel manifest of eight thousand rules
 * spent seconds in it. an index maps a key to the rules that have had it, and a lookup answers the
 * lowest such rule whose field still holds the key: a later (out) overrides an earlier one, so an
 * entry can be stale, and the answer is the first match in manifest order, as the scan gave */
struct IndexEnt {
  char *key;
  int  *rules;
  int   nrules, rulescap;
};

struct Index {
  struct IndexEnt *e;
  size_t           cap, n;
};

enum RuleField { FIELD_NAME, FIELD_OUT, FIELD_PRODUCES };

/* the text every text field starts with: shared, so text_set never frees it */
const char no_text[] = "";

/* a field of a rule, group, meta, template, pool, map or step holds a copy of its text, sized to
 * it, so a value is never cut short. the old copy is freed after the new one is made, so s may be
 * the field's own text */
void
text_set(const char **dst, const char *s)
{
  const char *old = *dst;

  *dst = s[0] ? estrdup(s) : no_text;
  if (old != no_text)
    free((char *)old);
}

static struct Index rule_by_name, rule_by_out, rule_by_produces, group_by_name, meta_by_name;
static int         *tmpl_out;
static int          ntmpl_out, tmpl_outcap;

static size_t
index_hash(const char *s)
{
  uint32_t h = 2166136261u;
  for (; *s; s++)
    h = (h ^ (unsigned char)*s) * 16777619u;
  return h;
}

/* the slot that holds key, or the empty slot it would take */
static struct IndexEnt *
index_slot(const struct Index *x, const char *key)
{
  size_t i = index_hash(key) & (x->cap - 1);
  while (x->e[i].key && strcmp(x->e[i].key, key) != 0)
    i = (i + 1) & (x->cap - 1);
  return &x->e[i];
}

static void
index_add(struct Index *x, const char *key, int idx)
{
  struct IndexEnt *s;
  int              k;

  if ((x->n + 1) * 2 > x->cap) {
    struct Index old = *x;
    size_t       i;
    x->cap = old.cap ? old.cap * 2 : 1024;
    x->e   = ecalloc(x->cap, sizeof *x->e);
    x->n   = 0;
    for (i = 0; i < old.cap; i++) {
      if (!old.e[i].key)
        continue;
      *index_slot(x, old.e[i].key) = old.e[i];
      x->n++;
    }
    free(old.e);
  }
  s = index_slot(x, key);
  if (!s->key) {
    s->key = estrdup(key);
    x->n++;
  }
  for (k = 0; k < s->nrules; k++)
    if (s->rules[k] == idx)
      return;
  GROW(s->rules, s->nrules, s->rulescap, 2);
  s->rules[s->nrules++] = idx;
}

/* the lowest rule whose field (named by which, NULL for a name, which does not change) is key */
static int
index_get(const struct Index *x, const char *key, enum RuleField which)
{
  const struct IndexEnt *s;
  int                    k, best = -1;

  if (!x->cap)
    return -1;
  s = index_slot(x, key);
  for (k = 0; s->key && k < s->nrules; k++) {
    const char *now = which == FIELD_OUT        ? rules[s->rules[k]].out
                      : which == FIELD_PRODUCES ? rules[s->rules[k]].produces
                                                : key;
    if (strcmp(now, key) == 0 && (best < 0 || s->rules[k] < best))
      best = s->rules[k];
  }
  return best;
}

struct Rule *
rule_find(const char *name)
{
  int i = index_get(&rule_by_name, name, FIELD_NAME);
  return i < 0 ? NULL : &rules[i];
}

/* match (out) against path. a literal (out) is in the index; one with $(...) is expanded, and
 * those are few, so they are scanned. the lowest rule index wins in both, as before */
struct Rule *
rule_find_output(const char *path)
{
  int best = index_get(&rule_by_out, path, FIELD_OUT);
  int k;

  for (k = 0; k < ntmpl_out; k++) {
    int   r = tmpl_out[k];
    char *exp;
    int   ok;
    if ((best >= 0 && r >= best) || !strchr(rules[r].out, '$'))
      continue;
    exp = kv_expand(rules[r].out);
    ok  = strcmp(exp, path) == 0;
    free(exp);
    if (ok)
      best = r;
  }
  return best < 0 ? NULL : &rules[best];
}

struct Rule *
rule_find_produces(const char *name)
{
  int i = index_get(&rule_by_produces, name, FIELD_PRODUCES);
  return i < 0 ? NULL : &rules[i];
}

/* (out) and (produces) may be set again: the last one is the rule's, as the manifest has always
 * said */
void
rule_set_out(struct Rule *r, const char *s)
{
  int idx = (int)(r - rules);

  text_set(&r->out, s);
  if (!s[0])
    return;
  if (strchr(s, '$')) {
    GROW(tmpl_out, ntmpl_out, tmpl_outcap, 16);
    tmpl_out[ntmpl_out++] = idx;
  } else {
    index_add(&rule_by_out, s, idx);
  }
}

void
rule_set_produces(struct Rule *r, const char *s)
{
  text_set(&r->produces, s);
  if (s[0])
    index_add(&rule_by_produces, s, (int)(r - rules));
}

struct Pool *pools;
int          npools, poolscap;

/* every rule of a pool says its depth and ninja takes one line for it, so two answers are an error
 */
int
pool_use(const char *name, int depth)
{
  const char *c;
  int         i;

  for (c = name; *c; c++)
    if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-' && *c != '.')
      eprintf("manifest: pool name '%s' has a character ninja does not take\n", name);
  for (i = 0; i < npools; i++) {
    if (strcmp(pools[i].name, name) != 0)
      continue;
    if (pools[i].depth != depth)
      eprintf("manifest: pool %s is %d and %d\n", name, pools[i].depth, depth);
    return i + 1;
  }
  GROW(pools, npools, poolscap, 4);
  memset(&pools[npools], 0, sizeof pools[0]);
  text_set(&pools[npools].name, name);
  pools[npools].depth = depth;
  return ++npools;
}

struct Rule *
rule_new(const char *name)
{
  struct Rule *r;
  if (rule_find(name))
    eprintf("manifest: duplicate rule '%s'\n", name);
  if (group_find(name))
    eprintf("manifest: name '%s' already a group\n", name);
  GROW(rules, nrules, rulescap, 16);
  r = &rules[nrules++];
  memset(r, 0, sizeof *r);
  text_set(&r->name, name);
  r->out = r->workdir = r->produces = r->description = r->depfile = r->member_of = r->member_alias =
      no_text;
  index_add(&rule_by_name, name, (int)(r - rules));
  return r;
}

struct Group *
group_find(const char *name)
{
  int i = index_get(&group_by_name, name, FIELD_NAME);
  return i < 0 ? NULL : &groups[i];
}

struct Group *
group_new(const char *name)
{
  struct Group *g;
  if (group_find(name))
    eprintf("manifest: duplicate group '%s'\n", name);
  if (rule_find(name))
    eprintf("manifest: name '%s' already a rule\n", name);
  GROW(groups, ngroups, groupscap, 16);
  g = &groups[ngroups++];
  memset(g, 0, sizeof *g);
  text_set(&g->name, name);
  index_add(&group_by_name, name, (int)(g - groups));
  return g;
}

struct Meta *
meta_find(const char *name)
{
  int i = index_get(&meta_by_name, name, FIELD_NAME);
  return i < 0 ? NULL : &metas[i];
}

struct Meta *
meta_new(const char *name)
{
  struct Meta *m;
  if (meta_find(name))
    eprintf("manifest: duplicate meta '%s'\n", name);
  if (rule_find(name))
    eprintf("manifest: name '%s' already a rule\n", name);
  if (group_find(name))
    eprintf("manifest: name '%s' already a group\n", name);
  GROW(metas, nmetas, metascap, 8);
  m = &metas[nmetas++];
  memset(m, 0, sizeof *m);
  text_set(&m->name, name);
  index_add(&meta_by_name, name, (int)(m - metas));
  return m;
}

struct Template *
template_find(const char *name)
{
  int i;
  for (i = 0; i < ntemplates; i++)
    if (strcmp(templates[i].name, name) == 0)
      return &templates[i];
  return NULL;
}

struct Template *
template_new(const char *name)
{
  struct Template *t;
  if (template_find(name))
    eprintf("manifest: duplicate template '%s'\n", name);
  GROW(templates, ntemplates, templatescap, 8);
  t = &templates[ntemplates++];
  memset(t, 0, sizeof *t);
  text_set(&t->name, name);
  return t;
}

int
inst_new(int rule_idx)
{
  struct Inst *in;
  struct Rule *r = &rules[rule_idx];

  GROW(insts, ninsts, instscap, 32);
  in = &insts[ninsts];
  memset(in, 0, sizeof *in);
  in->rule_idx = rule_idx;
  in->out = in->workdir = in->depfile = no_text;

  if (r->n_inst >= r->cap_inst) {
    r->cap_inst = r->cap_inst ? r->cap_inst * 2 : 4;
    r->inst_idx = erealloc(r->inst_idx, (size_t)r->cap_inst * sizeof *r->inst_idx);
  }
  r->inst_idx[r->n_inst++] = ninsts;
  return ninsts++;
}
