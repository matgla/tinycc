# -Wformat checks only the first 8 arms of a conditional format

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-09 (Sonnet review of `attr_format_cond_arm`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A format given as a chain `c1 ? "a" : c2 ? "b" : ...` is checked arm by arm, but arms past FMT_ARMS_MAX (8) are freed and
only marked non-literal, so a wrong 9th or later arm is never checked. gcc checks every arm.

## Reproducer
out/n5.c (`// diag: -Wformat`, `myp` is `format(printf,1,2)`), args `(c, v)` both int:
```c
myp(c==1?"%d":c==2?"%d":c==3?"%d":c==4?"%d":c==5?"%d":c==6?"%d":c==7?"%d":"%s", v);               // 8 arms: warns
myp(c==1?"%d":c==2?"%d":c==3?"%d":c==4?"%d":c==5?"%d":c==6?"%d":c==7?"%d":c==8?"%d":"%s", v);     // 9 arms: gcc warns, tcc silent
```
| compiler | line 7 (8 arms) | line 8 (9 arms) |
|---|---|---|
| gcc 14 -Wformat | warns | warns |
| clang -Wformat | warns | warns |
| tcc -O0/-O1/-O2/-Os | warns | no warning |

Judge verdict `o0` (diag mode; host messages checked by the verifier with gcc and clang). Also out/n3.c (10 arms): the
same, tcc silent on the 10-arm line. The nested chain merges the inner conditional's arms into the outer record
(l.1192-1197), so the outermost record receives 1 + 8 arms and the last one (`"%s"`) is the one freed.

## Root cause
source/frontend/gen/expr/attr_checks.c: attr_format_cond_arm l.1194-1197 (`else tcc_free(fmt_cap.res.s[i]), a->nonlit = 1;`) and
l.1202 (`&& a->n < FMT_ARMS_MAX`, else l.1205 nonlit). The fixed `s[FMT_ARMS_MAX]` array drops arms silently; nonlit only
suppresses the -Wformat-nonliteral view, not an "arms were dropped" fact.

Missing condition: the arm list must hold every arm of the conditional (or the check must say it gave up), instead of discarding arms past 8 as if they were non-literals.

## Regression lock
none

## Likely fix
Grow FmtArms.s dynamically (tcc_realloc) or raise the cap; at least keep the cap but check each arm as it arrives.

**Fix complexity:** S
