# source/opt/util/pass_disable.c

## `tcc_ir_opt_pass_disabled`

- hash: d947916c42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if `name` equals one whole token of the TCC_DISABLE_PASS list (separated by commas/whitespace), else 0.

**Needs.**
1. Env unset (or CONFIG_TCC_DEBUG_ENV off) or name NULL gives 0, no deref.
2. Separators (runs of ',' and whitespace) are skipped, including leading and trailing ones; no infinite loop on an empty token.
3. A token matches only if its whole length equals strlen(name): no prefix or substring match.
4. Every token is tested, not only the first.
5. isspace gets an unsigned char value (no UB for bytes >= 0x80).
6. An empty name matches nothing (tokens are never empty).

**Checked by.**
1. line 26
2. lines 31-34 (p always advances past separators; the token loop at 36 advances at least one char since *p is non-separator)
3. line 39 (len == nlen before strncmp)
4. line 30 loop continues after a failed compare
5. line 31, 36 cast
6. lines 33, 36-39: len>=1, so nlen==0 never equals len

**Tried.**  Nothing broke; no NOTHING items. Ran out/a.c with TCC_DISABLE_PASS="icf, foo,,codegen:const_reg_copy": same, 16 of 18 lines ran (not 27, 34).

**Open.**  Weak: only one program ran. pass_disable_list() (the getenv wrapper, macro TCC_DBG_ENV_STR) was not read beyond its use; it presumably caches the value. Callers that cache the result (const_reg_copy_off in arm-thumb-emit.c:2416) are not reviewed.
