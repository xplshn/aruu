/* see LICENSE file for copyright and license details */
/* a table as read: the columns, and rows of cells which know their kind. out.c writes the requests
 * which measure them and set them in place */
#include <stdio.h>

#include "roff.h"

// the start of every name tbl defines, which is longer than troff's own
#define TBL ROFF_MARK "tbl."

/* what a line of a format says of one column */
struct key {
  char type; /* l r c n a s ^ - = */
  char font[8];
  char size[8];
  char top, bottom; /* where an entry over several lines stands */
  char up;          /* half a line above its row */
  char zero;        /* its width does not count */
  char vs[8];       /* the line spacing of filled lines */
  char macro[32];   /* called before filled lines are set */
};

struct format {
  struct key *key;
  int        *bar; /* the rules left of each column, and of the edge after the last */
  int         n;
};

/* what holds for a column in every line */
struct column {
  int  sep;       /* the space after it, in ens */
  char width[32]; /* the least width, "" when none is asked */
  int  equal;     /* as wide as the other columns so marked */
  int  expand;    /* takes a share of what the line has left */
};

enum {
  CELL_EMPTY,
  CELL_TEXT,
  CELL_BLOCK, /* filled lines */
  CELL_RULE,  /* a rule from edge to edge of the column */
  CELL_SHORT, /* a rule as wide as the entry would be */
  CELL_FILL,  /* a character repeated over the width */
  CELL_LEFT,  /* part of the entry to its left */
  CELL_ABOVE  /* part of the entry above it */
};

struct cell {
  int        type;
  int        rule;   /* 1, or 2 for a double one */
  int        split;  /* of a number, where its point is; -1 when it is none */
  int        joined; /* an entry of a row above goes on here, so no rule parts them */
  char      *text;
  struct key key;
};

enum { ROW_DATA, ROW_RULE, ROW_REQUEST };

struct row {
  int          type;
  int          rule;
  char        *request;
  struct cell *cell; /* one for every column */
  int         *bar;
};

struct table {
  int  center, expand, box, allbox, doublebox;
  int  tab, point;
  int  nospaces, nowarn;
  char linesize[8]; /* the weight of the rules in points, "" for that of the type */
  char delim[3];    /* around what eqn reads, which holds no point of a number */
  int  head;        /* the rows repeated at the top of each page */

  const char *file; /* where the table begins, for what troff finds wrong */
  long        at;

  struct column *col;
  int            ncol;
  struct format *fmt;
  int            nfmt;
  struct row    *row;
  int            nrow, rowsz;
};

/* where the input is, for what goes wrong */
struct input {
  FILE       *f;
  const char *name;
  long        line;
  char       *s; /* the line last read, without its newline */
  size_t      size;
};

/* in.c: the next line, 0 at the end */
int  input_line(struct input *);
void table_read(struct table *, struct input *);
void table_free(struct table *);

/* out.c */
void table_write(const struct table *);
