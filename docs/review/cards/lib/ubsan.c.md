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

