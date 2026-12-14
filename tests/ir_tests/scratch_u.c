__attribute__((noinline)) int hfun(int x, int y){ struct outer { int z; struct { int a, b; } in; } p = { x, { y, y+1 } }; int r; asm("ldr %0, %1" : "=r"(r) : "m"(p.in.b)); return r; }
