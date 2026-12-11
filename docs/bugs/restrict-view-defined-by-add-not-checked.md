# -Wlifetime: a restrict view defined by an ADD (`r = buf + i`, `r = r + 1`, `r++`, `r += 1`) is silently not checked

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `tcc_ir_restrict_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tcc_ir_restrict_check` (source/ir/lifetime.c) reports "'buf' is reached directly while 'r', a restrict borrow of it,
is still in use" when `buf` is written while `r` is live. When any definition of `r` is an ADD or SUB instruction it
drops `r` with no message: `r = buf + i` with a variable index (any index expression that is not folded to a constant),
and every advance of `r` itself (`r = r + 1`, `r = r + i`, `r++`, `r += 1`).

## Reproducer
```c
#pragma yasc
// diag: -Wlifetime
int main(void) { return 0; }
int f(int x)
{
  int buf[4] = {0};
  int *@(restrict, view) r = buf + 1;
  r = r + 1;
  buf[0] = x;  // expect-error: reached directly
  return r[0];
}
int g(int x, int i)
{
  int buf[4] = {0};
  int *@(restrict, view) r = buf + i;
  buf[0] = x;  // expect-error: reached directly
  return r[0];
}
```

`armv8m-tcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wlifetime -c` (judge verdict `o0` for pack programs c1.c,
b3.c, b2.c):

| definition of r | expected | tcc -O0, -O1, -O2, -Os |
|---|---|---|
| `r = buf;`, `r = buf + 1;`, `r = 1 + buf;`, `r = buf + 4 - 3;` | error | error |
| `r = buf + 1; r = r + 1;` (c1.c f) | error | nothing |
| `r = buf; r = r + i;` (c1.c g) | error | nothing |
| `r = buf; r += 1;` / `r++;` (b3.c f, g) | error | nothing |
| `r = buf + x;`, `x + buf`, `&buf[x]`, `buf + (x + 1)`, the long index of b2.c f | error | nothing |

## Root cause
Pass: none (diagnostic, -Wlifetime).
Raw IR of `r = buf + x` and of `r = buf + 1; r = r + 1`:
```
0004: T0 <-- P0 SHL #2                    0004: V0 <-- Addr[StackLoc[-12]] [ASSIGN]
0005: V0 <-- Addr[StackLoc[-16]] ADD T0   0005: V0 <-- V0 ADD #4
```
source/ir/lifetime.c:10897-10904: the source of `r` is looked up only for an ASSIGN, LEA or LOAD definition
(`rs_source`); any other definition, an ADD or SUB among them, gives `k = -1`, which sets `ok = 0` and skips `r`
entirely (10906). `rs_source` itself follows ADD/SUB through temps, but is never called for an ADD that defines `r`.
For `r = r + k` it would return `r`'s own vreg, which differs from the key of `r`'s first definition.
Missing condition: a definition of `r` by ADD/SUB of a pointer and an offset keeps the pointer operand's source; one
whose pointer operand is `r` itself keeps `r`'s source.

## Regression lock
none

## Likely fix
In the definition loop, for TCCIR_OP_ADD/SUB: if the pointer operand is `r` itself, `continue` without touching
`key`/`ok`; otherwise call `rs_source` on the pointer operand (the address side of the ADD, as `rs_source` picks it).

**Fix complexity:** S
