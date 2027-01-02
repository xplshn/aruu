/* see LICENSE file for copyright and license details */

#include <stdlib.h>

#include "utf.h"
#include "util.h"

static int cflag = 0;
static int dflag = 0;
static int sflag = 0;

struct range {
  Rune   start;
  Rune   end;
  size_t quant;
};

static struct {
  char *name;
  int (*check)(Rune);
} classes[] = {
    {"alnum", isalnumrune},
    {"alpha", isalpharune},
    {"blank", isblankrune},
    {"cntrl", iscntrlrune},
    {"digit", isdigitrune},
    {"graph", isgraphrune},
    {"lower", islowerrune},
    {"print", isprintrune},
    {"punct", ispunctrune},
    {"space", isspacerune},
    {"upper", isupperrune},
    {"xdigit", isxdigitrune},
};

#define ISLOWERBIT 1U << 6
#define ISUPPERBIT 1U << 10

static struct range *set1       = NULL;
static size_t        set1ranges = 0;
static unsigned      set1checks = 0;
static struct range *set2       = NULL;
static size_t        set2ranges = 0;
static unsigned      set2checks = 0;

static int
check(Rune rune, unsigned checks)
{
  size_t i;

  for (i = 0; checks && i < LEN(classes); i++, checks >>= 1)
    if (checks & 1 && classes[i].check(rune))
      return 1;

  return 0;
}

static size_t
rangelen(struct range r)
{
  return (r.end - r.start + 1) * r.quant;
}

static size_t
setlen(struct range *set, size_t setranges)
{
  size_t len = 0, i;

  for (i = 0; i < setranges; i++)
    len += rangelen(set[i]);

  return len;
}

static int
rstrmatch(Rune *r, char *s, size_t n)
{
  size_t i;

  for (i = 0; i < n; i++)
    if (r[i] != s[i])
      return 0;
  return 1;
}

static size_t
makeset(char *str, struct range **set, unsigned *checks)
{
  Rune  *rstr;
  size_t bytes, len, i, j, m, n;
  size_t q, setranges = 0;
  int    factor, base;

  /* the set has the bytes unescape wrote, a NUL among them: its length, not a string's, counts them
   */
  bytes = unescape(str);
  /* rstr defines at most len ranges */
  rstr = ereallocarray(NULL, utfmemlen(str, bytes) + 1, sizeof(*rstr));
  len  = utfntorunestr(str, bytes, rstr);
  *set = ereallocarray(NULL, len, sizeof(**set));

  for (i = 0; i < len; i++) {
    if (rstr[i] == '[') {
      j = i;
    nextbrack:
      if (j >= len)
        goto literal;
      for (m = j; m < len; m++)
        if (rstr[m] == ']') {
          j = m;
          break;
        }
      if (j == i)
        goto literal;

      /* CLASSES [=EQUIV=] (skip) */
      if (j - i > 3 && rstr[i + 1] == '=' && rstr[m - 1] == '=') {
        if (j - i != 4)
          goto literal;
        (*set)[setranges].start = rstr[i + 2];
        (*set)[setranges].end   = rstr[i + 2];
        (*set)[setranges].quant = 1;
        setranges++;
        i = j;
        continue;
      }

      /* CLASSES [:CLASS:] */
      if (j - i > 3 && rstr[i + 1] == ':' && rstr[m - 1] == ':') {
        for (n = 0; n < LEN(classes); n++) {
          if (rstrmatch(rstr + i + 2, classes[n].name, j - i - 3)) {
            *checks |= 1 << n;
            i = j;
            break;
          }
        }
        if (n < LEN(classes))
          continue;
        eprintf("Invalid character class.\n");
      }

      /* REPEAT [_*n] (only allowed in set2) */
      if (j - i > 2 && rstr[i + 2] == '*') {
        /* check if right side of '*' is a number */
        q      = 0;
        factor = 1;
        base   = (rstr[i + 3] == '0') ? 8 : 10;
        for (n = j - 1; n > i + 2; n--) {
          if (rstr[n] < '0' || rstr[n] > '9') {
            n = 0;
            break;
          }
          q += (rstr[n] - '0') * factor;
          factor *= base;
        }
        if (n == 0) {
          j = m + 1;
          goto nextbrack;
        }
        (*set)[setranges].start = rstr[i + 1];
        (*set)[setranges].end   = rstr[i + 1];
        (*set)[setranges].quant = q ? q : setlen(set1, MAX(set1ranges, 1));
        setranges++;
        i = j;
        continue;
      }

      j = m + 1;
      goto nextbrack;
    }
  literal:
    /* RANGES [_-__-_], _-__-_ */
    /* LITERALS _______ */
    (*set)[setranges].start = rstr[i];

    if (i < len - 2 && rstr[i + 1] == '-' && rstr[i + 2] >= rstr[i])
      i += 2;
    (*set)[setranges].end   = rstr[i];
    (*set)[setranges].quant = 1;
    setranges++;
  }

  free(rstr);
  return setranges;
}

static void
usage(void)
{
  eprintf("usage: %s [-cCds] set1 [set2]\n", argv0);
}

// whether r is in a set, by a range or by one of its classes
static int
inset(Rune r, const struct range *set, size_t setranges, unsigned checks)
{
  size_t i;

  for (i = 0; i < setranges; i++)
    if (set[i].start <= r && r <= set[i].end)
      return 1;
  return check(r, checks);
}

// what becomes of a rune: 0 when it is deleted, else 1 with the rune to write in *r
static int
translate(Rune *r)
{
  size_t off1, off2, i, m;

  for (i = 0, off1 = 0; i < set1ranges; off1 += rangelen(set1[i]), i++) {
    if (set1[i].start <= *r && *r <= set1[i].end) {
      if (dflag)
        return cflag;
      if (cflag)
        return 1;

      /* map r to set2 */
      if (set2checks) {
        if (set2checks == ISLOWERBIT)
          *r = tolowerrune(*r);
        else
          *r = toupperrune(*r);
      } else {
        off1 += *r - set1[i].start;
        if (off1 > setlen(set2, set2ranges) - 1) {
          *r = set2[set2ranges - 1].end;
          return 1;
        }
        for (m = 0, off2 = 0; m < set2ranges; m++) {
          if (off2 + rangelen(set2[m]) > off1) {
            m++;
            break;
          }
          off2 += rangelen(set2[m]);
        }
        m--;
        *r = set2[m].start + (off1 - off2) / set2[m].quant;
      }
      return 1;
    }
  }
  if (check(*r, set1checks)) {
    if (cflag)
      return 1;
    if (dflag)
      return 0;
  } else if (!cflag) {
    return 1;
  } else if (dflag) {
    return 0;
  }
  if (set2checks) {
    if (set2checks == ISLOWERBIT)
      *r = tolowerrune(*r);
    else
      *r = toupperrune(*r);
  } else {
    *r = set2[set2ranges - 1].end;
  }
  return 1;
}

// whether -s makes one of a run of this rune in the output: it is in the set
// that names what is squeezed, which is the last one given
static int
squeezed(Rune r, int sets)
{
  if (!sflag)
    return 0;
  return sets == 1 ? inset(r, set1, set1ranges, set1checks)
                   : inset(r, set2, set2ranges, set2checks);
}

// ?man tr: translate characters
// ?man arguments: set1 [set2]
// ?man Translate, squeeze, or delete characters from standard input.
int
main(int argc, char *argv[])
{
  // the answers for the ascii runes, worked out once
  struct {
    Rune to;
    char keep, squeeze;
  } ascii[Runeself];
  Rune r, lastrune = 0;
  int  ret = 0, i, keep, squeeze, only;

  ARGBEGIN
  {
    // ?man -c: Take the complement of the first set.
    case 'c':
    // ?man -C: Take the complement of the first set.
    case 'C':
      cflag = 1;
      break;
    // ?man -d: Delete the characters of the first set.
    case 'd':
      dflag = 1;
      break;
    // ?man -s: Squeeze a run of one character of the last set into one.
    case 's':
      sflag = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (!argc || argc > 2 || (dflag == sflag && argc != 2) || (dflag && argc != 1))
    usage();

  set1ranges = makeset(argv[0], &set1, &set1checks);
  if (argc == 2) {
    set2ranges = makeset(argv[1], &set2, &set2checks);
    /* sanity checks as we are translating */
    if (!set2ranges && !set2checks)
      eprintf("cannot map to an empty set.\n");
    if (set2checks && set2checks != ISLOWERBIT && set2checks != ISUPPERBIT) {
      eprintf("can only map to 'lower' and 'upper' class.\n");
    }
  }
  // squeezing alone writes every rune as it is
  only = argc == 1 && sflag;
  for (i = 0; i < Runeself; i++) {
    r             = i;
    ascii[i].keep = only || translate(&r);
    ascii[i].to   = r;
    if (ascii[i].keep)
      ascii[i].squeeze = squeezed(r, argc);
  }

  while (efgetrune(&r, stdin, "<stdin>")) {
    if (r < Runeself) {
      keep    = ascii[r].keep;
      squeeze = keep && ascii[r].squeeze;
      r       = ascii[r].to;
    } else {
      keep    = only || translate(&r);
      squeeze = keep && squeezed(r, argc);
    }
    if (!keep || (squeeze && r == lastrune))
      continue;
    efputrune(&r, stdout, "<stdout>");
    lastrune = r;
  }

  ret |= fshut(stdin, "<stdin>") | fshut(stdout, "<stdout>");
  return ret;
}
