# x86_64 inline asm rejects a matching constraint in a non-first alternative (`"r,0"`)

**Status:** open · **Severity:** correctness (rejects-valid) · **Found:** 2026-12-16 (group review of `x86_64_asm__get_reg_shift_16`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`x86_64-tcc` rejects a valid GCC multi-alternative inline asm constraint where a matching operand reference (`0` or `[name]`) appears after the first alternative, such as `"r,0"`. `asm_check_constraints` only checks `isnum(*str) || *str == '['` at the beginning of the whole constraint string and passes any other constraint string verbatim to `constraint_priority`, which errors with `unknown constraint '0'` (or `'['`).

## Reproducer

`out/asm_alt_match.c`:

```c
#include <stdio.h>

__attribute__((noinline)) int asm_alt_match(int a) {
  int r;
  __asm__ volatile("movl %1, %0\n\taddl $1, %0" : "=r,r"(r) : "r,0"(a));
  return r;
}

int main(void) {
  printf("%d\n", asm_alt_match(41));
  return 0;
}
```

- Hosts (`clang -O2`, `gcc -O2`, and `clang -O0 -fsanitize=undefined,address`): compile cleanly and print `42` (exit `0`).
- `x86_64-tcc -ccompat -w -O0` / `-O1` / `-O2` / `-Os`: `asm_alt_match.c:5: error: unknown constraint '0'` (exit `1`; judge verdict `error`).

## Root cause

Pass: none (front-end / x86_64 inline asm constraint validation).

In `source/backend/arch/x86_64/x86_64-asm.c:asm_check_constraints` (lines 1315–1322):

```c
        str = skip_constraint_modifiers(str);
        if (isnum(*str) || *str == '[') {
            int k = find_constraint(operands, nb_operands, str, NULL);
            if ((unsigned)k >= i || i < nb_outputs)
                tcc_error("invalid reference in constraint %d ('%s')", i, str);
            if (referenced[k]++)
                tcc_error("cannot reference twice the same operand");
        } else
            constraint_priority(str);
```

And symmetrically in `asm_compute_constraints` (lines 1351–1366): both functions only recognize a matching constraint (`isnum(*str) || *str == '['`) at the start of `str` (after `skip_constraint_modifiers`). When a matching constraint appears in a later comma-separated alternative (`"r,0"`, `"m,0"`, `"r,[out]"`), the `else` branch calls `constraint_priority(str)` on the entire string, which has no case for digits or `[` and calls `tcc_error("unknown constraint '%c'", c)` at line 1257. (Notice `source/backend/arch/arm/thumb/arm-thumb-asm.c:asm_check_constraints` at line 925 has the same check.)

Missing condition: each comma-separated alternative of a constraint string must be checked individually for a matching reference (`digit` or `[id]`) before calling `constraint_priority` on non-matching constraint letters.

## Regression lock

none

## Likely fix

Split or iterate the constraint string by `,` alternatives in `asm_check_constraints` (and handle alternative selection / per-alternative matching in `asm_compute_constraints`), validating each matching alternative with `find_constraint` and passing only non-matching alternatives to `constraint_priority`.

**Fix complexity:** M
