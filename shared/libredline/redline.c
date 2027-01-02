/* see license file for copyright and license details */

// redline: a line editor for a terminal, after linenoise. the line, the history, the candidates of
// completion and what is drawn live in buffers that are kept and grown, so that editing allocates
// nothing once they are large enough

#include "../source.h"
#include "redline.h"
#include "../utf.h"
#include "../util.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <wchar.h>

// of XSI, which what the build asks of the headers leaves out
int wcwidth(wchar_t);

#define IN  STDIN_FILENO
#define OUT STDERR_FILENO

#define HISTORY_LEN     100
#define COLUMNS_MIN     20
#define COLUMNS_DEFAULT 80
#define TABSTOP         8
#define LIST_ASK        100 // candidates shown without asking first
// how long a terminal gets to answer where its cursor is
#define CURSOR_REPLY_MS 300
// a row no line reaches
#define NO_ROW ((size_t)-1)

#define KEY_CTRL(c) ((c) & 0x1f)
#define ESC         0x1b
#define DEL         0x7f
#define ZWJ         0x200d

// what readkey returns besides the bytes
enum {
  KEY_UP = 256,
  KEY_DOWN,
  KEY_LEFT,
  KEY_RIGHT,
  KEY_HOME,
  KEY_END,
  KEY_DELETE,
  KEY_WORDLEFT,
  KEY_WORDRIGHT,
  KEY_WORDDELETE,
  KEY_WORDRUBOUT,
  KEY_UNKNOWN,
};

// bytes that are kept and grown, with a NUL after them
struct line {
  char  *s;
  size_t len, cap;
};

// what a key leaves of the line
enum { MORE, ACCEPT, GIVE_UP, INTERRUPT };

// where on the screen, counted from the start of the prompt
struct at {
  size_t row, col;
};

// the candidates of a completion: their bytes in one buffer and where each starts
struct redlineCompletions {
  struct line text;
  size_t     *at;
  size_t      len, cap;
};

static struct {
  struct line text;
  size_t      pos;        // the cursor, in bytes of text
  size_t      row;        // the row of the cursor in what is drawn
  size_t      cols, rows; // of the terminal, rows 0 when it does not say
  int         stale;      // what is drawn is behind the text
  const char *prompt;     // what stands before the text now
  int         back;       // how many lines back in the history the text is from, 0 for the new one
} ed;

// a ring, so that a full history reuses the room of its oldest line
static struct {
  struct line *line;
  int          size, start, len;
} hist = {NULL, HISTORY_LEN, 0, 0};

static struct line               draft; // the new line while one of the history is shown
static struct line               killed;
static struct line               out;
static struct line               query, label;
static struct redlineCompletions comps;
static redlineCompleter         *completer;
static int (*interrupted)(void);
static struct termios        cooked;
static struct sigaction      oldwinch;
static volatile sig_atomic_t winched;
static int                   failure; // the errno that ends the line

// replace cut bytes at at with the n of s, which is not in l
static int
splice(struct line *l, size_t at, size_t cut, const char *s, size_t n)
{
  size_t len = l->len - cut + n;

  if (len + 1 > l->cap) {
    size_t cap = l->cap ? l->cap : 64;
    char  *p;

    while (cap < len + 1)
      cap *= 2;
    if (!(p = realloc(l->s, cap))) {
      failure = ENOMEM;
      return -1;
    }
    l->s   = p;
    l->cap = cap;
  }
  if (at + cut < l->len)
    memmove(l->s + at + n, l->s + at + cut, l->len - at - cut);
  if (n)
    memcpy(l->s + at, s, n);
  l->len    = len;
  l->s[len] = '\0';
  return 0;
}

static int
set(struct line *l, const char *s, size_t n)
{
  return splice(l, 0, l->len, s, n);
}

static int
append(struct line *l, const char *s, size_t n)
{
  return splice(l, l->len, 0, s, n);
}

static void
puts_out(const char *s)
{
  append(&out, s, strlen(s));
}

// ESC [ n final
static void
move_out(size_t n, char final)
{
  char seq[32];

  if (n) {
    snprintf(seq, sizeof(seq), "\033[%zu%c", n, final);
    puts_out(seq);
  }
}

static void
flush_out(void)
{
  if (out.len && writeall(OUT, out.s, out.len) <= 0)
    failure = errno;
  out.len = 0;
}

static void
say(const char *s)
{
  out.len = 0;
  puts_out(s);
  flush_out();
}

static size_t
decode(const char *s, size_t len, Rune *r)
{
  size_t n = charntorune(r, s, len);

  if (!n) {
    *r = Runeerror;
    n  = 1;
  }
  return n;
}

static size_t
runewidth(Rune r)
{
  int w;

  if (r < 0x300)
    return r >= 0x20 && !(r >= DEL && r < 0xa0);
  w = wcwidth(r);
  return w < 0 ? 1 : w;
}

// whether r is drawn as part of the character before it
static int
joins(Rune r)
{
  return r >= 0x300 && (runewidth(r) == 0 || (r >= 0x1f3fb && r <= 0x1f3ff));
}

static size_t
rune_start(const char *s, size_t at)
{
  do
    at--;
  while (at && (s[at] & 0xc0) == 0x80);
  return at;
}

// the end of the character, with what joins it, that starts at at
static size_t
next_char(size_t at)
{
  Rune r;
  int  joiner = 0;

  if (at >= ed.text.len)
    return ed.text.len;
  at += decode(ed.text.s + at, ed.text.len - at, &r);
  while (at < ed.text.len) {
    size_t n = decode(ed.text.s + at, ed.text.len - at, &r);

    if (!joiner && !joins(r))
      break;
    joiner = r == ZWJ;
    at += n;
  }
  return at;
}

static size_t
prev_char(size_t at)
{
  if (!at)
    return 0;
  at = rune_start(ed.text.s, at);
  while (at) {
    size_t before = rune_start(ed.text.s, at);
    Rune   r, prev;

    decode(ed.text.s + at, ed.text.len - at, &r);
    decode(ed.text.s + before, ed.text.len - before, &prev);
    if (!joins(r) && prev != ZWJ)
      break;
    at = before;
  }
  return at;
}

static int
isblankbyte(char c)
{
  return c == ' ' || c == '\t';
}

static size_t
word_left(size_t at)
{
  while (at && isblankbyte(ed.text.s[at - 1]))
    at = prev_char(at);
  while (at && !isblankbyte(ed.text.s[at - 1]))
    at = prev_char(at);
  return at;
}

static size_t
word_right(size_t at)
{
  while (at < ed.text.len && isblankbyte(ed.text.s[at]))
    at = next_char(at);
  while (at < ed.text.len && !isblankbyte(ed.text.s[at]))
    at = next_char(at);
  return at;
}

// the length of the terminal sequence at s, which takes no room on the screen
static size_t
escape_len(const char *s, size_t len)
{
  size_t i = 2;

  if (len < 2)
    return len;
  if (s[1] == '[') {
    while (i < len && (s[i] < '@' || s[i] > '~'))
      i++;
    return i < len ? i + 1 : len;
  }
  if (s[1] == ']') { // a title: ends at a bell or ESC backslash
    while (i < len && s[i] != '\a' && !(s[i] == ESC && i + 1 < len && s[i + 1] == '\\'))
      i++;
    return i < len ? i + (s[i] == ESC ? 2 : 1) : len;
  }
  return 2;
}

// move at over the len bytes of s on a screen cols wide, as the terminal does, up to where row stop
// begins. returns how many bytes that took
static size_t
walk(const char *s, size_t len, size_t cols, struct at *at, size_t stop)
{
  size_t i = 0;

  while (i < len && at->row < stop) {
    unsigned char c = s[i];

    if (c == '\n') {
      at->row++;
      at->col = 0;
      i++;
    } else if (c == '\r') {
      at->col = 0;
      i++;
    } else if (c == ESC) {
      i += escape_len(s + i, len - i);
    } else if (c == '\t') {
      at->col = (at->col / TABSTOP + 1) * TABSTOP;
      if (at->col > cols)
        at->col = cols;
      i++;
    } else if (c < 0x20 || c == DEL) {
      i++;
    } else {
      Rune   r;
      size_t w;

      size_t n = decode(s + i, len - i, &r);

      w = runewidth(r);
      if (at->col + w > cols) {
        at->col = 0;
        if (++at->row >= stop)
          break;
      }
      at->col += w;
      i += n;
    }
  }
  return i;
}

// add s to what is sent, with the returns a newline needs
static void
emit(const char *s, size_t len)
{
  const char *nl;

  while ((nl = memchr(s, '\n', len))) {
    append(&out, s, nl - s);
    puts_out("\r\n");
    len -= nl - s + 1;
    s = nl + 1;
  }
  append(&out, s, len);
}

// send what of s falls in the rows from first to last, at having what came before it
static void
emit_rows(const char *s, size_t len, struct at *at, size_t first, size_t last)
{
  size_t from = walk(s, len, ed.cols, at, first), n;

  n = walk(s + from, len - from, ed.cols, at, last == NO_ROW ? NO_ROW : last + 1);
  // the newline that ends the last row would scroll the first one away
  if (n && at->row > last && s[from + n - 1] == '\n')
    n--;
  emit(s + from, n);
}

// draw the prompt and the text from the top of what was drawn. of a line taller than the terminal,
// the rows around the cursor: the cursor cannot be moved to what has scrolled away
static void
draw(void)
{
  struct at cur  = {0, 0}, end;
  struct at at   = {0, 0};
  size_t    next = 1, plen = strlen(ed.prompt), first = 0, last = NO_ROW;
  int       full;

  walk(ed.prompt, plen, ed.cols, &cur, NO_ROW);
  walk(ed.text.s, ed.pos, ed.cols, &cur, NO_ROW);
  end = cur;
  walk(ed.text.s + ed.pos, ed.text.len - ed.pos, ed.cols, &end, NO_ROW);
  if (ed.pos < ed.text.len) {
    Rune r;

    decode(ed.text.s + ed.pos, ed.text.len - ed.pos, &r);
    next = runewidth(r);
  }
  if (cur.col + next > ed.cols) {
    cur.row++;
    cur.col = 0;
  }

  // a full last row leaves the cursor on it until something more is written
  full = end.col == ed.cols;
  end.row += full;
  if (ed.rows && end.row >= ed.rows) {
    first = cur.row >= ed.rows ? cur.row - ed.rows + 1 : 0;
    last  = first + ed.rows - 1;
  }

  out.len = 0;
  move_out(ed.row, 'A');
  puts_out("\r\033[J");
  emit_rows(ed.prompt, plen, &at, first, last);
  emit_rows(ed.text.s, ed.text.len, &at, first, last);
  if (full && end.row <= last)
    puts_out("\r\n");
  move_out((end.row < last ? end.row : last) - cur.row, 'A');
  puts_out("\r");
  move_out(cur.col, 'C');
  ed.row   = cur.row - first;
  ed.stale = 0;
  flush_out();
}

static int
pending(void)
{
  struct pollfd p = {IN, POLLIN, 0};

  return poll(&p, 1, 0) > 0;
}

// draw, unless more was typed already: pasting a line draws it once, not once a byte
static void
refresh(void)
{
  if (pending())
    ed.stale = 1;
  else
    draw();
}

static void
move_to(size_t pos)
{
  if (pos != ed.pos) {
    ed.pos = pos;
    refresh();
  }
}

static void
insert(const char *s, size_t n)
{
  if (!splice(&ed.text, ed.pos, 0, s, n)) {
    ed.pos += n;
    refresh();
  }
}

// remove text between from and to, keeping it for a later ^Y when asked
static void
erase(size_t from, size_t to, int keep)
{
  if (from == to)
    return;
  if (keep)
    set(&killed, ed.text.s + from, to - from);
  splice(&ed.text, from, to - from, NULL, 0);
  ed.pos = from;
  refresh();
}

static void
reverse(char *a, char *b)
{
  while (a < b) {
    char c = *a;

    *a++ = *--b;
    *b   = c;
  }
}

static void
transpose(void)
{
  size_t b = ed.pos < ed.text.len ? ed.pos : prev_char(ed.pos);
  size_t a, c;

  if (!b)
    return;
  a = prev_char(b);
  c = next_char(b);
  reverse(ed.text.s + a, ed.text.s + b);
  reverse(ed.text.s + b, ed.text.s + c);
  reverse(ed.text.s + a, ed.text.s + c);
  ed.pos = c;
  refresh();
}

static struct line *
entry(int i)
{
  return &hist.line[(hist.start + i) % hist.size];
}

int
redlineHistoryAdd(const char *s)
{
  struct line *l;

  if (!hist.size)
    return 0;
  if (!hist.line && !(hist.line = calloc(hist.size, sizeof(*hist.line))))
    return -1;
  if (hist.len && !strcmp(entry(hist.len - 1)->s, s))
    return 0;
  l = entry(hist.len < hist.size ? hist.len : 0);
  if (set(l, s, strlen(s)) < 0) {
    errno = ENOMEM;
    return -1;
  }
  if (hist.len < hist.size)
    hist.len++;
  else
    hist.start = (hist.start + 1) % hist.size;
  return 0;
}

int
redlineHistorySetMaxLen(int size)
{
  struct line *lines = NULL;
  int          drop;

  if (size < 0)
    size = 0;
  if (hist.line) {
    if (size && !(lines = calloc(size, sizeof(*lines))))
      return -1;
    drop = hist.len > size ? hist.len - size : 0;
    for (int i = 0; i < hist.len; i++) {
      if (i < drop)
        free(entry(i)->s);
      else
        lines[i - drop] = *entry(i);
    }
    free(hist.line);
    hist.line  = lines;
    hist.start = 0;
    hist.len -= drop;
  }
  hist.size = size;
  return 0;
}

const char *
redlineHistoryGet(int i)
{
  return i >= 0 && i < hist.len ? entry(i)->s : NULL;
}

int
redlineHistoryLen(void)
{
  return hist.len;
}

// put the text back where it came from, so that going there again finds what was typed
static void
stash(void)
{
  struct line *l = ed.back ? entry(hist.len - ed.back) : &draft;

  if (l->len != ed.text.len || memcmp(l->s, ed.text.s, l->len))
    set(l, ed.text.s, ed.text.len);
}

static void
browse(int delta)
{
  const struct line *l;
  int                to = ed.back + delta;

  if (to < 0 || to > hist.len)
    return;
  stash();
  ed.back = to;
  l       = to ? entry(hist.len - to) : &draft;
  set(&ed.text, l->s, l->len);
  ed.pos = ed.text.len;
  refresh();
}

static void
sigwinch(int sig)
{
  winched = 1;
  if (oldwinch.sa_handler != SIG_DFL && oldwinch.sa_handler != SIG_IGN)
    oldwinch.sa_handler(sig);
}

static int
raw_on(void)
{
  struct termios   raw;
  struct sigaction sa;

  if (tcgetattr(IN, &cooked) < 0)
    return -1;
  raw = cooked;
  // output processing stays: what a background job writes meanwhile keeps its lines
  raw.c_iflag &= ~(BRKINT | ICRNL | INPCK | ISTRIP);
  raw.c_cflag |= CS8;
  raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
  raw.c_cc[VMIN]  = 1;
  raw.c_cc[VTIME] = 0;
  // drain, not flush: what was typed ahead of the prompt is kept
  if (tcsetattr(IN, TCSADRAIN, &raw) < 0)
    return -1;
  memset(&sa, 0, sizeof(sa));
  sa.sa_handler = sigwinch;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGWINCH, &sa, &oldwinch);
  return 0;
}

static void
raw_off(void)
{
  tcsetattr(IN, TCSADRAIN, &cooked);
  sigaction(SIGWINCH, &oldwinch, NULL);
}

// the column the terminal says its cursor is in, or -1
static int
cursor_column(void)
{
  struct pollfd p = {IN, POLLIN, 0};
  char          buf[32];
  int           row, col;
  size_t        i = 0;

  say("\033[6n");
  // a terminal that never answers, as on a serial line with nothing there, must not stop the shell
  while (i < sizeof(buf) - 1 && poll(&p, 1, CURSOR_REPLY_MS) == 1 && read(IN, buf + i, 1) == 1) {
    if (buf[i] == 'R')
      break;
    i++;
  }
  buf[i] = '\0';
  return sscanf(buf, "\033[%d;%d", &row, &col) == 2 ? col : -1;
}

static size_t
columns(void)
{
  const int     fds[] = {OUT, IN, STDOUT_FILENO};
  struct pollfd ahead = {IN, POLLIN, 0};
  const char   *env;
  int           cols, start;

  for (size_t i = 0; i < sizeof(fds) / sizeof(*fds); i++)
    if ((cols = termcolumns(fds[i])) >= COLUMNS_MIN)
      return cols;
  if ((env = getenv("COLUMNS")) && (cols = atoi(env)) >= COLUMNS_MIN)
    return cols;
  // ask the terminal itself, unless something was typed ahead, which would be taken for the answer
  if (poll(&ahead, 1, 0) != 0 || (start = cursor_column()) < 0)
    return COLUMNS_DEFAULT;
  say("\033[999C");
  cols = cursor_column();
  if (cols > start) {
    out.len = 0;
    move_out(cols - start, 'D');
    flush_out();
  }
  return cols >= COLUMNS_MIN ? cols : COLUMNS_DEFAULT;
}

static void
size(void)
{
  ed.cols = columns();
  if ((ed.rows = termrows(OUT)) == 0)
    ed.rows = termrows(IN);
}

// the next byte of input, -1 with failure set when there is none
static int
readbyte(void)
{
  unsigned char c;
  ssize_t       n;

  for (;;) {
    if (winched) {
      winched = 0;
      size();
      draw();
    }
    if (ed.stale && !pending())
      draw();
    if ((n = read(IN, &c, 1)) == 1)
      return c;
    if (n < 0 && errno == EINTR && !(interrupted && interrupted()))
      continue;
    failure = n ? errno : 0;
    return -1;
  }
}

// a byte, or the key an escape sequence stands for
static int
readkey(void)
{
  int c, first = 0, second = 0, *param = &first, word;

  if ((c = readbyte()) != ESC)
    return c;
  switch (c = readbyte()) {
    case 'b':
    case 'B':
      return KEY_WORDLEFT;
    case 'f':
    case 'F':
      return KEY_WORDRIGHT;
    case 'd':
    case 'D':
      return KEY_WORDDELETE;
    case DEL:
    case KEY_CTRL('H'):
      return KEY_WORDRUBOUT;
    case '[':
    case 'O':
      break;
    default:
      return c < 0 ? c : KEY_UNKNOWN;
  }
  // parameters and intermediates, then the byte that says which key
  for (;;) {
    if ((c = readbyte()) < 0)
      return c;
    if (c >= '0' && c <= '9')
      *param = *param * 10 + c - '0';
    else if (c == ';')
      param = &second;
    else if (c < 0x20 || c >= '@')
      break;
  }
  // 5 is control and 3 is alt
  word = second == 5 || second == 3 || (!second && (first == 5 || first == 3));
  switch (c) {
    case 'A':
      return KEY_UP;
    case 'B':
      return KEY_DOWN;
    case 'C':
      return word ? KEY_WORDRIGHT : KEY_RIGHT;
    case 'D':
      return word ? KEY_WORDLEFT : KEY_LEFT;
    case 'H':
      return KEY_HOME;
    case 'F':
      return KEY_END;
    case '~':
      if (first == 1 || first == 7)
        return KEY_HOME;
      if (first == 4 || first == 8)
        return KEY_END;
      if (first == 3)
        return second == 5 || second == 3 ? KEY_WORDDELETE : KEY_DELETE;
      return KEY_UNKNOWN;
    default:
      return KEY_UNKNOWN;
  }
}

// the rest of the character that starts with the byte c, into buf of UTFmax. returns its length
static size_t
readchar(int c, char *buf)
{
  size_t n = 1;

  buf[0] = c;
  if (c >= 0xc0)
    while (n < UTFmax && !fullrune(buf, n)) {
      int next = readbyte();

      if (next < 0)
        break;
      buf[n++] = next;
    }
  return n;
}

static void
beep(void)
{
  say("\a");
}

void
redlineAddCompletion(struct redlineCompletions *lc, const char *word)
{
  if (lc->len == lc->cap) {
    size_t  cap = lc->cap ? lc->cap * 2 : 64;
    size_t *at  = realloc(lc->at, cap * sizeof(*at));

    if (!at) {
      failure = ENOMEM;
      return;
    }
    lc->at  = at;
    lc->cap = cap;
  }
  lc->at[lc->len] = lc->text.len;
  if (!append(&lc->text, word, strlen(word) + 1))
    lc->len++;
}

static const char *
candidate(size_t i)
{
  return comps.text.s + comps.at[i];
}

static int
by_name(const void *a, const void *b)
{
  return strcmp(comps.text.s + *(const size_t *)a, comps.text.s + *(const size_t *)b);
}

// what a candidate is listed as: its last component, with the slash of a directory
static const char *
shown(const char *word, size_t *len)
{
  size_t n = strlen(word), i;

  if (n && word[n - 1] == ' ')
    n--;
  for (i = n && word[n - 1] == '/' ? n - 1 : n; i && word[i - 1] != '/'; i--)
    ;
  *len = n - i;
  return word + i;
}

static size_t
shown_width(const char *word)
{
  struct at   at = {0, 0};
  size_t      len;
  const char *s = shown(word, &len);

  walk(s, len, NO_ROW, &at, NO_ROW);
  return at.col;
}

// the candidates in columns below the line, read down then across
static void
list(void)
{
  size_t width = 0, percolumn, rows, pos = ed.pos;
  int    c;

  ed.pos = ed.text.len;
  draw();
  if (comps.len > LIST_ASK) {
    char question[64];

    snprintf(question, sizeof(question), "\r\nDisplay all %zu possibilities? (y or n) ", comps.len);
    say(question);
    while ((c = readbyte()) != 'y' && c != 'Y' && c != ' ' && c != '\t') {
      if (c < 0 || c == 'n' || c == 'N' || c == ESC || c == KEY_CTRL('C') || c == KEY_CTRL('D')) {
        say("\r\n");
        ed.row = 0;
        ed.pos = pos;
        draw();
        return;
      }
      beep();
    }
  }
  for (size_t i = 0; i < comps.len; i++)
    if (shown_width(candidate(i)) > width)
      width = shown_width(candidate(i));
  width += 2;
  percolumn = ed.cols / width ? ed.cols / width : 1;
  rows      = (comps.len + percolumn - 1) / percolumn;
  out.len   = 0;
  puts_out("\r\n");
  for (size_t row = 0; row < rows; row++) {
    for (size_t i = row; i < comps.len; i += rows) {
      size_t      len;
      const char *s = shown(candidate(i), &len);

      append(&out, s, len);
      if (i + rows < comps.len)
        for (size_t pad = shown_width(candidate(i)); pad < width; pad++)
          puts_out(" ");
    }
    puts_out("\r\n");
  }
  flush_out();
  ed.row = 0;
  ed.pos = pos;
  draw();
}

// tab: as far as the candidates agree, and on a second tab the candidates
static void
complete(int again)
{
  size_t      start, common, n = 0;
  const char *first;

  if (!completer)
    return;
  comps.len = comps.text.len = 0;
  start                      = completer(ed.text.s, ed.pos, &comps);
  if (!comps.len) {
    beep();
    return;
  }
  qsort(comps.at, comps.len, sizeof(*comps.at), by_name);
  for (size_t i = 0; i < comps.len; i++)
    if (!n || strcmp(candidate(i), comps.text.s + comps.at[n - 1]))
      comps.at[n++] = comps.at[i];
  comps.len = n;
  first     = candidate(0);
  common    = strlen(first);
  for (size_t i = 1; i < comps.len; i++) {
    size_t j = 0;

    while (j < common && first[j] == candidate(i)[j])
      j++;
    common = j;
  }
  while (common && (first[common] & 0xc0) == 0x80)
    common--;
  if (comps.len == 1 || common > ed.pos - start) {
    if (!splice(&ed.text, start, ed.pos - start, first, common)) {
      ed.pos = start + common;
      refresh();
    }
  } else if (again) {
    list();
  } else {
    beep();
  }
}

// the newest line of the history at or before from that has the query in it, shown with the cursor
// on the match
static int
find(int from)
{
  for (; from >= 0; from--) {
    const char *s = entry(from)->s, *match = strstr(s, query.s);

    if (match) {
      set(&ed.text, s, entry(from)->len);
      ed.pos  = match - s;
      ed.back = hist.len - from;
      return from;
    }
  }
  return -1;
}

// ^R: search back through the history as the query is typed. returns the key that ended it, for the
// editor to act on, or 0 when the search was given up
static int
search(void)
{
  const char *prompt = ed.prompt;
  int         at = hist.len, found = 1, i, key;

  stash();
  ed.back = 0;
  set(&query, "", 0);
  for (;;) {
    set(&label, "", 0);
    if (!found)
      append(&label, "(failed ", 8);
    else
      append(&label, "(", 1);
    append(&label, "reverse-i-search)`", 18);
    append(&label, query.s, query.len);
    append(&label, "': ", 3);
    ed.prompt = label.s;
    draw();
    key = readkey();
    if (key == KEY_CTRL('R')) {
      i = query.len ? find(at - 1) : -1;
    } else if (key == DEL || key == KEY_CTRL('H')) {
      if (query.len)
        splice(
            &query,
            rune_start(query.s, query.len),
            query.len - rune_start(query.s, query.len),
            NULL,
            0
        );
      i = query.len ? find(hist.len - 1) : -1;
      if (!query.len) {
        found = 1;
        at    = hist.len;
        continue;
      }
    } else if (key >= ' ' && key < 256) {
      char buf[UTFmax];

      append(&query, buf, readchar(key, buf));
      i = find(at < hist.len ? at : hist.len - 1);
    } else {
      break;
    }
    found = i >= 0;
    if (found)
      at = i;
    else
      beep();
  }
  ed.prompt = prompt;
  if (key == KEY_CTRL('G') || key == KEY_CTRL('C')) {
    set(&ed.text, draft.s, draft.len);
    ed.pos  = ed.text.len;
    ed.back = 0;
    draw();
    return 0;
  }
  draw();
  return key;
}

// act on a key, and say what that leaves of the line
static int
edit(int key, int last)
{
  char buf[UTFmax];

  switch (key) {
    case '\r':
    case '\n':
      ed.pos = ed.text.len;
      draw();
      return ACCEPT;
    case KEY_CTRL('C'):
      ed.pos = ed.text.len;
      draw();
      say("^C");
      return INTERRUPT;
    case KEY_CTRL('\\'):
      // as the terminal would, with its modes back: an interactive shell ignores it, another one is
      // ended by it
      raw_off();
      kill(getpid(), SIGQUIT);
      if (raw_on() < 0) {
        failure = errno;
        return GIVE_UP;
      }
      break;
    case KEY_CTRL('D'):
      if (!ed.text.len) {
        return GIVE_UP;
      }
      /* FALLTHROUGH */
    case KEY_DELETE:
      erase(ed.pos, next_char(ed.pos), 0);
      break;
    case DEL:
    case KEY_CTRL('H'):
      erase(prev_char(ed.pos), ed.pos, 0);
      break;
    case KEY_CTRL('B'):
    case KEY_LEFT:
      move_to(prev_char(ed.pos));
      break;
    case KEY_CTRL('F'):
    case KEY_RIGHT:
      move_to(next_char(ed.pos));
      break;
    case KEY_CTRL('A'):
    case KEY_HOME:
      move_to(0);
      break;
    case KEY_CTRL('E'):
    case KEY_END:
      move_to(ed.text.len);
      break;
    case KEY_WORDLEFT:
      move_to(word_left(ed.pos));
      break;
    case KEY_WORDRIGHT:
      move_to(word_right(ed.pos));
      break;
    case KEY_CTRL('W'):
    case KEY_WORDRUBOUT:
      erase(word_left(ed.pos), ed.pos, 1);
      break;
    case KEY_WORDDELETE:
      erase(ed.pos, word_right(ed.pos), 1);
      break;
    case KEY_CTRL('U'):
      erase(0, ed.pos, 1);
      break;
    case KEY_CTRL('K'):
      erase(ed.pos, ed.text.len, 1);
      break;
    case KEY_CTRL('Y'):
      if (killed.len)
        insert(killed.s, killed.len);
      break;
    case KEY_CTRL('T'):
      transpose();
      break;
    case KEY_CTRL('P'):
    case KEY_UP:
      browse(1);
      break;
    case KEY_CTRL('N'):
    case KEY_DOWN:
      browse(-1);
      break;
    case KEY_CTRL('R'):
      if (hist.len && (key = search()))
        return edit(key, KEY_CTRL('R'));
      break;
    case KEY_CTRL('L'):
      say("\033[H\033[2J");
      ed.row = 0;
      draw();
      break;
    case '\t':
      complete(last == '\t');
      break;
    default:
      if (key >= ' ' && key < 256)
        insert(buf, readchar(key, buf));
      break;
  }
  return MORE;
}

int
redlineUsable(void)
{
  static const char *const dumb[] = {"dumb", "cons25", "emacs"};
  const char              *term   = getenv("TERM");

  for (size_t i = 0; term && i < sizeof(dumb) / sizeof(*dumb); i++)
    if (!strcmp(term, dumb[i]))
      return 0;
  return isatty(IN) && isatty(OUT);
}

const char *
redline(const char *prompt)
{
  int key, last = 0, state = MORE;

  failure   = 0;
  ed.prompt = prompt;
  ed.pos = ed.row = 0;
  ed.back         = 0;
  ed.stale        = 0;
  if (set(&ed.text, "", 0) < 0 || set(&draft, "", 0) < 0) {
    errno = ENOMEM;
    return NULL;
  }
  if (raw_on() < 0)
    return NULL;
  size();
  draw();
  while (state == MORE) {
    if ((key = readkey()) < 0 || failure)
      state = GIVE_UP;
    else
      state = edit(key, last);
    last = key;
  }
  // after ^C or an interrupt the caller ends the line, as it does for a signal from elsewhere
  if (state != INTERRUPT && failure != EINTR)
    say("\r\n");
  raw_off();
  if (state == INTERRUPT) {
    kill(getpid(), SIGINT);
    failure = EINTR;
  }
  errno = failure;
  return state == ACCEPT ? ed.text.s : NULL;
}

void
redlineSetCompleter(redlineCompleter *fn)
{
  completer = fn;
}

void
redlineSetInterrupt(int (*fn)(void))
{
  interrupted = fn;
}
