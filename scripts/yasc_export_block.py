#!/usr/bin/env python3
"""Rewrite a yasc module to the export-section form (docs/yasc_modules.md).

A module declares all its exports at the top, in one `export { ... }` block
after its imports; functions are defined below it.  This moves every
`export DECL` of an older module into that block:

  - a function definition leaves its prototype in the block and stays where it
    is, without the word `export`;
  - an inline function (its body is the interface), a type, an object, a
    prototype: the whole declaration moves into the block.

The block goes where the module's first declaration that is no import or
export was (with nothing in between, `module M;` and the block join as
`module M export {`).  Imports above that point stay interface imports.

Usage: yasc_export_block.py [-i] FILE...   (-i: in place; else to stdout)
       yasc_export_block.py --check FILE...  (exit 1 when a file would change)

What it cannot move -- a macro defined between the old place and the block's,
a private type an export names by value -- the compiler reports afterwards.
"""

import re
import sys


def _tokens(src):
    """(kind, start, end) over SRC: 'pp' preprocessor line, 'ws' space or
    comment, 'str', 'id', 'p' punctuation (one char)."""
    i, n = 0, len(src)
    line_start = True
    while i < n:
        c = src[i]
        if c == "\n":
            yield ("ws", i, i + 1)
            i += 1
            line_start = True
            continue
        if c in " \t\r\f\v":
            j = i
            while j < n and src[j] in " \t\r\f\v":
                j += 1
            yield ("ws", i, j)
            i = j
            continue
        if c == "#" and line_start:
            j = i
            while j < n:
                if src[j] == "\\" and j + 1 < n and src[j + 1] == "\n":
                    j += 2
                    continue
                if src[j] == "\n":
                    break
                if src.startswith("/*", j):
                    k = src.find("*/", j + 2)
                    j = n if k < 0 else k + 2
                    continue
                j += 1
            yield ("pp", i, j)
            i = j
            continue
        line_start = False
        if src.startswith("//", i):
            j = src.find("\n", i)
            j = n if j < 0 else j
            yield ("ws", i, j)
            i = j
            continue
        if src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            yield ("ws", i, j)
            i = j
            continue
        if c in "\"'":
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == "\\" else 1
            yield ("str", i, j + 1)
            i = j + 1
            continue
        if c.isalnum() or c == "_":
            j = i
            while j < n and (src[j].isalnum() or src[j] == "_"):
                j += 1
            yield ("id", i, j)
            i = j
            continue
        yield ("p", i, i + 1)
        i += 1


class Decl:
    def __init__(self, start, end, toks):
        self.start, self.end, self.toks = start, end, toks


def _decls(src):
    """File-scope declarations: Decl(start, end, [(kind, s, e)]) with comments
    and preprocessor lines between them left out."""
    toks = list(_tokens(src))
    out = []
    cur = []
    depth = 0
    for t in toks:
        kind, s, e = t
        if kind in ("ws", "pp") and not cur:
            continue
        if kind == "pp":
            cur.append(t)
            continue
        cur.append(t)
        if kind != "p":
            continue
        ch = src[s]
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
            if depth == 0 and ch == "}":
                # a function body ends the declaration; a struct body does not
                sig = [x for x in cur if x[0] not in ("ws", "pp")]
                if _is_function_body(src, sig):
                    out.append(Decl(cur[0][1], e, cur))
                    cur = []
        elif ch == ";" and depth == 0:
            out.append(Decl(cur[0][1], e, cur))
            cur = []
    if cur and any(x[0] not in ("ws", "pp") for x in cur):
        out.append(Decl(cur[0][1], cur[-1][2], cur))
    return out


def _text(src, t):
    return src[t[1] : t[2]]


def _body_open(src, sig):
    """Index in SIG of the '{' that opens a function body, or -1 -- tcc's own
    rule (decl/module.c yasc_export_capture): a '{' at depth 0 right after
    ')' (a parameter list or an attribute), unless a struct, union or enum
    keyword is still waiting for its body."""
    level = 0
    tag_waits = False
    prev = None
    for i, t in enumerate(sig):
        x = _text(src, t)
        if level == 0:
            if x in ("struct", "union", "enum"):
                tag_waits = True
            elif x == "{":
                if not tag_waits and prev == ")":
                    return i
                tag_waits = False
            elif x == "(":
                if prev not in ("__attribute__", "__attribute", "borrows", "takes", "owned", "union", "@"):
                    tag_waits = False
            elif t[0] in ("p", "str") and x not in (")", ":"):
                tag_waits = False
        if t[0] == "p" and x in "([{":
            level += 1
        elif t[0] == "p" and x in ")]}":
            level -= 1
        prev = x
    return -1


def _is_function_body(src, sig):
    return _body_open(src, sig) >= 0


def _first_word(src, d):
    for t in d.toks:
        if t[0] not in ("ws", "pp"):
            return _text(src, t), t
    return None, None


def _pp_stack(src, pos):
    """The #if..#endif and `#pragma tcc c_begin`..`c_end` regions open at
    POS, outermost first: (start, kind, lines) -- kind "if" with its #if line
    and the #elif/#else lines of the branch POS is in, or "c"."""
    stack = []
    for kind, s, e in _tokens(src):
        if s >= pos:
            break
        if kind != "pp":
            continue
        line = src[s:e].strip()
        d = line.lstrip("#").strip()
        word = d.split(None, 1)[0] if d else ""
        if word in ("if", "ifdef", "ifndef"):
            stack.append((s, "if", (line,)))
        elif word in ("elif", "else"):
            for i in range(len(stack) - 1, -1, -1):
                if stack[i][1] == "if":
                    st, k, lines = stack[i]
                    stack[i] = (st, k, lines + (line,))
                    break
        elif word == "endif":
            while stack and stack[-1][1] != "if":
                stack.pop()
            if stack:
                stack.pop()
        elif word == "pragma" and re.match(r"pragma\s+tcc\s+c_begin", d):
            stack.append((s, "c", ("#pragma tcc c_begin",)))
        elif word == "pragma" and re.match(r"pragma\s+tcc\s+c_end", d):
            for i in range(len(stack) - 1, -1, -1):
                if stack[i][1] == "c":
                    del stack[i:]
                    break
    return stack


def _outside_regions(src, pos):
    """POS, or the start of the outermost #if..#endif or `#pragma tcc
    c_begin`..`c_end` region around it: the block goes at file level, in the
    module's own dialect."""
    stack = _pp_stack(src, pos)
    return stack[0][0] if stack else pos


def _render_block(items):
    """The block's lines: each declaration inside the regions it was in
    (re-opened around it: a regular-C declaration stays regular C, an #ifdef'd
    one stays #ifdef'd), indented."""
    out = []
    cur = []
    def close(frame):
        out.append("#pragma tcc c_end" if frame[1] == "c" else "#endif")
    for ctx, text in items:
        k = 0
        extra = None
        while k < len(cur) and k < len(ctx) and cur[k][0] == ctx[k][0]:
            if cur[k][2] == ctx[k][2]:
                k += 1
                continue
            # the same #if, a later branch: only its new lines
            if ctx[k][2][: len(cur[k][2])] == cur[k][2] and k == len(cur) - 1:
                extra = ctx[k][2][len(cur[k][2]):]
            break
        if extra is not None:
            out.extend(extra)
            cur = cur[:k] + [ctx[k]]
            k += 1
        for frame in reversed(cur[k:]):
            close(frame)
        for frame in ctx[k:]:
            out.extend(frame[2])
        cur = list(ctx)
        out.extend(("  " + l if l.strip() else l) for l in text.split("\n"))
    for frame in reversed(cur):
        close(frame)
    return "\n".join(out)


def convert(src):
    """SRC rewritten, or SRC itself when there is nothing to do."""
    decls = _decls(src)
    if not decls:
        return src
    words = [(_first_word(src, d), d) for d in decls]
    if not any(w == "module" for (w, _), _ in words):
        return src
    exports = [(t, d) for (w, t), d in words if w == "export"]
    if not exports:
        return src
    # already a block (and nothing else)?
    plain = []
    for t, d in exports:
        sig = [x for x in d.toks if x[0] not in ("ws", "pp")]
        nxt = _text(src, sig[1]) if len(sig) > 1 else ""
        if nxt in ("import", "{"):
            continue
        plain.append((t, d, sig))
    if not plain:
        return src

    # where the block goes: at the first export that moves, or before the
    # module's first function body if that comes earlier (tcc ends the export
    # section there).  Private prototypes, types and `extern` lines above it
    # stay above: exports may name them.
    module_decl = None
    first_body = None
    for (w, t), d in words:
        if w == "module" and module_decl is None:
            module_decl = d
        elif w not in ("export", "import") and first_body is None:
            sig = [x for x in d.toks if x[0] not in ("ws", "pp")]
            if _body_open(src, sig) >= 0:
                first_body = d.start
    insert_at = plain[0][1].start
    if first_body is not None and first_body < insert_at:
        insert_at = first_body
    insert_at = _outside_regions(src, insert_at)

    block = []
    edits = []  # (start, end, replacement)
    for t, d, sig in plain:
        exp_start, exp_end = t[1], t[2]
        # the text after `export` (and the space after it)
        rest_start = exp_end
        while rest_start < d.end and src[rest_start] in " \t":
            rest_start += 1
        open_i = _body_open(src, sig[1:])
        is_inline = any(_text(src, x) in ("inline", "__inline", "__inline__") for x in sig[1:open_i + 1 if open_i >= 0 else None])
        if open_i >= 0 and not is_inline:
            brace = sig[1 + open_i]
            head = src[rest_start : brace[1]].rstrip()
            block.append((tuple(_pp_stack(src, d.start)), head + ";"))
            edits.append((exp_start, rest_start, ""))
        else:
            text = src[rest_start : d.end]
            # the declaration and the line it leaves empty, with a comment
            # after it on its line and the comment lines right above it
            s, e = d.start, d.end
            while e < len(src) and src[e] in " \t":
                e += 1
            m = re.match(r"(/\*.*?\*/|//[^\n]*)[ \t]*(?=\n)", src[e:])
            if m and "\n" not in m.group(1):
                text += " " + m.group(1)
                e += m.end()
            ls = src.rfind("\n", 0, s) + 1
            if e < len(src) and src[e] == "\n" and src[ls:s].strip() == "":
                s = ls
                e += 1
                above = []
                while s > 0:
                    prev_ls = src.rfind("\n", 0, s - 1) + 1
                    line = src[prev_ls : s - 1]
                    st = line.strip()
                    if st.startswith("//") or (st.startswith("/*") and st.endswith("*/")):
                        above.insert(0, st)
                        s = prev_ls
                        continue
                    if st.endswith("*/") and "/*" not in st:
                        k = src.rfind("/*", 0, prev_ls)
                        kls = src.rfind("\n", 0, k) + 1 if k >= 0 else -1
                        if k >= 0 and src[kls:k].strip() == "":
                            above.insert(0, "\n".join(l.strip() if i == 0 else " " + l.strip() for i, l in enumerate(src[k : s - 1].split("\n"))))
                            s = kls
                            continue
                    break
                if above:
                    text = "\n".join(above) + "\n" + text
            block.append((tuple(_pp_stack(src, d.start)), text))
            edits.append((s, e, ""))

    # a removal that took comment lines above the first export starts before
    # the block's place: the block goes there instead
    for s_, e_, r_ in edits:
        if r_ == "" and s_ < insert_at < e_ or (r_ == "" and s_ < insert_at and e_ == insert_at):
            insert_at = s_
    for s_, e_, r_ in edits:
        if r_ == "" and s_ <= insert_at < e_:
            insert_at = s_

    body = _render_block(block)
    # join with `module M;` when only space is between them
    joined = False
    if module_decl is not None and src[module_decl.end : insert_at].strip() == "" and not any(
        s < insert_at and e > module_decl.end for s, e, _ in edits if s < module_decl.end
    ):
        mtext = src[module_decl.start : module_decl.end]
        if mtext.rstrip().endswith(";"):
            new_module = mtext.rstrip()[:-1].rstrip() + " export {\n" + body + "\n}\n"
            edits.append((module_decl.start, insert_at, new_module + ("\n" if insert_at < len(src) else "")))
            joined = True
    if not joined:
        sep = "" if insert_at == 0 or src[insert_at - 1] == "\n" else "\n"
        edits.append((insert_at, insert_at, sep + "export {\n" + body + "\n}\n" + ("\n" if insert_at < len(src) else "")))

    # apply, last first; edits never overlap except a removal inside the join
    out = src
    for s, e, r in sorted(edits, key=lambda x: (x[0], x[1]), reverse=True):
        out = out[:s] + r + out[e:]
    # the regions the moves left empty
    while True:
        n = re.sub(r"^[ \t]*#[ \t]*if[^\n]*\n(?:[ \t]*\n|[ \t]*#[ \t]*(?:else|elif)[^\n]*\n)*[ \t]*#[ \t]*endif[^\n]*\n",
                   "", out, flags=re.M)
        n = re.sub(r"^[ \t]*#pragma tcc c_begin[ \t]*\n(?:[ \t]*\n)*[ \t]*#pragma tcc c_end[ \t]*\n", "", n, flags=re.M)
        if n == out:
            break
        out = n
    out = re.sub(r"\n{3,}", "\n\n", out)
    return out


def main(argv):
    in_place = check = False
    files = []
    for a in argv:
        if a == "-i":
            in_place = True
        elif a == "--check":
            check = True
        else:
            files.append(a)
    changed = 0
    for f in files:
        src = open(f).read()
        out = convert(src)
        if out != src:
            changed += 1
        if check:
            if out != src:
                print(f"{f}: not in the export-section form")
        elif in_place:
            if out != src:
                open(f, "w").write(out)
        else:
            sys.stdout.write(out)
    return 1 if check and changed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
