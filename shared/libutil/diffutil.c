/* see LICENSE file for copyright and license details */
#include "../diffutil.h"
#include "../util.h"

#include <stdlib.h>
#include <string.h>

/* edits one search goes through before it settles for a split that may not be the shortest, which
 * keeps two long files with little in common from taking hours */
#define COSTLIMIT 1024

/* the myers comparison in linear space: two searches meet in the middle of a shortest edit path,
 * which splits the problem in two. v holds how far along the old side each diagonal got, -1 for one
 * not reached */
struct compare {
  const struct line *a, *b;
  char              *gone, *added;
  ptrdiff_t         *fd, *bd;
};

static int
same(const struct line *a, const struct line *b)
{
  return a->len == b->len && !memcmp(a->data, b->data, a->len);
}

/* how far diagonal k gets with one more edit, from the two beside it, without leaving the n by m
 * grid */
static ptrdiff_t
reach(const ptrdiff_t *v, ptrdiff_t k, ptrdiff_t d, ptrdiff_t n, ptrdiff_t m)
{
  ptrdiff_t x = -1;

  if (k < d && v[k + 1] >= 0 && v[k + 1] - k <= m)
    x = v[k + 1];
  if (k > -d && v[k - 1] >= 0 && v[k - 1] < n && v[k - 1] + 1 > x)
    x = v[k - 1] + 1;
  return x;
}

/* where the search that got furthest is, as far from both its ends as the limit allows */
static void
furthest(const struct compare *c, ptrdiff_t *xmid, ptrdiff_t *ymid)
{
  ptrdiff_t k, best = -1;

  for (k = -COSTLIMIT; k <= COSTLIMIT; k += 2)
    if (c->fd[k] >= 0 && 2 * c->fd[k] - k > best) {
      best  = 2 * c->fd[k] - k;
      *xmid = c->fd[k];
      *ymid = c->fd[k] - k;
    }
}

/* a point of a shortest path, neither of whose ends it is */
static void
middle(
    struct compare    *c,
    const struct line *a,
    ptrdiff_t          n,
    const struct line *b,
    ptrdiff_t          m,
    ptrdiff_t         *xmid,
    ptrdiff_t         *ymid
)
{
  ptrdiff_t delta = n - m, d, k, r, x, y;

  c->fd[0] = c->bd[0] = 0;
  for (d = 1; d <= COSTLIMIT; d++) {
    for (k = -d; k <= d; k += 2) {
      if ((x = reach(c->fd, k, d, n, m)) >= 0)
        for (y = x - k; x < n && y < m && same(&a[x], &b[y]); x++, y++)
          ;
      c->fd[k] = x;
      r        = delta - k;
      if (x >= 0 && delta % 2 && r > -d && r < d && c->bd[r] >= 0 && x + c->bd[r] >= n) {
        *xmid = x;
        *ymid = x - k;
        return;
      }
    }
    for (k = -d; k <= d; k += 2) {
      if ((x = reach(c->bd, k, d, n, m)) >= 0)
        for (y = x - k; x < n && y < m && same(&a[n - 1 - x], &b[m - 1 - y]); x++, y++)
          ;
      c->bd[k] = x;
      r        = delta - k;
      if (x >= 0 && !(delta % 2) && r >= -d && r <= d && c->fd[r] >= 0 && x + c->fd[r] >= n) {
        *xmid = n - x;
        *ymid = m - (x - k);
        return;
      }
    }
  }
  furthest(c, xmid, ymid);
}

static void
compare(struct compare *c, size_t a, size_t alim, size_t b, size_t blim)
{
  ptrdiff_t x, y;

  while (a < alim && b < blim && same(&c->a[a], &c->b[b]))
    a++, b++;
  while (a < alim && b < blim && same(&c->a[alim - 1], &c->b[blim - 1]))
    alim--, blim--;
  if (a == alim) {
    memset(c->added + b, 1, blim - b);
  } else if (b == blim) {
    memset(c->gone + a, 1, alim - a);
  } else {
    middle(c, c->a + a, alim - a, c->b + b, blim - b, &x, &y);
    compare(c, a, a + x, b, b + y);
    compare(c, a + x, alim, b + y, blim);
  }
}

void
diff_compute(struct diffhunks *hunks, const struct linebuf *old, const struct linebuf *new)
{
  size_t         n = old->nlines, m = new->nlines, i = 0, j = 0;
  struct compare c = {.a = old->lines, .b = new->lines};
  ptrdiff_t     *v;

  c.gone  = ecalloc(n + 1, 1);
  c.added = ecalloc(m + 1, 1);
  v       = ereallocarray(NULL, n + m + 2, 2 * 2 * sizeof(*v));
  c.fd    = v + n + m + 1;
  c.bd    = c.fd + 2 * (n + m + 2);
  compare(&c, 0, n, 0, m);

  hunks->v = NULL;
  hunks->n = 0;
  while (i < n || j < m) {
    struct diffhunk h;

    if (i < n && j < m && !c.gone[i] && !c.added[j]) {
      i++, j++;
      continue;
    }
    h.old.from = i;
    h.new.from = j;
    while (i < n && c.gone[i])
      i++;
    while (j < m && c.added[j])
      j++;
    h.old.to             = i;
    h.new.to             = j;
    hunks->v             = ereallocarray(hunks->v, hunks->n + 1, sizeof(*hunks->v));
    hunks->v[hunks->n++] = h;
  }

  free(c.gone);
  free(c.added);
  free(v);
}

void
diff_hunks_free(struct diffhunks *hunks)
{
  free(hunks->v);
  hunks->v = NULL;
  hunks->n = 0;
}
