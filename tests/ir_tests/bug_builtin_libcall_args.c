/* docs/bugs: string-builtin-args-not-converted */
#include <stdio.h>
char buf[16], b2[16];
__attribute__((noinline)) void ms(long long c){ __builtin_memset(buf, c, 3); }
__attribute__((noinline)) void sc(const char *s, long long c){ const char *p = __builtin_strchr(s, c); printf("[%s]\n", p ? p : "(null)"); }
__attribute__((noinline)) void nc(long long n){ __builtin_strncpy(b2, "abcdef", n); __builtin_memcpy(b2 + 8, "xy", n); __builtin_memmove(b2 + 4, b2, n); }
__attribute__((noinline)) int cm(long long n){ return __builtin_memcmp("abc", "abd", n) < 0 ? __builtin_strncmp("a", "a", n) + 10 : 0; }
__attribute__((noinline)) int sp(unsigned char c){ const void *p = __builtin_memchr("hello", c, 5LL); return p ? (int)__builtin_strnlen(p, 99LL) : -1; }
__attribute__((noinline)) void bz(long long n){ __builtin_bzero(b2, n); }
int main(void){ ms('a'); printf("[%s]\n", buf); sc("xyzw", 'z'); nc(2); printf("%s %s %s\n", b2, b2+4, b2+8); printf("%d %d\n", cm(3), sp('l')); bz(1); printf("%d %d\n", b2[0], b2[1]); return 0; }
