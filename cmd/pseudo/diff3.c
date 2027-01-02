/* see LICENSE file for copyright and license details */
#include "config.h"
#include "diffutil.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the files in the order they are given. ALL stands for a hunk where no two agree */
enum { MINE, OLD, YOURS, ALL };

struct hunk3 {
  struct diffrange r[3];
  int              odd; /* the file that differs from the other two, or ALL */
};

/* what a script or a merge does with a hunk */
enum action {
  KEEP,      /* the lines of mine stay */
  TAKE,      /* the lines of yours replace them */
  MARK,      /* mine and yours between markers */
  MARK_OLD,  /* mine, old and yours between markers */
  MARK_SAME, /* old and yours between markers, mine having what yours has */
};

/* by the option: the action where only yours changed, where both made the same change, and where
 * they disagree */
struct apply {
  enum action yours;
  enum action same;
  enum action overlap;
};

static const struct apply apply_all       = {TAKE, MARK_SAME, MARK_OLD}; /* -A, and -m alone */
static const struct apply apply_easy      = {TAKE, KEEP, KEEP};          /* -3 */
static const struct apply apply_changes   = {TAKE, KEEP, TAKE};          /* -e */
static const struct apply apply_marked    = {TAKE, KEEP, MARK};          /* -E */
static const struct apply apply_overlaps  = {KEEP, KEEP, TAKE};          /* -x */
static const struct apply apply_conflicts = {KEEP, KEEP, MARK};          /* -X */

static struct linebuf file[3];
static const char    *label[3];
static int            Tflag;
/* the last line written had no newline, which what comes after it must add */
static int midline;

static void
usage(void)
{
  eprintf("usage: %s [-3aAeEimTxX] [-L label] mine old yours\n", argv0);
}

static int
same_lines(int a, struct diffrange ra, int b, struct diffrange rb)
{
  size_t i;

  if (ra.to - ra.from != rb.to - rb.from)
    return 0;
  for (i = 0; i < ra.to - ra.from; i++) {
    const struct line *x = &file[a].lines[ra.from + i], *y = &file[b].lines[rb.from + i];
    if (x->len != y->len || memcmp(x->data, y->data, x->len))
      return 0;
  }
  return 1;
}

/* joins the changes mine and yours each made to old. changes that overlap or touch, of either side,
 * are one hunk, and the side that made none there has the lines of old, moved by what its changes
 * before added */
static size_t
merge_hunks(const struct diffhunks *mine, const struct diffhunks *yours, struct hunk3 **out)
{
  const struct diffhunks *side[2] = {mine, yours};
  static const int        of[2]   = {MINE, YOURS};
  struct hunk3           *h       = ecalloc(mine->n + yours->n + 1, sizeof(*h));
  size_t                  next[2] = {0, 0}, first[2], lo, hi, n = 0;
  ptrdiff_t               moved[2] = {0, 0};
  int                     s, grew;

  while (next[0] < mine->n || next[1] < yours->n) {
    s  = next[0] < mine->n
                && (next[1] >= yours->n || mine->v[next[0]].old.from <= yours->v[next[1]].old.from)
             ? 0
             : 1;
    lo = hi = side[s]->v[next[s]].old.from;
    memcpy(first, next, sizeof(first));
    do {
      for (grew = 0, s = 0; s < 2; s++)
        for (; next[s] < side[s]->n && side[s]->v[next[s]].old.from <= hi; next[s]++, grew = 1)
          if (side[s]->v[next[s]].old.to > hi)
            hi = side[s]->v[next[s]].old.to;
    } while (grew);

    h[n].r[OLD].from = lo;
    h[n].r[OLD].to   = hi;
    for (s = 0; s < 2; s++) {
      struct diffrange *r = &h[n].r[of[s]];
      if (next[s] > first[s]) {
        const struct diffhunk *a = &side[s]->v[first[s]], *b = &side[s]->v[next[s] - 1];
        r->from  = a->new.from - (a->old.from - lo);
        r->to    = b->new.to + (hi - b->old.to);
        moved[s] = (ptrdiff_t)b->new.to - (ptrdiff_t)b->old.to;
      } else {
        r->from = (size_t)((ptrdiff_t)lo + moved[s]);
        r->to   = (size_t)((ptrdiff_t)hi + moved[s]);
      }
    }
    if (next[1] == first[1])
      h[n].odd = MINE;
    else if (next[0] == first[0])
      h[n].odd = YOURS;
    else
      h[n].odd = same_lines(MINE, h[n].r[MINE], YOURS, h[n].r[YOURS]) ? OLD : ALL;
    n++;
  }
  *out = h;
  return n;
}

static int
has_newline(const struct line *l)
{
  return l->data[l->len - 1] == '\n';
}

static void
put_line(int f, size_t i)
{
  const struct line *l = &file[f].lines[i];

  fwrite(l->data, 1, l->len, stdout);
  midline = !has_newline(l);
}

static void
end_line(void)
{
  if (midline)
    putchar('\n');
  midline = 0;
}

static void
put_lines(int f, size_t from, size_t to)
{
  for (; from < to; from++)
    put_line(f, from);
}

static void
format_normal(const struct hunk3 *h, size_t n)
{
  static const char *tag[]     = {"1", "2", "3", ""};
  static const int   in_turn[] = {MINE, OLD, YOURS}, old_last[] = {MINE, YOURS, OLD};
  const int         *order;
  size_t             i, k;
  int                j, f, silent;

  for (i = 0; i < n; i++) {
    printf("====%s\n", tag[h[i].odd]);
    /* of the two files with the same lines only the second writes them */
    silent = h[i].odd == ALL ? -1 : h[i].odd == MINE ? OLD : MINE;
    order  = h[i].odd == OLD ? old_last : in_turn;
    for (j = 0; j < 3; j++) {
      struct diffrange r;

      f = order[j];
      r = h[i].r[f];
      if (r.from == r.to)
        printf("%d:%zua\n", f + 1, r.from);
      else if (r.to - r.from == 1)
        printf("%d:%zuc\n", f + 1, r.to);
      else
        printf("%d:%zu,%zuc\n", f + 1, r.from + 1, r.to);
      if (f == silent)
        continue;
      for (k = r.from; k < r.to; k++) {
        fputs(Tflag ? "\t" : "  ", stdout);
        put_line(f, k);
        if (midline) {
          end_line();
          puts("\\ No newline at end of file");
        }
      }
    }
  }
}

static enum action
action_of(const struct apply *ap, const struct hunk3 *h)
{
  switch (h->odd) {
    case YOURS:
      return ap->yours;
    case OLD:
      return ap->same;
    case ALL:
      return ap->overlap;
    default:
      return KEEP;
  }
}

static int
is_marked(enum action a)
{
  return a == MARK || a == MARK_OLD || a == MARK_SAME;
}

#if FEATURE_DIFF3_EDSCRIPT
static int
is_dot(const struct line *l)
{
  return l->data[0] == '.' && l->len == 1 + (size_t)has_newline(l);
}

/* the lines of a text in an ed script, a lone dot written twice so that it does not end the input
 */
static void
put_input(int f, size_t from, size_t to)
{
  for (; from < to; from++) {
    if (is_dot(&file[f].lines[from]))
      puts("..");
    else
      put_line(f, from);
    if (!has_newline(&file[f].lines[from]))
      weprintf("%s: no newline at end of file\n", label[f]);
    end_line();
  }
}

/* takes the second dot off the lines put_input wrote twice, at being where its first line went */
static void
undot(int f, size_t from, size_t to, size_t at)
{
  size_t i;

  for (i = from; i < to; i++)
    if (is_dot(&file[f].lines[i]))
      printf("%zus/.//\n", at + (i - from));
}

static void
put_command(struct diffrange r, char c)
{
  if (r.to - r.from > 1)
    printf("%zu,%zu%c\n", r.from + 1, r.to, c);
  else
    printf("%zu%c\n", r.to, c);
}

/* last hunk first, so that the line numbers of the ones before it still hold */
static void
format_script(const struct apply *ap, const struct hunk3 *h, size_t n)
{
  size_t i, at;

  for (i = n; i > 0; i--) {
    const struct diffrange *r = h[i - 1].r;
    enum action             a = action_of(ap, &h[i - 1]);

    if (a == TAKE) {
      if (r[YOURS].from == r[YOURS].to) {
        put_command(r[MINE], 'd');
        continue;
      }
      put_command(r[MINE], r[MINE].from == r[MINE].to ? 'a' : 'c');
      put_input(YOURS, r[YOURS].from, r[YOURS].to);
      puts(".");
      undot(YOURS, r[YOURS].from, r[YOURS].to, r[MINE].from + 1);
    } else if (a == MARK || a == MARK_OLD) {
      printf("%zua\n", r[MINE].to);
      at = r[MINE].to + 1;
      if (a == MARK_OLD) {
        printf("||||||| %s\n", label[OLD]);
        put_input(OLD, r[OLD].from, r[OLD].to);
      }
      puts("=======");
      put_input(YOURS, r[YOURS].from, r[YOURS].to);
      printf(">>>>>>> %s\n.\n", label[YOURS]);
      if (a == MARK_OLD) {
        undot(OLD, r[OLD].from, r[OLD].to, at + 1);
        at += r[OLD].to - r[OLD].from + 1;
      }
      undot(YOURS, r[YOURS].from, r[YOURS].to, at + 1);
      printf("%zua\n<<<<<<< %s\n.\n", r[MINE].from, label[MINE]);
    } else if (a == MARK_SAME) {
      printf("%zua\n>>>>>>> %s\n.\n", r[MINE].to, label[YOURS]);
      printf("%zua\n<<<<<<< %s\n", r[MINE].from, label[OLD]);
      put_input(OLD, r[OLD].from, r[OLD].to);
      puts("=======\n.");
      undot(OLD, r[OLD].from, r[OLD].to, r[MINE].from + 2);
    }
  }
}
#endif

#if FEATURE_DIFF3_MERGE
/* a marker is a line of its own */
static void
put_marker(const char *marker, const char *name)
{
  end_line();
  if (name)
    printf("%s %s\n", marker, name);
  else
    puts(marker);
}

/* mine with what the option applies, as ed would leave it */
static void
format_merge(const struct apply *ap, const struct hunk3 *h, size_t n)
{
  size_t i, done = 0;

  for (i = 0; i < n; i++) {
    const struct diffrange *r = h[i].r;
    enum action             a = action_of(ap, &h[i]);

    if (a == KEEP)
      continue;
    put_lines(MINE, done, r[MINE].from);
    done = r[MINE].to;
    if (a == MARK_SAME) {
      put_marker("<<<<<<<", label[OLD]);
      put_lines(OLD, r[OLD].from, r[OLD].to);
      put_marker("=======", NULL);
    } else if (a != TAKE) {
      put_marker("<<<<<<<", label[MINE]);
      put_lines(MINE, r[MINE].from, r[MINE].to);
      if (a == MARK_OLD) {
        put_marker("|||||||", label[OLD]);
        put_lines(OLD, r[OLD].from, r[OLD].to);
      }
      put_marker("=======", NULL);
    }
    put_lines(YOURS, r[YOURS].from, r[YOURS].to);
    if (a != TAKE)
      put_marker(">>>>>>>", label[YOURS]);
  }
  put_lines(MINE, done, file[MINE].nlines);
}
#endif

static int
load(struct linebuf *b, const char *path)
{
  FILE *fp = strcmp(path, "-") ? fopen(path, "r") : stdin;

  if (!fp) {
    weprintf("open %s:", path);
    return -1;
  }
  getlines_raw(fp, b);
  return fshut(fp, path) ? -1 : 0;
}

// ?man diff3: compare three files line by line, and merge the changes of two of them
// ?man arguments: mine old yours
// ?man Diff3 compares mine and yours with old, which both come from, and writes where they differ: as a listing, as an ed
// ?man script that carries changes into mine, or with -m as the merged text.
int
main(int argc, char *argv[])
{
  const struct apply *ap = NULL;
  struct diffhunks    mine, yours;
  struct hunk3       *h;
  size_t              n, i;
  int                 iflag = 0, mflag = 0, nlabels = 0, marked = 0;

  ARGBEGIN
  {
    // ?man -a: Treat all files as text, which they always are.
    case 'a':
      break;
    // ?man -T: Indent the lines of the listing with a tab.
    case 'T':
      Tflag = 1;
      break;
#if FEATURE_DIFF3_EDSCRIPT
    // ?man -A: An ed script that brings every change into mine, the disagreements between markers.
    case 'A':
      ap = &apply_all;
      break;
    // ?man -3: An ed script of the changes only yours made.
    case '3':
      ap = &apply_easy;
      break;
    // ?man -e: An ed script of the changes from old to yours.
    case 'e':
      ap = &apply_changes;
      break;
    // ?man -E: Like -e, with the overlapping changes between markers.
    case 'E':
      ap = &apply_marked;
      break;
    // ?man -x: An ed script of the overlapping changes only.
    case 'x':
      ap = &apply_overlaps;
      break;
    // ?man -X: Like -x, with them between markers.
    case 'X':
      ap = &apply_conflicts;
      break;
    // ?man -i: End the script with the commands that write the file and quit.
    case 'i':
      iflag = 1;
      break;
#endif
#if FEATURE_DIFF3_MERGE
    // ?man -m: Write the merged file instead of a script.
    case 'm':
      mflag = 1;
      break;
    // ?man -L label: Name a file in the markers, mine first, then old, then yours.
    case 'L':
      if (nlabels >= 3)
        usage();
      label[nlabels++] = EARGF(usage());
      break;
#endif
    default:
      usage();
  }
  ARGEND

  if (argc != 3)
    usage();
  if (mflag && !ap)
    ap = &apply_all;

  for (i = 0; i < 3; i++) {
    if (!label[i])
      label[i] = argv[i];
    if (load(&file[i], argv[i]) < 0)
      return 2;
  }
  diff_compute(&mine, &file[OLD], &file[MINE]);
  diff_compute(&yours, &file[OLD], &file[YOURS]);
  n = merge_hunks(&mine, &yours, &h);

  for (i = 0; ap && i < n; i++)
    marked |= is_marked(action_of(ap, &h[i]));
  if (!ap) {
    format_normal(h, n);
  } else if (mflag) {
#if FEATURE_DIFF3_MERGE
    format_merge(ap, h, n);
#endif
  } else {
#if FEATURE_DIFF3_EDSCRIPT
    format_script(ap, h, n);
    if (iflag)
      puts("w\nq");
#endif
  }

  free(h);
  diff_hunks_free(&mine);
  diff_hunks_free(&yours);
  if (fshut(stdout, "<stdout>"))
    return 2;
  return marked;
}
