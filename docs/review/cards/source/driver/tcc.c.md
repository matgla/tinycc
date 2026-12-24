## `set_environment`

- hash: 10ad1f12ce
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Reads `C_INCLUDE_PATH`, `CPATH`, `YASC_INCLUDE_PATH`, and `LIBRARY_PATH` from the environment and registers non-NULL paths on `TCCState`.

**Needs.**
1. none beyond the types (`s != NULL`).

**Checked by.**  1. `tcc.c:534, 570` pass initialized `s`; lines 282, 287, 293, 298 guard each `getenv` result against `NULL`.

**Tried.**  Judged `out/p4_runtime_check.c` (`same`, 10/14 lines covered; env-var-present branches not set in sandbox).

**Open.**  nothing.

## `yasc_jobs_next`

- hash: 25773afafe
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Drives on-demand yasc module-interface compilation by pushing/popping `yasc_jobs`, detecting import cycles and stale/deep interfaces, and setting `*n` / `*ret` for `main`'s `redo` loop.

**Needs.**
1. When `*ret && s->yasc_need_src`, `s->yasc_need_module` and `s->yasc_need_by` are also non-NULL, and cycle detection clears `yasc_jobs` and sets `*ret = 1` before returning `0`.
2. Already-built (`yasc_built`) module re-requests and stack overflow (`nb_yasc_jobs == YASC_JOBS_MAX`) emit diagnostics, clear `yasc_jobs`, set `*ret = 1`, and return `0`.
3. Pushing a job stores `resume_n = nb_yasc_jobs ? 0 : n_start`, resets `*ret = 0` and `*n = 0`, and returns `1`.
4. When a queued interface build finishes (`nb_yasc_jobs > 0`), failure (`*ret != 0`) reports the error, clears `yasc_jobs`, sets `*ret = 1`, and returns `0`; success records `j->module` in `yasc_built`, restores `*n = j->resume_n`, pops/frees the job, and returns `1`.

**Checked by.**
1. `module.c: yasc_need_build` (7362-7367) always sets all three (`yasc_need_module`, `yasc_need_src`, `yasc_need_by`); lines 371-392 handle cycles.
2. Lines 393-410 check `yasc_built` and `nb_yasc_jobs == YASC_JOBS_MAX` before indexing `yasc_jobs[nb_yasc_jobs]`.
3. Lines 411-418.
4. Lines 420-438 (`j->module`, `j->src`, `j->by` freed, `*n = j->resume_n`).

**Tried.**  Inspected against `tcc.c:454-738` and `module.c:7354-7382`; single-file judge covered 5/52 lines (multi-file `-fmodule-src=` compilation is outside single-file `DIR/judge`).

**Open.**  nothing.
