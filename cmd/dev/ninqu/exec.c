#include "ninqu.h"
#include "wexec.h"

#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int jobs_n = 1;
int summary_mode;
int failed_any;

/* a step off the critical path yields the cpu. failing to is said and the step runs anyway, since
 * it only changes when it finishes */
static void
child_renice(struct Inst *inst)
{
  if (!inst->nice_inc)
    return;
  errno = 0;
  if (nice(inst->nice_inc) == -1 && errno != 0)
    weprintf("nice %d:", inst->nice_inc);
}

/* child _exit on error so parent never sees a stale pid */
pid_t
spawn_inst(struct Inst *inst, struct StrList *argv)
{
  pid_t pid = fork();
  if (pid < 0)
    eprintf("fork:");
  if (pid != 0)
    return pid;

  child_renice(inst);
  if (inst->workdir[0] && chdir(inst->workdir) != 0)
    eprintf("chdir %s:", inst->workdir);
  if (inst->redirect) {
    FILE *f = fopen(inst->out, "w");
    if (!f)
      eprintf("open %s:", inst->out);
    if (dup2(fileno(f), STDOUT_FILENO) < 0)
      _exit(127);
    fclose(f);
  }
  child_execvp(sl_argv(argv));
  /* child_execvp does not return */
  return -1;
}

/* parent waits on supervisor so pipeline has one exit status */
pid_t
spawn_pipe(struct Inst *inst)
{
  pid_t pid = fork();
  if (pid < 0)
    eprintf("fork:");
  if (pid != 0)
    return pid;

  child_renice(inst);
  if (inst->workdir[0] && chdir(inst->workdir) != 0)
    eprintf("chdir %s:", inst->workdir);

  {
    int k, prev_read = -1;
    for (k = 0; k < inst->cmd.nstages; k++) {
      int   p[2] = {-1, -1};
      pid_t sp;
      if (k < inst->cmd.nstages - 1) {
        if (pipe(p) != 0)
          _exit(127);
      }
      sp = fork();
      if (sp < 0)
        _exit(127);
      if (sp == 0) {
        if (prev_read >= 0) {
          if (dup2(prev_read, STDIN_FILENO) < 0)
            _exit(127);
          close(prev_read);
        }
        if (k < inst->cmd.nstages - 1) {
          close(p[0]);
          if (dup2(p[1], STDOUT_FILENO) < 0)
            _exit(127);
          close(p[1]);
        }
        child_execvp(sl_argv(inst->cmd.stages[k]));
      }
      if (prev_read >= 0)
        close(prev_read);
      if (k < inst->cmd.nstages - 1) {
        close(p[1]);
        prev_read = p[0];
      }
    }
    for (k = 0; k < inst->cmd.nstages; k++)
      wait(NULL);
    _exit(0);
  }
}

/* mkdir -p the directory an instance writes into, so a rule (out) can point at a path that does not
 * exist yet */
void
mk_out_dir(const char *out)
{
  char *tmp, *dir;

  if (!out || !out[0])
    return;
  tmp = estrdup(out);
  dir = (dirname)(tmp);
  if (strcmp(dir, ".") != 0 && strcmp(dir, "/") != 0)
    mkdirp(dir, 0777, 0777);
  free(tmp);
}

/* flush before child runs so announcement appears before its output */
void
announce_inst(struct Inst *inst)
{
  mk_out_dir(inst->out);
  printf("  %-10s %s\n", rules[inst->rule_idx].name, inst->out[0] ? inst->out : "(phony)");
  fflush(stdout);
}

/* the input time a step is judged by: the newest of its inputs. it is sampled before the step runs,
 * so an input that changes while the step runs makes the next build run the step again */
int64_t
newest_input(const struct Inst *inst)
{
  int64_t newest = -1, ns;
  int     i;

  for (i = 0; i < inst->in.n; i++)
    if ((ns = mtime_of(inst->in.v[i])) > newest)
      newest = ns;
  for (i = 0; i < inst->stale_extra.n; i++)
    if ((ns = mtime_of(inst->stale_extra.v[i])) > newest)
      newest = ns;
  return newest;
}

/* a restat step that left its output as it was keeps the input time it ran with, so it is not run
 * again until an input is newer than that. the output's own time is not touched: what builds from
 * it judges the real time, which did not change. any other run drops that record */
void
restat_finish(const struct Inst *inst, int64_t before, int64_t inmax)
{
  int64_t after;

  if (!inst->restat || !inst->out[0])
    return;
  after = mtime_of(inst->out);
  if (before >= 0 && after == before)
    restat_put(inst->out, inmax, after);
  else
    restat_drop(inst->out);
}

/* a step that failed may have left its output half written, and a file newer than its inputs counts
 * as built. the output goes, so the next run makes it again */
void
drop_output(const struct Inst *inst)
{
  if (!inst->out[0])
    return;
  if (unlink(inst->out) != 0 && errno != ENOENT)
    weprintf("rm %s:", inst->out);
}

/* exits on failure since a missing producer is unrecoverable */
void
run_inst_sync(int idx)
{
  struct Inst *inst = &insts[idx];
  pid_t        pid;
  int          status;
  int64_t      before, inmax;

  if (!inst_stale(inst))
    return;
  announce_inst(inst);
  cmd_begin(inst);
  cmd_sync();
  before = mtime_of(inst->out);
  inmax  = newest_input(inst);
  pid    = inst->cmd.is_pipe ? spawn_pipe(inst) : spawn_inst(inst, &inst->cmd.argv);
  if (waitpid(pid, &status, 0) < 0)
    eprintf("waitpid:");
  if (!(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
    drop_output(inst);
    eprintf("manifest: producer failed (rule %s)\n", rules[inst->rule_idx].name);
  }
  restat_finish(inst, before, inmax);
  cmd_record(inst);
}

/* run transitive deps in order so a producer does not archive uncompiled files */
void
run_inst_with_deps(int idx)
{
  struct Inst *inst = &insts[idx];
  int          i;

  for (i = 0; i < inst->dep_rule_names.n; i++) {
    struct Rule *dep = rule_find(inst->dep_rule_names.v[i]);
    int          k;
    if (!dep)
      continue;
    for (k = 0; k < dep->n_inst; k++)
      dep_push(inst, dep->inst_idx[k]);
  }
  for (i = 0; i < inst->n_dep; i++)
    run_inst_with_deps(inst->dep_inst[i]);
  run_inst_sync(idx);
}

/* the manifest reads a file at load (set-file, import) as its producer last made it, so a build
 * brings the producer up to date first and reads what it is about to make. a query makes a file
 * that is missing and nothing else, as it always has. run_inst_sync skips every instance that is
 * not stale */
void
materialize_for_read(const char *path)
{
  struct Rule *r;

  if (pure_query && file_exists(path))
    return;
  r = rule_find_output(path);
  if (!r)
    r = rule_find_produces(base_of(path));
  if (!r)
    return;
  expand_rule(r->name);
  if (r->n_inst > 0) {
    int k;
    for (k = 0; k < r->n_inst; k++)
      run_inst_with_deps(r->inst_idx[k]);
  }
}

/* used by (set NAME (capture (exec ...))) at parse time */
char *
capture_argv(struct StrList *argv)
{
  int    fds[2];
  pid_t  pid;
  char  *buf;
  size_t cap, len;
  int    status;

  if (argv->n == 0)
    eprintf("capture: empty argv\n");
  if (pipe(fds) != 0)
    eprintf("capture: pipe:");

  pid = fork();
  if (pid < 0)
    eprintf("capture: fork:");
  if (pid == 0) {
    close(fds[0]);
    if (dup2(fds[1], STDOUT_FILENO) < 0)
      _exit(127);
    close(fds[1]);
    child_execvp(sl_argv(argv));
  }
  close(fds[1]);

  cap = 4096;
  len = 0;
  buf = emalloc(cap);
  for (;;) {
    ssize_t n;
    if (len + 4096 > cap) {
      cap *= 2;
      buf = erealloc(buf, cap);
    }
    n = read(fds[0], buf + len, cap - len - 1);
    if (n < 0) {
      if (errno == EINTR)
        continue;
      eprintf("capture: read:");
    }
    if (n == 0)
      break;
    len += (size_t)n;
  }
  buf[len] = '\0';
  close(fds[0]);

  while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
    buf[--len] = '\0';

  if (waitpid(pid, &status, 0) < 0)
    eprintf("capture: waitpid:");
  if (!(WIFEXITED(status) && WEXITSTATUS(status) == 0))
    eprintf("capture: command failed\n");
  return buf;
}
