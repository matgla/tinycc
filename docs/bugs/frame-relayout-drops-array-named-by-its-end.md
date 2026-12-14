# The frame loses an array that is named only by its end (`sp = &stack[N]`)

Found by the interpreter's check after register allocation (`docs/ir_checks.md`) on
`gcc.c-torture/compile/950612-1.c`. Wrong code, -O1, -O2, -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int id(int x)
{
  volatile int t[8];
  for (int i = 0; i < 8; i++)
    t[i] = 0;
  return x + t[x];
}
/* pushes on a stack that grows down from the end of its array */
__attribute__((noinline)) int f(int n)
{
  int stack[4], *sp = &stack[4];
  while (n)
    *--sp = id(n--);
  return sp[0] + sp[1] * 10 + sp[2] * 100 + sp[3] * 1000;
}
int main(void) { printf("%d\n", f(4)); return 0; }
```

Expected `4321` (gcc, tcc -O0); tcc -O1, -O2 and -Os print `1`. With `TCC_DISABLE_PASS=frame_relayout`, -O1 and -O2
print `4301`: still wrong, because there are two places at fault.

## What happens

`&stack[4]` is `Addr[StackLoc[0]]`: a bare frame offset, and it is the offset just **past** the array at `[-16, 0)`. No
other operand names the array. Two passes size the frame by the offsets that operands name:

1. `frame_operand_offset` (`source/ir/frame.c`) accepts offsets in `[bottom, 0)` only, so `frame_build_segments` finds the
   segment dead and its bytes go. `f` reserves nothing for `stack` and stores below `sp`, where the next call's frame is.
   In a function with spills the allocator puts them there (950612-1: the spilled stack pointer itself is overwritten).
2. `compute_min_stack_ref` (`source/backend/generators/regalloc.c`) raises `loc` to the lowest offset an operand names.
   With `frame_relayout` off, `f` is `sub sp, #12` with the end of the array at `sp+4`: the 16 bytes of the array start
   at `sp-12`.

## The condition that is missing

An address operand may point one past the end of its object (C11 6.5.6p8). The offset alone does not say which object was
meant: when it is also the start of the next object, the operand is taken for that one. By the same reasoning an array
between two others would be lost or moved away from its end pointer; that variant has not been reproduced.

## Direction of a fix

Either the frontend keeps the base and adds the constant (`Addr[stack] ADD 16`) when the result is the end of the object,
or `frame_build_segments` treats an address operand equal to a segment's end as naming that segment too: live, and pinned
to the segment that starts there so both move together. Offset 0 must be accepted for that. The other users of
`frame_operand_offset` and `frame_operand_concrete` (`frame_colour`, `tcc_ir_frame_range_referenced`) make the same
assumption, and so does `compute_min_stack_ref`: a fix in frame.c alone leaves the reproducer wrong. Keeping the base in
the frontend would cover both.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: A one-past-the-end address is not tied to its object: either the frontend must keep base ADD const for &arr[N] or frame.c (frame_operand_offset, frame_build_segments), frame_colour, tcc_ir_frame_range_referenced and compute_min_stack_ref in regalloc.c must all accept the segment-end offset.)

## Second way

(for docs/bugs/frame-relayout-drops-array-named-by-its-end.md; found 2026-12-07, Sonnet review of
`compute_stack_layout`; reported by Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification))

The same `loc` raise, reached by an address **inside** the array instead of one past its end. When the only operand
that names an array is an interior element (`p = a + 9; *--p`, `&a[15]` passed to a callee that writes `e[-i]`),
`compute_min_stack_ref` raises `loc` to that element's offset, and the elements below it lie under SP, where the next
call's frame lands. Wrong output at -O1, a HardFault at -O0 when the address goes to a callee.

```c
#include <stdio.h>
__attribute__((noinline)) void clob(int n){volatile int x[24];for(int i=0;i<24;i++)x[i]=n+i;}
__attribute__((noinline)) int f(int n,int k){int a[10];a[9]=k;int *p=a+9;while(n--)*--p=n+k;clob(k);int s=0;for(int i=0;i<10;i++){s=s*3+*p;if(i<9)p++;}return s;}
int main(void){printf("%d\n",f(9,5));return 0;}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `162368` |
| tcc -O0, -O2, -Os | `162368` |
| tcc -O1 | `634688` |
| tcc -O1, `TCC_DISABLE_PASS=frame_relayout` | `634688` |

Judge verdict `hit` (out/d.c); all rows run on QEMU (`tcc_run`). `f` is `sub sp, #8` for the 40-byte array at -O1,
and also at -O2 (there the output happens to be right).

- out/a.c (`int a[16]; int *p = &a[15]; p[-i] = ...`): hosts and -O0/-O2/-Os `2890`, `88097`; -O1 `53791`, `27920`
  (also with frame_relayout off); `f` is `sub sp, #12` for 64 bytes.
- out/c.c (`int a[16]; use(&a[15], n)`, the callee writes `e[-1..-15]`): hosts print `118378392` twice; tcc -O0 locks
  up in QEMU (exit 250), -O1 and -O2 HardFault after printing one line. `f` is `sub sp, #12` at -O0 and -O1.

Cause, shown by a gdb run of the cross on `loc` (global): for `f` of d.c at -O1, `loc` is -44 when
`compute_min_stack_ref` is entered and -4 when `compute_stack_layout` starts (-8 with frame_relayout off); for `f` of
c.c at -O0, -64 before the first `compute_min_stack_ref` call and -4 after it. So the frame is cut in
`compute_min_stack_ref` (source/backend/generators/regalloc.c:473-505, called at 512 and 1435, timing name
`ra:min_stack_ref`, no TCC_DISABLE_PASS gate), which takes each STACKOFF operand's raw offset (488-491) and raises
`loc` to the lowest one (500-503): the defect item 2 of the main report describes. The widening to the start of the
frontend object in `compute_stack_layout`'s first scan (884-888) cannot repair it, since that scan only raises `loc`
(lines 908-911); the two later scans there (1043, 1116; raises at 1057-1058, 1127) also take the raw offset
(by reading; not separately shown, as `loc` is already wrong when they run).

Missing condition: `loc` may be raised only to the start of the frame object that holds (or ends at) each named
offset, not to the offset itself. The fix for the main report must cover interior offsets too: one helper that widens
an offset to its object, used by `compute_min_stack_ref` and the three scans of `compute_stack_layout`. Note
`tcc_ir_frame_object_at` returns 0 once `ir->frame_relaid` is set (source/ir/frame.c:518), so relaid frames need the
relaid extents.
