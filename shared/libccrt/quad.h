/* quad.h: the ieee binary128 format in integer arithmetic, and its conversions with the other binary
 * formats. cc folds constants with it and libccrt is the run time calls made of it, so the two cannot
 * disagree. nothing here reads or sets the environment of the machine: it is handed in */
#ifndef QUAD_H
#define QUAD_H

#include <stdbool.h>
#include <stdint.h>

/* 128 bits as two words, the low one first, as a little endian machine holds them */
struct quad {
  uint64_t lo, hi;
};

/* numbered as the rounding control of the sse unit */
enum {
  QUADNEAREST,
  QUADDOWN,
  QUADUP,
  QUADZERO,
};

/* numbered as the exception bits of the sse unit */
enum {
  QUADINVALID   = 1,
  QUADDIVBYZERO = 4,
  QUADOVERFLOW  = 8,
  QUADUNDERFLOW = 16,
  QUADINEXACT   = 32,
};

struct quadenv {
  int      round;
  unsigned flags;
};

/* a binary format: the widths of its exponent and of the fraction, and whether the one before the point is stored */
struct quadformat {
  int  expbits, fracbits;
  bool explicitone;
};

extern const struct quadformat __quadbinary32, __quadbinary64, __quadextended, __quadbinary128;

enum quadorder {
  QUADLESS    = -1,
  QUADEQUAL   = 0,
  QUADGREATER = 1,
  QUADUNORDERED,
};

struct quad    __quad_add(struct quad, struct quad, struct quadenv *);
struct quad    __quad_sub(struct quad, struct quad, struct quadenv *);
struct quad    __quad_mul(struct quad, struct quad, struct quadenv *);
struct quad    __quad_div(struct quad, struct quad, struct quadenv *);
/* signaling says a quiet nan is invalid too, as it is to < and >= */
enum quadorder __quad_compare(struct quad, struct quad, bool signaling, struct quadenv *);
bool           __quad_isnan(struct quad);

/* a value of another format, whose bits are the low ones, to binary128 and back */
struct quad __quad_extend(struct quad, const struct quadformat *, struct quadenv *);
struct quad __quad_truncate(struct quad, const struct quadformat *, struct quadenv *);

/* a 128 bit integer in two words */
struct quad __quad_fromint(struct quad, bool issigned, struct quadenv *);
/* truncated toward zero to an integer of width bits, and extended to 128 */
struct quad __quad_toint(struct quad, int width, bool issigned, struct quadenv *);

/* the binary128 value sig * 2^(exp - QUADPOINT), rounded. sig has its leading one at bit QUADPOINT, and
 * its lowest bit says that something was cut off below it */
enum { QUADPOINT = 115 };
struct quad __quad_round(bool negative, long exp, struct quad sig, struct quadenv *);

#endif
