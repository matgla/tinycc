# A static initializer `&a[3] + -1` (negative constant offset from a symbol) is refused as "not constant"

**Status:** open · **Severity:** rejects-valid · **Found:** 2026-12-13 (Sonnet review of `gen_op_impl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An address constant plus or minus a negative integer constant expression is a constant expression (C11 6.6p9), but tcc
refuses it in a static initializer. `p + n` is built as `n * sizeof` in unsigned `size_t`, so `-1` arrives in
`gen_opic` as `0xFFFFFFFC`. The symbol-plus-constant case adds it to the addend in 64 bits, finds
`(int)l2 != l2`, and emits a run-time add instead.

## Reproducer
`out/v1.c`:
```c
#include <stdio.h>
static int a[8] = {10, 11, 12, 13, 14, 15, 16, 17};
static int *p = &a[3] + -1;
int main(void)
{
  printf("%d\n", *p);
  return 0;
}
```

| build | result |
|---|---|
| gcc, clang (-m32) | compiles, prints `12` |
| tcc, every level | `error: initializer element is not constant` |

Refused the same way: `a + 3 + -1` (`out/w1.c`), `-1 + &a[5]` (`out/w2.c`), `&a[5] - -1` (`out/w3.c`), and a
block-scope `static char *p = &s[4] + -2;` (`out/w4.c`). Accepted: `&a[3] - 1`.

## Root cause
`source/frontend/gen/op/op.c:gen_op_impl`, the pointer +/- integer branch (`vpush_type_size`, `gen_op('*')`,
`gen_opic(op)`): the byte offset keeps the unsigned type of `size_t`. In `source/frontend/gen/op/int.c:gen_opic`, the
"symbol + constant" case takes `l2` zero-extended from 32 bits.

Missing condition: a pointer offset must be read as a signed value of pointer width before it is added to a symbol's
addend.

**Fix complexity:** S

## Regression lock
none

## Likely fix
In the symbol + constant case of `gen_opic`, when `PTR_SIZE == 4` and the left operand is an address, sign-extend
`l2` from 32 bits before negating and adding it; or convert the product to `ptrdiff_t` in `gen_op_impl` before
`gen_opic`.
