# String builtin folds read the unrelocated bytes of a const object that holds a pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_funcall_opt_string_builtins`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`try_get_constant_string` lets `memcmp` / `strlen` / `memchr` fold on any read-only object with an initializer. When
the bytes read are a pointer field, the section holds only the relocation addend (0), not the address the linker will
write, so the fold computes with zeros.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
char one = 1;
char two = 2;
struct S { char *p; int zero; };
static const struct S s = { &two, 0 };
__attribute__((noinline)) int first(const void *p) { return *(const unsigned char *)p; }
__attribute__((noinline)) int f(void) { return memcmp(&s, "", 1) == 0; }
__attribute__((noinline)) int g(void) { return strlen((const char *)&s) == 0; }
__attribute__((noinline)) int h(void) { return memchr(&s, 0, 1) != 0; }
int main(void) {
  int b = first(&s) == 0;
  int a = f(); printf("%d\n", a == b);
  int c = g(); printf("%d\n", c == b);
  int d = h(); printf("%d\n", d == b);
  return 0; }
```
(each fold is compared with the byte read at run time, so the expected output is `1` whatever the address is)

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1` / `1` / `1` |
| tcc -O0, -O1, -O2, -Os | `0` / `0` / `0` |

## Root cause
Pass: none (front end, every level).
source/frontend/gen/builtin/string.c:29-88 (`try_get_constant_string`) checks the section is not writable, the symbol
size and offset, then returns `sec->data + offset`; it never looks at `sec->reloc`. Used for the folds at string.c:453
(strlen), 485 (memcmp) and 545 (memchr). The `*&g` fold in expr/indir.c:124-134 does skip relocated words.
Missing condition: no relocation overlaps the bytes that are read.

## Regression lock
none

## Likely fix
In `try_get_constant_string` walk `sec->reloc` as expr/indir.c:124-134 does and return NULL (or cut `remaining`) when a
relocation falls inside the range.

**Fix complexity:** S
