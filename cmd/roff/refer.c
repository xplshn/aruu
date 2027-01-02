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
/* looks up the citations of a document and puts the references in for troff */
#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "roff.h"

// the variable which names the database searched unless -n
#define REFER_ENV "REFER"

// a longer word is found by its first six letters
enum { SEARCH_CHARS = 6 };

#define PUSH(v, n, x) ((v) = ereallocarray((v), (n) + 1, sizeof(*(v))), (v)[(n)++] = (x))

struct field {
  char  key;
  char *val;
};

struct use;

struct ref {
  struct field *field;
  int           nfields;
  struct sbuf   words; // in lower case, each between blanks
  struct use   *use;   // its citation, when references are collected
};

// a citation of a reference: one for each time, or one for all when they are collected
struct use {
  struct ref *ref;
  int         num;    // 0 until it has one
  char        suffix; // tells equal labels apart, or 0
};

// what a mark in the held output stands for
enum what { W_LABELS, W_NUMBERS, W_YEARS, W_BLOCK, W_LIST };

struct cite {
  struct use *use;
  char       *open, *close; // the text around the label, or NULL for that of the macros
};

struct mark {
  int          at;
  enum what    what;
  struct cite *cite;
  int          n;
};

static struct ref **db; // those which can be searched for
static int          ndb;
static struct use **uses; // in the order cited
static int          nuses, nextnum = 1, unlisted;

static struct sbuf  out; // what is not yet written, as labels may depend on what follows
static struct mark *marks;
static int          nmarks;
static struct cite *group; // citations with nothing between them
static int          ngroup;
static int          held; // the last line of out has no newline yet

static const char *fname;
static int         lineno;
static int         status;

static int         accumulate, bare;
static int         reversed;   // how many authors are written last name first
static const char *capitalize; // fields set in small capitals
static const char *sortkeys;
static const char *labelfield; // labels from a field
static int         labelname;  // labels from author and year
static int         namelen, yearlen;
#if FEATURE_REFER_INITIALS
static int initials;
#endif
#if FEATURE_REFER_CITE_REQUESTS
static const char *numbered, *byyear; // the macros which cite
static int         multiple;
#endif

static void
complain(const char *fmt, ...)
{
  va_list ap;
  fprintf(stderr, "%s: %s:%d: ", argv0, fname, lineno);
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  status = 1;
}

// whether a byte belongs to a word. those of utf-8 all do
static int
wordchar(int c)
{
  return isalnum((unsigned char)c) || (unsigned char)c >= 0x80;
}

// appends the words of s in lower case, each followed by a blank
static void
words_add(struct sbuf *sb, const char *s)
{
  while (*s) {
    if (!wordchar(*s)) {
      s++;
      continue;
    }
    while (wordchar(*s))
      sbuf_add(sb, tolower((unsigned char)*s++));
    sbuf_add(sb, ' ');
  }
}

/* records */

// the value of the ith field called key, or NULL
static const char *
field_nth(const struct ref *ref, int key, int i)
{
  int f;
  for (f = 0; f < ref->nfields; f++)
    if (ref->field[f].key == key && !i--)
      return ref->field[f].val;
  return NULL;
}

// the ith author of a work, who may be an institution
static const char *
author_nth(const struct ref *ref, int i)
{
  const char *a = field_nth(ref, 'A', i);
  return a || i ? a : field_nth(ref, 'Q', 0);
}

// authors and editors add up, any other field replaces what it was
static void
ref_add(struct ref *ref, int key, const char *val)
{
  struct field f;
  int          i;
  if (!*val)
    return;
  for (i = 0; key != 'A' && key != 'E' && i < ref->nfields; i++) {
    if (ref->field[i].key == key) {
      free(ref->field[i].val);
      ref->field[i].val = estrdup(val);
      return;
    }
  }
  f.key = key;
  f.val = estrdup(val);
  PUSH(ref->field, ref->nfields, f);
}

// the words a reference is found by: those of every field but X, Y and Z
static void
ref_index(struct ref *ref)
{
  int i;
  sbuf_cut(&ref->words, 0);
  sbuf_add(&ref->words, ' ');
  for (i = 0; i < ref->nfields; i++)
    if (!strchr("XYZ", ref->field[i].key))
      words_add(&ref->words, ref->field[i].val);
}

static struct ref *
ref_new(void)
{
  struct ref *ref = ecalloc(1, sizeof(*ref));
  sbuf_init(&ref->words);
  return ref;
}

// a field of a record, which the lines after it may go on with
struct record {
  int         key; // 0: no field is being read
  struct sbuf val;
};

static void
record_end(struct record *r, struct ref *ref)
{
  int n = sbuf_len(&r->val);
  while (n && isspace((unsigned char)sbuf_buf(&r->val)[n - 1]))
    n--;
  sbuf_cut(&r->val, n);
  if (r->key)
    ref_add(ref, r->key, sbuf_buf(&r->val));
  sbuf_cut(&r->val, 0);
  r->key = 0;
}

// takes a line of a record. 0 when it belongs to no field
static int
record_line(struct record *r, struct ref *ref, const char *ln)
{
  if (ln[0] == '%' && isalnum((unsigned char)ln[1])) {
    record_end(r, ref);
    r->key = (unsigned char)ln[1];
    ln += 2;
  } else if (!r->key) {
    return 0;
  } else {
    sbuf_add(&r->val, ' ');
  }
  while (isspace((unsigned char)*ln))
    ln++;
  sbuf_append(&r->val, ln);
  return 1;
}

// records have an empty line between them
static void
db_read(const char *path)
{
  struct record r    = {0};
  struct ref   *ref  = NULL;
  char         *buf  = NULL;
  size_t        size = 0;
  FILE         *fp   = fopen(path, "r");
  if (!fp)
    eprintf("open %s:", path);
  sbuf_init(&r.val);
  for (;;) {
    int end = getline(&buf, &size, fp) < 0;
    if (end || buf[strspn(buf, " \t\n")] == '\0') {
      if (ref) {
        record_end(&r, ref);
        ref_index(ref);
        PUSH(db, ndb, ref);
        ref = NULL;
      }
      if (end)
        break;
      continue;
    }
    if (!ref)
      ref = ref_new();
    buf[strcspn(buf, "\n")] = '\0';
    record_line(&r, ref, buf);
  }
  sbuf_done(&r.val);
  free(buf);
  efshut(fp, path);
}

/* searching */

// whether every word of keys is one of the reference
static int
ref_matches(struct ref *ref, const char *key)
{
  while (*key) {
    int         len   = strcspn(key, " ");
    int         most  = MAX(SEARCH_CHARS, len);
    const char *w     = sbuf_buf(&ref->words) + 1;
    int         found = 0;
    while (*w && !found) {
      int wlen = strcspn(w, " ");
      found    = MIN(wlen, most) == len && !memcmp(w, key, len);
      w += wlen + 1;
    }
    if (!found)
      return 0;
    key += len + 1;
  }
  return 1;
}

// the one reference the words find
static struct ref *
search(const char *words)
{
  struct ref *found = NULL;
  struct sbuf keys;
  int         i, n = 0;
  sbuf_init(&keys);
  words_add(&keys, words);
  for (i = 0; !sbuf_empty(&keys) && i < ndb; i++) {
    if (ref_matches(db[i], sbuf_buf(&keys))) {
      found = db[i];
      n++;
    }
  }
  sbuf_done(&keys);
  if (!n)
    complain("no reference matches %s", words);
  if (n > 1)
    complain("%d references match %s, which needs more words", n, words);
  return n == 1 ? found : NULL;
}

/* names and labels */

// where the name ends and what follows it, as Jr., begins
static int
name_len(const char *name)
{
  const char *comma = strstr(name, ", ");
  return comma ? comma - name : (int)strlen(name);
}

// where the last name starts, with its particles
static const char *
lastname(const char *name)
{
  const char *last = name, *end = name + name_len(name);
  while (name < end) {
    if (!islower((unsigned char)*last))
      last = name;
    while (name < end && *name != ' ')
      if (*name++ == '\\' && name < end)
        name++;
    while (name < end && *name == ' ')
      name++;
  }
  return last;
}

// what the ith author of a work is sorted and labelled by: a last name, or all of the
// name of an institution
static const char *
surname(const struct ref *ref, int i)
{
  const char *a = field_nth(ref, 'A', i);
  return a ? lastname(a) : author_nth(ref, i);
}

// the year of a date: its first four digits, or else its last number
static int
year(const char *d, const char **digits)
{
  int n   = 0;
  *digits = "";
  while (d && *d) {
    int len = strspn(d, "0123456789");
    if (len) {
      *digits = d;
      n       = len;
      if (len == 4)
        break;
    }
    d += len ? len : 1;
  }
  return n;
}

// the label of a citation without what tells it from equal ones
static void
base_label(struct sbuf *sb, const struct use *use)
{
  const struct ref *ref = use->ref;
  const char       *val = NULL;
  if (labelfield) {
    val = field_nth(ref, labelfield[0], 0);
    if (val)
      sbuf_append(sb, val);
  } else if (labelname && (val = surname(ref, 0))) {
    const char *name = val, *end = val + name_len(val), *y;
    int         i, n;
    // namelen counts characters, which utf-8 may spell in several bytes
    for (i = 0; name < end && (!namelen || i < namelen); i++) {
      do
        sbuf_add(sb, *name++);
      while (name < end && ((unsigned char)*name & 0xc0) == 0x80);
    }
    n = year(field_nth(ref, 'D', 0), &y);
    i = yearlen && yearlen < n ? n - yearlen : 0;
    sbuf_mem(sb, y + i, n - i);
  }
  if (!val)
    sbuf_printf(sb, "%d", use->num);
}

static void
label(struct sbuf *sb, const struct use *use)
{
  base_label(sb, use);
  if (use->suffix)
    sbuf_add(sb, use->suffix);
}

static int
numeric(void)
{
  return !labelfield && !labelname;
}

// whether what is written so far may change with what follows
static int
deferred(void)
{
  return sortkeys || !numeric();
}

/* order */

// a title or a name without the article it begins with
static const char *
title_key(const char *t)
{
  static const char *const articles[] = {"a ", "an ", "the "};
  int                      i;
  for (i = 0; i < NELEM(articles); i++)
    if (!strncasecmp(t, articles[i], strlen(articles[i])))
      return t + strlen(articles[i]);
  return t;
}

static int
value_cmp(int key, const char *a, const char *b)
{
  const char *ya, *yb;
  int         d = 0;
  if (key == 'T') {
    a = title_key(a);
    b = title_key(b);
  } else if (key == 'D') {
    year(a, &ya);
    year(b, &yb);
    d = atoi(ya) - atoi(yb);
  }
  return d ? d : strcasecmp(a, b);
}

// by the fields of sortkeys, each followed by how many of them count, + for all.
// a reference which lacks a field comes after those which have it
static int
use_cmp(const struct use *ua, const struct use *ub)
{
  const char *k = sortkeys;
#if FEATURE_REFER_PINNED
  int pa = !field_nth(ua->ref, 'H', 0), pb = !field_nth(ub->ref, 'H', 0);
  if (pa != pb)
    return pa - pb;
#endif
  while (*k) {
    int key   = (unsigned char)*k++;
    int count = 1, i;
    if (*k == '+') {
      count = INT_MAX;
      k++;
    } else if (isdigit((unsigned char)*k)) {
      char *end;
      count = strtol(k, &end, 10);
      k     = end;
    }
    for (i = 0; i < count; i++) {
      const char *va = key == 'A' ? author_nth(ua->ref, i) : field_nth(ua->ref, key, i);
      const char *vb = key == 'A' ? author_nth(ub->ref, i) : field_nth(ub->ref, key, i);
      int         d  = 0;
      if (!va && !vb)
        break;
      if (!va || !vb)
        return va ? -1 : 1;
      if (key == 'A') // last names first, and the whole names where those are alike
        d = strcasecmp(title_key(surname(ua->ref, i)), title_key(surname(ub->ref, i)));
      if (d || (d = value_cmp(key, va, vb)))
        return d;
    }
  }
  return 0;
}

// numbers those which have none yet, in the order they are listed, and tells equal
// labels apart
static void
number_uses(void)
{
  struct use **new = NULL;
  int         n    = 0, i, j;
  struct sbuf a, b;
  for (i = 0; i < nuses; i++)
    if (!uses[i]->num)
      PUSH(new, n, uses[i]);
  // by insertion: equal ones stay in the order cited
  for (i = 1; sortkeys && i < n; i++) {
    struct use *u = new[i];
    for (j = i; j && use_cmp(u, new[j - 1]) < 0; j--)
      new[j] = new[j - 1];
    new[j] = u;
  }
  for (i = 0; i < n; i++)
    new[i]->num = nextnum++;
  sbuf_init(&a);
  sbuf_init(&b);
  for (i = 0; !numeric() && i < n; i++) {
    int before = 0, equal = 0;
    sbuf_cut(&a, 0);
    base_label(&a, new[i]);
    for (j = 0; j < nuses; j++) {
      if (uses[j]->ref == new[i]->ref)
        continue;
      sbuf_cut(&b, 0);
      base_label(&b, uses[j]);
      if (!strcmp(sbuf_buf(&a), sbuf_buf(&b))) {
        equal++;
        before += uses[j]->num < new[i]->num;
      }
    }
    if (equal)
      new[i]->suffix = 'a' + before % 26;
  }
  sbuf_done(&a);
  sbuf_done(&b);
  free(new);
}

/* output */

// s with its lower case letters as smaller capitals
static void
small_capitals(struct sbuf *sb, const char *s)
{
  while (*s) {
    if (*s == '\\' && s[1]) {
      sbuf_mem(sb, s, 2);
      s += 2;
    } else if (islower((unsigned char)*s)) {
      sbuf_append(sb, "\\s-2");
      while (islower((unsigned char)*s))
        sbuf_add(sb, toupper((unsigned char)*s++));
      sbuf_append(sb, "\\s+2");
    } else {
      sbuf_add(sb, *s++);
    }
  }
}

#if FEATURE_REFER_INITIALS
// J. Smith for John Smith, and J.-P. Sartre for Jean-Paul Sartre. a particle and the
// last name stay whole
static void
put_initials(struct sbuf *sb, const char *name)
{
  const char *end = name + name_len(name), *last = lastname(name);
  while (name < last) {
    const char *beg = name;
    if (*name == '-') {
      sbuf_add(sb, *name++);
      continue;
    }
    name += strcspn(name, " .-");
    if (islower((unsigned char)*beg)) {
      sbuf_mem(sb, beg, name - beg);
    } else if (name > beg) {
      do
        sbuf_add(sb, *beg++);
      while (beg < name && ((unsigned char)*beg & 0xc0) == 0x80);
      sbuf_add(sb, '.');
    }
    name += strspn(name, " .");
    if (*name != '-')
      sbuf_add(sb, ' ');
  }
  sbuf_mem(sb, last, end - last);
  sbuf_append(sb, end);
}
#endif

// a name, last name first when asked: Smith, John, Jr.
static void
put_name(struct sbuf *sb, const char *name, int last_first)
{
  struct sbuf full;
  sbuf_init(&full);
#if FEATURE_REFER_INITIALS
  if (initials)
    put_initials(&full, name);
  else
#endif
    sbuf_append(&full, name);
  name = sbuf_buf(&full);
  if (last_first && lastname(name) != name) {
    const char *last = lastname(name), *suffix = name + name_len(name);
    int         given = last - name;
    while (given && name[given - 1] == ' ')
      given--;
    sbuf_mem(sb, last, suffix - last);
    sbuf_append(sb, ", ");
    sbuf_mem(sb, name, given);
    sbuf_append(sb, suffix);
  } else {
    sbuf_append(sb, name);
  }
  sbuf_done(&full);
}

// the authors or editors as one string: A and B, or A, B, and C
static void
join_names(struct sbuf *sb, const struct ref *ref, int key)
{
  const char *name;
  int         i, n = 0;
  while (field_nth(ref, key, n))
    n++;
  for (i = 0; (name = field_nth(ref, key, i)); i++) {
    if (i)
      sbuf_append(sb, i < n - 1 ? ", " : n > 2 ? ", and " : " and ");
    put_name(sb, name, i < reversed);
  }
}

// a field as it is printed, and the register which says what it ends in or holds
static void
put_field(struct sbuf *sb, const struct ref *ref, int key, const char *val)
{
  struct sbuf text, set;
  const char *s;
  sbuf_init(&text);
  sbuf_init(&set);
  if (key == 'A' || key == 'E')
    join_names(&text, ref, key);
  else
    sbuf_append(&text, val);
  s = sbuf_buf(&text);
  if (capitalize && strchr(capitalize, key))
    small_capitals(&set, s);
  else
    sbuf_append(&set, s);
  // .ds takes a leading quote for the start of the string
  sbuf_printf(sb, ".ds [%c %s%s\n", key, *s == '"' ? "\"" : "", sbuf_buf(&set));
  if (strchr("AOT", key))
    sbuf_printf(sb, ".nr [%c %d\n", key, strchr(".?!", s[strlen(s) - 1]) != NULL);
  if (key == 'P')
    sbuf_printf(sb, ".nr [P %d\n", strchr(s, '-') != NULL);
  if (key == 'E')
    sbuf_printf(sb, ".nr [E %d\n", field_nth(ref, 'E', 1) != NULL);
  sbuf_done(&text);
  sbuf_done(&set);
}

// the type of a reference, as the macro packages tell them apart
static int
kind(const struct ref *ref)
{
  if (field_nth(ref, 'J', 0))
    return 1;
  if (field_nth(ref, 'B', 0))
    return 3;
  if (field_nth(ref, 'G', 0) || field_nth(ref, 'R', 0))
    return 4;
  return field_nth(ref, 'I', 0) ? 2 : 0;
}

// the requests which print a reference, as the macro packages expect them
static void
block(struct sbuf *sb, const struct use *use)
{
  static const char *const kinds[] = {
      "other", "journal-article", "book", "article-in-book", "tech-report"
  };
  static const char keys[] = "ABCDEFGHIJKLMNOPQRSTUVW0123456789abcdefghijklmnopqrstuvwxyz";
  const char       *k, *val;
  int               type = kind(use->ref);
  if (!bare) {
    sbuf_append(sb, ".ds [F ");
    label(sb, use);
    sbuf_add(sb, '\n');
  }
  sbuf_append(sb, ".]-\n");
  for (k = keys; *k; k++)
    if ((val = field_nth(use->ref, *k, 0)))
      put_field(sb, use->ref, *k, val);
  sbuf_printf(sb, ".][ %d %s\n", type, kinds[type]);
}

static int
num_cmp(const void *a, const void *b)
{
  return (*(struct use *const *)a)->num - (*(struct use *const *)b)->num;
}

// every reference cited, once each, in the order of their numbers
static void
list(struct sbuf *sb)
{
  struct use **all = NULL;
  int          n   = 0, i, j;
  for (i = 0; i < nuses; i++) {
    for (j = 0; j < n && all[j]->ref != uses[i]->ref; j++)
      ;
    if (j == n)
      PUSH(all, n, uses[i]);
  }
  if (!n)
    return;
  qsort(all, n, sizeof(*all), num_cmp);
  sbuf_append(sb, ".]<\n");
  for (i = 0; i < n; i++)
    block(sb, all[i]);
  sbuf_append(sb, ".]>\n");
  free(all);
}

// the labels of citations which stand together. three or more numbers which follow
// each other are written as a range
static void
labels(struct sbuf *sb, const struct cite *cite, int n)
{
  struct use **u  = NULL;
  int          nu = 0, i, j;
  for (i = 0; i < n; i++)
    PUSH(u, nu, cite[i].use);
  if (numeric() && nu)
    qsort(u, nu, sizeof(*u), num_cmp);
  for (i = 0; i < nu; i = j) {
    for (j = i + 1; j < nu && u[j] == u[i]; j++)
      ;
    if (i)
      sbuf_append(sb, ", ");
    label(sb, u[i]);
    if (numeric()) {
      int last = i, k = j;
      for (; k < nu && u[k]->num <= u[last]->num + 1; k++)
        last = k;
      if (u[last]->num > u[i]->num + 1) {
        sbuf_append(sb, "\\-");
        label(sb, u[last]);
        j = k;
      }
    }
  }
  free(u);
}

// the labels with their brackets, which those without text between them share
static void
bracketed(struct sbuf *sb, const struct cite *cite, int n)
{
  int i, j;
  for (i = 0; !bare && i < n; i = j + 1) {
    for (j = i; j + 1 < n && !cite[j].close && !cite[j + 1].open; j++)
      ;
    sbuf_append(sb, cite[i].open ? cite[i].open : "\\*([.");
    labels(sb, cite + i, j - i + 1);
    sbuf_append(sb, cite[j].close ? cite[j].close : "\\*(.]");
  }
}

#if FEATURE_REFER_CITE_REQUESTS
// s as one argument of a macro
static void
put_argument(struct sbuf *sb, const char *s, int len)
{
  int quote = memchr(s, ' ', len) || s[0] == '"';
  int i;
  if (quote)
    sbuf_add(sb, '"');
  for (i = 0; i < len; i++) {
    if (quote && s[i] == '"')
      sbuf_add(sb, '"');
    sbuf_add(sb, s[i]);
  }
  if (quote)
    sbuf_add(sb, '"');
}

// the year, the number of authors and their last names
static void
years(struct sbuf *sb, const struct cite *cite)
{
  const struct ref *ref = cite->use->ref;
  const char       *d   = field_nth(ref, 'D', 0), *name;
  int               n   = 0, i;
  while (author_nth(ref, n))
    n++;
  sbuf_printf(sb, "%s %d", d ? d : "-", n);
  for (i = 0; (name = author_nth(ref, i)); i++) {
    const char *last = lastname(name);
    sbuf_add(sb, ' ');
    put_argument(sb, last, name + name_len(name) - last);
  }
}
#endif

// writes what is held, now that every label in it can be told
static void
flush(void)
{
  struct sbuf text;
  int         at = 0, i, j;
  number_uses();
  sbuf_init(&text);
  for (i = 0; i < nmarks; i++) {
    struct mark *m = &marks[i];
    sbuf_mem(&text, sbuf_buf(&out) + at, m->at - at);
    at = m->at;
    switch (m->what) {
      case W_LABELS:
        bracketed(&text, m->cite, m->n);
        break;
#if FEATURE_REFER_CITE_REQUESTS
      case W_NUMBERS:
        labels(&text, m->cite, m->n);
        break;
      case W_YEARS:
        if (m->n)
          years(&text, m->cite);
        break;
#endif
      case W_BLOCK:
        block(&text, m->cite->use);
        break;
      case W_LIST:
        list(&text);
        break;
      default:
        break;
    }
    for (j = 0; j < m->n; j++) {
      free(m->cite[j].open);
      free(m->cite[j].close);
    }
    free(m->cite);
  }
  sbuf_append(&text, sbuf_buf(&out) + at);
  fputs(sbuf_buf(&text), stdout);
  sbuf_done(&text);
  sbuf_cut(&out, 0);
  nmarks = 0;
}

// marks the place in the output where something goes which takes the citations
static void
mark(enum what what, struct cite *cite, int n)
{
  struct mark m = {sbuf_len(&out), what, cite, n};
  PUSH(marks, nmarks, m);
}

// after a line which cited: the references, unless they are collected
static void
blocks(const struct cite *cite, int n)
{
  int i;
  for (i = 0; !accumulate && i < n; i++) {
    struct cite *c = ecalloc(1, sizeof(*c));
    c->use         = cite[i].use;
    mark(W_BLOCK, c, 1);
  }
}

// ends the line held, with the labels of the citations which followed it. next is the
// line of the input which comes after, 0 when it does not matter
static void
end_line(int next)
{
  if (ngroup) {
    mark(W_LABELS, group, ngroup);
    sbuf_add(&out, '\n');
    blocks(group, ngroup);
    if (next)
      sbuf_printf(&out, ".lf %d\n", next);
    group  = NULL;
    ngroup = 0;
  } else if (held) {
    sbuf_add(&out, '\n');
  }
  held = 0;
  if (!deferred())
    flush();
}

// a citation of the reference
static struct use *
cite_ref(struct ref *ref)
{
  struct use *use;
  if (accumulate && ref->use)
    return ref->use;
  use      = ecalloc(1, sizeof(*use));
  use->ref = ref;
  ref->use = use;
  PUSH(uses, nuses, use);
  unlisted = 1;
  if (!deferred())
    use->num = nextnum++;
  return use;
}

/* citations */

// reads a line without its newline. NULL at the end of the input
static char *
read_line(FILE *fp)
{
  static char  *buf;
  static size_t size;
  if (getline(&buf, &size, fp) < 0)
    return NULL;
  lineno++;
  buf[strcspn(buf, "\n")] = '\0';
  return buf;
}

// from .[ to .]: words which find a reference, fields which make one or add to it
static void
citation(const char *first, FILE *fp)
{
  struct cite   c      = {NULL, first[2] ? estrdup(first + 2) : NULL, NULL};
  struct record r      = {0};
  struct ref   *fields = ref_new(), *ref = NULL;
  struct sbuf   words;
  char         *ln;
  int           start = lineno, i;
  sbuf_init(&words);
  sbuf_init(&r.val);
  while ((ln = read_line(fp)) && strncmp(ln, ".]", 2)) {
    if (!record_line(&r, fields, ln)) {
      if (!sbuf_empty(&words))
        sbuf_add(&words, ' ');
      sbuf_append(&words, ln);
    }
  }
  record_end(&r, fields);
  if (!ln)
    complain("the citation begun at line %d is not ended", start);
  else if (ln[2])
    c.close = estrdup(ln + 2);
  if (!strcmp(sbuf_buf(&words), "$LIST$")) {
    end_line(0);
    mark(W_LIST, NULL, 0);
    unlisted = 0;
    flush();
    sbuf_printf(&out, ".lf %d\n", lineno + 1);
  } else {
    if (!sbuf_empty(&words))
      ref = search(sbuf_buf(&words));
    else if (fields->nfields)
      ref = ref_new();
    else
      complain("an empty citation");
    for (i = 0; ref && i < fields->nfields; i++)
      ref_add(ref, fields->field[i].key, fields->field[i].val);
    if (ref) {
      c.use = cite_ref(ref);
      if (!held)
        complain("no line comes before the citation to take its label");
      held = 1;
      PUSH(group, ngroup, c);
    }
  }
  if (!ref) {
    free(c.open);
    free(c.close);
  }
  sbuf_done(&words);
  sbuf_done(&r.val);
}

#if FEATURE_REFER_CITE_REQUESTS
// whether the name of len bytes is one of a list which commas part
static int
listed(const char *names, const char *name, int len)
{
  while (names && len) {
    if (!strncmp(names, name, len) && (!names[len] || names[len] == ','))
      return 1;
    if ((names = strchr(names, ',')))
      names++;
  }
  return 0;
}

// marks where the labels or years of what the len bytes at s name go, and collects
// the citations
static void
cite_names(const char *s, int len, int by_year, struct cite **all, int *nall)
{
  struct cite *cite = NULL;
  int          n    = 0;
  char        *text = estrndup(s, len), *word, *rest = text;
  while ((word = strsep(&rest, multiple ? " \t," : ""))) {
    struct ref *ref;
    struct cite c = {NULL, NULL, NULL};
    if (!*word || !(ref = search(word)))
      continue;
    c.use = cite_ref(ref);
    PUSH(cite, n, c);
    PUSH(*all, *nall, c);
  }
  free(text);
  mark(by_year ? W_YEARS : W_NUMBERS, cite, n);
}

// replaces the citations of a line which the macros named by -o and -y make: .cite label
// as a request and \*[cite label] within a line. 0 when it has none
static int
requests(const char *ln)
{
  struct cite *all   = NULL;
  int          nall  = 0;
  const char  *s     = ln, *r;
  int          found = 0;
  if (ln[0] == '.') {
    int         len = strcspn(ln + 1, " ");
    const char *arg = ln + 1 + len + strspn(ln + 1 + len, " ");
    if (*arg && (listed(numbered, ln + 1, len) || listed(byyear, ln + 1, len))) {
      end_line(lineno);
      sbuf_mem(&out, ln, arg - ln);
      cite_names(arg, strlen(arg), listed(byyear, ln + 1, len), &all, &nall);
      found = 1;
      s     = arg + strlen(arg);
    }
  }
  for (r = s; (r = strstr(r, "\\*[")); r++) {
    const char *name = r + 3, *arg, *end;
    int         len  = strcspn(name, " ]");
    if (name[len] != ' ' || (!listed(numbered, name, len) && !listed(byyear, name, len)))
      continue;
    arg = name + len + 1;
    if (!(end = strchr(arg, ']')))
      continue;
    if (!found)
      end_line(lineno);
    sbuf_mem(&out, s, arg - s);
    cite_names(arg, end - arg, listed(byyear, name, len), &all, &nall);
    found = 1;
    s     = end;
    r     = end - 1;
  }
  if (found) {
    sbuf_append(&out, s);
    sbuf_add(&out, '\n');
    blocks(all, nall);
    if (!accumulate)
      sbuf_printf(&out, ".lf %d\n", lineno + 1);
    if (!deferred())
      flush();
  }
  free(all);
  return found;
}
#endif

static void
process(FILE *fp)
{
  char *ln;
  lineno = 0;
  while ((ln = read_line(fp))) {
    if (!strncmp(ln, ".[", 2)) {
      citation(ln, fp);
      continue;
    }
#if FEATURE_REFER_CITE_REQUESTS
    if ((numbered || byyear) && requests(ln))
      continue;
#endif
    end_line(lineno);
    sbuf_append(&out, ln);
    held = 1;
  }
  end_line(0);
}

static void
usage(void)
{
  eprintf(
      "usage: %s [-a[n]] [-b] [-c fields] [-e] [-f n] [-k[field]] [-l[m,n]] [-n] [-p database]\n"
      "             [-s fields]%s%s [file ...]\n",
      argv0,
      FEATURE_REFER_INITIALS ? " [-i]" : "",
      FEATURE_REFER_CITE_REQUESTS ? " [-m] [-o macros] [-y macros]" : ""
  );
}

// ?man refer: put references into a document for troff
// ?man arguments: [file ...]
// ?man Refer copies its operands, or the standard input, replacing each citation by a
// ?man label and adding the requests which print the reference cited.
// ?man
// ?man A citation is the lines from .[ to .]. The words between them find the one
// ?man reference in the databases which has them all, whatever their case. A word of six
// ?man letters or more also finds those which begin as it does. Lines which start with %
// ?man are fields, which add to the reference found, or make one where there are no words.
// ?man
// ?man The label goes at the end of the line before the citation, between the strings
// ?man `\*([.` and `\*(.]`, which the document or its macros define. Text after .[ or .] is
// ?man put there in their place. Citations with nothing between them share brackets.
// ?man
// ?man -a [n]: Write the names of the first n authors, or of all, last name first. Write n
// ?man against the letter, as in -a2.
// ?man -b: Put no labels in the text, and define none for a reference.
// ?man -c fields: Set these fields in small capitals.
// ?man -e: Collect the references and print them where the citation $LIST$ is, or at the
// ?man end. Each is printed once, however often it is cited.
// ?man -f n: Number from n on.
// ?man -k [field]: Use a field as the label, L if none is written against the letter.
// ?man -l [m,n]: Make the label of the first m letters of the last name of the first
// ?man author and the last n digits of the year. Whichever is left out is used whole. Write
// ?man them against the letter, as in -l3,2.
// ?man -n: Dont search the database which the REFER environment variable names.
// ?man -p database: Search this database. It may be given more than once.
// ?man -s fields: Sort the references by these fields, each followed by how many of them
// ?man count or by + for all, and collect them as -e does. Names sort by last name and
// ?man titles without their article.
#if FEATURE_REFER_INITIALS
// ?man -i: Print the first and middle names of authors as initials.
#endif
#if FEATURE_REFER_CITE_REQUESTS
// ?man -m: Let every word of a citation by a macro find a reference of its own.
// ?man -o macros: Also take these names, parted by commas, as citations: in the request
// ?man .name words and the string \*[name words] the words become the label.
// ?man -y macros: The same, the words becoming the year, the number of authors and their
// ?man last names.
#endif
// ?man ### The database
// ?man A database is records with an empty line between them. A line which starts with %
// ?man and a letter begins a field, and any other goes on with it.
// ?man
// ?man `%A`, `%E`
// ?man : An author and an editor. Each may be given several times.
// ?man `%Q`
// ?man : The author, when it is not a person.
// ?man `%T`, `%B`, `%J`, `%S`
// ?man : The title, and that of the book, journal or series it is part of.
// ?man `%V`, `%N`, `%P`
// ?man : The volume, the number and the pages.
// ?man `%I`, `%C`, `%D`
// ?man : The publisher, the city and the date.
// ?man `%R`, `%G`
// ?man : The number of a report, and that of a government or other registry.
// ?man `%O`, `%K`, `%L`
// ?man : Other words to print, words to find it by and a label.
// ?man `%X`, `%Y`, `%Z`
// ?man : Fields which are not searched.
#if FEATURE_REFER_PINNED
// ?man `%H`
// ?man : The reference sorts before those without it.
#endif
// ?man ### What is written
// ?man For each reference the string [F is defined as its label, the macro ]- is called,
// ?man a string [X is defined for each field %X, and the macro ][ is called with the type
// ?man of the reference: 0 other, 1 journal-article, 2 book, 3 article-in-book and 4
// ?man tech-report. The registers [A, [T and [O are 1 when the field ends a sentence, [P
// ?man when the pages are a range and [E when there are several editors. Collected
// ?man references stand between calls of the macros ]< and ]>.
// ?man ## ENVIRONMENT
// ?man `REFER`
// ?man : A database to search.
// ?man ## DIAGNOSTICS
// ?man A citation which finds no reference, or more than one, is reported with the file and
// ?man line and left out, and the exit status is 1.
// ?man ## SEE ALSO
// ?man eqn(1), tbl(1), troff(1)
// ?man ## HISTORY
// ?man Refer was written by Mike Lesk at Bell Laboratories. This one descends from
// ?man neatrefer, by Ali Gholami Rudi.

// an argument which only counts when it is part of the word of its option
#define ATTACHED() (argv[0][1] ? (brk_ = 1, &argv[0][1]) : "")

int
main(int argc, char *argv[])
{
  const char **databases  = NULL, *arg;
  int          ndatabases = 0, usedefault = 1, i;
  char        *end;

  ARGBEGIN
  {
    case 'a':
      arg      = ATTACHED();
      reversed = *arg ? estrtonum(arg, 0, INT_MAX) : INT_MAX;
      break;
    case 'b':
      bare = 1;
      break;
    case 'c':
      capitalize = EARGF(usage());
      break;
    case 'e':
      accumulate = 1;
      break;
    case 'f':
      nextnum = estrtonum(EARGF(usage()), 1, INT_MAX);
      break;
    case 'k':
      arg        = ATTACHED();
      labelfield = *arg ? arg : "L";
      break;
    case 'l':
      arg       = ATTACHED();
      labelname = 1;
      namelen   = strtol(arg, &end, 10);
      if (*end == ',')
        yearlen = strtol(end + 1, &end, 10);
      if (*end || namelen < 0 || yearlen < 0)
        usage();
      break;
    case 'n':
      usedefault = 0;
      break;
    case 'p':
      arg = EARGF(usage());
      PUSH(databases, ndatabases, arg);
      break;
    case 's':
      sortkeys   = EARGF(usage());
      accumulate = 1;
      break;
#if FEATURE_REFER_INITIALS
    case 'i':
      initials = 1;
      break;
#endif
#if FEATURE_REFER_CITE_REQUESTS
    case 'm':
      multiple = 1;
      break;
    case 'o':
      numbered = EARGF(usage());
      break;
    case 'y':
      byyear = EARGF(usage());
      break;
#endif
    default:
      usage();
  }
  ARGEND

  for (i = 0; i < ndatabases; i++)
    db_read(databases[i]);
  if (usedefault && (arg = getenv(REFER_ENV)) && *arg)
    db_read(arg);
  free(databases);
  sbuf_init(&out);
  fname = "<stdin>";
  if (!argc)
    process(stdin);
  for (i = 0; i < argc; i++) {
    int   std = !strcmp(argv[i], "-");
    FILE *fp  = std ? stdin : fopen(argv[i], "r");
    if (!fp) {
      weprintf("open %s:", argv[i]);
      status = 1;
      continue;
    }
    fname = std ? "<stdin>" : argv[i];
    sbuf_printf(&out, ".lf 1 %s\n", std ? "-" : argv[i]);
    process(fp);
    if (!std)
      efshut(fp, argv[i]);
  }
  if (accumulate && unlisted)
    mark(W_LIST, NULL, 0);
  flush();
  return fshut(stdout, "<stdout>") || status;
}
