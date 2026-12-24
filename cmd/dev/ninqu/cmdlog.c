#include "ninqu.h"

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the command that made each output, by its hash, so a step whose command changed runs again as it does
 * under ninja. a line is "hash output", added as each step ends, so a build that stops keeps what it did.
 * an output with no line is judged by its times alone */
static struct KvStore hashes;
static FILE          *added;
static int            loaded;

static uint64_t
hash_word(uint64_t h, const char *s)
{
  /* the end of a word is part of it: "a b" and "ab" differ */
  do
    h = (h ^ (unsigned char)*s) * 1099511628211ull;
  while (*s++);
  return h;
}

static void
cmd_hash(const struct Inst *inst, char *out, size_t outsz)
{
  uint64_t h = hash_word(14695981039346656037ull, inst->workdir);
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
  snprintf(out, outsz, "%016" PRIx64, h);
}

static void
load(void)
{
  char  line[1100], hash[17], out[1024];
  int   lines = 0, i;
  FILE *f;

  loaded = 1;
  if (!(f = fopen(NINQU_CMDS_FILE, "r")))
    return;
  while (fgets(line, sizeof line, f))
    if (sscanf(line, "%16[0-9a-f]\t%1023[^\n]", hash, out) == 2) {
      kv_set_raw(&hashes, out, hash);
      lines++;
    }
  fclose(f);
  /* lines a later one replaced are dropped once they outnumber the rest */
  if (lines <= 2 * hashes.n || !(f = fopen(NINQU_CMDS_FILE, "w")))
    return;
  for (i = 0; i < hashes.n; i++)
    fprintf(f, "%s\t%s\n", hashes.v[i].val, hashes.v[i].key);
  if (fshut(f, NINQU_CMDS_FILE))
    weprintf("write %s:", NINQU_CMDS_FILE);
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
  if (!added) {
    mkdirp(NINQU_STATE_DIR, 0777, 0777);
    if (!(added = fopen(NINQU_CMDS_FILE, "a"))) {
      weprintf("open %s:", NINQU_CMDS_FILE);
      return;
    }
  }
  fprintf(added, "%s\t%s\n", now, inst->out);
  if (fflush(added))
    weprintf("write %s:", NINQU_CMDS_FILE);
}
