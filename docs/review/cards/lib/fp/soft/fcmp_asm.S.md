# lib/fp/soft/fcmp_asm.S

## `__aeabi_cfcmple`

- hash: f0a4f9d9ea
- status: draft
- report: fcmp-softcall-name-from-operand-bits.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  sets NZCV from the sign of fcmp_core(a,b) (-1,0,1,2) with `cmp r0,#0`, so signed conditions give a<b / a<=b / a==b; NaN (2) makes lt, le, eq false and ne true.

**Needs.**  
1. fcmp_core returns -1/0/1 for ordered, 2 for NaN.
2. The consumer reads signed conditions (lt/le/eq/ne), not the AEABI C/Z convention.
3. The caller treats r0-r3 as clobbered.
4. Caller makes the call with a compare-relation `cmp_op` right (open report).

**Checked by.**  
1. fcmp.c: fcmp_core lines 12-46 (NaN first, then ±0, signs, magnitude).
2. arm-thumb-call.c / arm-thumb-fp.c emit lt/le/gt/ge/eq/ne after the call (seen in the disassembly of n1.c: ite lt/le/eq/ne; gt/ge by swapping operands).
3. the call is an ordinary IR CALL, so the register allocator saves live values.
4. NOTHING here (fcmp-softcall-name-from-operand-bits.md).

**Tried.**  out/n1.c, n3.c, n4.c (NaN, ±0, inf, denormals, constants, values live across the call, -O0..): the judge said missed (it gets no coverage of .S under gcc-built reference), no hit or o0, so tcc -O0 and every level agree with the hosts. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cf...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cfcmple ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Not AEABI-conformant (r0-r3 clobbered, signed flags): fine only while tcc is the sole caller. Stack is 4-byte aligned in the call to fcmp_core (push {lr} only).

## `__aeabi_cfrcmple`

- hash: 3df7c195c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  swaps r0/r1, then as cfcmple, so the flags describe fcmp_core(b,a).

**Needs.**  none beyond the types

**Checked by.**  as cfcmple.

**Tried.**  no caller by name: tcc swaps operands itself (gt/ge disassembly), so it is dead code; not run. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cf...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cfrcmple ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Never called; correctness of the swap read by eye only.

## `__aeabi_cfcmplt`

- hash: 74e61eefa4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  identical body to cfcmple: `cmp r0,#0` after fcmp_core(a,b); the name only labels it.

**Needs.**  none beyond the types

**Checked by.**  as cfcmple.

**Tried.**  not emitted by tcc (it only emits cfcmple); not run. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cf...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cfcmplt ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  nothing

## `__aeabi_cfcmpge`

- hash: d9740176dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  identical body to cfcmple: `cmp r0,#0` after fcmp_core(a,b); the name only labels it.

**Needs.**  none beyond the types

**Checked by.**  as cfcmple.

**Tried.**  not emitted by tcc (it only emits cfcmple); not run. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cf...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cfcmpge ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  nothing

## `__aeabi_cfcmpgt`

- hash: 0f2dedeed5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  identical body to cfcmple: `cmp r0,#0` after fcmp_core(a,b); the name only labels it.

**Needs.**  none beyond the types

**Checked by.**  as cfcmple.

**Tried.**  not emitted by tcc (it only emits cfcmple); not run. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cf...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cfcmpgt ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  nothing

## `__aeabi_cfcmpeq`

- hash: 1b4aa872fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  identical body to cfcmple: flags from the sign of fcmp_core(a,b).

**Needs.**  none beyond the types

**Checked by.**  as cfcmple.

**Tried.**  value_tracking.c folds calls named cfcmpeq but tcc never emits it; not run. Verifier: out/flags.c calls all six entries from a top-level asm wrapper (`bl __aeabi_cf...; mrs r0, apsr`, stated output, gcc-built under the runtime coverage) on 1, 2, -1, +0, -0, NaN pairs and prints N/Z: all lines of __aeabi_cfcmpeq ran, `same` (N/Z follow the signed convention, NaN gives N=Z=0).

**Open.**  Body does not differ from cfcmple, which is fine for the signed convention (eq reads Z).
