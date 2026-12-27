/* copyright (c) 1985 ceriel J.H. jacobs */

#include "main.h"
#include "commands.h"
#include "display.h"
#include "in_all.h"
#include "options.h"
#include "output.h"
#include "process.h"
#include "prompt.h"
#include "aruu_paths.h"
#include "term.h"
#include "wexec.h"

int   nopipe;
char *progname;
int   interrupt;
int   no_tty;

static int  initialize(int x);
static void sigquit(int signo);
#ifdef SIGTSTP
static void suspsig(int signo);
#endif

// ?man yap: display a file one screen at a time
// ?man synopsis: [-c] [-u] [-n] [-q] [+command] [file ...]
// ?man On a terminal yap shows each file one screen at a time. The status line names the file, the lines shown and the place in the file.
// ?man When the output is not a terminal, yap runs cat and the files are copied unchanged.
// ?man Space moves forward a page. q quits. w shows the name of the file and the place in it.
// ?man A number after the dash, as in -10, sets the lines per page. The page is at least 5 lines, and a short terminal shows fewer.
// ?man The environment variable YAPKEYS holds a key map that replaces the default one. YAPKEYS=qui=x makes x quit, and q no longer does.
// ?man An unknown option is reported on stderr with the usage line, and yap exits with status 1.
int
main(int argc, char **argv)
{
  char **av;

  (void)setlocale(LC_CTYPE, "");
  if (!isatty(1)) {
    no_tty = 1;
  }
  argv[argc] = 0;
  progname   = argv[0];
  if ((av = readoptions(argv)) == (char **)0 || initialize(*av ? 1 : 0)) {
    if (no_tty) {
      close(1);
      (void)dup(2);
    }
    putline("Usage: ");
    putline(argv[0]);
    putline(" [-c] [-u] [-n] [-q] [-number] [+command] [file ... ]\n");
    flush();
    exit(1);
  }
  if (no_tty) {
    *--av = "cat";
    wexecve_self(ARUU_PATH_BIN "/cat", av, (char *const[]){NULL});
  } else
    processfiles(argc - (av - argv), av);
  (void)quit();
  /* NOTREACHED */
}

/*
 * open temporary file for reading and writing
 * panic if it fails
 */

/*
 * collect initializing stuff here
 */

static int
initialize(int x)
{
  if (!(nopipe = x)) {
    /*
     * reading from pipe
     */
    if (isatty(0)) {
      return 1;
    }
    stdf = dup(0); /* duplicate file descriptor of input */
    if (no_tty)
      return 0;
    /*
     * make sure standard input is from the terminal
     */
    (void)close(0);
    if (open(ARUU_PATH_DEVTTY, O_RDONLY, 0) != 0) {
      putline("Couldn't open terminal\n");
      flush();
      exit(1);
    }
  }
  if (no_tty)
    return 0;
  /*
   * handle signals
   * catch QUIT, DELETE and ^z
   */
  (void)signal(SIGQUIT, SIG_IGN);
  (void)signal(SIGINT, catchdel);
  ini_terminal();
#ifdef SIGTSTP
  if (signal(SIGTSTP, SIG_IGN) == SIG_DFL) {
    (void)signal(SIGTSTP, suspsig);
  }
#endif
  (void)signal(SIGQUIT, sigquit);
  return 0;
}

void
catchdel(int signo)
{
  (void)signo;
  (void)signal(SIGINT, catchdel);
  interrupt = 1;
}

static void
sigquit(int signo)
{
  (void)signo;
  quit();
}

#ifdef SIGTSTP

/*
 * we had a SIGTSTP signal
 * suspend, by a call to this routine
 */

void
suspend(void)
{
  nflush();
  resettty();
  (void)signal(SIGTSTP, SIG_DFL);
  (void)kill(0, SIGTSTP);
  /*
   * we are not here anymore ...
   *
   *
   *
   * but we arive here ...
   */
  inittty();
  putline(TI);
  flush();
  (void)signal(SIGTSTP, suspsig);
}

/*
 * SIGTSTP signal handler
 * just indicate that we had one, ignore further ones and return
 */

static void
suspsig(int signo)
{
  (void)signo;

  suspend();
  if (DoneSetJmp)
    longjmp(SetJmpBuf, 1);
}
#endif

/*
 * quit : called on exit
 * i bet you guessed that much
 */

int
quit(void)
{
  clrbline();
  resettty();
  flush();
  exit(0);
}

/*
 * exit, but nonvoluntarily
 * at least tell the user why
 */

void
panic(char *s)
{
  putline("\a\a\a\r\n");
  putline(s);
  putline("\r\n");
  quit();
}
