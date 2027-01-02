/* adobe font metrics */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "mkfn.h"
#include "util.h"

/* the next field of a line of character metrics: what spaces and semicolons separate */
static void
field(const char **s, char *d, size_t sz)
{
  const char *p = *s;
  size_t      n = 0;

  for (; *p && !isspace((unsigned char)*p) && *p != ';'; p++)
    if (n + 1 < sz)
      d[n++] = *p;
  d[n] = '\0';
  while (isspace((unsigned char)*p) || *p == ';')
    p++;
  *s = p;
}

/* a line of the file which is no comment. 0 at the end */
static int
line(FILE *in, char **ln, size_t *sz)
{
  while (getline(ln, sz, in) >= 0)
    if ((*ln)[0] != '#')
      return 1;
  return 0;
}

static int
starts(const char *s, const char *word)
{
  return !strncmp(s, word, strlen(word));
}

static void
char_metrics(const char *s)
{
  char f[WORDLEN], name[WORDLEN] = "", pos[WORDLEN] = "", wid[WORDLEN] = "";
  int  bbox[4] = {0};
  int  i;

  while (*s) {
    field(&s, f, sizeof(f));
    if (!strcmp(f, "C")) {
      field(&s, pos, sizeof(pos));
    } else if (!strcmp(f, "WX")) {
      field(&s, wid, sizeof(wid));
    } else if (!strcmp(f, "N")) {
      field(&s, name, sizeof(name));
    } else if (!strcmp(f, "B")) {
      for (i = 0; i < 4; i++) {
        field(&s, f, sizeof(f));
        bbox[i] = mkfn_units(atoi(f));
      }
    } else if (!strcmp(f, "L")) {
      field(&s, f, sizeof(f));
      field(&s, f, sizeof(f));
    } else {
      break;
    }
  }
  if (name[0] && pos[0] && wid[0])
    chars_add(name, atoi(pos), 0, mkfn_units(atoi(wid)), bbox);
}

void
afm_read(FILE *in)
{
  char  *ln            = NULL;
  size_t sz            = 0;
  char   font[WORDLEN] = "";
  char   c1[WORDLEN], c2[WORDLEN], x[WORDLEN];
  int    metrics = 0;

  while (!metrics && line(in, &ln, &sz)) {
    if (starts(ln, "FontName "))
      sscanf(ln, "FontName %255s", font);
    metrics = starts(ln, "StartCharMetrics");
  }
  if (!metrics)
    eprintf("no character metrics: not an afm font\n");
  while (line(in, &ln, &sz) && !starts(ln, "EndCharMetrics"))
    char_metrics(ln);
  chars_header(font);
  while (line(in, &ln, &sz) && !starts(ln, "StartKernPairs"))
    ;
  while (line(in, &ln, &sz) && !starts(ln, "EndKernPairs"))
    if (sscanf(ln, "KPX %255s %255s %255s", c1, c2, x) == 3)
      chars_kern(c1, c2, mkfn_units(atoi(x)));
  free(ln);
}
