// kmap-vendor.c: writes every layout and variant of the system's xkb ruleset
// as a kmap file, the portable text kmap reads, with the pc keyboard under
// them (pc.kmap), the xkb options that change keys (options/<group>/
// <name>.kmap), the key codes, types and compatibility every xkb keymap
// shares (xkb/), so kmap -x writes whole keymaps alone, and what dead keys
// compose (compose.kmap). all of it comes from libxkbcommon's reading of the
// data installed: no key, type or character is listed here.
//
// nothing builds or runs this. share/kmap is kept as it wrote it, and it is
// run again to take another xkeyboard-config's layouts:
//
//   cc -o kmap-vendor scripts/kmap/kmap-vendor.c -lxkbcommon -lxkbregistry
//   rm -r share/kmap && ./kmap-vendor share/kmap
//   ./kmap-vendor -c share/kmap path/to/kmap
//
// -c compiles what kmap -x writes for every layout and option and compares
// what each key types, under every state of the eight modifiers, with what
// libxkbcommon makes of the same names. see aruu's shared/kmap.h for the
// format
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbregistry.h>

static void
die(const char *what)
{
  fprintf(stderr, "kmap-vendor: %s: %s\n", what, strerror(errno));
  exit(1);
}

static void
put_utf8(FILE *fp, unsigned c)
{
  if (c < 0x80)
    fputc(c, fp);
  else if (c < 0x800)
    fprintf(fp, "%c%c", 0xc0 | c >> 6, 0x80 | (c & 0x3f));
  else if (c < 0x10000)
    fprintf(fp, "%c%c%c", 0xe0 | c >> 12, 0x80 | (c >> 6 & 0x3f), 0x80 | (c & 0x3f));
  else
    fprintf(
        fp,
        "%c%c%c%c",
        0xf0 | c >> 18,
        0x80 | (c >> 12 & 0x3f),
        0x80 | (c >> 6 & 0x3f),
        0x80 | (c & 0x3f)
    );
}

// a symbol as a word: the character it types when it types one that reads as
// itself, else its keysym name. a quote or # is rc quoted
static void
put_sym(FILE *fp, xkb_keysym_t ks)
{
  char     name[64];
  unsigned c;

  if (ks == XKB_KEY_NoSymbol) {
    fputs(" none", fp);
    return;
  }
  c = xkb_keysym_to_utf32(ks);
  fputc(' ', fp);
  // the character only when it is that character's own keysym: KP_1 types
  // 1 but is the keypad's, and xkb tells them apart
  if (xkb_utf32_to_keysym(c) == ks && c > 0x20 && c != 0x7f && !(c >= 0x80 && c < 0xa0) && c != 0xa0
      && !(c >= 0x300 && c < 0x370) && !(c >= 0x200b && c <= 0x200f)) {
    if (c == '\'')
      fputs("''''", fp);
    else if (c == '#')
      fputs("'#'", fp);
    else
      put_utf8(fp, c);
    return;
  }
  xkb_keysym_get_name(ks, name, sizeof(name));
  fputs(name, fp);
}

// a keymap and its text with nothing left out, where each key's type is named
struct map {
  struct xkb_keymap *km;
  char              *text;
};

static struct xkb_context *ctx;
// the pc keyboard with no layout on it, and with us
static struct map bare, us;

static int
map_of(struct map *m, struct xkb_keymap *km)
{
  m->km = km;
  m->text =
      km ? xkb_keymap_get_as_string2(km, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_SERIALIZE_KEEP_UNUSED)
         : NULL;
  return m->text ? 0 : -1;
}

static int
map_names(struct map *m, const char *layout, const char *variant, const char *option)
{
  struct xkb_rule_names names = {"evdev", "pc105", layout, variant, option};

  return map_of(m, xkb_keymap_new_from_names(ctx, &names, 0));
}

static void
map_free(struct map *m)
{
  free(m->text);
  xkb_keymap_unref(m->km);
}

// what the keymap's text says of key name beyond its symbols: the type, and
// the actions, virtual modifiers and repeat given to it and not implied
struct attrs {
  char type[48], actions[192], vmods[32], modmap[16];
  int  norepeat;
};

static void
key_attrs(const struct map *m, const char *name, struct attrs *a)
{
  char        head[32];
  const char *p, *end, *t;

  memset(a, 0, sizeof(*a));
  snprintf(head, sizeof(head), "key <%s>", name);
  if (!(p = strstr(strstr(m->text, "xkb_symbols"), head)) || !(end = strstr(p, "};")))
    return;
  if ((t = strstr(p, "type")) && t < end && (t = strchr(t, '"')) && t < end)
    snprintf(a->type, sizeof(a->type), "%.*s", (int)strcspn(t + 1, "\""), t + 1);
  if (!(t = strstr(p, "actions")) || t >= end)
    return;
  // actions[1]= [ one, other ], kept without its blanks as one word
  if ((t = strchr(t, '=')) && (t = strchr(t, '['))) {
    size_t n     = 0;
    int    depth = 1;

    for (t++; t < end; t++) {
      depth += *t == '[';
      depth -= *t == ']';
      if (!depth)
        break;
      if (!strchr(" \t\n", *t) && n + 1 < sizeof(a->actions))
        a->actions[n++] = *t;
    }
  }
  if ((t = strstr(p, "virtualMods=")) && t < end) {
    t += strlen("virtualMods=");
    t += strspn(t, " ");
    snprintf(a->vmods, sizeof(a->vmods), "%.*s", (int)strcspn(t, ",\n"), t);
  }
  a->norepeat = (t = strstr(p, "repeat= No")) && t < end;
  // "modifier_map Mod2 { <HYPR> ..." lists the keys of a modifier
  snprintf(head, sizeof(head), "<%s>", name);
  for (p = m->text; (p = strstr(p, "modifier_map ")); p = end) {
    p += strlen("modifier_map ");
    if (!(end = strchr(p, ';')))
      break;
    if ((t = strstr(p, head)) && t < end)
      snprintf(a->modmap, sizeof(a->modmap), "%.*s", (int)strcspn(p, " {"), p);
  }
}

struct key {
  char         name[8];
  xkb_keysym_t lv[8];
  int          n, caps;
  struct attrs a;
};

static int
collect(const struct map *m, xkb_keycode_t kc, const char *name, struct key *k)
{
  const xkb_keysym_t *syms;
  unsigned            l;

  memset(k, 0, sizeof(*k));
  snprintf(k->name, sizeof(k->name), "%s", name);
  for (l = 0; l < 8; l++)
    if (xkb_keymap_key_get_syms_by_level(m->km, kc, 0, l, &syms) >= 1) {
      k->lv[l] = syms[0];
      k->n     = l + 1;
    }
  // caps lock shifts it when its second level is the first's capital
  k->caps =
      k->lv[0] && k->lv[1] && k->lv[0] != k->lv[1] && xkb_keysym_to_upper(k->lv[0]) == k->lv[1];
  key_attrs(m, name, &k->a);
  // a key the layout leaves without symbols where the pc keyboard has some
  // is written as none, else the pc keyboard's would show through
  if (!k->n && m->km != us.km)
    for (l = 0; l < 8 && !k->n; l++)
      k->n = xkb_keymap_key_get_syms_by_level(us.km, kc, 0, l, &syms) >= 1;
  return k->n > 0;
}

// whether a gives kc other symbols or another type than b does
static int
differs(const struct map *a, const struct map *b, xkb_keycode_t kc, const char *name)
{
  const xkb_keysym_t *x, *y;
  struct attrs        s, t;
  unsigned            l;

  for (l = 0; l < 8; l++) {
    int nx = xkb_keymap_key_get_syms_by_level(a->km, kc, 0, l, &x);
    int ny = xkb_keymap_key_get_syms_by_level(b->km, kc, 0, l, &y);

    if ((nx > 0 ? x[0] : 0) != (ny > 0 ? y[0] : 0))
      return 1;
  }
  key_attrs(a, name, &s);
  key_attrs(b, name, &t);
  if (!s.actions[0])
    s.modmap[0] = 0;
  if (!t.actions[0])
    t.modmap[0] = 0;
  return memcmp(&s, &t, sizeof(s)) != 0;
}

// key lines: the name, the levels, caps when caps lock shifts it, and the
// type when xkb would choose another
static void
put_keys(FILE *fp, const struct key *k, int n)
{
  for (int i = 0; i < n; i++) {
    fprintf(fp, "key %s", k[i].name);
    for (int l = 0; l < k[i].n; l++)
      put_sym(fp, k[i].lv[l]);
    if (k[i].caps)
      fputs(" caps", fp);
    if (k[i].a.type[0])
      fprintf(fp, " type=%s", k[i].a.type);
    if (k[i].a.actions[0])
      fprintf(fp, " actions=%s", k[i].a.actions);
    if (k[i].a.vmods[0])
      fprintf(fp, " vmods=%s", k[i].a.vmods);
    if (k[i].a.actions[0] && k[i].a.modmap[0])
      fprintf(fp, " modmap=%s", k[i].a.modmap);
    if (k[i].a.norepeat)
      fputs(" norepeat", fp);
    fputc('\n', fp);
  }
}

// right alt as a bare level 3 switch is the level3 line of a kmap
static int
is_level3(const struct map *m, xkb_keycode_t kc)
{
  const xkb_keysym_t *syms;

  return kc == xkb_keymap_key_by_name(m->km, "RALT")
         && xkb_keymap_num_levels_for_key(m->km, kc, 0) == 1
         && xkb_keymap_key_get_syms_by_level(m->km, kc, 0, 0, &syms) == 1
         && syms[0] == XKB_KEY_ISO_Level3_Shift;
}

static int
write_layout(const char *dir, const char *layout, const char *variant, const char *desc)
{
  struct map        m;
  static struct key k[1024];
  char              path[1024], id[256];
  int               n = 0, level3 = 0;
  FILE             *fp;

  if (map_names(&m, layout, variant, NULL) != 0) {
    fprintf(
        stderr, "kmap-vendor: %s %s does not compile, left out\n", layout, variant ? variant : ""
    );
    return -1;
  }
  // the keys the layout puts something on, or has other than us does
  for (xkb_keycode_t kc = xkb_keymap_min_keycode(m.km);
       kc <= xkb_keymap_max_keycode(m.km) && n < 1024;
       kc++) {
    const char *kn = xkb_keymap_key_get_name(m.km, kc);

    if (!kn || (!differs(&m, &bare, kc, kn) && !differs(&m, &us, kc, kn)))
      continue;
    if (is_level3(&m, kc))
      level3 = 1;
    else
      n += collect(&m, kc, kn, &k[n]);
  }

  snprintf(id, sizeof(id), "%s%s%s", layout, variant ? "-" : "", variant ? variant : "");
  snprintf(path, sizeof(path), "%s/%s", dir, layout);
  if (mkdir(path, 0755) != 0 && errno != EEXIST)
    return -1;
  snprintf(path, sizeof(path), "%s/%s/%s.kmap", dir, layout, variant ? variant : layout);
  if (!(fp = fopen(path, "w")))
    return -1;
  fprintf(fp, "kmap 1\nid %s\nlayout %s\n", id, layout);
  if (variant)
    fprintf(fp, "variant %s\n", variant);
  // a name with a quote in it is rc quoted whole
  fputs("name ", fp);
  if (strchr(desc, '\'')) {
    fputc('\'', fp);
    for (const char *c = desc; *c; c++)
      fputs(*c == '\'' ? "''" : (char[2]){*c, 0}, fp);
    fputc('\'', fp);
  } else
    fputs(desc, fp);
  fputc('\n', fp);
  if (level3)
    fputs("level3 ralt\n", fp);
  put_keys(fp, k, n);
  fclose(fp);
  map_free(&m);
  return 0;
}

// the parts of a serialized keymap that are no layout's: its key codes, key
// types and compatibility, written once as they are, xkb_<part> heads and all
static int
write_section(const char *dir, const char *text, const char *head, const char *file)
{
  const char *a = strstr(text, head), *b;
  char        path[1024];
  FILE       *fp;

  if (!a || !(b = strstr(a, "\n};\n")))
    return -1;
  snprintf(path, sizeof(path), "%s/xkb/%s", dir, file);
  if (!(fp = fopen(path, "w")))
    return -1;
  fwrite(a, 1, (size_t)(b - a) + 3, fp);
  fputc('\n', fp);
  return fclose(fp);
}

// the keys km has, every one with symbols
static int
all_keys(const struct map *m, struct key *k, int max)
{
  struct xkb_keymap *km = m->km;
  int n = 0;

  for (xkb_keycode_t kc = xkb_keymap_min_keycode(km); kc <= xkb_keymap_max_keycode(km) && n < max;
       kc++) {
    const char *kn = xkb_keymap_key_get_name(km, kc);

    if (kn)
      n += collect(m, kc, kn, &k[n]);
  }
  return n;
}

// the modifier maps of a serialized keymap, by the keysyms of the keys they
// list: a layout or option that moves a keysym moves its modifier with it,
// as xkeyboard-config's own maps do
static void
put_modmaps(FILE *fp, struct xkb_keymap *km, const char *text)
{
  const char *p = text;

  while ((p = strstr(p, "modifier_map "))) {
    char         mod[16], name[64];
    const char  *q = p + strlen("modifier_map "), *end = strchr(p, ';');
    xkb_keysym_t seen[64];
    int          nseen = 0;

    if (!end || sscanf(q, "%15s", mod) != 1)
      break;
    fprintf(fp, "modmap %s", mod);
    for (q = strchr(q, '<'); q && q < end; q = strchr(q + 1, '<')) {
      xkb_keycode_t kc;

      if (sscanf(q, "<%63[^>]>", name) != 1
          || (kc = xkb_keymap_key_by_name(km, name)) == XKB_KEYCODE_INVALID)
        continue;
      for (int l = 0; l < 8; l++) {
        const xkb_keysym_t *syms;
        char                ks[64];
        int                 dup = 0;

        if (xkb_keymap_key_get_syms_by_level(km, kc, 0, l, &syms) < 1
            || syms[0] == XKB_KEY_NoSymbol)
          continue;
        for (int i = 0; i < nseen; i++)
          dup |= seen[i] == syms[0];
        if (dup || nseen == 64)
          continue;
        seen[nseen++] = syms[0];
        xkb_keysym_get_name(syms[0], ks, sizeof(ks));
        fprintf(fp, " %s", ks);
      }
    }
    fputc('\n', fp);
    p = end;
  }
}

// a keymap of every type and compatibility entry xkb has: its key types and
// compatibility are what kmap -x writes, whole
static int
full_base(struct map *m)
{
  static const char text[] =
      "xkb_keymap { xkb_keycodes { include \"evdev+aliases(qwerty)\" };"
      " xkb_types { include \"complete\" }; xkb_compat { include \"complete\" };"
      " xkb_symbols { include \"pc+us+inet(evdev)\" }; };";

  return map_of(m, xkb_keymap_new_from_string(ctx, text, XKB_KEYMAP_FORMAT_TEXT_V1, 0));
}

// the whole pc keyboard as kmap's own keys and modifier maps, and the xkb
// parts every keymap shares: what kmap -x builds a complete keymap from
static int
write_pc(const char *dir, const char *full)
{
  static struct key k[1024];
  char              path[1024];
  FILE             *fp;
  int               n;

  snprintf(path, sizeof(path), "%s/xkb", dir);
  if (mkdir(path, 0755) != 0 && errno != EEXIST)
    return -1;
  if (write_section(dir, us.text, "xkb_keycodes", "keycodes.xkb")
      || write_section(dir, full, "xkb_types", "types.xkb")
      || write_section(dir, full, "xkb_compatibility", "compat.xkb"))
    return -1;
  n = all_keys(&us, k, 1024);
  snprintf(path, sizeof(path), "%s/pc.kmap", dir);
  if (!(fp = fopen(path, "w")))
    return -1;
  fputs("kmap 1\nid pc\nname the pc keyboard, its keys and modifiers, under every layout\n", fp);
  put_keys(fp, k, n);
  put_modmaps(fp, us.km, strstr(us.text, "xkb_symbols"));
  return fclose(fp);
}

// whether every line of [a, ae) is a line of [b, be)
static int
lines_within(const char *a, const char *ae, const char *b, const char *be)
{
  if (!a || !ae || !b || !be)
    return 0;
  while (a < ae) {
    const char *nl    = memchr(a, '\n', (size_t)(ae - a)), *p;
    size_t      len   = nl ? (size_t)(nl - a) : (size_t)(ae - a);
    int         found = 0;

    // the virtual modifiers declared are listed whole, and differ by which
    // a keymap's parts use: not a part of their own
    if (strstr(a, "virtual_modifiers") && strstr(a, "virtual_modifiers") < a + len) {
      a += len + 1;
      continue;
    }

    for (p = b; p < be && !found;) {
      const char *q  = memchr(p, '\n', (size_t)(be - p));
      size_t      l2 = q ? (size_t)(q - p) : (size_t)(be - p);

      found = l2 == len && !memcmp(p, a, len);
      p     = q ? q + 1 : be;
    }
    if (!found)
      return 0;
    a += len + 1;
  }
  return 1;
}

// an xkb option as the keys it changes on the pc keyboard, a kmap laid over
// the layouts. an option that changes the key types or compatibility too is
// left out, said, as kmap writes those as they are
static int
write_option(const char *dir, const char *name, const char *base)
{
  struct map        m;
  static struct key k[1024];
  char              path[1024], group[64];
  const char       *colon = strchr(name, ':');
  int               n = 0, rc = 0;
  FILE             *fp;

  if (!colon || map_names(&m, "us", NULL, name) != 0)
    return 0;
  // what matters is that the option adds no type or compatibility
  if (!lines_within(
          strstr(m.text, "xkb_types"),
          strstr(m.text, "xkb_symbols"),
          strstr(base, "xkb_types"),
          strstr(base, "xkb_symbols")
      )) {
    fprintf(stderr, "kmap-vendor: option %s changes more than keys, left out\n", name);
    goto done;
  }
  for (xkb_keycode_t kc = xkb_keymap_min_keycode(m.km);
       kc <= xkb_keymap_max_keycode(m.km) && n < 1024;
       kc++) {
    const char *kn = xkb_keymap_key_get_name(m.km, kc);

    if (kn && differs(&m, &us, kc, kn))
      n += collect(&m, kc, kn, &k[n]);
  }
  if (!n)
    goto done;
  snprintf(group, sizeof(group), "%.*s", (int)(colon - name), name);
  snprintf(path, sizeof(path), "%s/options/%s", dir, group);
  if (mkdir(path, 0755) != 0 && errno != EEXIST)
    goto done;
  snprintf(path, sizeof(path), "%s/options/%s/%s.kmap", dir, group, colon + 1);
  if (!(fp = fopen(path, "w")))
    goto done;
  fprintf(fp, "kmap 1\nid %s\n", name);
  put_keys(fp, k, n);
  fclose(fp);
  rc = 1;
done:
  map_free(&m);
  return rc;
}

// a kmap holds what a key types, so two keysyms of one character are one
static int
same_syms(const xkb_keysym_t *x, const xkb_keysym_t *y, int n)
{
  for (int i = 0; i < n; i++)
    if (x[i] != y[i]
        && (!xkb_keysym_to_utf32(x[i]) || xkb_keysym_to_utf32(x[i]) != xkb_keysym_to_utf32(y[i])))
      return 0;
  return 1;
}

// whether every key types the same under every state of the eight real
// modifiers, which is what a program sees of a keymap
static int
same_keymap(struct xkb_keymap *want, struct xkb_keymap *got, const char *what)
{
  struct xkb_state *a = xkb_state_new(want), *b = xkb_state_new(got);
  int               same = 1;

  for (xkb_mod_mask_t mods = 0; mods < 256 && same; mods++) {
    xkb_state_update_mask(a, mods, 0, 0, 0, 0, 0);
    xkb_state_update_mask(b, mods, 0, 0, 0, 0, 0);
    for (xkb_keycode_t kc = xkb_keymap_min_keycode(want); kc <= xkb_keymap_max_keycode(want);
         kc++) {
      const char         *kn = xkb_keymap_key_get_name(want, kc);
      const xkb_keysym_t *x, *y;
      int                 nx, ny;

      if (!kn)
        continue;
      nx = xkb_state_key_get_syms(a, kc, &x);
      ny = xkb_state_key_get_syms(b, kc, &y);
      if (nx != ny || !same_syms(x, y, nx)) {
        char p[64] = "nothing", q[64] = "nothing";

        if (nx > 0)
          xkb_keysym_get_name(x[0], p, sizeof(p));
        if (ny > 0)
          xkb_keysym_get_name(y[0], q, sizeof(q));
        printf("%s: key %s with modifiers 0x%02x types %s, not %s\n", what, kn, mods, q, p);
        same = 0;
        break;
      }
    }
  }
  xkb_state_unref(a);
  xkb_state_unref(b);
  return same;
}

static int
check_one(
    const char *kmap, const char *dir, const char *layout, const char *variant, const char *option
)
{
  struct xkb_rule_names names = {"evdev", "pc105", layout, variant, option};
  struct xkb_keymap    *want, *got;
  char                  cmd[4096], what[256], *text = NULL;
  size_t                len = 0, cap = 0, r;
  FILE                 *p;
  int                   ok;

  if (!(want = xkb_keymap_new_from_names(ctx, &names, 0)))
    return 1; // xkb itself cannot: there is nothing to match
  snprintf(
      what,
      sizeof(what),
      "%s%s%s%s%s",
      layout,
      variant ? " " : "",
      variant ? variant : "",
      option ? " " : "",
      option ? option : ""
  );
  snprintf(
      cmd,
      sizeof(cmd),
      "'%s' -d '%s' -x %s%s%s '%s' '%s'",
      kmap,
      dir,
      option ? "-o '" : "",
      option ? option : "",
      option ? "'" : "",
      layout,
      variant ? variant : ""
  );
  if (!(p = popen(cmd, "r")))
    die("popen");
  do {
    if (cap - len < 65536 && !(text = realloc(text, cap += 1 << 20)))
      die("memory");
    len += r = fread(text + len, 1, cap - len - 1, p);
  } while (r);
  text[len] = '\0';
  ok        = pclose(p) == 0;
  got       = ok ? xkb_keymap_new_from_string(ctx, text, XKB_KEYMAP_FORMAT_TEXT_V1, 0) : NULL;
  if (!got)
    printf("%s: kmap -x %s\n", what, ok ? "wrote what does not compile" : "failed");
  ok = got && same_keymap(want, got, what);
  free(text);
  xkb_keymap_unref(got);
  xkb_keymap_unref(want);
  return ok;
}

// every layout, and every option over us, as kmap -x writes it from dir,
// against what xkbcommon makes of the same names. 1 when any differ
static int
check(struct rxkb_context *rx, const char *dir, const char *kmap)
{
  int n = 0, bad = 0;

  for (struct rxkb_layout *l = rxkb_layout_first(rx); l; l = rxkb_layout_next(l), n++)
    bad += !check_one(kmap, dir, rxkb_layout_get_name(l), rxkb_layout_get_variant(l), NULL);
  for (struct rxkb_option_group *g = rxkb_option_group_first(rx); g; g = rxkb_option_group_next(g))
    for (struct rxkb_option *o = rxkb_option_first(g); o; o = rxkb_option_next(o), n++)
      bad += !check_one(kmap, dir, "us", NULL, rxkb_option_get_name(o));
  printf("kmap-vendor: %d of %d keymaps differ\n", bad, n);
  return bad != 0;
}

// the one character s is, 0 when it is not one
static unsigned
one_char(const char *s)
{
  const unsigned char *p = (const unsigned char *)s;
  unsigned             c;
  int                  n, i;

  n = !p ? 0 : *p < 0x80 ? 1 : (*p >> 5) == 6 ? 2 : (*p >> 4) == 14 ? 3 : (*p >> 3) == 30 ? 4 : 0;
  if (!n)
    return 0;
  c = n == 1 ? *p : *p & (0xffu >> (n + 1));
  for (i = 1; i < n; i++)
    c = c << 6 | (p[i] & 0x3f);
  return p[n] ? 0 : c;
}

// compose.kmap: what each dead key makes of the key after it, from the
// compose table of locale
static int
write_compose(const char *dir, const char *locale)
{
  struct xkb_compose_table *t =
      xkb_compose_table_new_from_locale(ctx, locale, XKB_COMPOSE_COMPILE_NO_FLAGS);
  struct xkb_compose_table_iterator *it = t ? xkb_compose_table_iterator_new(t) : NULL;
  struct xkb_compose_table_entry    *e;
  char                               path[1024], name[64];
  FILE                              *fp;
  int                                n = 0;

  snprintf(path, sizeof(path), "%s/compose.kmap", dir);
  if (!it || !(fp = fopen(path, "w"))) {
    fprintf(stderr, "kmap-vendor: no compose table for %s, or %s cannot be written\n", locale, path);
    return -1;
  }
  fputs("kmap 1\nid compose\n# what a dead key followed by a key types, for every layout\n", fp);
  while ((e = xkb_compose_table_iterator_next(it))) {
    size_t              len;
    const xkb_keysym_t *seq = xkb_compose_table_entry_sequence(e, &len);
    unsigned            r   = one_char(xkb_compose_table_entry_utf8(e));

    if (len != 2 || !r || xkb_keysym_get_name(seq[0], name, sizeof(name)) < 0
        || strncmp(name, "dead_", 5))
      continue;
    fprintf(fp, "compose %s", name);
    put_sym(fp, seq[1]);
    put_sym(fp, xkb_utf32_to_keysym(r));
    fputc('\n', fp);
    n++;
  }
  xkb_compose_table_iterator_free(it);
  xkb_compose_table_unref(t);
  fprintf(stderr, "kmap-vendor: %d compositions\n", n);
  return fclose(fp);
}

int
main(int argc, char *argv[])
{
  struct rxkb_context *rx;
  struct rxkb_layout  *lay;
  int                  n = 0, bad = 0;

  if (argc != 2 && !(argc == 4 && !strcmp(argv[1], "-c"))) {
    fprintf(stderr, "usage: kmap-vendor dir\n       kmap-vendor -c dir kmap\n");
    return 1;
  }
  if (argc == 2 && mkdir(argv[1], 0755) != 0 && errno != EEXIST) {
    perror(argv[1]);
    return 1;
  }
  rx  = rxkb_context_new(RXKB_CONTEXT_NO_FLAGS);
  ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  if (!rx || !ctx || !rxkb_context_parse_default_ruleset(rx)
      || map_names(&us, "us", NULL, NULL) != 0
      || map_of(
             &bare,
             xkb_keymap_new_from_string(
                 ctx,
                 "xkb_keymap { xkb_keycodes { include \"evdev+aliases(qwerty)\" };"
                 " xkb_types { include \"complete\" }; xkb_compat { include \"complete\" };"
                 " xkb_symbols { include \"pc+inet(evdev)\" }; };",
                 XKB_KEYMAP_FORMAT_TEXT_V1,
                 0
             )
         ) != 0) {
    fprintf(stderr, "kmap-vendor: no xkb data\n");
    return 1;
  }
  if (argc == 4)
    return check(rx, argv[2], argv[3]);
  for (lay = rxkb_layout_first(rx); lay; lay = rxkb_layout_next(lay)) {
    if (write_layout(
            argv[1],
            rxkb_layout_get_name(lay),
            rxkb_layout_get_variant(lay),
            rxkb_layout_get_description(lay)
        )
        == 0)
      n++;
    else
      bad++;
  }
  fprintf(stderr, "kmap-vendor: %d layouts, %d left out\n", n, bad);
  {
    struct map full;
    char       path[1024];
    int        nopt = 0;

    if (full_base(&full) != 0 || write_pc(argv[1], full.text) != 0) {
      fprintf(stderr, "kmap-vendor: could not write the pc keyboard\n");
      return 1;
    }
    snprintf(path, sizeof(path), "%s/options", argv[1]);
    mkdir(path, 0755);
    for (struct rxkb_option_group *g = rxkb_option_group_first(rx); g;
         g                           = rxkb_option_group_next(g))
      for (struct rxkb_option *o = rxkb_option_first(g); o; o = rxkb_option_next(o))
        nopt += write_option(argv[1], rxkb_option_get_name(o), full.text);
    fprintf(stderr, "kmap-vendor: %d options that change keys\n", nopt);
    map_free(&full);
  }
  if (write_compose(argv[1], getenv("LC_CTYPE") ? getenv("LC_CTYPE") : "en_US.UTF-8") != 0)
    return 1;
  return 0;
}
