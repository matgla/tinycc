__attribute__((noinline)) int sc(int x, int y){ int q = y; int r; __asm__("ldr %0, %1" : "=r"(r) : "m"(q)); return r; }
__attribute__((noinline)) int ar(int x, int y){ int buf[2]; buf[1] = y; int r; __asm__("ldr %0, %1" : "=r"(r) : "m"(buf[1])); return r; }
