#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "util.h"
#include "aruu_paths.h"
#include "proc.h"

enum filetype {
  NONE,   /* detect based on file extension */
  ASM,    /* assembly source */
  ASMPP,  /* assembly source requiring preprocessing */
  C,      /* c source */
  CHDR,   /* c header */
  CPPOUT, /* preprocessed c source */
  OBJ,    /* object file */
  QBE,    /* QBE IL */
};

enum stage {
  PREPROCESS,
  COMPILE,
  CODEGEN,
  ASSEMBLE,
  LINK,
};

#include "config.h"

struct stageinfo {
  const char  *name;
  struct array cmd;
  size_t       cmdbase;
  pid_t        pid;
};

struct input {
  char         *name;
  unsigned      stages;
  enum filetype filetype;
  bool          lib;
  /* what "-Wl," passes to the linker, which keeps its place among the files */
  bool          option;
};

static struct {
  bool nostartfiles;
  bool nodefaultlibs;
  bool pie;
  bool fixed; /* -static or -shared, which make no program that uses a loader */
  bool pthread;
  bool verbose;
} flags;

/* the archive of what the compiler calls, beside it (shared/libccrt) */
static char *runtime;

struct words {
  const void *word;
  size_t      size;
};
#define WORDS(a) ((struct words){a, sizeof(a)})

/* what configure found of the libc of the width that is compiled for */
static struct {
  struct words includes, linkdirs, startfiles, deflibs, endfiles;
  const char  *loader; /* of a program that uses shared objects, "" where there is none */
  bool         found;
} libc;

/* what was asked about dependencies */
static struct {
  char       *also;
  const char *file;
  bool        only, target;
} deps;

static struct stageinfo stages[] = {
    [PREPROCESS] = {.name = "preprocess"},
    [COMPILE]    = {.name = "compile"},
    [CODEGEN]    = {.name = "codegen"},
    [ASSEMBLE]   = {.name = "assemble"},
    [LINK]       = {.name = "link"},
};

/* what the compiler does anyway: it assumes no aliasing or overflow rules,
 * keeps frame pointers and emits no unwind tables or stack guards */
static const char *const ignoreflags[] = {
    "fno-builtin",
    "pipe",
    "w",
    "fno-strict-aliasing",
    "fno-strict-overflow",
    "fwrapv",
    "fno-common",
    "fno-delete-null-pointer-checks",
    "fno-omit-frame-pointer",
    "fno-asynchronous-unwind-tables",
    "fno-unwind-tables",
    "fno-allow-store-data-races",
    /* what is asked for is what is done: no red zone, only the registers of
     * x86-64 itself once without sse, functions that begin with endbr64 and
     * are aligned to 16, and a stack aligned at least as much as asked */
    "mno-red-zone",
    "mcmodel=small",
    "mcmodel=kernel",
    "march=x86-64",
    "mtune=generic",
    "mno-mmx",
    "mno-sse2",
    "mno-3dnow",
    "mno-avx",
    "mno-sse4a",
    "mno-80387",
    "mno-fp-ret-in-387",
    "mskip-rax-setup",
    "mstack-alignment=8",
    "mstack-alignment=16",
    "mpreferred-stack-boundary=4",
    "mpreferred-stack-boundary=3",
    "mindirect-branch-register",
    "fcf-protection=none",
    "fcf-protection=branch",
    "fno-jump-tables",
    "fno-stack-check",
    "fno-stack-clash-protection",
    "falign-functions=16",
    "falign-loops=1",
    "fomit-frame-pointer",
    /* hints about code, which nothing here has to follow */
    "foptimize-sibling-calls",
    "fno-gcse",
    /* the code of 32 bits is for any x86 and keeps the stack aligned to 16,
     * which is more than these ask */
    "march=i386",
    "mstack-alignment=4",
    "mpreferred-stack-boundary=2",
    "fstrict-flex-arrays=1",
    "fstrict-flex-arrays=2",
    "fstrict-flex-arrays=3",
    "fconserve-stack",
    "fverbose-asm",
    /* none are written yet, which only those who unwind the vdso would miss */
    "fasynchronous-unwind-tables",
};

/* what qbe is asked with -m for a canary, naming the place on amd64 only,
 * where it is not the thread block the c library fills */
static char *
guardflag(const char *qbearch, const char *reg, const char *sym, const char *off)
{
  char  *s;
  size_t n;

  if (strncmp(qbearch, "amd64", 5) != 0)
    return "guard";
  n = strlen(reg) + strlen(sym ? sym : off) + 24;
  s = xmalloc(n);
  if (sym)
    snprintf(s, n, "guard=%%%s:%s(%%rip)", reg, sym);
  else
    snprintf(s, n, "guard=%%%s:%s", reg, off);
  return s;
}

/* what qbe is asked with -m for the flag that asks it of a compiler */
static const char *
machineflag(const char *flag)
{
  static const struct {
    const char *flag, *machine;
  } flags[] = {
      {"-mindirect-branch=thunk-extern", "retpoline"},
      {"-mindirect-branch=thunk-inline", "retpoline-inline"},
      {"-mfunction-return=thunk-extern", "retthunk"},
  };
  size_t i;

  for (i = 0; i < countof(flags); ++i) {
    if (strcmp(flags[i].flag, flag) == 0)
      return flags[i].machine;
  }
  return NULL;
}

/* the flags that ask for instructions of x86 beyond those every one has, and the macros that
 * say they may be used. the code cc itself emits does not change with them */
static const char *const *x86feature(const char *flag) {
  static const char *const sse[]    = {"__SSE__", NULL};
  static const char *const sse2[]   = {"__SSE__", "__SSE2__", NULL};
  static const char *const sse3[]   = {"__SSE3__", NULL};
  static const char *const ssse3[]  = {"__SSE3__", "__SSSE3__", NULL};
  static const char *const sse41[]  = {"__SSE3__", "__SSSE3__", "__SSE4_1__", NULL};
  static const char *const sse42[]  = {"__SSE3__",   "__SSSE3__",  "__SSE4_1__",
                                       "__SSE4_2__", "__POPCNT__", NULL};
  static const char *const popcnt[] = {"__POPCNT__", NULL};
  static const char *const aes[]    = {"__AES__", NULL};
  static const char *const pclmul[] = {"__PCLMUL__", NULL};
  static const struct {
    const char        *flag;
    const char *const *macros;
  } flags[] = {{"-msse", sse},       {"-msse2", sse2},     {"-msse3", sse3},   {"-mssse3", ssse3},
               {"-msse4.1", sse41},  {"-msse4.2", sse42},  {"-msse4", sse42},  {"-mpopcnt", popcnt},
               {"-maes", aes},       {"-mpclmul", pclmul}};
  size_t i;

  for (i = 0; i < countof(flags); ++i) {
    if (strcmp(flags[i].flag, flag) == 0)
      return flags[i].macros;
  }
  return NULL;
}

/* what the preprocessor was told, told also to a compiler that reads c itself */
static struct array ppargs;

static void
usage(const char *fmt, ...)
{
  va_list ap;

  if (fmt) {
    fprintf(stderr, "%s: ", argv0);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
  }
  fprintf(
      stderr,
      "usage: %s [-c|-S|-E] [-D name[=value]] [-U name] [-I dir] "
      "[-isystem dir] [-iquote dir] [-idirafter dir] [-std=standard] "
      "[-include file] [-nostdinc] [-nostdlibinc] [-M|-MM|-MD|-MMD] [-MF file] [-L dir] [-l library] [-static] [-shared] [-pie] [-rdynamic] [-pthread] [-P] [-s] "

      "[-g] [-o output] input...\n",
      argv0
  );
  exit(2);
}

static enum filetype
detectfiletype(const char *name)
{
  const char *dot;

  dot = strrchr(name, '.');
  if (dot) {
    ++dot;
    if (strcmp(dot, "c") == 0)
      return C;
    if (strcmp(dot, "h") == 0)
      return CHDR;
    if (strcmp(dot, "i") == 0)
      return CPPOUT;
    if (strcmp(dot, "qbe") == 0)
      return QBE;
    if (strcmp(dot, "s") == 0)
      return ASM;
    if (strcmp(dot, "S") == 0)
      return ASMPP;
  }

  return OBJ;
}

/* name with its extension replaced, in the same directory */
static char *
withext(const char *name, const char *ext)
{
  const char *slash, *dot;
  char       *result;
  size_t      len;

  slash = strrchr(name, '/');
  dot   = strrchr(slash ? slash : name, '.');
  len   = dot ? (size_t)(dot - name) : strlen(name);
  result = xmalloc(len + strlen(ext) + 2);
  memcpy(result, name, len);
  result[len] = '.';
  strcpy(result + len + 1, ext);

  return result;
}

static char *
changeext(const char *name, const char *ext)
{
  const char *slash, *dot;
  char       *result;
  size_t      baselen;

  slash = strrchr(name, '/');
  if (slash)
    name = slash + 1;
  dot     = strrchr(name, '.');
  baselen = dot ? (size_t)(dot - name) : strlen(name);
  result  = xmalloc(baselen + strlen(ext) + 2);
  memcpy(result, name, baselen);
  result[baselen] = '.';
  strcpy(result + baselen + 1, ext);

  return result;
}

static int
spawn(pid_t *pid, struct array *args, posix_spawn_file_actions_t *actions)
{
  extern char **environ;
  char        **arg;

  if (flags.verbose) {
    fprintf(stderr, "%s: spawning", argv0);
    for (arg = args->val; *arg; ++arg)
      fprintf(stderr, " %s", *arg);
    fputc('\n', stderr);
  }
  return posix_spawnp(pid, *(char **)args->val, actions, NULL, args->val, environ);
}

static int
spawnphase(
    struct stageinfo *phase, int *fd, char *input, char *output, bool last, bool asmpp, bool csource
)
{
  int                        ret, pipefd[2];
  posix_spawn_file_actions_t actions;

  phase->cmd.len = phase->cmdbase;
  if (asmpp && phase == &stages[PREPROCESS])
    arrayaddptr(&phase->cmd, "-lang-asm");
  if (csource && phase == &stages[COMPILE] && ppargs.len)
    arrayaddbuf(&phase->cmd, ppargs.val, ppargs.len);
  if (last && output) {
    arrayaddptr(&phase->cmd, "-o");
    arrayaddptr(&phase->cmd, output);
  }
  arrayaddptr(&phase->cmd, input && *fd == -1 ? input : "-");
  arrayaddptr(&phase->cmd, NULL);

  ret = posix_spawn_file_actions_init(&actions);
  if (ret)
    goto err0;
  if (*fd != -1)
    ret = posix_spawn_file_actions_adddup2(&actions, *fd, 0);
  if (!last) {
    if (pipe(pipefd) < 0) {
      ret = errno;
      goto err1;
    }
    if (fcntl(pipefd[0], F_SETFD, FD_CLOEXEC) < 0) {
      ret = errno;
      goto err2;
    }
    if (fcntl(pipefd[1], F_SETFD, FD_CLOEXEC) < 0) {
      ret = errno;
      goto err2;
    }
    ret = posix_spawn_file_actions_adddup2(&actions, pipefd[1], 1);
    if (ret)
      goto err2;
  }

  ret = spawn(&phase->pid, &phase->cmd, &actions);
  if (ret)
    goto err2;
  if (!last) {
    *fd = pipefd[0];
    close(pipefd[1]);
  }
  posix_spawn_file_actions_destroy(&actions);

  return 0;

err2:
  if (!last) {
    close(pipefd[0]);
    close(pipefd[1]);
  }
err1:
  posix_spawn_file_actions_destroy(&actions);
err0:
  return ret;
}

static bool
succeeded(const char *phase, pid_t pid, int status)
{
  if (WIFEXITED(status)) {
    if (WEXITSTATUS(status) == 0)
      return true;
    warn("%s: process %ju exited with status %d", phase, (uintmax_t)pid, WEXITSTATUS(status));
  } else if (WIFSIGNALED(status)) {
    warn("%s: process signaled: %s", phase, strsignal(WTERMSIG(status)));
  } else {
    warn("%s: process failed", phase);
  }
  return false;
}

static void
buildobj(struct input *input, char *output)
{
  const char *phase;
  size_t      i, npids;
  pid_t       pid;
  int         status, ret, fd;
  bool        success = true;

  if (input->filetype == OBJ)
    return;
  if (input->stages & 1 << LINK) {
    input->stages &= ~(1 << LINK);
    output = xmalloc(strlen(ARUU_PATH_TMP) + sizeof("/cproc-XXXXXX"));
    sprintf(output, "%s/cproc-XXXXXX", ARUU_PATH_TMP);
    fd = mkstemp(output);
    if (fd < 0)
      fatal("mkstemp:");
    close(fd);
  } else if (output) {
    if (strcmp(output, "-") == 0)
      output = NULL;
  } else if (input->stages & 1 << ASSEMBLE) {
    output = changeext(input->name, "o");
  } else if (input->stages & 1 << CODEGEN) {
    output = changeext(input->name, "s");
  } else if (input->stages & 1 << COMPILE) {
    output = changeext(input->name, "qbe");
  }
  if (strcmp(input->name, "-") == 0)
    input->name = NULL;

  npids = 0;
  for (i = PREPROCESS, fd = -1; input->stages; ++i) {
    if (!(input->stages & 1 << i))
      continue;
    input->stages &= ~(1 << i);
    ret = spawnphase(
        &stages[i],
        &fd,
        input->name,
        output,
        !input->stages,
        input->filetype == ASMPP,
        input->filetype == C
    );
    if (ret) {
      warn("%s: spawn \"%s\": %s", stages[i].name, *(char **)stages[i].cmd.val, strerror(ret));
      goto kill;
    }
    ++npids;
  }
  input->name = output;

  while (npids > 0) {
    pid = wait(&status);
    if (pid < 0)
      fatal("waitpid:");
    for (i = 0; i < countof(stages); ++i) {
      if (pid == stages[i].pid) {
        --npids;
        stages[i].pid = 0;
        phase         = stages[i].name;
        break;
      }
    }
    if (i == countof(stages))
      continue;
    /* the end of a stage that was stopped after another failed is no news */
    if (!success && WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM)
      continue;
    if (!succeeded(phase, pid, status)) {
    kill:
      if (success && npids > 0) {
        for (i = 0; i < countof(stages); ++i) {
          if (stages[i].pid)
            kill(stages[i].pid, SIGTERM);
        }
      }
      success = false;
    }
  }
  if (!success) {
    if (output)
      unlink(output);
    exit(1);
  }
}

/* a program that may be put anywhere starts and ends with other files */
static const char *
movable(const char *file)
{
  static const char *const other[][2] = {
      {":crt1.o", ":Scrt1.o"},
      {":crtbeginT.o", ":crtbeginS.o"},
      {":crtend.o", ":crtendS.o"},
  };
  size_t i;

  for (i = 0; i < countof(other); ++i) {
    if (strcmp(file, other[i][0]) == 0)
      return other[i][1];
  }
  return file;
}

static void
addfiles(struct array *cmd, struct words files, bool pie)
{
  const char *const *word = files.word;
  size_t             i;

  for (i = 0; i < files.size / sizeof(*word); ++i)
    arrayaddptr(cmd, (void *)(pie ? movable(word[i]) : word[i]));
}

static void
buildexe(struct input *inputs, size_t ninputs, char *output)
{
  struct stageinfo *s = &stages[LINK];
  size_t            i;
  int               ret, status;
  pid_t             pid;
  bool              pie = flags.pie && !flags.fixed;

  if (pie) {
    arrayaddptr(&s->cmd, "-pie");
    if (*libc.loader) {
      arrayaddptr(&s->cmd, "-dynamic-linker");
      arrayaddptr(&s->cmd, (void *)libc.loader);
    }
  }
  arrayaddptr(&s->cmd, "-o");
  arrayaddptr(&s->cmd, output);
  /* the directories of this system are searched after those asked for */
  if (!libc.found && !(flags.nostartfiles && flags.nodefaultlibs))
    fatal("no i386 libc was configured, so only -nostdlib links for it");
  if (libc.found)
    arrayaddbuf(&s->cmd, libc.linkdirs.word, libc.linkdirs.size);
  if (!flags.nostartfiles)
    addfiles(&s->cmd, libc.startfiles, pie);
  for (i = 0; i < ninputs; ++i) {
    if (inputs[i].lib)
      arrayaddptr(&s->cmd, "-l");
    arrayaddptr(&s->cmd, inputs[i].name);
  }
  /* a library is searched for what was asked before it */
  if (flags.pthread) {
    arrayaddptr(&s->cmd, "-l");
    arrayaddptr(&s->cmd, "pthread");
  }
  if (!flags.nodefaultlibs) {
    arrayaddbuf(&s->cmd, libc.deflibs.word, libc.deflibs.size);
    /* what this compiler calls, and what a library of another one does */
    arrayaddptr(&s->cmd, runtime);
  }
  if (!flags.nostartfiles)
    addfiles(&s->cmd, libc.endfiles, pie);
  arrayaddptr(&s->cmd, NULL);

  ret = spawn(&pid, &s->cmd, NULL);
  if (ret)
    fatal("%s: spawn \"%s\": %s", s->name, *(char **)s->cmd.val, strerror(errno));
  if (waitpid(pid, &status, 0) < 0)
    fatal("waitpid %ju:", (uintmax_t)pid);
  for (i = 0; i < ninputs; ++i) {
    if (inputs[i].filetype != OBJ)
      unlink(inputs[i].name);
  }
  exit(!succeeded(s->name, pid, status));
}

static char *
nextarg(char ***argv)
{
  if ((**argv)[2] != '\0')
    return &(**argv)[2];
  ++*argv;
  if (!**argv)
    usage(NULL);
  return **argv;
}

static char *
resolvepath(const char *arg0, const char *binname, const char *devrelpath)
{
  char        self[PATH_MAX], *dir, *path;
  size_t      n;
  struct stat st;

  n = proc_selfexe(self, sizeof(self) - 1);
  if (n == (size_t)-1) {
    n = strlen(arg0);
    if (n > sizeof(self) - 1)
      n = sizeof(self) - 1;
    memcpy(self, arg0, n);
  }
  self[n] = '\0';

  dir = strrchr(self, '/');
  if (dir) {
    *dir = '\0';
  } else {
    strcpy(self, ".");
  }

  path = xmalloc(strlen(self) + strlen(devrelpath) + 2);
  sprintf(path, "%s/%s", self, devrelpath);
  if (stat(path, &st) == 0)
    return path;

  free(path);

  path = xmalloc(strlen(self) + strlen(binname) + 2);
  sprintf(path, "%s/%s", self, binname);
  return path;
}

static int
hasprefix(const char *str, const char *pfx)
{
  return memcmp(str, pfx, strlen(pfx)) == 0;
}

// ?man cc: compile, assemble and link c files
// ?man synopsis: [-c] [-S] [-E] [-s] [-o file] [-I dir] [-D macro] [-U macro] [-L dir] [-l lib] [-P] [-x lang] [-M] [-std=standard] [-ansi] [-pedantic] file ...
// ?man Each file is taken by its suffix: a .c file is compiled, a .s or .S file is assembled, and a .o file is only linked.
// ?man With no stage option the files are compiled, assembled and linked into one program, a.out unless -o says otherwise.
// ?man The make dependency flags are -MD and -MMD, which write the dependencies beside each object while compiling, -MF, which names the file they go to, -MP, which adds a target for each header so that a deleted header does not stop make, and -MT and -MQ, which name the target. The link flags -static, -shared, -pie, -rdynamic, -pthread and -nostdlib, the flag -emit-qbe, which writes the qbe intermediate form instead of machine code, and -dumpmachine, which prints the target triple and exits, are accepted too.
// ?man A program is linked with libccrt.a, the runtime of the compiler, which holds what compiled code calls and no library of the system has: the product, the division and the float conversions of __int128, the product and the quotient of complex numbers, and __dso_handle. For i386 it holds the division of 64 bit integers, and is linked from the libc of i386 that configure found. -nodefaultlibs and -nostdlib leave it out.
// ?man -c: Stop after the object file of each source, and do not link.
// ?man -S: Stop after the assembly source of each file.
// ?man -E: Preprocess the files and write the result to standard output.
// ?man -o: Write the output to file.
// ?man -I: Add dir to the places #include searches.
// ?man -D: Define a macro, as name or name=value.
// ?man -U: Undefine a macro.
// ?man -l: Link with the library lib.
// ?man -L: Add dir to the places -l searches.
// ?man -P: Leave the line markers out of the preprocessed output.
// ?man -x: Read the files as the language lang: c, c-header, cpp-output, qbe, assembler or assembler-with-cpp.
// ?man -M: Write the make dependencies of each source to standard output, and do not compile.
// ?man -s: Strip the output.
// ?man -fpic: Write code that runs at whatever address it is put, for a shared object. -fPIC is the same, -fpie and -fPIE are for a program that may be loaded anywhere, and -fno-pic and -fno-pie say nothing moves what is linked.
// ?man -std=standard: The c standard to read the files by, c89 to c23, or gnu89 to gnu23 for the same with the extensions on.
// ?man -ansi: The same as -std=c89.
// ?man -pedantic: Say what the standard in use does not allow. -pedantic-errors makes each an error.
// ?man -fsyntax-only: Read and check the files, and write nothing.
// ?man -frounding-math: The program changes the rounding mode, so no float result that rounds is computed while compiling. -fno-rounding-math takes it back.
// ?man -ffile-prefix-map: As -fmacro-prefix-map=old=new, which rewrites the start of the names __FILE__ gives.
// ?man -ffreestanding: No libc is assumed: __STDC_HOSTED__ is 0. -fhosted takes it back.
// ?man -msse4.2: The sse4.2 instructions and those before it may be used, and their macros say so. -msse3, -mssse3, -msse4.1, -mpopcnt, -maes and -mpclmul do the same for theirs, and -mno-sse takes the floating point registers away.
// ?man -ffunction-sections: Give each function a section of its own, which the linker may then leave out. -fdata-sections does the same for objects.
// ?man --version: Print the version and exit.
int
main(int argc, char *argv[])
{
  enum stage    last     = LINK;
  enum filetype filetype = 0;
  char         *arg, *end, *output = NULL, *arch = NULL, *qbearch = NULL;
  const char   *machine;
  bool          guard = false, nofp = false, rounding = false, syntaxonly = false;
  /* the last of the flags of position independent code */
  const char   *picflag = NULL;
  bool          dumpmachine = false;
  const char   *narrow = NULL;
  /* how registers are used on i386, as qbe takes it with -m */
  const char   *regparm = NULL, *regstruct = NULL;
  char         *regflag = NULL;
  const char   *guardreg = "fs", *guardsym = NULL, *guardoff = "40";
  struct array  inputs = {0}, features = {0}, *cmd;
  const char *const *macros;
  const char        *featureflag = NULL;
  bool          nostdinc = false;
  /* the headers of the compiler stay, those of this system go */
  bool          nostdlibinc = false;
  char         *name;
  struct input *input;
  size_t        i, files;

  argv0 = progname(argv[0], "cc");

  char *cpp_path = resolvepath(argv[0], "cpp", "cpp");
  char *cc1_path = resolvepath(argv[0], "cc1", "cc1");
  char *qbe_path = resolvepath(argv[0], "qbe", "qbe");
  char *as_path  = resolvepath(argv[0], "as", "../as/as");
  char *ld_path  = resolvepath(argv[0], "ld", "../ld/ld");
  /* the arguments are walked past before the runtime of the width is looked for */
  const char *self = argv[0];

  arrayaddptr(&stages[PREPROCESS].cmd, cpp_path);

  arrayaddptr(&stages[COMPILE].cmd, cc1_path);

  arrayaddptr(&stages[CODEGEN].cmd, qbe_path);
  if (countof(codegencmd) > 1) {
    arrayaddbuf(&stages[CODEGEN].cmd, codegencmd + 1, sizeof(codegencmd) - sizeof(codegencmd[0]));
  }

  arrayaddptr(&stages[ASSEMBLE].cmd, as_path);
  if (countof(assemblecmd) > 1) {
    arrayaddbuf(
        &stages[ASSEMBLE].cmd, assemblecmd + 1, sizeof(assemblecmd) - sizeof(assemblecmd[0])
    );
  }

  arrayaddptr(&stages[LINK].cmd, ld_path);

  if (hasprefix(target, "x86_64-apple-")) {
    arch    = "x86_64-sysv";
    qbearch = "amd64_apple";
  } else if (hasprefix(target, "x86_64-") || hasprefix(target, "amd64-")) {
    arch    = "x86_64-sysv";
    qbearch = "amd64_sysv";
  } else if (hasprefix(target, "aarch64-")) {
    arch    = "aarch64";
    qbearch = "arm64";
  } else if (hasprefix(target, "riscv64-")) {
    arch    = "riscv64";
    qbearch = "rv64";
  } else if (hasprefix(target, "i386-") || hasprefix(target, "i486-")
             || hasprefix(target, "i586-") || hasprefix(target, "i686-")) {
    arch    = "i386";
    qbearch = "i386_sysv";
  } else {
    fatal("unsupported target '%s'", target);
  }

  for (;;) {
  ignore:
    ++argv, --argc;
    arg = *argv;
    if (!arg)
      break;
    if (arg[0] != '-' || arg[1] == '\0') {
      input           = arrayadd(&inputs, sizeof(*input));
      input->name     = arg;
      input->lib      = false;
      input->option   = false;
      input->filetype = filetype == NONE && arg[1] ? detectfiletype(arg) : filetype;
      switch (input->filetype) {
        case ASM:
          input->stages = 1 << ASSEMBLE | 1 << LINK;
          break;
        case ASMPP:
          input->stages = 1 << PREPROCESS | 1 << ASSEMBLE | 1 << LINK;
          break;
        case C:
          input->stages = 1 << PREPROCESS | 1 << COMPILE | 1 << CODEGEN | 1 << ASSEMBLE | 1 << LINK;
          break;
        case CHDR:
          input->stages = 1 << PREPROCESS;
          break;
        case CPPOUT:
          input->stages = 1 << COMPILE | 1 << CODEGEN | 1 << ASSEMBLE | 1 << LINK;
          break;
        case QBE:
          input->stages = 1 << CODEGEN | 1 << ASSEMBLE | 1 << LINK;
          break;
        case OBJ:
          input->stages = 1 << LINK;
          break;
        default:
          /* standard input of no said language: only -E takes it, as C */
          input->stages = 0;
      }
      continue;
    }

    for (i = 0; i < countof(ignoreflags); ++i) {
      if (strcmp(arg + 1, ignoreflags[i]) == 0)
        goto ignore;
    }

    if (strncmp(arg, "--qbe-path=", 11) == 0) {
      /* another code generator, assembler or linker than the one beside cc */
      ((char **)stages[CODEGEN].cmd.val)[0] = arg + 11;
    } else if (strncmp(arg, "--as-path=", 10) == 0) {
      ((char **)stages[ASSEMBLE].cmd.val)[0] = arg + 10;
    } else if (strncmp(arg, "--ld-path=", 10) == 0) {
      ((char **)stages[LINK].cmd.val)[0] = arg + 10;
    } else if (strcmp(arg, "-nostdlib") == 0) {
      flags.nostartfiles = flags.nodefaultlibs = true;
    } else if (strcmp(arg, "-nostartfiles") == 0) {
      flags.nostartfiles = true;
    } else if (strcmp(arg, "-nodefaultlibs") == 0) {
      flags.nodefaultlibs = true;
    } else if (strcmp(arg, "-nostdlibinc") == 0) {
      nostdlibinc = true;
    } else if (strcmp(arg, "-nostdinc") == 0) {
      nostdinc = true;
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
    } else if (strcmp(arg, "-static") == 0 || strcmp(arg, "-shared") == 0) {
      flags.fixed = true;
      arrayaddptr(&stages[LINK].cmd, arg);
    } else if (strcmp(arg, "-pie") == 0 || strcmp(arg, "-no-pie") == 0) {
      flags.pie = arg[1] == 'p';
    } else if (strcmp(arg, "-rdynamic") == 0) {
      arrayaddptr(&stages[LINK].cmd, "--export-dynamic");
    } else if (strcmp(arg, "-emit-qbe") == 0) {
      if (last > COMPILE)
        last = COMPILE;
    } else if (
        strcmp(arg, "-idirafter") == 0 || strcmp(arg, "-isystem") == 0
        || strcmp(arg, "-iquote") == 0 || strcmp(arg, "-include") == 0
    ) {
      if (!--argc)
        usage(NULL);
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
      arrayaddptr(&stages[PREPROCESS].cmd, *++argv);
    } else if (
        strncmp(arg, "-idirafter", 10) == 0 || strncmp(arg, "-isystem", 8) == 0
        || strncmp(arg, "-iquote", 7) == 0 || strncmp(arg, "-include", 8) == 0
    ) {
      /* with what it names joined to it */
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
    } else if (strcmp(arg, "-M") == 0 || strcmp(arg, "-MM") == 0) {
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
      deps.only = true;
      if (last > PREPROCESS)
        last = PREPROCESS;
    } else if (strcmp(arg, "-MD") == 0 || strcmp(arg, "-MMD") == 0) {
      deps.also = arg;
    } else if (strcmp(arg, "-MP") == 0) {
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
    } else if (strcmp(arg, "-MF") == 0 || strcmp(arg, "-MT") == 0 || strcmp(arg, "-MQ") == 0) {
      if (!--argc)
        usage(NULL);
      if (arg[2] == 'F')
        deps.file = argv[1];
      else
        deps.target = true;
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
      arrayaddptr(&stages[PREPROCESS].cmd, *++argv);
    } else if (strncmp(arg, "-Wp,-MD,", 8) == 0 || strncmp(arg, "-Wp,-MMD,", 9) == 0) {
      /* the preprocessor form of -MD names its file, as the kernel writes it */
      end           = strchr(arg + 4, ',');
      *end          = '\0';
      deps.also     = arg + 4;
      deps.file     = end + 1;
      arrayaddptr(&stages[PREPROCESS].cmd, "-MF");
      arrayaddptr(&stages[PREPROCESS].cmd, end + 1);
    } else if (strncmp(arg, "-fgnuc-version=", 15) == 0 || strcmp(arg, "-funsigned-char") == 0
               || strcmp(arg, "-fsigned-char") == 0 || strcmp(arg, "-fshort-wchar") == 0
               || strcmp(arg, "-ffreestanding") == 0 || strcmp(arg, "-fhosted") == 0) {
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
      arrayaddptr(&stages[COMPILE].cmd, arg);
    } else if (strcmp(arg, "-m16") == 0 || strcmp(arg, "-m32") == 0) {
      narrow = arg;
    } else if (strcmp(arg, "-m64") == 0) {
      narrow = NULL;
    } else if (strncmp(arg, "-mregparm=", 10) == 0) {
      regparm = arg + 2;
      regflag = arg;
    } else if (strcmp(arg, "-freg-struct-return") == 0) {
      regstruct = "reg-struct-return";
    } else if (strcmp(arg, "-fpcc-struct-return") == 0) {
      regstruct = NULL;
    } else if (strncmp(arg, "-fmacro-prefix-map=", 19) == 0 || strncmp(arg, "-ffile-prefix-map=", 18) == 0
               || strcmp(arg, "-dM") == 0) {
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
      if (arg[1] == 'f')
        arrayaddptr(&stages[COMPILE].cmd, arg);
    } else if (strcmp(arg, "-fsyntax-only") == 0) {
      syntaxonly = true;
    } else if (strcmp(arg, "-frounding-math") == 0) {
      rounding = true;
    } else if (strcmp(arg, "-fno-rounding-math") == 0) {
      rounding = false;
    } else if (strncmp(arg, "-fdebug-prefix-map=", 19) == 0) {
      /* the map rewrites the paths of debug info, which -g takes and writes none of, so there is
       * nothing for it to change */
    } else if (strncmp(arg, "-fno-builtin-", 13) == 0) {
      /* no call is made into another, as with -fno-builtin */
    } else if (strncmp(arg, "-print-file-name=", 17) == 0) {
      /* none of the files asked for this way is ours, as told by the name */
      puts(arg + 17);
      return 0;
    } else if (strcmp(arg, "-fno-pie") == 0 || strcmp(arg, "-fno-PIE") == 0
               || strcmp(arg, "-fno-pic") == 0 || strcmp(arg, "-fno-PIC") == 0
               || strcmp(arg, "-fpie") == 0 || strcmp(arg, "-fPIE") == 0
               || strcmp(arg, "-fpic") == 0 || strcmp(arg, "-fPIC") == 0) {
      picflag = arg;
    } else if (strcmp(arg, "-ftrivial-auto-var-init=zero") == 0) {
      arrayaddptr(&stages[COMPILE].cmd, arg);
    } else if (strcmp(arg, "-fvisibility=hidden") == 0 || strcmp(arg, "-fvisibility=default") == 0) {
      /* the compiler decides what is hidden, so the flag goes to it and to nothing else */
      arrayaddptr(&stages[COMPILE].cmd, arg);
    } else if (strcmp(arg, "-fstack-protector") == 0
               || strcmp(arg, "-fstack-protector-strong") == 0) {
      guard = true;
    } else if (strcmp(arg, "-fno-stack-protector") == 0) {
      guard = false;
    } else if (strcmp(arg, "-mstack-protector-guard=tls") == 0) {
    } else if (strncmp(arg, "-mstack-protector-guard-reg=", 28) == 0) {
      guardreg = arg + 28;
    } else if (strncmp(arg, "-mstack-protector-guard-symbol=", 31) == 0) {
      guardsym = arg + 31;
    } else if (strncmp(arg, "-mstack-protector-guard-offset=", 31) == 0) {
      guardoff = arg + 31;
    } else if (strcmp(arg, "-mno-sse") == 0) {
      nofp = true;
    } else if ((macros = x86feature(arg))) {
      featureflag = arg;
      /* asking for any of sse takes -mno-sse back */
      if (hasprefix(*macros, "__SSE"))
        nofp = false;
      for (; *macros; ++macros)
        arrayaddptr(&features, (char *)*macros);
    } else if (strcmp(arg, "-mhard-float") == 0) {
      nofp = false;
    } else if ((machine = machineflag(arg))) {
      arrayaddptr(&stages[CODEGEN].cmd, "-m");
      arrayaddptr(&stages[CODEGEN].cmd, (char *)machine);
    } else if (strcmp(arg, "-fms-extensions") == 0) {
      arrayaddptr(&stages[COMPILE].cmd, arg);
    } else if (strncmp(arg, "-std=", 5) == 0 || strcmp(arg, "-ansi") == 0 || strcmp(arg, "-pedantic") == 0
               || strcmp(arg, "-Wpedantic") == 0 || strcmp(arg, "-pedantic-errors") == 0) {
      /* the language asked for is read by both, and a preprocessed file only by the compiler */
      arrayaddptr(&stages[PREPROCESS].cmd, arg);
      arrayaddptr(&stages[COMPILE].cmd, arg);
    } else if (strcmp(arg, "-ffunction-sections") == 0 || strcmp(arg, "-fno-function-sections") == 0
               || strcmp(arg, "-fdata-sections") == 0 || strcmp(arg, "-fno-data-sections") == 0) {
      arrayaddptr(&stages[COMPILE].cmd, arg);
    } else if (strcmp(arg, "-ffp-contract=off") == 0 || strcmp(arg, "-ffp-contract=on") == 0
               || strcmp(arg, "-ffp-contract=fast") == 0 || strcmp(arg, "-ffp-contract=fast-honor-pragmas") == 0) {
      /* no multiply and add are contracted here, which every one of these allows */
    } else if (strcmp(arg, "-pthread") == 0) {
      flags.pthread = true;
    } else if (strcmp(arg, "--version") == 0) {
      puts("cc (aruu)");
      return 0;
    } else if (strcmp(arg, "-dumpmachine") == 0) {
      dumpmachine = true;
    } else {
      if (arg[2] != '\0' && strchr("cESsv", arg[1]))
        usage(NULL);
      switch (arg[1]) {
        case 'C':
          /* comments are not kept, which linker scripts do not mind */
          break;
        case 'c':
          if (last > ASSEMBLE)
            last = ASSEMBLE;
          break;
        case 'D':
          arrayaddptr(&stages[PREPROCESS].cmd, "-D");
          arrayaddptr(&stages[PREPROCESS].cmd, nextarg(&argv));
          break;
        case 'E':
          if (last > PREPROCESS)
            last = PREPROCESS;
          break;
        case 'g':
          break;
        case 'I':
          arrayaddptr(&stages[PREPROCESS].cmd, "-I");
          arrayaddptr(&stages[PREPROCESS].cmd, nextarg(&argv));
          break;
        case 'L':
          arrayaddptr(&stages[LINK].cmd, "-L");
          arrayaddptr(&stages[LINK].cmd, nextarg(&argv));
          break;
        case 'l':
          input           = arrayadd(&inputs, sizeof(*input));
          input->name     = nextarg(&argv);
          input->lib      = true;
          input->option   = false;
          input->filetype = OBJ;
          input->stages   = 1 << LINK;
          break;
        case 'O':
          break;
        case 'o':
          output = nextarg(&argv);
          break;
        case 'P':
          arrayaddptr(&stages[PREPROCESS].cmd, "-P");
          break;
        case 'S':
          if (last > CODEGEN)
            last = CODEGEN;
          break;
        case 's':
          arrayaddptr(&stages[LINK].cmd, "-s");
          break;
        case 'U':
          arrayaddptr(&stages[PREPROCESS].cmd, "-U");
          arrayaddptr(&stages[PREPROCESS].cmd, nextarg(&argv));
          break;
        case 'v':
          flags.verbose = true;
          break;
        case 'W':
          if (arg[2] && arg[3] == ',') {
            switch (arg[2]) {
              case 'p':
                cmd = &stages[PREPROCESS].cmd;
                break;
              case 'a':
                cmd = &stages[ASSEMBLE].cmd;
                break;
              case 'l':
                cmd = NULL;
                break;
              default:
                usage(NULL);
            }
            for (arg += 4; arg; arg = end ? end + 1 : NULL) {
              end = strchr(arg, ',');
              if (end)
                *end = '\0';
              if (cmd) {
                arrayaddptr(cmd, arg);
                continue;
              }
              input  = arrayadd(&inputs, sizeof(*input));
              *input = (struct input){
                  .name = arg, .filetype = OBJ, .stages = 1 << LINK, .option = true
              };
            }
          }
          break;
        case 'x':
          arg = nextarg(&argv);
          if (strcmp(arg, "none") == 0)
            filetype = NONE;
          else if (strcmp(arg, "c") == 0)
            filetype = C;
          else if (strcmp(arg, "c-header") == 0)
            filetype = CHDR;
          else if (strcmp(arg, "cpp-output") == 0)
            filetype = CPPOUT;
          else if (strcmp(arg, "qbe") == 0)
            filetype = QBE;
          else if (strcmp(arg, "assembler") == 0)
            filetype = ASM;
          else if (strcmp(arg, "assembler-with-cpp") == 0)
            filetype = ASMPP;
          else
            usage("unknown language '%s'", arg);
          break;
        default:
          usage("unknown option '%s'", arg);
      }
    }
  }

  if (dumpmachine) {
    /* build scripts ask what -m32 makes, so it is named */
    if (narrow && (hasprefix(target, "x86_64-") || hasprefix(target, "amd64-")))
      printf("i386%s\n", strchr(target, '-'));
    else
      puts(target);
    return 0;
  }
  if (picflag) {
    arrayaddptr(&stages[PREPROCESS].cmd, (char *)picflag);
    arrayaddptr(&stages[COMPILE].cmd, (char *)picflag);
  }
  /* -m32 and -m16 are of the 32 bit x86 whatever the target is, and -m16
   * runs its code in the real mode */
  if (narrow) {
    if (strcmp(arch, "x86_64-sysv") != 0 && strcmp(arch, "i386") != 0)
      usage("%s: only an x86 has it", narrow);
    arch    = "i386";
    qbearch = "i386_sysv";
  }
  arrayaddptr(&stages[PREPROCESS].cmd, "-t");
  arrayaddptr(&stages[PREPROCESS].cmd, arch);
  arrayaddptr(&stages[COMPILE].cmd, "-t");
  arrayaddptr(&stages[COMPILE].cmd, arch);
  arrayaddptr(&stages[CODEGEN].cmd, "-t");
  arrayaddptr(&stages[CODEGEN].cmd, qbearch);
  if (strcmp(arch, "i386") == 0) {
    arrayaddptr(&stages[ASSEMBLE].cmd, "--32");
    if (narrow && strcmp(narrow, "-m16") == 0)
      arrayaddptr(&stages[ASSEMBLE].cmd, "--code16gcc");
    arrayaddptr(&stages[LINK].cmd, "-m");
    arrayaddptr(&stages[LINK].cmd, "elf_i386");
    if (regparm) {
      /* the compiler tells by it whether two function types agree */
      arrayaddptr(&stages[COMPILE].cmd, regflag);
      arrayaddptr(&stages[CODEGEN].cmd, "-m");
      arrayaddptr(&stages[CODEGEN].cmd, (char *)regparm);
    }
    if (regstruct) {
      arrayaddptr(&stages[CODEGEN].cmd, "-m");
      arrayaddptr(&stages[CODEGEN].cmd, (char *)regstruct);
    }
    /* x86_64 code is relative to where it runs as it is written */
    if (picflag && picflag[2] != 'n') {
      arrayaddptr(&stages[CODEGEN].cmd, "-m");
      arrayaddptr(&stages[CODEGEN].cmd, "pic");
    }
  }
  /* what -fpic makes may go in a shared object, where the loader says where a
   * thread local is. -fpie makes a program, which knows */
  if (picflag && (picflag[4] == 'c' || picflag[4] == 'C') && picflag[2] != 'n'
      && (strcmp(qbearch, "i386_sysv") == 0 || strcmp(qbearch, "amd64_sysv") == 0)) {
    arrayaddptr(&stages[CODEGEN].cmd, "-m");
    arrayaddptr(&stages[CODEGEN].cmd, "shared");
  }
  /* qbe then leaves what rounds for the program to run */
  if (rounding) {
    arrayaddptr(&stages[CODEGEN].cmd, "-m");
    arrayaddptr(&stages[CODEGEN].cmd, "rounding");
  }
  if (nofp) {
    arrayaddptr(&stages[CODEGEN].cmd, "-m");
    arrayaddptr(&stages[CODEGEN].cmd, "nofp");
  }
  if (guard) {
    arrayaddptr(&stages[CODEGEN].cmd, "-m");
    arrayaddptr(&stages[CODEGEN].cmd, guardflag(qbearch, guardreg, guardsym, guardoff));
  }
  if (strcmp(arch, "i386") == 0) {
    libc.includes   = WORDS(sysincdirs32);
    libc.linkdirs   = WORDS(linkdirs32);
    libc.startfiles = WORDS(startfiles32);
    libc.deflibs    = WORDS(deflibs32);
    libc.endfiles   = WORDS(endfiles32);
    libc.loader     = loader32;
    libc.found      = HAVE_LIBC32;
    runtime         = resolvepath(self, "i386/libccrt.a", "../lib/i386/libccrt.a");
  } else {
    libc.includes   = WORDS(sysincdirs);
    libc.linkdirs   = WORDS(linkdirs);
    libc.startfiles = WORDS(startfiles);
    libc.deflibs    = WORDS(deflibs);
    libc.endfiles   = WORDS(endfiles);
    libc.loader     = loader;
    libc.found      = true;
    runtime         = resolvepath(self, "libccrt.a", "../lib/libccrt.a");
  }
  for (i = 0; !nostdinc && !nostdlibinc && i < libc.includes.size / sizeof(char *); ++i) {
    arrayaddptr(&stages[PREPROCESS].cmd, "-internal-isystem");
    arrayaddptr(&stages[PREPROCESS].cmd, strdup(((const char *const *)libc.includes.word)[i]));
  }
  if (deps.also) {
    /* the dependency file and its target follow the output that was asked for */
    files = 0;
    arrayforeach(&inputs, input) files += !input->option;
    name = files == 1 && output ? output : NULL;
    arrayaddptr(&stages[PREPROCESS].cmd, deps.also);
    if (!deps.file && name) {
      arrayaddptr(&stages[PREPROCESS].cmd, "-MF");
      arrayaddptr(&stages[PREPROCESS].cmd, withext(name, "d"));
    }
    if (!deps.target && name && last != LINK) {
      arrayaddptr(&stages[PREPROCESS].cmd, "-MQ");
      arrayaddptr(&stages[PREPROCESS].cmd, name);
    }
  }
  if (featureflag || nofp) {
    bool x86 = strcmp(arch, "x86_64-sysv") == 0 || strcmp(arch, "i386") == 0;

    if (featureflag && !x86)
      usage("%s: only an x86 has it", featureflag);
    if (nofp && x86) {
      static const char *const gone[] = {"__SSE__", "__SSE2__", "__SSE_MATH__", "__SSE2_MATH__"};

      for (i = 0; i < countof(gone); ++i) {
        arrayaddptr(&stages[PREPROCESS].cmd, "-U");
        arrayaddptr(&stages[PREPROCESS].cmd, (char *)gone[i]);
      }
    }
    for (i = 0; i < features.len / sizeof(char *); ++i) {
      char *feature = ((char **)features.val)[i];

      /* every __SSE and __SSSE3__ goes with -mno-sse */
      if (nofp && hasprefix(feature, "__SS"))
        continue;
      arrayaddptr(&stages[PREPROCESS].cmd, "-D");
      arrayaddptr(&stages[PREPROCESS].cmd, feature);
    }
  }
  /* everything after the name of the preprocessor */
  arrayaddbuf(
      &ppargs,
      (char **)stages[PREPROCESS].cmd.val + 1,
      stages[PREPROCESS].cmd.len - sizeof(char *)
  );
  for (i = 0; i < countof(stages); ++i)
    stages[i].cmdbase = stages[i].cmd.len;
  files = 0;
  arrayforeach(&inputs, input) files += !input->option;
  if (files == 0)
    usage(NULL);
  if (output) {
    if (strcmp(output, "-") == 0) {
      if (last >= ASSEMBLE)
        usage("cannot write object to stdout");
    } else if (last != LINK && files > 1) {
      usage(
          "cannot specify -o with multiple input files "
          "without linking"
      );
    }
  }
  /* checking is compiling with the output thrown away */
  if (syntaxonly) {
    last   = COMPILE;
    output = "/dev/null";
  }
  arrayforeach(&inputs, input)
  {
    if (input->filetype == NONE && !input->lib && !input->option) {
      if (last != PREPROCESS)
        usage(
            "reading from standard input requires "
            "-x"
        );
      input->filetype = C;
      input->stages   = 1 << PREPROCESS;
    }
    /* cc1 preprocesses what it compiles */
    if (input->filetype == C && last > PREPROCESS)
      input->stages &= ~(1 << PREPROCESS);
    if (!(input->stages & 1 << last))
      continue;
    input->stages &= (1 << (last + 1)) - 1;
    buildobj(input, output);
  }
  if (last == LINK) {
    if (!output)
      output = "a.out";
    buildexe(inputs.val, inputs.len / sizeof(*input), output);
  }
  return 0;
}
