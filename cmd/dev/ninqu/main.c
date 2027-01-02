#include "ninqu.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void
usage(void)
{
  eprintf(
      "usage: %s [-jN] [-f manifest] [-C dir] [-Dvar=val]... [-S] [-F] [-G ninja] "
      "[target|meta.target ...]\n"
      "       %s [-f manifest] [-C dir] [-Dvar=val]... query "
      "(features|groups|metas|rules|graph|outputs|commands) [arg]\n",
      argv0,
      argv0
  );
}

/* whether a group has a rule that makes a file: the groups of what is run (clean, test) have none
 */
static int
makes_files(const char *group)
{
  struct Group *g = group_find(group);
  struct Rule  *r;
  int           i;

  if (!g)
    return 0;
  for (i = 0; i < g->refs.n; i++)
    if ((r = rule_find(g->refs.v[i])) ? !r->phony : makes_files(g->refs.v[i]))
      return 1;
  return 0;
}

/* a query reads the manifest and makes only what is missing, so asking about a build changes
 * nothing of it */
int pure_query;

/* a generated file describes every group that makes files, and the default one, as well as what was
 * asked for. the backend keeps one log for every set of targets and drops the entries of outputs
 * its file does not describe: with all of them there, building one set leaves the log of the others
 * whole, and outputs two sets share are not built again by each in turn */
static void
describe_all(void)
{
  int i;

  if (group_find("default"))
    build_default_group();
  for (i = 0; i < ngroups; i++)
    if (makes_files(groups[i].name))
      include_ref(groups[i].name);
  resolve_deps();
}

int
main(int argc, char *argv[])
{
  const char    *manifest      = "ninqu.rules";
  int            features_mode = 0;
  int            query_mode    = 0;
  const char    *query_sub     = NULL;
  const char    *query_arg     = NULL;
  const char    *generator     = NULL;
  const char    *backend;
  int            i;
  struct StrList wanted = {0};

  /* the options, then "query SUB [ARG]" or the targets: a query reads the rules as a build with the
   * same options would */
  ARGBEGIN
  {
    case 'j':
      jobs_n = (int)estrtonum(EARGF(usage()), 1, INT_MAX);
      break;
    case 'f':
      manifest = EARGF(usage());
      break;
    case 'C':
      if (chdir(EARGF(usage())) != 0)
        eprintf("chdir:");
      break;
    case 'D': {
      char *spec = EARGF(usage());
      char *eq   = strchr(spec, '=');
      if (!eq)
        usage();
      *eq = '\0';
      kv_set_cli(spec, eq + 1);
      break;
    }
    case 'S':
      summary_mode = 1;
      break;
    case 'F':
      features_mode = 1;
      break;
    case 'G':
      generator = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND

  if (argc >= 1 && strcmp(argv[0], "query") == 0) {
    if (argc < 2)
      usage();
    query_mode = 1;
    pure_query = 1;
    query_sub  = argv[1];
    query_arg  = argc >= 3 ? argv[2] : NULL;
  } else
    for (i = 0; i < argc; i++)
      sl_push(&wanted, argv[i]);

  load_file(manifest);
  resolve_all_bareword_deps();

  /* what a build of arg (the default group without one) makes, its gates applied: a file a rule
   * makes no more, as one of a feature turned off, is not among them */
  if (query_mode && (strcmp(query_sub, "outputs") == 0 || strcmp(query_sub, "commands") == 0)) {
    if (query_arg)
      resolve_wanted(query_arg);
    else
      build_default_group();
    if (query_sub[0] == 'c') {
      query_commands();
      return 0;
    }
    for (i = 0; i < ninsts; i++)
      if (!insts[i].phony && insts[i].out[0])
        printf("%s\n", insts[i].out);
    return 0;
  }
  if (query_mode) {
    do_query(query_sub, query_arg);
    return 0;
  }
  if (features_mode) {
    do_features();
    return 0;
  }

  if (wanted.n == 0)
    build_default_group();
  else
    for (i = 0; i < wanted.n; i++)
      resolve_wanted(wanted.v[i]);
  nwanted = ninsts;

  if (generator) {
    const struct Backend *be = backend_by_name(generator);
    if (!be)
      eprintf("ninqu: unknown generator '%s'\n", generator);
    describe_all();
    be->emit(be->file, &wanted);
    return failed_any ? 1 : 0;
  }

  /* backend=internal forces executor. otherwise generate file and exec backend binary. auto is what
   * the build chose (NINQU_AUTO) */
  backend = kv_get_or("BACKEND", NINQU_AUTO);
  if (strcmp(backend, "auto") == 0)
    backend = NINQU_AUTO;
  if (strcmp(backend, "internal") != 0) {
    char                 *bin;
    const struct Backend *be = backend_resolve(&bin);
    if (be) {
      describe_all();
      be->emit(be->file, &wanted);
      if (failed_any)
        return 1;
      backend_exec(be, bin, &wanted);
    }
  }

  resolve_deps();
  schedule_and_run();

  return failed_any ? 1 : 0;
}
