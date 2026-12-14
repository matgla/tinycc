# ra_split_insert leaves computed-goto (IJUMP) target indices unremapped when it inserts spill-split copies

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary
`r1_6.c` has a function `cj` whose loop header (`HEAD`) is reached only by a computed goto (`goto *t[n & 1]`), and whose local `carrier` is spilled and renamed by the SSA register allocator's spill-split pass. With `tcc -O1/-O2/-Os`, the `n == 0` run (entry through the computed goto) prints `805356466` instead of `120`; `n == 1` (entry straight to `TAIL`) is correct. `tcc -O0`, gcc and clang (ASan/UBSan) all print the correct `0 120\n1 43\n`, so this is wrong code at `-O1` and up, not at `-O0`.

The shown code has a concrete gap: `ra_split_insert` (source/ir/regalloc_entry.c:969–979) remaps branch targets through `old_to_new` only for `TCCIR_OP_JUMP`/`TCCIR_OP_JUMPIF` immediates, plus `switch_tables` (980–987). Nothing remaps target-bearing operands of other IR shapes (computed goto / `IJUMP`), and nothing guards hidden entries for `land` copies. That matches the symptom: the computed-goto entry into the loop skips the split copy that would define the renamed `carrier` temp, so the loop reads an undefined temp.

What is **not** established by the evidence: irexec reports no blamed pass (`None`) — computed goto / `IJUMP` is unsupported by irexec, so it cannot validate this function; no single gated pass turned off makes `-O1` correct (29 must be off together); and the `-dump-ir-passes=all` run has no section for the suspect pass. The front-end IR shows the computed gotos as memory-indirect (`IJMP T12***DEREF***`, `IJMP StackLoc[-8]`), not as index immediates, so whether the `IJUMP` operand carries an instruction index when `ra_split_insert` runs is not shown. The deciding fact lies in the front-end `IJUMP` lowering and in the IR around the split pass, neither of which is in the provided dumps.

## Reproducer
Program `r1_6.c` (full source in `## Full program`): `cj` is `noinline`, holds `&&HEAD`/`&&TAIL` in a local `void *t[2]`, dispatches with `goto *t[n & 1]`, and inside the loop does `goto *t[1]`. `main` prints `cj(0,..)` and `cj(1,..)`.

Compile and run (Cortex-M33 under QEMU, as the judge does):

- correct (gcc, clang with ASan/UBSan, `tcc -O0`): `0 120\n1 43\n`
- wrong (`tcc -O1`, `-O2`, `-Os`): `0 805356466\n1 43\n`

`-O0` is correct, so this is not an `o0` verdict.

IR the passes start from (`-dump-ir` "IR BEFORE OPTIMIZATIONS", function 1 = `cj`, shortened to the relevant lines):

```
0026: V16 <-- T9 ADD V15                  ; carrier, defined outside the loop
0027: V17 <-- #0                          ; acc
0028: StackLoc[-12] <-- GlobalSym(1615)   ; &&HEAD
0029: StackLoc[-8]  <-- GlobalSym(1616)   ; &&TAIL
0033: IJMP T12***DEREF***                 ; goto *t[n & 1]   (n=0 -> HEAD)
0034: V18 <-- #0                          ; HEAD: loop header, reached only by 0033
0041: T14 <-- V16 ADD V0                  ; loop body reads carrier
0050: V16 <-- V16 ADD V17
0053: IJMP StackLoc[-8]                   ; goto *t[1] -> TAIL
0055: T21 <-- V17 ADD V8                  ; TAIL
```

IR the pass leaves: **not available.** The `-dump-ir-passes=all` run produced no section for the suspect pass ("the suspect pass changed nothing visible, or it has no dump"), and irexec blames no pass (`None`) because `IJUMP`/computed goto is unsupported. So the only IR in evidence is the front-end IR above; the post-split IR (the inserted `T <- V16` landing copy and the remapped/unremapped `IJUMP` operand) was not obtained.

`TCC_DISABLE_PASS` runs: `regalloc_entry` off → still wrong; `ra`, `ssa`, `flat` off → still wrong; every gated pass off → correct. A 6-run bisect found no single pass: the correct output needs 29 of them off together (`const_cascade, const_local_table, const_prop_tmp, const_var_prop, copy_fwd:relay, copy_source_load_fwd, cross_jump, cross_jump_alloc, dce, dead_addrvar, dead_def, dead_lea_store ...`). No single pass name makes `-O1` correct, so these runs do not pin `ra_split_insert` by themselves.

## Root cause
File/function/line: `source/ir/regalloc_entry.c`, `ra_split_insert`, lines 969–979 (the target-remap loop; switch tables at 980–987). The loop remaps only `TCCIR_OP_JUMP`/`TCCIR_OP_JUMPIF` immediates through `old_to_new`; it does not remap target-bearing operands of other IR shapes, and the `land`-copy path (949–950, 962–966) only moves an existing `is_jump_target` mark — there is no guard for entries the pass does not see as `JUMP`/`JUMPIF`/switch edges.

Missing condition: every operand that carries an instruction-index target is remapped through `old_to_new`, not only `JUMP`/`JUMPIF` immediates and `switch_tables`.

Not shown, must be checked instead of guessed:

- The front-end IR shows the computed gotos as memory-indirect (`0033: IJMP T12***DEREF***`, `0053: IJMP StackLoc[-8]`), not as index immediates. Whether the `IJUMP` operand holds an old instruction index when `ra_split_insert` runs depends on the front-end lowering of `&&label` / `goto *p`, which is not in the pack. Check the front end / IR gen for how `IJUMP` operands are formed.
- The IR immediately before/after `ra_split_insert` is not dumped (see above), so the inserted landing copy for `carrier` and the state of the `IJUMP` operand at that point are unconfirmed. Check with `-dump-ir-passes` around the split pass on a debug build.
- The split planner that sets `before`/`land` and renames the carrier is not shown (only the call site at 2036–2037 is), nor is the caller guard around line 1130 (`func_has_label_addr`/asm/returns-twice) or the comparator `ra_split_copy_cmp` (~999–1002). Check those to confirm a `land` copy was planned before the loop header and whether computed-goto functions are already excluded.

The reviewer's Path 2 (non-`JUMP`/`JUMPIF` target not remapped) matches the code gap at 971–979/980–987. Paths 1, 3 and 4 are not supported by this evidence: Path 1's "lands after the copy / skips it" is not established by the shown code (an unremapped old index would land on the first inserted copy, not after it); Path 3's missing `is_jump_target` is not visible in the dumps; Path 4's observable-label-layout failure does not match — the program does not compare label addresses, and the wrong output is an arithmetic value, not a comparison.

## Regression lock
None.

## Likely fix
- Option 1: extend the remap loop (969–979) to also remap target operands of the other target-bearing shapes (computed-goto/`IJUMP`) through `old_to_new`. Cost: small (a few lines), but needs a per-shape table of which operand slot carries an index, and does not help if the index lives in a stack slot rather than an immediate.
- Option 2: bail out of the split rewrite (or of `ra_split_insert`) for functions whose label addresses are taken / that contain computed goto — extend or verify the caller guard (~1130). Cost: small code change, but disables spill-splitting for those functions (performance cost), and the guard's current coverage is not shown.

Not verified (no compiler change made).

**Fix complexity:** S

## Missing evidence
- The IR immediately before and after `ra_split_insert`: the `-dump-ir-passes=all` run has no section for the suspect pass ("changed nothing visible, or it has no dump"). The tool that would give it is `-dump-ir-passes=NAME` with the pass's name (if gated) on a debug build; `TCC_IR_EXEC_DUMP=1` would print the frontend IR and the IR after the failing pass, but irexec does not cover `IJUMP`/computed goto, so it cannot run on this function (hence `None`).
- Whether the `IJUMP` operand carries an instruction index at the time of the pass: the front-end `IJUMP` lowering source was not provided, and no listed tool shows it (the dumps show only the pre-pass memory-indirect form). It must be read in the front end / IR gen.
- The split planner (sets `before`/`land`, renames the carrier), the caller guard (~1130, `func_has_label_addr`) and the comparator `ra_split_copy_cmp` (~999–1002): not in the provided pack, and no listed tool gives them.
- A judge verdict naming the pass: not provided. On a hit the judge names the pass irexec blames, but irexec blames none here, so no pass is pinned by the runs.
- The unit tests (`ir_build.h`/`ir_eval.h`) could pin the remap gap with a hand-built IR containing an `IJUMP` target, but `ir_eval` interprets straight-line IR without memory or globals and `IJUMP` is unsupported in irexec, so whether they can express this shape is not established.

## Full program
```c
// target: ra_split_insert - condition 6 - the IJUMP operand itself carries the target index;
// a loop whose header is only ever entered by a computed jump, with a spilled carrier that the
// loop group renames, exposes an unremapped target.
#include <stdio.h>

__attribute__((noinline))
int cj(int n, int *a, int *b)
{
  int c0 = a[0], c1 = a[1], c2 = a[2], c3 = a[3];
  int d0 = b[0], d1 = b[1], d2 = b[2], d3 = b[3];
  int e0 = c0 + d0, e1 = c1 + d1, e2 = c2 + d2, e3 = c3 + d3;
  int f0 = e0 ^ d1, f1 = e1 ^ d2, f2 = e2 ^ d3, f3 = e3 ^ d0;
  int carrier = f0 + f1 + f2 + f3;
  int acc = 0, i;
  void *t[2];
  t[0] = &&HEAD;
  t[1] = &&TAIL;
  goto *t[n & 1];
HEAD:
  for (i = 0; i < 4; i++) {
    acc += carrier + c0 + c1 + c2 + c3;
    acc ^= d0 + d1 + d2 + d3;
    carrier += acc;
    if (i == 1) goto *t[1];
  }
TAIL:
  return acc + e0 + e1 + e2 + e3 + f0 + f1 + f2 + f3;
}

int main(void)
{
  int a[4] = { 3, 1, 4, 1 };
  int b[4] = { 1, 0, 5, 9 };
  int n;
  for (n = 0; n < 2; n++) printf("%d %d\n", n, cj(n, a, b));
  return 0;
}
```
