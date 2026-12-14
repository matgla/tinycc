# -Wlifetime: a parameter-chosen result returned through `?:` is judged by one arm only

**Status:** open · **Severity:** diagnostics (missing error and false error under -Wlifetime) · **Found:** 2026-12-08 (Sonnet review of `lt_sel_forwarded`) · **Reported by:** Sonnet 5.5 (Claude Code) (suspicion, card Open), claude-opus-5-5 (programs, verification)

## Summary

In a function whose result a parameter chooses (`char *?@(buf ? borrows(buf) : owned(free)) f(...)`), a
`return c ? A : B` whose type is owned gets kind TCC_SEL_RET_OWNED, and `lt_sel_return` then accepts it without a
check when `lt_sel_forwarded` says the returned temp holds the result of a call forwarding `buf`. `lt_sel_forwarded`
looks for the temp's definition by walking instruction indexes backwards and stops at the first one it meets, so it
sees only the arm emitted last. With `size ? getcwd(buf, size) : malloc(size)` it sees the getcwd arm and the
malloc arm (an owned result where `buf` may be non-null) passes without the error; with
`size ? nullptr : getcwd(buf, size)` it sees the nullptr arm and gives a false "cannot tell" error, although both
arms are right for either state of `buf` (the same arms in the other order compile clean).

## Reproducer

Missing error (pack `out/r1.c`):

```c
#pragma yasc
// diag: -Wlifetime -Wno-missing-prototypes
typedef unsigned long size_t;
void *?owned malloc(size_t n);
char *?@(buf ? borrows(buf) : owned(free)) getcwd(?out char buf[?size], size_t size);
char *?@(buf ? borrows(buf) : owned(free)) g5(?out char buf[?size], size_t size)
{
  return size ? getcwd(buf, size) : malloc(size); // expect-error: cannot tell whether 'buf' is null
}
int main(void) { return 0; }
```

False error (pack `out/r2.c`): the same prelude and

```c
char *?@(buf ? borrows(buf) : owned(free)) g4(?out char buf[?size], size_t size)
{
  return size ? nullptr : getcwd(buf, size);
}
```

| program | expected | tcc -O0 | tcc -O1 | tcc -O2 | tcc -Os |
|---------|----------|---------|---------|---------|---------|
| r1.c (`getcwd : malloc`) | error at line 8: 'g5' cannot tell whether 'buf' is null | no diagnostic | no diagnostic | no diagnostic | no diagnostic |
| r2.c (`nullptr : getcwd`) | clean | error at line 7: 'g4' cannot tell whether 'buf' is null ... | same error | same error | same error |
| `malloc : getcwd` (out/l3.c g6) | error | error (right) | error | error | error |
| `getcwd : nullptr` (out/l3.c g3) | clean | clean (right) | clean | clean | clean |

The judge gives `o0` for both r1.c and r2.c.

## Root cause

Pass: none (the -Wlifetime check, source/ir/lifetime.c).
IR of g5 at the first dump (`-dump-ir-passes=all`, after mem_inline; GlobalSym numbers replaced by the names):

```
0004: CALL getcwd --> T0
0005: JMP to 9
0006: PARAM0[call_1] P1
0007: CALL malloc --> T1
0008: JMP to 10
0009: T1 <-- T0 [ASSIGN]
0010: RETURNVALUE T1
```

`lt_sel_forwarded` (lifetime.c:4097-4124) scans `j = i - 1` down to 0 for the first instruction defining T1, finds
the ASSIGN at 9, follows it to T0, finds the getcwd call (selfwd) and returns 1; the second definition of T1 at 7
(malloc) is never looked at. `lt_sel_return` (lifetime.c:4140-4142) then returns without a check. In g4 the scan
meets `T0 <-- #0` (the nullptr arm, emitted last) and returns 0, so the return is checked as an unforwarded owned
value and `buf`'s unknown state gives the "cannot tell" error (lifetime.c:4157). The kind comes from the front end
(source/frontend/gen/stmt/block.c:618-625, `yasc_sel_return_cast`): the whole `?:` is one value, OWNED by its
type, so the per-arm difference is lost before the check.

Missing condition: a temp with several definitions (a `?:` / `&&` merge) is forwarded only if every definition
that reaches the return is the forwarding call (or nullptr / `buf`); the backward scan by index finds one of them.

## Regression lock

none

## Likely fix

In `lt_sel_forwarded`, collect every definition of the temp (and of the temps it is copied from) instead of the
first one found by index, and answer 1 only if each is a selfwd call, the null constant or the parameter itself;
otherwise judge each arm as its own return. Alternatively classify each arm in the front end
(`yasc_sel_return_cast`) when the returned expression is a conditional.

**Fix complexity:** M
