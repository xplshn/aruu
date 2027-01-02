#include "ninqu.h"

#include "wexec.h"

#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* the command that made each output, by its hash, so a step whose command or program changed runs
 * again. a line is "hash output", added as each step ends, so a build that stops keeps
 * what it did. a step about to run first gets the line "- output", a mark that it is running. the
 * mark is on disk before the step writes anything, so a step interrupted by a signal or a power cut
 * is never taken as built. an output with no line is judged by its times alone, as trees made
 * before the marks are */
#define CMD_RUNNING "-"

static struct KvStore hashes;
static FILE          *added;
static int            loaded;

/* the entries of a directory are on disk: a file made in it can be found after a power cut only
 * then */
static void
dir_sync(const char *dir)
{
  int fd = open(dir, O_RDONLY);

  if (fd < 0) {
    weprintf("open %s:", dir);
    return;
  }
  if (fsync(fd) != 0)
    weprintf("sync %s:", dir);
  close(fd);
}

/* the log opened for appending, with the directories that hold it synced once, when it is first
 * opened */
static int
log_open(void)
{
  if (added)
    return 0;
  mkdirp(NINQU_STATE_DIR, 0777, 0777);
  if (!(added = fopen(NINQU_CMDS_FILE, "a"))) {
    weprintf("open %s:", NINQU_CMDS_FILE);
    return -1;
  }
  dir_sync(NINQU_STATE_DIR);
  dir_sync(NINQU_STATE_PARENT);
  return 0;
}

static uint64_t
hash_word(uint64_t h, const char *s)
{
  /* the end of a word is part of it: "a b" and "ab" differ */
  do
    h = (h ^ (unsigned char)*s) * 1099511628211ull;
  while (*s++);
  return h;
}

/* adds to id what stands for the bytes of the program name, its size and time. one not found, as
 * before the step that makes it has run, adds nothing */
static void
add_program(char *id, size_t idsz, const char *name, const char *workdir)
{
  char        path[PATH_MAX], *found;
  size_t      len = strlen(id);
  struct stat st;

  if (name[0] != '/' && workdir[0] && strchr(name, '/')) {
    if ((size_t)snprintf(path, sizeof path, "%s/%s", workdir, name) >= sizeof path)
      return;
    name = path;
  }
  if (!(found = wwhich(name)))
    return;
  if (stat(found, &st) == 0)
    snprintf(
        id + len,
        idsz - len,
        "%lld %lld.%09ld;",
        (long long)st.st_size,
        (long long)st.st_mtim.tv_sec,
        (long)st.st_mtim.tv_nsec
    );
  free(found);
}

/* the programs a step runs are part of its command: what a compiler made is made again once the
 * compiler changed */
void
cmd_programs(const struct Inst *inst, char *id, size_t idsz)
{
  int i;

  id[0] = '\0';
  if (!inst->cmd.is_pipe) {
    if (inst->cmd.argv.n)
      add_program(id, idsz, inst->cmd.argv.v[0], inst->workdir);
    return;
  }
  for (i = 0; i < inst->cmd.nstages; i++)
    if (inst->cmd.stages[i]->n)
      add_program(id, idsz, inst->cmd.stages[i]->v[0], inst->workdir);
}

static void
cmd_hash(const struct Inst *inst, char *out, size_t outsz)
{
  uint64_t h = hash_word(14695981039346656037ull, inst->workdir);
  char     programs[NINQU_PROGRAMS_MAX];
  int      i, j;

  if (inst->cmd.is_pipe)
    for (i = 0; i < inst->cmd.nstages; i++) {
      for (j = 0; j < inst->cmd.stages[i]->n; j++)
        h = hash_word(h, inst->cmd.stages[i]->v[j]);
      h = hash_word(h, "|");
    }
  else
    for (i = 0; i < inst->cmd.argv.n; i++)
      h = hash_word(h, inst->cmd.argv.v[i]);
  cmd_programs(inst, programs, sizeof programs);
  h = hash_word(h, programs);
  snprintf(out, outsz, "%016" PRIx64, h);
}

static void
load(void)
{
  char  *line  = NULL, *out;
  size_t cap   = 0;
  int    lines = 0, i, bad;
  FILE  *f;

  loaded = 1;
  if (!(f = fopen(NINQU_CMDS_FILE, "r")))
    return;
  /* a line is "hash\toutput": 16 hex digits, then the output as the rest of the line, however long
   * it is */
  while (getline(&line, &cap, f) > 0) {
    if (line[0] == '-' && line[1] == '\t') {
      out                     = line + 2;
      out[strcspn(out, "\n")] = '\0';
      if (out[0]) {
        kv_set_raw(&hashes, out, CMD_RUNNING);
        lines++;
      }
      continue;
    }
    if (strspn(line, "0123456789abcdef") != 16 || line[16] != '\t')
      continue;
    line[16]                = '\0';
    out                     = line + 17;
    out[strcspn(out, "\n")] = '\0';
    if (!out[0])
      continue;
    kv_set_raw(&hashes, out, line);
    lines++;
  }
  free(line);
  fclose(f);
  /* lines a later one replaced are dropped once they outnumber the rest. the rewrite goes to a file
   * of its own, synced, and replaces the log by a rename, so a power cut leaves the old log or the
   * new one whole */
  if (lines <= 2 * hashes.n || !(f = fopen(NINQU_CMDS_TMP, "w")))
    return;
  for (i = 0; i < hashes.n; i++)
    fprintf(f, "%s\t%s\n", hashes.v[i].val, hashes.v[i].key);
  bad = fflush(f) || fsync(fileno(f)) != 0;
  if (bad)
    weprintf("write %s:", NINQU_CMDS_TMP);
  if (fshut(f, NINQU_CMDS_TMP) || bad)
    return;
  if (rename(NINQU_CMDS_TMP, NINQU_CMDS_FILE) != 0)
    weprintf("rename %s:", NINQU_CMDS_FILE);
  else
    dir_sync(NINQU_STATE_DIR);
}

int
cmd_changed(const struct Inst *inst)
{
  char  now[17];
  char *then;

  if (!loaded)
    load();
  if (!(then = kv_get_raw(&hashes, inst->out)))
    return 0;
  cmd_hash(inst, now, sizeof now);
  return strcmp(then, now) != 0;
}

/* a step about to run is marked as running. the mark reaches the file here and is made durable by
 * cmd_sync before the step starts. a mark that cannot be written stops the build: a step run
 * without its mark could be taken as built after an interrupt */
static int marks_unsynced;

void
cmd_begin(const struct Inst *inst)
{
  if (!loaded)
    load();
  if (inst->phony || !inst->out[0])
    return;
  kv_set_raw(&hashes, inst->out, CMD_RUNNING);
  if (log_open())
    exit(1);
  fprintf(added, "%s\t%s\n", CMD_RUNNING, inst->out);
  if (fflush(added))
    eprintf("write %s:", NINQU_CMDS_FILE);
  marks_unsynced = 1;
}

/* one fsync makes every mark written so far durable, so a window of marks costs one sync */
void
cmd_sync(void)
{
  if (!marks_unsynced)
    return;
  if (fsync(fileno(added)) != 0)
    eprintf("sync %s:", NINQU_CMDS_FILE);
  marks_unsynced = 0;
}

void
cmd_record(const struct Inst *inst)
{
  char now[17];

  if (!loaded)
    load();
  if (inst->phony || !inst->out[0])
    return;
  cmd_hash(inst, now, sizeof now);
  kv_set_raw(&hashes, inst->out, now);
  if (log_open())
    return;
  fprintf(added, "%s\t%s\n", now, inst->out);
  if (fflush(added))
    weprintf("write %s:", NINQU_CMDS_FILE);
}

/* a restat step that left its output as it was keeps, for that output, the newest time of its
 * inputs when the step ran and the output's own time then. the step is judged by that input time
 * while the output is still as it was, and whatever builds from the output still sees the real
 * time, as ninja's log does. a line is "inmax outmtime\tout"; a line with an empty record drops the
 * output's record */
static struct KvStore restats;
static FILE          *restats_added;
static int            restats_loaded;

static void
restats_load(void)
{
  char   *line = NULL;
  size_t  cap  = 0;
  ssize_t len;
  char   *tab;
  int     lines = 0, i;
  FILE   *f;

  restats_loaded = 1;
  if (!(f = fopen(NINQU_RESTATS_FILE, "r")))
    return;
  while ((len = getline(&line, &cap, f)) > 0) {
    if (line[len - 1] == '\n')
      line[--len] = '\0';
    if (!(tab = strchr(line, '\t')) || !tab[1])
      continue;
    *tab = '\0';
    kv_set_raw(&restats, tab + 1, line);
    lines++;
  }
  free(line);
  fclose(f);
  /* lines a later one replaced are dropped once they outnumber the rest */
  if (lines <= 2 * restats.n || !(f = fopen(NINQU_RESTATS_FILE, "w")))
    return;
  for (i = 0; i < restats.n; i++)
    if (restats.v[i].val[0])
      fprintf(f, "%s\t%s\n", restats.v[i].val, restats.v[i].key);
  if (fshut(f, NINQU_RESTATS_FILE))
    weprintf("write %s:", NINQU_RESTATS_FILE);
}

static void
restats_append(const char *val, const char *out)
{
  if (!restats_added) {
    mkdirp(NINQU_STATE_DIR, 0777, 0777);
    if (!(restats_added = fopen(NINQU_RESTATS_FILE, "a"))) {
      weprintf("open %s:", NINQU_RESTATS_FILE);
      return;
    }
  }
  fprintf(restats_added, "%s\t%s\n", val, out);
  if (fflush(restats_added))
    weprintf("write %s:", NINQU_RESTATS_FILE);
}

int
restat_get(const char *out, int64_t *inmax, int64_t *outmtime)
{
  const char *val;

  if (!restats_loaded)
    restats_load();
  if (!(val = kv_get_raw(&restats, out)) || !val[0])
    return 0;
  return sscanf(val, "%" SCNd64 " %" SCNd64, inmax, outmtime) == 2;
}

void
restat_put(const char *out, int64_t inmax, int64_t outmtime)
{
  char val[64];

  if (!restats_loaded)
    restats_load();
  snprintf(val, sizeof val, "%" PRId64 " %" PRId64, inmax, outmtime);
  kv_set_raw(&restats, out, val);
  restats_append(val, out);
}

void
restat_drop(const char *out)
{
  const char *val;

  if (!restats_loaded)
    restats_load();
  if (!(val = kv_get_raw(&restats, out)) || !val[0])
    return;
  kv_set_raw(&restats, out, "");
  restats_append("", out);
}
