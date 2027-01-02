/* see LICENSE file for copyright and license details */
/* the pager: what of the files is on the screen, and what a program asks of it */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wordexp.h>

#include "aruu_paths.h"
#include "parts.h"

#define STANDOUT "\033[7m"
#define PLAIN    "\033[m"
/* the other screen, on which the wheel of a mouse is to send arrows */
#define OTHER "\033[?1049h\033[?1007h"
#define USUAL "\033[?1007l\033[?1049l"

struct pager pager = {.view = {.color = 1, .bold = 1, .underline = 1}};

static struct text  text;
static struct text  stdin_text; /* kept while another file is looked at: it is read once */
static struct text  helped;     /* the file under the help */
static struct place top, helped_top, previous;
static int          stdin_kept, stdin_data = -1;

static char   **files;
static int      nfiles, current;
static char    *name, *former;
static unsigned opened; /* counts the files shown, so that a mark knows its own */

static int         rows, width; /* of text, and of the terminal */
static int         tall;        /* the rows the terminal has for text */
static int         page;        /* rows asked for, 0 for all but the last line */
static int         gutter;      /* columns the numbers take */
static int         helping, drawn, dumb, switched;
static char        helped_filter; /* its first character, put aside for the help */
static const char *feed;          /* what is left of commands which were not typed */
static char        message[PATH_MAX + 160];

static regex_t pattern;
static int     have_pattern, inverted;

static struct filter {
  regex_t re;
  int     inverted;
  char    text[128]; /* as typed, "" when every line is shown */
} filter;

static volatile sig_atomic_t interrupted, resized, stopped;

void
pager_say(const char *fmt, ...)
{
  va_list ap;

  va_start(ap, fmt);
  vsnprintf(message, sizeof(message), fmt, ap);
  va_end(ap);
}

void
pager_bell(void)
{
  fputc('\a', stderr);
}

/* rows and places */

static int
rows_of(size_t line)
{
  size_t      len;
  const char *s = text_line(&text, line, &len);

  return view_line(&pager.view, s, len, 0, NULL);
}

static int
blank(size_t line)
{
  size_t len;

  text_line(&text, line, &len);
  return !len;
}

static int
matches(const regex_t *re, size_t line)
{
  size_t      len;
  const char *s = text_line(&text, line, &len);

  return !regexec(re, view_plain(&pager.view, s, len), 0, NULL, 0);
}

/* whether a line is passed by: empty ones of a squeezed run, and what a filter leaves out */
static int
skipped(size_t line)
{
  if (pager.squeeze && line && blank(line) && blank(line - 1))
    return 1;
  return *filter.text && matches(&filter.re, line) == filter.inverted;
}

static int
next_line(size_t *line)
{
  size_t l = *line;

  while (text_has(&text, ++l) && !interrupted)
    if (!skipped(l)) {
      *line = l;
      return 1;
    }
  return 0;
}

static int
prev_line(size_t *line)
{
  size_t l = *line;

  while (l && !interrupted)
    if (!skipped(--l)) {
      *line = l;
      return 1;
    }
  return 0;
}

static int
next_row(struct place *p)
{
  if (p->row + 1 < rows_of(p->line)) {
    p->row++;
    return 1;
  }
  if (!next_line(&p->line))
    return 0;
  p->row = 0;
  return 1;
}

static int
prev_row(struct place *p)
{
  if (p->row) {
    p->row--;
    return 1;
  }
  if (!prev_line(&p->line))
    return 0;
  p->row = rows_of(p->line) - 1;
  return 1;
}

struct place
pager_up(struct place p, long n)
{
  while (n-- > 0 && !interrupted && prev_row(&p))
    ;
  return p;
}

struct place
pager_down(struct place p, long n)
{
  if (!text_has(&text, 0))
    return p;
  while (n-- > 0 && !interrupted && next_row(&p))
    ;
  return p;
}

int
pager_rows(void)
{
  return rows;
}

struct place
pager_top(void)
{
  return top;
}

struct place
pager_bottom(void)
{
  return pager_down(top, rows - 1);
}

struct place
pager_last(void)
{
  struct place p = top;

  while (next_line(&p.line))
    ;
  if (text_has(&text, p.line))
    p.row = rows_of(p.line) - 1;
  return p;
}

struct place
pager_previous(void)
{
  return previous;
}

int
pager_at_start(void)
{
  struct place p = top;

  return !prev_row(&p);
}

int
pager_at_end(void)
{
  struct place p;

  if (!text_has(&text, 0))
    return 1;
  p = pager_bottom();
  return !next_row(&p);
}

void
pager_mark(struct mark *m, struct place p)
{
  m->at   = p;
  m->file = opened;
}

int
pager_marked(const struct mark *m)
{
  return m->file == opened;
}

/* the text */

int
pager_has(size_t line)
{
  return text_has(&text, line);
}

const char *
pager_line(size_t line, size_t *len)
{
  return text_line(&text, line, len);
}

off_t
pager_offset(size_t line)
{
  return text_offset(&text, line);
}

off_t
pager_size(void)
{
  text_has(&text, SIZE_MAX - 1);
  return text.size;
}

int
pager_percent(size_t line)
{
  /* the size of what is still being copied is not known */
  if (text.copy || !text.size)
    return -1;
  return text_offset(&text, line + 1) * 100 / text.size;
}

size_t
pager_line_at(int percent)
{
  off_t  at   = pager_size() * MIN(percent, 100) / 100;
  size_t line = 0;

  while (text_has(&text, line + 1) && text_offset(&text, line + 1) <= at)
    line++;
  return line;
}

/* writing the screen */

static void
layout(void)
{
  int lines;

  tty_size(&lines, &width);
  if (pager.lines)
    lines = pager.lines;
  rows = tall = lines > 1 ? lines - 1 : 1;
  if (page && page < rows)
    rows = page;
  gutter = pager.numbers && width > 16 ? 7 : 0;

  pager.view.columns = width - gutter;
}

/* a row is cleared before it is written, not the whole screen: nothing flickers */
static void
put_row(struct place p)
{
  size_t      len;
  const char *s;

  if (!dumb)
    fputs("\033[K", stdout);
  if (gutter && !p.row)
    printf("%*zu ", gutter - 1, p.line + 1);
  else if (gutter)
    printf("%*s", gutter, "");
  s = text_line(&text, p.line, &len);
  view_line(&pager.view, s, len, p.row, stdout);
  putchar('\n');
}

static int
put_rows(struct place p, long n)
{
  int done = 0;

  if (!text_has(&text, 0))
    return 0;
  do {
    put_row(p);
    done++;
  } while (--n > 0 && !interrupted && next_row(&p));
  return done;
}

static void
screenful(void)
{
  int n = put_rows(top, rows);

  for (; pager.empty && n < rows; n++)
    printf("%s%s\n", dumb ? "" : "\033[K", pager.empty);
  if (!dumb)
    fputs("\033[J", stdout);
}

static void
home(void)
{
  fputs(dumb ? "\n" : "\033[H", stdout);
}

void
pager_redraw(void)
{
  if (feed)
    return;
  home();
  screenful();
}

void
pager_relayout(void)
{
  layout();
  top.row = 0;
  pager_redraw();
}

static void
other_screen(void)
{
  if (pager.alternate && !dumb) {
    fputs(OTHER, stdout);
    switched = 1;
  }
}

static void
usual_screen(void)
{
  /* a handler calls it */
  if (switched && write(1, USUAL, sizeof(USUAL) - 1) < 0)
    return;
}

/* the first screen of all is written under what is there, unless screenfuls are to be
 * written on a cleared one */
static void
first_screen(void)
{
  if (!drawn) {
    /* asked first: on a slow pipe it waits for a whole screenful before writing any */
    if (pager.leave_if_fits && nfiles == 1) {
      struct place end = pager_down(top, rows - 1);

      if (!next_row(&end)) {
        put_rows(top, rows);
        pager_leave(pager.status);
      }
    }
    other_screen();
  }
  if (drawn || pager.cleared || pager.alternate)
    fputs(dumb ? "\n" : "\033[H\033[2J", stdout);
  if (pager.empty)
    screenful();
  else
    put_rows(top, rows);
  drawn = 1;
}

/* moving */

/* near the end a screen starts far enough back to be filled */
static struct place
filled(struct place p)
{
  struct place q = p;
  int          n;

  if (!pager.fill || !text_has(&text, 0))
    return p;
  for (n = 1; n < rows && next_row(&q); n++)
    ;
  for (; n < rows && prev_row(&p); n++)
    ;
  return p;
}

static void
remember(struct place from)
{
  if (from.line > top.line + rows || top.line > from.line + rows)
    previous = from;
}

void
pager_place(struct place p)
{
  struct place from = top;

  if (text_has(&text, p.line) && skipped(p.line) && (next_line(&p.line) || prev_line(&p.line)))
    p.row = 0;
  top = filled(p);
  remember(from);
}

void
pager_jump(struct place p)
{
  pager_place(p);
  pager_redraw();
}

void
pager_forward(long count, int all)
{
  struct place from  = top, last, p;
  long         moved = 0;

  if (!text_has(&text, 0))
    return;
  last = p = pager_bottom();
  while (moved < count && !interrupted && next_row(&p)) {
    next_row(&top);
    moved++;
  }
  if (!moved) {
    pager_bell();
    return;
  }
  remember(from);
  if (feed)
    return;
  /* a page which does not fill the other screen is not one to be scrolled */
  if ((pager.cleared && moved >= rows) || (pager.alternate && rows < tall)) {
    pager_redraw();
  } else if (moved >= rows && !all) {
    put_rows(top, rows);
  } else {
    next_row(&last);
    put_rows(last, moved);
  }
}

void
pager_backward(long count)
{
  struct place from  = top;
  long         moved = 0;

  while (moved < count && !interrupted && prev_row(&top))
    moved++;
  if (!moved) {
    pager_bell();
    return;
  }
  remember(from);
  pager_redraw();
}

void
pager_set_page(int n)
{
  page = n;
  layout();
}

static void
put_status(const char *s)
{
  char line[sizeof(message)];

  /* one row, so that it can be taken off again */
  snprintf(line, MIN((size_t)MAX(width, 1), sizeof(line)), "%s", s);
  fflush(stdout);
  if (dumb)
    fputs(line, stderr);
  else
    fprintf(stderr, STANDOUT "%s" PLAIN, line);
}

static void
erase_status(void)
{
  fputs(dumb ? "\r" : "\r\033[K", stderr);
}

void
pager_follow(void)
{
  struct pollfd fds[2] = {{.fd = 0, .events = POLLIN}, {.events = POLLIN}};

  interrupted = 0;
  text.hold   = 1; /* only what has come is shown: the end is not waited for */
  for (;;) {
    pager_jump(pager_up(pager_last(), rows - 1));
    put_status("waiting for more, a key stops");
    for (;;) {
      /* a file has nothing to wait on, so it is looked at again in a while */
      fds[1].fd = text.from;
      if (poll(fds, 2, text.from < 0 ? 500 : -1) < 0 && errno != EINTR)
        interrupted = 1;
      if (interrupted || fds[0].revents || text_grow(&text) || (text.copy && text.from < 0))
        break;
    }
    erase_status();
    if (interrupted || fds[0].revents || (text.copy && text.from < 0))
      break;
  }
  if (fds[0].revents)
    tty_key();
  text.hold = 0;
  pager_jump(pager_up(pager_last(), rows - 1));
}

/* searching */

/* small letters and no capital: only such a pattern gains by taking no account of case */
static int
all_small(const char *s)
{
  int small = 0;

  for (; *s; s++) {
    if (isupper((unsigned char)*s))
      return 0;
    small |= islower((unsigned char)*s);
  }
  return small;
}

static int
compile(regex_t *re, const char *s)
{
  int flags = 0, r;

  if (pager.icase || (pager.smartcase && all_small(s)))
    flags = REG_ICASE;
  if ((r = regcomp(re, s, flags))) {
    char why[128];

    regerror(r, re, why, sizeof(why));
    pager_say("%s", why);
    return -1;
  }
  return 0;
}

int
pager_pattern(const char *s, int invert)
{
  regex_t next;

  if (compile(&next, s))
    return -1;
  if (have_pattern)
    regfree(&pattern);
  pattern      = next;
  have_pattern = 1;
  inverted     = invert;
  /* lines taken for not having it have nothing to show */
  pager.view.matches = pager.highlight && !invert && !dumb ? &pattern : NULL;
  return 0;
}

static void
unfilter(void)
{
  if (*filter.text)
    regfree(&filter.re);
  *filter.text = '\0';
}

int
pager_filter(const char *s, int invert)
{
  struct filter was = filter, next = {.inverted = invert};
  struct place  at = {top.line, 0};

  if (*s) {
    if (compile(&next.re, s))
      return -1;
    snprintf(next.text, sizeof(next.text), "%s%s", invert ? "!" : "", s);
  }
  filter = next;
  /* the screen starts with a line which is shown */
  if (*s && skipped(at.line) && !next_line(&at.line) && !prev_line(&at.line)) {
    regfree(&filter.re);
    filter = was;
    pager_say("no line matches");
    return -1;
  }
  if (*was.text)
    regfree(&was.re);
  top = filled(at);
  pager_redraw();
  return 0;
}

const char *
pager_filtered(void)
{
  return *filter.text ? filter.text : NULL;
}

int
pager_search(size_t line, int back, long count, size_t *found)
{
  if (!have_pattern) {
    pager_say("no previous pattern");
    return -1;
  }
  while (!interrupted && (back ? prev_line(&line) : next_line(&line))) {
    if (matches(&pattern, line) != inverted && !--count) {
      *found = line;
      return 0;
    }
  }
  pager_say(interrupted ? "interrupted" : "pattern not found");
  return -1;
}

/* files */

void
pager_list(char **names, int n)
{
  files  = names;
  nfiles = n;
}

/* the file shown is kept when the next cannot be */
int
pager_open(const char *path)
{
  struct text next;
  int         is_stdin = !strcmp(path, "-");

  if (is_stdin && stdin_kept) {
    next = stdin_text;
  } else if (name && is_stdin && !strcmp(name, "-")) {
    next = text;
  } else if (text_open(&next, path, stdin_data) < 0) {
    if (name) {
      pager_say("%s: %s", path, strerror(errno));
    } else {
      tty_cooked();
      weprintf("%s:", path);
      tty_raw();
    }
    return -1;
  }
  if (name && !strcmp(name, "-")) {
    stdin_text = text;
    stdin_kept = !is_stdin;
  } else if (name) {
    text_close(&text);
  }
  text = next;
  if (name && strcmp(name, path)) {
    free(former);
    former = name;
  } else {
    free(name);
  }
  name = estrdup(path);
  top = previous = (struct place){0, 0};
  opened++;
  unfilter();
  return 0;
}

void
pager_feed(const char *commands)
{
  feed = commands;
}

void
pager_show(void)
{
  if (pager.each)
    feed = pager.each;
  if (feed)
    return;
  first_screen();
}

int
pager_visit(const char *path)
{
  char *copy = estrdup(path); /* it may be a name which opening lets go of */
  int   i, r = pager_open(copy);

  if (!r) {
    /* a file of the list is where going along it starts from */
    for (i = 0; i < nfiles; i++)
      if (!strcmp(files[i], copy))
        current = i;
    pager_show();
  }
  free(copy);
  return r;
}

void
pager_examine(const char *s)
{
  wordexp_t w;

  s += strspn(s, " \t");
  if (!*s) {
    pager_visit(name);
  } else if (!strcmp(s, "#")) {
    if (former)
      pager_visit(former);
    else
      pager_say("no previous file");
  } else if (wordexp(s, &w, WRDE_NOCMD) || !w.we_wordc) {
    pager_say("no such file");
  } else {
    pager_visit(w.we_wordv[0]);
    wordfree(&w);
  }
}

int
pager_step(long count)
{
  long step = count < 0 ? -1 : 1;
  long i    = current + count;

  for (; i >= 0 && i < nfiles; i += step) {
    if (!pager_open(files[i])) {
      current = i;
      pager_show();
      return 0;
    }
    pager.status = 1;
  }
  return -1;
}

void
pager_reread(size_t line)
{
  char *path = estrdup(name);

  if (!pager_open(path)) {
    pager_place((struct place){text_has(&text, line) ? line : 0, 0});
    pager_redraw();
  }
  free(path);
}

const char *
pager_name(void)
{
  return name;
}

const char *
pager_former(void)
{
  return former;
}

const char *
pager_file(long offset)
{
  long i = current + offset;

  return i >= 0 && i < nfiles ? files[i] : NULL;
}

int
pager_index(void)
{
  return current;
}

int
pager_count(void)
{
  return nfiles;
}

int
pager_listed(void)
{
  return nfiles && !strcmp(name, files[current]);
}

/* help */

void
pager_help(const char *s)
{
  struct text t;

  if (helping)
    return;
  if (text_string(&t, s)) {
    pager_say("help: %s", strerror(errno));
    return;
  }
  helped        = text;
  helped_top    = top;
  helped_filter = *filter.text;
  *filter.text  = '\0';
  text          = t;
  top           = (struct place){0, 0};
  helping       = 1;
  pager_redraw();
}

void
pager_leave_help(void)
{
  text_close(&text);
  text         = helped;
  top          = helped_top;
  *filter.text = helped_filter;
  helping      = 0;
  pager_redraw();
}

int
pager_helping(void)
{
  return helping;
}

/* input */

int
pager_key(void)
{
  if (feed && *feed)
    return (unsigned char)*feed++;
  return tty_key();
}

const char *
pager_argument(const char *prompt)
{
  static char from_feed[1024];
  const char *s;
  size_t      n;

  if (feed) {
    n = strcspn(feed, "\n");
    snprintf(from_feed, sizeof(from_feed), "%.*s", (int)MIN(n, sizeof(from_feed) - 1), feed);
    feed += n + (feed[n] == '\n');
    return from_feed;
  }
  s = tty_line(prompt);
  /* the line typed has moved the screen on */
  if (!dumb)
    pager_redraw();
  return s;
}

/* starting and leaving */

void
pager_leave(int status)
{
  fflush(stdout);
  usual_screen();
  tty_cooked();
  exit(fshut(stdout, "<stdout>") ? 1 : status);
}

static void
on_signal(int sig)
{
  if (sig == SIGINT)
    interrupted = 1;
  else if (sig == SIGWINCH)
    resized = 1;
  else if (sig == SIGTSTP)
    stopped = 1;
  else {
    usual_screen();
    tty_cooked();
    _exit(128 + sig);
  }
}

static void
catch_signals(void)
{
  static const int sigs[] = {SIGINT, SIGWINCH, SIGTSTP, SIGTERM, SIGHUP, SIGQUIT};
  struct sigaction sa     = {0};
  size_t           i;

  sa.sa_handler = on_signal; /* without SA_RESTART: the wait for a key ends */
  sigemptyset(&sa.sa_mask);
  for (i = 0; i < LEN(sigs); i++)
    sigaction(sigs[i], &sa, NULL);
}

void
pager_start(void)
{
  static char buffer[1 << 16];
  const char *term = getenv("TERM");

  /* a screenful goes out at once */
  setvbuf(stdout, buffer, _IOFBF, sizeof(buffer));
  if ((stdin_data = dup(0)) < 0)
    eprintf("dup:");
  tty_open();
  dumb = !term || !*term || !strcmp(term, "dumb");
  if (dumb)
    pager.view.color = pager.view.bold = pager.view.underline = 0;
  layout();
  catch_signals();
  tty_raw();
}

/* what signals asked for, outside their handlers */
static void
signalled(void)
{
  if (stopped) {
    stopped = 0;
    fflush(stdout);
    usual_screen();
    tty_cooked();
    signal(SIGTSTP, SIG_DFL);
    raise(SIGTSTP);
    catch_signals();
    tty_raw();
    if (switched)
      other_screen();
    pager_redraw();
  }
  if (resized) {
    resized = 0;
    layout();
    top = filled(top);
    pager_redraw();
  }
}

static void
status_line(const struct program *program)
{
  char s[sizeof(message)] = "";

  program->status(s, sizeof(s), *message ? message : NULL);
  message[0] = '\0';
  put_status(s);
}

void
pager_loop(const struct program *program)
{
  for (;;) {
    long count = 0;
    int  key, fed;

    signalled();
    if (feed && !*feed) { /* the commands are done, and the screen is written */
      feed = NULL;
      first_screen();
    }
    fed = feed != NULL;
    if (!fed) {
      if (pager.leave_at_end && !helping && current + 1 >= nfiles && pager_at_end())
        pager_leave(pager.status);
      status_line(program);
    }
    interrupted = 0;
    key         = pager_key();
    while (key >= '0' && key <= '9') {
      if (count < LONG_MAX / 10 - 1)
        count = 10 * count + key - '0';
      key = pager_key();
    }
    if (!fed)
      erase_status();
    if (key == KEY_END)
      pager_leave(pager.status);
    if (key == KEY_NONE) /* a signal */
      continue;
    program->command(key, count);
    /* commands which were not typed end at one which fails */
    if (fed && feed && *message)
      feed = "";
  }
}

/* other programs */

void
pager_run(char *const argv[])
{
  pid_t pid;
  int   st;

  fflush(stdout);
  tty_cooked();
  if ((pid = fork()) < 0) {
    pager_say("cannot start %s: %s", argv[0], strerror(errno));
  } else if (!pid) {
    signal(SIGINT, SIG_DFL);
    execvp(argv[0], argv);
    weprintf("%s:", argv[0]);
    _exit(127);
  } else {
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
      ;
  }
  tty_raw();
}

/* the screen is taken back after a key, so that what a command wrote can be read */
static void
after_command(void)
{
  int key;

  fputs("(press a key)", stderr);
  while ((key = tty_key()) == KEY_NONE)
    ;
  if (key == '\033')
    tty_sequence();
  pager_redraw();
}

/* % stands for the file and ! for the command before, unless a backslash is before it */
static const char *
expand(const char *s)
{
  static char before[4096];
  char        command[sizeof(before)];
  size_t      n = 0;

  for (; *s && n < sizeof(command) - 1; s++) {
    const char *with = NULL;

    if (*s == '\\' && (s[1] == '%' || s[1] == '!')) {
      command[n++] = *++s;
      continue;
    }
    if (*s == '%')
      with = strcmp(name, "-") ? name : "";
    else if (*s == '!')
      with = before;
    if (with)
      n += snprintf(command + n, sizeof(command) - n, "%s", with);
    else
      command[n++] = *s;
  }
  command[MIN(n, sizeof(command) - 1)] = '\0';
  memcpy(before, command, sizeof(before));
  return before;
}

void
pager_shell(const char *s)
{
  char *argv[] = {ARUU_PATH_BSHELL, "-c", (char *)expand(s), NULL};

  printf("!%s\n", argv[2]);
  pager_run(argv);
  after_command();
}

void
pager_edit(void)
{
  const char *editor = getenv("EDITOR");
  const char *base;
  char        option[] = "-c", number[32];
  char       *argv[5];
  int         n    = 0;
  size_t      line = top.line;

  if (!strcmp(name, "-")) {
    pager_say("the standard input cannot be edited");
    return;
  }
  if (!editor || !*editor)
    editor = "vi";
  base      = strrchr(editor, '/');
  base      = base ? base + 1 : editor;
  argv[n++] = (char *)editor;
  if (!strcmp(base, "vi") || !strcmp(base, "ex")) {
    snprintf(number, sizeof(number), "%zu", line + 1);
    argv[n++] = option;
    argv[n++] = number;
  }
  argv[n++] = name;
  argv[n]   = NULL;
  pager_run(argv);
  /* what was changed is read again */
  pager_reread(line);
}

static int
write_text(FILE *f)
{
  size_t line, len;

  for (line = 0; text_has(&text, line) && !interrupted; line++) {
    const char *s = text_line(&text, line, &len);

    if (fwrite(s, 1, len, f) != len || putc('\n', f) == EOF)
      return -1;
  }
  return 0;
}

void
pager_pipe(const char *s)
{
  const char *command = expand(s);
  FILE       *p;

  printf("|%s\n", command);
  fflush(stdout);
  tty_cooked();
  signal(SIGPIPE, SIG_IGN);
  if (!(p = popen(command, "w"))) {
    pager_say("cannot start %s: %s", command, strerror(errno));
  } else {
    write_text(p);
    pclose(p);
  }
  signal(SIGPIPE, SIG_DFL);
  tty_raw();
  after_command();
}

void
pager_save(const char *path)
{
  FILE *f = NULL;
  int   fd;

  path += strspn(path, " \t");
  fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
  if (fd < 0 || !(f = fdopen(fd, "w"))) {
    pager_say("%s: %s", path, strerror(errno));
    if (fd >= 0)
      close(fd);
    return;
  }
  if (write_text(f) | fclose(f))
    pager_say("%s: cannot write it all: %s", path, strerror(errno));
}

int
pager_copy(char **names, int n, int squeeze)
{
  char   in[65536], out[sizeof(in)];
  int    newlines = 1, status = 0, i; /* the start of the output is as after an empty line */
  size_t k, m;

  for (i = 0; i < n; i++) {
    int     fd = strcmp(names[i], "-") ? open(names[i], O_RDONLY) : 0;
    ssize_t got;

    if (fd < 0) {
      weprintf("%s:", names[i]);
      status = 1;
      continue;
    }
    while ((got = read(fd, in, sizeof(in))) > 0) {
      for (k = m = 0; k < (size_t)got; k++) {
        newlines = in[k] == '\n' ? newlines + 1 : 0;
        if (!squeeze || newlines <= 2)
          out[m++] = in[k];
      }
      if (writeall(1, out, m) < 0)
        eprintf("write:");
    }
    if (got < 0) {
      weprintf("%s:", names[i]);
      status = 1;
    }
    if (fd)
      close(fd);
  }
  return status;
}
