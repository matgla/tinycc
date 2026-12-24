# 2. Test gate: qemu-user, the rig Pi, ABI cross-checks

[Plan index](README.md)

## Goal

Before the backend: `make test-aarch64` runs the IR programs and the GCC
torture suite with `aarch64-tcc`, executes them, and compares against a
baseline that may only grow.  It is the x86_64 gate
([`scripts/x86_64_gate.py`](../../../scripts/x86_64_gate.py),
`tests/ir_tests/tcc_target.py`) with an executor in front.

## Where the programs run

| Where | How | Used for |
|---|---|---|
| dev box | `qemu-aarch64-static -L $AARCH64_SYSROOT prog` (binfmt not required) | every commit, `make test-aarch64` |
| rig Pi | ssh, a work dir, `nice`, few jobs | each sub-gate, benchmarks (step 8), self-host (step 11) |
| aarch64 host | directly | when `uname -m` = aarch64 (the Pi itself, a Mac's Linux VM) |

qemu-user differences to know: no 16 KB page check (a 4 KB-aligned binary
runs under qemu but not on the Pi: the gate's "Pi" runs are what catch
layout bugs); `-L` resolves the interpreter and libraries; signals and
`/proc/self` mostly work; timing tests are excluded.

### The shared rig Pi

Decided 2026-12-22: the gate shares the rig Pi (`mateusz@192.168.0.113`, Pi 5
8 GB, Debian 12 bookworm, kernel `6.12.93+rpt-rpi-2712`, glibc 2.36, gcc
12.2, 4 cores, 16 KB pages) with the board runs and the Minecraft server
(`minecraft.service`, up to 5 GB heap: ~3 GB left).

Rules for the remote runner:

- Its own directory: `~/tcc-aarch64/<run-id>/`, removed after the run; never
  inside the board runner's directories.
- `nice -n 10`, at most 2 jobs (`-j 2`), each test under `timeout` and
  `ulimit -v 1 GB`; the whole run under `systemd-run --user -p MemoryMax=2G`
  so the Minecraft server and the board tools are never pushed out.
- No board lock: the gate touches no probe or tty.  Benchmarks (step 8) do
  wait until no board lock is held (`scripts/rig/boards.py list`) and note
  whether players are online, since both skew timing.
- Binaries are built on the dev box and copied (rsync of one tarball per run);
  only self-host (step 11) compiles on the Pi.

## Harness

- `tests/ir_tests/tcc_target.py`: target `aarch64` -> `aarch64-tcc`, an
  executor prefix from `TCC_TEST_EXEC` (`qemu-aarch64-static -L ...` or
  `scripts/rig_exec.py`), `.expect` lookup `<test>.aarch64.expect` ->
  `<test>.lp64.expect` -> `<test>.expect`.
- `scripts/rig_exec.py`: batch mode for the Pi -- collect the binaries of a
  pytest run, ship one tarball, run them there with the rules above, bring back
  stdout/exit codes; pytest then compares locally.  (One ssh per test is too
  slow for 16K tests.)
- `scripts/aarch64_gate.py`: `x86_64_gate.py` parametrised by target (merge
  them into `scripts/target_gate.py --target=...`, keeping both entry
  points).
- Lists: `tests/ir_tests/aarch64_exclusions.txt` (with reasons; may only
  shrink), `aarch64_baseline.txt`.  Start the exclusions from x86_64's
  ARM-by-design entries; x86-only asm tests excluded until step 9 writes their
  A64 counterparts.
- Torture: `tests/gcctestsuite/conftest.py` selects by target already;
  `dg-skip-if` / `dg-do target` get aarch64 names (`aarch64*-*-*`), `lp64`.
- Makefile: `test-aarch64`, `test-aarch64-update`, `test-aarch64-rig`
  (same run through the Pi), `aarch64-runtime` (libtcc1 for the target).
  `make test` runs `test-aarch64` when a sysroot is configured.

### Per-target expects

Most x86_64 `.x86_64.expect` files encode LP64 widths, not x86: when the
aarch64 output matches, rename to `<test>.lp64.expect` (one file for both).
Where plain `char` signedness or `long double` decide the output, the
aarch64 file is written from the Pi's gcc output, only where gcc -O0 and -O2
agree and gcc exits 0 (the x86_64 rule).

## ABI cross-checks

`tests/ir_tests/test_aarch64_abi.py`, beside `test_x86_64_abi.py`: the same
generated programs (struct arguments and returns of every size 1..40, HFAs of
float/double with 1..5 members, mixed int/FP, varargs, `_Complex`, aligned
structs, `long double`, `__int128` after step 6), half compiled by
`aarch64-tcc`, half by gcc, linked by gcc, at -O0..-O2, both directions.
gcc: `aarch64-linux-gnu-gcc` on the dev box when installed, otherwise the
objects are built on the Pi (the runner compiles the gcc half there).

## TODO

- [ ] `tcc_target.py`: aarch64 entry, `TCC_TEST_EXEC`, the three-level expect
      lookup (lp64 level used by x86_64 too, no x86_64 result changes).
- [ ] `scripts/target_gate.py` from `x86_64_gate.py`; the x86_64 entry point
      calls it; `make test-x86_64` unchanged in result and time.
- [ ] `aarch64_exclusions.txt`, empty `aarch64_baseline.txt`, update mode
      refusing a grown exclusion list.
- [ ] Makefile targets; `make test-aarch64` runs (everything fails at the stub)
      in under 2 minutes at -j32 under qemu.
- [ ] `scripts/rig_exec.py` batch runner with the rig rules (work dir, nice,
      -j 2, MemoryMax, cleanup); a dry run over 100 hello-worlds built by the
      Pi's gcc.
- [ ] Install `aarch64-linux-gnu-gcc` on the dev box if Fedora's cross
      packages reach glibc headers through the sysroot; else the gcc half on
      the Pi.
- [ ] `test_aarch64_abi.py` generator shared with `test_x86_64_abi.py` (move
      the generator into a module both import).
- [ ] Rename LP64-only `.x86_64.expect` files to `.lp64.expect` as aarch64
      matches them (done gradually, from step 3 on).

## Done when

`make test-aarch64` and `make test-aarch64-rig` run end to end and report 0
passing against an empty baseline; the x86_64 gate unchanged.
