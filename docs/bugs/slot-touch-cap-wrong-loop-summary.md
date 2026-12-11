# -Wlifetime slot check: past 8192 accesses of followed locals a loop is summarised as if the missing accesses did not exist

**Status:** open · **Severity:** correctness (false positive, depends on function size) · **Found:** 2026-12-03 (manual review of tcc_ir_slot_check) · **Reported by:** claude-sonnet-5-5

## Summary

`touch` lists every access to a followed local so that `sc_find_loops` can refuse to summarise a loop that reaches the array
other than at its index. At `SC_MAX_TOUCH` (8192) the prepass simply `continue`s (lines 12610, 12663): later accesses are not
recorded, loops over them are then summarised as exact, and a correct program gets reports. The caps list in
docs/static_analysis_todo.md does not name this one.

## Reproducer

`out/s_big.c` is `out/s_small.c` with 9000 `b.n = K;` statements added (each is an access to local `b`). Both:

```c
  char *?owned a[4] = undefined;
  ...
  for (int i = 0; i < 4; i++)
  {
    a[i] = malloc(4);
    if (i == 0)
      free(a[0]);          /* a[0] is reached inside the loop at a constant index */
  }
  free(a[1]); free(a[2]); free(a[3]);
```

```
$ armv8m-tcc -ccompat -Wlifetime -c -O0 out/s_small.c -o /dev/null      (no output, right)
$ armv8m-tcc -ccompat -Wlifetime -c -O0 out/s_big.c -o /dev/null        (same at -O2)
s_big.c:9020: warning: 'a[0]' may be freed twice
s_big.c:9026: warning: 'a[i]' leaks: it may still own memory at the end of its scope
```

## Root cause

source/ir/lifetime.c: tcc_ir_slot_check lines 12610-12611 and 12663 (`ntouch >= SC_MAX_TOUCH` : `continue` without a flag).

## Likely fix

On overflow set a flag and skip `sc_find_loops` altogether (no loop summaries: vague, nothing definite), or say once that the
function is too large to be followed.

Missing condition: a dropped access record must disable the loop summaries (or the local), never leave them standing.

**Fix complexity:** S
