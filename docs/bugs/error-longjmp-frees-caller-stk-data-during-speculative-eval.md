# `error_longjmp` frees caller `stk_data` buffers during `try_inline_const_eval` speculative parsing, causing double-free crash

**Status:** open · **Severity:** compiler crash (double free / use-after-free in `-O1`/`-O2`/`-Os`) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When `try_inline_const_eval` (`source/frontend/gen/inline/const_eval.c`) speculatively evaluates a call with `s1->fe_speculative = 1` inside a parser frame that holds a `stk_push` / `cstr_new_s` buffer (such as `asm_instr` in `source/frontend/tccasm.c`), a `tcc_error` inside the speculative parse jumps via `error_longjmp`. `error_longjmp` skips `tcc_recover_release` when `fe_speculative` is set, but still frees all `stk_data` buffers and zeroes `nb_stk_data`, freeing the caller's live buffer and causing a double free and `nb_stk_data` underflow when the caller resumes.

## Reproducer

`out/p1_const_eval_stk_free.c`:

```c
#include <stdio.h>
static inline int f(int x) { return *(const int *)&x; }
__attribute__((noinline)) int g(int a) {
  int r = a;
  __asm__ volatile("" : "+r"(r) : "r"(f(1)));
  return r;
}
int main(void) {
  printf("%d\n", g(42));
  return 0;
}
```

| compiler / level | output |
|---|---|
| `clang -O2`, `clang ASan+UBSan`, `gcc -O2` | compiles, prints `42` (rc 0) |
| `armv8m-tcc -O0` | compiles, prints `42` (rc 0) |
| `armv8m-tcc -O1`, `-O2`, `-Os` (judge `hit`) | `free(): double free detected in tcache 2` / `Aborted (core dumped)` (rc 134) |

## Root cause

Pass: none (frontend speculative constant evaluation / error unwinding).
- In `source/frontend/tccasm.c:3055`, `asm_instr` allocates `astr` via `cstr_new_s(&astr)` (pushing `&astr.data` onto `stk_data`) before calling `parse_asm_operands` (`tccasm.c:3076`).
- Parsing the input operand `f(1)` invokes `try_inline_const_eval` (`source/frontend/gen/inline/const_eval.c:397`), which sets `s1->fe_speculative = 1` and arms `s1->error_jmp_buf`.
- Evaluating `&x` on the constant parameter triggers `tcc_error("lvalue expected")` -> `error1` -> `error_longjmp` (`source/driver/libtcc.c:1797-1809`).
- `error_longjmp` checks `if (!s1->fe_speculative)` around `tcc_recover_release(s1)` (line 1803), but unconditionally executes `while (nb_stk_data) tcc_free(*(void **)stk_data[--nb_stk_data]);` (lines 1805-1806), freeing `astr.data` while `asm_instr` is still live. After `try_inline_const_eval` catches the `longjmp` and returns 0, `asm_instr` uses `astr.data` and calls `cstr_free_s(&astr)`, double-freeing `astr.data` and underflowing `nb_stk_data`.

Missing condition: `error_longjmp` must not free `stk_data` entries owned by outer non-speculative parser frames when `s1->fe_speculative` is set (and `try_inline_const_eval` should save `nb_stk_data` and unwind only entries pushed during speculation).

## Regression lock

none

## Likely fix

Save `int saved_nb_stk_data = nb_stk_data;` in `try_inline_const_eval` (`const_eval.c`) and unwind `while (nb_stk_data > saved_nb_stk_data) tcc_free(*(void **)stk_data[--nb_stk_data]);` in its `cleanup:` path, and guard lines 1805-1806 in `error_longjmp` (`source/driver/libtcc.c`) with `if (!s1->fe_speculative)`.

**Fix complexity:** S
