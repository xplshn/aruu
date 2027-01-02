/* see LICENSE file for copyright and license details */
/* what more and yap are built of: a list of files, the screen over one of them and the terminal */
#include <regex.h>
#include <stddef.h>
#include <sys/types.h>

#include "noreturn.h"
#include "util.h"

/* a row of the screen: a line of the file, and which row of it when it is folded */
struct place {
  size_t line;
  int    row;
};

/* a place kept, which is only good while the file it was taken in is the one shown */
struct mark {
  struct place at;
  unsigned     file;
};

/* how lines are shown */
struct view {
  int            columns; /* of the text */
  int            raw;     /* backspaces and carriage returns are characters as any other */
  int            color;   /* the sequences a text colours itself with reach the terminal */
  int            bold;    /* what is struck twice is written bold */
  int            underline;
  int            chop;    /* a long line is cut at the last column instead of folded */
  int            left;    /* columns of a cut line which are off the screen */
  const regex_t *matches; /* what is written reversed, NULL for nothing */
};

/* how a program wants its pager. set before pager_start */
struct pager {
  struct view view;
  int         lines;         /* the screen is taken to have this many lines, 0 for what it has */
  int         squeeze;       /* a run of empty lines is one */
  int         fill;          /* near the end the screen is filled from what is before */
  int         numbers;       /* lines are numbered */
  int         cleared;       /* a screenful is written from the top of a cleared screen */
  int         highlight;     /* what the last search was for is written reversed */
  int         icase;         /* patterns take no account of case */
  int         smartcase;     /* nor do those with no capital in them */
  int         leave_at_end;  /* exit once the end of the last file is shown */
  int         leave_if_fits; /* write a lone file which fits on the screen, and exit */
  int         alternate;     /* the other screen of the terminal is used, and given back */
  const char *empty;         /* written in the rows after the end, NULL for nothing */
  const char *each;          /* commands carried out on each file as it is first shown */
  int         status;        /* to exit with */
};

extern struct pager pager;

/* a program on the pager */
struct program {
  /* the row below, message being what was last said or NULL */
  void (*status)(char *s, size_t size, const char *message);
  /* one command. count is 0 when none was typed */
  void (*command)(int key, long count);
};

/* keys of more than one byte, as tty_sequence names them */
enum {
  KEY_NONE = -1,
  KEY_END  = -2,
  KEY_UP   = 256,
  KEY_DOWN,
  KEY_PGUP,
  KEY_PGDN,
  KEY_HOME,
  KEY_LAST
};

/* starting and leaving */
void          pager_list(char **names, int n);
void          pager_start(void);
noreturn void pager_loop(const struct program *);
noreturn void pager_leave(int status);
/* with no terminal to write to: the files as they are. 1 when one could not be read */
int pager_copy(char **names, int n, int squeeze);

/* files */
int pager_step(long count);        /* along the list, -1 when there is none to show */
int pager_visit(const char *path); /* open and show, -1 with the reason said */
int pager_open(const char *path);  /* the same without showing */
/* a name as it is typed: none for the file again, # for the one before, or as a shell has it */
void        pager_examine(const char *name);
void        pager_show(void);
void        pager_feed(const char *commands); /* carried out once, as if typed */
void        pager_reread(size_t line);
const char *pager_name(void);        /* of the file shown, - for the standard input */
const char *pager_former(void);      /* of the one before it, or NULL */
const char *pager_file(long offset); /* of the list, from the one shown, or NULL */
int         pager_index(void);       /* of the file shown in the list */
int         pager_count(void);       /* of the list */
int         pager_listed(void);      /* the file shown is the one of the list */

/* the text shown */
int         pager_has(size_t line);
const char *pager_line(size_t line, size_t *len); /* good until the next call */
off_t       pager_offset(size_t line);
off_t       pager_size(void);           /* reads to the end */
int         pager_percent(size_t line); /* of the way to the end of the line, -1 when unknown */
size_t      pager_line_at(int percent); /* of the way through. reads to the end */

/* places */
int          pager_rows(void); /* of text on the screen */
struct place pager_top(void);
struct place pager_bottom(void);
struct place pager_last(void);     /* the last row of the file */
struct place pager_previous(void); /* where the last long move was from */
struct place pager_up(struct place, long rows);
struct place pager_down(struct place, long rows);
int          pager_at_start(void);
int          pager_at_end(void);
void         pager_mark(struct mark *, struct place);
int          pager_marked(const struct mark *);

/* moving. place does not write the screen */
void pager_place(struct place);
void pager_jump(struct place);
void pager_forward(long rows, int all); /* only the last screenful is written without all */
void pager_backward(long rows);
void pager_follow(void); /* the end of a file as it grows, until a key */
void pager_redraw(void);
void pager_relayout(void); /* after numbers or chop changed */
void pager_set_page(int rows);

/* searching. -1 with the reason said */
int         pager_pattern(const char *re, int invert);
int         pager_search(size_t from, int back, long count, size_t *found);
int         pager_filter(const char *re, int invert); /* show matching lines, "" for all */
const char *pager_filtered(void);                     /* the filter in force, or NULL */

/* input and what is said */
int         pager_key(void);
const char *pager_argument(const char *prompt); /* a line, NULL when given up */
void        pager_say(const char *fmt, ...);
void        pager_bell(void);
size_t      tty_escape(char *s, size_t size); /* what follows an escape which was read */
int         tty_sequence(void);               /* and which key that is */

/* a text shown over the file, until it is left */
void pager_help(const char *text);
void pager_leave_help(void);
int  pager_helping(void);

/* other programs */
void pager_run(char *const argv[]);
void pager_edit(void);                 /* the file, with EDITOR */
void pager_shell(const char *command); /* % is the file, ! the command before */
void pager_pipe(const char *command);
void pager_save(const char *path); /* nothing there is written over */
