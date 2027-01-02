/* see LICENSE file for copyright and license details */
/* the marked lines of a source made into a page */
#include "mkman.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENGLISH "en-us"
#define SEE_ALSO "SEE ALSO"
#define STANDARDS "STANDARDS"

const char *const section_titles[] = { "EXAMPLES", "FILES",       "ENVIRONMENT", NULL,
                                       SEE_ALSO,   "DIAGNOSTICS", STANDARDS,     "BUGS",
                                       "HISTORY" };
const size_t      section_count    = sizeof section_titles / sizeof *section_titles;

// what the parse of one page needs everywhere
static struct {
  const struct source *src;
  const char          *locale, *images;
  strs_t               deps;
  int                  untranslated, first_untranslated;
} at;

// the page is checked in english, as the lines of a translation are not those of the source
static void
prose(const char *text, int first, int last)
{
  if (!strcmp(at.locale, ENGLISH))
    lint_sentences(at.src->path, text, first, last);
}

static int
is_key(const char *s)
{
  if (*s != '@' || !isalpha((unsigned char)s[1]))
    return 0;
  s++;
  free(take(&s, is_word));
  return !*s;
}

// the text of @name from the message files, or s as it is
static char *
localize(char *s, int line)
{
  if (is_key(s))
    return copy(msg_text(s + 1, at.locale, at.src->path, line));
  if (*s && strcmp(at.locale, ENGLISH) && !at.untranslated++)
    at.first_untranslated = line;
  return s;
}

/* synopsis forms */

static enum syn_kind
classify(const strs_t *word, size_t i, int explicit, int top, int seen_word)
{
  const char *t    = word->v[i];
  const char *prev = i ? word->v[i - 1] : "";
  const char *next = i + 1 < word->n ? word->v[i + 1] : "";
  size_t      n    = strlen(t);

  if (*t == '-')
    return SYN_FLAG;
  if ((*t == '<' && t[n - 1] == '>') || strstr(t, "...") || strpbrk(t, "/=:"))
    return SYN_ARG;
  if (!strcmp(prev, "|") || !strcmp(next, "|"))
    return explicit ? SYN_COMMAND : SYN_ARG;
  if (*prev != '-' && explicit && top && !seen_word && !strcmp(next, "["))
    return SYN_COMMAND;
  return SYN_ARG;
}

// -abc stands for -a -b -c
static int
grouped(syns_t *out, const char *t)
{
  if (strlen(t) < 3 || *t != '-')
    return 0;
  for (const char *p = t + 1; *p; p++)
    if (!isalnum((unsigned char)*p))
      return 0;
  for (const char *p = t + 1; *p; p++) {
    struct syn s      = {SYN_FLAG, NULL, {0}};
    char       two[3] = {'-', *p, '\0'};

    s.text = copy(two);
    PUSH(*out, s);
  }
  return 1;
}

static syns_t
sequence(const strs_t *word, size_t *i, const char *closer, int explicit, int line)
{
  syns_t out = {0};
  size_t start = *i;
  int    seen_word = 0;

  for (; *i < word->n; ++*i) {
    const char *t = word->v[*i];
    struct syn  s = {SYN_PIPE, NULL, {0}};

    if (!strcmp(t, "]") || !strcmp(t, "}")) {
      if (!closer || strcmp(t, closer))
        die_at(at.src->path, line, "a %s with nothing it closes", t);
      if (!out.n)
        die_at(at.src->path, line, "an empty group");
      return out;
    }
    if (!strcmp(t, "[") || !strcmp(t, "{")) {
      s.kind = *t == '[' ? SYN_OPTIONAL : SYN_REQUIRED;
      ++*i;
      s.kids = sequence(word, i, *t == '[' ? "]" : "}", explicit, line);
    } else if (!strcmp(t, "|")) {
      const char *next = *i + 1 < word->n ? word->v[*i + 1] : "]";
      const char *prev = *i > start ? word->v[*i - 1] : closer ? "[" : "";

      if (strchr("|]}", *next) || (*prev && strchr("|[{", *prev)))
        die_at(at.src->path, line, "a | with nothing beside it");
      s.text = "|";
    } else if (!strcmp(t, "...")) {
      if (!out.n)
        die_at(at.src->path, line, "a ... with nothing before it");
      if (out.v[out.n - 1].kind == SYN_ARG) {
        struct buf b = {0};

        putf(&b, "%s ...", out.v[out.n - 1].text);
        out.v[out.n - 1].text = b.s;
        continue;
      }
      s.kind = SYN_LITERAL;
      s.text = "...";
    } else {
      if ((*t == '<') != (t[strlen(t) - 1] == '>') || !strcmp(t, "<>"))
        die_at(at.src->path, line, "a malformed <name>: %s", t);
      if (grouped(&out, t))
        continue;
      s.text = word->v[*i];
      // a quoted word is typed as it stands, which its place cannot tell of a subcommand
      if (strlen(t) > 2 && *t == '`' && t[strlen(t) - 1] == '`') {
        s.kind = SYN_COMMAND;
        s.text = copyn(t + 1, strlen(t) - 2);
      } else {
        s.kind = classify(word, *i, explicit, !closer, seen_word);
      }
      seen_word |= s.kind != SYN_FLAG;
    }
    PUSH(out, s);
  }
  if (closer)
    die_at(at.src->path, line, "a group without its %s", closer);
  return out;
}

static syns_t
synopsis(const char *s, int explicit, int line)
{
  strs_t word = lex_words(s);
  size_t i    = 0;

  return sequence(&word, &i, NULL, explicit, line);
}

/* blocks */

// a label line and then ": what it is"
static int
is_item(const struct token *v, size_t i, size_t n)
{
  return i + 1 < n && v[i].kind == T_TEXT && v[i + 1].kind == T_TERM;
}

// whether the line goes on the text above it
static int
is_text(const struct token *v, size_t i, size_t n)
{
  return i < n && v[i].kind == T_TEXT && !is_item(v, i, n);
}

static void
words(struct buf *b, const char *s)
{
  if (!*s)
    return;
  if (b->n)
    put(b, " ", 1);
  puts_buf(b, s);
}

// first, and the text lines which follow it, as one sentence run
static inls_t
run_on(char *first, int line, const struct token *v, size_t *i, size_t n)
{
  struct buf b    = {0};
  int        last = line;

  put(&b, "", 0);
  words(&b, localize(first, line));
  for (; is_text(v, *i, n); ++*i) {
    words(&b, localize(v[*i].text, v[*i].no));
    last = v[*i].no;
  }
  prose(b.s, line, last);
  return lex_inline(b.s);
}

static struct item
item(const struct token *v, size_t *i, size_t n)
{
  struct item it = {0};

  it.label = lex_inline(localize(v[*i].text, v[*i].no));
  *i += 2;
  it.body = run_on(v[*i - 1].text, v[*i - 1].no, v, i, n);
  return it;
}

static struct item
check(const struct token *v, size_t *i, size_t n)
{
  const struct token *t  = &v[*i];
  struct item         it = {0};
  const char         *s  = t->arg;

  if (skip(&s, "if ")) {
    it.built = config_condition(s);
    if (it.built < 0)
      die_at(at.src->path, t->no, "a condition which cannot be read");
  } else {
    it.built = *s == 'x';
  }
  ++*i;
  it.body = run_on(t->text, t->no, v, i, n);
  return it;
}

static int
ref_order(const void *a, const void *b)
{
  const struct ref *x = a, *y = b;
  int               c = strcmp(x->section, y->section);
  const char       *p = x->name, *q = y->name;

  if (c)
    return c;
  while (*p && tolower((unsigned char)*p) == tolower((unsigned char)*q))
    p++, q++;
  return tolower((unsigned char)*p) - tolower((unsigned char)*q);
}

// a list of name(section) with commas, the same in every language
static struct block
see_also(const struct token *v, size_t n)
{
  struct block b = {0};

  b.kind = BLK_SEE_ALSO;
  for (size_t i = 0; i < n; i++) {
    const char *s = v[i].text;

    if (v[i].kind == T_BLANK)
      continue;
    if (v[i].kind != T_TEXT)
      s = "";
    do {
      struct ref ref;

      skip_space(&s);
      if (!*s)
        break;
      if (!lex_reference(trim(take_until(&s, ",")), &ref))
        die_at(at.src->path, v[i].no, "SEE ALSO holds name(section), with commas between");
      PUSH(b.refs, ref);
    } while (skip(&s, ","));
  }
  qsort(b.refs.v, b.refs.n, sizeof *b.refs.v, ref_order);
  return b;
}

// "image: FILE what it shows", the file beside the source
static struct block
image(const struct token *t)
{
  struct block b = {0};
  const char  *name;
  char        *path, *caption;
  struct buf   shown = {0};
  FILE        *f;

  if (!*t->arg || !*t->text)
    die_at(at.src->path, t->no, "an image is written \"image: file.png What it shows.\"");
  path = beside(at.src->path, t->arg);
  if (!(f = fopen(path, "r")))
    die_at(at.src->path, t->no, "%s: %s", path, strerror(errno));
  fclose(f);
  PUSH(at.deps, path);

  name = strrchr(t->arg, '/') ? strrchr(t->arg, '/') + 1 : t->arg;
  if (at.images)
    putf(&shown, "%s/%s", at.images, name);
  else
    puts_buf(&shown, path);
  caption = localize(t->text, t->no);
  prose(caption, t->no, t->no);
  b.kind  = BLK_IMAGE;
  b.title = shown.s;
  b.text  = lex_inline(caption);
  return b;
}

static blocks_t blocks(const struct token *v, size_t n, const char *title);

// "### title" lines cut what follows into subsections
static int
subsections(blocks_t *out, const struct token *v, size_t n, const char *title)
{
  size_t i = 0;

  while (i < n && v[i].kind != T_SUBSECTION)
    i++;
  if (i == n)
    return 0;
  *out = blocks(v, i, title);
  while (i < n) {
    struct block b        = {0};
    int          standard = !strcmp(title, STANDARDS);
    size_t       end;

    b.kind = standard ? BLK_MANDATES : BLK_SUBSECTION;
    // a specification has its own name
    b.title = standard ? v[i].text : localize(v[i].text, v[i].no);
    for (end = i + 1; end < n && v[end].kind != T_SUBSECTION;)
      end++;
    b.sub = blocks(v + i + 1, end - i - 1, standard ? title : b.title);
    PUSH(*out, b);
    i = end;
  }
  return 1;
}

// whether every line is part of a tagged list, which blank lines do not cut
static int
all_items(const struct token *v, size_t n)
{
  for (size_t i = 0; i < n;) {
    if (v[i].kind == T_BLANK) {
      i++;
    } else if (is_item(v, i, n)) {
      for (i += 2; is_text(v, i, n);)
        i++;
    } else {
      return 0;
    }
  }
  return 1;
}

static void
add_item(blocks_t *out, struct item it, int open)
{
  struct block b = {0};

  if (open && out->n && out->v[out->n - 1].kind == BLK_TAGS) {
    PUSH(out->v[out->n - 1].items, it);
    return;
  }
  b.kind = BLK_TAGS;
  PUSH(b.items, it);
  PUSH(*out, b);
}

static blocks_t
blocks(const struct token *v, size_t n, const char *title)
{
  blocks_t out = {0};
  int      tagged;

  while (n && v->kind == T_BLANK)
    v++, n--;
  while (n && v[n - 1].kind == T_BLANK)
    n--;
  if (!n)
    return out;
  if (!strcmp(title, SEE_ALSO)) {
    PUSH(out, see_also(v, n));
    return out;
  }
  if (subsections(&out, v, n, title))
    return out;
  tagged = all_items(v, n);

  for (size_t i = 0; i < n;) {
    const struct token *t = &v[i];
    struct block        b = {0};

    switch (t->kind) {
      case T_BLANK:
        i++;
        break;
      case T_CODE:
        b.kind  = BLK_CODE;
        b.title = code_quote(at.src, t->arg, t->signature, t->no);
        PUSH(out, b);
        i++;
        break;
      case T_IMAGE:
        PUSH(out, image(t));
        i++;
        break;
      case T_CHECK:
        b.kind = BLK_CHECKS;
        while (i < n && v[i].kind == T_CHECK) {
          struct item it = check(v, &i, n);

          PUSH(b.items, it);
        }
        PUSH(out, b);
        break;
      case T_TERM:
        die_at(at.src->path, t->no, "a \": text\" line has the label above it");
        break;
      default:
        if (is_item(v, i, n)) {
          add_item(&out, item(v, &i, n), tagged || (i && v[i - 1].kind != T_BLANK));
          break;
        }
        b.kind = BLK_PARAGRAPH;
        i++;
        b.text = run_on(t->text, t->no, v, &i, n);
        PUSH(out, b);
        break;
    }
  }
  return out;
}

/* options: "-o file{group}!: what it does" */

static int
is_flag(const char *s)
{
  const char *p = s + 1;

  if (!strcmp(s, "--"))
    return 1;
  if (*s != '-')
    return 0;
  if (*p == '-')
    p++;
  if (!*p || (!isalnum((unsigned char)*p) && *p != '?'))
    return 0;
  for (; *p && (isalnum((unsigned char)*p) || strchr("?.-", *p));)
    p++;
  if (*p == '=')
    return p[1] && !strpbrk(p + 1, " =");
  return !*p;
}

static void
option(struct page *page, const struct token *t)
{
  struct option o    = {0};
  struct syn    flag = {SYN_FLAG, NULL, {0}};
  struct token  desc = *t;
  char         *spec = copy(t->arg), *open;
  strs_t        word;
  size_t        i = 1, n;

  if (!t->text)
    die_at(at.src->path, t->no, "an option is written \"-o name: what it does\"");
  if ((n = strlen(spec)) && spec[n - 1] == '!') {
    o.required  = 1;
    spec[n - 1] = '\0';
  }
  if ((n = strlen(spec)) && spec[n - 1] == '}' && (open = strrchr(spec, '{')) && open != spec
      && !strchr(open, ' ')) {
    spec[n - 1] = '\0';
    *open       = '\0';
    o.group     = open + 1;
    if (!lex_is_name(o.group))
      die_at(at.src->path, t->no, "a bad group name: %s", o.group);
  }
  word = lex_words(spec);
  if (!word.n || !is_flag(word.v[0]))
    die_at(at.src->path, t->no, "not a flag: %s", t->arg);
  flag.text = word.v[0];
  PUSH(o.spec, flag);
  if (i < word.n) {
    syns_t args = sequence(&word, &i, NULL, 0, t->no);

    for (size_t k = 0; k < args.n; k++)
      PUSH(o.spec, args.v[k]);
  }
  if (!*t->text)
    die_at(at.src->path, t->no, "%s is not described", flag.text);
  for (size_t k = 0; k < page->options.n; k++)
    if (!strcmp(page->options.v[k].spec.v[0].text, flag.text))
      die_at(at.src->path, t->no, "%s is described twice", flag.text);
  o.line    = t->no;
  desc.kind = T_TEXT;
  PUSH(o.desc, desc);
  PUSH(page->options, o);
}

/* the synopsis made of the options and the arguments, where none is written */

static void
copy_items(syns_t *out, const syns_t *in)
{
  for (size_t i = 0; i < in->n; i++)
    PUSH(*out, in->v[i]);
}

// a flag of one letter, optional, alone and with nothing after it
static int
bare(const struct option *o)
{
  const char *f = o->spec.v[0].text;

  return !o->required && !o->group && o->spec.n == 1 && f[0] == '-' && f[1] != '-' && f[1] && !f[2];
}

// an option the arguments line names is printed twice, once from its own comment
static void
repeated(const struct page *page, const syns_t *items, int line)
{
  for (size_t i = 0; i < items->n; i++) {
    const struct syn *s = &items->v[i];

    for (size_t k = 0; s->kind == SYN_FLAG && k < page->options.n; k++)
      if (!strcmp(page->options.v[k].spec.v[0].text, s->text))
        warn_at(at.src->path, line, "the arguments name %s, which the synopsis has already", s->text);
    repeated(page, &s->kids, line);
  }
}

// the options are in their order already
static void
synthesize(struct page *page, const struct token *arguments)
{
  struct form form    = {{0}, NULL};
  struct buf  letters = {0};
  syns_t      args;

  put(&letters, "-", 1);
  for (size_t i = 0; i < page->options.n; i++)
    if (bare(&page->options.v[i]))
      put(&letters, page->options.v[i].spec.v[0].text + 1, 1);
  if (letters.n > 1) {
    struct syn wrap = {SYN_OPTIONAL, NULL, {0}};
    struct syn flag = {SYN_FLAG, letters.s, {0}};

    PUSH(wrap.kids, flag);
    PUSH(form.items, wrap);
  }
  for (size_t i = 0; i < page->options.n; i++) {
    const struct option *o    = &page->options.v[i];
    struct syn           wrap = {SYN_OPTIONAL, NULL, {0}};
    struct syn           pipe = {SYN_PIPE, "|", {0}};
    int                  first = 1;

    if (bare(o))
      continue;
    if (!o->group) {
      if (o->required) {
        copy_items(&form.items, &o->spec);
        continue;
      }
      copy_items(&wrap.kids, &o->spec);
      PUSH(form.items, wrap);
      continue;
    }
    for (size_t k = 0; k < i; k++)
      if (page->options.v[k].group && !strcmp(page->options.v[k].group, o->group))
        first = 0;
    if (!first)
      continue;
    for (size_t k = i; k < page->options.n; k++) {
      const struct option *m = &page->options.v[k];

      if (!m->group || strcmp(m->group, o->group))
        continue;
      if (wrap.kids.n)
        PUSH(wrap.kids, pipe);
      copy_items(&wrap.kids, &m->spec);
    }
    wrap.kind = o->required ? SYN_REQUIRED : SYN_OPTIONAL;
    PUSH(form.items, wrap);
  }
  if (arguments) {
    args = synopsis(arguments->text, 0, arguments->no);
    repeated(page, &args, arguments->no);
    copy_items(&form.items, &args);
  }
  PUSH(page->synopsis, form);
}

static int
option_order(const void *a, const void *b)
{
  const char *x = ((const struct option *)a)->spec.v[0].text;
  const char *y = ((const struct option *)b)->spec.v[0].text;
  const char *p = x + strspn(x, "-"), *q = y + strspn(y, "-");

  while (*p && tolower((unsigned char)*p) == tolower((unsigned char)*q))
    p++, q++;
  if (tolower((unsigned char)*p) != tolower((unsigned char)*q))
    return tolower((unsigned char)*p) - tolower((unsigned char)*q);
  // strcmp has the capital first
  return -strcmp(x, y);
}

// whether an option which is not built is of the group
static int
gated_out(const char *group)
{
  struct buf mark = {0};

  put(&mark, "{", 1);
  put(&mark, group, strlen(group));
  put(&mark, "}", 1);
  for (size_t i = 0; i < at.src->unbuilt.n; i++)
    if (strstr(at.src->unbuilt.v[i], mark.s))
      return 1;
  return 0;
}

static void
check_groups(struct page *page)
{
  for (size_t i = 0; i < page->options.n; i++) {
    struct option *o       = &page->options.v[i];
    int            members = 0;

    if (!o->group)
      continue;
    for (size_t k = 0; k < page->options.n; k++) {
      const struct option *m = &page->options.v[k];

      if (!m->group || strcmp(m->group, o->group))
        continue;
      members++;
      if (m->required != o->required)
        die_at(at.src->path, m->line, "the group %s has options required and not", o->group);
    }
    if (members >= 2)
      continue;
    if (!gated_out(o->group))
      die_at(at.src->path, o->line, "the group %s has one option", o->group);
    o->group = NULL; // what it excludes is not built
  }
}

// NAME: summary, or NAME(section): summary
static int
title(struct page *page, const struct token *t)
{
  const char *s = t->text;
  char       *name, *summary;
  struct ref  ref;

  name = trim(take_until(&s, ":"));
  if (!skip(&s, ":"))
    return 0;
  summary = trim(copy(s));
  if (lex_reference(name, &ref)) {
    name          = ref.name;
    page->section = atoi(ref.section);
  }
  if (!lex_is_name(name) || !*summary)
    die_at(at.src->path, t->no, "the first man comment is \"name: what it is\"");
  if (!strcmp(at.locale, ENGLISH)
      && (summary[strlen(summary) - 1] == '.'
          || (isupper((unsigned char)*summary) && islower((unsigned char)summary[1]))))
    warn_at(at.src->path, t->no, "a summary starts small and has no full stop");
  page->name    = name;
  page->summary = lex_inline(localize(summary, t->no));
  return 1;
}

// a page has the sections of a manual and no others: a part of the description is a ### one
static struct section *
section_of(struct page *page, const char *title, int line)
{
  struct section new = {0};

  for (size_t i = 0; i < section_count; i++)
    if (section_titles[i] && !strcmp(title, section_titles[i]))
      new.title = section_titles[i];
  if (!new.title)
    die_at(
        at.src->path,
        line,
        "## %s is not a section: EXAMPLES, FILES, ENVIRONMENT, SEE ALSO, DIAGNOSTICS, STANDARDS, "
        "BUGS and HISTORY are, and ### starts a part of the description",
        title
    );
  for (size_t i = 0; i < page->sections.n; i++)
    if (page->sections.v[i].title == new.title)
      die_at(at.src->path, line, "## %s is there twice", title);
  PUSH(page->sections, new);
  return &page->sections.v[page->sections.n - 1];
}

void
page_deps(strs_t *deps)
{
  for (size_t i = 0; i < at.deps.n; i++)
    PUSH(*deps, at.deps.v[i]);
}

// each line goes to the part of the page it is written in
static void
distribute(struct page *page, const tokens_t *tokens, tokens_t *description, struct token *arguments)
{
  struct section *section = NULL;
  tokens_t       *into    = description;
  int             started = 0, in_option = 0;

  for (size_t i = 0; i < tokens->n; i++) {
    const struct token *t = &tokens->v[i];

    switch (t->kind) {
      case T_MESSAGES:
        continue;
      case T_TRACKS:
        PUSH(page->tracks, *t);
        continue;
      case T_BLANK:
        if (started)
          PUSH(*into, *t);
        continue;
      default:
        break;
    }
    started = 1;
    if (!page->name && t->kind == T_TEXT && title(page, t))
      continue;
    switch (t->kind) {
      case T_SYNOPSIS: {
        struct form form = {{0}, NULL};

        if (t->arg)
          form.code = code_quote(at.src, t->arg, t->signature, t->no);
        else
          form.items = synopsis(t->text, 1, t->no);
        if (t->arg || *t->text)
          PUSH(page->synopsis, form);
        break;
      }
      case T_ARGUMENTS:
        *arguments = *t;
        break;
      case T_SECTION:
        section = section_of(page, t->text, t->no);
        into    = &section->lines;
        break;
      case T_OPTION:
        // beside the code which reads it, which may follow any section
        section = NULL;
        option(page, t);
        into      = &page->options.v[page->options.n - 1].desc;
        in_option = 1;
        continue;
      default:
        PUSH(*into, *t);
        continue;
    }
    // what follows a synopsis or arguments line is no longer about an option
    if (in_option && t->kind != T_SECTION)
      into = description;
    in_option = 0;
  }
  if (started && !page->name)
    die_at(at.src->path, tokens->v[0].no, "the first man comment is \"name: what it is\"");
}

int
page_parse(struct page *page, const struct source *src, const char *locale, const char *images)
{
  tokens_t     tokens, description = {0};
  struct token arguments = {0};

  at.src          = src;
  at.locale       = locale;
  at.images       = images;
  at.untranslated = 0;
  tokens          = lex_man(src->path, &src->man);
  // the message files first, as any line may use them
  for (size_t i = 0; i < tokens.n; i++)
    if (tokens.v[i].kind == T_MESSAGES)
      msg_load(beside(src->path, tokens.v[i].text));
  distribute(page, &tokens, &description, &arguments);
  if (!page->name)
    return 0;

  check_groups(page);
  for (size_t i = 0; i < page->options.n; i++) {
    struct option *o = &page->options.v[i];

    o->body = blocks(o->desc.v, o->desc.n, "");
  }
  if (page->options.n)
    qsort(page->options.v, page->options.n, sizeof *page->options.v, option_order);
  if (!page->synopsis.n)
    synthesize(page, arguments.text ? &arguments : NULL);
  page->description = blocks(description.v, description.n, "");
  if (!page->description.n)
    warn_at(src->path, tokens.v[0].no, "the page does not say what %s does", page->name);
  for (size_t i = 0; i < page->sections.n; i++) {
    struct section *s = &page->sections.v[i];

    s->blocks = blocks(s->lines.v, s->lines.n, s->title);
  }
  if (at.untranslated)
    warn_at(
        src->path,
        at.first_untranslated,
        "%d lines have no @name, so the %s page has them in english",
        at.untranslated,
        locale
    );
  return 1;
}
