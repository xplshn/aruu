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
