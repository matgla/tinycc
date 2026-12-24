/* binary16 / bfloat16 arguments and results: SysV class SSE */
#include <stdarg.h>
#include <stdio.h>
typedef _Float16 h;
typedef __bf16 b;
typedef struct { h x; } H1;
typedef struct { h x, y, z; } H3;
typedef struct { h x; short s; } HS;
typedef struct { double d; h x; } DH;
typedef struct { int i; float f; h x; } IFH;
float add(h x, h y);
h conv(float x);
float mix(int i, h x, double d, h y, long l, float f, b z);
float many(h a, h b1, h c, h d, h e, h f, h g, h i, h j, int k, h l);
b bconv(float x);
float bval(b x);
H1 h1(H1 v, h k);
H3 h3(H3 v, h k);
HS hs(HS v, h k);
DH dh(DH v, h k);
IFH ifh(IFH v, h k);
_Complex _Float16 cx(_Complex _Float16 v, h k);
float va(int n, ...);
h ind(h (*f)(h, int), h x);
h half_const(void);
h *half_ptr(h *p, h v);
