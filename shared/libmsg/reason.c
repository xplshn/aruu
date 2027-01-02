/* see LICENSE file for copyright and license details */
/* reasons and words written elsewhere in english, put in the locale where they are shown: a text is
 * found among messages by their english, exact or with the values the english names. lines, joined
 * reasons and "what: why" are taken side by side */
#include <stdio.h>
#include <string.h>

#include "../msg.h"
#include "errno_msg.h"

#define REASON_PART  512
#define REASON_DEPTH 8

/* one value of a template in the text: why when a colon goes before it, a reason itself */
struct span {
  const char *s;
  size_t      n;
  bool        why;
};

/* the len bytes of text read as en, whose values are {0} to {9}: true with them in at, and in
 * literal how much of en is not a value */
static bool
reads_as(const char *en, const char *text, size_t len, struct span *at, size_t *literal)
{
  const char *end = text + len, *hole, *next;
  size_t      n;
  int         k;
  bool        why;

  hole = strchr(en, '{');
  n    = hole ? (size_t)(hole - en) : strlen(en);
  if (!hole)
    return n == len && !memcmp(en, text, n) && (*literal = n, true);
  if (n > len || memcmp(en, text, n))
    return false;
  *literal = n;
  text += n;
  why = n >= 2 && !memcmp(text - 2, ": ", 2);
  for (;;) {
    if (hole[1] < '0' || hole[1] > '9' || hole[2] != '}')
      return false;
    k    = hole[1] - '0';
    en   = hole + 3;
    hole = strchr(en, '{');
    n    = hole ? (size_t)(hole - en) : strlen(en);
    *literal += n;
    if (!hole) {
      /* the last literal ends the text */
      if ((size_t)(end - text) < n || memcmp(end - n, en, n))
        return false;
      at[k] = (struct span){text, (size_t)(end - n - text), why};
      return true;
    }
    /* two values with nothing between cannot be told apart */
    if (!n)
      return false;
    for (next = text; next + n <= end && memcmp(next, en, n); next++)
      ;
    if (next + n > end)
      return false;
    at[k] = (struct span){text, (size_t)(next - text), why};
    why   = n >= 2 && !memcmp(en + n - 2, ": ", 2);
    text  = next + n;
  }
}

/* the message of d the len bytes of text read as, the one with the most words of its own: its
 * place, or -1 */
static int
best(struct msg_domain *d, const char *text, size_t len, struct span *at)
{
  struct span try[MSG_VALUES];
  size_t      literal, most = 0;
  int         found = -1, i;

  for (i = 0; d && i < d->n; i++) {
    memset(try, 0, sizeof try);
    if (reads_as(d->en[i], text, len, try, &literal) && literal > most) {
      most  = literal;
      found = i;
      memcpy(at, try, sizeof try);
    }
  }
  return found;
}

/* text of len bytes into buf in the locale. false when nothing of it is known, buf then as it came
 */
static bool
worded(char *buf, size_t size, struct msg_domain *d, const char *text, size_t len, int depth)
{
  char                     values[MSG_VALUES][REASON_PART], head[REASON_PART], tail[REASON_PART];
  static const char *const seps[] = {"\n", "; ", ": "};
  const char              *put[MSG_VALUES], *cut, *sep;
  struct span              at[MSG_VALUES];
  struct msg_domain       *in = d;
  size_t                   skip;
  bool                     one, other;
  int                      i, k;

  if ((i = best(in, text, len, at)) < 0)
    i = best(in = &msg_errno, text, len, at);
  if (i >= 0) {
    for (k = 0; k < MSG_VALUES; k++) {
      if (at[k].why && depth < REASON_DEPTH)
        worded(values[k], sizeof values[k], d, at[k].s, at[k].n, depth + 1);
      else
        snprintf(values[k], sizeof values[k], "%.*s", (int)at[k].n, at[k].s ? at[k].s : "");
      put[k] = values[k];
    }
    msg_fill(buf, size, msg_text(in, i), put);
    return true;
  }
  /* a line each, else reasons side by side, as lines joined in one are, else what and why */
  cut = NULL;
  for (k = 0; !cut && k < (int)(sizeof seps / sizeof *seps); k++) {
    sep  = seps[k];
    skip = strlen(sep);
    for (i = 0; !cut && (size_t)i + skip <= len; i++)
      if (!memcmp(text + i, sep, skip))
        cut = text + i;
  }
  if (cut && depth < REASON_DEPTH) {
    one   = worded(head, sizeof head, d, text, (size_t)(cut - text), depth + 1);
    other = worded(tail, sizeof tail, d, cut + skip, len - (size_t)(cut - text) - skip, depth + 1);
    if (one || other) {
      snprintf(buf, size, "%s%s%s", head, sep, tail);
      return true;
    }
  }
  snprintf(buf, size, "%.*s", (int)len, text);
  return false;
}

const char *
msg_reason(char *buf, size_t size, struct msg_domain *d, const char *text)
{
  if (!strcmp(msg_locale(), MSG_ENGLISH))
    return text;
  return worded(buf, size, d, text, strlen(text), 0) ? buf : text;
}
