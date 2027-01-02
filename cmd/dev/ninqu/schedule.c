#include "ninqu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>

/* what a step took last time, in ms, by output: the log of ninja, which is where most builds are
 * made, then ninqu's own, which a run of the internal executor writes. a line of ninja's is "start
 * end mtime output hash", one of ninqu's "ms output" */
static void
times_load(struct KvStore *t)
{
  char   *line = NULL;
  size_t  cap  = 0;
  ssize_t len;
  FILE   *f = fopen(NINJA_LOG_FILE, "r");

  /* getline, not a fixed buffer: a long output path would otherwise be cut and read as two records.
   * the output is the field after the third tab, which the width of a sscanf conversion must not
   * cut */
  while (f && (len = getline(&line, &cap, f)) > 0) {
    long  start, end;
    int   n = 0;
    char  ms[32];
    char *out, *end_of_out;

    if (line[0] == '#' || sscanf(line, "%ld\t%ld\t%*d\t%n", &start, &end, &n) != 2 || n == 0)
      continue;
    out         = line + n;
    end_of_out  = out + strcspn(out, "\t\n");
    *end_of_out = '\0';
    snprintf(ms, sizeof ms, "%ld", end > start ? end - start : 1);
    kv_set_raw(t, out, ms);
  }
  if (f)
    fclose(f);
  f = fopen(NINQU_TIMES_FILE, "r");
  while (f && (len = getline(&line, &cap, f)) > 0) {
    long  ms;
    int   n = 0;
    char  buf[32];
    char *out;

    if (sscanf(line, "%ld\t%n", &ms, &n) != 1 || n == 0)
      continue;
    out                     = line + n;
    out[strcspn(out, "\n")] = '\0';
    snprintf(buf, sizeof buf, "%ld", ms);
    kv_set_raw(t, out, buf);
  }
  if (f)
    fclose(f);
  free(line);
}

static void
times_save(struct KvStore *t)
{
  FILE *f;
  int   i;

  mkdirp(NINQU_STATE_DIR, 0777, 0777);
  f = fopen(NINQU_TIMES_FILE, "w");
  if (!f) {
    weprintf("open %s:", NINQU_TIMES_FILE);
    return;
  }
  for (i = 0; i < t->n; i++)
    fprintf(f, "%s\t%s\n", t->v[i].val, t->v[i].key);
  if (fshut(f, NINQU_TIMES_FILE))
    weprintf("write %s:", NINQU_TIMES_FILE);
}

static void
times_free(struct KvStore *t)
{
  int i;

  for (i = 0; i < t->n; i++) {
    free(t->v[i].key);
    free(t->v[i].val);
  }
  free(t->v);
  free(t->slot);
}

struct Sched {
  int  *indeg;
  int **dependents;
  int  *ndep;
  int  *ready;
  int   nready;
  int   nfin;
  int  *blocked;
};

/* u is done: what waited for only it is ready */
static void
finish(struct Sched *s, int u)
{
  int j;

  s->nfin++;
  for (j = 0; j < s->ndep[u]; j++)
    if (--s->indeg[s->dependents[u][j]] == 0)
      s->ready[s->nready++] = s->dependents[u][j];
}

/* a step that did not build leaves what it makes unbuilt: its dependents are marked, and each
 * marked step finishes without running when it comes up, so it marks its own dependents in turn.
 * nothing is made from a file that is not there */
static void
block_dependents(struct Sched *s, int u)
{
  int j;

  for (j = 0; j < s->ndep[u]; j++)
    s->blocked[s->dependents[u][j]] = 1;
}

/* cp is the weight of the longest chain from each step to the end of the build, and critical says
 * whether the step is on a longest chain of the whole graph (ties are all critical). one pass each
 * way over the edges, in the order the steps unblock one another. a step in a cycle keeps its own
 * weight and is not critical */
static void
chains(const struct Sched *s, const struct KvStore *times, long *cp, char *critical)
{
  long *w       = emalloc((size_t)ninsts * sizeof *w);
  long *est     = ecalloc((size_t)ninsts, sizeof *est);
  int  *indeg   = emalloc((size_t)ninsts * sizeof *indeg);
  int  *order   = emalloc((size_t)ninsts * sizeof *order);
  int   n       = 0, i, j;
  long  longest = 0;

  for (i = 0; i < ninsts; i++) {
    char *ms = insts[i].out[0] ? kv_get_raw((struct KvStore *)times, insts[i].out) : NULL;
    w[i]     = ms ? atol(ms) : 1;
    cp[i]    = w[i];
    indeg[i] = s->indeg[i];
    if (indeg[i] == 0)
      order[n++] = i;
  }
  for (i = 0; i < n; i++) {
    int u = order[i];
    for (j = 0; j < s->ndep[u]; j++) {
      int v = s->dependents[u][j];
      if (est[v] < est[u] + w[u])
        est[v] = est[u] + w[u];
      if (--indeg[v] == 0)
        order[n++] = v;
    }
  }
  for (i = n - 1; i >= 0; i--) {
    int u = order[i];
    for (j = 0; j < s->ndep[u]; j++)
      if (cp[u] < w[u] + cp[s->dependents[u][j]])
        cp[u] = w[u] + cp[s->dependents[u][j]];
    if (est[u] + cp[u] > longest)
      longest = est[u] + cp[u];
  }
  for (i = 0; i < n; i++)
    critical[order[i]] = est[order[i]] + cp[order[i]] == longest;

  free(w);
  free(est);
  free(indeg);
  free(order);
}

struct Run {
  pid_t           pid;
  int             idx;
  struct timespec t0;
  int64_t         before, inmax;
};

/* the steps are started in windows: a window is the next few ready steps by critical chain, each
 * marked as running, then one fsync makes every mark durable before the first of them starts. a
 * marked step that does not start before the build stops is stale anyway, so its mark only makes
 * the next run judge it stale */
#define PREP_PER_JOB 2

/* the ready steps are a heap on the critical chain while run_ready runs: the top is the step that
 * starts first, and a step that becomes ready is sifted up from the end, so a build never scans
 * every ready step */
static int
ready_before(int a, int b, const long *cp)
{
  return cp[a] > cp[b] || (cp[a] == cp[b] && a < b);
}

static void
heap_swap(struct Sched *s, int a, int b)
{
  int t = s->ready[a];

  s->ready[a] = s->ready[b];
  s->ready[b] = t;
}

static void
heap_down(struct Sched *s, int k, const long *cp)
{
  for (;;) {
    int l = 2 * k + 1, r = l + 1, top = k;

    if (l < s->nready && ready_before(s->ready[l], s->ready[top], cp))
      top = l;
    if (r < s->nready && ready_before(s->ready[r], s->ready[top], cp))
      top = r;
    if (top == k)
      return;
    heap_swap(s, k, top);
    k = top;
  }
}

static void
heap_up(struct Sched *s, int k, const long *cp)
{
  while (k > 0 && ready_before(s->ready[k], s->ready[(k - 1) / 2], cp)) {
    heap_swap(s, k, (k - 1) / 2);
    k = (k - 1) / 2;
  }
}

/* finish a step and sift the steps it made ready into the heap */
// the times alone miss an output written within the clock tick of what was built from it. one left
// as it was, as a restat step does, marks nothing
static void
mark_readers(struct Sched *s, int u, int64_t before)
{
  const char *out = insts[u].out;
  int         j;

  if (!out[0] || mtime_of(out) == before)
    return;
  for (j = 0; j < s->ndep[u]; j++) {
    struct Inst *reader = &insts[s->dependents[u][j]];
    if (sl_has(&reader->in, out) || sl_has(&reader->stale_extra, out))
      reader->input_written = 1;
  }
}

static void
finish_ready(struct Sched *s, int u, const long *cp)
{
  int before = s->nready;
  int k;

  finish(s, u);
  for (k = before; k < s->nready; k++)
    heap_up(s, k, cp);
}

/* the index in prep of the step on the longest chain whose pool has room, or -1 */
static int
best_prepared(const int *prep, int nprep, const long *cp, const int *used)
{
  int best = -1;
  int i;

  for (i = 0; i < nprep; i++) {
    const struct Inst *inst = &insts[prep[i]];

    if (inst->pool && used[inst->pool] >= pools[inst->pool - 1].depth)
      continue;
    if (best < 0 || cp[prep[i]] > cp[prep[best]]
        || (cp[prep[i]] == cp[prep[best]] && prep[i] < prep[best]))
      best = i;
  }
  return best;
}

/* of the steps that are ready, the one with the longest chain after it starts first, as long as its
 * pool has room, so the chain that decides the wall time is never left for last. a step that is not
 * on the critical path starts nicer, so when steps outnumber cores the chain gets them. a failure
 * is reported and does not stop the others, so one broken file does not block the rest */
static void
run_ready(struct Sched *s)
{
  long          *cp       = emalloc((size_t)ninsts * sizeof *cp);
  char          *critical = ecalloc((size_t)ninsts, 1);
  int           *used     = ecalloc((size_t)npools + 1, sizeof *used);
  int            cap      = jobs_n < ninsts ? jobs_n : ninsts;
  int            window   = (cap > 0 ? cap : 1) * PREP_PER_JOB;
  struct Run    *run      = emalloc((size_t)(cap > 0 ? cap : 1) * sizeof *run);
  int           *prep     = emalloc((size_t)window * sizeof *prep);
  struct KvStore times    = {0};
  int            nrun = 0, nprep = 0, ran = 0;
  int            i;

  times_load(&times);
  chains(s, &times, cp, critical);
  for (i = s->nready / 2 - 1; i >= 0; i--)
    heap_down(s, i, cp);

  while (s->nfin < ninsts) {
    int pi;

    if (nprep == 0) {
      while (nprep < window && s->nready > 0) {
        int          u = s->ready[0];
        struct Inst *inst;

        s->ready[0] = s->ready[--s->nready];
        heap_down(s, 0, cp);
        if (s->blocked[u]) {
          weprintf(
              "%s not built: a step it needs failed\n",
              insts[u].out[0] ? insts[u].out : rules[insts[u].rule_idx].name
          );
          block_dependents(s, u);
          finish_ready(s, u, cp);
          continue;
        }
        inst = &insts[u];
        if (!inst->input_written && !inst_stale(inst)) {
          finish_ready(s, u, cp);
          continue;
        }
        cmd_begin(inst);
        prep[nprep++] = u;
      }
    }

    pi = nrun < cap ? best_prepared(prep, nprep, cp, used) : -1;
    if (pi >= 0) {
      int          u    = prep[pi];
      struct Inst *inst = &insts[u];

      prep[pi] = prep[--nprep];
      cmd_sync();
      announce_inst(inst);
      inst->nice_inc = jobs_n > 1 && !critical[u] ? NICE_OFF_CRITICAL : 0;
      clock_gettime(CLOCK_MONOTONIC, &run[nrun].t0);
      run[nrun].before = mtime_of(inst->out);
      run[nrun].inmax  = newest_input(inst);
      run[nrun].pid    = inst->cmd.is_pipe ? spawn_pipe(inst) : spawn_inst(inst, &inst->cmd.argv);
      run[nrun].idx    = u;
      nrun++;
      used[inst->pool]++;
    } else if (nrun > 0) {
      struct timespec t1;
      int             status;
      pid_t           done = wait(&status);

      if (done < 0)
        eprintf("wait:");
      for (i = 0; i < nrun && run[i].pid != done; i++)
        ;
      if (i == nrun)
        continue;
      clock_gettime(CLOCK_MONOTONIC, &t1);
      {
        int          u    = run[i].idx;
        struct Inst *inst = &insts[u];
        long         ms   = (long)(t1.tv_sec - run[i].t0.tv_sec) * 1000
                  + (t1.tv_nsec - run[i].t0.tv_nsec) / 1000000;

        if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
          restat_finish(inst, run[i].before, run[i].inmax);
          cmd_record(inst);
          mark_readers(s, u, run[i].before);
          if (inst->out[0]) {
            char buf[32];
            snprintf(buf, sizeof buf, "%ld", ms > 0 ? ms : 1);
            kv_set_raw(&times, inst->out, buf);
            ran = 1;
          }
        } else {
          char *cmd = sl_join(&inst->cmd.argv);
          weprintf("rule %s failed: %s\n", rules[inst->rule_idx].name, cmd);
          free(cmd);
          failed_any = 1;
          drop_output(inst);
          block_dependents(s, u);
        }
        used[inst->pool]--;
        run[i] = run[--nrun];
        finish_ready(s, u, cp);
      }
    } else {
      break;
    }
  }

  if (ran)
    times_save(&times);
  times_free(&times);
  free(cp);
  free(critical);
  free(used);
  free(prep);
  free(run);
}

/* kahn topo sort. a summary prints one ready level at a time and runs nothing, a build runs the
 * steps as they become ready (run_ready) */
void
schedule_and_run(void)
{
  struct Sched s;
  int         *capdep = ecalloc((size_t)ninsts, sizeof *capdep);
  int         *level  = emalloc((size_t)ninsts * sizeof *level);
  int          levn   = 0;
  int          i, j;

  s.indeg      = ecalloc((size_t)ninsts, sizeof *s.indeg);
  s.dependents = ecalloc((size_t)ninsts, sizeof *s.dependents);
  s.ndep       = ecalloc((size_t)ninsts, sizeof *s.ndep);
  s.ready      = emalloc((size_t)ninsts * sizeof *s.ready);
  s.nready     = 0;
  s.nfin       = 0;
  s.blocked    = ecalloc((size_t)ninsts, sizeof *s.blocked);

  for (i = 0; i < ninsts; i++)
    s.indeg[i] = insts[i].n_dep;
  for (i = 0; i < ninsts; i++) {
    for (j = 0; j < insts[i].n_dep; j++) {
      int d = insts[i].dep_inst[j];
      if (s.ndep[d] >= capdep[d]) {
        capdep[d]       = capdep[d] ? capdep[d] * 2 : 4;
        s.dependents[d] = erealloc(s.dependents[d], (size_t)capdep[d] * sizeof *s.dependents[d]);
      }
      s.dependents[d][s.ndep[d]++] = i;
    }
  }
  for (i = 0; i < ninsts; i++)
    if (s.indeg[i] == 0)
      s.ready[s.nready++] = i;

  if (!summary_mode) {
    run_ready(&s);
  } else {
    memcpy(level, s.ready, (size_t)s.nready * sizeof *level);
    levn = s.nready;
    while (levn > 0) {
      int *next_level = emalloc((size_t)ninsts * sizeof *next_level);
      int  nextn      = 0;

      for (i = 0; i < levn; i++) {
        struct Inst *inst = &insts[level[i]];
        int          will = inst_stale(inst);
        int          d;
        for (d = 0; d < inst->n_dep && !will; d++)
          if (insts[inst->dep_inst[d]].will_build)
            will = 1;
        inst->will_build = will;
        printf(
            "%-4s %-12s %s\n",
            will ? "BUILD" : "OK",
            rules[inst->rule_idx].name,
            inst->out[0] ? inst->out : "(phony)"
        );
        if (rules[inst->rule_idx].description[0])
          printf("       # %s\n", rules[inst->rule_idx].description);
        if (will) {
          char *cmd = sl_join(&inst->cmd.argv);
          printf("       cmd: %s\n", cmd);
          free(cmd);
        }
      }
      s.nfin += levn;
      for (i = 0; i < levn; i++) {
        int u = level[i];
        for (j = 0; j < s.ndep[u]; j++)
          if (--s.indeg[s.dependents[u][j]] == 0)
            next_level[nextn++] = s.dependents[u][j];
      }
      free(level);
      level = next_level;
      levn  = nextn;
    }
  }

  if (s.nfin < ninsts)
    eprintf("manifest: dependency cycle among %d instances\n", ninsts - s.nfin);

  free(level);
  free(s.indeg);
  for (i = 0; i < ninsts; i++)
    free(s.dependents[i]);
  free(s.dependents);
  free(s.ndep);
  free(s.ready);
  free(s.blocked);
  free(capdep);
}
