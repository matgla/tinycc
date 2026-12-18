# `ir_opt_eval_stack_const_string` ignores non-NUL byte overwrites in the prologue, folding `strcpy` to the unmodified `.rodata` string

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `str_strcpy.c: strcpy_prepare`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When a local stack buffer is filled from a `.rodata` string (via `memcpy` or `BLOCK_COPY`) and then a non-NUL byte in the buffer is overwritten with a constant before `strcpy(dst, tmp)` in the straight-line prologue, `ir_opt_eval_stack_const_string` returns the original `.rodata` symbol without checking that the tracked bytes match it. `strcpy_prepare` and `strcpy_fold` then fold `strcpy(dst, tmp)` into `TCCIR_OP_BLOCK_COPY` from `.rodata`, dropping the modification.

## Reproducer

```c
#include <stdio.h>
#include <string.h>

__attribute__((noinline))
void f(void) {
  char dst[32];
  char tmp[32];
  memcpy(tmp, "hello world!", 13);
  tmp[0] = 'J';
  strcpy(dst, tmp);
  printf("%s\n", dst);
}

int main(void) {
  f();
  return 0;
}
```

| compiler / flags | output |
|---|---|
| gcc -O2, clang -O2, clang ASan+UBSan, tcc -O0 | `Jello world!` |
| tcc -O1, -O2, -Os | `hello world!` |
| tcc -O2, `TCC_DISABLE_PASS=ssa_string_fold` | `hello world!` |
| tcc -O2, `TCC_DISABLE_PASS=ssa_string_fold,ssa:const_string_fold` | `Jello world!` |

Program: `out/p9_stack_src_modified.c` (judge `hit`).

## Root cause

Before `ssa_string_fold` (flat) and `ssa:const_string_fold` (SSA):
```
0000: PARAM0[call_0] Addr[StackLoc[-72]]
0001: PARAM1[call_0] GlobalSym(268435458)
0002: PARAM2[call_0] #13
0003: CALL GlobalSym(1637) --> VReg?
0004: StackLoc[-72] <-- #74 [STORE]
0007: PARAM0[call_2] Addr[StackLoc[-36]]
0008: PARAM1[call_2] Addr[StackLoc[-72]]
0009: CALL GlobalSym(1706) --> VReg?
```

After `ssa_string_fold`:
```
0009: StackLoc[-36] <-- GlobalSym(268435458) BLOCK_COPY #13 [BLOCK_COPY]
```

Pass: `ssa_string_fold` and `ssa:const_string_fold` (`source/opt/ssa/string/str_strcpy.c: strcpy_prepare` line 51 calling `source/opt/util/const_string_eval.c: ir_opt_eval_stack_const_string`, lines 720-766).

`sb_scan_forward` records `cover` from `memcpy(tmp, "hello world!", 13)` and then updates `bytes[0] = 'J'` for the `STORE` at instruction `0004`, leaving `cover` pointing at `"hello world!"` and `len == 12`. `ir_opt_eval_stack_const_string` (lines 757-761) then checks only `strlen(str) == len` (`12 == 12`) and `cover.rel + cover.size >= len + 1` (`13 >= 13`), never checking that the tracked bytes `bytes[0..len]` match `str[0..len]`.

Missing condition: every byte in `[0, len]` of the `.rodata` string `str` must equal the byte recorded by `sb_scan_forward` for the stack buffer (no intervening `STORE` or `memset` overwrote a non-NUL byte with a different value).

## Regression lock

none

## Likely fix

Have `sb_scan_forward` expose the tracked `bytes[0..SB_TRACK_MAX]` (or return a pointer/copy to `ir_opt_eval_stack_const_string`) and reject in `ir_opt_eval_stack_const_string` unless `memcmp(bytes, str, (size_t)len + 1) == 0` (or invalidate `cover.valid` in `sb_apply` whenever a `STORE` / `memset` writes a byte inside `cover` that differs from `cover.src`).

**Fix complexity:** S
