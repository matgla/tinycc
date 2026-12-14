# Computed-goto program miscompiled at -O1: `f(1)` returns the first-label value instead of the `skip`-label value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (local review pipeline) · **Reported by:** qwen3.8-flash-next (report, analysis) + qwen4-35b-a3b (reproducer)

## Summary

At `-O1`, `-O2`, and `-Os`, the program prints:

```text
4713 4713
```

The correct output, produced by GCC, Clang with ASan/UBSan, and `tcc -O0`, is:

```text
4713 52
```

The second call, `f(1)`, is intended to execute:

```c
goto *targets[1];
```

where `targets[1]` is `&&skip`, bypassing:

```c
first:
    a = g + 1;
```

The wrong output shows that the optimized program behaves as if the `first` label was executed, or as if `a` was initialized from `g + 1`, for the `x == 1` path.

The reviewer’s hypothesis that the defect is caused by `gdcse_apply` inserting a global load before a hidden computed-goto entry is not supported by the provided evidence. Disabling `global_deref_cse` and all gated variants of that pass does not make `-O1` correct. No IR dump is available for this function, so the actual pass behavior cannot be observed.

## Reproducer

Program:

```c
// target: gdcse_apply - condition 2 - computed-goto entry reaches later use without first
#include <stdio.h>

static int g = 0x1234;

__attribute__((noinline)) int f(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}

int main(void)
{
    printf("%d %d\n", f(0), f(1));
    return 0;
}
```

Correct output:

```text
4713 52
```

Produced by:

```text
gcc
clang with ASan/UBSan
tcc -O0
```

Wrong output:

```text
4713 4713
```

Produced by:

```text
tcc -O1
tcc -O2
tcc -Os
```

Expected semantics:

- `f(0)` does not take the computed goto, falls through `first`, sets `a = g + 1 = 4661`, then `b = g & 0xff = 52`, returning `4713`.
- `f(1)` takes `goto *targets[1]`, which is `&&skip`, bypasses `first`, leaves `a = 0`, then `b = 52`, returning `52`.

IR evidence:

- The provided front-end IR dump is:

  ```text
  (irexec cannot run this function)
  ```

- The provided post-pass IR dump is:

  ```text
  (none)
  ```

Therefore no actual IR lines seen or left by `global_deref_cse` can be shown from the supplied dumps.

## Root cause

Not established from the provided code.

The only optimizer code shown is:

```text
source/opt/flat/memory/global_deref_cse.c:gdcse_apply
```

with the relevant guard at line 218:

```c
if (ir->compact_instructions[first].is_jump_target)
    return 0;
```

That guard checks only whether the first recorded use is itself a jump target. However, the reproducer remains wrong when the pass is disabled:

```text
TCC_DISABLE_PASS=global_deref_cse -O1: still wrong: '4713 4713\n'
TCC_DISABLE_PASS=ra:global_deref_cse -O1: still wrong: '4713 4713\n'
TCC_DISABLE_PASS=ssa:global_deref_cse -O1: still wrong: '4713 4713\n'
TCC_DISABLE_PASS=flat:global_deref_cse -O1: still wrong: '4713 4713\n'
TCC_DISABLE_PASS=<every gated pass> -O1: still wrong: '4713 4713\n'
```

So the shown `gdcse_apply` code cannot be the deciding cause of this miscompile. The reviewer’s Path 1 claim that `gdcse_apply` materializes a temp before a hidden computed-goto entry is not supported by the provided evidence: no IR shows the pass ran, and disabling the pass does not fix the output.

Missing condition: the unshown computed-goto lowering must preserve the selected target address (`targets[1]`, i.e. `&&skip`) and mark the landing instruction as a jump target/CFG entry; this condition is not visible in the provided code.

What must be checked in code not shown:

- The front-end or IR-builder lowering of:

  ```c
  void *targets[2] = { &&first, &&skip };
  goto *targets[1];
  ```

- Whether the target index is preserved correctly and the jump actually targets `&&skip`.
- Whether the instruction at `skip` is marked as a jump target or otherwise represented as a CFG entry point.
- Whether any later optimizer or codegen path assumes that `first` dominates `skip` because the computed-goto entry was not represented.

## Regression lock

None.

## Likely fix

1. Primary: locate the computed-goto lowering in the front end or IR builder, which is not shown, and verify that `goto *targets[1]` is lowered to the address selected by `targets[1]` and that the landing block is marked as a jump target/CFG entry. Fix the target selection or target marking if it is wrong.

   Cost: small if this is a single target-index or flag-setting bug; medium if computed-goto CFG reconstruction is involved.

2. Secondary, only if future IR dumps show that an optimizer ignores unmarked computed-goto entries: add a CFG reachability check before materializing CSE entries in `global_deref_cse`, around `gdcse_apply` line 218 or the driver’s region-flush logic, so a later use reachable through an unmarked entry is not rewritten.

   Cost: medium.

Not verified (no compiler change made).

**Fix complexity:** M

## Full program

```c
// target: gdcse_apply - condition 2 - computed-goto entry reaches later use without first
#include <stdio.h>

static int g = 0x1234;

__attribute__((noinline)) int f(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}

int main(void)
{
    printf("%d %d\n", f(0), f(1));
    return 0;
}
```
