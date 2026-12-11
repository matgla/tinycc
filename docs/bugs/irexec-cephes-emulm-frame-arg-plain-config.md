# irexec: `__emulm` in newlib cephes_emath.c differs after regalloc (plain configure only)

**Status:** open, not root-caused (miscompile or interpreter false alarm) · **Severity:** possible wrong code, -O2 · **Found:** 2026-12-03 (`make test` in a fresh clone, `tests/formal/test_ir_check.py::test_corpus`) · **Reported by:** Claude Opus 5.5

## Summary

The IR interpreter (`scripts/ir_check.py`) finds one difference in
`tests/ir_tests/qemu/mps2-an505/libs/newlib/winsup/cygwin/math/cephes_emath.c` at -O2, but only with a
cross built by plain `./configure --enable-cross --enable-O2`. That cross uses glibc's /usr/include, has no
`-DTARGETOS_YasOS=1`, and does not define `__GNUC__`. The build_rootfs cross checks the same file with 0
differences (368 checks against 367), so the headers change the code that reaches the faulty pass.

```
-O2 irexec: .../cephes_emath.c:__emulm: after regalloc: input 0: event 1, call __eaddm:
  argument 0 is 0x700fffec (or what it points to), was 0x700fffec (frame) (at 165)
```

The argument has the same address before and after regalloc. The difference is in what it points to: the
frame bytes behind `&local` passed to `__eaddm` are not the same after register allocation. The likely cause
is a store into that local that went missing or moved past the call, or a spill slot that overlaps it.

## Reproducer

```bash
git clone <tinycc> t && cd t && ./configure --enable-cross --enable-O2 && make cross   # plain config
make test-submodules        # fetches newlib
.venv/bin/python scripts/ir_check.py -O 2 -n 15 \
  tests/ir_tests/qemu/mps2-an505/libs/newlib/winsup/cygwin/math/cephes_emath.c
# -> 1 differences   (the build_rootfs cross: 0)
```

## Root cause

Unknown. Next step: `-E` the file with the plain cross, reduce `__emulm` with the interpreter as the oracle,
then compare the before/after-regalloc IR around call 165 (see docs/ir_checks.md).

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Cause not isolated: an interpreter difference after regalloc in __emulm only under the plain cross build; needs a reduction first, then a fix in regalloc.c or in whatever pass moved a store past the call.)
