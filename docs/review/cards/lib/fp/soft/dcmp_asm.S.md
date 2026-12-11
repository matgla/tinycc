# lib/fp/soft/dcmp_asm.S

## `__aeabi_cdcmple`

- hash: e1b61c5f34
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Calls dcmp_core(a,b) and leaves `cmp r0,#0` flags (r0 = -1 lt, 0 eq, 1 gt, 2 unordered), the one helper tcc's soft FCMP emits.

**Needs.**  1. dcmp_core returns -1/0/1/2 as documented (dcmp.c, not this group).
2. The signed conditions tcc reads after the call (lt, le, eq, ne; gt/ge via swapped operands) give the IEEE answer for each of the four results, NaN included.
3. The stack and the registers a caller expects after a call: lr saved, r0-r3 and flags clobbered only.
4. The flags follow the RTABI (C clear for less, V set for unordered) if a non-tcc caller reads cs/ls/hi.

**Checked by.**  1. dcmp.c: dcmp_core (lines 12-52, read: NaN first, then zeros, then signs, then magnitudes).
2. line 33 `cmp r0,#0`: r0=-1 N=1 V=0 (lt,le true); 0 Z=1; 1 all clear (gt); 2 N=0 Z=0 V=0, so lt/le/eq false and ne true, as for NaN. Checked against the code tcc emits for the six relations in soft mode (arm-thumb-call.c:5867 fallback name; branch uses lt/le/eq/ne only).
3. lines 31, 34: push {lr}/pop {pc}; dcmp_core clobbers r0-r3, which the tcc call model assumes.
4. NOTHING: for r0=-1 `cmp` leaves C=1 and for r0=1,2 also C=1, so `ls`/`cc` (RTABI 'less') would read false for a<b. No consumer in the tree reads the carry.

**Tried.**  No program: the judge's runtime coverage builds the program with arm-none-eabi-gcc, which for these relations calls __aeabi_dcmp{lt,le,gt,ge,eq,un}, never the c* variants (checked with -S at -O0/-O1/-O2). Two probe programs (out/nan1.c, out/nan2.c, NaN and all orderings) came back `missed`. Condition 2 was checked by reading tcc's soft code for the six relations (out/t.c). Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cd...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cdcmple ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Whether an external object compiled by gcc/clang and linked with this runtime reads the C flag (condition 4); the stack is only 4-byte aligned at the call into dcmp_core.

## `__aeabi_cdrcmple`

- hash: ebc9797956
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Swaps the two double argument pairs through r4 and sets flags from dcmp_core(b,a) with `cmp r0,#0`.

**Needs.**  1. The swap puts b in r0:r1 and a in r2:r3.
2. r4 is preserved for the caller.
3. Same flag conventions as cdcmple.

**Checked by.**  1. lines 45-50: r0<->r2 and r1<->r3 via r4, correct.
2. lines 44, 53: push {r4,lr}/pop {r4,pc}.
3. as cdcmple 2 and 4 (condition 4 is NOTHING, same reason).

**Tried.**  No tcc call site emits it (no caller by name), so no program can reach it from tcc; gcc does not emit it for soft Thumb-2 either. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cd...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cdrcmple ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Not called by the compiler; stack alignment as cdcmple.

## `__aeabi_cdcmplt`

- hash: b94671017e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Identical body to __aeabi_cdcmple (call dcmp_core, `cmp r0,#0`); the name is not an RTABI entry for _cdcmplt and nothing in the tree calls it.

**Needs.**  The flags equal those of cdcmple for the same inputs; nothing relies on a per-relation behaviour.

**Checked by.**  Body lines are the same four instructions as cdcmple; the relation is decided by the caller's condition code, not by this entry.

**Tried.**  No call site (tcc emits only cdcmple); gcc does not emit it either, so the judge cannot reach it. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cd...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cdcmplt ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Whether the name should return a value or test one relation: nothing needs it.

## `__aeabi_cdcmpeq`

- hash: bb7931bad2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Same body as cdcmple; RTABI name for the equality compare, only Z is meant to be read.

**Needs.**  Z is set exactly when dcmp_core gives 0 (equal, +0 == -0), clear for NaN.

**Checked by.**  cmp r0,#0: Z=1 only for r0=0; dcmp_core returns 2 for NaN so Z=0. value_tracking.c:419 treats it like cdcmple for folding (NaN left alone).

**Tried.**  No tcc call site emits it, so unreachable by the judge. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cd...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cdcmpeq ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  nothing

## `__aeabi_cdcmpgt`

- hash: bf3a2734d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Identical body to __aeabi_cdcmple (call dcmp_core, `cmp r0,#0`); the name is not an RTABI entry for _cdcmpgt and nothing in the tree calls it.

**Needs.**  The flags equal those of cdcmple for the same inputs; nothing relies on a per-relation behaviour.

**Checked by.**  Body lines are the same four instructions as cdcmple; the relation is decided by the caller's condition code, not by this entry.

**Tried.**  No call site (tcc emits only cdcmple); gcc does not emit it either, so the judge cannot reach it. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cd...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cdcmpgt ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Whether the name should return a value or test one relation: nothing needs it.

## `__aeabi_cdcmpge`

- hash: 65a57509b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Identical body to __aeabi_cdcmple (call dcmp_core, `cmp r0,#0`); the name is not an RTABI entry for _cdcmpge and nothing in the tree calls it.

**Needs.**  The flags equal those of cdcmple for the same inputs; nothing relies on a per-relation behaviour.

**Checked by.**  Body lines are the same four instructions as cdcmple; the relation is decided by the caller's condition code, not by this entry.

**Tried.**  No call site (tcc emits only cdcmple); gcc does not emit it either, so the judge cannot reach it. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cd...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cdcmpge ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Whether the name should return a value or test one relation: nothing needs it.
