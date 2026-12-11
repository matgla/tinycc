# Local review pipeline, 2026-12-05: stage-3 reports and tooling gaps

These are the outputs of the experiments that became `scripts/bugdesk_review.py` (setup `next35`: a Qwen3.8-Flash-Next
analyst and a Qwen4-35B-A3B coder, with one revision loop). The stage-3 report (`bugdesk_reports.report`, written by
Flash-Next) comes from the evidence file next to it. They are kept as the models wrote them. What each one turned into:

| file | loop | what it became |
|---|---|---|
| next35-l2_rcmp2.report.md | rcmp_can_drop + barrel_shift.c, loop 2 | the known [redundant-cmp barrel-shift bug](../../bugs/redundant-cmp-ignores-barrel-shift.md); `TCC_DISABLE_PASS=ra:redundant_cmp` fixes it |
| next35_rcmp2.report.md | the same, loop 1 | the same bug; its evidence was gathered without the irexec dumps |
| next35-l2_gdcse.report.md | gdcse_apply, loop 2 | root cause "not established", which is correct. Checked by hand and filed as [cgoto-fallthrough-value-computed-after-label](../../bugs/cgoto-fallthrough-value-computed-after-label.md); not the gdcse bug |
| tooling-gaps.md | the gaps named from the reports above | filed after checking: [ir-dump-hides-orig-index-side-tables](../../bugs/ir-dump-hides-orig-index-side-tables.md), [ir-dump-sections-do-not-name-function](../../bugs/ir-dump-sections-do-not-name-function.md). Its second gap (no IR right before a pass) was not filed: `-dump-ir-passes` already gives it |
