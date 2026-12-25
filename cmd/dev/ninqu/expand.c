#include "ninqu.h"

#include <limits.h>
#include <ctype.h>
#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void
dep_push(struct Inst *inst, int idx)
{
  int i;
  for (i = 0; i < inst->n_dep; i++)
    if (inst->dep_inst[i] == idx)
      return;
  if (inst->n_dep >= inst->cap_dep) {
    inst->cap_dep  = inst->cap_dep ? inst->cap_dep * 2 : 4;
    inst->dep_inst = erealloc(inst->dep_inst, (size_t)inst->cap_dep * sizeof *inst->dep_inst);
  }
  inst->dep_inst[inst->n_dep++] = idx;
}

void
resolve_deps(void)
{
  int i, j, k;
  for (i = 0; i < ninsts; i++) {
    struct Inst *inst = &insts[i];
    for (j = 0; j < inst->dep_rule_names.n; j++) {
      struct Rule *dep = rule_find(inst->dep_rule_names.v[j]);
      if (!dep)
        continue;
      for (k = 0; k < dep->n_inst; k++)
        dep_push(inst, dep->inst_idx[k]);
    }
  }
}

/* whether the depfile of a step names a file newer than its output, or one that is
 * gone. a make rule: "out: dep dep \\\n dep", a blank in a name escaped. no depfile on
 * disk (the step writes none, as an assembler does not) says nothing. its path is
 * relative to where ninqu runs, as (out) is */
static int
headers_stale(struct Inst *inst)
{
  char   path[PATH_MAX], name[PATH_MAX];
  size_t n     = 0;
  int    c, after = 0, stale = 0;
  FILE  *f;

  estrlcpy(path, inst->depfile, sizeof path);
  if (!(f = fopen(path, "r")))
    return 0;
  while (!stale) {
    c = getc(f);
    if (c == '\\') {
      int d = getc(f);

      if (d == '\n')
        c = ' ';
      else {
        c = d;
        if (n + 1 < sizeof name)
          name[n++] = (char)c;
        continue;
      }
    }
    if (c != EOF && !isspace(c)) {
      if (n + 1 < sizeof name)
        name[n++] = (char)c;
      continue;
    }
    if (n) {
      name[n] = '\0';
      /* the words up to the one ending in ':' are the targets */
      if (!after)
        after = name[n - 1] == ':';
      else
        stale = !file_exists(name) || mtime_of(name) > mtime_of(inst->out);
      n = 0;
    }
    if (c == EOF || (c == '\n' && after))
      break;
  }
  fclose(f);
  return stale;
}

/* the time a step's inputs are compared with. a restat step whose output is still as it left it is judged by
 * the input time it ran with (see restat_finish), every other output by its own time */
static int64_t
judge_time(const struct Inst *inst)
{
  int64_t real = mtime_of(inst->out), inmax, outm;

  if (inst->restat && restat_get(inst->out, &inmax, &outm) && outm == real)
    return inmax;
  return real;
}

int
inst_stale(struct Inst *inst)
{
  int64_t judged;
  int     i;
  if (inst->phony)
    return 1;
  if (!file_exists(inst->out))
    return 1;
  judged = judge_time(inst);
  for (i = 0; i < inst->in.n; i++)
    if (mtime_of(inst->in.v[i]) > judged)
      return 1;
  for (i = 0; i < inst->stale_extra.n; i++)
    if (file_exists(inst->stale_extra.v[i]) && mtime_of(inst->stale_extra.v[i]) > judged)
      return 1;
  if (inst->depfile[0] && headers_stale(inst))
    return 1;
  return cmd_changed(inst);
}

/* pure $(NAME) splits on whitespace so $(CFLAGS) becomes many flags, -I$(INCDIR) stays one token */
static int
is_pure_ref(const char *tok)
{
  size_t      len;
  int         depth;
  const char *p;

  if (tok[0] != '$' || tok[1] != '(')
    return 0;
  len = strlen(tok);
  if (tok[len - 1] != ')')
    return 0;
  depth = 1;
  for (p = tok + 2; *p; p++) {
    if (p[0] == '$' && p[1] == '(') {
      depth++;
      p++;
      continue;
    }
    if (*p == ')') {
      depth--;
      if (depth == 0)
        return (size_t)(p - tok) == len - 1;
    }
  }
  return 0;
}

static void
expand_cmd_token(struct StrList *out, const char *raw)
{
  char *exp = kv_expand(raw);
  if (is_pure_ref(raw)) {
    struct StrList pieces = {0};
    int            j;
    sl_split(&pieces, exp);
    for (j = 0; j < pieces.n; j++)
      sl_push(out, pieces.v[j]);
  } else {
    sl_push(out, exp);
  }
  free(exp);
}

static void
build_cmd(struct Inst *inst, struct Rule *r)
{
  int i;
  if (r->cmd.is_pipe) {
    inst->cmd.is_pipe = 1;
    inst->cmd.nstages = r->cmd.nstages;
    inst->cmd.stages  = emalloc((size_t)r->cmd.nstages * sizeof *inst->cmd.stages);
    for (i = 0; i < r->cmd.nstages; i++) {
      int             j;
      struct StrList *slot = emalloc(sizeof *slot);
      memset(slot, 0, sizeof *slot);
      for (j = 0; j < r->cmd.stages[i]->n; j++)
        expand_cmd_token(slot, r->cmd.stages[i]->v[j]);
      inst->cmd.stages[i] = slot;
    }
    for (i = 0; i < inst->cmd.nstages; i++) {
      char *joined = sl_join(inst->cmd.stages[i]);
      if (i > 0)
        sl_push(&inst->cmd.argv, "|");
      sl_push(&inst->cmd.argv, joined);
      free(joined);
    }
  } else {
    for (i = 0; i < r->cmd.argv.n; i++)
      expand_cmd_token(&inst->cmd.argv, r->cmd.argv.v[i]);
  }
}

/* a file a rule makes is a dependency on that rule, as (rule NAME) is: the producer is run when the file is out
 * of date, not only when the file is missing. a file that exists and that nothing makes is not a dependency */
static void
depend_on_producer(int inst_idx, const char *path)
{
  struct Rule    *prod = rule_find_output(path);
  struct KvStore *saved = local_overlay;

  if (!prod)
    prod = rule_find_produces(base_of(path));
  if (!prod || prod == &rules[insts[inst_idx].rule_idx])
    return;
  local_overlay = NULL;
  expand_rule(prod->name);
  local_overlay = saved;
  if (!sl_has(&insts[inst_idx].dep_rule_names, prod->name))
    sl_push(&insts[inst_idx].dep_rule_names, prod->name);
}

/* if path does not exist, try to find a producer and run it first */
static void
resolve_input_token(int inst_idx, const char *raw, int only_dep)
{
  char *exp = kv_expand(raw);

  if (exp[0] == '@') {
    const char     *rulename = exp + 1;
    struct Rule    *dep;
    struct KvStore *saved = local_overlay;
    struct Inst    *inst;
    int             i;

    /* expand_rule may set/clear local_overlay for its own loop */
    local_overlay = NULL;
    expand_rule(rulename);
    local_overlay = saved;

    /* insts[] may have moved during expand_rule */
    inst = &insts[inst_idx];
    dep  = rule_find(rulename);
    if (!dep)
      eprintf(
          "manifest: '%s' references unknown rule '@%s'\n", rules[inst->rule_idx].name, rulename
      );
    if (!sl_has(&inst->dep_rule_names, rulename))
      sl_push(&inst->dep_rule_names, rulename);
    if (!only_dep)
      for (i = 0; i < dep->n_inst; i++)
        sl_push(&inst->in, insts[dep->inst_idx[i]].out);
  } else if (strncmp(exp, "glob:", 5) == 0) {
    struct StrList matches = {0};
    int            i;
    glob_expand(exp + 5, &matches);
    for (i = 0; i < matches.n; i++) {
      if (only_dep)
        sl_push(&insts[inst_idx].stale_extra, matches.v[i]);
      else
        sl_push(&insts[inst_idx].in, matches.v[i]);
    }
  } else {
    struct StrList pieces = {0};
    int            i;
    sl_split(&pieces, exp);
    for (i = 0; i < pieces.n; i++) {
      const char *path = pieces.v[i];
      /* the producer of a file is a step of its own, scheduled before this one (depend_on_producer), so a
       * cycle of files is found like a cycle of rules and a query runs nothing. an order-only name nothing
       * makes would never be waited for, so a typo of a rule is said here */
      if (only_dep && !file_exists(path) && !rule_find_output(path) && !rule_find_produces(base_of(path)))
        eprintf(
            "manifest: '%s' after '%s': names no rule, group or file\n", rules[insts[inst_idx].rule_idx].name, path
        );
      depend_on_producer(inst_idx, path);
      if (only_dep)
        sl_push(&insts[inst_idx].stale_extra, path);
      else
        sl_push(&insts[inst_idx].in, path);
    }
  }
  free(exp);
}

static void
setup_inst(struct Inst *inst, struct Rule *r)
{
  inst->phony    = r->phony;
  inst->redirect = r->redirect;
  inst->restat   = r->restat;
  inst->pool     = r->pool;
  if (r->workdir[0]) {
    char *w = kv_expand(r->workdir);
    field_set(inst->workdir, sizeof inst->workdir, w, "expanded (dir)");
    free(w);
  }
}

/* caller must have local_overlay set if needed */
static void
finalize_inst(int idx, struct Rule *r, struct KvStore *ov)
{
  struct Inst *inst = &insts[idx];
  int          k;

  for (k = 0; k < r->in.n; k++)
    resolve_input_token(idx, r->in.v[k], 0);
  for (k = 0; k < r->extra_deps.n; k++)
    resolve_input_token(idx, r->extra_deps.v[k], 1);

  inst = &insts[idx]; /* may have moved */
  {
    char *o = kv_expand(r->out);
    field_set(inst->out, sizeof inst->out, o, "expanded (out)");
    free(o);
  }
  kv_set_raw(ov, "IN", sl_join(&inst->in));
  kv_set_raw(ov, "OUT", inst->out);
  {
    char *d = kv_expand(r->depfile);
    field_set(inst->depfile, sizeof inst->depfile, d, "expanded (depfile)");
    free(d);
  }
  kv_set_raw(ov, "DEPFILE", inst->depfile);
  build_cmd(inst, r);
}

/* true when deps (out) matches selfs glob. glob_all() needs bytes on disk
 * so dep must run synchronously before enumerating instances */
static int
dep_feeds_glob(struct Rule *self, struct Rule *dep)
{
  int j;

  if (!dep->out[0])
    return 0;
  for (j = 0; j < self->globs.n; j++) {
    struct StrList words = {0};
    char          *pat   = kv_expand(self->globs.v[j]);
    char          *out   = kv_expand(dep->out);
    int            k, hit = 0;

    brace_expand(pat, &words);
    for (k = 0; k < words.n && !hit; k++)
      hit = fnmatch(words.v[k], out, 0) == 0;
    for (k = 0; k < words.n; k++)
      free(words.v[k]);
    free(words.v);
    free(pat);
    free(out);
    if (hit)
      return 1;
  }
  return 0;
}

void
expand_rule(const char *name)
{
  struct Rule *r = rule_find(name);
  int          i;

  if (!r)
    eprintf("manifest: unknown rule '%s'\n", name);
  if (r->expanded)
    return;
  r->expanded = 1;

  /* static gate checked once, if false rule produces zero instances */
  if (r->gate && !gate_has_dyn(r->gate) && !gate_eval(r->gate))
    return;

  if (r->require_file && r->require_file[0] && r->globs.n == 0) {
    char *rf = kv_expand(r->require_file);
    int   ok = file_exists(rf);
    free(rf);
    if (!ok)
      return;
  }

  if (r->globs.n > 0) {
    struct StrList matches = {0};
    int            j;
    int            r_literal = rule_is_literal(r);

    /* run a codegen producer before globbing only when its output feeds
     * this rule's glob, so POSIX_BC_C (produces cmd/posix/bc.c) finishes
     * before glob_all() looks for it. other extra_deps (libraries,
     * headers) just get registered by expand_rule() so finalize_inst()
     * can wire up dep_rule_names. skipped in summary mode: -S must not
     * execute */
    if (!summary_mode) {
      for (j = 0; j < r->extra_deps.n; j++) {
        char *tok = kv_expand(r->extra_deps.v[j]);
        if (tok[0] == '@') {
          struct Rule *dep = rule_find(tok + 1);
          if (dep) {
            expand_rule(dep->name);
            if (dep_feeds_glob(r, dep) && dep->n_inst > 0) {
              int k;
              for (k = 0; k < dep->n_inst; k++)
                run_inst_with_deps(dep->inst_idx[k]);
            }
          }
        }
        free(tok);
      }
    }

    glob_all(r, &matches);

    for (i = 0; i < matches.n; i++) {
      const char    *match = matches.v[i];
      const char    *base  = base_of(match);
      char           *dir, *stem, *basestem, *ext, *unused, *ident, *pieces;
      struct KvStore  ov;
      int             idx;
      struct Inst    *inst;
      size_t          mlen = strlen(match) + 1;

      if (sl_has(&r->skip, base))
        continue;
      if (!r_literal && path_claimed_elsewhere(match, r))
        continue;
      if (r->require_marker && r->require_marker[0] && !file_contains(match, r->require_marker))
        continue;

      /* every piece is a part of match or of base, so a buffer of the length of match holds each one whole */
      pieces   = emalloc(6 * mlen);
      dir      = pieces;
      stem     = pieces + mlen;
      basestem = pieces + 2 * mlen;
      ext      = pieces + 3 * mlen;
      unused   = pieces + 4 * mlen;
      ident    = pieces + 5 * mlen;
      if (strrchr(match, '/')) {
        size_t dl = (size_t)(strrchr(match, '/') - match);
        memcpy(dir, match, dl);
        dir[dl] = '\0';
      } else {
        strlcpy(dir, ".", mlen);
      }
      splitext(base, basestem, mlen, ext, mlen);
      splitext(match, stem, mlen, unused, mlen);
      to_ident(basestem, ident, mlen);

      memset(&ov, 0, sizeof ov);
      kv_set_raw(&ov, "MATCH", match);
      kv_set_raw(&ov, "DIR", dir);
      kv_set_raw(&ov, "BASE", base);
      kv_set_raw(&ov, "EXT", ext);
      kv_set_raw(&ov, "STEM", stem);
      kv_set_raw(&ov, "BASESTEM", basestem);
      kv_set_raw(&ov, "IDENT", ident);
      /* a main.c is the program of its directory, so its man page takes the name of the directory */
      kv_set_raw(&ov, "PAGE", strcmp(basestem, "main") == 0 ? base_of(dir) : basestem);
      free(pieces);
      local_overlay = &ov;

      if (r->gate && gate_has_dyn(r->gate)) {
        struct Gate *mg = gate_materialize(r->gate);
        int          ok = gate_eval(mg);
        gate_free(mg);
        if (!ok) {
          local_overlay = NULL;
          continue;
        }
      }
      if (r->require_file && r->require_file[0]) {
        char *rf = kv_expand(r->require_file);
        int   ok = file_exists(rf);
        free(rf);
        if (!ok) {
          local_overlay = NULL;
          continue;
        }
      }

      idx  = inst_new((int)(r - rules));
      inst = &insts[idx];
      setup_inst(inst, r);
      finalize_inst(idx, r, &ov);
      local_overlay = NULL;
    }
  } else {
    int            idx  = inst_new((int)(r - rules));
    struct Inst   *inst = &insts[idx];
    struct KvStore ov;

    /* non-glob rules have no MATCH/DIR/BASE to expose, so the
     * overlay only carries IN/OUT for build_cmd */
    setup_inst(inst, r);
    memset(&ov, 0, sizeof ov);
    local_overlay = &ov;
    finalize_inst(idx, r, &ov);
    local_overlay = NULL;
  }
}
