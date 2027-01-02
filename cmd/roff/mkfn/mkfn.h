// mkfn writes the description of a font, which troff formats with and dpost draws with
#include <stddef.h>
#include <stdio.h>

#include "roff.h"

/* the longest name a glyph of a font keeps */
enum { PSLEN = IDLEN };

/* bytes of a font. a font is data from anywhere, so every read is checked against its end */
struct blob {
  const unsigned char *p;
  size_t               len;
};

struct blob   blob_at(struct blob b, size_t off);
struct blob   blob_cut(struct blob b, size_t off, size_t len);
unsigned      u8(struct blob b, size_t off);
unsigned      u16(struct blob b, size_t off);
int           s16(struct blob b, size_t off);
unsigned long u32(struct blob b, size_t off);
void          damaged(void);

struct options {
  const char *name, *psname, *path;   /* what the description says of itself, NULL for the font's */
  const char *scripts, *langs, *font; /* what to keep of a font, NULL for the default */
  int         res, kmin, special, bbox, noligs, nopos, byname, warn;
  int         listing; /* the names a filter can take are printed and no description is */
};
extern struct options opt;

/* main.c */
int mkfn_units(int w); /* thousandths of an em in the units of the device, at ten points */
int mkfn_script(const char *script, int nscripts);
int mkfn_lang(const char *lang, int nlangs);
int mkfn_font(const char *name);

/* chars.c: the characters of the font being described. chars_header writes them out, and the
 * kerning follows */
void chars_add(const char *psname, int n, long code, int wid, const int bbox[4]);
void chars_cell(int width);
void chars_kern(const char *c1, const char *c2, int x);
void chars_header(const char *fontname);

struct fglyph {
  char name[PSLEN];
  long code;
  int  bbox[4];
  int  wid;
};

/* one font of a file */
struct face {
  struct blob    file, dir; /* dir is its offset table */
  struct fglyph *g;
  unsigned       n;   /* of glyphs */
  int            upm; /* units per em */
  char           name[128];
};

struct blob    face_table(const struct face *f, const char *tag); /* empty when the font has none */
struct fglyph *face_glyph(const struct face *f, unsigned id);
int face_units(const struct face *f, int w); /* of the em of the font in those of the device */

void afm_read(FILE *in);
void otf_read(struct blob file);
void cff_name(struct blob cff, char *name, size_t sz);
void cff_glyphs(struct face *f, struct blob cff);
void layout_write(const struct face *f); /* the substitution and positioning rules */
