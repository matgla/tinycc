# source/opt/flat/loop/decrement_to_zero.c

## `dtz_try_region`

- hash: fabc6e69a9
- status: draft
- report: dtz-init-skipped-by-goto-entry.md, dtz-guard-limit-not-checked.md
- by: GLM-5.4 (low), 2026-12-03
- kind: rewrites

**Says.**  Rewrites the count-up loop `V = 0; if (V < L) { body; V = V + 1; if (V < L) goto body; }` in place into `V = L; body; V = V - 1; if (V != 0) goto body;` (init gets `L`, latch becomes `SUB #1`, back-edge test becomes `CMP V,#0` / `!=`, pre-test guard NOPed); returns 1 if it did.

**Needs.**
1. The last real instruction of the loop span is the latch `V = V + 1` (an int `ADD`, dest == src1 == V).
2. Within 5 instructions of the span end there is the back-edge test `CMP V, #imm` + `JUMPIF <S`, and it is the loop's only back edge.
3. The limit is positive and survives being read as `int` and written back as an `INT32` immediate at the counter's width.
4. `V = #0` sits within 5 instructions before the preheader and runs on every way into the loop (it dominates the header).
5. The init and the latch `ADD` are the only definitions of `V` (directly or through its address).
6. A pre-test guard exists, is `V < L` with the same `L` as the back edge, and is therefore true at `V = L`.
7. The `JUMPIF` paired with the guard `CMP` belongs to it (only NOP/ASSIGN skipped between them) and is not the back-edge jump.
8. `V` has no other use (as src1 or src2 of any instruction) between function start and the first post-loop redefinition of `V`.
9. The optional copy-through temp (`T = V` just before the latch) has no use outside the latch.
10. `live_end` (first non-lvalue definition of `V` after the loop) really ends the part where `V`'s value matters.
11. The operands of `V` in init, step and compare are of a width/signedness for which `SUB #1` / `CMP #0` / `!=` is the exact mirror of the count-up (no wrap, no truncation).
12. Narrow / floating counters are not rewritten (the `ADD V, #1` shape does not match them).

**Checked by.**
1. lines 32-50
2. lines 60-88 (`CMP V,imm` + `JUMPIF`, `<S`); the "only back edge" part: NOTHING (caller `loop_cand.c: lcs_cand_span` gives a natural loop with one dominating header, but several latches are allowed)
3. NOTHING (line 81 `(int)`, line 240 `irop_make_imm32(.. INT32)`) -> dtz-limit-truncated-to-int32.md
4. position: lines 95-109; dominates: NOTHING -> dtz-init-skipped-by-goto-entry.md
5. NOTHING (dest operands never looked at) -> dtz-ignores-write-to-counter-in-body.md
6. existence: lines 232-233; `V < L`: NOTHING -> dtz-guard-limit-not-checked.md
7. lines 131-135, 137-138
8. lines 206-225 (src1/src2 only)
9. lines 168-186
10. lines 189-204
11. NOTHING (only the `ADD V,V,#1` shape of lines 42-43)
12. NOTHING beyond the shape test of lines 42-43

**Tried.**
- 2: `out/m1.c`, `out/m5.c` (a second `if (i < 20) goto L` back edge after the latch, fake test nearest to the span end): pass does not fire; the real back-edge `CMP V` counts as an "other use" and rejects.
- 8: `out/t/x1.c x3.c x7.c x12.c x16.c` (value of `i` read after the loop, with `i = 5` / `i = i + 1` before the read): pass does not fire (x1, x3, x7, x12, x16); `out/t/x11.c` (`i = i + 1` after the loop) fires and is value-preserving on a normal exit. `out/e1.c` (`&i` handed to a `set()` that writes it): does not fire. `out/b1.c b2.c` (`break`, then `return i`): do not fire. Operands other than src1/src2 (e.g. `PARAM` operands of a call) were not exercised: weak.
- 11: `out/f4.c` (`long long` counter, limit 10) fires, equal; `out/f1.c f2.c` (`unsigned short`, limit 70000) and `out/g1.c g2.c` (`unsigned char`, limit 300) do not fire: the counter goes through `T <-- V [LOAD]` / `UBFX`, the shape does not match. `out/f3.c` (double) does not fire.
- 12: see 11.
- Other shapes that did not fire: `out/c1.c` (inner `if (i < 10)` guard around a second test), `out/c3.c`, `out/c7.c` (`return s + i`), `out/n2.c` (`goto` to a label before the latch test), `out/m2.c` `out/m7.c` (`for (; i < 3;)` with `goto` back edge: an earlier pass routes the back edge through the header, so the second `CMP V` is a use).
- `out/c6.c` (do-while with `if (i > 5)` inside) fires and is equal.

**Open.**
- The judge did not run during the review (its coverage build did not link, and its tcc -O0 run lacked `pexpect`; both fixed
  2026-12-04). Re-judged 2026-12-04: `m3.c`, `m4.c`, `a2.c`, `d1.c` all `hit`, the interpreter names `ssa:decrement_to_zero`.
- Needs 8 was attacked only through src1/src2-shaped uses; a use in another operand position is unchecked in the code and untried.
- Needs 10: `V` used after a `break` exit and after a conditional redefinition (`if (c) i = 5; return i`) did not fire in the shapes tried; not shown why each is rejected.
- Several `out/t/x*.c` programs (x2, x4-x6, x8-x10, x14, x15) and `out/t/y*.c` were left by an earlier run and were not re-run.

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; 599508616a, d8c833de60): the back-edge limit is read as int64 and the rewrite needs 0 < limit <= INT32_MAX; any instruction in the live range that defines the counter (lval destinations included) now counts as another use. Checked a store through `p = &i` taken before the loop: the counter is not a candidate at all (judge: missed, the body exits early), so no hole there. Correct.
