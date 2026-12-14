# A static initializer confuses a string's or compound literal's address with its contents (`(uintptr_t)"hello"`, `(char *){"abc"}`)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `init_putv`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a static initializer, a value that refers to an anonymous symbol (a string literal or a file-scope compound
literal) is treated by its type alone: a non-pointer type means "copy the literal's bytes", a pointer type means
"store its address". Both directions go wrong:
- `(uintptr_t)"hello"` and `(uintptr_t)&(int){5}` mean the address, but have integer type, so the literal's bytes are
  copied (`s` holds `"hell"` = 0x6c6c6568).
- `(char *){"abc"}` and `(int *){&x}` mean the literal's value (a pointer stored in it), but have pointer type, so the
  literal's own address is stored.

## Reproducer
```c
#include <stdio.h>
#include <stdint.h>
static uintptr_t s = (uintptr_t)"hello";
__attribute__((noinline)) static void show(uintptr_t v) { printf("%s\n", (const char *)v); }
int main(void) { printf("%d\n", s != 0x6c6c6568u); show(s); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1` `hello` |
| tcc -O0, -O1 | `0`, then HardFault reading 0x6C6C6568 (BFAR) |

Judge verdict `o0` (out/a.c); -O0 and -O1 run on QEMU through `tcc_run`. The pointer direction, out/h.c (judge `o0`):

```c
#include <stdio.h>
#include <stdint.h>
int x = 7;
static char *q = (char *){"abc"};
static int *r = (int *){&x};
static uintptr_t t[1] = { (uintptr_t)&(int){5} };
int main(void) { printf("%s\n", q); printf("%d\n", *r); printf("%d\n", *(int *)t[0]); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `abc` `7` `5` |
| tcc -O0 | `@P` `-2147483648` `756023297` |
| tcc -O1 | (empty) `-2147483648` `756023297` |

## Root cause
Pass: none (front end, static initializers, every level).
source/frontend/gen/init/initializer.c:init_putv, lines 1151-1162: the test for "copy the compound literal's bytes"
is `VT_SYM|VT_CONST`, an anonymous symbol, and `(vtop->type.t & VT_BTYPE) != VT_PTR`; the bytes are copied at 1171
(`memmove(ptr, ssec->data + base, size)`). The comment at 1152-1161 records that `&sym`/`"string"` and an lvalue
compound literal look the same on vtop there; `VT_LVAL` is not tested. A non-pointer address (a.c, `t[0]`) takes the
copy; a pointer-typed literal value (`q`, `r`) takes the address path (1240 on).

Missing condition: copy the literal's bytes exactly when the value is the literal object itself (an lvalue), store the
address exactly when it is an address, whatever the type.

## Regression lock
none

## Likely fix
Decide on `vtop->r & VT_LVAL` (keep the lvalue mark of a compound literal until init_putv, or have `gen_assign_cast`
/ the cast of an address to an integer drop it), not on the pointer type.

**Fix complexity:** M
