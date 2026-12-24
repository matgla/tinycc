# lib/atomic.S

## `__atomic_compare_exchange_1`

- hash: 0a29ec0522
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  A32 runtime routine: atomically stores `desired` (r2) to `*ptr` (r0) if the byte equals `*expected` (r1) and
returns 1; otherwise writes the byte seen to `*expected` and returns 0. Weak and memory-order arguments are ignored.
Not part of armv8m-libtcc1.a (that uses lib/armv8m_atomic.S); only the OBJ-arm* libraries build it.

**Needs.**
1. The byte compare ignores upper register bits.
2. Compare and store are one atomic step, retried when the exclusive store fails.
3. On both exits of the loop, EQ means success.
4. `*expected` is written on failure only, one byte wide.
5. Barriers before and after, at least as strong as any requested order.
6. Weak and memory-order arguments may be ignored.
7. AAPCS: only r0-r3, ip and flags are clobbered; the return works from Thumb callers.
8. strexb's status register differs from its data and address registers.
9. The `__TINYC__` words encode the same code as the GNU source, branch targets included.
10. Every instruction exists on the architecture the library is built for.

**Checked by.**  (lib/atomic.S)
1. lib/atomic.S:156, 158 (ldrb and ldrexb both zero-extend).
2. lib/atomic.S:158-163.
3. lib/atomic.S:159-160 (NE on mismatch), 162-163 (falls through only with EQ); 164-166 leave flags alone.
4. lib/atomic.S:167 (strbne).
5. lib/atomic.S:157, 166 (dmb ish, inner-shareable only).
6. By reading: strong and stronger-ordered behaviour satisfies every request; r3 is overwritten at 156.
7. lib/atomic.S:155, 168 (lr pushed and popped into pc).
8. lib/atomic.S:161 (lr, r2, r0).
9. lib/atomic.S:155-168, decoded by hand. Equal except the barrier: the words are `dmb ish` (f57ff05b), the source has
   CP15DMB `mcr p15,0,r0,c7,c10,5`. Branches: bne -> moveq (word 9), retry bne -> ldrexb (word 3). Both right.
10. NOTHING: `.arch armv6k` (line 60) is skipped under `__TINYC__`, and `dmb ish` is ARMv7, undefined on ARMv6.

**Tried.**
10. Not run: no judge target executes A32 code from this file. out/cx1.c (25 value pairs, neighbour bytes checked)
    judged "same", but it links the armv8m routine, so it says nothing about this one.

**Open.**
- unreachable: lib/atomic.S:57 assembles this A32 routine only for `__arm__` libraries built from OBJ-arm* (lib/Makefile:75-81); the judged armv8m-tcc soft/hard targets link OBJ-armv8m (lib/Makefile:82: armv8m_atomic.o, not atomic.o), x86_64-tcc's atomic.o takes the `__x86_64__` branch (atomic.S:37), and a Cortex-M33 cannot execute A32 code. Everything above is from reading and hand decoding.
- Need 10 is a suspected defect for a tcc-built ARMv6 library (illegal instruction). No report: no judged hit.
- `__atomic_test_and_set` (same file) reaches this routine through a hard-coded `bl` word (eb000009). By count it
  lands here (22 + 5 words), but moving or inserting code between them would break it silently.
- `_2` and `_4` words looked consistent on a quick decode; `_8` and the other architectures were not reviewed.

## `__atomic_compare_exchange_2`

- hash: 52cdfc61d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  A32 runtime helper: atomically, if the halfword at r0 equals `*r1` it stores r2's low half there and returns 1; otherwise it writes the value seen to `*r1` and returns 0. Weak and memory-order arguments are ignored (always strong, barrier on both sides).

**Needs.**
1. The comparison is on 16 bits: both sides are extended the same way.
2. Only the low halfword of `desired` is stored, and every access to the object and to `expected` is 2 bytes wide.
3. The store happens only if the compare matched; a lost reservation retries from the exclusive load.
4. The return value is 1 on success and 0 on mismatch, with the flags intact from the deciding `cmp`.
5. `*expected` is written only on failure, with the value that was compared.
6. A barrier runs before the access and after it, on both exits.
7. AAPCS: only r0-r3, ip and flags are clobbered; lr and sp are restored.
8. The `__TINYC__` words encode the same instructions as the mnemonic branch.
9. Every instruction emitted exists on every CPU the object is built for.
10. The object is assembled in ARM (A32) state and linked only into A32 targets.

**Checked by.**  Lines of `lib/atomic.S`. All by reading; nothing was executed.
1. 209, 212 (`ldrh`, `ldrexh` both zero-extend), 213.
2. 209, 212, 215, 222.
3. 214, 216-217.
4. 213/216 set the flags, 220-221; the barrier at 219 leaves them alone.
5. 222 (`ne` only; ip from 212).
6. 210, 219; in the `__TINYC__` branch, 195 and 204 (`.L4` lands on 202, and 204 is still on both paths).
7. 208, 223.
8. 193-206, disassembled and compared with 208-223 assembled by clang (`out/words.s`, `out/mnem.s`). Same registers, branch targets and conditions. Two differences: the barrier is `dmb ish` instead of the CP15 `mcr`, and the second barrier comes after `moveq`/`movne` instead of before them (harmless).
9. NOTHING for the `__TINYC__` branch: 195 and 204 are ARMv7 `dmb ish`, while the mnemonic branch declares `.arch armv6k` (line 60) and uses the ARMv6 CP15 barrier.
10. `lib/Makefile`: `OBJ-arm` takes `atomic.o` through `COMMON_O`; `OBJ-armv8m` takes `armv8m_atomic.o` instead. A32 state itself rests on the assembler's default for that target (not checked).

**Tried.**
- 9: nothing run. An ARMv6 core would need a tcc-built `arm` libtcc1; the judge builds only armv8m, which does not link this file.

**Open.**
- unreachable: compiled out of every judged target. lib/atomic.S:57-266 is the `#elif defined __arm__` branch; lib/Makefile:45/75 puts atomic.o only in OBJ-arm (A32 Linux) and OBJ-x86_64 (which assembles the `__x86_64__` branch, lib/atomic.S:37), while OBJ-armv8m (lib/Makefile:82) links armv8m_atomic.o instead. No armv8m soft/hard or x86_64 judge build runs these lines (rework 2026-12-10).
- Condition 9: a `__TINYC__`-built libtcc1 on ARMv6 would likely hit an undefined instruction at 195. Not reproduced, and I did not check whether this fork supports such a build, so no bug is filed.
- Whether this fork still configures or builds the `arm` (A32) targets at all.
- The armv8m implementation (`lib/armv8m_atomic.S`, line 266) is a different function and was not reviewed.

