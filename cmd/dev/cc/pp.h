/* what the parts of the preprocessor share: pp.c expands, ppcond.c evaluates
   conditions, ppfile.c finds files and reads the command line */

/* text that must outlive its building: predefines and the command line */
struct ppbuf {
  struct array text;
};

/* the elements of an array of one type */
#define ELEM(a, type, i) ((type *)(a).val + (i))
#define COUNT(a, type)   ((a).len / sizeof(type))

/* pp.c */
void   ppraw(struct token *);
bool   ppexpand(const struct token *);
void   pppush(struct token *, size_t, bool barrier);
void   pppop(void);
void   ppline(struct array *);
/* the header name that tokens begin with, "name" or <name>, or null. *used is how many it took */
char *ppheadername(const struct token *, size_t, bool *angled, size_t *used);
void   ppexpandlist(const struct token *, size_t, struct array *);
bool   ppdefined(int);
size_t pplex(const char *, struct array *);

/* ppcond.c */
bool ppcondition(struct token *, size_t, const struct location *);
/* a count written as an expression of #if */
unsigned long long ppcount(struct token *, size_t, const struct location *);

/* ppembed.c */
void ppembed(const struct token *);
/* __has_embed of what is between its parentheses */
int pphasembed(const struct token *, size_t, const struct location *);

/* ppfile.c */
extern int  ppstd;      /* __STDC_VERSION__ */
extern bool ppgnu;      /* the extensions, not the standard alone */
/* tells that what was read is outside the standard asked for, when -pedantic asks to be told */
void ppextension(const struct location *, const char *what);
extern int ppincdepth; /* files open above the main one */

const char *ppmainfile(void);
/* a file name as __FILE__ tells it */
const char *ppmapped(const char *);
bool        ppinclude(const char *name, bool angled, bool next, const struct location *);
bool        ppfound(const char *name, bool angled, bool next);
/* the path of a file named as a header is, or null. ppdepend tells one as a dependency and keeps it */
char *ppfind(const char *name, bool angled, bool *system);
void  ppdepend(char *path, bool system);
void        ppfileend(const struct location *);
/* whether what is read now is a header of the system, whose faults are not told */
bool        ppsystem(void);
void        pponce(void);
size_t     *ppconds(void);
const char *ppspell(const struct token *);
