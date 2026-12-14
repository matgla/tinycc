__attribute__((noinline)) int st(int x, int y){ struct { int a, b; } p = { x, y }; int r; __asm__("ldr %0, %1" : "=r"(r) : "m"(p.a)); return r; }
__attribute__((noinline)) int sc(int x){ int q = x*2; int r; __asm__("ldr %0, %1" : "=r"(r) : "m"(q)); return r; }
__attribute__((noinline)) int ar(int x){ int buf[2]; buf[1] = x; int r; __asm__("ldr %0, %1" : "=r"(r) : "m"(buf[1])); return r; }
__attribute__((noinline)) int rw(int x, int y){ struct { int a, b; } p = { x, y }; __asm__("ldr r0, %0" : "+m"(p.a) : : "r0"); return p.a; }
__attribute__((noinline)) int wm(int x){ struct { int a, b; } p = { x, 2 }; __asm__("mov r0, %1\n\tstr r0, %0" : "=m"(p.b) : "r"(7) : "r0"); return p.b; }
