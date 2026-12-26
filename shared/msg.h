/* see LICENSE file for copyright and license details */
/* messages for a person in the language of a locale. a message has a name: the build makes, from
 * each file of names and texts (NAME.msg, scripts/msg.sh), the names and the english of its
 * messages, and one catalog for each other locale. english is built into the program; another
 * locale is its catalog, mapped, and each name is found in it once, when a message of that file is
 * first asked for. after that a lookup is one load.
 *
 * a program built apart from the catalog installs its own, named <locale>.<file> after its
 * NAME.msg, and its messages are read from that one. LOCALE_DIR names the folders catalogs are
 * looked for in, a colon between them, the first that has the file winning.
 *
 * pronouns for a person are male in every locale, and dates, times and numbers are written as the
 * country of the locale writes them (the patterns and marks are messages of libmsg itself).
 * everything here is for one thread */
#ifndef ARUU_MSG_H
#define ARUU_MSG_H

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/* the longest name of a locale, its end included */
#define MSG_NAME 32
/* the locale built in */
#define MSG_ENGLISH "en-us"

/* a value of a message is named {0} to {9}; the count of a counted one is {n} */
#define MSG_VALUES 10
/* set in msg_domain.values when the text may name the count */
#define MSG_COUNTED 0x80

/* the messages of one .msg file, made by the build. keys are in the order of strcmp */
struct msg_domain {
  const char *const   *keys;
  const char *const   *en;
  const unsigned char *values; /* how many values each takes */
  const char         **text;   /* where each is found now */
  int                  n;
  unsigned             seen; /* the load text was filled in */
  const char          *file; /* the NAME of NAME.msg */
};

/* a message of a table at file scope, written MSG(M_NAME) and read with msg_of */
struct msg_id {
  struct msg_domain *domain;
  int                i;
};

/* counts the locales taken: a program that keeps text compares it to know the text is old */
extern unsigned msg_loads;

void msg_find(struct msg_domain *d);

static inline const char *
msg_text(struct msg_domain *d, int i)
{
  if (d->seen != msg_loads)
    msg_find(d);
  return d->text[i];
}

/* a message with no values: msg(M_NAME). the macro of a name is the domain and the place in it */
#define msg(...) msg_text(__VA_ARGS__)
#define MSG(...) {__VA_ARGS__}

static inline const char *
msg_of(struct msg_id id)
{
  return msg_text(id.domain, id.i);
}

/* the locale from now: english, or one with a catalog. false, with why said on stderr, for a name
 * that is no locale or a catalog that cannot be read, and the locale in use stays. setting the
 * locale in use takes its catalog again when the file has changed */
bool msg_set(const char *name);
/* the locale in use */
const char *msg_locale(void);
/* the locales there are into names, english first and the rest in order: how many, at most max */
int msg_locales(char (*names)[MSG_NAME], int max);
/* for a program with no session to ask: the file named by LOCALE_FILE, else LC_ALL, LC_MESSAGES and
 * LANG */
void msg_env(void);

/* text with its values put in, {0} the first. like snprintf: the length the whole of it has */
size_t msg_fill(char *buf, size_t size, const char *text, const char *const *values);
/* one, or many for every count but 1, with the count put where it says {n} */
size_t msg_count(
    char *buf, size_t size, long count, const char *one, const char *many, const char *const *values
);

/* a reason or a word written elsewhere in english, as a failure's is, in the locale: found among the
 * messages of d (NULL for none) and the errno strings by its english, exact or with the values the
 * english names. lines, reasons joined by "; " and "what: why" are read side by side. text itself when
 * nothing of it reads so, else the message, or buf with it put together */
const char *msg_reason(char *buf, size_t size, struct msg_domain *d, const char *text);

/* a plain number (digits, a point, a sign, anything after them) as the locale writes it: 12,345.5
 * or 12.345,5 */
size_t msg_number(char *buf, size_t size, const char *number);

enum msg_date_form {
  MSG_DATE_FULL,
  MSG_DATE_LONG,
  MSG_DATE_SHORT,
  MSG_DATE_MONTH_YEAR,
  MSG_DATE_DAY,     /* the day of the week and of the month, with no year */
  MSG_DATE_WEEKDAY, /* the same, short */
  MSG_DATE_FORMS
};
size_t msg_date(char *buf, size_t size, enum msg_date_form form, const struct tm *tm);
size_t msg_time(char *buf, size_t size, const struct tm *tm);
/* the first day of a week: 0 sunday, 1 monday */
int msg_week_start(void);
/* what a day of the week heads a column of a calendar with, two letters; 0 sunday */
const char *msg_day_head(int wday);

#endif
