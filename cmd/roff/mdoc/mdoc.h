/* see LICENSE file for copyright and license details */
/* a page in the mdoc macros, written out in the macros of man(7). in.c reads it, inline.c sets the
 * macros which stand within a line, block.c those which shape the page and out.c keeps the line
 * being built */
#include <stdio.h>

#include "roff.h"

/* a word of a macro line. a quoted one is never a macro nor punctuation */
struct tok {
  char *s;
  int   quoted;
};

enum section { SEC_OTHER, SEC_NAME, SEC_SYNOPSIS, SEC_AUTHORS };

/* what a line of a synopsis holds, as another kind is set apart by a blank line */
enum synopsis { SYN_NONE, SYN_NAME, SYN_INCLUDE, SYN_VARIABLE, SYN_TYPE, SYN_FUNCTION };

enum listtype {
  LIST_TAG,
  LIST_BULLET,
  LIST_DASH,
  LIST_ENUM,
  LIST_ITEM,
  LIST_OHANG,
  LIST_INSET,
  LIST_DIAG,
  LIST_COLUMN
};

struct list {
  enum listtype type;
  int           width; /* of the tags */
  int           compact;
  int           count;   /* of the items so far */
  int           indents; /* the .RS which .El undoes */
};

/* a list in columns is kept whole, as tbl wants to know how many there are */
struct cells {
  char **text;
  int    n;
};

enum { DEPTH = 16, REFS = 32 };

struct doc {
  FILE       *out;  /* stdout, or the cell being written */
  struct sbuf line; /* the output line being built */
  int         gap;  /* before the next word: 0 nothing, 1 a space, 2 a new line */
  int         join; /* within .Xo, where the end of a line does not end it */
  int         spacing;
  int         keep; /* within .Bk, where a line of the input is not broken */

  char        *name, *title, *sec, *date, *os;
  int          headed;
  enum section section;

  enum synopsis synopsis;
  int           args; /* within .Fo, the arguments so far and one more, else 0 */
  int           tag;  /* the tag of an item is being written, and ends with the line */
  int           split, authors;
  int           ended; /* the line of a synopsis is complete, so what follows takes another */

  struct list list[DEPTH];
  int         nlist;
  int         display[DEPTH]; /* of each open .Bd: what .Ed undoes */
  int         ndisplay;
  char       *es_open, *es_close; /* the marks of .En */

  struct cells *row;
  int           nrow;
  char         *cell;
  size_t        celllen;

  struct {
    char  kind;
    char *s;
  } ref[REFS];
  int nref, referring;
};

/* out.c */
void out_word(struct doc *, const char *s);
void out_font(struct doc *, char font, const char *prefix, const char *s);
void out_open(struct doc *, const char *s);  /* what follows is not parted from it */
void out_close(struct doc *, const char *s); /* not parted from what is before */
void out_nospace(struct doc *);
void out_endline(struct doc *);
void out_text(struct doc *, const char *line); /* a line of the input which is no macro */
void out_flush(struct doc *);
void out_request(struct doc *, const char *fmt, ...);

/* inline.c */
int  ismacro(const struct tok *);
int  isclosing(const struct tok *);
int  isopening(const struct tok *);
void run(struct doc *, struct tok *, int i, int n);
void synopsis_break(struct doc *, enum synopsis, const char *name);

/* block.c: 0 when name is none of its macros */
int  block(struct doc *, const char *name, struct tok *, int n);
void column_cell(struct doc *); /* the cell being written is done */
void heading(struct doc *);     /* writes .TH once */
void finish(struct doc *);
