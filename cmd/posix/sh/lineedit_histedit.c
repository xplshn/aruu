/* -
 * spdx-license-identifier: bsd-3-clause
 *
 * copyright (c) 1993
 * the regents of the university of california. all rights reserved
 *
 * this code is derived from software contributed to berkeley by
 * kenneth almquist
 *
 * redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. redistributions of source code must retain the above copyright
 * notice, this list of conditions and the following disclaimer
 * 2. redistributions in binary form must reproduce the above copyright
 * notice, this list of conditions and the following disclaimer in the
 * documentation and/or other materials provided with the distribution
 * 3. neither the name of the university nor the names of its contributors
 * may be used to promote products derived from this software
 * without specific prior written permission
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR a PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE
 */

#include "../../../shared/aruu_paths.h"
#include "alias.h"
#include "builtins.h"
#include "error.h"
#include "eval.h"
#include "exec.h"
#include "lineedit.h"
#include "main.h"
#include "memalloc.h"
#include "mystring.h"
#include "options.h"
#include "output.h"
#include "parser.h"
#include "redline.h"
#include "shell.h"
#include "util.h"
#include "var.h"

#include <sys/stat.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAXHISTLOOPS 4
#define DEFEDITOR    "ed"
#define HISTSIZE     128
// what a word is completed against is made in these, and a longer one is not completed
#define NAMEROOM PATH_MAX

int sh_history_enabled = 0;

static char *fc_replace(const char *, char *, char *);
static int   not_fcnumber(const char *);
static int   str_to_event(const char *, int);

// the history file, a command a line: time, shell pid, directory and the command, tabs between.
// NULL for none
static const char *
get_histfile(void)
{
  static char path[PATH_MAX];
  const char *histfile, *home;

  if (!strcmp(histsizeval(), "0"))
    return (NULL);
  if (!(histfile = lookupvar("HISTFILE"))) {
    if (!(home = lookupvar("HOME")))
      return (NULL);
    snprintf(path, sizeof(path), "%s/.sh_history", home);
    histfile = path;
  }
  return (*histfile ? histfile : NULL);
}

static void
remember(const char *line)
{
  if (redlineHistoryAdd(line) < 0)
    outfmt(out2, "sh: history: %s\n", strerror(errno));
}

// remembered, and appended at once in one write: nothing is lost with a shell that is killed, and
// shells running at the same time each add their lines
void
histrecord(const char *line)
{
  const char *histfile, *pwd;
  char        when[32];
  struct tm   tm;
  time_t      now = time(NULL);
  int         fd;

  remember(line);
  if (!(histfile = get_histfile()))
    return;
  pwd = lookupvar("PWD");
  if (!localtime_r(&now, &tm) || !strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S%z", &tm))
    strlcpy(when, "?", sizeof(when));
  fd = open(histfile, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0 || dprintf(fd, "%s\t%d\t%s\t%s\n", when, rootpid, pwd ? pwd : "?", line) < 0) {
    static int said;

    if (!said++)
      outfmt(out2, "sh: history is not saved to %s: %s\n", histfile, strerror(errno));
  }
  if (fd >= 0)
    close(fd);
}

void
histload(void)
{
  const char *histfile;
  char       *line = NULL;
  size_t      cap  = 0;
  FILE       *fp;

  if (!(histfile = get_histfile()) || !(fp = fopen(histfile, "r")))
    return;
  INTOFF;
  while (getline(&line, &cap, fp) > 0) {
    char *cmd = line;
    int   i;

    line[strcspn(line, "\r\n")] = '\0';
    // past time, pid and directory
    for (i = 0; i < 3 && cmd; i++)
      if ((cmd = strchr(cmd, '\t')))
        cmd++;
    if (cmd)
      remember(cmd);
  }
  free(line);
  fclose(fp);
  INTON;
}

// whether name starts with the len bytes of prefix
static int
starts(const char *name, const char *prefix, size_t len)
{
  return strncmp(name, prefix, len) == 0;
}

static void
add(struct redlineCompletions *lc, const char *fmt, const char *name)
{
  char word[NAMEROOM];

  if (snprintf(word, sizeof(word), fmt, name) < (int)sizeof(word))
    redlineAddCompletion(lc, word);
}

static void
complete_tildes(const char *word, struct redlineCompletions *lc)
{
  struct passwd *pw;
  size_t         len = strlen(word + 1);

  setpwent();
  while ((pw = getpwent()) != NULL)
    if (starts(pw->pw_name, word + 1, len))
      add(lc, "~%s/", pw->pw_name);
  endpwent();
}

struct varmatch {
  const char                *prefix;
  size_t                     len;
  const char                *fmt;
  struct redlineCompletions *lc;
};

static void
matchvar(const char *text, void *arg)
{
  struct varmatch *m = arg;
  char             name[NAMEROOM];
  size_t           len = strcspn(text, "=");

  if (len < sizeof(name) && starts(text, m->prefix, m->len)) {
    memcpy(name, text, len);
    name[len] = '\0';
    add(m->lc, m->fmt, name);
  }
}

static void
complete_variables(const char *word, int braced, struct redlineCompletions *lc)
{
  struct varmatch m = {word, strlen(word), braced ? "%s}" : "%s", lc};

  eachvar(matchvar, &m);
}

// a name being built for the filesystem, or for the line
struct path {
  char   s[PATH_MAX];
  size_t len;
};

// add a component, after a slash if one is needed, with what the shell would read into quoted when
// asked
static int
push(struct path *p, const char *name, int quote)
{
  if (p->len && p->s[p->len - 1] != '/') {
    if (p->len + 1 >= sizeof(p->s))
      return -1;
    p->s[p->len++] = '/';
  }
  for (; *name; name++) {
    if (p->len + 2 >= sizeof(p->s))
      return -1;
    if (quote && strchr(" \t\n\"'\\$&|;<>()*?[]!{}`#", *name))
      p->s[p->len++] = '\\';
    p->s[p->len++] = *name;
  }
  p->s[p->len] = '\0';
  return 0;
}

// the files whose components each start with those of pattern: u/l/b finds usr/local/bin
static void
complete_path(
    const char                *pattern,
    struct path               *fs,
    struct path               *shown,
    int                        is_cmd,
    struct redlineCompletions *lc
)
{
  size_t         len   = strcspn(pattern, "/");
  const char    *rest  = pattern[len] ? pattern + len + strspn(pattern + len, "/") : NULL;
  size_t         fslen = fs->len, shownlen = shown->len;
  struct dirent *de;
  struct stat    st;
  DIR           *dir;

  // . and .. are taken as they are
  if (rest && len && len <= 2 && strspn(pattern, ".") == len) {
    const char *dots = len == 1 ? "." : "..";

    if (!push(fs, dots, 0) && !push(shown, dots, 0))
      complete_path(rest, fs, shown, is_cmd, lc);
    fs->s[fs->len = fslen]          = '\0';
    shown->s[shown->len = shownlen] = '\0';
    return;
  }
  if (!(dir = opendir(fs->len ? fs->s : ".")))
    return;
  while ((de = readdir(dir)) != NULL) {
    const char *name = de->d_name;

    if (!starts(name, pattern, len) || !strcmp(name, ".") || !strcmp(name, ".."))
      continue;
    if (name[0] == '.' && (!len || pattern[0] != '.'))
      continue;
    if (!push(fs, name, 0) && !push(shown, name, 1) && !stat(fs->s, &st)) {
      if (rest) {
        if (S_ISDIR(st.st_mode))
          complete_path(rest, fs, shown, is_cmd, lc);
      } else if (S_ISDIR(st.st_mode)) {
        add(lc, "%s/", shown->s);
      } else if (!is_cmd || !access(fs->s, X_OK)) {
        add(lc, "%s ", shown->s);
      }
    }
    fs->s[fs->len = fslen]          = '\0';
    shown->s[shown->len = shownlen] = '\0';
  }
  closedir(dir);
}

static void
complete_files(char *word, int is_cmd, struct redlineCompletions *lc)
{
  struct path    fs = {"", 0}, shown = {"", 0};
  struct passwd *pw;
  const char    *pattern = word, *home = NULL;
  char          *p, *q, *slash;

  // what is quoted with a backslash stands for itself
  for (p = q = word; *p; p++) {
    if (*p == '\\' && p[1])
      p++;
    *q++ = *p;
  }
  *q = '\0';
  if (word[0] == '~' && (slash = strchr(word, '/'))) {
    *slash = '\0';
    if (!word[1])
      home = lookupvar("HOME");
    else if ((pw = getpwnam(word + 1)))
      home = pw->pw_dir;
    if (!home || strlen(home) >= sizeof(fs.s) || push(&shown, word, 0))
      return;
    fs.len = strlcpy(fs.s, home, sizeof(fs.s));
    push(&shown, "", 0);
    pattern = slash + 1 + strspn(slash + 1, "/");
  } else if (word[0] == '/') {
    fs.len = shown.len = 1;
    fs.s[0] = shown.s[0] = '/';
    pattern              = word + strspn(word, "/");
  }
  complete_path(pattern, &fs, &shown, is_cmd, lc);
}

// aliases, builtins, functions and what PATH has
static void
complete_commands(const char *word, struct redlineCompletions *lc)
{
  const unsigned char *bp  = builtincmd;
  const struct alias  *ap  = NULL;
  const void          *a   = NULL;
  size_t               len = strlen(word);
  const char          *path, *colon;
  struct cmdentry      e;
  struct dirent       *de;
  struct stat          st;
  DIR                 *dir;

  while ((ap = iteralias(ap)) != NULL)
    if (starts(ap->name, word, len))
      add(lc, "%s ", ap->name);
  for (; *bp; bp += 2 + bp[0]) {
    char name[256];

    memcpy(name, bp + 2, bp[0]);
    name[bp[0]] = '\0';
    if (starts(name, word, len))
      add(lc, "%s ", name);
  }
  while ((a = itercmd(a, &e)) != NULL)
    if (e.cmdtype == CMDFUNCTION && starts(e.cmdname, word, len))
      add(lc, "%s ", e.cmdname);
  for (path = pathval(); path; path = colon ? colon + 1 : NULL) {
    struct path name = {".", 1};

    colon = strchr(path, ':');
    if (colon != path && *path) {
      int dirlen = colon ? (int)(colon - path) : (int)strlen(path);

      if (dirlen >= (int)sizeof(name.s))
        continue;
      memcpy(name.s, path, dirlen);
      name.s[dirlen] = '\0';
    }
    if (!(dir = opendir(name.s)))
      continue;
    while ((de = readdir(dir)) != NULL)
      if (starts(de->d_name, word, len) && !fstatat(dirfd(dir), de->d_name, &st, 0)
          && S_ISREG(st.st_mode) && (st.st_mode & 0111))
        add(lc, "%s ", de->d_name);
    closedir(dir);
  }
}

// where the word the cursor is at the end of begins
static size_t
word_start(const char *line, size_t pos)
{
  size_t start = pos;

  while (start) {
    size_t slashes = 0;

    if (strchr(" \t\n\"'`@$><=;|&{(", line[start - 1])) {
      while (slashes + 1 < start && line[start - 2 - slashes] == '\\')
        slashes++;
      if (!(slashes & 1))
        break;
    }
    start--;
  }
  return start;
}

// the completer of redline
static size_t
complete(const char *line, size_t pos, struct redlineCompletions *lc)
{
  size_t start = word_start(line, pos), before = start;
  char   word[NAMEROOM];
  int    braced, is_cmd;

  if (pos - start >= sizeof(word))
    return pos;
  memcpy(word, line + start, pos - start);
  word[pos - start] = '\0';
  braced            = start > 1 && line[start - 1] == '{' && line[start - 2] == '$';
  while (before && (line[before - 1] == ' ' || line[before - 1] == '\t'))
    before--;
  is_cmd = !before || strchr(";&|({`\n", line[before - 1]) != NULL;

  if (braced || (start && line[start - 1] == '$'))
    complete_variables(word, braced, lc);
  else if (word[0] == '~' && !strchr(word, '/'))
    complete_tildes(word, lc);
  else if (is_cmd && !strchr(word, '/') && word[0] != '.')
    complete_commands(word, lc);
  else
    complete_files(word, is_cmd, lc);
  return start;
}

static int
interrupted(void)
{
  return int_pending();
}

void
histedit(void)
{
  sh_history_enabled = (iflag && (Eflag || Vflag));
  if (sh_history_enabled) {
    redlineSetCompleter(complete);
    redlineSetInterrupt(interrupted);
  }
}

void
sethistsize(const char *hs)
{
  if (redlineHistorySetMaxLen(hs != NULL && is_number(hs) ? atoi(hs) : HISTSIZE) < 0)
    outfmt(out2, "sh: history: %s\n", strerror(errno));
}

int
editable(void)
{
  return redlineUsable();
}

const char *
editline(const char *prompt)
{
  const char *line;
  int         e;

  INTOFF;
  line = redline(prompt);
  e    = errno;
  INTON; // an interrupt is raised here, and what catches it ends the line
  if (!line && e == EINTR)
    out2fmt_flush("\n");
  if (!line && e && e != EINTR)
    outfmt(out2, "sh: line editor: %s\n", strerror(e));
  errno = e;
  return line;
}

int
histcmd(int argc, char **argv __unused)
{
  const char    *editor = NULL;
  int            lflg = 0, nflg = 0, rflg = 0, sflg = 0;
  int            i;
  const char    *firststr, *laststr;
  int            first, last;
  char          *pat = NULL, *repl = NULL;
  static int     active = 0;
  struct jmploc  jmploc;
  struct jmploc *savehandler;
  char           editfilestr[PATH_MAX];
  char *volatile editfile;
  FILE *efp = NULL;
  int   dir;

  if (redlineHistoryLen() == 0)
    error("history not active");

  if (argc == 1)
    error("missing history argument");

  while (not_fcnumber(*argptr))
    do {
      switch (nextopt("e:lnrs")) {
        case 'e':
          editor = shoptarg;
          break;
        case 'l':
          lflg = 1;
          break;
        case 'n':
          nflg = 1;
          break;
        case 'r':
          rflg = 1;
          break;
        case 's':
          sflg = 1;
          break;
        case '\0':
          goto operands;
      }
    } while (nextopt_optptr != NULL);
operands:
  savehandler = handler;
  if (lflg == 0 || editor || sflg) {
    lflg     = 0;
    editfile = NULL;
    if (setjmp(jmploc.loc)) {
      active = 0;
      if (editfile)
        unlink(editfile);
      handler = savehandler;
      longjmp(handler->loc, 1);
    }
    handler = &jmploc;
    if (++active > MAXHISTLOOPS) {
      active = 0;
      error("called recursively too many times");
    }
    if (sflg == 0) {
      if (editor == NULL && (editor = bltinlookup("FCEDIT", 1)) == NULL
          && (editor = bltinlookup("EDITOR", 1)) == NULL)
        editor = DEFEDITOR;
      if (editor[0] == '-' && editor[1] == '\0') {
        sflg   = 1;
        editor = NULL;
      }
    }
  }

  if (lflg == 0 && *argptr != NULL && ((repl = strchr(*argptr, '=')) != NULL)) {
    pat     = *argptr;
    *repl++ = '\0';
    argptr++;
  }

  if (*argptr == NULL) {
    firststr = lflg ? "-16" : "-1";
    laststr  = "-1";
  } else if (argptr[1] == NULL) {
    firststr = argptr[0];
    laststr  = lflg ? "-1" : argptr[0];
  } else if (argptr[2] == NULL) {
    firststr = argptr[0];
    laststr  = argptr[1];
  } else {
    error("too many arguments");
  }

  first = str_to_event(firststr, 0);
  last  = str_to_event(laststr, 1);

  if (rflg) {
    i     = last;
    last  = first;
    first = i;
  }

  if (editor) {
    int fd;
    INTOFF;
    sprintf(editfilestr, "%s/_shXXXXXX", ARUU_PATH_TMP);
    if ((fd = mkstemp(editfilestr)) < 0)
      error("can't create temporary file %s", editfile);
    editfile = editfilestr;
    if ((efp = fdopen(fd, "w")) == NULL) {
      close(fd);
      error("Out of space");
    }
  }

  dir = (first <= last) ? 1 : -1;
  for (i = first;; i += dir) {
    if (i < 1 || i > redlineHistoryLen())
      continue;
    const char *hstr = redlineHistoryGet(i - 1);
    if (lflg) {
      if (!nflg)
        out1fmt("%5d ", i);
      out1fmt("%s\n", hstr);
    } else {
      const char *s = pat ? fc_replace(hstr, pat, repl) : hstr;
      if (sflg) {
        // what runs adds to the history, which may reuse the room of this line
        s = stsavestr(s);
        out2fmt_flush("%s\n", s);
        evalstring(s, 0);
        histrecord(s);
      } else {
        fprintf(efp, "%s\n", s);
      }
    }
    if (i == last)
      break;
  }

  if (editor) {
    char *editcmd;

    fclose(efp);
    INTON;
    editcmd = stalloc(strlen(editor) + strlen(editfile) + 2);
    sprintf(editcmd, "%s %s", editor, editfile);
    evalstring(editcmd, 0);
    readcmdfile(editfile, 0);
    unlink(editfile);
  }

  if (lflg == 0 && active > 0)
    --active;
  handler = savehandler;
  return 0;
}

static char *
fc_replace(const char *s, char *p, char *r)
{
  char *dest;
  int   plen = strlen(p);

  STARTSTACKSTR(dest);
  while (*s) {
    if (*s == *p && strncmp(s, p, plen) == 0) {
      STPUTS(r, dest);
      s += plen;
      *p = '\0';
    } else
      STPUTC(*s++, dest);
  }
  STPUTC('\0', dest);
  dest = grabstackstr(dest);

  return (dest);
}

static int
not_fcnumber(const char *s)
{
  if (s == NULL)
    return (0);
  if (*s == '-')
    s++;
  return (!is_number(s));
}

static int
str_to_event(const char *str, int last_fallback)
{
  int         relative = 0;
  int         i;
  const char *s = str;

  if (s == NULL) {
    return last_fallback ? redlineHistoryLen()
                         : (redlineHistoryLen() > 16 ? redlineHistoryLen() - 15 : 1);
  }

  switch (*s) {
    case '-':
      relative = 1;
      s++;
      break;
    case '+':
      s++;
      break;
  }

  if (is_number(s)) {
    i = atoi(s);
    if (relative) {
      return redlineHistoryLen() - i;
    }
    return i;
  }

  for (i = redlineHistoryLen() - 1; i >= 0; i--) {
    if (strncmp(redlineHistoryGet(i), str, strlen(str)) == 0) {
      return i + 1;
    }
  }
  error("history pattern not found: %s", str);
  return 0;
}
