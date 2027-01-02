/* see LICENSE file for copyright and license details */
/* c cut into tokens: comments and literals are told apart from code once, here */
#include "mkman.h"

#include <ctype.h>
#include <string.h>

// the marks of two characters which conditions and declarations need whole
static size_t
punct_length(const char *s)
{
  static const char *const two[] = { "&&", "||", "==", "!=", "<=", ">=", "->" };

  for (size_t i = 0; i < sizeof two / sizeof *two; i++)
    if (!strncmp(s, two[i], 2))
      return 2;
  return 1;
}

static size_t
literal_length(const char *s)
{
  size_t i = 1;

  while (s[i] && s[i] != *s && s[i] != '\n')
    i += s[i] == '\\' && s[i + 1] ? 2 : 1;
  return s[i] == *s ? i + 1 : i;
}

ctokens_t
clex(const char *text)
{
  ctokens_t out  = {0};
  int       line = 1, first = 1;

  for (size_t i = 0; text[i];) {
    const char   *s = text + i;
    struct ctoken t = {C_PUNCT, i, 1, line, line, first};

    if (*s == '\n') {
      line++;
      first = 1;
      i++;
      continue;
    }
    // a line continued is the same line
    if (*s == '\\' && s[1] == '\n') {
      line++;
      i += 2;
      continue;
    }
    if (isspace((unsigned char)*s)) {
      i++;
      continue;
    }
    if (s[0] == '/' && s[1] == '/') {
      t.kind = C_COMMENT;
      t.len  = strcspn(s, "\n");
    } else if (s[0] == '/' && s[1] == '*') {
      const char *end = strstr(s + 2, "*/");

      t.kind = C_COMMENT;
      t.len  = end ? (size_t)(end + 2 - s) : strlen(s);
    } else if (*s == '"' || *s == '\'') {
      t.kind = *s == '"' ? C_STRING : C_CHAR;
      t.len  = literal_length(s);
    } else if (is_word((unsigned char)*s)) {
      t.kind = isdigit((unsigned char)*s) ? C_NUMBER : C_IDENT;
      while (is_word((unsigned char)s[t.len]) || (t.kind == C_NUMBER && s[t.len] == '.'))
        t.len++;
    } else {
      t.len = punct_length(s);
    }
    for (size_t k = 0; k < t.len; k++)
      line += s[k] == '\n';
    t.end_line = line;
    PUSH(out, t);
    if (t.kind != C_COMMENT)
      first = 0;
    i += t.len;
  }
  return out;
}

int
c_is(const char *text, const struct ctoken *t, const char *word)
{
  return strlen(word) == t->len && !strncmp(text + t->start, word, t->len);
}

char *
c_text(const char *text, const struct ctoken *t)
{
  return copyn(text + t->start, t->len);
}

int
c_closed(const char *text, const struct ctoken *t)
{
  const char *s = text + t->start;

  return s[1] == '/' || (t->len >= 4 && !strncmp(s + t->len - 2, "*/", 2));
}
