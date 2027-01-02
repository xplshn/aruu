/* see LICENSE file for copyright and license details */
/* a file a screen at a time, as the terminal is asked */
#include <ctype.h>
#include <limits.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "pager.h"

#define CTRL(c) ((c) & 0x1f)
#define FORWARD " \n\006j\004ds" /* at the end of a file these go on to the next */

// ?man more: look at files a screen at a time
static const char *tag; /* -t */

static long        half; /* what d and u move by, half a screenful when 0 */
static struct mark marks[26];
static struct mark hit_screen; /* where the last search put the screen */
static size_t      hit;        /* and the line it found */
static int         backwards;  /* the direction of the last search */

static void
usage(void)
{
  eprintf("usage: %s [-ceisu] [-n number] [-p command] [-t tagstring] [file ...]\n", argv0);
}

static const char *
shown_name(void)
{
  return strcmp(pager_name(), "-") ? pager_name() : "(standard input)";
}

/* moving */

static void
go_line(size_t line)
{
  pager_jump(pager_has(line) ? (struct place){line, 0} : pager_last());
}

static void
search(int back, long count)
{
  struct place top  = pager_top();
  size_t       from = top.line, found;

  /* on from what was found, when the screen is still where that put it */
  if (pager_marked(&hit_screen) && hit_screen.at.line == top.line && hit_screen.at.row == top.row)
    from = hit;
  if (pager_search(from, back, count, &found))
    return;
  pager_jump((struct place){found, 0});
  hit = found;
  pager_mark(&hit_screen, pager_top());
}

static void
new_search(int back, long count)
{
  const char *s = pager_argument(back ? "?" : "/");
  int         invert;

  if (!s)
    return;
  invert = *s == '!';
  s += invert;
  if (*s) {
    if (pager_pattern(s, invert))
      return;
    hit_screen = (struct mark){0};
  }
  backwards = back;
  search(back, count);
}

/* tags */

/* 1 when the address of a tag is a line of the file, which becomes the place shown */
static int
tag_address(char *address)
{
  size_t len, n, i, j = 0;
  int    anchor_start, anchor_end = 0;
  char   delimiter;

  if (isdigit((unsigned char)*address)) {
    long line = strtol(address, NULL, 10);

    if (line < 1 || !pager_has(line - 1))
      return 0;
    pager_place((struct place){line - 1, 0});
    return 1;
  }
  if (*address != '/' && *address != '?')
    return 0;
  /* the characters between the delimiters are taken as they are, ^ and $ at the ends aside */
  delimiter    = *address; /* which the copy writes over */
  anchor_start = address[1] == '^';
  for (i = 1 + anchor_start; address[i] && address[i] != delimiter; i++) {
    if (address[i] == '\\' && address[i + 1])
      address[j++] = address[++i];
    else if (address[i] == '$' && address[i + 1] == delimiter)
      anchor_end = 1;
    else
      address[j++] = address[i];
  }
  address[j] = '\0';
  len        = j;
  for (i = 0; pager_has(i); i++) {
    const char *s = pager_line(i, &n);
    size_t      at;

    for (at = 0; at + len <= n; at++) {
      if ((!anchor_end || at + len == n) && !memcmp(s + at, address, len)) {
        pager_place((struct place){i, 0});
        return 1;
      }
      if (anchor_start)
        break;
    }
  }
  return 0;
}

/* the file and the address a tag names in the file tags. -1 when there is none */
static int
find_tag(const char *wanted, char **path, char **address)
{
  FILE  *f    = fopen("tags", "r");
  char  *line = NULL;
  size_t size = 0, n = strlen(wanted);
  int    found = -1;

  if (!f)
    return -1;
  while (found < 0 && getline(&line, &size, f) > 0) {
    char *file, *at, *end;

    if (strncmp(line, wanted, n) || line[n] != '\t')
      continue;
    file = line + n + 1;
    if (!(at = strchr(file, '\t')))
      continue;
    *at++ = '\0';
    /* the extended format adds fields after ;" */
    if ((end = strstr(at, ";\"")) || (end = strchr(at, '\n')))
      *end = '\0';
    *path    = estrdup(file);
    *address = estrdup(at);
    found    = 0;
  }
  free(line);
  fclose(f);
  return found;
}

static void
go_tag(const char *wanted)
{
  char *path, *address;

  /* the space typed between t and the tag */
  wanted += strspn(wanted, " \t");
  if (find_tag(wanted, &path, &address)) {
    pager_say("no such tag");
    return;
  }
  if (!strcmp(pager_name(), path) || !pager_open(path)) {
    if (!tag_address(address))
      pager_say("the tag is not in the file");
    pager_redraw();
  }
  free(path);
  free(address);
}

/* commands */

static void
colon(long count)
{
  const char *s;
  int         key = pager_key();

  /* the files stay as they are under the help */
  if (pager_helping() && key != 'q') {
    pager_bell();
    return;
  }
  switch (key) {
    case 'e':
      if ((s = pager_argument("examine: ")))
        pager_examine(s);
      break;
    case 'n':
      if (pager_step(count ? count : 1))
        pager_bell();
      break;
    case 'p':
      if (pager_step(count ? -count : -1))
        pager_bell();
      break;
    case 't':
      if ((s = pager_argument("tag: ")) && *s)
        go_tag(s);
      break;
    case 'q':
      if (pager_helping())
        pager_leave_help();
      else
        pager_leave(pager.status);
      break;
    default:
      pager_bell();
  }
}

static void
position(void)
{
  size_t line = pager_bottom().line + 1;
  off_t  at = pager_offset(line), size = pager_size();

  pager_say(
      "%s (file %d of %d) line %zu byte %lld/%lld %d%%",
      shown_name(),
      pager_index() + 1,
      pager_count(),
      line,
      (long long)at,
      (long long)size,
      size ? (int)(at * 100 / size) : 100
  );
}

static const char help[] =
    "Commands, each after a count where one makes sense\n"
    "\n"
    "  h              this\n"
    "  f ^F, b ^B     a screenful on, back\n"
    "  space          a screenful on\n"
    "  j return, k    a line on, back\n"
    "  d ^D, u ^U     half a screenful on, back\n"
    "  s              skip lines\n"
    "  g, G           to a line, the first or the last\n"
    "  r ^L, R        write the screen again\n"
    "  mx, 'x, ''     mark, return to a mark, to where the last jump was from\n"
    "  /re, ?re       search on, back. ! before re takes lines without it\n"
    "  n, N           search again, the other way\n"
    "  :e file, :n, :p  look at a file, the next, the one before\n"
    "  :t tag         go to a tag\n"
    "  v              edit the file\n"
    "  = ^G           where this is\n"
    "  q :q ZZ        quit\n"
#if FEATURE_MORE_EXTRA_KEYS
    "  arrows, page up and down, home, end, z (set the screenful)\n"
#endif
#if FEATURE_MORE_SHELL
    "  !command, |command  run a command, give it the file\n"
#endif
#if FEATURE_MORE_SAVE
    "  w              write the file to a new one\n"
#endif
#if FEATURE_MORE_REPEAT
    "  .              the last command again\n"
#endif
    ;

static void
act(int key, long count)
{
  long one  = count ? count : 1;
  int  page = pager_rows();
  int  k;

  /* at the end of a file a command to go on goes to the next one */
  if (pager_at_end() && key > 0 && key < 256 && strchr(FORWARD, key)) {
    if (pager_helping())
      pager_leave_help();
    else if (!pager_file(1) || pager_step(1))
      pager_leave(pager.status);
    return;
  }
  switch (key) {
    case 'f':
    case CTRL('F'):
      pager_forward(count ? count : page, 0);
      break;
    case 'b':
    case CTRL('B'):
      pager_backward(count ? count : page);
      break;
    case ' ':
      pager_forward(count ? count : page, 1);
      break;
    case 'j':
    case '\n':
      pager_forward(one, 1);
      break;
    case 'k':
      pager_backward(one);
      break;
    case 'd':
    case CTRL('D'):
      if (count)
        half = count;
      pager_forward(half ? half : MAX(page / 2, 1), 1);
      break;
    case 'u':
    case CTRL('U'):
      if (count)
        half = count;
      pager_backward(half ? half : MAX(page / 2, 1));
      break;
    case 's':
      pager_jump(pager_down(pager_bottom(), one));
      break;
    case 'g':
      go_line(one - 1);
      break;
    case 'G':
      if (count)
        go_line(count - 1);
      else
        pager_jump(pager_last());
      break;
    case 'r':
    case 'R':
    case CTRL('L'):
      pager_redraw();
      break;
    case 'm':
      k = pager_key();
      if (k >= 'a' && k <= 'z')
        pager_mark(&marks[k - 'a'], pager_top());
      else
        pager_bell();
      break;
    case '\'':
      k = pager_key();
      if (k == '\'')
        pager_jump(pager_previous());
      else if (k >= 'a' && k <= 'z' && pager_marked(&marks[k - 'a']))
        pager_jump(marks[k - 'a'].at);
      else
        pager_say("no such mark");
      break;
    case '/':
    case '?':
      new_search(key == '?', one);
      break;
    case 'n':
      search(backwards, one);
      break;
    case 'N':
      search(!backwards, one);
      break;
    case ':':
      colon(count);
      break;
    case 'v':
      if (!pager_helping())
        pager_edit();
      break;
    case '=':
    case CTRL('G'):
      position();
      break;
    case 'h':
      pager_help(help);
      break;
    case 'Z':
      if (pager_key() != 'Z') {
        pager_bell();
        break;
      }
      /* fallthrough */
    case 'q':
      if (pager_helping())
        pager_leave_help();
      else
        pager_leave(pager.status);
      break;
#if FEATURE_MORE_EXTRA_KEYS
    case KEY_UP:
      pager_backward(one);
      break;
    case KEY_DOWN:
      act('j', count);
      break;
    case KEY_PGUP:
      pager_backward(count ? count : page);
      break;
    case KEY_PGDN:
      act(' ', count);
      break;
    case KEY_HOME:
      go_line(0);
      break;
    case KEY_LAST:
      pager_jump(pager_last());
      break;
    case 'z':
      if (count) {
        /* on from what is on the screen, not from where a smaller one would end */
        struct place next = pager_down(pager_bottom(), 1);

        pager_set_page(MIN(count, INT_MAX));
        pager_jump(next);
      } else {
        pager_forward(page, 0);
      }
      break;
#endif
#if FEATURE_MORE_SHELL
    case '!':
    case '|': {
      const char *s = pager_argument(key == '!' ? "!" : "|");

      if (s && *s)
        (key == '!' ? pager_shell : pager_pipe)(s);
      break;
    }
#endif
#if FEATURE_MORE_SAVE
    case 'w': {
      const char *s = pager_argument("write to: ");

      if (s && *s)
        pager_save(s);
      break;
    }
#endif
    default:
      pager_bell();
  }
}

#if FEATURE_MORE_KEYMAP
/* MOREKEYS holds pairs such as x=q: the key typed, and what it is taken for. ^ makes a
 * control character */
static unsigned char keymap[256];

static int
map_key(const char **s)
{
  int c = (unsigned char)*(*s)++;

  if (c == '^' && **s && **s != '=' && !isspace((unsigned char)**s))
    c = (unsigned char)*(*s)++ & 0x1f;
  return c;
}

static void
read_keymap(void)
{
  const char *s = getenv("MOREKEYS");
  int         i;

  for (i = 0; i < 256; i++)
    keymap[i] = i;
  while (s && *s) {
    int from, to;

    if (isspace((unsigned char)*s)) {
      s++;
      continue;
    }
    from = map_key(&s);
    if (*s++ != '=' || !*s) {
      weprintf("MOREKEYS: it holds pairs such as x=q\n");
      return;
    }
    to           = map_key(&s);
    keymap[from] = to;
  }
}
#endif

static void
command(int key, long count)
{
#if FEATURE_MORE_REPEAT
  static int  last_key;
  static long last_count;
#endif

#if FEATURE_MORE_KEYMAP
  if (key < 256)
    key = keymap[key];
#endif
#if FEATURE_MORE_EXTRA_KEYS
  if (key == '\033')
    key = tty_sequence();
#endif
#if FEATURE_MORE_REPEAT
  if (key == '.' && last_key) {
    key   = last_key;
    count = last_count;
  } else {
    last_key   = key;
    last_count = count;
  }
#endif
  act(key, count);
}

static void
status(char *s, size_t size, const char *message)
{
  int percent;

  if (message) {
    snprintf(s, size, "%s", message);
    return;
  }
  snprintf(s, size, "%s", pager_helping() ? "help" : shown_name());
  if (!pager_helping() && pager_count() > 1 && pager_listed())
    snprintf(s + strlen(s), size - strlen(s), " (%d of %d)", pager_index() + 1, pager_count());
  if (pager_at_end()) {
    snprintf(s + strlen(s), size - strlen(s), " (END)");
    if (!pager_helping() && pager_file(1))
      snprintf(s + strlen(s), size - strlen(s), " next: %s", pager_file(1));
  } else if ((percent = pager_percent(pager_bottom().line)) >= 0) {
    snprintf(s + strlen(s), size - strlen(s), " %d%%", percent);
  } else {
    snprintf(s + strlen(s), size - strlen(s), " line %zu", pager_bottom().line + 1);
  }
}

/* how many of the arguments are left, which are the files */
static int
options(int argc, char *argv[])
{
  ARGBEGIN
  {
    // ?man -c: Write each screen from the top of a cleared one instead of scrolling.
    case 'c':
      pager.cleared = 1;
      break;
    // ?man -e: Exit after writing the last line of the last file.
    case 'e':
      pager.leave_at_end = 1;
      break;
    // ?man -i: Search without regard to case.
    case 'i':
      pager.icase = 1;
      break;
    // ?man -n number: Take the screen to have this many lines.
    case 'n':
      pager.lines = estrtonum(EARGF(usage()), 1, INT_MAX);
      break;
    // ?man -p command: Carry out the commands on each file as it is first shown.
    case 'p':
      pager.each = EARGF(usage());
      break;
    // ?man -s: Show a run of empty lines as one.
    case 's':
      pager.squeeze = 1;
      break;
    // ?man -t tagstring: Start at the tag, as the file tags has it.
    case 't':
      tag = EARGF(usage());
      break;
    // ?man -u: Show backspaces and carriage returns, without bold or underline.
    case 'u':
      pager.view.raw = 1;
      break;
#if FEATURE_MORE_PLUS_COMMAND
    // ?man -num: The same as -n number. +command is the same as -p command.
    ARGNUM:
      pager.lines = ARGNUMF();
      break;
#endif
    default:
      usage();
  }
  ARGEND
  return argc;
}

/* MORE holds options, taken before those of the command line */
static void
environment_options(char *self)
{
  const char *s = getenv("MORE");
  char       *words, *w, **argv;
  int         argc = 0;

  if (!s || !*s)
    return;
  words        = estrdup(s); /* the options point into it, so it is kept */
  argv         = ereallocarray(NULL, strlen(s) + 2, sizeof(argv[0]));
  argv[argc++] = self;
  for (w = strtok(words, " \t\n"); w; w = strtok(NULL, " \t\n"))
    argv[argc++] = w;
  argv[argc] = NULL;
  options(argc, argv);
  free(argv);
}

// ?man arguments: [file ...]
// ?man Each file is shown a screen at a time, and the row below says which it is
// ?man and how far in. Without files, or for -, the standard input is shown. When
// ?man the output is no terminal, the files are copied to it unchanged, -s aside.
// ?man
// ?man The commands are those of POSIX, and h lists them.
// ?man ## ENVIRONMENT
// ?man MORE
// ?man : Options, taken before those of the command line.
// ?man LINES, COLUMNS
// ?man : The size of the screen, in place of what the terminal says.
// ?man EDITOR
// ?man : The editor of v, vi without one.
#if FEATURE_MORE_KEYMAP
// ?man MOREKEYS
// ?man : Pairs such as x=q: the key typed, and the command it is taken for.
#endif
// ?man ## HISTORY
// ?man More was written at the University of California, Berkeley, in 1978.
int
main(int argc, char *argv[])
{
  static char  *standard[] = {"-", NULL};
  static char **files;
  int           nfiles;

  setlocale(LC_ALL, "");
  pager.view.color = FEATURE_MORE_COLOR;
  pager.fill       = 1;
  environment_options(argv[0]);
  nfiles = options(argc, argv);
  files  = argv + argc - nfiles;
#if FEATURE_MORE_PLUS_COMMAND
  if (nfiles && files[0][0] == '+' && files[0][1]) {
    pager.each = files[0] + 1;
    files++;
    nfiles--;
  }
#endif
  if (!nfiles) {
    if (isatty(0) && !tag)
      usage();
    files  = standard;
    nfiles = 1;
  }
  if (!isatty(1)) {
    int failed = pager_copy(files, nfiles, pager.squeeze);

    return fshut(stdout, "<stdout>") || failed;
  }
#if FEATURE_MORE_KEYMAP
  read_keymap();
#endif
  pager_list(files, nfiles);
  pager_start();
  if (tag) {
    char  *path, *address;
    char **all;

    if (find_tag(tag, &path, &address)) {
      pager_say("%s: no such tag", tag);
      if (pager_step(0))
        pager_leave(1);
    } else {
      /* its file comes before those named, the standard input for none aside */
      all    = ereallocarray(NULL, nfiles + 1, sizeof(all[0]));
      all[0] = path;
      memcpy(all + 1, files, nfiles * sizeof(all[0]));
      pager_list(all, files == standard ? 1 : nfiles + 1);
      if (pager_open(path))
        pager_leave(1);
      if (!tag_address(address))
        pager_say("the tag is not in the file");
      free(address);
      /* the list is kept, so it stays reachable */
      files = all;
      pager_show();
    }
  } else if (pager_step(0)) {
    pager_leave(1);
  }
  pager_loop(&(struct program){status, command});
}
