#include "ninqu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct KvStore  kv;
struct KvStore *local_overlay;
struct StrList  kv_locked;
struct Map     *maps;
int             nmaps, mapscap;

static unsigned
kv_hash(const char *key)
{
  unsigned h = 2166136261u;

  for (; *key; key++)
    h = (h ^ (unsigned char)*key) * 16777619u;
  return h;
}

/* where key is in s->v, or -1 */
static int
kv_find(struct KvStore *s, const char *key)
{
  int i;

  if (!s->nslot) {
    for (i = 0; i < s->n; i++)
      if (strcmp(s->v[i].key, key) == 0)
        return i;
    return -1;
  }
  for (i = (int)(kv_hash(key) & (unsigned)(s->nslot - 1)); s->slot[i]; i = (i + 1) & (s->nslot - 1))
    if (strcmp(s->v[s->slot[i] - 1].key, key) == 0)
      return s->slot[i] - 1;
  return -1;
}

static void
kv_slot_put(struct KvStore *s, int i)
{
  int j;

  for (j = (int)(kv_hash(s->v[i].key) & (unsigned)(s->nslot - 1)); s->slot[j];
       j = (j + 1) & (s->nslot - 1))
    ;
  s->slot[j] = i + 1;
}

/* called after an entry is added: the table is made when there are many, made larger when half full
 * so a probe ends, and otherwise told of the one entry */
static void
kv_index(struct KvStore *s)
{
  int i;

  if (s->n <= KV_LINEAR)
    return;
  if (s->nslot && s->n * 2 <= s->nslot) {
    kv_slot_put(s, s->n - 1);
    return;
  }
  free(s->slot);
  s->nslot = 16;
  while (s->nslot < s->n * 4)
    s->nslot *= 2;
  s->slot = ecalloc((size_t)s->nslot, sizeof *s->slot);
  for (i = 0; i < s->n; i++)
    kv_slot_put(s, i);
}

char *
kv_get_raw(struct KvStore *s, const char *key)
{
  int i = kv_find(s, key);
  return i < 0 ? NULL : s->v[i].val;
}

void
kv_set_raw(struct KvStore *s, const char *key, const char *val)
{
  int i = kv_find(s, key);

  if (i >= 0) {
    free(s->v[i].val);
    s->v[i].val = estrdup(val);
    return;
  }
  GROW(s->v, s->n, s->cap, 16);
  s->v[s->n].key = estrdup(key);
  s->v[s->n].val = estrdup(val);
  s->n++;
  kv_index(s);
}

/* overlay beats global beats environ, so a per-match $(BASESTEM) can
 * shadow a (set BASESTEM ...) without clobbering it for other matches */
char *
kv_get(const char *key)
{
  char *v;
  if (local_overlay) {
    v = kv_get_raw(local_overlay, key);
    if (v)
      return v;
  }
  v = kv_get_raw(&kv, key);
  if (v)
    return v;
  return getenv(key);
}

const char *
kv_get_or(const char *key, const char *def)
{
  char *v = kv_get(key);
  return v ? v : def;
}

void
kv_set(const char *key, const char *val)
{
  kv_set_raw(&kv, key, val);
}

/* -D on the cli locks the name so a later (set) in the file cannot
 * overwrite it */
void
kv_set_manifest(const char *key, const char *val)
{
  if (sl_has(&kv_locked, key))
    return;
  kv_set(key, val);
}

void
kv_set_cli(const char *key, const char *val)
{
  kv_set(key, val);
  sl_push(&kv_locked, key);
}

struct Map *
map_find(const char *name)
{
  int i;
  for (i = 0; i < nmaps; i++)
    if (strcmp(maps[i].name, name) == 0)
      return &maps[i];
  return NULL;
}

struct Map *
map_new(const char *name)
{
  struct Map *m;
  GROW(maps, nmaps, mapscap, 8);
  m = &maps[nmaps++];
  memset(m, 0, sizeof *m);
  field_set(m->name, sizeof m->name, name, "map name");
  return m;
}

/* how many variables a value may go through before it is taken to name itself */
#define KV_DEPTH_MAX 32
static int depth;

/* the first ':' of a reference that is not inside one nested in it, so $(MAP:$(a_$(B:c))) splits once */
static char *
top_colon(char *name)
{
  int depth = 0;

  for (; *name; name++) {
    if (name[0] == '$' && name[1] == '(') {
      depth++;
      name++;
    } else if (*name == ')') {
      depth--;
    } else if (*name == ':' && depth == 0) {
      return name;
    }
  }
  return NULL;
}

/* $(NAME) and $(NAME:KEY). KEY is expanded first, and a value, a variable's or a
 * map entry's, is expanded in turn: $(LDLIBS_TLS) inside a map entry resolves, and
 * so does $(CC) inside a (set). a name with a reference in it is expanded before it
 * is looked up, so $(cls_$(STEM)) is the variable the stem of a match names. a value
 * expanded as it was read, as (list) and a meta's (set) are, holds no $( left to
 * expand */

char *
kv_expand(const char *s)
{
  size_t      cap = strlen(s) * 2 + 64, len = 0;
  char       *out = emalloc(cap);
  const char *p   = s;

  while (*p) {
    if (p[0] == '$' && p[1] == '(') {
      const char *inner        = p + 2;
      const char *close        = NULL;
      char       *val          = NULL;
      char       *expanded_val = NULL;

      close = find_dollar_close(inner);

      if (close) {
        char   name[4096];
        size_t nl = (size_t)(close - inner);
        char  *colon;

        if (nl >= sizeof name)
          eprintf("manifest: a $(...) reference of %zu bytes is too long\n", nl);
        memcpy(name, inner, nl);
        name[nl] = '\0';

        colon = top_colon(name);
        if (colon) {
          char        mapname[128];
          char       *keypart;
          struct Map *m;
          size_t      mnl = (size_t)(colon - name);

          if (mnl >= sizeof mapname)
            eprintf("manifest: map name '%.*s' is too long\n", (int)mnl, name);
          memcpy(mapname, name, mnl);
          mapname[mnl] = '\0';
          m            = map_find(mapname);
          keypart      = kv_expand(colon + 1);
          if (m) {
            char *raw = kv_get_raw(&m->entries, keypart);
            if (raw)
              expanded_val = kv_expand(raw);
          }
          free(keypart);
          val = expanded_val;
        } else {
          /* a value that names other variables is expanded in turn, as a map's is, so a
           * (set NAME "...") can hold a command line written once */
          char *real = strstr(name, "$(") ? kv_expand(name) : NULL;

          val = kv_get(real ? real : name);
          free(real);
          if (val && strstr(val, "$(")) {
            if (++depth > KV_DEPTH_MAX)
              eprintf("manifest: $(%s) names itself, %d deep\n", name, KV_DEPTH_MAX);
            expanded_val = kv_expand(val);
            depth--;
            val = expanded_val;
          }
        }

        if (!val)
          val = "";
        while (len + strlen(val) + 1 >= cap) {
          cap *= 2;
          out = erealloc(out, cap);
        }
        memcpy(out + len, val, strlen(val));
        len += strlen(val);
        free(expanded_val);
        p = close + 1;
        continue;
      }
    }
    if (len + 2 >= cap) {
      cap *= 2;
      out = erealloc(out, cap);
    }
    out[len++] = *p++;
  }
  out[len] = '\0';
  return out;
}
