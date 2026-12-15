# lib/ubsan.c

## `ub_vla`

- hash: 9a6998ae08
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Prints a recoverable-once `variable length array bound evaluates to non-positive value N` line for the VLA site and aborts if abort_.

**Needs.**  1. d is a writable record (ub_begin stores the column marker)
2. d->type describes the bound; a 64-bit bound arrives as a pointer handle
3. the line fits the buffer
4. a zero or negative value prints as such

**Checked by.**  1. source/frontend/gen/op/ubsan.c: ubsan_record puts the record in data_section
2. ubsan_push_handle (long long copy in a frame slot, address passed); ub_value line 180-181 dereferences it
3. ub_str line 133 caps at sizeof buf - 1, so ub_end line 237 has room
4. ub_int lines 200-204 (sign, negate as uint64)

**Tried.**  Read only: a valid program never reaches a handler, so the judge cannot exercise it; no program run. u1.c (verifier, `// flags: -fsanitize=undefined`: one-past-end addresses, VLAs of 7 and 200, a[4] end pointer of a struct member, 2-D last column, switch default): `missed`, no handler ran, as expected for a correct program.

**Open.**  unreachable: a handler is called by tcc's checks only on undefined behaviour (frontend/gen/op/ubsan.c, handler mode -fno-sanitize-trap / -fsanitize-recover), which the judge refuses; and the judge's QEMU image never links lib/ubsan.c: its runtime archive is tests/ir_tests/qemu/mps2-an505/Makefile:148 LIBTCC1_BM_MEMBERS, without ubsan (or ssp), while lib/Makefile:82 OBJ-armv8m has it. Rework 2026-12-10: rw_h1.c (removed) called the VLA-bound and out-of-bounds handlers directly with clang's records, and a valid handler-mode program (`// flags: -fsanitize=undefined -fno-sanitize-trap`, a plain add) both fail to link under tcc_run: undefined symbol '__ubsan_handle_...' (a harness gap, not a tcc defect: tcc's own libtcc1.a carries ubsan.o).

## `__ubsan_handle_vla_bound_not_positive`

- hash: 21765c5bc0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Trivial: calls ub_vla(d, v, 0).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  u1.c (verifier, `// flags: -fsanitize=undefined`: one-past-end addresses, VLAs of 7 and 200, a[4] end pointer of a struct member, 2-D last column, switch default): `missed`, no handler ran, as expected for a correct program.

**Open.**  unreachable: a handler is called by tcc's checks only on undefined behaviour (frontend/gen/op/ubsan.c, handler mode -fno-sanitize-trap / -fsanitize-recover), which the judge refuses; and the judge's QEMU image never links lib/ubsan.c: its runtime archive is tests/ir_tests/qemu/mps2-an505/Makefile:148 LIBTCC1_BM_MEMBERS, without ubsan (or ssp), while lib/Makefile:82 OBJ-armv8m has it. Rework 2026-12-10: rw_h1.c (removed) called the VLA-bound and out-of-bounds handlers directly with clang's records, and a valid handler-mode program (`// flags: -fsanitize=undefined -fno-sanitize-trap`, a plain add) both fail to link under tcc_run: undefined symbol '__ubsan_handle_...' (a harness gap, not a tcc defect: tcc's own libtcc1.a carries ubsan.o).

## `__ubsan_handle_vla_bound_not_positive_abort`

- hash: e341261010
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Trivial: calls ub_vla(d, v, 1).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  u1.c (verifier, `// flags: -fsanitize=undefined`: one-past-end addresses, VLAs of 7 and 200, a[4] end pointer of a struct member, 2-D last column, switch default): `missed`, no handler ran, as expected for a correct program.

**Open.**  unreachable: a handler is called by tcc's checks only on undefined behaviour (frontend/gen/op/ubsan.c, handler mode -fno-sanitize-trap / -fsanitize-recover), which the judge refuses; and the judge's QEMU image never links lib/ubsan.c: its runtime archive is tests/ir_tests/qemu/mps2-an505/Makefile:148 LIBTCC1_BM_MEMBERS, without ubsan (or ssp), while lib/Makefile:82 OBJ-armv8m has it. Rework 2026-12-10: rw_h1.c (removed) called the VLA-bound and out-of-bounds handlers directly with clang's records, and a valid handler-mode program (`// flags: -fsanitize=undefined -fno-sanitize-trap`, a plain add) both fail to link under tcc_run: undefined symbol '__ubsan_handle_...' (a harness gap, not a tcc defect: tcc's own libtcc1.a carries ubsan.o).

## `ub_oob`

- hash: 99f3bce301
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Prints `index N out of bounds for type 'T'` once per site and aborts if abort_.

**Needs.**  1. d is writable
2. d->index describes the index handle; d->array->name is a valid string
3. the line fits the buffer
4. a negative index prints with its sign

**Checked by.**  1. ubsan_record (data_section)
2. ubsan_type_desc emits the type records (ub_type line 211 trusts the name)
3. ub_str line 133 cap, ub_end
4. ub_int lines 200-204

**Tried.**  Read only; handlers unreachable from a valid program. u1.c (verifier, `// flags: -fsanitize=undefined`: one-past-end addresses, VLAs of 7 and 200, a[4] end pointer of a struct member, 2-D last column, switch default): `missed`, no handler ran, as expected for a correct program.

**Open.**  a 128-bit index prints 0 (ub_value line 181): clang prints the value; cosmetic and not reachable on this target. unreachable: a handler is called by tcc's checks only on undefined behaviour (frontend/gen/op/ubsan.c, handler mode -fno-sanitize-trap / -fsanitize-recover), which the judge refuses; and the judge's QEMU image never links lib/ubsan.c: its runtime archive is tests/ir_tests/qemu/mps2-an505/Makefile:148 LIBTCC1_BM_MEMBERS, without ubsan (or ssp), while lib/Makefile:82 OBJ-armv8m has it. Rework 2026-12-10: rw_h1.c (removed) called the VLA-bound and out-of-bounds handlers directly with clang's records, and a valid handler-mode program (`// flags: -fsanitize=undefined -fno-sanitize-trap`, a plain add) both fail to link under tcc_run: undefined symbol '__ubsan_handle_...' (a harness gap, not a tcc defect: tcc's own libtcc1.a carries ubsan.o).

## `__ubsan_handle_out_of_bounds`

- hash: 9c5bede8d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Trivial: calls ub_oob(d, i, 0).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  u1.c (verifier, `// flags: -fsanitize=undefined`: one-past-end addresses, VLAs of 7 and 200, a[4] end pointer of a struct member, 2-D last column, switch default): `missed`, no handler ran, as expected for a correct program.

**Open.**  unreachable: a handler is called by tcc's checks only on undefined behaviour (frontend/gen/op/ubsan.c, handler mode -fno-sanitize-trap / -fsanitize-recover), which the judge refuses; and the judge's QEMU image never links lib/ubsan.c: its runtime archive is tests/ir_tests/qemu/mps2-an505/Makefile:148 LIBTCC1_BM_MEMBERS, without ubsan (or ssp), while lib/Makefile:82 OBJ-armv8m has it. Rework 2026-12-10: rw_h1.c (removed) called the VLA-bound and out-of-bounds handlers directly with clang's records, and a valid handler-mode program (`// flags: -fsanitize=undefined -fno-sanitize-trap`, a plain add) both fail to link under tcc_run: undefined symbol '__ubsan_handle_...' (a harness gap, not a tcc defect: tcc's own libtcc1.a carries ubsan.o).

## `__ubsan_handle_out_of_bounds_abort`

- hash: 0c61e6b774
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Trivial: calls ub_oob(d, i, 1).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  u1.c (verifier, `// flags: -fsanitize=undefined`: one-past-end addresses, VLAs of 7 and 200, a[4] end pointer of a struct member, 2-D last column, switch default): `missed`, no handler ran, as expected for a correct program.

**Open.**  unreachable: a handler is called by tcc's checks only on undefined behaviour (frontend/gen/op/ubsan.c, handler mode -fno-sanitize-trap / -fsanitize-recover), which the judge refuses; and the judge's QEMU image never links lib/ubsan.c: its runtime archive is tests/ir_tests/qemu/mps2-an505/Makefile:148 LIBTCC1_BM_MEMBERS, without ubsan (or ssp), while lib/Makefile:82 OBJ-armv8m has it. Rework 2026-12-10: rw_h1.c (removed) called the VLA-bound and out-of-bounds handlers directly with clang's records, and a valid handler-mode program (`// flags: -fsanitize=undefined -fno-sanitize-trap`, a plain add) both fail to link under tcc_run: undefined symbol '__ubsan_handle_...' (a harness gap, not a tcc defect: tcc's own libtcc1.a carries ubsan.o).

## `__ubsan_handle_builtin_unreachable`

- hash: 7776172bda
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Prints `execution reached an unreachable program point` at the site and aborts.

**Needs.**  1. d is writable and has a loc
2. it never returns (the call site follows it with a TRAP)
3. ub_begin with abort_=1 always returns 1, so the line is printed even for a site already reported

**Checked by.**  1. ubsan_record
2. ub_end line 239-240 abort(); gen/op/ubsan.c line 298 TRAP follows
3. ub_begin lines 219-220 only skip when !abort_

**Tried.**  Read only; a valid program cannot reach it. u1.c (verifier, `// flags: -fsanitize=undefined`: one-past-end addresses, VLAs of 7 and 200, a[4] end pointer of a struct member, 2-D last column, switch default): `missed`, no handler ran, as expected for a correct program.

**Open.**  unreachable: a handler is called by tcc's checks only on undefined behaviour (frontend/gen/op/ubsan.c, handler mode -fno-sanitize-trap / -fsanitize-recover), which the judge refuses; and the judge's QEMU image never links lib/ubsan.c: its runtime archive is tests/ir_tests/qemu/mps2-an505/Makefile:148 LIBTCC1_BM_MEMBERS, without ubsan (or ssp), while lib/Makefile:82 OBJ-armv8m has it. Rework 2026-12-10: rw_h1.c (removed) called the VLA-bound and out-of-bounds handlers directly with clang's records, and a valid handler-mode program (`// flags: -fsanitize=undefined -fno-sanitize-trap`, a plain add) both fail to link under tcc_run: undefined symbol '__ubsan_handle_...' (a harness gap, not a tcc defect: tcc's own libtcc1.a carries ubsan.o).

## `ub_str`

- hash: 7d4d2f58f5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends characters from NUL-terminated string `s` into `o->buf` while `o->n < sizeof o->buf - 1`, reserving one byte for the trailing newline.

**Needs.**
1. `o` and `s` are non-NULL (`s` is NUL-terminated).
2. `o->n <= sizeof o->buf - 1` on entry.

**Checked by.**
1. Callers in `ubsan.c` pass `&o` after `ub_begin` (`o->n = 0`) and valid literals/type names (`loc->file ? loc->file : "<unknown>"`, `t->name`).
2. L133 (`o->n < sizeof o->buf - 1`).

**Tried.**  Inspected `lib/ubsan.c:131-135` and all callers in `ubsan.c`.

**Open.**  `ubsan.c` is runtime code built into `libtcc1.a` and is not instrumented by `review_pipeline.py` line coverage.

## `ub_udec`

- hash: 71f40189e6
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Formats `uint64_t v` in unsigned decimal into a temporary 24-byte buffer and appends it to `o` via `ub_str`.

**Needs.**
1. `t[24]` holds at most 20 decimal digits plus NUL (`UINT64_MAX` is 20 digits) without underflowing `i`.

**Checked by.**
1. L139–144 (`sizeof t == 24`, `i = 23`, `&& i > 0` guard).

**Tried.**  Inspected `lib/ubsan.c:137-146`.

**Open.**  nothing

## `ub_hex`

- hash: 4ffc1dba46
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Formats `uintptr_t v` in lowercase hex with `0x` prefix and appends it to `o` via `ub_str`.

**Needs.**
1. `t[2 + 2 * sizeof v + 1]` holds `"0x"`, up to `2 * sizeof v` hex digits, and NUL.

**Checked by.**
1. L150–158 (`i > 2` guard leaves room for `'x'` and `'0'`).

**Tried.**  Inspected `lib/ubsan.c:148-159`.

**Open.**  nothing

## `ub_bits`

- hash: 4afb857d06
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the bit width encoded in `struct ubsan_type *t` (power-of-two shift for `kind == 0`, direct `info` for `kind == 1`, 0 otherwise).

**Needs.**
1. `t` is non-NULL; for `kind == 0`, `(t->info >> 1) < 32`.

**Checked by.**
1. L163–167; `frontend/gen/op/ubsan.c` emits `log2(bits) << 1 | signed` (`0..7` shift).

**Tried.**  Inspected `lib/ubsan.c:161-168`.

**Open.**  nothing

## `ub_signed`

- hash: 5ab3b5e4da
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero if `t` describes a signed integer (`kind == 0 && (info & 1)`).

**Needs.**
1. `t` is non-NULL.

**Checked by.**
1. L172 (`t->kind == 0 && (t->info & 1)`).

**Tried.**  Inspected `lib/ubsan.c:170-173`.

**Open.**  nothing

## `ub_value`

- hash: 59d5c062b2
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Decodes UBSan `ValueHandle h` for type `t`, dereferencing `*(const uint64_t *)h` when `bits > 8 * sizeof h` and sign/zero-extending narrow values to 64 bits.

**Needs.**
1. When `bits > 8 * sizeof h` and `bits == 64`, `h` is a valid aligned pointer to a 64-bit integer.
2. When `0 < bits < 64`, shifting `1 << bits` and `1 << (bits - 1)` is well-defined (`1 <= bits <= 63`).

**Checked by.**
1. L180–181 (relies on compiler UBSan ABI passing pointer for >pointer-width values).
2. L183–188 (`bits && bits < 64` with `uint64_t` shifts).

**Tried.**  Inspected `lib/ubsan.c:175-190`.

**Open.**  Assumes 64-bit value pointer `h` on 32-bit targets is valid and readable when `bits == 64`.

## `ub_negative`

- hash: 7f1e44d701
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `t` is a signed integer type and `ub_value(t, h)` is negative.

**Needs.**
1. `t` and `h` satisfy `ub_signed` and `ub_value`.

**Checked by.**
1. L194 (`ub_signed(t) && (int64_t)ub_value(t, h) < 0`).

**Tried.**  Inspected `lib/ubsan.c:192-195`.

**Open.**  nothing

## `ub_int`

- hash: ef8970ca75
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Formats the integer `h` of type `t` in signed or unsigned decimal into `o`.

**Needs.**
1. `INT64_MIN` negation (`v = -v` on `uint64_t v`) is well-defined unsigned wrap.

**Checked by.**
1. L199–205 (`v` is `uint64_t`, so `v = -v` yields `2^63` cleanly).

**Tried.**  Inspected `lib/ubsan.c:197-206`.

**Open.**  nothing

## `ub_type`

- hash: a02636b4ed
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends `'type_name'` from `t->name` to `o`.

**Needs.**
1. `t` and `t->name` are non-NULL.

**Checked by.**
1. L210–212; compiler-emitted descriptors always carry `name`.

**Tried.**  Inspected `lib/ubsan.c:208-213`.

**Open.**  nothing

## `ub_begin`

- hash: ac71f82269
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Initializes `o` with `"file:line[:col]: runtime error: "` and returns 1, or returns 0 if `!abort_` and `loc` was already reported (`column == 0xffffffffu`).

**Needs.**
1. `loc` points to writable memory (`loc->column = 0xffffffffu` at L221).
2. `loc->file` may be NULL (`"<unknown>"` fallback).

**Checked by.**
1. Emitted descriptors from `frontend/gen/op/ubsan.c` reside in writable `.data`; L219–221.
2. L223 (`loc->file ? loc->file : "<unknown>"`).

**Tried.**  Inspected `lib/ubsan.c:215-233`.

**Open.**  If a descriptor were ever placed in read-only `.rodata`, L221 would fault.

## `ub_end`

- hash: dbe4a53056
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends `'\n'` to `o->buf`, writes `o->n` bytes to fd 2, and calls `abort()` if `abort_` is non-zero.

**Needs.**
1. `o->n < sizeof o->buf` so `o->buf[o->n++] = '\n'` is in bounds.

**Checked by.**
1. `ub_begin` initializes `o->n = 0` and `ub_str` enforces `o->n < sizeof o->buf - 1`.

**Tried.**  Inspected `lib/ubsan.c:235-241`.

**Open.**  nothing

## `ub_arith`

- hash: 529e10508e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Reports a signed/unsigned arithmetic overflow for `a <op> b` of type `d->type` and aborts if `abort_` is set.

**Needs.**
1. `d` and `d->type` are valid; `a` and `b` match `d->type`.

**Checked by.**
1. L246–255 (`ub_begin`, `ub_signed`, `ub_int`, `ub_type`, `ub_end`).

**Tried.**  Inspected `lib/ubsan.c:243-256`.

**Open.**  nothing

## `__ubsan_handle_add_overflow`

- hash: d483d2e4ca
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recoverable UBSan entry point for addition overflow (`ub_arith(d, a, b, " + ", 0)`).

**Needs.**
1. Matches `ub_arith` preconditions.

**Checked by.**
1. L260.

**Tried.**  Inspected `lib/ubsan.c:258-261`.

**Open.**  nothing

## `__ubsan_handle_add_overflow_abort`

- hash: 8bec6b71fb
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Aborting UBSan entry point for addition overflow (`ub_arith(d, a, b, " + ", 1)`).

**Needs.**
1. Matches `ub_arith` preconditions.

**Checked by.**
1. L265.

**Tried.**  Inspected `lib/ubsan.c:263-266`.

**Open.**  nothing

## `__ubsan_handle_sub_overflow`

- hash: 928372bf97
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recoverable UBSan entry point for subtraction overflow (`ub_arith(d, a, b, " - ", 0)`).

**Needs.**
1. Matches `ub_arith` preconditions.

**Checked by.**
1. L270.

**Tried.**  Inspected `lib/ubsan.c:268-271`.

**Open.**  nothing

## `__ubsan_handle_sub_overflow_abort`

- hash: cc3963e0fa
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Aborting UBSan entry point for subtraction overflow (`ub_arith(d, a, b, " - ", 1)`).

**Needs.**
1. Matches `ub_arith` preconditions.

**Checked by.**
1. L275.

**Tried.**  Inspected `lib/ubsan.c:273-276`.

**Open.**  nothing

## `__ubsan_handle_mul_overflow`

- hash: 88b81fdf1b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recoverable UBSan entry point for multiplication overflow (`ub_arith(d, a, b, " * ", 0)`).

**Needs.**
1. Matches `ub_arith` preconditions.

**Checked by.**
1. L280.

**Tried.**  Inspected `lib/ubsan.c:278-281`.

**Open.**  nothing

## `__ubsan_handle_mul_overflow_abort`

- hash: bbc7fd419a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Aborting UBSan entry point for multiplication overflow (`ub_arith(d, a, b, " * ", 1)`).

**Needs.**
1. Matches `ub_arith` preconditions.

**Checked by.**
1. L285.

**Tried.**  Inspected `lib/ubsan.c:283-286`.

**Open.**  nothing

## `ub_negate`

- hash: 92b00fcd60
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Reports unary negation overflow of `a` for `d->type` and aborts if `abort_` is set.

**Needs.**
1. `d` and `d->type` are valid; `a` matches `d->type`.

**Checked by.**
1. L291–299 (`ub_begin`, `ub_int`, `ub_type`, `ub_signed`, `ub_end`).

**Tried.**  Inspected `lib/ubsan.c:288-300`.

**Open.**  nothing

## `__ubsan_handle_negate_overflow`

- hash: b4abc33c1a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recoverable UBSan entry point for unary negation overflow (`ub_negate(d, a, 0)`).

**Needs.**
1. Matches `ub_negate` preconditions.

**Checked by.**
1. L304.

**Tried.**  Inspected `lib/ubsan.c:302-305`.

**Open.**  nothing

## `__ubsan_handle_negate_overflow_abort`

- hash: fea694924b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Aborting UBSan entry point for unary negation overflow (`ub_negate(d, a, 1)`).

**Needs.**
1. Matches `ub_negate` preconditions.

**Checked by.**
1. L309.

**Tried.**  Inspected `lib/ubsan.c:307-310`.

**Open.**  nothing

## `ub_divrem`

- hash: 4cee5a6b90
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Reports division by zero (`kind == 0 && ub_value(b) == 0`) or division/remainder overflow (`a / b` not representable) and aborts if `abort_` is set.

**Needs.**
1. `d` and `d->type` are valid; `a` and `b` match `d->type`.

**Checked by.**
1. L315–328 (`ub_begin`, `ub_value`, `ub_int`, `ub_type`, `ub_end`).

**Tried.**  Inspected `lib/ubsan.c:312-329`.

**Open.**  For float division by zero (`kind == 1`), `d->type->kind == 0` is false so it prints `"division of ... by ... cannot be represented"` rather than `"division by zero"`.

## `__ubsan_handle_divrem_overflow`

- hash: 1553ce6715
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recoverable UBSan entry point for division/remainder overflow or division by zero (`ub_divrem(d, a, b, 0)`).

**Needs.**
1. Matches `ub_divrem` preconditions.

**Checked by.**
1. L333.

**Tried.**  Inspected `lib/ubsan.c:331-334`.

**Open.**  nothing

## `__ubsan_handle_divrem_overflow_abort`

- hash: e9b8e0eb20
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Aborting UBSan entry point for division/remainder overflow or division by zero (`ub_divrem(d, a, b, 1)`).

**Needs.**
1. Matches `ub_divrem` preconditions.

**Checked by.**
1. L338.

**Tried.**  Inspected `lib/ubsan.c:336-339`.

**Open.**  nothing

## `ub_shift`

- hash: 097f2b5dca
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Reports shift out-of-bounds diagnostics (negative exponent, exponent >= lhs bit width, negative left operand, or signed left-shift overflow) and aborts if `abort_` is set.

**Needs.**
1. `d`, `d->lhs`, and `d->rhs` are valid; `a` matches `d->lhs` and `b` matches `d->rhs`.

**Checked by.**
1. L346–375 (`ub_negative`, `ub_value >= ub_bits`, `ub_int`, `ub_udec`, `ub_type`, `ub_end`).

**Tried.**  Inspected `lib/ubsan.c:341-376`.

**Open.**  nothing

## `__ubsan_handle_shift_out_of_bounds`

- hash: 6475e08376
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recoverable UBSan entry point for shift out of bounds (`ub_shift(d, a, b, 0)`).

**Needs.**
1. Matches `ub_shift` preconditions.

**Checked by.**
1. L380.

**Tried.**  Inspected `lib/ubsan.c:378-381`.

**Open.**  nothing

## `__ubsan_handle_shift_out_of_bounds_abort`

- hash: ed43f3f1ec
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Aborting UBSan entry point for shift out of bounds (`ub_shift(d, a, b, 1)`).

**Needs.**
1. Matches `ub_shift` preconditions.

**Checked by.**
1. L385.

**Tried.**  Inspected `lib/ubsan.c:383-386`.

**Open.**  nothing

## `ub_mismatch`

- hash: 757e9c2fdf
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Reports a pointer type-mismatch diagnostic (null pointer, misaligned address for `1 << d->log_align`, or insufficient space) and aborts if `abort_` is set.

**Needs.**
1. `d` and `d->type` are valid and `d->log_align < 8 * sizeof(uintptr_t)`.

**Checked by.**
1. L394 (`(uintptr_t)1 << d->log_align`), L398 (bounds check on `d->check_kind`), L399–421 (`!p`, `p & (align - 1)`, else insufficient space).

**Tried.**  Inspected `lib/ubsan.c:388-422`.

**Open.**  nothing

## `__ubsan_handle_type_mismatch_v1`

- hash: 2cb0a128f7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Recoverable UBSan entry point for type/alignment/null pointer mismatch (`ub_mismatch(d, p, 0)`).

**Needs.**
1. Matches `ub_mismatch` preconditions.

**Checked by.**
1. L426.

**Tried.**  Inspected `lib/ubsan.c:424-427`.

**Open.**  nothing

## `__ubsan_handle_type_mismatch_v1_abort`

- hash: 2447d05a1c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Aborting UBSan entry point for type/alignment/null pointer mismatch (`ub_mismatch(d, p, 1)`).

**Needs.**
1. Matches `ub_mismatch` preconditions.

**Checked by.**
1. L431.

**Tried.**  Inspected `lib/ubsan.c:429-432`.

**Open.**  nothing
