/* what the parts of the preprocessor share: pp.c expands, ppcond.c evaluates
   conditions, ppfile.c finds files and reads the command line */

/* text that must outlive its building: predefines and the command line */
struct ppbuf {
  struct array text;
};

/* pp.c */
void   ppraw(struct token *);
bool   ppexpand(const struct token *);
void   pppush(struct token *, size_t, bool barrier);
void   pppop(void);
void   ppline(struct array *);
void   ppexpandlist(const struct token *, size_t, struct array *);
bool   ppdefined(int);
size_t pplex(const char *, struct array *);

/* ppcond.c */
bool ppcondition(struct token *, size_t, const struct location *);

/* ppfile.c */
extern int  ppstd;      /* __STDC_VERSION__ */
extern bool ppgnu;      /* the extensions, not the standard alone */
extern int ppincdepth; /* files open above the main one */

const char *ppmainfile(void);
/* a file name as __FILE__ tells it */
const char *ppmapped(const char *);
bool        ppinclude(const char *name, bool angled, bool next, const struct location *);
bool        ppfound(const char *name, bool angled, bool next);
void        ppfileend(const struct location *);
/* whether what is read now is a header of the system, whose faults are not told */
bool        ppsystem(void);
void        pponce(void);
size_t     *ppconds(void);
const char *ppspell(const struct token *);
