/* see LICENSE file for copyright and license details */
/* mkman: man pages from the ?man comments of a source file. README beside this
 * file has what may be written in them. one page is made and the program ends,
 * so nothing is freed
 *
 * clex.c cuts c into tokens and source.c takes from them the man comments and the
 * built code. lex.c cuts the comments into marked lines and inline markup,
 * parse.c makes a page of them, and render.c walks it for a writer */
#ifndef MKMAN_H
#define MKMAN_H

#include <stddef.h>

#define HASH_DIGITS 8

// an array which grows; PUSH(a, x) appends to one
#define ARRAY(type)                                                                                \
  struct {                                                                                         \
    type  *v;                                                                                      \
    size_t n, cap;                                                                                 \
  }
#define PUSH(a, x)                                                                                 \
  do {                                                                                             \
    if ((a).n == (a).cap) {                                                                        \
      (a).cap = (a).cap ? 2 * (a).cap : 8;                                                         \
      (a).v   = resize((a).v, (a).cap * sizeof *(a).v);                                            \
    }                                                                                              \
    (a).v[(a).n++] = (x);                                                                          \
  } while (0)

struct buf {
  char  *s;
  size_t n, cap;
};

// a line of a file and where it is: its number, and where its text starts
struct line {
  char  *text;
  int    no;
  size_t at;
};
typedef ARRAY(struct line) lines_t;
typedef ARRAY(char *) strs_t;

/* util.c */
extern int warnings;

void *resize(void *p, size_t n);
char *copyn(const char *s, size_t n);
char *copy(const char *s);
char *trim(char *s);
void  put(struct buf *b, const char *s, size_t n);
void  puts_buf(struct buf *b, const char *s);
void  putf(struct buf *b, const char *fmt, ...);
void  die(const char *fmt, ...);
void  die_at(const char *file, int line, const char *fmt, ...);
void  warn_at(const char *file, int line, const char *fmt, ...);
char *read_file(const char *path);
void  write_file(const char *path, const char *data, size_t n);
// the lines of data, which is cut at each newline
lines_t  split_lines(char *data);
unsigned hash_text(const char *s);
// file, named from the folder path is in
char *beside(const char *path, const char *file);

/* a cursor over text: whether it went past lit, past blanks, and what it took */
int   skip(const char **p, const char *lit);
void  skip_space(const char **p);
int   is_word(int c);
char *take(const char **p, int (*in)(int));
char *take_until(const char **p, const char *stops);

/* clex.c: c as the compiler cuts it */
enum ctoken_kind {
  C_IDENT,
  C_NUMBER,
  C_STRING,
  C_CHAR,
  C_PUNCT,
  C_COMMENT
};
struct ctoken {
  enum ctoken_kind kind;
  size_t           start, len;
  int              line, end_line;
  int              first; // only blanks and comments are before it on its line
};
typedef ARRAY(struct ctoken) ctokens_t;

ctokens_t clex(const char *text);
int       c_is(const char *text, const struct ctoken *t, const char *word);
char     *c_text(const char *text, const struct ctoken *t);
// whether a comment has its end
int c_closed(const char *text, const struct ctoken *t);

/* source.c: the man comments of a source, and its code */
struct source {
  const char *path;
  char       *text;
  lines_t     man;
  strs_t      unbuilt; /* man comments in what is not built, which only a group looks at */
  ctokens_t   code; /* only what the configuration builds, without comments and directives */
};

void config_read(const char *path);
// 1, 0, or -1 when it cannot be decided
int  config_condition(const char *expr);
void source_read(struct source *src, const char *path);

/* msg.c: message files, a name and its text in each locale */
void        msg_load(const char *path);
const char *msg_find(const char *key, const char *locale);
// the text of key in the locale, else in english; said when it is not there
const char *msg_text(const char *key, const char *locale, const char *file, int line);
const char *msg_words(const char *key, const char *english, const char *locale);
const char *msg_heading(const char *english, const char *locale);
void        msg_write_stamps(void);
void        msg_updating(void);
const char *msg_paths(size_t i);

/* code.c: the code a page quotes. spec is FILE#NAME, or #NAME for this source */
char    *code_quote(const struct source *src, const char *spec, int signature, int line);
unsigned code_hash(const struct source *src, const char *spec, int line);
void     code_deps(strs_t *deps);

/* lex.c: the man comments */
enum inline_kind {
  INL_TEXT,
  INL_EMPH,
  INL_LITERAL,
  INL_PATH,
  INL_XREF,
  INL_FLAG
};
struct inl;
typedef ARRAY(struct inl) inls_t;
struct inl {
  enum inline_kind kind;
  char            *text, *section;
  inls_t           kids;
};
struct ref {
  char *name, *section;
};

enum token_kind {
  T_BLANK,
  T_TEXT,
  T_SECTION,    /* ## title */
  T_SUBSECTION, /* ### title */
  T_OPTION,     /* -spec: text */
  T_TERM,       /* : what the line above means */
  T_CHECK,      /* [x] text, arg being what is between the brackets */
  T_CODE,       /* code: or decl: */
  T_IMAGE,      /* image: arg text */
  T_SYNOPSIS,   /* synopsis: text, or arg when it quotes code */
  T_ARGUMENTS,
  T_MESSAGES,
  T_TRACKS /* tracks: arg hash */
};
struct token {
  enum token_kind kind;
  char           *text, *arg, *hash;
  int             signature; // of quoted code: without the body
  int             no;
  size_t          at, len; // where its line is in the source
};
typedef ARRAY(struct token) tokens_t;

tokens_t lex_man(const char *path, const lines_t *lines);
inls_t   lex_inline(const char *s);
// words and brackets, as a synopsis has them
strs_t lex_words(const char *s);
// name(section)
int lex_reference(const char *s, struct ref *ref);
int lex_is_name(const char *s);

/* parse.c */
enum syn_kind {
  SYN_FLAG,
  SYN_ARG,
  SYN_COMMAND,
  SYN_LITERAL,
  SYN_PIPE,
  SYN_OPTIONAL,
  SYN_REQUIRED
};
struct syn;
typedef ARRAY(struct syn) syns_t;
struct syn {
  enum syn_kind kind;
  char         *text;
  syns_t        kids;
};

enum block_kind {
  BLK_PARAGRAPH,
  BLK_TAGS,
  BLK_SEE_ALSO,
  BLK_SUBSECTION,
  BLK_CODE,
  BLK_IMAGE,
  BLK_CHECKS,
  BLK_MANDATES /* what one specification asks, under STANDARDS */
};
struct item {
  inls_t label, body;
  int    built; /* of a check: whether this build behaves so */
};
struct block;
typedef ARRAY(struct block) blocks_t;
struct block {
  enum block_kind kind;
  inls_t          text;
  ARRAY(struct item) items;
  ARRAY(struct ref) refs;
  char    *title; /* of a subsection, the quoted code, or the path of an image */
  blocks_t sub;
};

struct option {
  syns_t      spec;
  const char *group; /* a name the options which exclude each other share, or NULL */
  int         required, line;
  tokens_t    desc;
  blocks_t    body;
};

struct form {
  syns_t items;
  char  *code; /* quoted code in place of items */
};

struct section {
  const char *title; /* one of section_titles */
  tokens_t    lines;
  blocks_t    blocks;
};

struct page {
  char  *name;
  int    section;
  inls_t summary;
  ARRAY(struct form) synopsis;
  blocks_t description;
  ARRAY(struct option) options;
  ARRAY(struct section) sections;
  tokens_t tracks;
};

// the sections a page may have after its description, in the order they are shown.
// NULL stands for SOURCE, which mkman writes itself
extern const char *const section_titles[];
extern const size_t      section_count;

// returns 0 when the source has no man comment. images are shown from the folder images,
// or where they are in the tree when it is NULL
int  page_parse(struct page *page, const struct source *src, const char *locale, const char *images);
void page_deps(strs_t *deps);

/* render.c: the order of a page and its words, the same whatever it is written in */
struct writer {
  void (*begin)(struct buf *out, const struct page *page, const char *date);
  void (*heading)(const char *title);
  void (*part)(const char *title);
  void (*name)(const char *name, const inls_t *summary);
  void (*synopsis)(const struct page *page);
  void (*paragraph)(const inls_t *text);
  void (*words)(const char *words); // a paragraph of plain words
  void (*option)(const syns_t *spec);
  void (*option_end)(void);
  void (*tags)(const struct block *b);
  void (*checks)(const struct block *b);
  void (*refs)(const struct block *b);
  void (*code)(const char *code);
  void (*image)(const inls_t *caption, const char *path);
  void (*path)(const char *path);
};

// source is what the SOURCE section names
void render(
    const struct writer *w,
    struct buf *out,
    const struct page *page,
    const char *date,
    const char *locale,
    const char *source
);

extern const struct writer man_writer;  /* man.c: the man macros */
extern const struct writer djot_writer; /* djot.c: for dejot, which makes the web pages */

/* lint.c: sentences are those of a full stop and a capital, from the line first to the line last */
void lint_sentences(const char *path, const char *text, int first, int last);
void lint_options(const struct source *src, const struct page *page);
void lint_tracks(const struct source *src, const struct page *page, int update);

#endif
