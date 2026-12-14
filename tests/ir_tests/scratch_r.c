__attribute__((noinline)) int cfun(int x){ struct {int a,b;} p = {1,2}; int *q = &p.b; *q = x; int r; asm("ldr %0, %1" : "=r"(r) : "m"(*q)); return r; }
__attribute__((noinline)) int hfun(int x, int y){ struct outer { int z; struct { int a, b; } in; } p = { x, { y, y+1 } }; int r; asm("ldr %0, %1" : "=r"(r) : "m"(p.in.b)); return r; }
