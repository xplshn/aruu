/* -
 * spdx-license-identifier: bsd-3-clause
 *
 * copyright (c) 1991, 1993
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
 * may be used to endorse or promote products derived from this software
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

#if FEATURE_SH_EXT
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdio.h> /* defines BUFSIZ */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/*
 * this file implements the input routines used by the parser
 */

#include "alias.h"
#include "error.h"
#include "input.h"
#include "memalloc.h"
#include "options.h"
#include "output.h"
#include "parser.h"
#include "redir.h"
#include "shell.h"
#include "syntax.h"
#include "lineedit.h"
#include "trap.h"

#define EOF_NLEFT -99 /* value of parsenleft when EOF pushed back */

struct strpush {
  struct strpush *prev; /* preceding string on stack */
  const char     *prevstring;
  int             prevnleft;
  int             prevlleft;
  struct alias   *ap; /* if push was associated with an alias */
};

/*
 * the parsefile structure pointed to by the global variable parsefile
 * contains information about the current file being read
 */

struct parsefile {
  struct parsefile *prev;        /* preceding file on stack */
  int               linno;       /* current line */
  int               fd;          /* file descriptor (or -1 if string) */
  int               nleft;       /* number of chars left in this line */
  int               lleft;       /* number of lines left in this buffer */
  const char       *nextc;       /* next char in buffer */
  char             *buf;         /* input buffer */
  size_t            bufsize;     /* input buffer size */
  struct strpush   *strpush;     /* for pushing strings at this level */
  struct strpush    basestrpush; /* so pushing one is fast */
};

int                     plinno = 1;          /* input line number */
int                     parsenleft;          /* copy of parsefile->nleft */
static int              parselleft;          /* copy of parsefile->lleft */
const char             *parsenextc;          /* copy of parsefile->nextc */
static char             basebuf[BUFSIZ + 1]; /* buffer for top level input file */
static struct parsefile basepf = {
    /* top level input file */
    .nextc   = basebuf,
    .buf     = basebuf,
    .bufsize = sizeof(basebuf),
};
static struct parsefile *parsefile = &basepf; /* current input file */
static struct pool       parsefiles;
int                      whichprompt;         /* 1 == PS1, 2 == PS2 */

static void pushfile(void);
static int  preadfd(void);
static void popstring(void);

void
resetinput(void)
{
  popallfiles();
  parselleft = parsenleft = 0; /* clear input buffer */
}

/*
 * read a character from the script, returning PEOF on end of file
 * nul characters in the input are silently discarded
 */

int
pgetc(void)
{
  return pgetc_macro();
}

static int
preadfd(void)
{
  int nr;

retry:
  if (parsefile->fd == 0 && sh_history_enabled && editable()) {
    const char *line = editline(getprompt(NULL));

    // ^C with INT trapped or ignored: an empty line, so that the trap runs and a new prompt comes
    if (!line && errno == EINTR)
      line = "";
    if (line != NULL) {
      nr = strlen(line) + 1;
      if (parsefile->bufsize < (size_t)nr + 1) {
        size_t bufsize;

        INTOFF;
        if (parsefile->buf != basebuf) {
          ckfree(parsefile->buf);
          parsefile->buf     = NULL;
          parsefile->bufsize = 0;
        }
        bufsize = (size_t)nr + BUFSIZ + 1;
        bufsize -= bufsize % BUFSIZ;
        parsefile->buf     = ckmalloc(bufsize);
        parsefile->bufsize = bufsize;
        INTON;
      }
      memcpy(parsefile->buf, line, nr - 1);
      parsefile->buf[nr - 1] = '\n';
      parsefile->buf[nr]     = '\0';
    } else {
      nr = 0;
    }
  } else
    nr = read(parsefile->fd, parsefile->buf, parsefile->bufsize - 1);

  if (nr < 0)
    switch (errno) {
      int flags;

      case EINTR:
        goto retry;
      case EWOULDBLOCK:
        if (parsefile->fd != 0)
          break;
        if ((flags = fcntl(0, F_GETFL, 0)) < 0)
          break;
        if (!(flags & O_NONBLOCK))
          break;
        if (fcntl(0, F_SETFL, flags & ~O_NONBLOCK) < 0)
          break;
        out2fmt_flush("sh: turning off NDELAY mode\n");
        goto retry;
    }
  else if (nr > 0)
    parsefile->buf[nr] = '\0';
  else
    nr = -1;

  parsenextc = parsefile->buf;
  return nr;
}

/*
 * refill the input buffer and return the next input character:
 *
 * 1) if a string was pushed back on the input, pop it;
 * 2) if an EOF was pushed back (parsenleft == EOF_NLEFT) or we are reading
 * from a string so we cant refill the buffer, return EOF
 * 3) if there is more in this buffer, use it else call read to fill it
 * 4) process input up to the next newline, deleting nul characters
 */

int
preadbuffer(void)
{
  const char *end;
  char       *q, *r;
  char        savec;

  while (parsefile->strpush) {
    /*
     * add a space to the end of an alias to ensure that the
     * alias remains in use while parsing its last word
     * this avoids alias recursions
     */
    if (parsenleft == -1 && parsefile->strpush->ap != NULL)
      return ' ';
    popstring();
    if (--parsenleft >= 0)
      return (*parsenextc++);
  }
  if (parsenleft == EOF_NLEFT || parsefile->buf == NULL)
    return PEOF;

again:
  if (parselleft <= 0 && (parselleft = preadfd()) == -1) {
    parselleft = parsenleft = EOF_NLEFT;
    return (PEOF);
  }
  end = parsenextc + parselleft;
  /* the buffer is read here, and written below to delete its nul characters */
  q   = (char *)parsenextc + strcspn(parsenextc, "\n");
  if (*q == '\0' && q != end) {
    /* delete nul characters */
    for (r = q++; q != end; q++)
      if (*q != '\0')
        *r++ = *q;
    *r         = '\0';
    parselleft = r - parsenextc;
    goto again;
  }
  if (*q == '\0') {
    parsenleft = parselleft;
    parselleft = 0;
  } else /* *q == '\n' */ {
    q++;
    parsenleft = q - parsenextc;
    parselleft -= parsenleft;
  }
  parsenleft--;

  savec = *q;
  *q    = '\0';

  if (parsefile->fd == 0 && sh_history_enabled && parsenextc[strspn(parsenextc, " \t\n")] != '\0') {
    // the line is cut at its newline for the history, then put back
    char *nl   = (char *)parsenextc + strcspn(parsenextc, "\n");
    char  kept = *nl;

    INTOFF;
    *nl = '\0';
    histrecord(parsenextc);
    *nl = kept;
    INTON;
  }

  if (vflag) {
    out2str(parsenextc);
    flushout(out2);
  }

  *q = savec;

  return *parsenextc++;
}

/*
 * returns if we are certain we are at EOF. does not cause any more input
 * to be read from the outside world
 */

int
preadateof(void)
{
  if (parsenleft > 0)
    return 0;
  if (parsefile->strpush)
    return 0;
  if (parsenleft == EOF_NLEFT || parsefile->buf == NULL)
    return 1;
  return 0;
}

/*
 * undo the last call to pgetc. only one character may be pushed back
 * PEOF may be pushed back
 */

void
pungetc(void)
{
  parsenleft++;
  parsenextc--;
}

/*
 * push a string back onto the input at this current parsefile level
 * we handle aliases this way
 */
void
pushstring(const char *s, int len, struct alias *ap)
{
  struct strpush *sp;

  INTOFF;
  /* out2fmt_flush("*** calling pushstring: %s, %d\n", s, len); */
  if (parsefile->strpush) {
    sp                 = ckmalloc(sizeof(struct strpush));
    sp->prev           = parsefile->strpush;
    parsefile->strpush = sp;
  } else
    sp = parsefile->strpush = &(parsefile->basestrpush);
  sp->prevstring = parsenextc;
  sp->prevnleft  = parsenleft;
  sp->prevlleft  = parselleft;
  sp->ap         = ap;
  if (ap)
    ap->flag |= ALIASINUSE;
  parsenextc = s;
  parsenleft = len;
  INTON;
}

static void
popstring(void)
{
  struct strpush *sp = parsefile->strpush;

  INTOFF;
  if (sp->ap) {
    if (parsenextc != sp->ap->val && (parsenextc[-1] == ' ' || parsenextc[-1] == '\t'))
      forcealias();
    sp->ap->flag &= ~ALIASINUSE;
  }
  parsenextc = sp->prevstring;
  parsenleft = sp->prevnleft;
  parselleft = sp->prevlleft;
  /* out2fmt_flush("*** calling popstring: restoring to '%s'\n",
   * parsenextc); */
  parsefile->strpush = sp->prev;
  if (sp != &(parsefile->basestrpush))
    ckfree(sp);
  INTON;
}

/*
 * set the input to take input from a file. if push is set, push the
 * old input onto the stack first
 * about verify:
 * -1: obey verifyflag
 * 0: do not verify
 * 1: do verify
 */

void
setinputfile(const char *fname, int push, int verify)
{
  int e;
  int fd;
  int fd2;
  int oflags = O_RDONLY | O_CLOEXEC;

  if (verify == 1 || (verify == -1 && verifyflag))
    oflags |= O_VERIFY;

  INTOFF;
  if ((fd = open(fname, oflags)) < 0) {
    e = errno;
    errorwithstatus(
        e == ENOENT || e == ENOTDIR ? 127 : 126, "cannot open %s: %s", fname, strerror(e)
    );
  }
  if (fd < 10) {
    fd2 = fcntl(fd, F_DUPFD_CLOEXEC, 10);
    close(fd);
    if (fd2 < 0)
      error("Out of file descriptors");
    fd = fd2;
  }
  setinputfd(fd, push);
  INTON;
}

/*
 * like setinputfile, but takes an open file descriptor (which should have
 * its FD_CLOEXEC flag already set). call this with interrupts off
 */

void
setinputfd(int fd, int push)
{
  if (push)
    pushfile();
  if (parsefile->fd > 0)
    close(parsefile->fd);
  parsefile->fd = fd;
  if (parsefile->buf == NULL) {
    parsefile->buf     = ckmalloc(BUFSIZ + 1);
    parsefile->bufsize = BUFSIZ + 1;
  }
  parselleft = parsenleft = 0;
  plinno                  = 1;
}

/*
 * like setinputfile, but takes input from a string
 */

void
setinputstring(const char *string)
{
  INTOFF;
  pushfile();
  parsenextc = string;
  parselleft = parsenleft = strlen(string);
  plinno                  = 1;
  INTON;
}

/*
 * to handle the "." command, a stack of input files is used. pushfile
 * adds a new entry to the stack and popfile restores the previous level
 */

static void
pushfile(void)
{
  struct parsefile *pf;

  pf               = pooltake(&parsefiles, sizeof(struct parsefile));
  *pf              = (struct parsefile){.prev = parsefile, .fd = -1};
  parsefile->nleft = parsenleft;
  parsefile->lleft = parselleft;
  parsefile->nextc = parsenextc;
  parsefile->linno = plinno;
  parsefile        = pf;
}

void
popfile(void)
{
  struct parsefile *pf = parsefile;

  INTOFF;
  if (pf->fd >= 0)
    close(pf->fd);
  if (pf->buf)
    ckfree(pf->buf);
  while (pf->strpush)
    popstring();
  parsefile = pf->prev;
  poolgive(&parsefiles, pf);
  parsenleft = parsefile->nleft;
  parselleft = parsefile->lleft;
  parsenextc = parsefile->nextc;
  plinno     = parsefile->linno;
  INTON;
}

/*
 * return current file (to go back to it later using popfilesupto())
 */

struct parsefile *
getcurrentfile(void)
{
  return parsefile;
}

/*
 * pop files until the given file is on top again. useful for regular
 * builtins that read shell commands from files or strings
 * if the given file is not an active file, an error is raised
 */

void
popfilesupto(struct parsefile *file)
{
  while (parsefile != file && parsefile != &basepf)
    popfile();
  if (parsefile != file)
    error("popfilesupto() misused");
}

/*
 * return to top level
 */

void
popallfiles(void)
{
  while (parsefile != &basepf)
    popfile();
}

/*
 * close the file(s) that the shell is reading commands from. called
 * after a fork is done
 */

void
closescript(void)
{
  popallfiles();
  if (parsefile->fd > 0) {
    close(parsefile->fd);
    parsefile->fd = 0;
  }
}
