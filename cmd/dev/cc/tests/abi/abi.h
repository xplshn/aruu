typedef int v4i __attribute__((vector_size(16)));
typedef float v4f __attribute__((vector_size(16)));
typedef long long v2l __attribute__((vector_size(16)));

v4i rv4i(v4i a);
v4f rv4f(v4f a);
v2l rv2l(v2l a);
int mixed(int a, v4i v, double d, v4f f, long b, v2l w, char c);
int many(v4i a, v4i b, v4i c, v4i d, v4i e, v4i f, v4i g, v4i h, v4i i, v4i j);
v4i pair(v4i a, int k, v4i b);

typedef int v8i __attribute__((vector_size(32)));

v8i rv8i(v8i a);
int stack8(int k, v8i a, v8i b, double d, v8i c, v8i e);

typedef int v16i __attribute__((vector_size(64)));
struct held4 {
	v4i v;
};
struct held8 {
	v8i v;
};

v16i rv16i(v16i a);
int straddle(v4i a, v4i b, v8i c, v4i d);
int held(int k, struct held4 a, int m, struct held8 b, int z);
struct held8 rheld(struct held8 a);

typedef int v2i __attribute__((vector_size(8)));
struct pairs {
	v2i x, y;
};
union word {
	v4i v;
	int i;
};
union quads {
	v4f v;
	float f[4];
};
union longs {
	v4i v;
	long long l[2];
};

struct held4 rheld4(struct held4 a);
int unions(union word a, union quads b, union longs c, struct pairs d, int k);
