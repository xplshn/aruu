/* see LICENSE file for copyright and license details */
/* the parts of the pager: the lines of a file, their folding into rows and the terminal */
#include <stdio.h>

#include "pager.h"

/* a file being looked at. what cannot be sought is copied as it comes to a file which can,
 * so that any line of anything can be gone back to */
struct text {
  int    fd;      /* lines are read from it */
  int    from;    /* what is still being copied to it, -1 when nothing is */
  int    copy;    /* it is a copy, whose size is not known before the end */
  int    hold;    /* take what has been copied, and read no more of the source */
  off_t  size;    /* bytes there are */
  off_t  scanned; /* bytes looked through for the ends of lines */
  off_t *start;   /* of each line found, and of what follows it */
  size_t lines;   /* found so far */
  size_t room;    /* of start */
  int    whole;   /* every line has been found */
  int    partial; /* the last one found has no newline yet */
  char  *chunk;   /* of the file, which lines are handed out of */
  size_t chunk_room;
  size_t held;
  off_t  base;
};

/* -1 with errno set. in is what - stands for */
int         text_open(struct text *, const char *name, int in);
int         text_string(struct text *, const char *);
void        text_close(struct text *);
int         text_has(struct text *, size_t line);
const char *text_line(struct text *, size_t line, size_t *len); /* without its newline */
off_t       text_offset(struct text *, size_t line);
int         text_grow(struct text *); /* 1 when there is more than there was */

/* the rows a line folds into. with out, the row wanted is written to it */
int view_line(const struct view *, const char *s, size_t len, int want, FILE *out);
/* the line as it reads, which is what patterns are looked for in. good until the next call */
const char *view_plain(const struct view *, const char *s, size_t len);

void tty_open(void);
void tty_raw(void);
void tty_cooked(void);
void tty_size(int *rows, int *columns);
/* KEY_NONE when a signal broke the wait, KEY_END when there are no more */
int tty_key(void);
/* one line typed after the prompt, NULL when it is given up. good until the next call */
const char *tty_line(const char *prompt);
