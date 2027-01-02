/* see LICENSE file for copyright and license details */
#include "mkman.h"

#include "../../shared/arg.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define ENGLISH "en-us"

char *argv0;

static void
usage(void)
{
  fprintf(
      stderr,
      "usage: mkman [-nuW] [-f man|djot] [-c config.kv] [-m file.msg] [-l locale] [-s section]\n"
      "             [-i imagedir] [-d date] [-o page] [-M depfile] file\n"
  );
  exit(1);
}

// {name} in the pattern for its value
static void
fill(struct buf *b, const char *pattern, const char *name, const char *value)
{
  const char *at = strstr(pattern, name);

  if (!at) {
    puts_buf(b, pattern);
    return;
  }
  put(b, pattern, (size_t)(at - pattern));
  puts_buf(b, value);
  puts_buf(b, at + strlen(name));
}

/* the day of the page: SOURCE_DATE_EPOCH, else when the source was written, so that
 * the same tree makes the same page. written as the message files have it */
static char *
today(const char *path, const char *locale)
{
  static const char *const english[] = {
      "January", "February", "March",     "April",   "May",      "June",
      "July",    "August",   "September", "October", "November", "December"
  };
  const char *epoch = getenv("SOURCE_DATE_EPOCH"), *month, *pattern;
  struct stat st;
  struct tm  *tm;
  time_t      when;
  char        day[16], year[16], key[32];
  struct buf  a = {0}, b = {0}, c = {0};

  if (epoch && *epoch) {
    char *end;

    errno = 0;
    when  = (time_t)strtoll(epoch, &end, 10);
    if (errno || *end)
      die("SOURCE_DATE_EPOCH is not a number: %s", epoch);
  } else {
    if (stat(path, &st))
      die("%s: %s", path, strerror(errno));
    when = st.st_mtime;
  }
  if (!(tm = gmtime(&when)))
    die("%s: its date cannot be read", path);
  snprintf(day, sizeof day, "%d", tm->tm_mday);
  snprintf(year, sizeof year, "%d", tm->tm_year + 1900);
  snprintf(key, sizeof key, "man_month_%d", tm->tm_mon + 1);
  if (!(month = msg_find(key, locale)))
    month = english[tm->tm_mon];
  if (!(pattern = msg_find("man_date", locale)))
    pattern = "{month} {day}, {year}";
  fill(&a, pattern, "{day}", day);
  fill(&b, a.s, "{month}", month);
  fill(&c, b.s, "{year}", year);
  return c.s;
}

// a program of several files is its folder, as its main.c
static const char *
source_name(const char *path)
{
  const char *slash = strrchr(path, '/');

  return slash && !strcmp(slash + 1, "main.c") ? copyn(path, (size_t)(slash - path)) : path;
}

static void
write_depfile(const char *path, const char *target, const char *source)
{
  struct buf  out  = {0};
  strs_t      deps = {0};
  const char *msg;

  putf(&out, "%s: %s", target, source);
  code_deps(&deps);
  page_deps(&deps);
  for (size_t i = 0; i < deps.n; i++)
    putf(&out, " %s", deps.v[i]);
  for (size_t i = 0; (msg = msg_paths(i)); i++)
    putf(&out, " %s", msg);
  put(&out, "\n", 1);
  write_file(path, out.s, out.n);
}

int
main(int argc, char *argv[])
{
  const char   *config = NULL, *locale = ENGLISH, *date = NULL, *output = NULL, *depfile = NULL;
  const char   *format = "man", *images = NULL;
  struct source src    = {0};
  struct page   page   = {0};
  struct buf    out    = {0};
  strs_t        common = {0};
  int           section = 1, dry = 0, update = 0, strict = 0;
  const char   *dot;

  ARGBEGIN
  {
    case 'f':
      format = EARGF(usage());
      if (strcmp(format, "man") && strcmp(format, "djot"))
        usage();
      break;
    case 'i':
      images = EARGF(usage());
      break;
    case 'c':
      config = EARGF(usage());
      break;
    case 'm': {
      char *path = EARGF(usage());

      PUSH(common, path);
      break;
    }
    case 'l':
      locale = EARGF(usage());
      break;
    case 's': {
      char *s = EARGF(usage()), *end;

      section = (int)strtol(s, &end, 10);
      if (*end || section < 1 || section > 9)
        die("not a section of the manual: %s", s);
      break;
    }
    case 'd':
      date = EARGF(usage());
      break;
    case 'o':
      output = EARGF(usage());
      break;
    case 'M':
      depfile = EARGF(usage());
      break;
    case 'n':
      dry = 1;
      break;
    case 'u':
      update = 1;
      break;
    case 'W':
      strict = 1;
      break;
    default:
      usage();
  }
  ARGEND

  if (argc != 1)
    usage();
  if (depfile && !output)
    die("-M needs -o, which it names");

  if (update)
    msg_updating();
  if (config)
    config_read(config);
  for (size_t i = 0; i < common.n; i++)
    msg_load(common.v[i]);
  source_read(&src, argv[0]);
  page.section = section;
  if (!page_parse(&page, &src, locale, images))
    die("%s has no ?man comment", argv[0]);

  // a header is the interface of a library, which has no options
  dot = strrchr(argv[0], '.');
  if (dot && strcmp(dot, ".h"))
    lint_options(&src, &page);
  lint_tracks(&src, &page, update);
  render(
      strcmp(format, "djot") ? &man_writer : &djot_writer,
      &out,
      &page,
      date ? date : today(argv[0], locale),
      locale,
      source_name(argv[0])
  );
  if (update)
    msg_write_stamps();

  if (strict && warnings)
    die("%d warnings", warnings);
  if (dry || (update && !output))
    return 0;
  if (output) {
    write_file(output, out.s, out.n);
    if (depfile)
      write_depfile(depfile, output, argv[0]);
  } else if (fwrite(out.s, 1, out.n, stdout) != out.n || fflush(stdout)) {
    die("standard output: %s", strerror(errno));
  }
  return 0;
}
