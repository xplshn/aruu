/* see LICENSE file for copyright and license details */
/* the .msg files of aruu (scripts/msg.awk), read for the text of a page:
 *
 *   # of 1f2e3d4c
 *   cat_man_summary
 *       en-us        concatenate files
 *       es-ar-sgo    concatena archivos
 *
 * the "# of" line says which english the translations were made from */
#include "mkman.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENGLISH "en-us"
#define STAMP "# of "

struct text {
  char *locale, *text;
};

struct message {
  char  *key, *stamp;
  int    line, stamp_line, referenced;
  size_t file;
  ARRAY(struct text) texts;
};

// set while stamps are written, when a missing one is no news
static int updating;
static ARRAY(struct message) messages;
static strs_t files;

static struct message *
message(const char *key)
{
  for (size_t i = 0; i < messages.n; i++)
    if (!strcmp(messages.v[i].key, key))
      return &messages.v[i];
  return NULL;
}

void
msg_updating(void)
{
  updating = 1;
}

const char *
msg_paths(size_t i)
{
  return i < files.n ? files.v[i] : NULL;
}

static int
is_key_char(int c)
{
  return is_word(c);
}

void
msg_load(const char *path)
{
  lines_t         lines;
  struct message *last  = NULL;
  char           *stamp = NULL, *stem;
  const char     *slash;
  int             stamp_line = 0;

  for (size_t i = 0; i < files.n; i++)
    if (!strcmp(files.v[i], path))
      return;
  lines = split_lines(read_file(path));
  PUSH(files, copy(path));
  // as msg.sh has it: the names of a file start with its own
  slash = strrchr(path, '/');
  slash = slash ? slash + 1 : path;
  stem  = take_until(&slash, ".");

  for (size_t i = 0; i < lines.n; i++) {
    const char *s  = lines.v[i].text, *p = s;
    int         no = lines.v[i].no;

    skip_space(&p);
    if (!*p)
      continue;
    if (skip(&p, STAMP)) {
      stamp      = trim(copy(p));
      stamp_line = no;
    } else if (*s == '#') {
      continue;
    } else if (p == s) {
      struct message m   = {0};
      const char    *key = s;

      m.key = take(&s, is_key_char);
      if (message(m.key))
        die_at(path, no, "%s is defined twice", m.key);
      if (!skip(&key, stem) || *key != '_')
        die_at(path, no, "%s: a name starts with %s_", m.key, stem);
      m.stamp      = stamp;
      m.stamp_line = stamp ? stamp_line : 0;
      stamp        = NULL;
      m.line       = no;
      m.file       = files.n - 1;
      PUSH(messages, m);
      last = &messages.v[messages.n - 1];
    } else {
      struct text t;

      t.locale = take_until(&p, " \t");
      skip_space(&p);
      if (!last || !*p)
        die_at(path, no, "a text is a locale and what it says, under the name of a message");
      t.text = trim(copy(p));
      PUSH(last->texts, t);
    }
  }
}

const char *
msg_find(const char *key, const char *locale)
{
  struct message *m = message(key);

  if (m)
    for (size_t i = 0; i < m->texts.n; i++)
      if (!strcmp(m->texts.v[i].locale, locale))
        return m->texts.v[i].text;
  return NULL;
}

static void check_stamp(const struct message *m);
static void stamp_of(const char *key, char out[HASH_DIGITS + 1]);

const char *
msg_text(const char *key, const char *locale, const char *file, int line)
{
  struct message *m = message(key);
  const char     *text;

  if (!m || !msg_find(key, ENGLISH))
    die_at(file, line, "no message file of the page has %s in %s", key, ENGLISH);
  if (!m->referenced) {
    m->referenced = 1;
    check_stamp(m);
  }
  if ((text = msg_find(key, locale)))
    return text;
  warn_at(files.v[m->file], m->line, "%s has no %s text, so the page says it in english", key, locale);
  return msg_find(key, ENGLISH);
}

static int
translated(const struct message *m)
{
  for (size_t i = 0; i < m->texts.n; i++)
    if (strcmp(m->texts.v[i].locale, ENGLISH))
      return 1;
  return 0;
}

static void
stamp_of(const char *key, char out[HASH_DIGITS + 1])
{
  snprintf(out, HASH_DIGITS + 1, "%08x", hash_text(msg_find(key, ENGLISH)));
}

static void
check_stamp(const struct message *m)
{
  char now[HASH_DIGITS + 1];

  if (updating || !translated(m))
    return;
  stamp_of(m->key, now);
  if (!m->stamp)
    warn_at(files.v[m->file], m->line, "the translations of %s have no stamp, see mkman -u", m->key);
  else if (strcmp(m->stamp, now))
    warn_at(
        files.v[m->file],
        m->line,
        "the english of %s changed since it was translated: review it, then mkman -u",
        m->key
    );
}

// words a page has on its own take those of the message files, where they have them
const char *
msg_words(const char *key, const char *english, const char *locale)
{
  struct message *m    = message(key);
  const char     *text = msg_find(key, locale);

  if (!text)
    return english;
  if (msg_find(key, ENGLISH))
    check_stamp(m);
  return text;
}

// a heading is translated under man_ and its name in small letters
const char *
msg_heading(const char *english, const char *locale)
{
  struct buf key = {0};

  puts_buf(&key, "man_");
  for (const char *p = english; *p; p++) {
    char c = *p == ' ' ? '_' : (char)tolower((unsigned char)*p);

    put(&key, &c, 1);
  }
  return msg_words(key.s, english, locale);
}

// the stamps of the files the page read are set to the english as it is now
void
msg_write_stamps(void)
{
  for (size_t f = 0; f < files.n; f++) {
    lines_t    lines   = split_lines(read_file(files.v[f]));
    struct buf out     = {0};
    int        changed = 0;

    for (size_t i = 0; i < lines.n; i++) {
      int                   no    = lines.v[i].no;
      const struct message *named = NULL;
      int                   old   = 0;

      for (size_t k = 0; k < messages.n; k++) {
        const struct message *m = &messages.v[k];

        if (m->file != f || !translated(m))
          continue;
        old |= m->stamp_line == no;
        if (m->line == no)
          named = m;
      }
      // written again before its message
      if (old)
        continue;
      if (named) {
        char now[HASH_DIGITS + 1];

        stamp_of(named->key, now);
        changed |= !named->stamp || strcmp(named->stamp, now);
        putf(&out, STAMP "%s\n", now);
      }
      putf(&out, "%s\n", lines.v[i].text);
    }
    if (changed)
      write_file(files.v[f], out.s, out.n);
  }
}
