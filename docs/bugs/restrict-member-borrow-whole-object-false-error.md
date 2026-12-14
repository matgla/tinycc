# -Wlifetime: `r = s.a` (a restrict view of one member) makes a write to another member `s.b` an error

**Status:** open · **Severity:** false diagnostic (a correct program is rejected with an error) · **Found:** 2026-12-11 (Sonnet review of `tcc_ir_restrict_check`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `restrict view` local made from one member array of a local struct (`r = s.a`) borrows the whole struct for the
check: writing a different member (`s.b[0] = x`) while `r` is live is reported as
"'s' is reached directly while 'r', a restrict borrow of it, is still in use", an error, and the program does not
build (also without `-Wlifetime`, yasc's default). `s.b` and `s.a` do not overlap, so nothing reaches what `r`
borrows. Two separate local arrays are accepted.

## Reproducer
```c
#pragma yasc
// diag: -Wlifetime
int main(void) { return 0; }
struct S { int a[4]; int b[4]; };
int f(int x)
{
  struct S s = {{0}, {0}};
  int *@(restrict, view) r = s.a;
  s.b[0] = x;  // no diagnostic expected: b is a different member
  return r[0];
}
```

`armv8m-tcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wlifetime -c` (judge verdict `o0`, pack program b4.c f):

| | line 9 | exit code |
|---|---|---|
| expected | nothing | 0 |
| tcc -O0, -O1, -O2, -Os | `error: 's' is reached directly while 'r', a restrict borrow of it, is still in use` | 1 |

## Root cause
Pass: none (diagnostic, -Wlifetime).
source/ir/lifetime.c:10781 `rs_frame_obj` maps a frame offset to the whole frame object that contains it, and
`rs_touches` (10843) reports any operand whose frame object equals r's source object. `rs_source` (10804) records only
the object, not the byte range r was made from.
Missing condition: an access reaches what r borrows only if its bytes overlap the part of the object r was made from
(the member `s.a`, or the whole object when r was made from the object's own address).

## Regression lock
none

## Likely fix
Keep the borrowed byte range with the key (the offset of r's source and the member's or array's extent) and in
`rs_touches` compare the accessed slot's offset and size with it; a variable index into the object keeps the whole
object.

**Fix complexity:** M
