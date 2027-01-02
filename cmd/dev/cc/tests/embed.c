/* #embed and __has_embed. the file embedded is this one, whose first bytes open its comment */
#include "t.h"

#define TWO  2
#define SELF "embed.c"

static const unsigned char all[] = {
#embed "embed.c"
};
static const unsigned char two[] = {
#embed "embed.c" limit(TWO)
};
static const unsigned char named[] = {
#embed SELF                __limit__(TWO + 1)
               };
static const int           framed[] = {
#embed "embed.c" limit(1) prefix(7, ) suffix(, 9)
};
static const int none[] = {
#embed "embed.c" limit(0) if_empty(42) prefix(1, ) suffix(, 2)
};

#if __has_embed("embed.c") != __STDC_EMBED_FOUND__
#error a file that is there
#endif
#if __has_embed(SELF limit(0)) != __STDC_EMBED_EMPTY__
#error nothing of it
#endif
#if __has_embed("nothing/there") != __STDC_EMBED_NOT_FOUND__
#error a file that is not
#endif
#if __has_embed("embed.c" vendor::thing(1)) != __STDC_EMBED_NOT_FOUND__
#error a parameter nothing here has
#endif

int
main(void)
{
  CHECK(sizeof(all) > 100 && all[0] == '/' && all[1] == '*');
  CHECK(sizeof(two) == 2 && two[1] == '*');
  CHECK(sizeof(named) == 3 && named[2] == ' ');
  CHECK(sizeof(framed) == 3 * sizeof(int) && framed[0] == 7 && framed[1] == '/' && framed[2] == 9);
  CHECK(sizeof(none) == sizeof(int) && none[0] == 42);
  return 0;
}
