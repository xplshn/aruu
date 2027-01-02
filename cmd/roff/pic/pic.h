/* see LICENSE file for copyright and license details */
/*
 * pictures described in words become troff drawing requests. lex.c reads the description, which
 * macros, loops and copied files add text to, eval.c works out expressions and places, run.c makes
 * the objects and draw.c writes them. lengths are in the units of the variable scale, inches when
 * it is 1, and y grows upwards
 */
#include <stdio.h>

#include "roff.h"

#define PI 3.14159265358979323846

struct point {
  double x, y;
};

enum kind {
  OBJ_BOX,
  OBJ_CIRCLE,
  OBJ_ELLIPSE,
  OBJ_ARC,
  OBJ_LINE,
  OBJ_ARROW,
  OBJ_SPLINE,
  OBJ_MOVE,
  OBJ_TEXT,
  OBJ_BLOCK,
  OBJ_RAW, /* a line for troff, in its place among the objects */
  NKINDS
};

struct text {
  char *s;
  int   just; /* -1 starts at the middle, 0 is centred, 1 ends there */
  int   vert; /* 1 above the middle, -1 below it */
};

struct object {
  enum kind    kind;
  struct point c, start, end;
  double       w, h, rad;
  double       xslant, yslant; /* how far a box leans: its top to the right, its right side up */

  struct point *path; /* of lines and splines */
  int           npath;
  double        angle, sweep; /* of an arc: where it begins and how far it turns, anticlockwise */

  int          dashed, dotted;
  double       dash;
  int          head_start, head_end, solid_heads;
  double       headwid, headht;
  int          invis;
  double       fill;   /* the grey of its inside, from 0 white to 1 black; -1 for none */
  double       thick;  /* of its lines in points; below 0 that of the type */
  char        *stroke; /* the colour of its lines and of its inside, NULL for those of the text */
  char        *shade;
  int          aligned; /* its strings turn with its line */
  struct text *text;
  int          ntext;

  struct scope *scope; /* of a block */
  char         *raw;
};

struct var {
  char  *name;
  double v;
};

struct label {
  char          *name;
  struct object *obj; /* NULL for a place */
  struct point   at;
};

/* a picture, or a block within one */
struct scope {
  struct object **obj;
  int             n;
  struct label   *label;
  int             nlabel;
  struct var     *var;
  int             nvar;
  struct scope   *up;
};

/* lex.c */
enum { T_END, T_SEP, T_NUM, T_NAME, T_STR, T_OP, T_NTH, T_RAW };

struct token {
  int    type;
  char  *s;
  double num;
};

void          lex_push(const char *text, int barrier); /* read this before going on */
void          lex_pop(void);
void          lex_file(const char *path);
struct token *lex_peek(void);
struct token  lex_next(void);
void          lex_unget(struct token);
int           lex_is(const char *word); /* whether the next token is this word or operator */
int           lex_take(const char *word);
void          lex_expect(const char *word);
char         *lex_name(void); /* the word which follows as written, or NULL */
char         *lex_body(void); /* the text between braces or a pair of one character */
char         *lex_rawline(void);
void          lex_define(const char *name, char *body);
const char   *lex_macro(const char *name);
void          lex_apply(struct sbuf *, const char *body, char *const *args, int n);
void          lex_reset(void);
int           lex_line(void);

noreturn void picerr(const char *, ...); /* says where in the picture, and ends */

/* eval.c */
double expression(void);
/* a position, and the object when it is one and nothing else */
struct point   position_of(struct object **);
void           printed(struct sbuf *); /* appends the value which follows as print shows it */
struct point   position(void);
struct object *object_ref(void); /* NULL when what follows names no object */
struct point   corner(const struct object *, const char *name);
int            startsexpression(void);
char          *string(void); /* a string, or what sprintf makes */
char          *formatted(const char *format, double);

/* run.c */
extern struct scope *scope;
extern struct point  here;
extern int           direction; /* 0 right, 1 up, 2 left, 3 down */
extern int           unsafe;    /* whether sh may run commands */

double        variable(const char *name);
int           defined(const char *name);
void          assign(const char *name, double v, int outer);
struct label *label_find(const struct scope *, const char *name);
void          statements(const char *until);
struct scope *picture(void);
void          picture_free(struct scope *);

/* draw.c */
void draw(const struct scope *, double maxwidth, double maxheight);
