# -Wparam-access: "'p' is inout, but 'f' writes nothing through it" when the write goes through `q = p + k`

**Status:** open · **Severity:** false positive (-Wparam-access with -Wlifetime) · **Found:** 2026-12-03 (review of lt_instr) · **Reported by:** claude-sonnet-5-5

## Reproducer
`out/paramaccess_offset_alias.c` (write `q[0] = 1`), `out/paramaccess_offset_call.c` (`wr(q)` with `wr(inout char *)`)
```
$ armv8m-tcc -ccompat -Wlifetime -Wparam-access -O0 -c out/paramaccess_offset_alias.c -o /tmp/x.o     (also -O2)
paramaccess_offset_alias.c:4: warning: 'p' is inout, but 'f' writes nothing through it: drop inout
```
Same for `q = &p[2]; wr(q)` and `q = p + 1; wr(q)`. `char *q = p; q[0] = 1;` and `wr(p + 1)` are accepted.

## Root cause
source/ir/lifetime.c: lt_instr, lines 4263-4289. For `q = p + k` the IR is `T = ADD p, k; q = ASSIGN T`. The ASSIGN case takes
`from` through `lt_deep_value(T)` or, at 4283, `lt_inout(lt_pointer_var(T))`; the ADD's own temp is given `palias` only in the
temp branch at 4791-4806. Missing condition: the ASSIGN of a temp that is an offset of an inout parameter (a PARAM vreg, not
TEMP) must set `vdeep[q]` to that parameter, so that a later write through q counts as a write of p.

## Likely fix
In the ADD/SUB case at 4283 also accept a PARAM-type operand (`lt_inout(pv)` alone), or make the ASSIGN read `palias[T]`.

**Fix complexity:** S
