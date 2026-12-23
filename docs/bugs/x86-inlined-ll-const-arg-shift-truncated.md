# x86_64 -O1 up: a `long long` computation on an inlined constant argument is folded at 32 bits

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-23 (x86_64 gate run of bug_lbuild_signed_low_word) · **Reported by:** claude-sonnet-5-6

## Summary

A `static inline` function doing `long long` arithmetic, inlined with the constant `0x80000000LL`, is folded to a
32-bit result on x86_64. armv8m-tcc is right (bug_lbuild_signed_low_word passes there).

## Reproducer

`x86_64-tcc -ccompat -O1`, `-O2`: prints `80000002`. `-O0` and gcc print `180000002`.

```c
int printf(const char*,...);
static inline long long pi(long long a){ long long o = a++; return o ^ (a << 1); }
__attribute__((noinline)) long long k3(void){ return pi(0x80000000LL); }
int main(void){ printf("%llx\n", (unsigned long long)k3()); return 0; }
```

The body of `k3` is a single `mov $0x80000002,%eax`: the high word of `a << 1` is lost in folding. Same on
1e78ac52a9, so older than the fixes of 2026-12-23.

## Root cause

Not investigated.
