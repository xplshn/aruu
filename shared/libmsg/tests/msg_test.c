/* see LICENSE file for copyright and license details */
/* libmsg: found, filled, counted, the dates and numbers of each country, a catalog taken again, and
 * the ones it refuses. run by msg.sh, with LOCALE_DIR holding the catalog of t.msg and libmsg.msg
 * as es-ar-sgo, and: short, unsorted   catalogs that are not whole partial           one with a
 * message missing and one that names a value too many next              the es-ar-sgo that replaces
 * the first with the argument env it only says what msg_env took */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "msg.h"
#include "t_msg.h"

static int failed;

static void
same(const char *got, const char *want, int line)
{
  if (strcmp(got, want)) {
    fprintf(stderr, "msg_test.c:%d: got \"%s\", wanted \"%s\"\n", line, got, want);
    failed = 1;
  }
}

static void
true_(int ok, const char *what, int line)
{
  if (!ok) {
    fprintf(stderr, "msg_test.c:%d: %s\n", line, what);
    failed = 1;
  }
}

#define SAME(got, want) same(got, want, __LINE__)
#define TRUE(x)         true_(x, #x, __LINE__)

static const struct msg_id table[] = {MSG(M_T_HELLO), MSG(M_T_QUOTED)};

static const char *
filled(const char *text, const char *const *values)
{
  static char buf[256];

  msg_fill(buf, sizeof buf, text, values);
  return buf;
}

static const char *
counted(long n, const char *one, const char *many, const char *const *values)
{
  static char buf[256];

  msg_count(buf, sizeof buf, n, one, many, values);
  return buf;
}

static const char *
number(const char *s)
{
  static char buf[64];

  msg_number(buf, sizeof buf, s);
  return buf;
}

static const char *
date(enum msg_date_form form, const struct tm *tm)
{
  static char buf[128];

  msg_date(buf, sizeof buf, form, tm);
  return buf;
}

static const char *
clock_of(int hour, int min)
{
  static char buf[32];
  struct tm   tm = {.tm_hour = hour, .tm_min = min};

  msg_time(buf, sizeof buf, &tm);
  return buf;
}

static void
move(const char *from, const char *to)
{
  char a[1024], b[1024];

  snprintf(a, sizeof a, "%s/%s", getenv("LOCALE_DIR"), from);
  snprintf(b, sizeof b, "%s/%s", getenv("LOCALE_DIR"), to);
  TRUE(!rename(a, b));
}

int
main(int argc, char **argv)
{
  /* saturday 2026-12-26 */
  const struct tm day = {.tm_year = 126, .tm_mon = 11, .tm_mday = 26, .tm_wday = 6};
  char            small[4];
  unsigned        loads;

  if (argc > 1 && !strcmp(argv[1], "env")) {
    msg_env();
    puts(msg(M_T_HELLO));
    return 0;
  }

  SAME(msg(M_T_HELLO), "hello");
  SAME(msg_of(table[1]), "a \"name\" \\ with marks?");
  SAME(filled(M_T_DENIED("media", "drives")), "media was not given the drives right");
  SAME(counted(M_T_COPIED(1)), "1 file copied");
  SAME(counted(M_T_COPIED(0)), "0 files copied");
  SAME(counted(M_T_COPIED(12345)), "12,345 files copied");
  SAME(counted(M_T_MOVED(1, "music")), "moved to music");
  SAME(number("1234567.25"), "1,234,567.25");
  SAME(number("-999"), "-999");
  SAME(number("-1000"), "-1,000");
  SAME(number("1.5G"), "1.5G");
  SAME(number("7."), "7.");
  SAME(date(MSG_DATE_FULL, &day), "saturday, december 26, 2026");
  SAME(date(MSG_DATE_LONG, &day), "december 26, 2026");
  SAME(date(MSG_DATE_SHORT, &day), "12/26/26");
  SAME(date(MSG_DATE_MONTH_YEAR, &day), "december 2026");
  SAME(date(MSG_DATE_DAY, &day), "saturday, december 26");
  SAME(date(MSG_DATE_WEEKDAY, &day), "26 sat");
  SAME(msg_day_head(0), "su");
  SAME(clock_of(14, 5), "2:05 pm");
  SAME(clock_of(0, 0), "12:00 am");
  TRUE(msg_week_start() == 0);
  TRUE(msg_fill(small, sizeof small, "abcdef", NULL) == 6);
  SAME(small, "abc");

  /* english is as it came */
  const char *reason = "cannot open: No such file or directory";
  char        why[128];

  TRUE(msg_reason(why, sizeof why, &msg_t, reason) == reason);

  loads = msg_loads;
  TRUE(!msg_set("fr-fr"));
  TRUE(!msg_set("../es-ar-sgo"));
  TRUE(!msg_set(""));
  TRUE(!msg_set("short"));
  TRUE(!msg_set("unsorted"));
  TRUE(msg_loads == loads);
  SAME(msg(M_T_HELLO), "hello");

  char names[8][MSG_NAME];
  int  n = msg_locales(names, 8);

  SAME(msg_locale(), "en-us");
  SAME(names[0], "en-us");
  TRUE(n == 6);
  SAME(names[1], "es-ar-sgo");
  TRUE(msg_locales(names, 1) == 1);

  TRUE(msg_set("es-ar-sgo"));
  SAME(msg_locale(), "es-ar-sgo");
  SAME(msg(M_T_HELLO), "hola");
  SAME(msg_of(table[1]), "¿un \"nombre\" \\ con signos?");
  SAME(filled(M_T_DENIED("media", "drives")), "no se ha dado el permiso drives a media");
  SAME(counted(M_T_COPIED(1)), "se ha copiado 1 archivo");
  SAME(counted(M_T_COPIED(2000)), "se han copiado 2.000 archivos");
  SAME(counted(M_T_MOVED(3, "música")), "se han movido 3 a música");
  SAME(number("12345.5"), "12.345,5");
  SAME(number("1234"), "1.234");
  SAME(number("1.5G"), "1,5G");
  SAME(date(MSG_DATE_FULL, &day), "sábado, 26 de diciembre de 2026");
  SAME(date(MSG_DATE_LONG, &day), "26 de diciembre de 2026");
  SAME(date(MSG_DATE_SHORT, &day), "26/12/26");
  SAME(date(MSG_DATE_MONTH_YEAR, &day), "diciembre de 2026");
  SAME(date(MSG_DATE_DAY, &day), "sábado, 26 de diciembre");
  SAME(date(MSG_DATE_WEEKDAY, &day), "sáb 26");
  SAME(msg_day_head(6), "sa");
  SAME(clock_of(14, 5), "14:05");
  SAME(clock_of(0, 7), "00:07");
  TRUE(msg_week_start() == 1);

  SAME(
      msg_reason(why, sizeof why, NULL, "No such file or directory"),
      "no existe el archivo o la carpeta"
  );
  SAME(
      msg_reason(why, sizeof why, &msg_t, reason), "cannot open: no existe el archivo o la carpeta"
  );
  SAME(msg_reason(why, sizeof why, &msg_t, "no screen HDMI-1"), "no hay ninguna pantalla HDMI-1");
  SAME(
      msg_reason(why, sizeof why, &msg_t, "no socket at /run/x: Connection refused"),
      "no hay zócalo en /run/x: conexión rechazada"
  );
  SAME(msg_reason(why, sizeof why, &msg_t, "draw: no screen 2"), "draw: no hay ninguna pantalla 2");
  SAME(
      msg_reason(why, sizeof why, &msg_t, "Broken pipe\nPermission denied"),
      "la tubería se ha roto\npermiso denegado"
  );
  SAME(
      msg_reason(why, sizeof why, &msg_t, "draw: no screen 2; Broken pipe"),
      "draw: no hay ninguna pantalla 2; la tubería se ha roto"
  );
  reason = "nothing known: here";
  TRUE(msg_reason(why, sizeof why, &msg_t, reason) == reason);

  /* a catalog that is as it was is not taken again; a replaced one is, and what was handed out
   * stays */
  const char *before = msg(M_T_HELLO);
  loads              = msg_loads;
  TRUE(msg_set("es-ar-sgo"));
  TRUE(msg_loads == loads);
  move("next", "es-ar-sgo");
  TRUE(msg_set("es-ar-sgo"));
  TRUE(msg_loads != loads);
  SAME(msg(M_T_HELLO), "buenas");
  SAME(before, "hola");

  /* what a catalog lacks, or says with a value too many, is english */
  TRUE(msg_set("partial"));
  SAME(msg(M_T_HELLO), "hello");
  SAME(filled(M_T_DENIED("media", "drives")), "media was not given the drives right");
  SAME(msg_of(table[1]), "¿uno?");

  TRUE(msg_set(MSG_ENGLISH));
  SAME(msg(M_T_HELLO), "hello");
  return failed;
}
