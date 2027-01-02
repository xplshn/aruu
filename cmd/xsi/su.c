/* see LICENSE file for copyright and license details */
#include "source.h"

#include "passwd.h"
#include "util.h"
#include "wexec.h"

#include <grp.h>
#include <limits.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "aruu_paths.h"

static void
usage(void)
{
  eprintf("usage: %s [-l] [-s shell] [-c command] [name]\n", argv0);
}

/* reads one line with echo off into a reusable static buffer */
// ?man su: become another user
// ?man arguments: [-l] [-s shell] [-c command] [name [arg ...]]
// ?man Authenticate as name (default: root) and start a shell as them
// ?man with -l, also chdir to their home directory and run a login shell,
// ?man same as login would. With -c, the shell runs command and ends.
// ?man Args after name go to the shell as they are, so su name -c cmd
// ?man runs cmd as on the BSDs and util-linux.
int
main(int argc, char *argv[])
{
  struct passwd *pw;
  char           shellbuf[PATH_MAX];
  char          *name, *pass, *base;
  char         **shargv;
  char          *shell = NULL, *command = NULL;
  int            i, n, lflag = 0;
  uid_t          uid;

  ARGBEGIN
  {
    // ?man -l: Start a login shell, chdir home like login does.
    case 'l':
      lflag = 1;
      break;
    // ?man -s: Shell run shell, not the one in the password database.
    case 's':
      shell = EARGF(usage());
      break;
    // ?man -c: Command have the shell run command, and end.
    case 'c':
      command = EARGF(usage());
      break;
    default:
      usage();
  }
  ARGEND

  name = argc > 0 ? argv[0] : "root";
  pw   = getpwnam(name);
  if (!pw)
    eprintf("su: unknown user: %s\n", name);

  uid = getuid();
  if (uid != 0) {
    pass = pw_read("Password: ");
    if (!pass || pw_check(pw, pass) != 1)
      eprintf("su: incorrect password\n");
  }

  if (initgroups(pw->pw_name, pw->pw_gid) < 0)
    weprintf("initgroups:");
  if (setgid(pw->pw_gid) < 0)
    eprintf("setgid:");
  if (setuid(pw->pw_uid) < 0)
    eprintf("setuid:");

  strlcpy(
      shellbuf,
      shell             ? shell
      : pw->pw_shell[0] ? pw->pw_shell
                        : ARUU_PATH_BSHELL,
      sizeof(shellbuf)
  );

  if (lflag) {
    if (chdir(pw->pw_dir) < 0)
      weprintf("chdir %s:", pw->pw_dir);
    setenv("HOME", pw->pw_dir, 1);
  }
  setenv("USER", pw->pw_name, 1);
  setenv("LOGNAME", pw->pw_name, 1);
  setenv("SHELL", shellbuf, 1);

  base = strrchr(shellbuf, '/');
  base = base ? base + 1 : shellbuf;

  shargv = emalloc((size_t)(argc + 4) * sizeof *shargv);
  if (lflag) {
    shargv[0]    = emalloc(strlen(base) + 2);
    shargv[0][0] = '-';
    strcpy(shargv[0] + 1, base);
  } else {
    shargv[0] = estrdup(base);
  }
  n = 1;
  if (command) {
    shargv[n++] = "-c";
    shargv[n++] = command;
  }
  // a -c after the name is the shell's own, the way scripts written for
  // other systems call su
  for (i = 1; i < argc; i++)
    shargv[n++] = argv[i];
  shargv[n] = NULL;

  wexecv_self(shellbuf, shargv);
  return 1;
}
