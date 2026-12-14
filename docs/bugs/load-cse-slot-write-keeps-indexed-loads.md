# ssa:load_cse keeps a LOAD_INDEXED over a write of its frame slot by an ALU instruction

Found by the IR interpreter (`docs/ir_checks.md`) on `tests/ir_tests/x86_64_abi/cx.c:c_fmany`.
Wrong code at -O1, -O2 and -Os, in ordinary C.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) _Complex int f(_Complex int a, _Complex int b, _Complex int c, _Complex int d,
                                         _Complex int e)
{
  return a + b + c + d + e;
}
int main(void)
{
  _Complex int r = f(1 + 10i, 2 + 20i, 3 + 30i, 4 + 40i, 5 + 50i);
  printf("%d %d\n", __real__ r, __imag__ r); /* 15 150 */
  return 0;
}
```

| | -O0 | -O1 / -O2 |
|---|---|---|
| `_Complex int`, `_Complex short` | right | imaginary part `80` (short: `10` of `60`) |
| `_Complex float`, `-mfloat-abi=hard -mfpu=fpv5-sp-d16` | right | `80` |
| `_Complex float`, soft float | right | right by luck: the allocator reads the slot again |
| `_Complex double`, `_Complex long long` | right | right |

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`.

## What happens

The complex temporary is a frame slot without a vreg. After `guard_collapse` shares its address:

```
T1  <-- &slot
T10 <-- T1 LOAD_INDEXED #4        imag(a+b)
slot+4 <-- T10 ADD T11            writes the same word, not a STORE
T12 <-- T1 LOAD_INDEXED #4        imag(a+b+c): replaced by T10
```

`source/opt/ssa/memory/load_cse.c`, the branch for an instruction that has a destination and is not a STORE
(`has_dest && op != STORE ...`, near line 2050): a `STACKOFF` destination only runs `sstore_remove_offset()`. The
`iload` table (LOAD_INDEXED entries) is not touched, while the STORE branch calls
`iload_kill_for_direct_stack_store()` for the same write.

## The condition that is missing

For every instruction that writes memory, whatever its opcode: an available load `(base, idx)` survives only if the
written range and the loaded range are disjoint. An entry keyed by a pointer TEMP that may resolve to the frame must
die, or be compared by resolved offset.

`sstore_remove_offset()` in the same branch also looks at the exact offset only, not at the overlap
(`sstore_invalidate_overlap()` does): a 64-bit ALU result written to slot N leaves an entry for N+4. No reproducer for
that one yet.

## Direction

Call `iload_kill_for_direct_stack_store()` and `sstore_invalidate_overlap()` for the non-STORE slot write too. Then
look for the same gap in the other memory tables walked by opcode (`store_redundant`, `mem_ssa.c`, DSE): they are in
`docs/review/functions/`, family memory.

## The same cause without arithmetic on three operands

`gcc.dg/torture/pr79536.c`, 1 for 0 at -O1: `(x + (x - y) * 1i) != -(-x + (y - x) * 1i)`. The slot write is `slot <- #0 SUB T13`.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: The non-STORE destination branch near load_cse.c:2050 must call iload_kill_for_direct_stack_store and sstore_invalidate_overlap like the STORE branch; the other memory tables are follow-up work.)
