/* see LICENSE file for copyright and license details */
/* numbers, dates and times as the country of the locale writes them. the marks, the names and the
 * patterns are messages of libmsg.msg, with the values of unicode cldr for the united states and
 * argentina; a pattern is in cldr letters (d, MMMM, y, h, a), with words between quotes */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../msg.h"
#include "libmsg_msg.h"
#include "msg_int.h"

size_t
msg_number(char *buf, size_t size, const char *number)
{
  const char *group = msg(M_LIBMSG_NUMBER_GROUP), *point = msg(M_LIBMSG_NUMBER_POINT);
  size_t      at = 0, n, i;

  if (*number == '-' || *number == '+')
    at = msg_put(buf, size, at, number++, 1);
  n = strspn(number, "0123456789");
  for (i = 0; i < n; i++) {
    if (i && (n - i) % 3 == 0)
      at = msg_put(buf, size, at, group, strlen(group));
    at = msg_put(buf, size, at, number + i, 1);
  }
  number += n;
  if (n && number[0] == '.' && isdigit((unsigned char)number[1])) {
    at = msg_put(buf, size, at, point, strlen(point));
    number++;
  }
  at = msg_put(buf, size, at, number, strlen(number));
  return msg_end(buf, size, at);
}

static const struct msg_id months[] = {
    MSG(M_LIBMSG_JANUARY),
    MSG(M_LIBMSG_FEBRUARY),
    MSG(M_LIBMSG_MARCH),
    MSG(M_LIBMSG_APRIL),
    MSG(M_LIBMSG_MAY),
    MSG(M_LIBMSG_JUNE),
    MSG(M_LIBMSG_JULY),
    MSG(M_LIBMSG_AUGUST),
    MSG(M_LIBMSG_SEPTEMBER),
    MSG(M_LIBMSG_OCTOBER),
    MSG(M_LIBMSG_NOVEMBER),
    MSG(M_LIBMSG_DECEMBER),
};

static const struct msg_id days[] = {
    MSG(M_LIBMSG_SUNDAY),
    MSG(M_LIBMSG_MONDAY),
    MSG(M_LIBMSG_TUESDAY),
    MSG(M_LIBMSG_WEDNESDAY),
    MSG(M_LIBMSG_THURSDAY),
    MSG(M_LIBMSG_FRIDAY),
    MSG(M_LIBMSG_SATURDAY),
};

static const struct msg_id days_short[] = {
    MSG(M_LIBMSG_SUN),
    MSG(M_LIBMSG_MON),
    MSG(M_LIBMSG_TUE),
    MSG(M_LIBMSG_WED),
    MSG(M_LIBMSG_THU),
    MSG(M_LIBMSG_FRI),
    MSG(M_LIBMSG_SAT),
};

static const struct msg_id day_heads[] = {
    MSG(M_LIBMSG_SU),
    MSG(M_LIBMSG_MO),
    MSG(M_LIBMSG_TU),
    MSG(M_LIBMSG_WE),
    MSG(M_LIBMSG_TH),
    MSG(M_LIBMSG_FR),
    MSG(M_LIBMSG_SA),
};

const char *
msg_day_head(int wday)
{
  return msg_of(day_heads[(unsigned)wday % 7]);
}

/* one run of a letter of a pattern */
static const char *
field(char letter, size_t run, const struct tm *tm, char *num, size_t size)
{
  int value;

  switch (letter) {
    case 'y':
      value = run == 2 ? (tm->tm_year + 1900) % 100 : tm->tm_year + 1900;
      break;
    case 'M':
      if (run >= 4)
        return msg_of(months[(unsigned)tm->tm_mon % 12]);
      value = tm->tm_mon + 1;
      break;
    case 'd':
      value = tm->tm_mday;
      break;
    case 'E':
      return msg_of((run >= 4 ? days : days_short)[(unsigned)tm->tm_wday % 7]);
    case 'h':
      value = tm->tm_hour % 12 ? tm->tm_hour % 12 : 12;
      break;
    case 'H':
      value = tm->tm_hour;
      break;
    case 'm':
      value = tm->tm_min;
      break;
    case 'a':
      return tm->tm_hour < 12 ? msg(M_LIBMSG_AM) : msg(M_LIBMSG_PM);
    default:
      return "";
  }
  snprintf(num, size, "%0*d", run == 2 ? 2 : 1, value);
  return num;
}

static size_t
pattern(char *buf, size_t size, const char *p, const struct tm *tm)
{
  size_t at = 0;
  char   num[24];

  while (*p) {
    const char *s;
    size_t      run = 1;

    if (*p == '\'') {
      for (p++; *p && *p != '\''; p++)
        at = msg_put(buf, size, at, p, 1);
      p += *p == '\'';
      continue;
    }
    if (!isalpha((unsigned char)*p)) {
      at = msg_put(buf, size, at, p++, 1);
      continue;
    }
    while (p[run] == *p)
      run++;
    s  = field(*p, run, tm, num, sizeof num);
    at = msg_put(buf, size, at, s, strlen(s));
    p += run;
  }
  return msg_end(buf, size, at);
}

size_t
msg_date(char *buf, size_t size, enum msg_date_form form, const struct tm *tm)
{
  static const struct msg_id forms[MSG_DATE_FORMS] = {
      [MSG_DATE_FULL]       = MSG(M_LIBMSG_DATE_FULL),
      [MSG_DATE_LONG]       = MSG(M_LIBMSG_DATE_LONG),
      [MSG_DATE_SHORT]      = MSG(M_LIBMSG_DATE_SHORT),
      [MSG_DATE_MONTH_YEAR] = MSG(M_LIBMSG_DATE_MONTH_YEAR),
      [MSG_DATE_DAY]        = MSG(M_LIBMSG_DATE_DAY),
      [MSG_DATE_WEEKDAY]    = MSG(M_LIBMSG_DATE_WEEKDAY),
  };

  return pattern(buf, size, msg_of(forms[form]), tm);
}

size_t
msg_time(char *buf, size_t size, const struct tm *tm)
{
  return pattern(buf, size, msg(M_LIBMSG_TIME), tm);
}

int
msg_week_start(void)
{
  return atoi(msg(M_LIBMSG_WEEK_START)) == 1;
}
