# asm goto: a label referenced by number (%lN) is numbered without the hidden input of each "+" operand, GCC's %l2 is refused

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-15 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC numbers the goto labels of an `asm goto` after all outputs, all inputs, and one hidden input for every `"+"`
(read-write) output: with one `"+r"` output and no explicit inputs the first label is `%l2`. tcc numbers it
`nb_outputs + nb_inputs` (here `%l1`) and refuses `%l2` with `invalid operand reference after %`. GCC in turn
refuses tcc's `%l1` (`'%l' operand isn't a label`), so no numbered label reference works in both compilers when the
statement has a `"+"` output.

## Reproducer
`out/e4.c`; ARM asm, output stated:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  __asm__ goto("adds %0, %0, #1\n cmp %0, #10\n bgt %l2" : "+r"(x) : : "cc" : big);
  return x;
big:
  return 100;
}
int main(void) { int a = f(5); printf("%d %d\n", a, f(50)); return 0; }
```

| | output |
|---|---|
| stated; arm-none-eabi-gcc 15.2 -O1 compiles it (`bgt` to `big`) | `6 100` |
| tcc -O0, -O1, -O2, -Os | `e4.c:5: error: invalid operand reference after %` |
| same program with `%l1`: arm-none-eabi-gcc | `error: invalid 'asm': '%l' operand isn't a label` |
| same program with `%l1`: tcc -O0 | compiles (`bgt.w` to the label's output stub) |

Judge verdict `error` (e4.c). The `%l1` rows: compiled by hand (gcc -c, tcc -O0 -c and objdump).

## Root cause
Pass: none (front end).
source/frontend/tccasm.c: the labels are stored at `operands[nb_operands + k]` (asm_instr 3092), right after the
written operands; `asm_check_operands` (2730-2748) and `subst_asm_operands` (2660-2689, via `find_constraint` 2613)
resolve `%lN` as index N into that array. A `"+"` output has no array slot for its hidden input, so every label
index is one lower than GCC's per `"+"` output.

Missing condition: a label's number counts one extra operand for each read-write (`+`) output.

## Regression lock
none

## Likely fix
When resolving a numeric operand reference with the `l` modifier (and for numbers past the inputs), subtract the
count of `+` outputs before indexing, i.e. map GCC numbering `nout + nin + nplus + k` to `nb_operands + k`. Plain
`%N` for explicit inputs needs no change (GCC appends the hidden inputs after them).

**Fix complexity:** S
