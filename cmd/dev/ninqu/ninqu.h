#if !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE
#endif
#if !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#if !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif

#include <stdint.h>
#include <sys/types.h>

#include "arg.h"
#include "util.h"
#include "noreturn.h"

/* grow a struct-array when full, n/cap doubles each time */
#define GROW(arr, n, cap, init)                                                                    \
  do {                                                                                             \
    if ((n) >= (cap)) {                                                                            \
      (cap) = (cap) ? (cap) * 2 : (init);                                                          \
      (arr) = erealloc((arr), (size_t)(cap) * sizeof *(arr));                                      \
    }                                                                                              \
  } while (0)

struct StrList {
  char **v;
  int    n;
  int    cap;
};

void          sl_push(struct StrList *sl, const char *s);
int           sl_has(struct StrList *sl, const char *s);
void          sl_split(struct StrList *sl, const char *s);
char         *sl_join(struct StrList *sl);
char        **sl_argv(struct StrList *sl);
const char   *base_of(const char *path);
noreturn void child_execvp(char **av);

struct Kv {
  char *key;
  char *val;
};

/* entries stay in the order they were set. past KV_LINEAR of them an open addressing table of their
 * indexes plus one (0 is a free slot) finds a key without a scan, its size a power of two */
#define KV_LINEAR 8

struct KvStore {
  struct Kv *v;
  int        n, cap;
  int       *slot;
  int        nslot;
};

struct Map {
  const char    *name;
  struct KvStore entries;
};

char       *kv_get(const char *key);
const char *kv_get_or(const char *key, const char *def);
void        kv_set(const char *key, const char *val);
void        kv_set_manifest(const char *key, const char *val);
void        kv_set_cli(const char *key, const char *val);
char       *kv_expand(const char *s);
char       *kv_get_raw(struct KvStore *s, const char *key);
void        kv_set_raw(struct KvStore *s, const char *key, const char *val);
struct Map *map_find(const char *name);
struct Map *map_new(const char *name);

extern struct KvStore  kv;
extern struct KvStore *local_overlay;
extern struct StrList  kv_locked;
extern struct Map     *maps;
extern int             nmaps, mapscap;
extern int             pure_query;

enum SKind { S_ATOM, S_LIST };

struct SNode {
  enum SKind     kind;
  char          *atom;
  struct SNode **kids;
  int            nkids;
  int            line;
};

/* a byte string that grows with what is put in it, so that no text is cut short */
struct SBuf {
  char  *s;
  size_t len, cap;
};

struct SLex {
  const char *src;
  size_t      pos;
  int         line;
};

struct SNode *snode_atom(const char *s, int line);
struct SNode *snode_list(int line);
void          snode_push(struct SNode *list, struct SNode *kid);
void          snode_free(struct SNode *n);
struct SNode *snode_clone(struct SNode *n);
struct SNode *snode_parse(struct SLex *lx);
int           s_is_list(struct SNode *n);
const char   *s_head(struct SNode *n);
char         *subst_tmpl(const char *s, struct StrList *params, struct SNode **bind);
struct SNode *snode_instantiate(struct SNode *n, struct StrList *params, struct SNode **bind);
void          push_rule_ref(struct StrList *out, const char *name);
void          sbuf_addn(struct SBuf *b, const char *s, size_t n);
void          sbuf_put(struct SBuf *b, int c);
void          sbuf_reset(struct SBuf *b);
const char   *sbuf_text(struct SBuf *b);
void          lex_swallow_dollar(struct SLex *lx, struct SBuf *b);
void          lex_string(struct SLex *lx, struct SBuf *b);
const char   *find_dollar_close(const char *inner);

/* gate: (not x) | (and x...) | (or x...) | bare var */
enum GKind { G_TRUE, G_VAR, G_NOT, G_AND, G_OR };

struct Gate {
  enum GKind    kind;
  char         *var;
  struct Gate **kids;
  int           nkids;
};

struct Gate *gate_new(enum GKind kind);
void         gate_free(struct Gate *g);
struct Gate *gate_parse(struct SNode *expr);
struct Gate *gate_and(struct Gate *a, struct Gate *b);
int          gate_has_dyn(struct Gate *g);
int          gate_eval(struct Gate *g);
struct Gate *gate_materialize(struct Gate *g);

struct Cmd {
  struct StrList   argv;
  int              is_pipe;
  struct StrList **stages;
  int              nstages;
};

struct Rule {
  const char    *name;
  struct StrList globs;
  struct StrList skip;
  char          *require_marker; /* (mark STR), NULL when none */
  char          *require_file;   /* (req PATH), NULL when none */
  struct StrList in;
  struct StrList extra_deps;
  const char    *out;
  struct Cmd     cmd;
  struct Gate   *gate;
  const char    *workdir;
  int            phony;
  int            redirect;
  int         restat; /* the producer may leave its output as it was: what builds from it stays */
  int         pool;   /* 1 + its index in pools, 0 for none */
  const char *produces;
  const char *description;
  const char *depfile; /* what the step writes, naming the files it read: a make rule */
  const char *member_of;
  const char *member_alias;
  struct StrList features;

  int *inst_idx;
  int  n_inst, cap_inst;
  int  expanded;
};

struct Group {
  const char    *name;
  struct StrList refs;
};

struct Meta {
  const char    *name;
  struct StrList keys;
  struct StrList vals;
};

struct Template {
  const char    *name;
  struct StrList params;
  struct StrList
      defaults; /* what a parameter is when its argument is left out, a word for each parameter */
  int ndefault; /* the last of the parameters that are not rest may be left out */
  int rest;     /* the index of the parameter that takes every argument left, or -1 */
  struct SNode *body;
};

/* at most depth steps of a pool run at once, as in ninja */
struct Pool {
  const char *name;
  int         depth;
};

int pool_use(const char *name, int depth);

extern struct Pool *pools;
extern int          npools, poolscap;

struct Rule     *rule_find(const char *name);
struct Rule     *rule_find_output(const char *path);
struct Rule     *rule_find_produces(const char *name);
struct Rule     *rule_new(const char *name);
void             rule_set_out(struct Rule *r, const char *s);
void             rule_set_produces(struct Rule *r, const char *s);
struct Group    *group_find(const char *name);
struct Group    *group_new(const char *name);
struct Meta     *meta_find(const char *name);
struct Meta     *meta_new(const char *name);
struct Template *template_find(const char *name);
struct Template *template_new(const char *name);

extern struct Rule     *rules;
extern int              nrules, rulescap;
extern struct Group    *groups;
extern int              ngroups, groupscap;
extern struct Meta     *metas;
extern int              nmetas, metascap;
extern struct Template *templates;
extern int              ntemplates, templatescap;

struct Inst {
  int            rule_idx;
  struct StrList in;
  struct StrList stale_extra;
  const char    *out;
  struct Cmd     cmd;
  const char    *workdir;
  int            phony;
  int            redirect;
  int         restat;   /* the producer may leave its output as it was: what builds from it stays */
  int         pool;     /* 1 + its index in pools, 0 for none */
  int         nice_inc; /* what the child adds to its niceness, set by the scheduler */
  const char *depfile;

  struct StrList dep_rule_names;
  int           *dep_inst;
  int            n_dep, cap_dep;
  int            will_build;
  int            input_written; /* a step of this run wrote a file it reads */
};

int  inst_new(int rule_idx);
int  inst_stale(struct Inst *inst);
void dep_push(struct Inst *inst, int idx);
void resolve_deps(void);

extern struct Inst *insts;
extern int          ninsts, instscap;
/* insts[0, nwanted) are what was asked for and its deps, the rest only described */
extern int nwanted;

int64_t mtime_of(const char *path);
int     file_exists(const char *path);
int     file_contains(const char *path, const char *needle);
void    brace_expand(const char *pattern, struct StrList *out);
void    glob_expand(const char *pattern, struct StrList *out);
void    glob_all(struct Rule *r, struct StrList *out);
int     is_wildcard_pattern(const char *pattern);
int     rule_is_literal(struct Rule *r);
int     path_claimed_elsewhere(const char *path, struct Rule *self);
void    splitext(const char *base, char *stem, size_t stemsz, char *ext, size_t extsz);
void    to_ident(const char *s, char *out, size_t outsz);

pid_t             spawn_inst(struct Inst *inst, struct StrList *argv);
pid_t             spawn_pipe(struct Inst *inst);
void              mk_out_dir(const char *out);
void              announce_inst(struct Inst *inst);
void              run_inst_sync(int idx);
void              drop_output(const struct Inst *inst);
int               cmd_changed(const struct Inst *inst);
void              cmd_programs(const struct Inst *inst, char *id, size_t idsz);
void              cmd_begin(const struct Inst *inst);
void              cmd_sync(void);
void              cmd_record(const struct Inst *inst);
void              restat_finish(const struct Inst *inst, int64_t before, int64_t inmax);
int64_t           newest_input(const struct Inst *inst);
int               restat_get(const char *out, int64_t *inmax, int64_t *outmtime);
void              restat_put(const char *out, int64_t inmax, int64_t outmtime);
void              restat_drop(const char *out);
extern const char no_text[];
void              text_set(const char **dst, const char *s);
void              run_inst_with_deps(int idx);
void              materialize_for_read(const char *path);
char             *capture_argv(struct StrList *argv);

/* what BACKEND=auto means in this build, set by the makefile: auto tries the runner NINJA_TRY
 * names, internal runs ninqu's own executor. a build without the setting keeps the first */
#ifndef NINQU_AUTO
#define NINQU_AUTO "auto"
#endif

/* where ninqu keeps what it learns between runs. ninja gets it as builddir, so its log is there too
 */
#define NINQU_STATE_DIR    ".ninqu"
#define NINQU_TIMES_FILE   NINQU_STATE_DIR "/times"
#define NINQU_CMDS_FILE    NINQU_STATE_DIR "/commands"
#define NINQU_CMDS_TMP     NINQU_STATE_DIR "/commands.new"
#define NINQU_STATE_PARENT "."
/* room for the size and time of each program of a step, which has one but for a pipe */
#define NINQU_PROGRAMS_MAX 512
#define NINJA_LOG_FILE     NINQU_STATE_DIR "/.ninja_log"
#define NINQU_RESTATS_FILE NINQU_STATE_DIR "/restats"
/* what a step that is not on the critical path adds to its niceness, so the chain that decides the
 * wall time gets the cpu first when jobs outnumber cores */
#define NICE_OFF_CRITICAL 5

extern int jobs_n;
extern int summary_mode;
extern int failed_any;

void        load_file(const char *path);
void        load_manifest(struct SNode *root);
void        dispatch_top_form(struct SNode *form);
void        parse_exec_clause(struct SNode *clause, struct Cmd *cmd);
void        parse_shell_clause(struct SNode *clause, struct Cmd *cmd);
void        parse_pipe_clause(struct SNode *clause, struct Cmd *cmd);
void        meta_apply(struct Meta *m);
const char *first_atom(struct SNode *node, const char *msg);
const char *sole_atom(struct SNode *node, const char *msg);

extern struct StrList files_read;

void expand_rule(const char *name);

void schedule_and_run(void);
void emit_ninja(const char *path, struct StrList *wanted);

struct Backend {
  const char *name;
  const char *try_key;
  const char *file;
  void (*emit)(const char *path, struct StrList *wanted);
};

const struct Backend *backend_by_name(const char *name);
const struct Backend *backend_resolve(char **bin);
noreturn void backend_exec(const struct Backend *be, const char *bin, struct StrList *wanted);

void do_features(void);
void do_query(const char *sub, const char *arg);
void query_commands(void);

void include_ref(const char *name);
void build_default_group(void);
void resolve_wanted(const char *w);
void resolve_all_bareword_deps(void);
