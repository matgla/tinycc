#!/usr/bin/env python3
"""bugdesk_verify.py: after a local /review run, Qwen4-35B-Q8 verifies the whole set and commits it (falls back to Flash-Next after 2x fail).

USER 2026-12-06: the verifier is Flash-Next, not Opus.  When every pack of a run is done (`/review -n N`), this:
  1. checks each pack with the tool: every loop has paths, a coder that reached its last round, verdicts; a loop with
     hits has a report (or a duplicate note).  A pack that misses something is INCOMPLETE;
  2. has Flash-Next write the pack's card (docs/review/cards/<path>.md, one section per function) from the analyst's
     paths, the programs' verdicts and the reports; a section left as the skeleton makes the pack INCOMPLETE;
  3. has Flash-Next verify every report against its evidence: accept (a new docs/bugs/<slug>.md and its README line, a
     second-way section appended to the report it names) or reject (noted, not filed);
  3a. a pack it does not accept (INCOMPLETE, or a report rejected) is reworked ONCE (USER 2026-12-06): each loop's
     coder resumes for 2 more rounds with the verifier's reasons, a rejected report is set aside (report.rejected.md)
     and written again with the reason, then steps 1-3 run again for the pack.  Not for a failed pack, a loop without
     paths or a target the build does not have.  rework.md in a loop dir marks it reworked;
  4. writes the run's report docs/review/local/<time>.md (every pack, what was filed, what is incomplete and why),
     regenerates docs/review/functions, and commits the named paths on deliver/readonly of the shared tree;
  5. puts a notice for the bug desk (~/.cache/tinycc-review/notify.jsonl): the TUI shows it until it is seen; an
     incomplete pack, a rejected report or a commit that could not be made is a warning.

    bugdesk_verify.py finish SETUP BATCH N [--no-rework]   (by hand: verify and commit the last N done packs of BATCH)
    bugdesk_verify.py recheck SETUP NAME... | --unaccepted   (USER 2026-12-07: packs verified before, under the old bar
        or before o0 programs were filed: write the reports their loops miss, o0 included, then verify again, no rework,
        and commit; the new run report replaces their rows in the bug desk's verify tab.  --unaccepted: every pack of
        SETUP whose last run report row is not complete)
"""
import glob, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bugdesk_review as rv

H = os.path.expanduser("~")
B = rv.ai.CFG.CACHE
NOTIFY = B + "/notify.jsonl"
TREE = rv.TREE
BRANCH = "deliver/readonly"
VERIFIER = rv.ai.CFG.role("verify")
EFFORT = "low"   # USER 2026-12-07: the verification (reports, cards) at reasoning effort low
SKEL = "One sentence: what it returns or rewrites."
by_line = lambda: "qwen4-35b-q8 (local), verified by qwen4-35b-q8, %s" % time.strftime("%F")


def notify(level, text, path=None):
    os.makedirs(B, exist_ok=True)
    with open(NOTIFY, "a") as f:
        f.write(json.dumps({"t": time.strftime("%F %T"), "level": level, "text": text, "path": path, "seen": False}) + "\n")


def notices():
    try: return [json.loads(l) for l in open(NOTIFY) if l.strip()]
    except OSError: return []


def seen_all():
    ns = notices()
    for n in ns: n["seen"] = True
    tmp = NOTIFY + ".tmp"; open(tmp, "w").write("".join(json.dumps(n) + "\n" for n in ns)); os.replace(tmp, NOTIFY)


# ------------------------------------------------------------------ the tool's checks

def loops(setup, it):
    s = rv.SETUPS[setup]; name = rv.item_name(it)
    ds = ["%s/%s/%s" % (rv.F, setup, name)]
    if s["loops"] > 1 and s["analyst"]: ds.append("%s/%s-l2/%s" % (rv.F, setup, name))
    return ds


def check(setup, it):
    """what the pack misses, by the tool: [] when it is complete"""
    s = rv.SETUPS[setup]; bad = []
    for d in loops(setup, it):
        k = d.split("/fsec/")[-1]
        if s["analyst"] and (not os.path.exists(d + "/paths.md") or os.path.getsize(d + "/paths.md") < 200):
            bad.append("%s: the analyst gave no paths" % k)
        try: log = open(d + ".log").read()
        except OSError: log = ""
        if "judge r%d:" % s["rounds"] not in log: bad.append("%s: the coder did not reach round %d" % (k, s["rounds"]))
        if not glob.glob(d + "/fsec/r*.verdicts"): bad.append("%s: no verdicts" % k)
        if rv.hits(d) and not os.path.exists(d + "/report.md"): bad.append("%s: %d hits but no report" % (k, rv.hits(d)))
    # 2026-12-06: the runtime packs (lib/) ran no line of the target: the judge's coverage is the compiler's. A pack
    # whose programs never ran the target reviewed nothing, whatever the verdicts say
    ran = [int(m) for d in loops(setup, it) for f in glob.glob(d + "/fsec/r*.verdicts")
           for m in re.findall(r"(\d+) of \d+ lines of \w+ ran|\"coverage\": \"(\d+) of", open(f).read()) and
           [x for t in re.findall(r"(\d+) of \d+ lines of \w+ ran|\"coverage\": \"(\d+) of", open(f).read()) for x in t if x]]
    if rv.out_of_reach(it):   # no rework mends this: the judge cannot run the target at all
        bad.append("out of the judge's reach: no plain-C program the judge accepts runs the target (review_reach.py)")
    elif not any(ran) and not any(rv.hits(d) for d in loops(setup, it)):
        vs = [l.split()[0] for d in loops(setup, it) for f in glob.glob(d + "/fsec/r*.verdicts") for l in open(f) if l.strip()]
        if vs and all(v in ("rejected", "error", "unclean") for v in vs):
            bad.append("the judge refused every program (%d: rejected/error/unclean), so none was measured" % len(vs))
        else:
            bad.append("no program ran a line of the target")
    return bad


def functions_of(it):
    if it[0] == "group": return [tuple(l.split()[:2]) for l in open(os.path.abspath(it[1]) + "/functions") if l.strip()]
    return [(it[1], it[2])]


# ------------------------------------------------------------------ the card

CARD = """You write the review card of functions of a TinyCC fork (ARM Thumb-2 target, SSA/IR optimizer) from a finished
local review: the functions' code, the reviewer's analysis (conditions the code needs and where they are checked), the
verdicts of the programs a coder wrote to break them, and the reports of the bugs it found.

Fill in every section of the skeleton below, in its exact form: keep each `## `name`` heading and its `- hash:`,
`- status:`, `- kind:` lines as they are; leave `- by:` and `- report:` as they are (the tool sets them). Replace the
five placeholder paragraphs:
**Says.**  one sentence: what the function returns or rewrites.
**Needs.**  the conditions that must hold for its result to be right, numbered, one per line.
**Checked by.**  for each number: the line that tests it (`L123`), or the caller that guarantees it
(`file.c: function`), or NOTHING.
**Tried.**  for each NOTHING: what the programs did (how many, which verdicts: hit/same/missed) or the report that shows
it broken (its file name).
**Open.**  what was not looked at or is not clear; or nothing.
Only claims the material supports. A trivial function (a getter, a lookup) gets one Need or none.

Then judge whether the review of this pack is complete.  USER 2026-12-07: it is incomplete ONLY for one of these:
- no program reached the functions (no verdict shows a line of them run, and no hit);
- a hit that no report of this pack explains;
- code the judge's coverage cannot see (the runtime in lib/, compiled for the target): no line counts, so which paths
  ran is unknown.
A deciding condition that no program tried is NOT a reason: it is NOTHING in **Checked by.**, its line in **Tried.**,
and a sentence in **Open.**.  No review tries everything; do not ask for more programs.  An incomplete review says so
in each **Open.** paragraph, starting with "INCOMPLETE:" and the reason.

Output the filled skeleton, then one last line, exactly:
PACK: complete | incomplete: <reason in one sentence>

# Skeleton
{SKEL}

# The functions' code
{CODE}

# The reviewer's analysis (last loop)
{PATHS}

# Verdicts of the programs
{VERDICTS}

# Reports of this pack
{REPORTS}"""


def skeleton(it):
    if it[0] == "group" and os.path.exists(os.path.abspath(it[1]) + "/card.md"):
        t = open(os.path.abspath(it[1]) + "/card.md").read()
        return re.sub(r"\A# .*\n+", "", t).strip() + "\n"
    out = []
    for path, fn in functions_of(it):
        r = subprocess.run([sys.executable, TREE + "/scripts/review_list.py", "--card", "%s:%s" % (path, fn)],
                           cwd=TREE, capture_output=True, text=True)
        out.append(r.stdout.strip())
    return "\n\n".join(out) + "\n"


def write_card(ask, setup, it, reports):
    """the card text (sections) or (None, why)"""
    ds = loops(setup, it); last = ds[-1]
    code = open(ds[0] + "/code.md").read().split("\n# the whole file ", 1)[0][:60000]
    ver = "\n".join(open(f).read()[:6000] for d in ds for f in sorted(glob.glob(d + "/fsec/r*.verdicts")))[:20000]
    rep = "\n\n".join("## %s\n%s" % (k, t[:4000]) for k, t in reports) or "(none: no program broke a function)"
    sk = skeleton(it)
    txt = ask(CARD.replace("{SKEL}", sk).replace("{CODE}", code).replace("{PATHS}", open(last + "/paths.md").read()[:30000]
              if os.path.exists(last + "/paths.md") else "(none)").replace("{VERDICTS}", ver).replace("{REPORTS}", rep),
              "card " + rv.item_name(it)).strip()
    txt = re.sub(r"\A```\w*\n|\n```\s*\Z", "", txt)
    m = re.search(r"^PACK:\s*(complete|incomplete)\b:?\s*(.*)$", txt, re.M | re.I)
    txt = re.sub(r"^PACK:.*$\n?", "", txt, flags=re.M).rstrip() + "\n"
    verdict = "incomplete: the verifier gave no PACK line" if not m else \
        "" if m[1].lower() == "complete" else "incomplete (verifier): " + (m[2].strip() or "no reason given")
    want = [fn for _, fn in functions_of(it)]
    got = re.findall(r"^## `(\w+)`", txt, re.M)
    miss = [f for f in want if f not in got]
    if miss: return None, "card: no section for %s" % ", ".join(miss[:8])
    if SKEL in txt: return None, "card: %d section(s) left as the skeleton" % txt.count(SKEL)
    txt = re.sub(r"^- by:.*$", "- by: " + by_line(), txt, flags=re.M)
    return txt, verdict


def merge_card(path, sections):
    """put the sections into docs/review/cards/<path>.md: a function's old section is replaced (a re-review), a new one
    appended"""
    f = os.path.join(TREE, "docs/review/cards", path + ".md")
    old = open(f).read() if os.path.exists(f) else "# %s\n" % path
    for sec in re.split(r"(?=^## `)", sections, flags=re.M):
        m = re.match(r"## `(\w+)`", sec)
        if not m: continue
        sec = sec.strip() + "\n"
        pat = re.compile(r"^## `%s`\n.*?(?=^## `|\Z)" % re.escape(m[1]), re.M | re.S)
        old = pat.sub(lambda _: sec + "\n", old, count=1) if pat.search(old) else old.rstrip() + "\n\n" + sec
    os.makedirs(os.path.dirname(f), exist_ok=True); open(f, "w").write(old)
    return os.path.relpath(f, TREE)


# ------------------------------------------------------------------ the reports

VERIFY = """You verify a bug report that a local pipeline wrote for a TinyCC fork (ARM Thumb-2, SSA/IR optimizer), before it
is filed in the project's docs/bugs. Below: the report, the evidence it was written from (the program, the outputs at
each -O level and on hosts, the pass whose disabling makes it right, the IR), and the duplicate check's answer.

Accept only if all hold: the evidence shows a real miscompile (the hosts agree and a tcc -O level differs from them,
-O0 included: a program wrong already at -O0 is a miscompile too, of the front end, ABI or code generation; no
undefined behaviour in the program); every output, -O level and pass name in the report is the one in the evidence;
the root cause names code that the evidence points at (the pass it names is the one the disabling runs show, or the
report says plainly what is not shown). A wrong detail that can be fixed is a reject with the fix in WHY.

Answer exactly:
VERDICT: accept | reject
WHY: two to four sentences.
SLUG: a short kebab-case file name that says what goes wrong (e.g. memmove-global-fwd-ignores-call-result)
TITLE: one line for the index, what goes wrong, with the pass name

# Report
{REPORT}

# Evidence
{EVIDENCE}

# Duplicate check
{DEDUP}"""


def verify_report(ask, d):
    """(kind, verdict dict): kind is new / second-way / duplicate; the verifier's accept or reject"""
    rep = open(d + "/report.md").read()
    m = re.match(r"<!-- (duplicate of|append to) docs/bugs/(\S+\.md)", rep)
    if m and m[1] == "duplicate of": return "duplicate", {"verdict": "accept", "target": m[2], "why": "duplicate check"}
    kind, target = ("second-way", m[2]) if m else ("new", None)
    if kind == "second-way" and not os.path.exists(os.path.join(TREE, "docs/bugs", target)):
        return kind, {"verdict": "reject", "target": target, "why": "the report to extend, %s, is not in docs/bugs" % target}
    ev = open(d + "/report.evidence.md").read() if os.path.exists(d + "/report.evidence.md") else "(no evidence file)"
    dd = open(d + "/dedup.md").read() if os.path.exists(d + "/dedup.md") else "(none)"
    txt = ask(VERIFY.replace("{REPORT}", rep[:40000]).replace("{EVIDENCE}", ev[:40000]).replace("{DEDUP}", dd[:8000]),
              "verify " + d.split("/fsec/")[-1])
    g = lambda k: (re.search(r"^%s:\s*(.+)$" % k, txt, re.M | re.I) or [None, ""])[1].strip()
    v = {"verdict": "accept" if g("VERDICT").lower().startswith("accept") else "reject", "why": g("WHY") or txt[-400:],
         "target": target, "slug": re.sub(r"[^a-z0-9-]+", "-", g("SLUG").lower()).strip("-")[:70],
         "title": g("TITLE")}
    if kind == "new" and v["verdict"] == "accept":
        if not v["slug"]: v.update(verdict="reject", why="no slug: " + v["why"])
        elif os.path.exists(os.path.join(TREE, "docs/bugs", v["slug"] + ".md")):
            v["slug"] += "-" + time.strftime("%m%d")
        if not re.search(r"^## (Summary|Reproducer)", rep, re.M): v.update(verdict="reject", why="the report has no Summary/Reproducer")
    return kind, v


SAME = """Two bug reports for a TinyCC fork, written from two review loops of one run. Do they describe the same bug: the
same pass or function and the same missing condition (one fix would close both)? A different program shape alone does
not make it a different bug.

Answer exactly:
SAME: yes | no
WHY: one or two sentences.

# Report A (filed)
{A}

# Report B (new)
{B}"""


def same_bug(ask, a, b):
    txt = ask(SAME.replace("{A}", a[:20000]).replace("{B}", b[:20000]), "same-bug")
    return bool(re.search(r"^SAME:\s*yes", txt, re.M | re.I))


def readme_line(title, slug, report):
    lv = re.search(r"-O[123s][^\n]{0,40}", report)
    fl = "(-O1 up)" if not lv or "-O1" in lv[0] else "(%s)" % lv[0].split(".")[0].strip()[:30]
    return "- [%s](%s.md) %s\n" % (title.replace("[", "").replace("]", ""), slug, fl)


def add_readme(lines):
    f = os.path.join(TREE, "docs/bugs/README.md"); t = open(f).read()
    head = "## Open reports — local review pipeline"
    i = t.index(head); j = t.find("\n## ", i + len(head)); j = len(t) if j < 0 else j
    sec = t[i:j].rstrip("\n") + "\n" + "".join(lines)
    open(f, "w").write(t[:i] + sec + t[j:])


# ------------------------------------------------------------------ git

def git(*a, **k):
    return subprocess.run(["git", "-C", TREE] + list(a), capture_output=True, text=True, **k)


class EngineDown(Exception):
    """the verifier's model did not answer (its server gone: OOM kill, crash) even after one restart.  Not a judgement
    of the pack: it must not count as incomplete, nor spend the pack's one rework (2026-12-07: an OOM-killed Strata
    turned into 'card: Connection refused' and a rework)"""


def assess(ask, setup, it, err, run_new):
    """the verifier's judgement of one pack, nothing written yet: {bad, outcome, rejected: [(loop dir, why)],
    writes: [(path, mode, text)], new: [(slug.md, text)], readme: [line], filed: [slug], card: text or None}"""
    name = rv.item_name(it); bad = ["failed: %s" % err] if err else check(setup, it)
    a = {"bad": bad, "outcome": [], "rejected": [], "writes": [], "new": [], "readme": [], "filed": [], "card": None}
    reports, outcome = [], a["outcome"]
    for d in loops(setup, it):
        if not os.path.exists(d + "/report.md"): continue
        k = d.split("/fsec/")[-1]
        try: kind, v = verify_report(ask, d)
        except EngineDown: raise
        except Exception as e: bad.append("%s: verifying the report failed: %s" % (k, e)); continue
        if v["verdict"] != "accept":
            outcome.append("report of %s REJECTED: %s" % (k, v["why"])); a["rejected"].append((d, v["why"])); continue
        rep = open(d + "/report.md").read()
        if kind == "duplicate":
            outcome.append("%s: duplicate of %s" % (k, v["target"])); reports.append((v["target"], "duplicate")); continue
        if kind == "second-way":
            body = re.sub(r"\A<!--.*?-->\n", "", rep, flags=re.S).strip()
            a["writes"].append((os.path.join(TREE, "docs/bugs", v["target"]), "a", "\n" + body + "\n"))
            outcome.append("%s: second way added to %s" % (k, v["target"])); a["filed"].append(v["target"])
            reports.append((v["target"], body)); continue
        # a later loop (or pack) of this run may have found the bug already filed in this run: one report, not two
        twin = next((sl for sl, t in run_new + a["new"] if same_bug(ask, t, rep)), None)
        if twin:
            outcome.append("%s: the same bug as %s (filed in this run)" % (k, twin)); reports.append((twin, "duplicate"))
            continue
        a["writes"].append((os.path.join(TREE, "docs/bugs", v["slug"] + ".md"), "w", rep)); a["new"].append((v["slug"] + ".md", rep))
        a["readme"].append(readme_line(v["title"] or v["slug"], v["slug"], rep))
        outcome.append("%s: NEW docs/bugs/%s.md" % (k, v["slug"])); a["filed"].append(v["slug"] + ".md")
        reports.append((v["slug"] + ".md", rep))
    if not err and not any("did not reach" in b or "no paths" in b for b in bad):
        try:
            card, why = write_card(ask, setup, it, reports)
        except EngineDown: raise
        except Exception as e:
            card, why = None, "card: %s" % e
        if card and why: bad.append(why)   # the card is fine, but the verifier calls the review incomplete
        if card:
            for slug, text in reports:   # a report names the function it is about: its card section points to it
                for _, fn in functions_of(it):
                    if re.search(r"\b%s\b" % re.escape(fn), text if text != "duplicate" else "") or len(functions_of(it)) == 1:
                        card = re.sub(r"(^## `%s`\n(?:.*\n)*?)- report: .*" % re.escape(fn),
                                      lambda m: m[1] + "- report: " + slug, card, count=1, flags=re.M)
            a["card"] = card
        else: bad.append(why)
    return a


def reworked(setup, it):
    return any(os.path.exists(d + "/rework.md") for d in loops(setup, it))


def finish(eng, setup, done, lst, say=print, rework=None):
    """done: [(item, results or None, error)] of this run, in order.  rework(item, why, rejected) -> results: called once
    for a pack the verifier does not accept (incomplete, or a report rejected); the pack is then judged again"""
    import http.client
    import bugdesk_ai as ai

    def use(model=VERIFIER):
        eng.use(model)
        eng.stream = rv.F + "/stream/verify/stream.txt"
        eng.effort = EFFORT

    used_models = set()

    def ask(p, label):
        """Try VERIFIER (Qwen4-35B-Q8) 2x; if it fails twice, fall back to Flash-Next; then EngineDown."""
        eng.stream = rv.F + "/stream/verify/stream.txt"
        eng.effort = EFFORT
        last_err = None
        for model in (VERIFIER, ai.FALLBACK_MODEL):
            tries = (0, 1) if model == VERIFIER else (0,)
            for k in tries:
                try:
                    if eng.name != model:
                        use(model)
                    out = eng.chat([{"role": "user", "content": p}], label)
                    if out.strip():
                        used_models.add(model)
                        return out
                    last_err = RuntimeError("%s returned empty response" % model)
                except (OSError, http.client.HTTPException, RuntimeError) as e:
                    last_err = e
                say("verify: %s failed (%s)%s" % (model, last_err, "; retrying" if k == 0 and tries == (0, 1) else ""))
                try: eng.stop()
                except Exception: pass
                eng.name = None
            if model == VERIFIER:
                say("verify: %s failed 2x, falling back to %s" % (VERIFIER, ai.FALLBACK_MODEL))
        raise EngineDown("the verifier's engine failed (including fallback): %s" % last_err)
    use(VERIFIER)
    stamp = time.strftime("%Y%m%d-%H%M")
    rows, files, filed, warn = [], set(), [], []
    readme, run_new = [], []
    br = git("branch", "--show-current").stdout.strip()
    # paths someone else has changed and not committed: our commit must not take their change along
    dirty = {l[3:] for l in git("status", "--porcelain").stdout.splitlines()}
    say("verify: start, %d pack%s" % (len(done), "" if len(done) == 1 else "s"))   # the monitor's verify row reads these
    for i, (it, res, err) in enumerate(done, 1):
        name = rv.item_name(it)
        say("verify %d/%d %s: reports and card" % (i, len(done), name))
        try: a = assess(ask, setup, it, err, run_new)
        except EngineDown as e:   # no verdict, no rework: the pack waits for the next verify (bugdesk_verify.py finish)
            say("verify %d/%d %s: NOT VERIFIED (%s)" % (i, len(done), name, e))
            warn.append("%s: not verified: %s" % (name, e))
            rows.append("| %s | %d | - | - | not verified: %s |" % (name, len(functions_of(it)), e))
            continue
        # USER 2026-12-06: a rework, once.  Not for what more rounds cannot mend: a failed pack, no paths, a target the
        # build does not have
        if rework and not err and (a["bad"] or a["rejected"]) and not reworked(setup, it) \
                and not any("no paths" in b or "not compiled for the target" in b or "out of the judge's reach" in b
                            for b in a["bad"]):
            why = "\n".join("- " + b for b in a["bad"]) + "".join("\n- the report of %s was rejected: %s"
                                                               % (d.split("/fsec/")[-1], w) for d, w in a["rejected"])
            say("verify %d/%d %s: rework (%s)" % (i, len(done), name, why.strip().split("\n")[0][2:120]))
            try:
                eng.effort = None   # the rework's coder and report writer keep their own effort
                res = rework(it, why.strip(), a["rejected"]) or res
                say("verify %d/%d %s: reports and card again" % (i, len(done), name))
                use(); a = assess(ask, setup, it, err, run_new); a["outcome"].insert(0, "reworked once")
            except EngineDown as e:
                say("verify %d/%d %s: NOT VERIFIED (%s)" % (i, len(done), name, e))
                warn.append("%s: not verified after its rework: %s" % (name, e))
                rows.append("| %s | %d | - | reworked once | not verified: %s |" % (name, len(functions_of(it)), e))
                continue
            except Exception as e:
                import traceback; traceback.print_exc(); use(); a["bad"].append("rework failed: %s" % e)
        bad, outcome = a["bad"], a["outcome"]
        for f, mode, text in a["writes"]:
            open(f, mode).write(text); files.add(os.path.relpath(f, TREE))
        run_new += a["new"]; readme += a["readme"]; filed += a["filed"]
        if a["card"]:
            files.add(merge_card(functions_of(it)[0][0], a["card"])); outcome.append("card merged")
        warn += ["%s: report rejected" % name for _ in a["rejected"]]
        if bad: warn.append("%s: INCOMPLETE (%s)" % (name, "; ".join(bad)))
        say("verify %d/%d %s: %s" % (i, len(done), name, "INCOMPLETE" if bad else "complete"))
        nh = sum(n for _, n, _ in res) if res else 0
        rows.append("| %s | %d | %d | %s | %s |" % (name, len(functions_of(it)), nh, "; ".join(outcome) or "-",
                                                    "; ".join(bad) or "complete"))
    if readme:
        add_readme(readme); files.add("docs/bugs/README.md")
    os.makedirs(os.path.join(TREE, "docs/review/local"), exist_ok=True)
    rp = "docs/review/local/%s.md" % stamp
    v_who = "qwen4-35b-q8" + (" (+ flash-next fallback)" if "flash-next" in used_models else "")
    text = ("# Local review %s (%s)\n\nBatch `%s`, %d packs; verified and filed by %s.\n\n"
            "| pack | functions | hits | filed | state |\n|---|---|---|---|---|\n%s\n\n"
            "%s\n" % (time.strftime("%F %T"), setup, os.path.basename(lst) if lst else "(command line)", len(done),
                      v_who, "\n".join(rows), ("## Incomplete or rejected\n\n" + "\n".join("- " + w for w in warn)) if warn
                      else "Every pack is complete."))
    open(os.path.join(TREE, rp), "w").write(text); files.add(rp)
    subprocess.run([sys.executable, TREE + "/scripts/review_list.py"], cwd=TREE, capture_output=True)
    files.add("docs/review/functions")
    clash = sorted(f for f in files if any(x == f or x.startswith(f.rstrip("/") + "/") for x in dirty))
    msg = "local review %s: %d packs, %d reports filed%s" % (stamp, len(done), len(filed),
                                                            ", %d incomplete/rejected" % len(warn) if warn else "")
    if br != BRANCH:
        warn.append("not committed: the shared tree is on %s, not %s" % (br, BRANCH))
    elif clash:
        warn.append("not committed: uncommitted changes of someone else in %s" % ", ".join(clash))
    else:
        git("add", "--", *sorted(files))
        body = "%s\n\nBatch %s with %s; cards, reports and the run's report %s.\nFiled: %s\n\n%s" % (
            "review: " + msg, os.path.basename(lst) if lst else "-", setup, rp, ", ".join(filed) or "none",
            "Verified-by: %s (local)" % v_who)
        r = git("commit", "-q", "-m", body, "--", *sorted(files))
        if r.returncode: warn.append("commit failed: " + (r.stderr or r.stdout).strip()[-300:])
        else: msg += " (commit %s)" % git("rev-parse", "--short", "HEAD").stdout.strip()
    say("verify: committing" if br == BRANCH and not clash else "verify: writing the run's report")
    say("verify: " + msg)
    for w in warn: say("verify: " + w)
    notify("warn" if warn else "ok", msg + ("; " + "; ".join(warn) if warn else ""), os.path.join(TREE, rp))
    return msg, warn


def unaccepted(setup):
    """names of SETUP's packs whose newest row in docs/review/local/*.md is not complete or has a rejected report"""
    last = {}
    for f in sorted(glob.glob(TREE + "/docs/review/local/*.md")):
        t = open(f, errors="replace").read()
        m = re.search(r"^# Local review \S+ \S+ \(([\w.-]+)\)", t, re.M)
        if not m or m[1] != setup: continue
        for row in re.findall(r"^\| (?!pack \||---)(.+) \|$", t, re.M):
            c = [x.strip() for x in row.split(" | ")]
            if len(c) == 5: last[c[0]] = c[4] != "complete" or "REJECTED" in c[3]
    return [n for n, bad in last.items() if bad]


def recheck(setup, names):
    import bugdesk_ai as ai
    its = []
    for n in names:
        it, _ = rv.find_item(n)
        if it is None: rv.say("recheck: %s: not in any triage batch, skipped" % n)
        else: its.append(it)
    if not its: return
    eng = ai.Engine(lambda x: rv.say(x), me=rv.UNIT)
    try:
        done = []
        for i, it in enumerate(its, 1):
            rv.say("recheck %d/%d %s: missing reports" % (i, len(its), rv.item_name(it)))
            done.append((it, rv.report_loops(eng, loops(setup, it)), None))
        finish(eng, setup, done, None, rv.say, rework=None)
    finally:
        eng.stop()


if __name__ == "__main__":
    import signal   # 2026-12-07: systemctl stop sent SIGTERM, finally never ran and the llama-server kept the card
    signal.signal(signal.SIGTERM, lambda *x: (_ for _ in ()).throw(SystemExit(143)))
    a = sys.argv[1:]
    a = [x for x in a if x != "--no-rework"]
    if a[:1] == ["recheck"] and len(a) >= 3:
        recheck(a[1], unaccepted(a[1]) if a[2:] == ["--unaccepted"] else a[2:]); sys.exit(0)
    if a[:1] != ["finish"] or len(a) != 4: print(__doc__); sys.exit(2)
    import bugdesk_ai as ai
    setup, lst, n = a[1], a[2], int(a[3])
    its = [it for it in rv.batch_items(lst) if rv.item_done(setup, it)][-n:]
    eng = ai.Engine(lambda x: rv.say(x), me=rv.UNIT)
    try: finish(eng, setup, [(it, [(d, rv.hits(d), "") for d in loops(setup, it)], None) for it in its], lst, rv.say,
                rework=None if "--no-rework" in sys.argv else lambda it, why, rej: rv.rework(eng, setup, it, why, rej))
    finally: eng.stop()
