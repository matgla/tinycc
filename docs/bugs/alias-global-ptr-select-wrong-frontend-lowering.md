# Pointer selected between an alias-declared global and its target (`unsigned int *volatile p = c ? ali : tgt;`) holds the wrong value: wrong program result already at tcc -O0, so no -O pass is to blame

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (local review pipeline) · **Reported by:** qwen4-35b-a3b (report, reproducer) + qwen3.8-flash-next (analysis)

## Summary

`r3_3.c` selects a pointer between `ali` and `tgt`, where `ali` is declared
`extern unsigned int ali[8] __attribute__((alias("tgt")))`. Every run of the
program under tcc is wrong, and it is already wrong at **-O0**:

- hosts (gcc -O2, clang -O2, clang ASan+UBSan): `2045 2045 679 679 679 679`
- tcc -O0: `1244 3139 10 613 1259 613`

The judge stops at -O0, so this is an **o0 verdict**: wrong code at -O0, the
`-O` passes are not the cause. `TCC_DISABLE_PASS` runs do not change the
output either (all of them were run at -O0, which runs no gated pass anyway),
and no -O1 run was made, so **no pass name is identified as making -O1
correct** — that is unknown.

The pack the loop filed this against, `ra_unhoist_one`
(`source/ir/regalloc_entry.c:276-343`), cannot be responsible: it lives in
`regalloc_entry.c` and only runs from the register-allocation repair paths
(`regalloc_entry.c:365`, `:610`, `:3656-3657`), none of which are active at
-O0. Consistently, the misbehaviour is already visible in the IR the front end
wrote (see Reproducer), which is the reference irexec runs; irexec blames
**no pass** ("None"), and `-dump-ir-passes=all` shows no visible change in any
pass section.

The reviewer's five candidate paths (SSA phis, auxiliary/asm operand slots,
address-taken labels, alias/canonicalised symbols, forced replacement operand
type) are all about guards inside `ra_unhoist_one`. Some of the code-level
observations are accurate — the scan really does walk only
`ir->compact_instructions` and only the dest/src1/src2/MAC-accumulator slots
(lines 283-313, 316-341), the definition really is compared raw at line 301
(`sr->sym != ha->sym`) while the replacement really is canonicalised at line
330 through `tcc_ir_pool_add_symref` (`source/ir/tccir_operand.c:168-186`,
which applies `tcc_ir_sym_canonicalizer`), and no `ir->func_has_label_addr`
guard appears in the shown function or its callers. But none of them can
explain this program, because none of them runs: the output is wrong with every
gated pass disabled and at -O0. The claims about guards in *other* passes in
that file (which the reviewer cites to show the guard exists elsewhere) and
about `IROP_A_SLOT3` uses are not supported by the material shown — that code
is not in it.

## Reproducer

`r3_3.c` (full text in "Full program"), compiled and run under QEMU
(Cortex-M33):

```
gcc -O2 / clang -O2 / clang -O2 -fsanitize=address,undefined : 2045 2045 679 679 679 679   (agree, exit 0)
tcc -O0                                                            : 1244 3139 10 613 1259 613   (exit 0)  <-- wrong, already at -O0
tcc -O1/-O2/-Os                                                    : not compared (judge stops at -O0)
TCC_DISABLE_PASS=regalloc_entry / ra / ssa / flat / <every gated pass> + -O0 : unchanged (1244 3139 10 613 1259 613)
```

Second hit of the same loop, `r4_3.c`, -O0 only: `1276 1276 10 0 10 0`.

The IR the passes start from (irexec dump of `f`, as written by the front end),
reduced to the lines that matter:

```
0012: TEST_ZERO P0
0013: JMP to 15  if "=="
0014: JMP to 17
0015: T12 <-- GlobalSym(1600) [LOAD]        ; arm for tgt
0016: JMP to 18
0017: T12 <-- GlobalSym(1601) [LOAD]        ; arm for ali
0018: V12 <-- T12 [ASSIGN]                  ; p
...
0029: T18 <-- V12 ADD T17                   ; p + 4*k
0031: T20 <-- GlobalSym(1600) ADD T19       ; tgt + 4*k
0032: T21 <-- T18***DEREF*** ADD T20***DEREF***
0034: T23 <-- GlobalSym(1601) ADD T22       ; ali + 4*k
0043: T30 <-- V12 [ASSIGN]
0045: T30***DEREF*** <-- T31 [STORE]        ; *p = s + v3
0046: T32 <-- V13 ADD GlobalSym(1600)***DEREF***
0047: T33 <-- T32 ADD GlobalSym(1601)***DEREF***
```

Two things stand out in that dump, and both are already there before any pass:

1. Both arms of the pointer select are lowered as `GlobalSym(...) [LOAD]` of
   the global symbol itself; no address of either symbol (no LEA, no
   `is_lval` symref used as an address) is computed anywhere in `f`.
2. `tgt` and `ali` appear as two unrelated globals, 1600 and 1601, even though
   the C makes `ali` an alias of `tgt`. Whether the front end is supposed to
   merge them into one `Sym` at this point is not shown.

What the pass leaves: nothing. irexec names no failing pass, and
`-dump-ir-passes=all` reports "the suspect pass changed nothing visible, or it
has no dump"; there is no "IR after the pass irexec blames" section.

## Root cause

Not in the code shown. `source/ir/regalloc_entry.c:ra_unhoist_one` (lines
276-343) never executes for this program: the output is wrong at -O0 with every
gated pass disabled, and the same wrong behaviour is present in the front-end IR
that irexec uses as its reference. The deciding fact therefore lies in code that
is **not shown**, and must be checked there rather than guessed:

- the front-end lowering of `c ? ali : tgt` for two array-decayed operands —
  specifically whether `GlobalSym(1600) [LOAD]` / `GlobalSym(1601) [LOAD]` in the
  dump denotes "the address of the symbol" or "the value at the symbol", and
  where the address of an array-decayed global is materialised;
- how `__attribute__((alias("tgt")))` on `ali` is resolved, i.e. whether symbol
  1601 is meant to be the same `Sym`/object as 1600 by the time IR is built
  (this is the alias-symbol class, and this fork has 14 past reports in it);
- the `***DEREF***` loads/stores through `V12` (0032, 0045) and the direct
  `GlobalSym(...)**DEREF**` uses (0034, 0046, 0047), which depend on both of the
  above being right.

Missing condition: a pointer initialised from `c ? ali : tgt` must hold the
address of the one object both names denote, and nothing in the material shown
establishes that — that is decided in the front-end lowering of the address-of
operands and in alias-symbol resolution, neither of which is in this pack.

What is not shown and must be checked: the tcc front-end source that emits
symrefs/`[LOAD]` for `&array` and that records the `alias` attribute, and a
`--ir-dump` / `-dump-ir` run that names `f` so the frontend IR can be read
against the C. No tool in the framework shows front-end C source.

## Regression lock

None.

## Likely fix

Both options below are conditional on which of the two unchecked facts above
turns out to be the defect; neither can be chosen from the material available.

1. **If the arms are lowered to a value load instead of an address** (the
   `GlobalSym(...) [LOAD]` at 0015/0017 is not an address of the object):
   lower the address-of operands of a pointer select to an address symref /
   LEA so that `p` holds `&tgt`/`&ali`. Cost: depends entirely on the lowering
   site, which is not in the pack; every global-address use would have to be
   re-checked, and the alias case added to the ARM unit tests (`tests/unit/arm/armv8m`).
2. **If the alias symbol is not merged with its target** (1600 and 1601 stay
   separate objects in the IR): resolve `__attribute__((alias))` to the target
   `Sym` (or make address computation go through the target) where the alias is
   recorded. Cost: a front-end symbol-table change that also touches the open
   alias-of-tentative-variable / alias-of-static-inline reports, so it needs
   those pinned first.

In both cases `ra_unhoist_one` should be left alone: nothing here exercises it.

Not verified (no compiler change made).

**Fix complexity:** M

## Missing evidence

- The front-end C source for symref/`[LOAD]` lowering of `&array` and for
  `alias` attribute recording. No tool provides it; it has to be read in the
  fork's tree.
- `f`'s frontend IR attributed to a function with the operand encodings
  (`is_lval`, `btype`, symref indices for 1600/1601). `-dump-ir` sections do not
  name the function, and `-dump-ir-passes=NAME` only prints IR after passes;
  the judge's `--ir-dump` would give the per-function frontend IR, and
  `TCC_IR_EXEC_DUMP=1` already gave the part quoted above but does not print
  operand `btype`/`is_lval` or the sym->name mapping for 1600/1601. None of the
  tools prints the sym names behind the `GlobalSym(N)` indices.
- An -O1 comparison and a `TCC_DISABLE_PASS` sweep at -O1, to say whether any
  pass name changes anything. The judge stopped at -O0 and no -O1 run exists.
- Whether irexec's generated inputs exercise `__attribute__((alias))` at all
  (the documented unsupported list does not mention aliases, but no run shows
  it). `docs/ir_checks.md` / a targeted generated input would answer it.
- The source of `r4_3.c` (only its -O0 output is in the evidence), so the second
  hit cannot be checked against the same IR shape.

## Full program

```c
// target: ra_unhoist_one - condition 6 - hoisted address of an aliased global stored and loaded through the alias
#include <stdio.h>

unsigned int tgt[8];
extern unsigned int ali[8] __attribute__((alias("tgt")));

__attribute__((noinline))
static unsigned int side(unsigned int x)
{
    return (x * 13u) ^ 0x7cu;
}

__attribute__((noinline))
unsigned int f(unsigned int c, unsigned int n)
{
    unsigned int v0 = n + 1u, v1 = n + 2u, v2 = n + 3u, v3 = n + 4u;
    unsigned int v4 = n + 5u, v5 = n + 6u, v6 = n + 7u, v7 = n + 8u;
    unsigned int v8 = n + 9u, v9 = n + 10u, v10 = n + 11u, v11 = n + 12u;
    unsigned int *volatile p = c ? ali : tgt;
    unsigned int s = 0u;
    for (unsigned int i = 0u; i < n; i++) {
        unsigned int k = i & 3u;
        s += p[k] + tgt[k] + ali[k] + side(v0 + v1 + v2);
    }
    *p = s + v3;
    return s + tgt[0] + ali[0] + v11;
}

int main(void)
{
    for (unsigned int k = 0u; k < 8u; k++) { tgt[k] = 10u + k; }
    unsigned int r1 = f(1u, 3u), x1 = tgt[0], y1 = ali[0];
    for (unsigned int k = 0u; k < 8u; k++) { tgt[k] = 10u + k; }
    unsigned int r2 = f(0u, 3u), x2 = tgt[0], y2 = ali[0];
    printf("%u %u %u %u %u %u\n", r1, r2, x1, y1, x2, y2);
    return 0;
}
```

## Rejected fix attempt (batch q30, 2026-12-13)

- run `q30`: hidden tests 4/4, new suite failures 0, commits 1 (`~/bench-work/tinycc-agent/alias_global_ptr_selec/runs/q30/`)
- run `q30-refix`: hidden tests 4/4, new suite failures 0, commits 2 (`~/bench-work/tinycc-agent/alias_global_ptr_selec/runs/q30-refix/`)
- judge (Flash-Next 3.8) 2026-12-13 20:25:42: REJECTED: source/frontend/gen/sym/attr_merge.c:resolve_alias_symbol is modified to defer SHN_COMMON aliases, and the commit explicitly also fixes the separate report alias-of-tentative-variable-is-a-new-object.md (its scalar tentative alias case int gs; extern int gsali __attribute__((alias('gs'))); ... is included in the new test), so it fixes a sibling bug in the same commit rather than only the reported pointer-select bug.
- judge (Flash-Next 3.8) 2026-12-13 22:03:03: REJECTED: Out of scope: source/frontend/gen/sym/attr_merge.c:resolve_alias_symbol and source/frontend/gen/init/alloc.c:finalize_tentative_definitions are changed to also fix the separate reports alias-of-tentative-variable-is-a-new-object.md and alias-of-tentative-under-fcommon-still-second-object.md (e.g. the scalar program int g; extern int a __attribute__((alias(g)));), not only the reported unsigned int *volatile p = c ? ali : tgt; bug.
- verdict: drop: rejected by the judge again after its refix: Out of scope: source/frontend/gen/sym/attr_merge.c:resolve_alias_symbol and source/frontend/gen/init/alloc.c:finalize_tentative_definitions are changed to also fix the separate reports alias-of-tentat

A new fix must answer the rejection above, not only pass the hidden tests.
