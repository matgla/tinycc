# A byte from `ldrb` is zero-extended again before every compare when it is an inlined `char` parameter

**Status:** open · **Severity:** performance (no wrong code) · **Found:** 2026-12-02, tcc `6d2b0bb6f5` against gcc 15.2 `-O2 -mfdpic -fPIE` on yasvi (`docs/yasvi_measurements.md` in the YasOS tree, "Where tcc's code is behind gcc's") · **Reported by:** claude-opus-5-5

## Summary

A `char` that goes through the parameter of an inlined function gets an `uxtb` before each compare, though `ldrb` has
extended it. Without the inlined parameter there is none (`plain`). In yasvi's `complete` session 30.0 M of the 386.4 M
instructions in vi's own code are such `uxtb` (24.8 M in `completion_add_row`).

## Reproducer

[`repro/perf-uxtb-after-ldrb-inlined-char-param.c`](repro/perf-uxtb-after-ldrb-inlined-char-param.c), `armv8m-tcc -ccompat -O2 -c`:

```c
static inline _Bool digit(char c) { return c >= '0' && c <= '9'; }
int d(const char *p) { int n = 0; while (digit(p[n])) n++; return n; }

int g(int);
int plain(const char *p) { char c = *p; if (c == 'a') return g(1); if (c == 'b') return g(2); return 0; }
```

`d`, the loop: `ldrb r3,[r2]; uxtb r2,r3; cmp r2,#48; blt; uxtb r2,r3; cmp r2,#57; ...`. `plain` has `ldrb r4; cmp r4,#97;
cmp r4,#98` with no `uxtb`. gcc has none in either.

## Root cause

Not looked into. The conversion to the parameter's type seems to be kept, once per use, where the value is known to fit.

## Likely fix

Drop a zero-extension of a value whose definition is a zero-extending load of the same or a smaller width (or a known range that fits), also through copies. Keep it for a sign-extending load.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Cause not isolated: needs a known-range or zero-extending-load fact through copies in the ARM backend or the IR (th_uxtb emitters in backend/arch/arm/thumb) to drop the extension of an inlined char parameter.)
