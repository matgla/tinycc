# `cpsid`/`cpsie` matches substring flags, accepts empty flags, and rejects uppercase flags

**Status:** open · **Severity:** accepts-invalid + rejects-valid assembly · **Found:** 2026-12-15 (local review of `arm_thumb_asm__asm_sym_here_11`) · **Reported by:** Antigravity

## Summary

`thumb_cps_opcode` parses `cpsid`/`cpsie` flags using case-sensitive `strchr(..., 'i')` and `strchr(..., 'f')` without rejecting unrecognized characters, empty flags, or uppercase `I`/`F`. As a result, invalid forms such as `cpsid foo`, `cpsid ifoo`, and bare `cpsid` assemble silently into `cpsid f` / `cpsid if` / UNPREDICTABLE `cpsid` (`0xb670`), while valid uppercase `cpsid I` / `cpsie F` are rejected.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -c`, `arm-none-eabi-objdump -d`, and `arm-none-eabi-as -march=armv8-m.main -mthumb`:

```c
void f_cps_bad(void)
{
    __asm__ volatile("cpsid foo");
    __asm__ volatile("cpsid");
}

void f_cps_upper(void)
{
    __asm__ volatile("cpsid I\n\tcpsie F\n\t");
}
```

- `armv8m-tcc -c` on `f_cps_bad`: exits `0` and emits `b671 (cpsid f)` for `cpsid foo` and `b670 (cpsid)` for bare `cpsid`; `arm-none-eabi-as` rejects both (`Error: unrecognized CPS flag` / `Error: missing CPS flags`).
- `armv8m-tcc -c` on `f_cps_upper`: exits `1` with `error: end of line expected`; `arm-none-eabi-as` and `clang` accept both (`b672`, `b661`).

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:2229-2256` (`thumb_cps_opcode`):

- Line 2236 only advances if `tok != '\n' && tok != ';'`, leaving `a_iflags = 0` when no flag operand is present.
- Lines 2241-2244 test `strchr(str, 'i')` and `strchr(str, 'f')` on the identifier token instead of checking every character case-insensitively (`'i'`/`'I'` and `'f'`/`'F'`, no duplicates or other letters) and requiring at least one flag bit (`a_iflags != 0`).

## Regression lock

none.

## Likely fix

Require a flag identifier token (erroring when missing), loop over every character in `get_tok_str(tok, NULL)` accepting only `'i'/'I'` and `'f'/'F'` without repeats/garbage, and call `tcc_error` otherwise.

**Fix complexity:** S
