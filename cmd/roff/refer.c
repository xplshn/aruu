/*
 * Copyright (C) 2011-2017 Ali Gholami Rudi <ali at rudi dot ir>
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "roff.h"

enum {
  KEYS     = 128, /* %A to %Z, indexed by the letter */
  LABEL    = 256, /* the label of a citation */
  CITATION = 256  /* citations between one pair of brackets */
};

struct ref {
  char  *keys[KEYS];
  char **auth;
  int    nauth;
  int    id; /* the order it was first cited in, or -1 */
};

static struct ref *refs;
static size_t      nrefs, refs_sz;
static int        *cites; /* indexes of the cited, by id */
static int         ncites;
static int         inserted;
static int         multiref;
static int         accumulate;
static int         initials;
static int         sorted_by_author;
static const char *refmac;
static const char *refmac_auth;

/* the fields a reference is printed with, and those which also set a register */
static const char        fields[]      = "LTABERJDVNPITOH";
static const char        fields_flag[] = "OP";
static const char *const kinds[]       = {"Other", "Article", "Book", "In book", "Report"};

/* the next line of fp in *buf, or NULL at its end */
static char *
nextline(char **buf, size_t *size, FILE *fp)
{
  return getline(buf, size, fp) < 0 ? NULL : *buf;
}

/* s without the blanks and the newline at its end */
static void
rstrip(char *s)
{
  size_t n = strlen(s);

  while (n && (s[n - 1] == ' ' || s[n - 1] == '\n'))
    s[--n] = '\0';
}

/* an author, with -i as J. Smith */
static char *
author(const char *name)
{
  struct sbuf out;
  const char *beg;

  if (!initials)
    return estrdup(name);
  sbuf_init(&out);
  while (*(name += strspn(name, " ."))) {
    beg = name;
    name += strcspn(name, " .");
    if (sbuf_len(&out))
      sbuf_add(&out, ' ');
    /* a particle (van) and the last name stay whole */
    if (islower((unsigned char)*beg) || !*name) {
      sbuf_mem(&out, beg, name - beg);
      continue;
    }
    do {
      sbuf_add(&out, *beg++);
      sbuf_add(&out, '.');
      while (beg < name && *beg != '-')
        beg++;
      if (*beg == '-') /* J.-K. Smith */
        sbuf_add(&out, *beg++);
    } while (beg < name);
  }
  return sbuf_out(&out);
}

static void
db_field(struct ref *ref, char *ln)
{
  int   key = ln[1];
  char *val;

  if (ln[0] != '%' || key < 'A' || key > 'Z')
    return;
  for (val = ln + 2; isspace((unsigned char)*val); val++)
    ;
  rstrip(val);
  if (key == 'A') {
    ref->auth               = ereallocarray(ref->auth, ref->nauth + 1, sizeof(ref->auth[0]));
    ref->auth[ref->nauth++] = author(val);
  } else {
    free(ref->keys[key]);
    ref->keys[key] = estrdup(val);
  }
}

/* records are runs of %X lines with an empty line between them */
static void
db_read(const char *path)
{
  char       *buf  = NULL;
  size_t      size = 0;
  char       *ln;
  struct ref *ref = NULL;
  FILE       *fp  = fopen(path, "r");

  if (!fp)
    eprintf("open %s:", path);
  while ((ln = nextline(&buf, &size, fp))) {
    if (ln[0] == '\n') {
      ref = NULL;
      continue;
    }
    if (!ref) {
      if (nrefs == refs_sz) {
        refs_sz = refs_sz ? refs_sz * 2 : 64;
        refs    = ereallocarray(refs, refs_sz, sizeof(refs[0]));
      }
      ref = &refs[nrefs++];
      memset(ref, 0, sizeof(*ref));
      ref->id = -1;
    }
    db_field(ref, ln);
  }
  free(buf);
  efshut(fp, path);
}

static int
ref_kind(const struct ref *r)
{
  if (r->keys['J'])
    return 1;
  if (r->keys['B'])
    return 3;
  if (r->keys['R'])
    return 4;
  if (r->keys['I'])
    return 2;
  return 0;
}

static void
ref_print(const struct ref *ref, int id)
{
  int kind = ref_kind(ref);
  int j;

  printf(".ds [F %d\n.]-\n", id);
  for (j = 0; j < ref->nauth; j++)
    printf("%s%s", j ? ", " : ".ds [A ", ref->auth[j]);
  if (ref->nauth)
    putchar('\n');
  for (j = 'B'; j <= 'Z'; j++) {
    if (!ref->keys[j] || !strchr(fields, j))
      continue;
    printf(".ds [%c %s\n", j, ref->keys[j]);
    if (strchr(fields_flag, j))
      printf(".nr [%c 1\n", j);
  }
  printf(".][ %d %s\n", kind, kinds[kind]);
}

static const char *
lastname(const char *name)
{
  const char *last = name;

  while (*name) {
    if (!islower((unsigned char)*last))
      last = name;
    while (*name && *name != ' ')
      if (*name++ == '\\' && *name)
        name++;
    while (*name == ' ')
      name++;
  }
  return last;
}

/* references marked %H come first, those without an author last */
static int
ref_cmp(const void *a, const void *b)
{
  int               i1 = *(const int *)a, i2 = *(const int *)b;
  const struct ref *r1 = &refs[i1], *r2 = &refs[i2];
  int               d;

  if (!r1->nauth != !r2->nauth)
    return r1->nauth ? -1 : 1;
  if (!r1->keys['H'] != !r2->keys['H'])
    return r1->keys['H'] ? -1 : 1;
  d = r1->nauth ? strcmp(lastname(r1->auth[0]), lastname(r2->auth[0])) : 0;
  return d ? d : r1->id - r2->id;
}

static void
ref_all(void)
{
  int *order;
  int  i;

  if (!ncites)
    return;
  order = ereallocarray(NULL, ncites, sizeof(order[0]));
  memcpy(order, cites, ncites * sizeof(order[0]));
  if (sorted_by_author)
    qsort(order, ncites, sizeof(order[0]), ref_cmp);
  fputs(".]<\n", stdout);
  for (i = 0; i < ncites; i++)
    ref_print(&refs[order[i]], refs[order[i]].id + 1);
  fputs(".]>", stdout);
  free(order);
}

/* the id of the reference labelled label, cited now. -1 when there is none */
static int
cite(const char *label)
{
  size_t i;

  for (i = 0; i < nrefs; i++)
    if (refs[i].keys['L'] && !strcmp(label, refs[i].keys['L']))
      break;
  if (i == nrefs) {
    weprintf("no reference is labelled %s\n", label);
    return -1;
  }
  if (refs[i].id < 0) {
    cites           = ereallocarray(cites, ncites + 1, sizeof(cites[0]));
    refs[i].id      = ncites;
    cites[ncites++] = i;
  }
  return refs[i].id;
}

/* s as one argument of a macro */
static void
print_argument(const char *s)
{
  if (!strchr(s, ' ') && s[0] != '"') {
    fputs(s, stdout);
    return;
  }
  putchar('"');
  for (; *s; s++) {
    if (*s == '"')
      putchar('"');
    putchar(*s);
  }
  putchar('"');
}

static int
int_cmp(const void *a, const void *b)
{
  return *(const int *)a - *(const int *)b;
}

/* ids as numbers, three or more which follow each other as a range */
static void
print_numbers(int *id, int n)
{
  int i = 0;

  qsort(id, n, sizeof(id[0]), int_cmp);
  while (i < n) {
    int beg = i++;

    while (i < n && id[i] == id[i - 1] + 1)
      i++;
    printf("%s%d", beg ? "," : "", id[beg] + 1);
    if (beg != i - 1)
      printf("%s%d", beg < i - 2 ? "\\-" : ",", id[i - 1] + 1);
  }
}

/* replaces the labels at s, up to ], with numbers or with year and authors. the ids cited go to id
 */
static int
cite_labels(int *id, const char *s, int by_author)
{
  static const char blank[] = " \t\n,";
  char              label[LABEL];
  int               n = 0;
  int               i;

  while (!n || multiref) {
    size_t len;

    s += strspn(s, blank);
    len = strcspn(s, " \t\n,]");
    if (len >= sizeof(label))
      eprintf("a label is longer than %d bytes\n", LABEL - 1);
    memcpy(label, s, len);
    label[len] = '\0';
    s += len;
    if (!strcmp("$LIST$", label)) {
      ref_all();
      break;
    }
    if (n == CITATION)
      eprintf("more than %d references in one citation\n", CITATION);
    if ((id[n] = cite(label)) >= 0)
      n++;
    if (!*s || *s == '\n' || *s == ']')
      break;
  }
  if (!by_author) {
    print_numbers(id, n);
  } else if (n) {
    const struct ref *ref = &refs[cites[id[0]]];

    printf("%s %d", ref->keys['D'] ? ref->keys['D'] : "-", ref->nauth);
    for (i = 0; i < ref->nauth; i++) {
      putchar(' ');
      print_argument(lastname(ref->auth[i]));
    }
  }
  return n;
}

/* the name of the request of the line s, into mac. 0 when arguments follow it */
static int
request_name(char *mac, size_t size, const char *s)
{
  size_t len = strcspn(s + 1, " ");

  if (s[0] != '.' || s[1 + len] != ' ' || len >= size)
    return 1;
  memcpy(mac, s + 1, len);
  mac[len] = '\0';
  return 0;
}

/* the same for the string interpolation \*[name arguments] at s */
static int
string_name(char *mac, size_t size, const char *s)
{
  size_t len;

  if (strncmp(s, "\\*[", 3))
    return 1;
  len = strcspn(s + 3, " ");
  if (s[3 + len] != ' ' || len >= size)
    return 1;
  memcpy(mac, s + 3, len);
  mac[len] = '\0';
  return 0;
}

/* whether mac is one of the names of the list, which commas part */
static int
listed(const char *list, const char *mac)
{
  size_t len = strlen(mac);

  while (len && list) {
    if (!strncmp(list, mac, len) && (!list[len] || list[len] == ','))
      return 1;
    if ((list = strchr(list, ',')))
      list++;
  }
  return 0;
}

static void
insert(const int *id, int n)
{
  int i;

  for (i = 0; !accumulate && i < n; i++)
    ref_print(&refs[cites[id[i]]], ++inserted);
}

static void
process(FILE *in)
{
  char   mac[LABEL];
  int    id[CITATION];
  char  *buf  = NULL;
  size_t size = 0;
  char  *ln, *s, *r;

  while ((ln = nextline(&buf, &size, in))) {
    int n = 0;

    /* over several lines: .[ label .] */
    if (!strncmp(ln, ".[", 2)) {
      fwrite(ln + 2, 1, strcspn(ln + 2, "\n"), stdout);
      if ((ln = nextline(&buf, &size, in))) {
        n = cite_labels(id, ln, 0);
        while (ln && strncmp(ln, ".]", 2))
          ln = nextline(&buf, &size, in);
        if (ln)
          fputs(ln + 2, stdout);
      }
      insert(id, n);
      continue;
    }
    /* on a request of its own: .cite label */
    if (ln[0] == '.' && !request_name(mac, sizeof(mac), ln)
        && (listed(refmac, mac) || listed(refmac_auth, mac))) {
      size_t i = strcspn(ln, " ");

      i += strspn(ln + i, " ");
      fwrite(ln, 1, i, stdout);
      n = cite_labels(id, ln + i, listed(refmac_auth, mac));
      fputs(ln + i + strcspn(ln + i, " \n"), stdout);
      insert(id, n);
      continue;
    }
    /* inside a line: \*[cite label] */
    for (s = r = ln; (r = strchr(r, '\\')); r++) {
      if (string_name(mac, sizeof(mac), r) || (!listed(refmac, mac) && !listed(refmac_auth, mac))
          || !strchr(r, ']'))
        continue;
      r = strchr(r, ' ') + 1;
      fwrite(s, 1, r - s, stdout);
      n = cite_labels(id, r, listed(refmac_auth, mac));
      s = r + strcspn(r, " ]");
      r = s - 1;
    }
    fputs(s, stdout);
    insert(id, n);
  }
  free(buf);
}

static void
usage(void)
{
  eprintf("usage: %s [-eim] [-a macros] [-o macros] [-p database] [-s a] <input >output\n", argv0);
}

// ?man refer: put references into a document for troff
// ?man Refer copies its standard input, replacing each citation with a number or
// ?man with the year and authors, and adds the macros which print the reference
// ?man cited. A citation is the lines from .[ to .], a request, or a string.
// ?man
// ?man -a macros: Take the names, parted by commas, as citations by year and author.
// ?man -e: Accumulate the references, to be printed where $LIST$ is cited.
// ?man -i: Print the first and middle names of authors as initials.
// ?man -m: Let one citation name several references.
// ?man -o macros: Take the names, parted by commas, as numbered citations.
// ?man -p database: Read references from the database.
// ?man -s key: Sort accumulated references. The key a sorts by the last name of the
// ?man first author.
// ?man ## SEE ALSO
// ?man eqn(1), dpost(1), troff(1)
int
main(int argc, char *argv[])
{
  ARGBEGIN
  {
    case 'a':
      refmac_auth = EARGF(usage());
      break;
    case 'e':
      accumulate = 1;
      break;
    case 'i':
      initials = 1;
      break;
    case 'm':
      multiref = 1;
      break;
    case 'o':
      refmac = EARGF(usage());
      break;
    case 'p':
      db_read(EARGF(usage()));
      break;
    case 's':
      if (strcmp(EARGF(usage()), "a"))
        usage();
      sorted_by_author = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (argc || (multiref && refmac_auth))
    usage();
  process(stdin);
  return fshut(stdout, "<stdout>");
}
