# `returns_twice` is ignored: a setjmp under another C name is miscompiled at -O1, -O2 and -Os

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (function review of parse_attribute) · **Reported by:** Sonnet 5.5 (Claude Code)

## Summary
`parse_attribute` has no case for `returns_twice`: it warns `'returns_twice' attribute ignored`.
`tcc_ir_calls_returns_twice` recognizes a callee only by its C name (`setjmp`, `qsetjmp`, `vfork`, ...).
So a correctly declared returns-twice function with another C name is treated as returning once.

## Reproducer
`out/rt_min.c` (shortened here; the file has 14 of each):

```c
extern int my_setjmp(jmp_buf) __asm__("setjmp") __attribute__((returns_twice));
...
  int a0 = p * 3 + 0; /* ... a13 */
  if (my_setjmp(env) != 0) { s = s * 31 + a0; /* ... a13 */ return s; }
  { int b0 = q * 7 ^ 0; /* ... b13 */ sink(b0); /* ... twice each */ longjmp(env, 1); }
```

| build | output |
|---|---|
| hosts, tcc -O0 | 4257066314 |
| tcc -O1, -O2, -Os | 812805051 |

Same program, one thing changed:

| file | change | verdict |
|---|---|---|
| `out/rt_ctl3.c` | called as `setjmp` | same |
| `out/rt_qname.c` | no attribute, C name `qsetjmp` (in the name list), symbol still `setjmp` | same |
| `out/rt_noattr.c` | no attribute, C name `my_setjmp` | hit, 812805051 |

`rt_noattr.c` is the same name-list limit without the attribute (the asm label is not looked at). It is weaker
evidence of a defect by itself, because the source never tells the compiler that the call returns twice.
`out/rt2_a.c` and `out/rt2_b.c` are earlier, padded forms of `rt_min.c` (14 and 24 values), both hits.

## Root cause
`source/frontend/gen/decl/attribute.c:parse_attribute`, default branch (lines 879-913): the attribute is dropped.
`source/ir/frame.c:tcc_ir_calls_returns_twice` (line 582) has only the callee's C name to go by.

Which later transformation produces the wrong value is not known.

Missing condition: a call to a function declared `returns_twice` must count as a returns-twice call.

## Regression lock
None.

## Likely fix
Parse `returns_twice` into a function flag and test it in `tcc_ir_calls_returns_twice` beside the name list.
Calls through a function pointer of such a type would need the flag on the type.

**Fix complexity:** M
