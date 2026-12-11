# `&&L` before an `asm goto` that names `L`: the asm-goto label `LG.N` stays undefined, the link fails

**Status:** open · **Severity:** rejects valid program (link error) · **Found:** 2026-12-10 (Sonnet review of `tcc_ir_cfg_build`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

When a function takes the address of a label (`&&L`) and a later `asm goto` names the same label, the branch of the asm
goes to the asm name `LG.1`, which is never defined: `tcc: error: undefined symbol 'LG.1'` at every level. The same
function with the `&&L` written after the `asm goto` links and runs, and so does the function without `&&L`.

## Reproducer (`out/ag6.c`; `out/ag5.c` puts `&&L` in a one-element table)

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x) {
  void *t = &&L;
  int r = x;
  __asm__ goto("cmp %0, #5\n\tbgt %l[L]" :: "r"(x) : "cc" : L);
  r += 10;
  if (x == 0) goto *t;
  return r;
L:
  r *= 3;
  return r;
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(2)); printf("%d\n", f(9)); return 0; }
```

| | result |
|---|---|
| expected (arm-none-eabi-gcc compiles and links it) | `30` `12` `27` |
| tcc -O0, -O1, -O2 | link error `tcc: error: undefined symbol 'LG.1'` (judge verdict `error`); the object has `U LG.1` and a defined local `L` |

The `&&L` moved after the `asm goto` (otherwise the same function): links, no `LG.1` in the object. `out/ag7.c`
(no `asm goto`): `same`.

## Root cause

Pass: none (front end). From reading the source, consistent with the order dependence above:
`source/frontend/gen/expr/primary.c:1981-1982`: `&&L` marks the label with `s->c = -3` (LABEL_ADDR_TAKEN, the ELF
symbol is made after code generation). `source/frontend/tccasm.c:2091-2093`, the `asm goto` label operand: 
`if (!csym->c) put_extern_sym2(...)` is skipped for `c == -3`, and `get_asm_sym(asmname, csym)` copies the `-3` into
the asm label `LG.N` (`tccasm.c:167-176`), which is then emitted as an undefined global instead of the label's symbol.
When the `asm goto` comes first, `put_extern_sym2` gives the label a real symbol and the `&&L` path keeps it (`if (s->c <= 0)`).

Missing condition: the asm-goto operand path must treat the LABEL_ADDR_TAKEN marker (`c < 0`) like "no ELF symbol
yet", and `LG.N` must resolve to the label's symbol defined at `L:`.

## Regression lock

none

## Likely fix

In the asm-goto label loop (tccasm.c:2091) test `csym->c <= 0` and keep the address-taken state for the IR layer, or
let the deferred label-address definition also define/alias the `LG.N` asm labels that point at the label.

**Fix complexity:** S
