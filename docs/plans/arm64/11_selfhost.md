# 11. Self-host and yasc on both hosts

[Plan index](README.md)

## Goal

tcc builds itself on the rig Pi and on the Mac with `aarch64-tcc` and reaches
a fixpoint; yasc's tests run with the native compiler; a Pi or a Mac can build
the YasOS cross (`armv8m-tcc`) without gcc/clang.

## Fixpoint

stage 1 = tcc built by gcc (Pi) / clang (Mac); stage 2 = built by stage 1;
stage 3 = built by stage 2; stage 2 and stage 3 byte-identical (same flags,
same `-O`).  Then the gate runs with stage 2.

On the shared Pi (step 2 rules): the build runs at `-j 2` under the memory
cap; a full `-O2` build of tcc takes minutes, not hours, so it fits the
rules.

## TODO

- [ ] `configure` on an aarch64 Linux host picks `aarch64-tcc` as the
      native target (as `uname` = YasOS picks the device paths): defaults for
      paths from the multiarch layout, no sysroot.
- [ ] Stage 2 on the Pi at -O0, -O2; stage 3; compare.  Any difference is a
      miscompile of the compiler: bisect by object file (stage-1 objects
      swapped into stage 2 one at a time), then by function, as for the ARM
      self-host; fix the codegen bug, not the function source.
- [ ] `make test-aarch64` with stage 2 on the Pi (the rig runner's native
      mode: compile on the Pi too, `-j 2`).
- [ ] `configure` on macOS (`uname` = Darwin, arm64) -> the Mach-O
      configuration, SDK path from `xcrun`.
- [ ] Stage 2 / stage 3 on the Mac; the macOS gate with stage 2.
- [ ] yasc pytest files: the compiler from `tcc_target.py` instead of the
      hard-coded `armv8m-tcc` (the x86_64 plan's open item; one change for
      every target), the module tests' `.ymi` per target.
- [ ] yasc tutorials and examples build and run natively on both.
- [ ] `build_rootfs.sh` with `CC=aarch64-tcc` for the cross (the
      `-DTARGETOS_YasOS=1` rule of AGENTS.md holds): the cross built by our
      compiler, the ARM corpus identical to the gcc-built cross's.
- [ ] Docs: `docs/native_build.md` gets a "Linux aarch64 / macOS" section.

## Done when

Fixpoint on both hosts; the gates pass with the self-built compilers; the
YasOS cross built by `aarch64-tcc` gives the gcc-built cross's ARM corpus.
