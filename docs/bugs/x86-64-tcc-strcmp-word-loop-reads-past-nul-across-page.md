# x86_64: `__tcc_strcmp` aligns to 4 but loads 8-byte words, reads past the NUL into the next page and faults

**Status:** open · **Severity:** correctness (runtime library crash) · **Found:** 2026-12-11 (Sonnet review of `__tcc_strcmp`) · **Reported by:** Sonnet 5.5 (Claude Code) (suspicion), claude-opus-5-5 (program and verification)

## Summary
x86_64-tcc lowers `strcmp(a, b)` to `__tcc_strcmp` (source/frontend/gen/builtin/string.c:661), which comes from
lib/builtin.c (in x86_64-libtcc1.a: `OBJ-x86_64` includes builtin.o). Its word loop aligns the pointers to 4
(`& 3`, lines 707 and 710) but loads `unsigned long` words, 8 bytes on LP64. A word load at an address that is
4 mod 8 spans an 8-byte boundary, and so a page boundary when the string's NUL is in the last 4 bytes of a page:
a valid strcmp of two NUL-terminated strings segfaults. The load is also misaligned for `unsigned long` (UB in the
library itself). ARM is not affected (the function is `#if !defined(__arm__)`; ARM uses lib/arm_string.S).

## Reproducer
`repro_x86_64_strcmp.c` in the pack:
```c
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
__attribute__((noinline)) int cmp(const char *a, const char *b) { return strcmp(a, b); }
int main(void)
{
  char *p = mmap(0, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) return 2;
  mprotect(p + 4096, 4096, PROT_NONE);
  char *s1 = p + 4091;
  memcpy(s1, "abcd", 5);           /* NUL at p+4095, the page's last byte */
  static char b2[64] __attribute__((aligned(8)));
  char *s2 = b2 + 3;               /* same alignment mod 8 as s1 */
  memcpy(s2, "abcd", 5);
  printf("%d\n", cmp(s1, s2));
  return 0;
}
```
| compiler | result |
|---|---|
| gcc -O1 (host x86_64, glibc strcmp) | `0` |
| x86_64-tcc -O0 | SIGSEGV (rc 139) |
| x86_64-tcc -O1 | SIGSEGV (rc 139) |
| gcc -O0, the program calling lib/builtin.c's `__tcc_strcmp` compiled by gcc | SIGSEGV (rc 139) |

gdb on the x86_64-tcc -O1 binary: the fault is `mov (%rax),%r11` with rax = ...7ffc (page offset 0xffc, 4 mod 8),
the first word load `a = w1[0]` (line 726) after p1 advanced past the first byte to p+4092.

The judge cannot run this (it judges lib/builtin.c on armv8m-tcc, where the function is compiled out); run with
`review_pipeline.tcc_run_x86`.

Same pattern, also crashes: `__tcc_strcpy` (lib/builtin.c:976, `& 3` alignment then `unsigned long` loads at 993/996):
`repro_x86_64_strcpy.c` (strcpy from a 4-mod-8 source whose NUL is the page's last byte) gives rc 139 with x86_64-tcc
-O1 (the object calls `__tcc_strcpy`), `abc` with gcc. `__tcc_strlen` is excluded on x86_64 (x86_64_vsum.S).

## Root cause
Pass: none (runtime library, lib/builtin.c).
lib/builtin.c:707,710 (`__tcc_strcmp`) and 980,983 (`__tcc_strcpy`): the alignment test and loop use the constant 3,
while the words read are `sizeof(unsigned long)` bytes (the masks at lines 21-24 were already made LP64-aware).

Missing condition: the word loop must start only at an address aligned to `sizeof(unsigned long)`, so that an aligned
word never crosses a page boundary.

## Regression lock
none

## Likely fix
Use `(sizeof(unsigned long) - 1)` instead of `3` in the shared-alignment test and the byte-alignment loops of
`__tcc_strcmp` and `__tcc_strcpy` (or `uintptr_t` masks), so p1/s are 8-aligned on LP64 before the word loop.

**Fix complexity:** S
