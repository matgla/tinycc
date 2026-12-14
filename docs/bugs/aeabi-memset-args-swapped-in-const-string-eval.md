# const_string_eval reads `__aeabi_memset(dst, n, c)` as `memset(dst, c, n)` and folds strlen of a buffer it did not zero

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-09 (Sonnet review of `ir_opt_is_memset_like_name`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ir_opt_is_memset_like_name` accepts `__aeabi_memset`, `__aeabi_memset4` and `__aeabi_memset8`, and `sb_apply` then
reads parameter 1 as the fill and parameter 2 as the length. The EABI routines take `(dst, n, c)`: length second,
fill third. Other passes (block_copy_init.c:175, mem_inline.c:62, small_global_memset_to_store.c:75) already swap.
With a count that is the other call's fill the byte map records the wrong writes, and `strlen` folds to a constant
the buffer does not have.

## Reproducer
`out/ms1.c` (declare `__aeabi_memset` extern; it is a real EABI routine, so the call is valid on ARM):
```c
extern void __aeabi_memset(void *d, size_t n, int c);
__attribute__((noinline)) int f(int k)
{
  char buf[16];
  buf[0]='a'; buf[1]='b'; buf[2]='c'; buf[3]='d'; buf[4]='e'; buf[5]='f'; buf[6]=0;
  __aeabi_memset(buf, 6, 0);        /* zeroes 6 bytes */
  return (int)strlen(buf) + k;      /* 0 */
}
```
Judge: `hit` (the program states `// expect: 0`: no host has `__aeabi_memset`).

| build | output |
|---|---|
| expected, tcc -O0 | `0` |
| tcc -O1, -O2, -Os | `6` |
| tcc -O1 with `TCC_DISABLE_PASS=ssa_string_fold` | `0` |

irexec names ssa_string_fold too. The fold read the call as fill=6, n=0: it wrote nothing, so the map still said
"abcdef\0" (inference from the code; the disabling run shows the pass).

## Root cause
Pass: ssa_string_fold. source/opt/util/const_string_eval.c: `ir_opt_is_memset_like_name` (lines 190-193) lets the `__aeabi_memset*` names into
the memset branch of `sb_apply` (lines 412-428), which takes `src` = param 1 as `fill` and `len_op` = param 2 as `n`
for every name. Missing condition: for the `__aeabi_memset*` names, param 1 is the length and param 2 the fill.

## Regression lock
none

## Likely fix
In `sb_apply`, take the size and fill indices from `ir_opt_memset_params(name, &size_idx, &fill_idx)`
(source/opt/util/purity.c:34), which knows both orders for `memset` and `__aeabi_memset` (extend it to
`__aeabi_memset4`/`__aeabi_memset8`, or drop those two names from `ir_opt_is_memset_like_name`).
Or drop the `__aeabi_memset*` names from `ir_opt_is_memset_like_name` so the call stops the scan.

**Fix complexity:** S
