/* see LICENSE file for copyright and license details */
/* the pager of minix: its commands have names, each bound to the key sequences which give it */
#include <limits.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "pager.h"

#define SMALLEST_PAGE 5
#define BEFORE        2  /* rows shown above what a search finds */
#define NAMES         16 /* the keys of one command which the help lists */

/* what a command does besides what its function does */
enum {
  STICKY  = 1,  /* . does it again */
  COUNTED = 2,  /* without a count it has one */
  ON      = 4,  /* goes on, so not at the end of a file */
  BACK    = 8,  /* goes back, so not at the start of one */
  OVER    = 16, /* from the end or the start it goes to the next file or the one before */
  OF_FILE = 32  /* there is nothing for it to do in the help */
};

enum command {
  BF,
  BL,
  BOT,
  BP,
  BPS,
  BS,
  BSE,
  BSL,
  BSP,
  BSS,
  CHM,
  EDT,
  EXG,
  FF,
  FL,
  FLT,
  FOL,
  FP,
  FPS,
  FS,
  FSE,
  FSL,
  FSP,
  FSS,
  HLP,
  LFT,
  MAR,
  NSE,
  NSR,
  NUM,
  PCT,
  PIP,
  QUI,
  RED,
  REP,
  RGT,
  SHL,
  TOM,
  TOP,
  VIS,
  WRF,
  WRP,
  COMMANDS
};

// ?man yap: look at files a screen at a time, with keys of your own
// ?man arguments: [+command] [file ...]
// ?man Each file is shown a page at a time, and the row below names it, the lines
// ?man shown and the place among the files. Without files the standard input is
// ?man shown. When the output is no terminal, the files are copied to it unchanged.
// ?man
// ?man +command gives the keys of commands to carry out before the first page is
// ?man shown, as `+/word` for the first place of a word.
// ?man ### commands
// ?man A command has a name, and one or more sequences of keys which give it. A
// ?man count may be typed before it. These are the names and the keys they have
// ?man unless YAPKEYS gives others.
// ?man
// ?man fp `space`, bp `-`
// ?man : The next page and the one before, which at an end of a file is in the next
// ?man file or the one before. A count gives the rows of that page. Page down and
// ?man page up do the same.
// ?man fps `z`, bps `Z`
// ?man : The same, and a count sets the size of the page from then on.
// ?man fs `^D`, bs `^B`
// ?man : Scroll half a page, or as many lines as counted.
// ?man fss `d`, bss `b`
// ?man : The same, and a count sets how much that is from then on.
// ?man fl `j` or `enter`, bl `k`
// ?man : A line on or back. With a count, to the line of that number. The arrows up
// ?man and down, and a wheel which the terminal turns into them, do the same.
// ?man top `^` or `g`, bot `$` or `l` or `G`
// ?man : The first line and the last, which Home and End give too.
// ?man pct `%`
// ?man : As far through the file as counted, of a hundred.
// ?man fsl `s`, bsl `S`
// ?man : Skip as many lines as counted.
// ?man fsp `f`, bsp `F`
// ?man : Skip as many pages as counted.
// ?man fse `/`, bse `?`
// ?man : Search on or back for a regular expression, with a `!` before it for a line
// ?man without it, and with none for the last one again. A pattern with no capital
// ?man takes no account of case. What is found is written reversed.
// ?man nse `n`, nsr `r`
// ?man : Search again, and the other way.
// ?man flt `&`
// ?man : Show only the lines with a pattern, or without it after a `!`. An empty
// ?man one shows every line again.
// ?man fol `t`
// ?man : Show the end of the file as it grows, until a key is typed.
// ?man mar `m`, tom `'`, exg `x`
// ?man : Set the mark at this page, go to it, and exchange the two.
// ?man ff `N`, bf `P`
// ?man : The next file and the one before.
// ?man vis `e`
// ?man : Visit a file, `#` being the one before and no name this one again.
// ?man lft `<`, rgt `>`
// ?man : See what is to the left or the right, by half a screen or the count, long
// ?man lines being cut. The arrows left and right do the same.
// ?man wrp `W`
// ?man : Cut long lines at the edge, or fold them again.
// ?man num `#`
// ?man : Number the lines, or not.
// ?man rep `.`
// ?man : Do the last command which moved once more.
// ?man red `^L`
// ?man : Write the screen again.
// ?man wrf `w`
// ?man : Write the file to a new one.
// ?man shl `!`
// ?man : Run a command, where `%` is the name of the file and `!` the last command.
// ?man pip `|`
// ?man : Give the file to a command as its input.
// ?man edt `v`
// ?man : Edit the file.
// ?man chm `X`
// ?man : Change to the keys of YAPKEYS, or back.
// ?man hlp `h`
// ?man : List the keys in use.
// ?man qui `q` or `Q`
// ?man : Quit.
// ?man
// ?man At a prompt the line is edited as in the shell, and the arrows up and down
// ?man give the earlier ones back.
static const struct {
  char        name[4];
  int         flags;
  const char *what;
} commands[COMMANDS] = {
    [BF]  = {"bf", STICKY | COUNTED | OF_FILE, "previous file"},
    [BL]  = {"bl", STICKY, "a line back, or to the line counted"},
    [BOT] = {"bot", STICKY, "to the last line"},
    [BP]  = {"bp", STICKY | BACK | OVER, "previous page"},
    [BPS] = {"bps", STICKY | BACK | OVER, "previous page, a count sets its size"},
    [BS]  = {"bs", STICKY | BACK, "scroll back"},
    [BSE] = {"bse", COUNTED, "search back for a pattern, ! for lines without it"},
    [BSL] = {"bsl", STICKY | COUNTED | BACK, "skip lines back"},
    [BSP] = {"bsp", STICKY | COUNTED | BACK, "skip pages back"},
    [BSS] = {"bss", STICKY | BACK, "scroll back, a count sets by how much"},
    [CHM] = {"chm", 0, "change to the other keys"},
    [EDT] = {"edt", OF_FILE, "edit the file"},
    [EXG] = {"exg", STICKY, "exchange this page with the mark"},
    [FF]  = {"ff", STICKY | COUNTED | OF_FILE, "next file"},
    [FL]  = {"fl", STICKY, "a line on, or to the line counted"},
    [FLT] = {"flt", OF_FILE, "show only the lines with a pattern, none for all"},
    [FOL] = {"fol", OF_FILE, "show the end of a file as it grows"},
    [FP]  = {"fp", STICKY | ON | OVER, "next page"},
    [FPS] = {"fps", STICKY | ON | OVER, "next page, a count sets its size"},
    [FS]  = {"fs", STICKY | ON, "scroll on"},
    [FSE] = {"fse", COUNTED, "search on for a pattern, ! for lines without it"},
    [FSL] = {"fsl", STICKY | COUNTED | ON, "skip lines on"},
    [FSP] = {"fsp", STICKY | COUNTED | ON, "skip pages on"},
    [FSS] = {"fss", STICKY | ON, "scroll on, a count sets by how much"},
    [HLP] = {"hlp", 0, "this"},
    [LFT] = {"lft", STICKY, "see what is to the left"},
    [MAR] = {"mar", 0, "set the mark here"},
    [NSE] = {"nse", STICKY | COUNTED, "search again"},
    [NSR] = {"nsr", STICKY | COUNTED, "search again the other way"},
    [NUM] = {"num", 0, "number the lines, or not"},
    [PCT] = {"pct", STICKY, "as far through as counted, of a hundred"},
    [PIP] = {"pip", OF_FILE, "give the file to a command"},
    [QUI] = {"qui", 0, "quit"},
    [RED] = {"red", 0, "write the screen again"},
    [REP] = {"rep", 0, "the last command again"},
    [RGT] = {"rgt", STICKY, "cut long lines and see what is to the right"},
    [SHL] = {"shl", OF_FILE, "run a command, % being the file and ! the last one"},
    [TOM] = {"tom", 0, "to the mark"},
    [TOP] = {"top", STICKY, "to the first line"},
    [VIS] = {"vis", OF_FILE, "visit a file, # for the one before"},
    [WRF] = {"wrf", OF_FILE, "write the file to a new one"},
    [WRP] = {"wrp", 0, "cut long lines, or fold them"},
};

/* name=keys, and so on: the form of YAPKEYS */
static const char standard_keys[] =
    "bf=P:bl=k:bl=^K:bl=^[[A:bl=^[OA:bot=l:bot=$:bot=^[[F:bot=^[OF:bot=^[[4~:"
    "bp=-:bp=^[[5~:bs=^B:bse=?:bsl=S:bsp=F:chm=X:edt=v:exg=x:ff=N:"
    "fl=^J:fl=^M:fl=j:fl=^[[B:fl=^[OB:flt=&:fol=t:fp= :fp=^[[6~:fs=^D:fse=/:"
    "fsl=s:fsp=f:hlp=h:lft=<:lft=^[[D:lft=^[OD:nse=n:nsr=r:num=#:pct=%:"
    "red=^L:rep=.:rgt=>:rgt=^[[C:rgt=^[OC:bps=Z:bss=b:fps=z:fss=d:shl=!:tom=':"
    "top=\\^:top=g:bot=G:top=^[[H:top=^[OH:top=^[[1~:vis=e:wrf=w:qui=q:qui=Q:mar=m:pip=|:wrp=W";

struct binding {
  char         keys[10];
  enum command command;
};

struct keys {
  struct binding *bound;
  size_t          n;
};

static struct keys keys, other;
static int         cflag, qflag;
static long        scroll; /* what the scrolls move by, half a page when 0 */
static struct mark mark;
static int         direction; /* of the last search, 0 before one */

static void
usage(void)
{
  eprintf("usage: %s [-cnqu] [-FNS] [-num] [+command] [file ...]\n", argv0);
}

/* keys */

/* name=keys:name=keys and so on, where ^ makes a control character and a backslash takes the
 * next one as it is. NULL, or what is wrong */
static const char *
read_keys(const char *s, struct keys *k)
{
  static char why[128];

  while (*s) {
    const char    *name = s, *wrong = NULL;
    struct binding b   = {0};
    size_t         len = strcspn(s, "="), n = 0, i;
    int            c, command;

    if (!s[len])
      wrong = "syntax error";
    for (s += len + !!s[len]; *s && *s != ':'; s++) {
      c = (unsigned char)*s;
      if ((c == '^' || c == '\\') && s[1]) {
        s++;
        c = c == '\\' ? (unsigned char)*s : *s == '?' ? 0x7f : *s & 0x1f;
      }
      if (n < sizeof(b.keys) - 1)
        b.keys[n++] = c;
      else
        wrong = "key sequence too long";
    }
    s += *s == ':';
    for (command = 0; command < COMMANDS; command++)
      if (strlen(commands[command].name) == len && !memcmp(commands[command].name, name, len))
        break;
    if (command == COMMANDS || !n)
      wrong = "no such command";
    b.command = command;
    /* a sequence which starts another would hide it */
    for (i = 0; !wrong && i < k->n; i++)
      if (!strncmp(k->bound[i].keys, b.keys, MIN(strlen(k->bound[i].keys), n)))
        wrong = "its keys start those of another";
    if (wrong) {
      snprintf(why, sizeof(why), "%.*s: %s", (int)MIN(len, 32), name, wrong);
      return why;
    }
    k->bound         = ereallocarray(k->bound, k->n + 1, sizeof(k->bound[0]));
    k->bound[k->n++] = b;
  }
  return NULL;
}

static void
change_keys(void)
{
  struct keys k = keys;

  keys  = other;
  other = k;
}

/* the command which the keys from this one on give, COMMANDS when they give none */
static enum command
bound(int key)
{
  char   s[sizeof(keys.bound->keys)] = "";
  size_t n                           = 0, i;

  while (key > 0 && key < 256 && n < sizeof(s) - 1) {
    int more = 0;

    s[n++] = key;
    /* a special key sends its whole sequence at once */
    if (key == '\033')
      n += tty_escape(s + n, sizeof(s) - n);
    for (i = 0; i < keys.n; i++) {
      if (!strcmp(keys.bound[i].keys, s))
        return keys.bound[i].command;
      more |= !strncmp(keys.bound[i].keys, s, n);
    }
    if (!more || key == '\033')
      break;
    key = pager_key();
  }
  return COMMANDS;
}

/* help */

static const char *
key_name(const char *s)
{
  static const struct {
    const char *keys, *name;
  } named[] = {
      {" ", "space"},      {"\r", "enter"},     {"\n", "enter"},     {"\033[A", "up"},
      {"\033OA", "up"},    {"\033[B", "down"},  {"\033OB", "down"},  {"\033[C", "right"},
      {"\033OC", "right"}, {"\033[D", "left"},  {"\033OD", "left"},  {"\033[H", "home"},
      {"\033OH", "home"},  {"\033[1~", "home"}, {"\033[F", "end"},   {"\033OF", "end"},
      {"\033[4~", "end"},  {"\033[5~", "pgup"}, {"\033[6~", "pgdn"},
  };
  static char spelled[2 * sizeof(keys.bound->keys)];
  size_t      i, n = 0;

  for (i = 0; i < LEN(named); i++)
    if (!strcmp(s, named[i].keys))
      return named[i].name;
  for (; *s; s++) {
    if ((unsigned char)*s < ' ' || *s == 0x7f) {
      spelled[n++] = '^';
      spelled[n++] = *s ^ 0x40;
    } else {
      spelled[n++] = *s;
    }
  }
  spelled[n] = '\0';
  return spelled;
}

/* what the keys in use do */
static void
help(void)
{
  static char *s;
  size_t       size, i;
  FILE        *f;
  int          c;

  free(s);
  s = NULL;
  if (!(f = open_memstream(&s, &size))) {
    pager_say("help: out of memory");
    return;
  }
  fputs("Commands of yap, each after a count where one makes sense\n\n", f);
  for (c = 0; c < COMMANDS; c++) {
    char listed[NAMES][16];
    int  n = 0, j, width = 0;

    for (i = 0; i < keys.n && n < NAMES; i++) {
      const char *name = key_name(keys.bound[i].keys);

      if ((int)keys.bound[i].command != c)
        continue;
      for (j = 0; j < n && strcmp(listed[j], name); j++)
        ;
      if (j < n)
        continue;
      snprintf(listed[n++], sizeof(listed[0]), "%s", name);
      width += fprintf(f, " %s", name);
    }
    if (n)
      fprintf(f, "%*s %s\n", MAX(22 - width, 1), "", commands[c].what);
  }
  if (fclose(f))
    pager_say("help: out of memory");
  else
    pager_help(s);
}

/* moving */

static void
bottom(void)
{
  /* with one empty row after the last, which says that it is the last */
  pager_jump(pager_up(pager_last(), MAX(pager_rows() - 2, 0)));
}

static void
go_line(long line)
{
  if (line < 1)
    line = 1;
  if (pager_has(line - 1))
    pager_jump((struct place){line - 1, 0});
  else
    bottom();
}

/* the next page starts with the last row of this one */
static void
page_on(long rows)
{
  long n = MAX(rows - 1, 1);

  if (cflag)
    pager_forward(n, 1);
  else
    pager_jump(pager_down(pager_top(), n));
}

static void
skip_pages(long pages, int back)
{
  long n = MAX(pager_rows() - 1, 1);

  while (pages-- >= 0 && !(back ? pager_at_start() : pager_at_end()))
    pager_place(back ? pager_up(pager_top(), n) : pager_down(pager_top(), n));
  pager_redraw();
}

/* columns to the right of where it is, which is to the left when less than 0 */
static void
shift(long columns)
{
  if (columns < 0 && !(pager.view.chop && pager.view.left)) {
    pager_bell();
    return;
  }
  pager.view.chop = 1;
  pager.view.left = MAX(pager.view.left + columns, 0);
  pager_relayout();
}

/* searching */

static void
search(int back, long count)
{
  size_t from = back ? pager_top().line : pager_bottom().line;
  size_t found;

  if (!pager_search(from, back, count, &found))
    pager_jump(pager_up((struct place){found, 0}, BEFORE));
  else
    pager_redraw(); /* what is on the screen already is still to be marked */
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
  if (*s && pager_pattern(s, invert))
    return;
  direction = back ? -1 : 1;
  search(back, count);
}

/* commands */

/* the count of z and Z is the size of the page from then on */
static long
page_size(long count)
{
  return count ? MIN(MAX(count, SMALLEST_PAGE), pager_rows()) : pager_rows();
}

/* at the end of a file, or the start */
static void
leave_file(int on)
{
  if (on) {
    if (!pager_file(1) || pager_step(1))
      pager_leave(pager.status);
  } else if (pager_file(-1) && !pager_step(-1)) {
    bottom();
  } else {
    pager_bell();
  }
}

static void
act(enum command c, long count)
{
  static enum command last = COMMANDS;
  static long         last_count;
  int                 flags = commands[c].flags;
  const char         *s;
  long                n;

  if ((flags & ON && pager_at_end()) || (flags & BACK && pager_at_start())) {
    if (pager_helping()) {
      if (flags & ON)
        pager_leave_help();
    } else if (flags & OVER && !qflag) {
      leave_file(flags & ON);
    }
    return;
  }
  if (flags & STICKY) {
    last       = c;
    last_count = count;
  }
  if (!count && flags & COUNTED)
    count = 1;
  switch (c) {
    case FPS:
    case BPS:
      if (count)
        pager_set_page(MIN(MAX(count, SMALLEST_PAGE), INT_MAX));
      count = 0;
      /* fallthrough */
    case FP:
    case BP:
      if (c == FP || c == FPS)
        page_on(page_size(count));
      else
        pager_jump(pager_up(pager_top(), MAX(page_size(count) - 1, 1)));
      break;
    case FL:
      if (count)
        go_line(count);
      else
        pager_forward(1, 1);
      break;
    case BL:
      if (count)
        go_line(count);
      else
        pager_backward(1);
      break;
    case FSS:
    case BSS:
      if (count)
        scroll = count;
      count = 0;
      /* fallthrough */
    case FS:
    case BS:
      n = count ? count : scroll ? scroll : MAX(pager_rows() / 2, 1);
      n = MIN(n, pager_rows());
      if (c == FS || c == FSS)
        pager_forward(n, 1);
      else
        pager_backward(n);
      break;
    case FSL:
      n = MIN(count, LONG_MAX / 2) + pager_rows() - 1;
      pager_jump(pager_up(pager_down(pager_bottom(), n), pager_rows() - 1));
      break;
    case BSL:
      pager_jump(pager_up(pager_top(), MIN(count, LONG_MAX / 2) + pager_rows() - 1));
      break;
    case FSP:
    case BSP:
      skip_pages(count, c == BSP);
      break;
    case TOP:
      go_line(1);
      break;
    case BOT:
      bottom();
      break;
    case PCT:
      go_line(pager_line_at(MIN(count, 100)) + 1);
      break;
    case LFT:
    case RGT:
      n = count ? count : MAX(pager.view.columns / 2, 1);
      shift(c == LFT ? -n : n);
      break;
    case FSE:
    case BSE:
      new_search(c == BSE, count);
      break;
    case NSE:
    case NSR:
      if (direction)
        search((direction < 0) != (c == NSR), count);
      else
        pager_say("no previous pattern");
      break;
    case FLT:
      if ((s = pager_argument("&")))
        pager_filter(s + (*s == '!'), *s == '!');
      break;
    case FOL:
      pager_follow();
      break;
    case MAR:
      pager_mark(&mark, pager_top());
      break;
    case TOM:
    case EXG:
      if (!pager_marked(&mark)) {
        pager_say("no mark");
      } else {
        struct place to = mark.at;

        if (c == EXG)
          pager_mark(&mark, pager_top());
        pager_jump(to);
      }
      break;
    case VIS:
      if ((s = pager_argument("Filename: ")))
        pager_examine(s);
      break;
    case FF:
      if (pager_step(count))
        pager_say("no such next file");
      break;
    case BF:
      if (pager_step(-count))
        pager_say("no such previous file");
      break;
    case EDT:
      pager_edit();
      break;
    case WRF:
      if ((s = pager_argument("Filename: ")) && *s)
        pager_save(s);
      break;
    case SHL:
      if ((s = pager_argument("!")) && *s)
        pager_shell(s);
      break;
    case PIP:
      if ((s = pager_argument("|")) && *s)
        pager_pipe(s);
      break;
    case NUM:
      pager.numbers = !pager.numbers;
      pager_relayout();
      break;
    case WRP:
      pager.view.chop = !pager.view.chop;
      pager.view.left = 0;
      pager_relayout();
      break;
    case REP:
      if (last == COMMANDS)
        pager_say("no previous command");
      else
        act(last, last_count);
      break;
    case RED:
      pager_redraw();
      break;
    case CHM:
      if (other.n)
        change_keys();
      else
        pager_say("no other keys");
      break;
    case HLP:
      help();
      break;
    case QUI:
      if (pager_helping())
        pager_leave_help();
      else
        pager_leave(pager.status);
      break;
    case COMMANDS:
      break;
  }
}

static void
command(int key, long count)
{
  enum command c = bound(key);
  size_t       i;

  if (c != COMMANDS) {
    if (pager_helping() && commands[c].flags & OF_FILE)
      pager_bell();
    else
      act(c, count);
    return;
  }
  for (i = 0; i < keys.n && keys.bound[i].command != HLP; i++)
    ;
  if (i < keys.n)
    pager_say("type %s for help", key_name(keys.bound[i].keys));
  else
    pager_say("unknown command");
}

/* the row below */

static const char *
base(const char *path)
{
  const char *s = strrchr(path, '/');

  return strcmp(path, "-") ? s ? s + 1 : path : "standard-input";
}

static void
status(char *s, size_t size, const char *message)
{
  int start = pager_at_start(), end = pager_at_end();
  int percent;

  snprintf(s, size, "%s", pager_helping() ? "help, q leaves it" : base(pager_name()));
  if (pager_has(0))
    snprintf(
        s + strlen(s), size - strlen(s), ", %zu-%zu", pager_top().line + 1, pager_bottom().line + 1
    );
  if (message) {
    snprintf(s + strlen(s), size - strlen(s), " %s", message);
    return;
  }
  if (start)
    snprintf(
        s + strlen(s),
        size - strlen(s),
        pager_file(-1) ? " (Previous: %s" : " (Top",
        pager_file(-1) ? base(pager_file(-1)) : ""
    );
  if (end) {
    snprintf(s + strlen(s), size - strlen(s), start ? ", " : " (");
    snprintf(
        s + strlen(s),
        size - strlen(s),
        pager_file(1) ? "Next: %s" : "Bottom",
        pager_file(1) ? base(pager_file(1)) : ""
    );
  }
  if (start || end)
    snprintf(s + strlen(s), size - strlen(s), ")");
  else if ((percent = pager_percent(pager_bottom().line)) >= 0)
    snprintf(s + strlen(s), size - strlen(s), " (%d%%)", percent);
  if (pager.view.chop && pager.view.left)
    snprintf(s + strlen(s), size - strlen(s), " column %d", pager.view.left + 1);
  if (pager_filtered())
    snprintf(s + strlen(s), size - strlen(s), " &%s", pager_filtered());
}

/* how many of the arguments are left, which are the files */
static int
options(int argc, char *argv[])
{
  ARGBEGIN
  {
    // ?man -c: Scroll on to the next page instead of writing it on a cleared screen.
    case 'c':
      cflag         = 1;
      pager.cleared = 0;
      break;
    // ?man -n: Show the escape sequences in a file as the characters they are.
    case 'n':
      pager.view.color = 0;
      break;
    // ?man -q: Stay in a file at its ends instead of going on to the next.
    case 'q':
      qflag = 1;
      break;
    // ?man -u: Do not underline.
    case 'u':
      pager.view.underline = 0;
      break;
    // ?man -F: Write a lone file which fits on the screen as it is, and exit.
    case 'F':
      pager.leave_if_fits = 1;
      break;
    // ?man -N: Number the lines.
    case 'N':
      pager.numbers = 1;
      break;
    // ?man -S: Cut long lines at the edge instead of folding them.
    case 'S':
      pager.view.chop = 1;
      break;
    // ?man -num: The rows of a page, at least five.
    ARGNUM:
      pager_set_page(MAX(ARGNUMF(), SMALLEST_PAGE));
      break;
    default:
      usage();
  }
  ARGEND
  return argc;
}

/* YAP holds options, with their - or without it */
static void
environment_options(char *self)
{
  const char *s = getenv("YAP");
  char       *word, *argv[3];

  if (!s || !*s || !strcmp(s, "-"))
    return;
  s += *s == '-';
  word    = emalloc(strlen(s) + 2);
  word[0] = '-';
  strcpy(word + 1, s);
  argv[0] = self;
  argv[1] = word;
  argv[2] = NULL;
  options(2, argv);
  free(word);
}

// ?man ## ENVIRONMENT
// ?man YAP
// ?man : Options, taken before those of the command line.
// ?man YAPKEYS
// ?man : Keys to use in place of the usual ones, as name=keys:name=keys. X changes
// ?man between the two. ^ before a character makes it a control character and a
// ?man backslash takes the next one as it is.
// ?man LINES, COLUMNS
// ?man : The size of the screen, in place of what the terminal says.
// ?man EDITOR
// ?man : The editor of v, vi without one.
// ?man ## HISTORY
// ?man Yap was written by Ceriel Jacobs and came with Minix.
int
main(int argc, char *argv[])
{
  static char *standard[] = {"-", NULL};
  const char  *mine       = getenv("YAPKEYS");
  const char  *wrong;
  char       **files;
  int          nfiles;

  setlocale(LC_ALL, "");
  pager.cleared   = 1;
  pager.alternate = 1;
  pager.highlight = 1;
  pager.smartcase = 1;
  pager.empty     = "~";
  environment_options(argv[0]);
  nfiles = options(argc, argv);
  files  = argv + argc - nfiles;
  if (nfiles && files[0][0] == '+') {
    pager_feed(files[0] + 1);
    files++;
    nfiles--;
  }
  if (!nfiles) {
    if (isatty(0))
      usage();
    files  = standard;
    nfiles = 1;
  }
  if (!isatty(1)) {
    int failed = pager_copy(files, nfiles, 0);

    return fshut(stdout, "<stdout>") || failed;
  }
  if ((wrong = read_keys(standard_keys, &keys)))
    eprintf("%s\n", wrong);
  pager_list(files, nfiles);
  pager_start();
  if (mine && *mine) {
    if ((wrong = read_keys(mine, &other))) {
      pager_say("YAPKEYS: %s", wrong);
      free(other.bound);
      other = (struct keys){0};
    } else {
      change_keys();
    }
  }
  if (pager_step(0))
    pager_leave(1);
  pager_loop(&(struct program){status, command});
}
