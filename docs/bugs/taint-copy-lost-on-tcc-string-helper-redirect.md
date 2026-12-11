# -Wtainted-format misses a format copied by strcpy, strncpy, stpcpy, strncat or memmove: the call is redirected to a `__tcc_*` helper the copy table does not know

**Status:** open · **Severity:** diagnostic (missing warning, every level) · **Found:** 2026-12-09 (Opus verification of the Sonnet review of `tcc_ir_taint_note_call`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
taint.c's name table (`taint_known`, source/ir/taint.c:122-136) makes memcpy, memmove, strcpy, strncpy, stpcpy,
strcat, strncat, ... carry taint from their source to their destination, and `tcc_ir_taint_note_call` finds the row by
the callee's name (taint.c:168-182). With the builtins on (the default), the front end replaces a call of strcpy,
stpcpy, strncpy and strncat (source/frontend/gen/builtin/string.c:667-735, through `redirect_call_to_tcc_helper` at
:760) and of memmove (:622) with a call of `__tcc_strcpy`, `__tcc_stpcpy`, `__tcc_strncpy`, `__tcc_strncat` or
`__tcc_memmove`. No row has those names, so the copy is not followed: an untrusted buffer copied by one of these
functions and then used as a printf format gets no warning. memcpy, strcat and strdup are not redirected and work.

## Reproducer
```c
// diag: -Wtainted-format
#include <stdio.h>
#include <string.h>
int main(void)
{
  char in[32], a[32], b[32], c[32];
  if (!fgets(in, sizeof in, stdin))
    return 0;
  memcpy(a, in, sizeof a);
  printf(a); // expect-warning: untrusted input
  strcpy(b, in);
  printf(b); // expect-warning: untrusted input
  strncpy(c, in, sizeof c - 1);
  c[sizeof c - 1] = 0;
  printf(c); // expect-warning: untrusted input
  return 0;
}
```

| | warnings |
|---|---|
| expected (taint.c's own header comment: strcpy, strncpy "carry what they copy") | lines 10, 12, 15 |
| tcc -O0, -O1, -O2, -Os | line 10 only |
| tcc -O0 -fno-builtin | lines 10, 12, 15 |

The judge's verdict (pack `out/t1.c`) is `o0`. With `-fno-builtin` the object calls `strcpy`/`strncpy` (nm) and both
missing warnings appear, which shows the redirect is the cause. The same loss was seen with `strncat(a, in, 10)`,
`memmove(b, in, n)` and `stpcpy(c, in)` (calls to `__tcc_strncat`, `__tcc_memmove`, `__tcc_stpcpy` in the object).

## Root cause
Pass: none (front-end builtin redirect + IR taint check; not gated by TCC_DISABLE_PASS; `-fno-builtin` avoids it).
- source/frontend/gen/builtin/string.c:667-735, 760 and 622: the call is rewritten to a `__tcc_*` helper before the
  taint facts are taken from the callee.
- source/frontend/gen/builtin/call.c:582-589 (`redirect_call_to_tcc_helper`) and string.c:596, 623: the helper call
  gets a new call id; `tcc_ir_lt_copy_call` hands -Wlifetime the original call's facts ("-Wlifetime reads the helper
  call as the declared function's"), but nothing does the same for the taint record (`ir->taint_calls[call_id]`).
- source/ir/taint.c:168-182 (`tcc_ir_taint_note_call`): `strcmp(name, taint_known[i].name)` only knows the C names,
  so the helper call (if noted under its own name) gets no copy row either. Which of the two the IR walk actually
  reads for the new call id is an inference from the code; the `-fno-builtin` run shows the redirect is the cause.
Missing condition: the taint record of a call redirected to a `__tcc_` helper must follow it to the new call id (or
the helper must be looked up under the C name).

## Regression lock
none

## Likely fix
Copy the taint record next to `tcc_ir_lt_copy_call` (a `tcc_ir_taint_copy_call(ir, call_id, new_call_id)` in
`redirect_call_to_tcc_helper` and the two string.c sites), or add `__tcc_strcpy`, `__tcc_stpcpy`, `__tcc_strncpy`,
`__tcc_strncat`, `__tcc_memmove` rows (same dst/src as the C names) to `taint_known`.

**Fix complexity:** S
