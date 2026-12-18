# lib/ssp.c

## `__stack_chk_init`

- hash: 3b210cd772
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Mixes `__stack_chk_guard` with `clock_gettime(CLOCK_MONOTONIC, &ts)` and `seed`, clears the low byte to 0, and forces a non-zero upper value (`0xff0a0d00u`) if `g >> 8` becomes 0.

**Needs.**
1. Local `struct timespec` (`long tv_sec; long tv_nsec;`) and `CLOCK_MONOTONIC` (`2`) match the C library/kernel `clock_gettime` ABI.
2. `ts` is initialized before `clock_gettime` so a failing or stubbed call leaves deterministic values.
3. The resulting `__stack_chk_guard` has low byte `0` (terminator canary) and non-zero upper bits (`g >> 8 != 0`).
4. `__stack_chk_init` runs at startup before any `-fstack-protector`-protected function copies `__stack_chk_guard` to its stack.

**Checked by.**
1. NOTHING in `lib/ssp.c:32-37` (`struct timespec` and `CLOCK_MONOTONIC` are hardcoded instead of including `<time.h>`, assuming `time_t` is `long` and `CLOCK_MONOTONIC == 2`).
2. `lib/ssp.c:47` (`struct timespec ts = {0, 0};`).
3. `lib/ssp.c:53-55` (`g &= ~(uintptr_t)0xff; if (!(g >> 8)) g = 0xff0a0d00u;`).
4. YasOS `crt1` startup order (comment at `lib/ssp.c:18`).

**Tried.**  `out/p02_ssp.c`, `out/p06_ssp_init.c`, `out/p09_ssp_edges.c`, `out/p12_ssp_guard.c` (`// flags: -fstack-protector-strong`, all `same` under `DIR/judge`).

**Open.**  On bare-metal `mps2-an505` (used by `DIR/judge`), `libtcc1-bm` omits `ssp.o` (`tests/ir_tests/qemu/mps2-an505/Makefile:148-149`: newlib lacks `clock_gettime` and provides its own `__stack_chk_guard`/`__stack_chk_fail`, and `armv8m-libtcc1.a`'s `ssp.o` uses YasOS R9-relative GOT), so `__stack_chk_init` could not be directly executed against YasOS's `clock_gettime` in `DIR/judge`.

## `__stack_chk_fail`

- hash: 620bd8b087
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: weak noreturn failure handler that writes `"*** stack smashing detected ***: terminated\n"` to fd 2 and calls `abort()`.

**Needs.**  None beyond the types (`write` and `abort` declarations match the C library).

**Checked by.**  `lib/ssp.c:60-65`.

**Tried.**  No dedicated crash program (trivial abort path; `-fstack-protector-strong` prologue/epilogue tested via `out/p02_ssp.c`, `out/p06_ssp_init.c`, `out/p09_ssp_edges.c`, `out/p12_ssp_guard.c`).

**Open.**  Omitted in `mps2-an505` `libtcc1-bm` in favor of newlib's `__stack_chk_fail`.
