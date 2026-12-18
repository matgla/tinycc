# source/driver/tcc_format.c

## `ft_add_type`

- hash: fc9c151b71
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends the token's text to the typedef-name list unless it is not an identifier, is a keyword, or is already a known type name.

**Needs.**  1. i is a valid token index (ft_is_id checks the range).
2. The token is a name, not a keyword in this context (ft_kw depends on neighbours).
3. Caller passes the right token (a typedef's declared name; `T` in `T *x;`).

**Checked by.**  1. tcc_format.c:670 ft_is_id. 2. :670 ft_kw. 3. NOTHING for ft_collect_typedefs picking the right token (see that card); the statement-start caller (:1903) checks `T * id` shape.

**Tried.**  a1.c, b1.c (typedef shapes): same; ft_add_type ran 8/8.

**Open.**  Allocation size len+1 is fine; ft_grow cannot overflow for realistic sizes.

## `ft_sig_kind`

- hash: 634ec25640
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for tokens that are not a line comment, block comment or directive.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing; trivial.

**Open.**  nothing

## `ft_prev_sig`

- hash: b473ed91d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of the closest earlier token that is significant and not in an `#if 0` verbatim run (verbatim==1), else -1.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  y1.c (yasc `*@(const, view)`, opus verification): ran 4 of 5 lines (not 689, the -1 return); same.

**Open.**  nothing

## `ft_next_sig`

- hash: feac86c82d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Index of the closest later significant token not in an `#if 0` run, else -1.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing; trivial.

**Open.**  nothing

## `ft_ptr_maybe`

- hash: 7002ec938c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the `?` token i is a yasc nullable-pointer marker (after `*`/`[`, `?out` after `(`/`,`, or glued/after a type word before `owned`/`view`).

**Needs.**  1. i is `?` (checked :708).
2. A conditional's `?` is never taken for a pointer mark: after `*` or `[` a `?` cannot be a conditional; after a KW_TYPE/KW_YPARAM word, `?` before `owned`/`view` only.
3. p/n valid when used (ft_kw_raw and memcmp guard p<0 via ft_is_id; line 718 ft_kw_raw(st,p) with p=-1 returns 0).

**Checked by.**  1. :708. 2. :711, :714-721 by token shape; a C conditional `a ? view : b` with a variable named view after a type-named `a` or glued `x ?view:y` is classified as pointer-maybe (spacing only). 3. :718 via ft_is_id range check.

**Tried.**  Spacing only; a wrong answer changes layout, and ft_glue guards token gluing. Not run with `?` tokens (lines 710-721 never ran in any program I tried; yasc programs not tried).

**Open.**  yasc conditional `x ?view : y` with a glued view name was not tried.

## `ft_ptr_group`

- hash: a8993f91fd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i is the `@` of a `*@(...)` / `*?@(...)` pointer group.

**Needs.**  1. i is `@` followed by `(` and preceded by `*` or a pointer `?`.

**Checked by.**  1. :728, :732.

**Tried.**  y1.c (opus verification): `const int *@(const, view) p`, `int *@(restrict, view) q`: 6 of 6 lines ran, same.

**Open.**  `*?@(...)` (after a pointer `?`) not run.

## `ft_in_ptr_group`

- hash: dc46109c2a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i lies inside the parentheses of a pointer's `@( )` group at its own level, scanning back over ids and commas.

**Needs.**  1. Only ids and commas between i and the `(`.
2. Nested parens balanced by depth.
3. prev_sig returns -1 at start (loop ends, returns 0).

**Checked by.**  1. :744. 2. :740-742. 3. :739 loop condition k>=0.

**Tried.**  y1.c (opus verification): the words inside `*@(const, view)` / `*@(restrict, view)`: 7 of 10 lines ran (not 741, 745-747), same.

**Open.**  nested parens inside the group (741) and a non-id/comma token (745) not run.

## `ft_collect_typedefs`

- hash: a753a1565d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pre-pass: registers as a type name the last non-keyword identifier before the `;` of each typedef (also the identifier after `*` inside one paren level).

**Needs.**  1. The declared name is the last identifier at depth 0, or the `(*name)` of a function pointer.
2. Parameter names inside parens are not mistaken for it.
3. `typedef int A, *B;` registers every declarator (A and B).
4. Scope: typedef names are global for the whole file.

**Checked by.**  1. :768-769 for the simple case. 2. NOTHING: `typedef int (*fn)(char *x);` leaves last == x (depth 1 after `*`), so x is registered and fn is not. 3. NOTHING: only the last declarator (B) is registered, A is not. 4. NOTHING.

**Tried.**  a1.c, b1.c: typedef fn-pointer with `char *x` parameter, comma-lists, block-scope shadow `int T`, `T * k`, `a*-b`, `a/ *p`, wide ColumnLimit 40: all same (judge). A wrong type set only changes spacing/wrapping; ft_glue keeps tokens apart and no program found a changed token.

**Open.**  Whether a mis-registered name can change a role in a way that makes spacing or wrapping alter the tokens or the build; the over/under-registration (2, 3) is real but only seen to change spacing.

## `ft_comment_says`

- hash: 3def7702cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if comment token i contains `tcc-format <what>` or `clang-format <what>` followed by a non-identifier char or the comment end.

**Needs.**  1. what is `off`/`on`.
2. Matches only a directive, not prose.
3. Bounds stay inside the token.

**Checked by.**  1. callers pass literals. 2. NOTHING: any occurrence inside a comment counts (`/* see tcc-format off here */`), also inside a doc comment. 3. :786 loop bound.

**Tried.**  b2.c and c1-c3: directive recognised; prose use not tried beyond reading.

**Open.**  prose mentions switching formatting off

## `ft_tok_end_line`

- hash: e1ee2f1307
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Line number of the last line of token i (its start line plus the newlines inside it).

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing; trivial.

**Open.**  nothing

## `ft_pp_name`

- hash: b26f422a6b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies the directive's name into buf (at most size-1 chars), mapping `if 0` to `if0`.

**Needs.**  1. buf size 16 holds the name; truncation harmless.
2. `if 0` is mapped only when the condition is exactly 0: `#if 0 || 1` and `#if 0 + 1` also give `if0` (p+1 is not an idchar), so an active body is treated as dead.

**Checked by.**  1. :811 n < size-1. 2. NOTHING.

**Tried.**  a2.c: `#if 0 || 1` and `#if 0 || Z` bodies: judge same (a verbatim body is copied unchanged, so the only effect is an unformatted region).

**Open.**  Whether the dead/active mix-up changes tokens when `#if 0 || 1` body is not verbatim-copied (it is copied; looks harmless).

## `ft_mark_verbatim`

- hash: 5ec40989b3
- status: draft
- report: format-off-region-closed-on-same-line-duplicates-comment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Marks tokens of `#if 0` bodies verbatim=1 and tokens of lines after a `tcc-format off` comment up to the `on` comment verbatim=2.

**Needs.**  1. The region ends at the matching `endif` / depth-0 `else`/`elif`.
2. Every token of the off region is later copied exactly once.
3. The `on` comment ends the region without being copied twice: it must not share a line with a verbatim token, because the layout copies whole source lines (:2863-2876 ft_copy_lines).
4. An `off` comment's own line stays formatted.

**Checked by.**  1. :838-844. 2. :854-855. 3. NOTHING: `on` at :852 breaks before marking it, so a trailing `/* tcc-format on */` after verbatim tokens is copied with the line and laid out again. 4. :854 `line > from`.

**Tried.**  c1.c, c3.c, b2.c: hit. `// tcc-format off\nint y = 2; /* tcc-format on */` -> token check fails (also not idempotent). Own-line `on` is fine. #if 0 with #else/#elif/#endif and nested: same (a2.c, c2.c).

**Open.**  Off region inside `#if 0`, or `#if 0` straddling an off/on pair: not tried.

## `ft_at_bol`

- hash: c59674f062
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the output is empty or ends with a newline.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing; trivial.

**Open.**  nothing

## `ft_trim`

- hash: c6cbac4882
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Removes trailing spaces and tabs from the sink and re-terminates it.

**Needs.**  none beyond the types

**Checked by.**  none needed (trivial)

**Tried.**  nothing; trivial.

**Open.**  nothing

## `ft_newline`

- hash: f61943f4cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Ends the current output line (trimming trailing blanks) and, if blank, ensures one empty line before the next.

**Needs.**  1. No newline is written at line start.
2. A single blank line, not two.
3. out_line stays equal to the number of newlines written.

**Checked by.**  1. :883. 2. :888 (checks the byte before the last newline). 3. :886, :890.

**Tried.**  a1/b1/b2: same.

**Open.**  Sink other than the main output (junk) is also counted in out_line; not examined.

## `ft_align_comments`

- hash: 62eb11e1e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites st->out so trailing `//` or single-line block comments on consecutive output lines start in one column (longest code + 1), continuation comment lines following them included.

**Needs.**  
1. Entries are in output order and `ws_start <= cstart` are offsets into st->out, ascending and non-overlapping.
2. Only blanks between code and comment change: the comment text and all tokens stay (ft_verify rechecks this).
3. `code_col` is the real output column at `ws_start`, so `target - col >= 1` spaces make the comment start at `target`.
4. A group is only lines with out_line adjacent; a line with a no-space block comment is skipped, but still raises target.

**Checked by.**  
1: ft_comment (ft_add_align) records offsets from sink->size, only when sink == &st->out; the loop copies from..ws_start monotonically (2167, 2169).
2: 2167-2169 copies bytes verbatim and replaces only the blank run; ft_verify (2900) is the net behind it.
3: 2158-2159 target is the max of code_col+1 over the group, so target-col >= 1 for lines with code (2168).
4: 2155 adjacency by `line`; 2163-2166 skip rules. Whether `out_line` counts lines inside multi-line tokens is NOTHING here (ft_newline elsewhere; only affects looks).

**Tried.**  Ten programs under the format judge (out/d2.c is rejected: tcc -O0 refuses its `cast<int>`, a program error) (ColumnLimit 1, 30, 40, 50, -3, tabs, allman, designators, directives with comments, continuation comments, no-space `/* c */`, wrapped lines with trailing comments): format round trip, second run and rebuild all same. 23 of 26 lines ran; 2151 (naligns == 0) and 2164-2166 (continuation with target 0) not.

**Open.**  Line 2164-2166: a continuation-only group (target 0) looks unreachable, not shown. Whether out_line stays in step with multi-line block comments/directives: not read (ft_newline not in the group).

## `fw_atomic_paren`

- hash: f5624fa5ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when the '(' at s[i] holds a pointer word's, attribute's or `@` word's arguments (so it gives no break points), else 0.

**Needs.**  
1. `s[from, i)` is the current line segment, i > = from.
2. Words list is complete for the constructs the wrapper must not split.

**Checked by.**  
1: callers pass `from` as the line start (2344); loops stop at `from` (2211, 2214, 2216).
2: NOTHING beyond the table (a missing word only changes where a long line is wrapped; ft_verify keeps tokens).

**Tried.**  A missing word is a layout choice, not a miscompile. Attribute and `defined(` lines ran at ColumnLimit 30-50 under the judge: same.

**Open.**  Lines 2212, 2217 (`@(`, `@word(`) not run: yasc only.

## `fw_cast_word`

- hash: 1dad5eba14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when the '<' at s[i] follows the whole word `cast` or `unsafe_cast`.

**Needs.**  none beyond the types.

**Checked by.**  none.

**Tried.**  Trivial predicate; answer 0 only loses break points.

**Open.**  2229-2231 not run (needs yasc).

## `fw_designator`

- hash: b490e72568
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when the text before ` = ` at s[a,end) is a chain of `.name` / `[...]` designators that begins at a, or follows `{` or `,`.

**Needs.**  
1. s[a,end) is the segment of one line; brackets in it balance.
2. Strings in `[...]` do not hide brackets (`["]"]` is not a constant expression, so none).
3. A statement `x.y = 1,` at depth of a '{' is not misread as designator: caller requires k->o[d-1].kind == '{'.

**Checked by.**  
1: callers pass a = line start (2383); the loops stop at `a` (2242, 2246, 2252, 2256).
2: NOTHING: 2246-2251 does not skip quotes/chars; a `[` inside a char literal `'['` in an index could unbalance. Only changes where the line is wrapped, and tokens are rechecked by ft_verify.
3: 2383 d>0 and the open brace kind.

**Tried.**  Designators with nested `[1] =`, `.arr = {[2] = 3}` run (b1): same. Layout only; no miscompile path (wrapping only changes blanks and ft_verify checks tokens).

**Open.**  Brackets in char literals inside an index not run.

## `fw_closed_by`

- hash: 978d5378dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when the bracket at s[i] is closed before b on the same segment, skipping quoted text.

**Needs.**  
1. s[i] is an opener; the segment [i,b) is within one line.
2. Quote skipping stops at a newline.

**Checked by.**  
1: caller 2349-2352 passes c == '(' at i.
2: ft_skip_quoted stops at '\n' and at end (280-289).

**Tried.**  Used only for break candidates; a wrong answer changes layout. Ran with calls at ColumnLimit 1-50: same.

**Open.**  2273-2274 (a quote in the scanned range) mostly not run.

## `fw_more`

- hash: 65e779bab6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when something other than blanks stands in s[i,b).

**Needs.**  none beyond the types.

**Checked by.**  none.

**Tried.**  Trivial.

**Open.**  nothing

## `ft_same_text`

- hash: 38de40cb95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Compares two token texts: exactly (mode 0), ignoring all blanks (1, comments) or blanks before line ends (2, directives).

**Needs.**  
1. Mode 0 compares bytes: strings, numbers, ids, punct unchanged.
2. Mode 1 for comments hides every whitespace difference inside comments only; it must not hide a difference that changes code: `//` comment text is on one line, block comment text is not code.
3. Mode 2 for directives (kind FK_PP): blanks before a newline may differ, other bytes may not. A directive with a trailing backslash splice keeps the line structure.
4. The two loops end together: both exhausted -> 1.

**Checked by.**  
1: 2583-2584.
2: kinds LCOM/BCOM only (2622); a comment's content cannot reach the compiler. A `//` comment containing a backslash at the line end is refused by the lexer (362-363), a case where blank changes would matter.
3: 2592-2599: only blanks before a '\n' present in both are skipped (the `ii == al` or '\n' test on both sides); a blank run before the end of text on one side only is not skipped on the other (2597 both required) -- fine. But a `\` splice inside a directive: a splice followed by blanks `\ \n` is not a splice for the compiler; changed bytes are not hidden (mode 2 skips blanks before '\n' only when both have a line end).
4: 2600-2601.

**Tried.**  Mode 1 in comments inside a PP line is part of the FK_PP token (mode 2), so blank changes inside a block comment in a directive are visible (conservative). Format judge ran directives with comments: same.

**Open.**  A directive whose blanks change meaning: stringizing `#define S(x) # x` and `#define X "a  b"` quoted blanks sit in strings in the directive; mode 2 compares only blanks before newlines, so those are checked exactly. Not run: a `'` odd quote in a directive.

## `ft_verify`

- hash: ac2f4569be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Re-lexes st->out and returns -1 (printing a bug message) unless it has the same token kinds and texts (modulo comment/directive blanks) as st->toks, else 0.

**Needs.**  
1. The output lexes without error and has as many tokens as the input.
2. Each pair of tokens agrees in kind and text under its mode.
3. The check uses the same lexer as the input, so a bug that changes the token boundaries in the same way on both sides is not seen (a lexer defect: `a+ +b` vs `a++b`).
4. Token order is compared, not the gaps: two tokens glued by the formatter (`+` `+` -> `++`) change n and are seen; a glued pair that lexes the same way (`a` `b` -> `ab`) changes the kinds/text and is seen.

**Checked by.**  
1: 2615-2618.
2: 2620-2629.
3: NOTHING (shared lexer); ft_lex punctuators come from ft_puncts: a glued `+` `+++`-like pair lexes greedily the same on re-lex, with different counts, hence seen.
4: yes by n and text.

**Tried.**  A gap-dependent meaning: `x = a - -b` -> `a--b` changes n, seen. `#define F(x) x` `F (` vs `F(` for function-like macros: PP token is compared with mode 2 which does not hide a blank between name and `(` inside the directive, but between a use `F (1)` and `F(1)` in code is a different matter: both lex to the same tokens, and the preprocessor treats them the same (the definition is the one that matters). Alignment programs ran through it: same.

**Open.**  Not tried: a `-format` rewrite that inserts a blank into an object-like-macro use or between `#` and a stringizing operand on a non-directive line; the ft_verify cannot tell, it ignores gaps. In a `#define` the stringizing operand is inside the FK_PP token (exact except at line ends).

## `ft_style_preset`

- hash: cb65f9b20b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets the four brace-wrap flags from a BraceStyle word; an unknown word leaves all 0 (attach).

**Needs.**  none beyond the types.

**Checked by.**  none.

**Tried.**  Trivial: unknown words fall to attach after a warning (2728-2729).

**Open.**  nothing

## `ft_bool`

- hash: 84798340ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 for "true", "yes" or "1".

**Needs.**  none beyond the types.

**Checked by.**  none.

**Tried.**  Trivial: 'no' answer is the safe default. out/e1.c (AllowShortCaseLabelsOnASingleLine: true, DisableFormat: false) and out/e2.c (DisableFormat: yes) ran both lines: same.

**Open.**  nothing

## `ft_abs_path`

- hash: d49ce8fa70
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Writes the absolute path of `in` with `.`, `..` and `//` removed into out[size], via cwd for relative paths.

**Needs.**  
1. The result fits out[size]: tmp and cwd are bounded by their buffers.
2. At most 256 segments are kept; a deeper path silently loses segments (2680).
3. `..` at the root stays at the root; symbolic links are not resolved.
4. `in` + cwd fit tmp (snprintf truncates).

**Checked by.**  
1: callers use out of 2048 and tmp is 2048: output is shorter than tmp, snprintf with size-l at 2686 is bounded (l <= size - 1).
2: NOTHING: deeper than 256 segments drops later segments, so the file path becomes a different (shorter) path; the style/ignore lookup then goes to a wrong directory. A path that deep (> 256 components) in a test is possible but only for the lookup of .tcc-format files.
3: 2675-2678.
4: truncation to 2047 chars cuts the last name: the style lookup is wrong again.

**Tried.**  Not run through the judge (the judge's file path is fixed). Judge lines: 15 of 23 ran, 2668-2670 (cwd), 2674-2678 (`.`/`..`) not.

**Open.**  Over-deep paths (> 256 segments) and paths > 2047 bytes: wrong style/ignore lookup, not a miscompile; not shown.

## `ft_read_style`

- hash: 688e0101e1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: deciding

**Says.**  Reads `Key: value` lines of a .tcc-format into the style; 0 if the file is not there.

**Needs.**  
1. Lines longer than 255 bytes: fgets splits them and the tail is read as a new line.
2. Values are clamped where later code needs it: indent, cont 0..16; column?
3. `#` begins a comment even inside a value; atoi of garbage gives 0.
4. A ColumnLimit <= 0 is handled by the user of s->column.

**Checked by.**  
1: NOTHING: a long line splits into a bogus key line (warning only).
2: 2741-2744 clamp indent and cont; `column` unchecked: NOTHING here. Judge ran -3 and 1: same (c1, c2), so the wrapper tolerates them.
3: by design.
4: c1, c2 ran.

**Tried.**  ColumnLimit 1, -3; IndentWidth 0, ContinuationIndentWidth 0; BraceStyle bogus with a trailing `# neg` comment: formatted, second run unchanged, builds the same.

**Open.**  DisableFormat true, AllowShortCaseLabels not run (lines 2724-2734 partly).

## `ft_ignored_by`

- hash: 09bfa79b7d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when .tcc-format-ignore in `dir` has a glob that matches the file's path below dir (or its base name when the pattern has no slash).

**Needs.**  
1. rel is the file's path below dir; the ignore file is read line by line with lines up to 511 bytes.
2. A pattern longer than the buffer is split in two lines (a tail may match something else).
3. Failure to open means not ignored (safe: formats).

**Checked by.**  
1: ft_load_style 2804 passes abs + strlen(dir) + (dir[1] != 0).
2: NOTHING; a 600-byte line splits, only theoretical.
3: 2758-2759.

**Tried.**  Judge has no .tcc-format-ignore in its tree; not run (8 of 23 lines).

**Open.**  The effect of an ignore is that the file is left as it is: safe direction.

## `ft_load_style`

- hash: ec0d124e1d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the style for a file (defaults, then the nearest .tcc-format found walking up from the file's directory), or 1 when a .tcc-format-ignore above the file matches it.

**Needs.**
1. The upward walk visits every ancestor directory exactly once, ends at "/", and never runs past the dir buffer.
2. `abs + strlen(dir) + (dir[1] != 0)` is the path of the file below dir (no leading slash), also for dir == "/".
3. The nearest .tcc-format wins and later ones are not read (have_style).
4. Style values are valid for the layout code: indent/cont in 0..16, column usable (0 = never break).
5. Every key line is read whole (lines over 255 characters are not split into two).
6. The absolute path equals the real one (symlinks, depth over 256 segments, long paths).
7. A .tcc-format-ignore in any ancestor is consulted; a stdin file with no name is never ignored.

**Checked by.**
1. 2793-2812 (strrchr, the "/" breaks at 2798 and 2810); abs is capped at 2048 by ft_abs_path's snprintf (2686).
2. 2804 (the +1 for "/" is the dir[1] != 0 term).
3. 2806 have_style.
4. 2741-2744 clamp indent and cont. ColumnLimit: NOTHING (atoi at 2736, negative or 1 reach the formatter unchecked).
5. NOTHING (fgets line[256] at 2700 splits a long line; the tail is read as a new line).
6. NOTHING (ft_abs_path 2675 resolves ".." lexically, 2680 drops segments past 256 silently).
7. 2804 (for_file non-null only).

**Tried.**
- 4: out/a1.c ColumnLimit -1, out/a2.c ColumnLimit 1, out/a3.c ColumnLimit 99999999999999 with IndentWidth 16 / cont 0, out/b4.c ColumnLimit 10 with IndentWidth 16 and linux: all same.
- 4: out/a4.c IndentWidth 17 (reset to 2), allman, ColumnLimit 20, short case labels: same.
- 5: out/b1.c a 300-blank-padded "ColumnLimit:" line then 30: same (the layout is unchanged at the program level; the style it reads is not the one written, but no output failed).
- 3, 7: out/b2.c, out/b3.c (comments, "---", unknown key, bad BraceStyle, DisableFormat): same.
- 1, 2: the judge ran 22 of 25 lines; not run: 2796, 2799, 2805.

**Open.**  Lines 2796, 2799, 2805 never ran: the "/"-only path, a file directly under "/", and a matching .tcc-format-ignore. The judge cannot create a .tcc-format-ignore, so the ignore path (ft_ignored_by) was not tried. Symlinked directories and paths with over 256 segments were not tried. Weak: the code ran, but every program only compared layout, which this function can hardly make wrong in a way that changes tokens.

## `ft_state_free`

- hash: c52c1a6d86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees all heap fields of the state.

**Needs.**  
1. Every owned pointer is freed once; unset ones are NULL (st memset).

**Checked by.**  
1: callers memset st (2971) and free once; `chk` in ft_verify is not freed because it owns nothing (only `out` is, line 2633). Fields freed here: out, junk, aligns, vlines ... aligns freed at 2932.

**Tried.**  Not a leak per se: st->src is freed by the caller (2998, 3018).

**Open.**  Whether every heap field of FmtState is listed: the struct was not compared field by field.

## `ft_glue`

- hash: 858edc98b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when tokens a and b written with no space would lex as one token (word+word, number+./+/-, punct+number starting '.', punct pair that is a prefix of a ft_puncts entry, `//`, `/*`).

**Needs.**  1. Every pair of adjacent tokens that would merge is detected (ft_puncts complete; number+operator pairs complete).
2. A 3-char punct x never needs a guard (buf has room; len>4 test bounds buf[8]).

**Checked by.**  1. 1483-1500 for word/word, num+'.'/'+'/'-', punct pairs; NOTHING for num followed by a multi-char punct beginning with +, -, . (`++`, `+=`, `->`, `..`, `...`) and for digraphs (`<:`, `%:`, `<%`, none in ft_puncts).
2. 1491 (len 3 puncts never extend; 4+1 fits buf[8]).

**Tried.**  a1 (`case 1 ... 3:`, `7 ...9`), a4 (`- -`, `+ +`, `- --`, `+ ++`, `* *`, `/ *`, `0xe + 1`), a5/a6: all same, but ft_space always already put the space, so lines 1484-1488, 1492, 1498-1500 never ran: the function is a safety net behind ft_space. The num+multi-char-punct and digraph gaps need ft_space to drop a source space, which I did not find.

**Open.**  Whether ft_space can return 0 between NUM and `++`/`+=`/`...` or around digraph pieces.

## `ft_line_indent`

- hash: e4231c94e0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the column where a line starting with token t is placed, by innermost bracket frame, block, case label, ternary column, brace or continuation rules.

**Needs.**  none beyond the types

**Checked by.**  NOTHING (layout only; a wrong column changes whitespace, not tokens)

**Tried.**  a2-a6: brackets, case/labels, ternaries, own-line braces, continuation, dead/live #if; all idempotent and build identically. Lines 1512-1524 bracket continuation only partly reached.

**Open.**  Import-column and yasc paths (1529-1530) not run.

## `ft_stmt_end`

- hash: dd807c00b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pops pending single-statement frames at a statement end, keeping `if` frames for a following `else` and `do` for `while`, and resets statement state.

**Needs.**  1. A following `else` finds the matching `if` frame under only pending frames.
2. `while` after pending frames pairs with the right `do`.

**Checked by.**  1. 1567-1573 loop over FF_PENDING frames; 2. 1579-1590.

**Tried.**  a4 (`if (x) do x++; while; else`, nested dangling else), a2 (do/while): same, text stable.

**Open.**  Mixed pending frames of macro kind (KWC_MACRO) not tried.

## `ft_snap_take`

- hash: 976346c9ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies the frame stack and statement state into snapshot s.

**Needs.**  1. nframes+1 allocation fits the copy.

**Checked by.**  1. 1614.

**Tried.**  a2, a4, a5.

**Open.**  memcpy from NULL frames with nframes 0 (zero-size, harmless in practice).

## `ft_snap_put`

- hash: 207c553001
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Restores the frame stack and statement state from snapshot s.

**Needs.**  1. st->frames has room for s->nframes.

**Checked by.**  1. 1628 ft_grow.

**Tried.**  a2, a4, a5.

**Open.**  nothing

## `ft_snap_free`

- hash: 98b755de41
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees a snapshot's frames and its optional first-branch copy, then clears it.

**Needs.**  1. s->first only set together with its own allocation; no double free.

**Checked by.**  1. 1643 and memset 1647; ft_pp_state clears on creation.

**Tried.**  a2, a4, a5 (5 of 7 lines; 1644-1645 only in a2).

**Open.**  nothing

## `ft_pp_state`

- hash: 112ec8cb87
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Keeps a snapshot stack at `#if`/`#else`/`#endif` so each branch starts from the state at `#if` and the first live branch wins after `#endif`.

**Needs.**  1. Directive names starting `if`/`el`/`endif` are only those directives.
2. Dead `#if 0` first branch keeps the second branch's end state.
3. Stack never underflows.

**Checked by.**  1. ft_pp_name truncated to 15 chars, 1655/1661/1671 prefix tests (`#ifdef`, `#elifdef`, `#else` all fine);
2. 1660, 1668-1669; 3. `&& st->nsnaps` at 1661, 1671.

**Tried.**  a2, a4, a5: #if/#elif/#else with unbalanced braces, nested #if, #if 0: all stable.

**Open.**  `#elif` after `#else`, directive spelled with a leading backslash-newline.

## `ft_open_frame_for_paren`

- hash: eb763ff344
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pushes a FF_PAREN frame for `(` and classifies it (control, call arg, cast candidate, generic, declarator, for).

**Needs.**  1. Flags classify the paren the way the later cast/space decisions assume.

**Checked by.**  1. Chain 1690-1713, otherwise NOTHING beyond heuristics (layout only).

**Tried.**  a4, a5, a6: if/for/while/switch, casts, sizeof, function pointer declarators.

**Open.**  _Generic, _Alignas, yasc `when` not run.

## `ft_note_paren_content`

- hash: 3dcf0d38a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Tracks whether the tokens directly inside a paren still look like a type (cast candidate).

**Needs.**  1. Type-ish flag cleared by any non-type token.

**Checked by.**  1. 1735-1763 heuristics.

**Tried.**  a3-a6 casts and products.

**Open.**  Pointer-qualifier / yasc forms (1739-1756, 1762) not run.

## `ft_add_align`

- hash: e5d9ae7dcc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends a trailing-comment alignment record for the current output line.

**Needs.**  1. out_line and sink->size are current.

**Checked by.**  1. caller ft_comment 2094 (sink is st->out).

**Tried.**  a3.

**Open.**  nothing

## `ft_comment`

- hash: 9a294f9728
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes a comment: trailing (same line) with an alignment record, a continuation of the trailing one above, or on its own line at the indent of the next token.

**Needs.**  1. The comment text is copied unchanged.
2. `//` comments end the line (nothing glued after).

**Checked by.**  1. ft_write_tok; 2. need_break/nl of following token.

**Tried.**  a3: trailing, own-line, before `}`, before case, multi-line block, between ternary arms: stable.

**Open.**  Comments inside macro-ish/verbatim regions; sink != out path (2094).

## `ft_pp`

- hash: 3fddbd7575
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes a preprocessor directive on its own line and updates the #if snapshot stack.

**Needs.**  1. Directive starts on a new line.

**Checked by.**  1. 2135-2136.

**Tried.**  a2, a4, a5.

**Open.**  nothing

## `ft_grow`

- hash: a85d2a4041
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows a heap array to capacity >= need (doubling from 64) and reallocs it.

**Needs.**  1. need <= INT_MAX/2 so *cap*2 cannot overflow int.
2. elem*cap fits size_t.
3. tcc_realloc does not return NULL.

**Checked by.**  1. NOTHING (callers pass sizes derived from file length; an input >1 GiB would overflow int cap).
2. size_t cast on line 238.
3. libtcc.c: tcc_realloc exits on failure (not re-read).

**Tried.**  Overflow needs a >1 GiB source file; not run. Small and large inputs (p1, p2) grew fine.

**Open.**  Behaviour for >1 GiB input.

## `ft_cat`

- hash: 1fe0462d96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends n bytes of s to a FmtText and keeps it NUL-terminated.

**Needs.**  1. t->size + n + 1 does not overflow.
2. n >= 0 and s readable for n bytes.
3. s does not point into t->data (realloc would dangle it).

**Checked by.**  1. NOTHING (int; only for >1 GiB).
2. callers: tcc_format.c lines 916-2567 pass computed ranges; 2943/2945 pass read count / 0.
3. callers append from st->src or a separate buffer, or from out.data at 2167/2173 into a different text `o`.

**Tried.**  Formatted p1.c and p2.c (all lines ran, sanitizers clean).

**Open.**  Line 2945 passes "" with n=0, fine.

## `ft_putc`

- hash: 0853d1ff9f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends one char.

**Needs.**  none beyond ft_cat

**Checked by.**  none beyond the types.

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `ft_spaces`

- hash: 56269b09ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends n spaces (nothing for n<=0).

**Needs.**  none beyond ft_cat

**Checked by.**  none beyond the types.

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `ft_is_idchar`

- hash: 9ba2ec025b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for ASCII letters, digits, _, $ and bytes >= 0x80.

**Needs.**  Callers pass an unsigned char value, else a high byte (negative char) is not an id char.

**Checked by.**  Callers at 385-394, 788-817, 2214-2256 cast to unsigned char; line 385 passes d (not checked which type).

**Tried.**  nothing needed (trivial).

**Open.**  Type of d at line 385.

## `ft_error`

- hash: 8b4c2c62dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Prints file:line: error: msg to stderr, counts it, returns -1.

**Needs.**  none beyond the types.

**Checked by.**  none beyond the types.

**Tried.**  out/p3.c (verifier, `// judge: format`, a line splice in a statement): verdict `rejected` (by design) with ft_error's own output `p3.c:5: error: a line splice outside a directive: not formatted` (file, line of the splice, message), so it ran; the judge gives no line counts for a rejected file.

**Open.**  nothing

## `ft_skip_quoted`

- hash: 3ec830820d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the index just after the closing quote of the literal starting at i, or the stop point (newline or end) if unterminated.

**Needs.**  1. i < end and s[i] is the opening quote.
2. an escape does not step past end.
3. unterminated literal stops at newline.

**Checked by.**  1. callers (353, 377, 402, 2273, 2334) call at a quote char.
2. line 284 tests i + 1 < end.
3. line 283 stops at '\n'; a backslash-newline consumes the newline (continuation, intended).

**Tried.**  p2.c has escaped quote, backslash at string end, and a char literal '\''; formatted identically.

**Open.**  Backslash-newline inside the literal: the "token spans lines" error appears, by design.

## `ft_is`

- hash: 20fd034521
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i exists and its text equals w.

**Needs.**  i is in range (checked); st->src covers the token.

**Checked by.**  line 452 checks i; strlen/memcmp are bounded by t->len == l.

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `ft_is_punct`

- hash: f05fe9fa8f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i is punctuation with text w.

**Needs.**  none beyond the types.

**Checked by.**  line 461 checks range and kind.

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `ft_is_word`

- hash: 29b1b16048
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i is an identifier, number or string.

**Needs.**  none beyond the types.

**Checked by.**  line 467.

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `ft_is_id`

- hash: bed9182fb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i is an identifier.

**Needs.**  none beyond the types.

**Checked by.**  line 475.

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `ft_kw_raw`

- hash: 41d76aab26
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the class bits of the keyword spelled by identifier token i, else 0.

**Needs.**  none beyond the types.

**Checked by.**  line 594 rejects out-of-range / non-ids; the table ends with name NULL.

**Tried.**  nothing needed (trivial).

**Open.**  nothing

## `ft_kw`

- hash: 3608522aba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Class bits of token i if it is a keyword in this position; yasc words are names in plain C unless context says otherwise.

**Needs.**  1. A yasc word used as a plain C name (in, out, view, try, owned, ...) is not reported as a keyword wherever it is only a name, else layout changes spacing.
2. n and p can be -1: every use is guarded.
3. A true yasc keyword is not mistaken for a name.

**Checked by.**  1. lines 613-640 judge by neighbours (heuristic; only affects spacing).
2. ft_is_id/ft_is_punct/ft_kw_raw check range; line 637 tests n >= 0.
3. NOTHING (context heuristics; a misread only changes whitespace).

**Tried.**  p1.c: yasc words (in, out, drop, view, owned, takes, borrows, try, catch, defer, errdefer, unchecked, c_api) as C variables in expressions like `try -catch`, `defer *errdefer`, `borrows &try`, `try ?1:2`; layout unchanged semantically (same). Branches 623-630 and 641 not reached.

**Open.**  Yasc-source paths (PTRQUAL group branches 616-630) not exercised: no yasc program run.

## `ft_tok_eq`

- hash: ecc7c07916
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i's text equals s of length l.

**Needs.**  i in range.

**Checked by.**  NOTHING in the function; callers (ft_is_type_name) check ft_is_id first, which checks range.

**Tried.**  nothing needed (trivial).

**Open.**  Other callers do not exist (grep).

## `ft_is_type_name`

- hash: 0331ae6397
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if identifier token i looks like a type name (_t suffix, a libc type, or a typedef name collected in st->types).

**Needs.**  1. i is an identifier, not a keyword.
2. Typedef names are collected before use.
3. A non-type ending in _t is mistaken for a type (heuristic).

**Checked by.**  1. line 653.
2. NOTHING in this function (collection elsewhere).
3. NOTHING; only spacing of `a_t *b` / `a_t * b`.

**Tried.**  p2.c typedef thing/myint, `(myint *)&b`, `(a)*(b)`, `sizeof(myint)*2`: formatted, same output.

**Open.**  Typedefs declared after use and a_t variable multiplications `a_t * b` not tried.

## `ft_indent`

- hash: fe160b07fe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Writes max(n,0) spaces to the sink and sets col and line_indent to n (0 if negative).

**Needs.**  none beyond the types

**Checked by.**  trivial: ft_stmt_level can return a frame indent of -1 (ft_push default); clamp at line 898 handles it.

**Tried.**  Judged programs p1-p7 ran it; line 899 (n<0) never reached.

**Open.**  nothing beyond the above

## `ft_copy_lines`

- hash: 9046a937df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies source lines FROM..TO verbatim to out, adds a final newline if missing, records the output line range in vlines and advances out_line.

**Needs.**  1. from_line<=to_line<nlines.
2. out_line counts exactly the newlines written.
3. a trailing newline appended at 980 is not counted in out_line.

**Checked by.**  1. caller tcc_format.c: format loop (t->line .. last_line).
2. line 983-984 counts source newlines; the appended one at 980 is not counted (only at end of file, where nothing follows).
3. NOTHING (only matters if more output follows an unterminated last line).

**Tried.**  off region at EOF without final newline (p4b), CRLF source (p5), clang-format off/on, #if 0: same.

**Open.**  nothing beyond the above

## `ft_top`

- hash: d58dbb4a18
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Innermost frame or NULL.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ft_push`

- hash: c2754a9192
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Grows the frame stack, pushes a zeroed frame with kind, indent -1, qcol/acol -1.

**Needs.**  1. ft_grow succeeds (tcc_realloc aborts on failure).
2. callers must not keep a FmtFrame* across another push (realloc moves frames).

**Checked by.**  1. tcc_realloc.
2. NOTHING in this function; callers' business, not examined.

**Tried.**  Not examined: callers holding f across pushes.

**Open.**  nothing beyond the above

## `ft_is_bracket`

- hash: 4fb1552816
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the frame is a paren, bracket, angle, init or list frame.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ft_block`

- hash: 49f4a862ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Innermost FF_BLOCK frame or NULL at file scope.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ft_stmt_level`

- hash: ccf697fc74
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Indent of the innermost block or pending frame, 0 if none.

**Needs.**  1. that frame's indent is set (>=0), not the -1 ft_push default.

**Checked by.**  1. ft_indent clamps negatives to 0; other users (lvl - iw) clamp at 1541.

**Tried.**  Not every caller of the result checked.

**Open.**  nothing beyond the above

## `ft_in_code`

- hash: e1abecdfb1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when the innermost block is a code block, not struct, extern or export.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ft_stmt_scope`

- hash: 6b7e110edf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when no bracket frame is open above the innermost block/pending frame.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ft_file_scope`

- hash: 028a2db73c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True at file scope or directly in an extern/export block.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ft_ends_operand`

- hash: 0a93e688a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether token p ends an operand, so that a following -, *, &, ++, [ is binary/postfix and not unary.

**Needs.**  1. role[p] is already set for p (a ')' or ']' of an earlier token).
2. keywords that are not operands (return, sizeof...) are told by ft_kw.
3. a ')' that closes a cast, control or call-argument group is not an operand.

**Checked by.**  1. roles are assigned in order by the caller before p is used.
2. line 1070 via ft_kw.
3. line 1073.
A misclassification changes only spacing; glue protection is in ft_glue (other function).

**Tried.**  (a) - -b, (a)+ +b, (a)-- - b, a++ + ++b, (T)-1, (a) / *p, sizeof(int) / *p, (int[]){1,2}[1]++, (S){1}.a - -n, n & &&L1 in format judge: same.

**Open.**  nothing beyond the above

## `ft_ptrqual_here`

- hash: 95e4ba3db8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if token i is a yasc pointer-qualifier word (view, owned...) in a place where it qualifies a '*', not a declarator name.

**Needs.**  1. ft_kw tells name from keyword (names in plain C return 0).
2. next token decides.

**Checked by.**  1. line 1085.
2. lines 1087-1094. Outcome only picks spacing.

**Tried.**  C programs with variables named view/owned after '*': same; only spaces change. Lines 1087-1094 were not reached in the judge (needs real yasc, which rejects such names).

**Open.**  nothing beyond the above

## `ft_angle_cast`

- hash: 914c75d101
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if '<' after cast/unsafe_cast starts a type list closed by a '>' followed by '('.

**Needs.**  1. i is the '<' token.
2. scan stops at ; { } or an unbalanced close.
3. in plain C, `cast < x > (y)` is also taken as angle; only spacing differs.

**Checked by.**  1. caller line 1165.
2. lines 1110-1115.
3. NOTHING.

**Tried.**  cast < view && owned > (n) and unsafe_cast < view, owned > (n) in C: same output after layout.

**Open.**  nothing beyond the above

## `ft_typeish_tok`

- hash: 9a072df3b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a type/qualifier/storage/tag/param keyword or an unknown identifier.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed.

**Tried.**  trivial.

**Open.**  nothing

## `ft_iso646_word`

- hash: d4bc5504d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the file includes <iso646.h> and token i is one of its operator words.

**Needs.**  1. st->iso646 set only from the text `<iso646.h>` appearing anywhere in the source (strstr, line 2852).
2. a name like `not` used as an identifier gets operator spacing: harmless.

**Checked by.**  1. line 1341.
2. NOTHING.

**Tried.**  macros and, or, not, bitand, compl, xor with `<iso646.h>` in a comment: same.

**Open.**  nothing beyond the above

## `ft_read`

- hash: 52ff6ff8a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Reads a stream to EOF into a NUL-terminated tcc_malloc'd buffer (never NULL) and stores its length.

**Needs.**  1. the buffer grows with every chunk (ft_cat via ft_grow)
2. total size fits int
3. a read error is not taken for EOF

**Checked by.**  1. tcc_format.c:243 ft_grow, 241-247 ft_cat
2. NOTHING (files over 2 GB: out of scope)
3. NOTHING: fread's 0 on error and on EOF are not told apart (no ferror)

**Tried.**  Judged big.c (about 12 KB, over the 4096 buffer) and crlf.c in format mode: same; the multi-chunk path ran (7 of 8 lines). A directory argument would read as an empty file; not run.

**Open.**  Read error mid-file would truncate the text and, with -i, rewrite a truncated file; not reproducible here. Line 2945 (empty input) not reached.

## `ft_usage`

- hash: eecb0243d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Prints the usage text to stdout (code 0) or stderr and returns code.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none. (verification) Unreachable through the judge: format mode runs `tcc -format` with no options (style comes from `// format-style:` lines as a .tcc-format), and ft_usage needs -h or an unknown option.

**Open.**  unreachable: its only callers are tcc_tool_format's option loop (tcc_format.c:3039 for -h/--help/-help, 3041 for an unknown `-x` option); the judge's format mode runs `tcc -format <path>` with no options (scripts/review_pipeline.py:468 tcc_format, called from judge_format 475/484; `// flags:` are not passed there, styles go through .tcc-format), so no judged program reaches it.

## `ft_one`

- hash: 5838914417
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Formats one file or stdin and prints, rewrites or names it; returns 0 same, 1 changed, -1 failed.

**Needs.**  1. src/len are the original text, not the CRLF-normalized copy
2. on failure the file is left alone and stdin text is echoed unchanged
3. in-place write is complete or reported
4. every buffer freed once

**Checked by.**  1. line 3002 uses the local len, and ft_format keeps its normalized length in st->len
2. lines 2994-3001 (and -i leaves the file untouched)
3. line 3009-3014 checks fwrite and fclose; a failed fopen sets -1
4. lines 2987, 2998, 3018-3019; ft_format sets st->src NULL, tcc_free(norm) once

**Tried.**  Judged normal and CRLF input through stdin/file paths: same. The -i, -n, disabled and failure paths did not run (the judge drives stdin only).

**Open.**  The in-place write truncates first (fopen wb) and is not atomic: a failed write after truncation loses the file, reported as an error only. Error paths 2996-3000 and 3004-3014 not run.

## `tcc_tool_format`

- hash: d1ffb933ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses -format options and runs ft_one over stdin or each file; exit status 1 on failure or, with -n, when a file would change.

**Needs.**  1. a lone '-' means stdin and counts as a file
2. unknown options give usage and exit 1
3. a failed file does not stop the others
4. exit code is 1 for failure, or for -n with a change

**Checked by.**  1. line 3040 (a[0]=='-' && a[1]) and 3053 strcmp(a,"-")
2. line 3040-3041
3. lines 3053-3058 loop on
4. lines 3047, 3059

**Tried.**  Only the no-FILE stdin path was judged (same).

**Open.**  A second '-' reads an empty stdin; '--' is rejected as an unknown option. -h returns 0 even after other args. Option parsing paths 3031-3041 not run.

## `ft_brace_kind`

- hash: 10ca291e25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Classifies the `{` at token i as a block (with sub-kind and control keyword), a list or an initializer, from the previous significant token, the pending control keyword, the struct/enum tag state and the frame stack.

**Needs.**
1. A `{` after a control head (`if (..)`, `else`, `do`, ...) is a control block (st->pending_ctrl set by the caller).
2. `struct/union/enum NAME {` and `struct __attribute__((..)) NAME {` are struct blocks, `enum {` a list, and a stale tag never makes a later `{` one.
3. `(T){`, `= {`, `, {` and `{` inside an initializer are initializers, never blocks.
4. `) {` at file scope or in a struct is a function body, in code a macro-control block (`FOR_EACH(..) {`).
5. `extern "C" {` and `export [public|private] {` (comments between the words included) are file-scope blocks.
6. A bare `{` at statement start in code is a code block, not an initializer.
7. `({`, `catch |e| {`, `unsafe {`, `defer {` and `errdefer {` are blocks with the right sub-kind.

**Checked by.**
1. 1262-1265 (set by the caller's `pending_ctrl`; not checked here)
2. 1293-1298 and NOTHING for a stale tag (tag reset elsewhere, lines ~1997-2063)
3. 1299-1300, 1324-1325, 1330
4. 1309-1318
5. 1269-1276 (the `extern "C"` path), 1280-1292
6. 1326-1329
7. 1301-1308, 1320-1323

**Tried.**
- 2. NOTHING: `void f(struct S *) {`, `void f(enum E) {`, `void f(struct S) {` (C23 unnamed parameters), `struct S x = {`, `enum E : unsigned char {`: same, builds and prints the same, second run stable (b1.c, b2.c, b4.c).
- 3. compound literals, designated initializers, nested `{{}}`, `x ? (int){1} : (int){2}`, `&(struct S){1}`, comments and `#if` between `=` and `{` (a1, a3, d2, d3): same.
- 4. function-like macros that expand to a `for` or `if` head, K&R definitions, a function returning a struct, a GNU nested function (a1, a4, b2, b3, d3): same.
- 5. yasc `export public`, `export private /* c */`, `export` and `public` on separate lines, plain `export {` (c1, c2, d1): same. `extern "C"` is not valid C, so the judge cannot run it (lines 1269-1276 never ran).
- 7. `catch |e| { ... }` in both styles, `defer { }`, `unsafe { }`, `({ })` (c1, c2, c3, a1): same.
- Styles tried: allman, mozilla, linux, attach (default).

**Open.**
- Lines 1268 (`p < 0`), 1271-1275 (`extern "C"`) and 1311 (`) {` inside a bracket frame) never ran in any program (the re-judge of 2026-12-11 shows 1306-1307 ran in c1/c2 and 1321-1322 in c1). Nothing was proven about them.
- The judge only checks that the program builds, prints the same and is stable under a second layout. A wrong sub-kind that changes only whitespace and brace placement is not visible to it, so these runs say little about layout correctness.
- No new bug found; about 16 programs written.

## `ft_write_tok`

- hash: c3a087927b
- status: draft
- report: format-off-region-closed-on-same-line-duplicates-comment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Appends token i's source text to the sink; a block comment's later lines are re-indented by the shift of its first line, a directive loses trailing blanks per line, and st->col is updated.

**Needs.**
1. A block comment's continuation lines keep the same relative indent (tabs measured as 8-column stops, as ft_lex measures t->col).
2. Text at column 0 and blank lines in a comment stay unindented/empty; no negative indent.
3. ft_trim only removes blanks inside the comment/directive just written, never code before it.
4. st->col after a comment equals the real output column (bytes vs. characters, tabs).
5. A directive's trailing-blank trim does not eat a line-splice backslash or change the directive's meaning.
6. The sink buffer is grown before each write (room for the NUL).

**Checked by.**
1. 923-927: the same tab rule as ft_lex 305/430.
2. 928-933 (want clamped at 930, column 0 at 932).
3. NOTHING (ft_trim 870-877 trims whatever blanks end the sink; safe only because every call follows text that ends in non-blank or a comment's own line).
4. NOTHING (942-945 counts bytes, tabs as 1; used only for later wrapping/alignment).
5. 953: a splice's last char is `\`, so trimming never reaches past it.
6. ft_cat 243 via ft_grow.

**Tried.**
3. a1-a4, b1-b4.c: block comments after code, at column 0, deep, with tabs, CRLF, in struct/enum/switch/if/else, in directives: all same.
4. a3.c: UTF-8 and a tab in the last comment line followed by code near ColumnLimit 40: same (no wrong output; only wrap choice could differ).
Lines not reached in any run: 931-933 in some, 957-959 in some; line 933 ran in a4.c.

**Open.**  The aligned trailing block comment whose spacing is changed later by ft_add_align (continuation lines were shifted by the delta at write time) was only tried in a1.c (same). The off-region duplication is a known report. Bytes-vs-characters col at 945 not shown to matter. Weak: about 8 programs, nothing found.

## `ft_classify`

- hash: 96231dd039
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Gives each punctuator token its layout role (cast/arg/control close, index/type bracket, pointer star, unary/binary/postfix operator, label/ternary/generic/slice colon, angle cast, catch bar, `@`), from the previous token, the next token and the top bracket frame; it only decides spacing, never the token text.

**Needs.**
1. Only whitespace follows from the role: whichever role is returned, the token sequence is unchanged (a unary or binary role must never glue two operators into one token, or a `/` and a `*` into a comment).
2. `*`, `&`, `-`, `+`, `++`, `--` are told apart (unary, binary, pointer, postfix) by whether the previous token ends an operand (ft_ends_operand); a `)` that closes a cast must not end an operand.
3. A `)` is a cast close only when its frame really is a cast candidate, so `(x) * y` and `(T) * p` are spaced consistently on a second run.
4. The role of a token is the same whether the program is the original or its laid-out form (idempotence): it may not depend on spacing, which the first run changes (ft_ptr_maybe reads `gap`, `st->prefix` is read at line 1214).
5. `:` is a label only at statement scope, not inside a ternary, a case label or a bitfield; `?:` pairs are counted (`f->ternary`).
6. `<` is an angle only after `cast`/`unsafe_cast` and only when a matching `>` is followed by `(`; a C variable named `cast` stays a comparison.
7. `|` is a catch bar only after `catch`; a C variable named `catch` stays a binary or.
8. A frame is on top when `)`/`]`/`>` arrive (f may be NULL: every use tests f first).
9. yasc-only words (`ok`, `out`, `view`, `try`) used as ordinary C names do not turn into yasc roles.

**Checked by.**
1. tcc_format.c: caller line 1778 and the token check after the layout (the judge reports it); not in ft_classify itself.
2. 1073 (ft_ends_operand: `)` with R_CAST_CLOSE, R_CTRL_CLOSE, R_ARG_CLOSE is no operand), used at 1159, 1189, 1193, 1223.
3. 1147-1153 (flags FP_CAST_CAND, FP_TYPEISH, ntok > 0; HASTYPE/HASSTAR or a value after).
4. NOTHING (only "same" runs: lines 1210-1217 and 1152-1153 mostly did not run).
5. 1226-1231 (case_lbl with ternary == 0; stmt_tok identity) and 1230.
6. 1101 and 1112-1113.
7. 1174, 1176, 1181-1184.
8. 1134 and the `f &&` tests at 1142, 1161, 1167, 1209, 1212, 1226-1241.
9. ft_kw (603-642) via 1198, 1202, 1204, 1216; not in ft_classify itself.

**Tried.**  (all judged `same`, `// judge: format`, 17 programs in out/)
- Operator gluing: `a - -b`, `a + +b`, `a - - - b`, `a & &*p`, `a / *p`, `a - --b`, `a + ++b`, `a * - *p`, `(a)- -b`, `a<-b`, `a|-b|-a`, comments between operators (a1.c, b3.c, a4.c).
- Cast against multiply: `(T)*p`, `(T) * p`, `(T) -a`, `(Word) 3`, `(w) * *pw`, `(w) -a`, `sizeof(T *)`, `(T * const *)`, unknown typedef names, `_t` typedefs (a2.c, b2.c, d1.c).
- Ternary, `case`, `case a ... b`, `?:`, labels with comments, bitfields, designated initializers with ternaries, `_Generic` colons, allman style (b1.c, d2.c).
- A variable named `cast`, a typedef named `cast`, a variable named `catch` in C (a3.c, e1.c, e2.c).
- yasc: `cast<int(uint8_t)>(x) * *p`, `catch |e|` with and without spaces, slices `s[a:b]`, `s[a:]` (c1.c); a column limit of 30 and 40 (b3.c, a4.c).

**Open.**  Weak: the judge's line counts say 46-73 of 102 lines ran per program, so lines 1152-1153, 1210-1217, 1235-1243 and 1246-1250 hardly ran. Not reached: the `import a.b: x` colon (1234-1235); the `takes(p, ok: 0)` colon (1241-1242: my `ok:` program was rejected, the call syntax is not known to me); `@` pointer groups; `::` slices; the NOTHING condition 4 (idempotence through `st->prefix`/`gap`) with pointer styles. No bug found.

## `ft_sig`

- hash: a1e0a2eb58
- status: draft
- report: format-not-idempotent-comment-after-else.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Lays out one significant token: classifies it, decides line break / indent / space before it, writes it, and updates the frame and statement state for the tokens after it.

**Needs.**
1. Two tokens written side by side never lex as one (no glue: `- -`, `+ +`, `/ *`, `& &`, word word).
2. A token's spacing role (unary/binary/pointer/cast) is the same on a second run of the output (idempotence).
3. Frames (paren, bracket, block, pending else/do/ctrl) are pushed and popped in balance; `}` closes the frame it opened.
4. A comment between two significant tokens keeps them apart if they would glue (prev_any != p path).
5. `else` / `while` / `else if` joins the previous `}` only where it is the same statement.
6. Case/label colon vs ternary colon is told apart, so case labels and `?:` continuation lines indent right.
7. Trailing comments around an `else` (comment state vs the pending-statement break) give a fixed point.

**Checked by.**
1. 1845 ft_glue (a, b = st->prev_any, i); ft_space also returns 1 for the binary operators.
2. NOTHING (depends on ft_classify heuristics; attacked with a1/b1/d1/d2 pointer-vs-product, cast-vs-paren, unary-after-cast programs: same).
3. 1784-1787 (pending frames dropped before `}`), 2011/2022/2036 pops guarded by kind tests.
4. 1841-1846 (as-written gap after a comment, then ft_glue with prev_any).
5. 1825-1831.
6. 1226-1229, 2046-2053 (ft_classify, ternary counter).
7. NOTHING: see Tried; the break after `else` (1913-1917) is decided here, the trailing comment's alignment is elsewhere.

**Tried.**
- 2: a1.c, b1.c, d1.c, d2.c, a2.c, a4.c, e2.c (casts with `-`/`*`/`&`, `T * x`, `sizeof (T) * a`, `a?*p:a`, nested ternary, compound literals): all same.
- 1/4: d1.c (`a - - b`, `a+++b`, `a--- b`, `/ *p`), e1.c (comments between operators): same.
- 7: b4.c, c3.c, c4.c: `if (a) r++; /* c2 */ else /* c3 */ r--;` is not idempotent, second run pads `else   /* c3 */` (new bug: format-not-idempotent-comment-after-else.md; verification: ft_comment decides `ends_line` from the source line breaks while ft_sig's break before `else` and its `else` PENDING frame put both comments at line ends, so the align group exists only on the second run).
- ColumnLimit, Allman, ShortCase, tcc-format off, macros, GNU statement expression, switch/case, goto labels: a3, b1-b4, d3, e2, e3: same.

**Open.**  Mostly C programs; the yasc paths ran little or not at all (1785 `}` after PENDING, 1861-1862 import, 1890-1895 `error {`, 1962-1970 `[` frames, 2035-2045 label colon with short_case, 1973-1976 angle casts, 2061 not reached). Line 1842 (as-written gap after a comment) ran only in e1.c (verification re-judge; 18 programs). The 40-program budget was not used (18 programs).

## `ft_space`

- hash: 3297c22a7d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Decides whether a single space is emitted between two adjacent significant tokens `p` and `t` on the same output line.

**Needs.**
1. Adjacent tokens whose concatenation would re-lex as one token (two words, number + `.`/`+`/`-`, punct + `.num`, merged punctuators, `/*`, `//`) are separated.
2. Yasc pointer qualifiers/nullability (`const?`, `*?owned`, `*view`, `*@(const, view)`, `?out`, `int ?owned(close)`, `[]const`, `[?:0]`) and C qualifiers after `*` get yasc/C spacing without misformatting regular C identifiers (`view`, `owned`, `out`, `drop`) or ternary `? :` into invalid tokens or non-idempotent output.
3. Spacing around `<iso646.h>` words, operators, brackets, delimiters, colons (`:`, `::`), casts, attributes, `cast<...>`, `catch |e|`, and `(...)` is identical across repeated `tcc -format` runs, including when falling back to `st->toks[t].gap > 0`.
4. `R_UNARY *` followed by a pointer qualifier (`int (* view cmp)(...)` at 1401) agrees with the preceding pointer rules and caller `ft_sig`.

**Checked by.**
1. Lines 1457, 1399, 1450, plus caller `ft_sig` line 1845 (`if (!sp && ft_glue(st, st->prev_any, i)) sp = 1;`).
2. Lines 1352-1361, 1425-1434, 1441-1449, 1467-1471, with `ft_ptr_maybe` (705-722), `ft_ptr_group` (725-733), `ft_kw` (603-642).
3. Lines 1365-1474 (`ft_sig` only joins across `t->nl > 0` for `{`, `else`, `while`, `if`, none of which reach the `gap > 0` fallbacks at 1454 and 1474).
4. NOTHING (line 1401 `if (pr == R_UNARY && ft_is_punct(st, p, "*") && ft_ptrqual_here(st, t)) return 1;` is unreachable because `ft_ptrqual_here` requires `ft_kw(st, t) & KW_PTRQUAL`, which already returns `0` at line 1360; formatting emits `(*view fp)` rather than `(* view fp)`, which matches yasc syntax).

**Tried.**
- `out/p6_iso646_syntax.c`: `<iso646.h>` words, enums, `...`, `?:`, `{}`, `.`, `->`, `for (;;)`, `**`, `(int)x` (`same`, 84/110 lines of `ft_space`).
- `out/p7_yasc_space.c`: `#pragma yasc` with `const?`, `?out`, `*?owned`, `*@(const, view)`, `(*view fp)`, `[]const`, `[0:1]`, `catch |e|`, `cast<as(int)>` (`same`, 92/110 lines of `ft_space`).
- `out/p10_misc_cov.c`: macro expanding to `return` before `!x` hitting line 1454 `gap > 0`, `R_ARG_CLOSE`, `*const` (`same`, 68/110 lines of `ft_space`).
- `out/p12_space_edge.c`: `int *const (*)(int)` (line 1428), `int *__attribute__((unused)) (*)(int)` (line 1434), `} else {}` (`same`, 72/110 lines of `ft_space`).

**Open.**
Line 1378 (`alias __THROW = ;`), line 1471 (`)` with `R_TYPEBR_OPEN`), and line 1474 (`gap > 0` fallback for `R_NONE` punctuation) were not triggered in a standalone compiled program. `ft_ptr_maybe` (line 718) matches `cond ?owned` and `drop ? owned` in regular C, suppressing `f->ternary` indentation on a continued `:`, though `tcc -format` remains idempotent on them.

## `fw_scan`

- hash: e79632cb14
- status: draft
- report: format-wrap-utf8-codepoint-vs-byte-col.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans a formatted line slice `s[a, b)` to update the open-bracket stack `k`, detect comments (`*cmt`, `*bcom`), and select a break position `*cut` and continuation column `*cut_col` when width exceeds `lim`.

**Needs.**
1. String/char literals are skipped without treating embedded quotes, comments, commas, operators, or brackets as syntax, and `//` or `/* ... */` comments mark `*cmt` (and unclosed `/*` marks `*bcom`).
2. `*cmt` and `*bcom` are zeroed before scanning so stale caller values cannot persist.
3. Column widths (`col`, `o->col`) computed by `fw_scan` match the column metric used by `ft_sig` / `ft_write_tok` so wrapped continuation lines stay at the same indent on a second format run.
4. A break candidate at depth `d` is valid only when no inner bracket opened after it stays open at line end (`minafter == endd`), except for a trailing block `{` (`endd--`), and never inside `(`/`[` of an atomic group, `cast<...>`, designated initializer ` = `, or an unclosed `? :` (`q == 0`).
5. Continuation column `*cut_col` matches `ft_line_indent` on the next run (after `,`, `=`, `&&`, `||`, `(`, or `import` `name_col`), and `cand` capacity (`64`) and stack depth (`FW_DEPTH`) do not overflow.

**Checked by.**
1. Lines 2316-2338 (`ft_skip_quoted`, `//`, `/* ... */`).
2. Caller `ft_wrap_long_lines` (lines 2464, 2532, 2541); `fw_scan` itself only sets `*cmt = 1` / `*bcom = 1` (not cleared inside `fw_scan`).
3. NOTHING — `fw_scan` counts UTF-8 codepoints (`col += (c & 0xC0) != 0x80` at lines 2336, 2405), whereas `ft_write_tok` (line 968) advances `st->col` by raw byte count `n` (and `fw_scan` line 2329 uses byte count for `/* ... */`). Filed `format-wrap-utf8-codepoint-vs-byte-col.md`.
4. Lines 2344, 2360-2376, 2383-2388, 2397-2400, 2408-2420, 2426-2428, `fw_atomic_paren` (2204-2222), `fw_cast_word` (2225-2233), `fw_designator` (2237-2265), `fw_closed_by` (2268-2283). Note: line 2418 excludes `s[e - 3] != '('` while comment 2416 says `){`, though `(T){` has no space before `{` from `ft_space` (1439) so `s[e - 2] != ' '`.
5. Lines 2351-2354, 2385-2391, 2397-2403, `nc < 64`, `k->n < FW_DEPTH` / `d <= FW_DEPTH`.

**Tried.**
- `out/p5_utf8_col.c`: `hit` (`not idempotent`) — UTF-8 string before `foo(1,` causes `ft_wrap_long_lines` to wrap to codepoint column 37 and run 2 (`ft_sig`) to re-indent to byte column 49.
- `out/p8_wrap_features.c`: `&&`, `?:`, `if (...) {`, `(` break, multi-line `/* ... */`, `#define` with `\` (`same`, 97/107 lines of `fw_scan`).
- `out/p11_wrap_designator.c`: designated initializer `.field =` > 80 cols, long-identifier `(` break (`same`, 88/107 lines of `fw_scan`).

**Open.**
Lines 2399-2400 (`import M: a, b;` wrapping) and line 2415 (trailing space stripping before `{` at line end) were not reached because standalone judged files have no external yasc module `M` and `ft_trim` already strips trailing spaces before `ft_wrap_long_lines`.

## `ft_wrap_long_lines`

- hash: 761e290196
- status: draft
- report: format-wrap-bcom-close-resets-col.md, format-wrap-opener-with-comment-wrong-col.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Rewrites `st->out` to break non-verbatim, non-directive, comment-free lines longer than `ColumnLimit` using `fw_scan` while tracking open brackets and block comments across lines.

**Needs.**
1. Returns immediately when `ColumnLimit <= 0`, output is empty, or every line is within `lim`.
2. Leaves `st->vlines` (`#if 0`, `tcc-format off`), preprocessor directives and `\` continuations, lines starting in an open block comment, and lines with comments unbroken, while keeping `k` and `in_bcom` accurate across them.
3. After a mid-line `*/` closing a multi-line block comment, `fw_scan` receives the column at `j + 2` (relative to `ls`), not `0`.
4. When the last significant token on a line is an unclosed `(` or `[`, `k.o[k.n - 1].col` is updated to `indent + st->style.cont` even if a trailing comment follows on that line, matching `ft_sig`/`ft_line_indent`.
5. Each `while (cut >= 0)` iteration strictly advances `a = cut`, preserves all non-blank tokens and trailing newline, updates `k` via `cut_open` when breaking after `(`, and tracks/clears `import_col` on `import` statements.

**Checked by.**
1. Lines 2449-2460.
2. Lines 2467-2516, 2536, 2560. Note: on `verb == 1` lines (`tcc-format off` / `#if 0`), line 2475 uses `scratch = k`, so `k` is not updated for `(`/`[` opened inside a `tcc-format off` block; additionally, `st->vlines` can be shifted by `ft_format` (see `format-off-junk-inflates-out-line-vlines.md`).
3. NOTHING — line 2509 (and sibling line 2483) passes `0` for `col` to `fw_scan(s, ls, j + 2, le, 0, ...)`. Filed `format-wrap-bcom-close-resets-col.md`.
4. NOTHING — line 2563 checks `!cmt && (s[le - 1] == '(' || s[le - 1] == '[')`, skipping the update whenever a trailing comment follows `(` or `[`. Filed `format-wrap-opener-with-comment-wrong-col.md`.
5. Lines 2540-2566 (`fw_scan` enforces `cc < endcol` and `fw_more`).

**Tried.**
- `out/p1_bcom_col.c`: `hit` (`not idempotent`) — `*/ foo(1,` after multi-line block comment sets `k.o[0].col` relative to `j + 2`, mis-indenting the wrapped argument line on run 1.
- `out/p3_opener_cmt.c`: `hit` (`not idempotent`) — `very_long_func_name( // comment` keeps `k.o[0].col` after `(` instead of `indent + cont`, mis-indenting the wrapped argument line on run 1.
- `out/p4_off_vlines.c`: `hit` (`not idempotent`) — interacts with `ft_format`'s corrupted `st->vlines`, causing `verb` to skip `k` update on `r = foo(`.
- `out/p8_wrap_features.c`, `out/p11_wrap_designator.c`: `pp_cont`, multi-line `/* ... */` inside `#define`, `cut_open` (`same`, 87/107 and 79/107 lines of `ft_wrap_long_lines`).

**Open.**
Lines 2521-2527 and 2566 (`import M: a, b;` continuation tracking) were not executed in a judged run; also a `tcc-format off` block containing an unclosed `(` or `[` leaves `k` out of sync with `ft_sig` (`scratch` at line 2475).

## `ft_format`

- hash: a379eb5757
- status: draft
- report: format-off-region-closed-on-same-line-duplicates-comment.md, format-off-junk-inflates-out-line-vlines.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Formats `st->src` into `st->out` (preserving CRLF, `#if 0`, and `tcc-format off` regions, aligning trailing comments, wrapping long lines, and verifying token equivalence) or returns `-1` leaving the input untouched.

**Needs.**
1. Normalizes `\r\n` to `\n` before lexing/formatting, restores `\n` to `\r\n` only on success (`!i && crlf`), and frees `norm` and `snaps` on all paths.
2. Aborts and returns `-1` if `ft_lex` fails; builds `line_off`, `role`, `iso646`, typedefs, and verbatim marks before the layout loop.
3. Copies `#if 0` (`verbatim == 1`) and `tcc-format off` (`verbatim == 2`) line ranges verbatim without duplicating/dropping tokens or leaving `st->sink` on `&st->junk`.
4. `st->out_line` (recorded in `st->vlines` and `st->aligns`) counts only lines written to `&st->out`, not lines formatted into `&st->junk` during `verbatim == 2`.
5. Trims trailing whitespace, ensures a final `\n` when non-empty, runs `ft_align_comments`, `ft_wrap_long_lines`, and `ft_verify` so no token changes are emitted.

**Checked by.**
1. Lines 2824-2841, 2901-2916.
2. Lines 2838-2854.
3. Lines 2863-2892; known open bug `format-off-region-closed-on-same-line-duplicates-comment.md` when `tcc-format on` shares a line with the last `verbatim == 2` token.
4. NOTHING — `ft_format` (lines 2876-2890) formats `verbatim == 2` tokens into `&st->junk`, and `ft_newline` (lines 886, 890) and `ft_write_tok` (lines 919, 959) still increment `st->out_line++`, corrupting `st->vlines` for any subsequent `#if 0` or `tcc-format off` block. Filed `format-off-junk-inflates-out-line-vlines.md`.
5. Lines 2893-2900.

**Tried.**
- `out/p4_off_vlines.c`: `hit` (`not idempotent`) — `tcc-format off` with multiple statements on one line inflates `st->out_line` via `&st->junk`, shifting a later `#if 0`'s `st->vlines` onto `r = foo(` so `ft_wrap_long_lines` skips pushing `(` and mis-indents the next line.
- `out/p9_crlf_if0.c`: CRLF preservation with `#if 0` verbatim region (`same`, 74/82 lines of `ft_format`).
- `out/p8_wrap_features.c`: `#if 1` / `#else` / `#endif` snapshot handling (`same`).

**Open.**
Lines 2839-2840 (`ft_lex < 0` error refusal path, e.g. unterminated comment or non-directive line splice) were not judged because those inputs are rejected by design.
