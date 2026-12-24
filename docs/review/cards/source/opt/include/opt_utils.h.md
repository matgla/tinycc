# source/opt/include/opt_utils.h

## `ir_bits_to_f`

- hash: 0cd8d26ccc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reinterprets the low 32 bits of an int64 carrier as an IEEE float.

**Needs.**  none beyond the types (trivial: memcpy-style union pun; the 32-bit variants truncate/sign-extend by design, so either carrier form of a float constant reads back the same).

**Checked by.**  none needed.

**Tried.**  out/vtfold.c (verifier, 2026-12-10): soft-float helper calls and copysign/copysignf/isinf/isnan on constants that value tracking folds (vt_eval_soft_float, vt_try_fold_float_classify), incl. -0.0, inf, NaN, 4e9u: same, all 3 lines ran.

**Open.**  nothing. Callers (value_tracking.c) pick the f/d variant by operand type; the pairing is theirs, not tested here.

## `ir_bits_to_d`

- hash: 944d1ee085
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reinterprets a 64-bit carrier as an IEEE double.

**Needs.**  none beyond the types (trivial: memcpy-style union pun; the 32-bit variants truncate/sign-extend by design, so either carrier form of a float constant reads back the same).

**Checked by.**  none needed.

**Tried.**  out/vtfold.c (verifier, 2026-12-10): soft-float helper calls and copysign/copysignf/isinf/isnan on constants that value tracking folds (vt_eval_soft_float, vt_try_fold_float_classify), incl. -0.0, inf, NaN, 4e9u: same, all 3 lines ran.

**Open.**  nothing. Callers (value_tracking.c) pick the f/d variant by operand type; the pairing is theirs, not tested here.

## `ir_f_to_bits`

- hash: 3677065b54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the float's bit pattern sign-extended from 32 into the int64 carrier.

**Needs.**  none beyond the types (trivial: memcpy-style union pun; the 32-bit variants truncate/sign-extend by design, so either carrier form of a float constant reads back the same).

**Checked by.**  none needed.

**Tried.**  out/vtfold.c (verifier, 2026-12-10): soft-float helper calls and copysign/copysignf/isinf/isnan on constants that value tracking folds (vt_eval_soft_float, vt_try_fold_float_classify), incl. -0.0, inf, NaN, 4e9u: same, all 3 lines ran.

**Open.**  nothing. Callers (value_tracking.c) pick the f/d variant by operand type; the pairing is theirs, not tested here.

## `ir_d_to_bits`

- hash: 76ee45181e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the double's bit pattern as an int64 carrier.

**Needs.**  none beyond the types (trivial: memcpy-style union pun; the 32-bit variants truncate/sign-extend by design, so either carrier form of a float constant reads back the same).

**Checked by.**  none needed.

**Tried.**  out/vtfold.c (verifier, 2026-12-10): soft-float helper calls and copysign/copysignf/isinf/isnan on constants that value tracking folds (vt_eval_soft_float, vt_try_fold_float_classify), incl. -0.0, inf, NaN, 4e9u: same, all 3 lines ran.

**Open.**  nothing. Callers (value_tracking.c) pick the f/d variant by operand type; the pairing is theirs, not tested here.
