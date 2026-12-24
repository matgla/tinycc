#!/usr/bin/env python3
"""bugdesk_sonnet.py: verify Claude Code (Sonnet) review packs locally and file them like a local review.

A Sonnet pack (fsec/sonnet55/<file>__<func>, made by review_pack.py func, run by a headless `claude -p`) holds code.md,
the card Sonnet filled in, its programs in out/, and one NAME.md per bug it found.  USER 2026-12-07: their verification
goes through Qwen3.8-Flash-Next and into the normal bug desk workflow, as the local packs do:

  1. the tool judges the pack's programs again (fsec/r1.verdicts): a hit Sonnet saw must reproduce;
  2. each NAME.md gets a loop dir of its own (rep/NAME/: its programs, their verdicts), and goes the local report's way:
     evidence (QEMU, TCC_DISABLE_PASS bisect) -> duplicate check on Qwen4-35B -> Flash-Next accepts or rejects it
     (bugdesk_verify.verify_report): new docs/bugs/<slug>.md + README line, a second-way section, or a duplicate;
     a report whose programs give no hit any more is rejected without asking;
  3. Flash-Next checks the card against the verdicts and reports (it does not write it): PACK complete | incomplete;
  4. a pack it does not accept (incomplete, a report rejected) is reworked ONCE: the Sonnet session is resumed
     (claude -p --resume) with the reasons, then 1-3 run again for the pack;
  5. cards merged into docs/review/cards, docs/review/local/<time>-son55.md, docs/review/functions, one commit on
     deliver/readonly of the shared tree; a notice for the bug desk.

    bugdesk_sonnet.py verify [PACKDIR...] [--no-rework] [--no-commit]
        default: every finished pack of fsec/sonnet55 without verified.json
"""
import glob, json, os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bugdesk_review as rv
import bugdesk_verify as bv
import bugdesk_reports as br

ROOT = rv.F + "/sonnet55"
ME = "bugdesk-sonnet"
VERIFIER, DEDUPER = rv.ai.CFG.role("verify"), rv.ai.CFG.role("dedup")   # USER 2026-12-15: all on Qwen4-35B-Q8
V = r"(hit|irexec|o0|same|missed|unclean|rejected|error)"
by_line = lambda: "Sonnet 5.5 (Claude Code), verified by qwen4-35b-q8, %s" % time.strftime("%F")
say = rv.say


STRATA = "http://127.0.0.1:%d/v1" % rv.ai.CFG.PORT_STRATA
BUDGET = 6000   # USER 2026-12-07: the verifier thinks at most 6k tokens (16k took ~3 min a question)
EFFORT = "low"  # USER 2026-12-07 (later): verification at reasoning effort low


def strata_live():
    """a Strata already serving on :8096 (strata-bench): use it as it is, start nothing"""
    import urllib.request
    try:
        rv.ai.host.tunnel()
        ids = [m["id"] for m in json.load(urllib.request.urlopen(STRATA + "/models", timeout=5))["data"]]
        return any("qwen4-35b-q8" in i or "flash-next" in i for i in ids)
    except Exception:
        return False


class Resident:
    """the Engine interface (use, chat, stop, stream) over a resident Strata: every model name is Flash-Next, and
    nothing is loaded or stopped.  USER 2026-12-07: retrigger the verification on the Strata that is up"""
    def __init__(self): self.name, self.stream = "flash-next", rv.F + "/stream/verify/stream.txt"
    def use(self, name): pass
    def stop(self): pass
    def chat(self, msgs, label):
        import urllib.request
        body = {"model": "judge", "messages": msgs, "max_tokens": 32000, "stream": True,
                "reasoning_budget_tokens": BUDGET, "reasoning_effort": EFFORT}
        req = urllib.request.Request(STRATA + "/chat/completions", json.dumps(body).encode(),
                                     {"Content-Type": "application/json"})
        ans, think, kind = [], [], None
        os.makedirs(os.path.dirname(self.stream), exist_ok=True)
        with urllib.request.urlopen(req, timeout=3600) as r, open(self.stream, "w") as st:
            st.write("\x01H" + label + "\n")
            for raw in r:
                l = raw.decode(errors="replace").strip()
                if not l.startswith("data:") or l.endswith("[DONE]"): continue
                try: dl = json.loads(l[5:])["choices"][0].get("delta") or {}
                except Exception: continue
                for k, txt, acc in (("T", dl.get("reasoning_content"), think), ("S", dl.get("content"), ans)):
                    if txt: acc.append(txt); st.write(("\x01" + k if k != kind else "") + txt); st.flush(); kind = k
        out = "".join(ans) or "".join(think)
        return re.sub(r"<think>.*?</think>", "", out, flags=re.S).strip()


def claude_bin():
    c = sorted(glob.glob(os.path.expanduser("~/.vscode/extensions/anthropic.claude-code-*/resources/native-binary/claude")))
    return shutil.which("claude") or (c[-1] if c else None)


def finished(d):
    """the Sonnet session of the pack has ended (its stream has the result record) and is not running"""
    try: return '"type":"result"' in open(d + "/session.jsonl").read()
    except OSError: return False


def func_of(d):
    """(path, function) from the pack's judge script"""
    m = re.search(r"--func (\S+?):(\w+)", open(d + "/judge").read())
    return m[1], m[2]


def judge(d):
    """the pack's programs judged again into fsec/r1.verdicts (the local loops' layout); the text"""
    os.makedirs(d + "/fsec", exist_ok=True)
    progs = sorted(glob.glob(d + "/out/*.c"))
    if not progs: open(d + "/fsec/r1.verdicts", "w").write(""); return ""
    r = subprocess.run([d + "/judge"] + progs, capture_output=True, text=True, timeout=3600)
    v = "\n".join(l for l in r.stdout.splitlines() if re.match(V + r"\s", l))
    open(d + "/fsec/r1.verdicts", "w").write(v + "\n")
    path, fn = func_of(d)
    open(d + "/functions", "w").write("%s %s\n" % (path, fn))
    return v


TOOL_MD = ("card.md", "code.md", "TASK.md", "rework.md", "paths.md", "dedup.md")


def reports_of(d):
    """Sonnet's bug reports: the pack's .md files in the report format (a Summary or Reproducer section).  2026-12-07:
    rework.md, the verifier's reasons written by this tool, was taken for a report and 'rejected' in four packs"""
    out = []
    for f in sorted(glob.glob(d + "/*.md")):
        b = os.path.basename(f)
        if b in TOOL_MD or b.startswith("report") or b.endswith(".rejected.md"): continue
        if re.search(r"^## (Summary|Reproducer)", open(f, errors="replace").read(), re.M): out.append(f)
    return out


def report_loop(d, rep, verdicts):
    """rep/NAME: a loop dir for one Sonnet report, its programs only; (loop dir, number of its programs that hit)"""
    name = os.path.basename(rep)[:-3]; ld = "%s/rep/%s" % (d, name)
    if os.path.isdir(ld): shutil.rmtree(ld)
    os.makedirs(ld + "/fsec")
    os.symlink("../../out", ld + "/out"); os.symlink("../../code.md", ld + "/code.md")
    shutil.copy(d + "/functions", ld + "/functions")
    text = open(rep).read()
    # every program of the pack the report names, with or without out/ (2026-12-07: "other hits: `stmtasn.c`, ..."
    # were left out of the loop, so the evidence lacked them and the verifier rejected the report for claiming them)
    progs = [p for p in dict.fromkeys(re.findall(r"\b([\w.-]+\.c)\b", text)) if os.path.exists(d + "/out/" + p)]
    mine = [l for l in verdicts.splitlines() if l.split()[1:2] and l.split()[1] in progs]
    open(ld + "/fsec/r1.verdicts", "w").write("\n".join(mine) + "\n")
    # the analysis the report stage would have had: Sonnet's own report stands in for the analyst's paths
    open(ld + "/paths.md", "w").write(text)
    return ld, progs, sum(1 for l in mine if re.match(r"(hit|irexec|o0)\s", l))


CARD_CHECK = """You check the review card that another model (Claude Sonnet, an agent with the code and a judge) wrote for
a function of a TinyCC fork (ARM Thumb-2 target, SSA/IR optimizer).  Below: the function's code, the card, the verdicts
of the agent's programs (judged again by the tool: hit = a real miscompile, same = no difference with the lines that
ran, o0 = tcc -O0 already differs from the hosts, real wrong code like a hit, missed = the function hardly ran,
unclean/rejected = invalid program), and the bug reports it wrote.

USER 2026-12-07: the pack is incomplete ONLY for one of these:
- no program ran the function (no same verdict with lines of it, and no hit);
- a hit or o0 that no report and no line of the card explains;
- a Checked-by line that is false: the line it cites does not test the condition (say which line and why);
- the card claims a bug or a guard that the verdicts contradict (a "hit" the judge calls same/rejected, ...).
Everything else (a condition no program tried, a Tried line that groups programs, a wrong word about a program's
verdict, a weak review that says it is weak) is NOT a reason: put it in the notes.  Do not ask for more programs.

Answer exactly, on the first line:
PACK: complete
or
PACK: incomplete: what is missing or wrong, concretely (which condition, which lines, which program), so that the agent
can mend it in one more pass.
Then at most five lines of notes.

# Code
{CODE}

# Card
{CARD}

# Verdicts
{VERDICTS}

# Reports
{REPORTS}"""


def check_card(ask, d, verdicts, filed):
    """(card text with by/report set, '' or the reason it is incomplete)"""
    card = open(d + "/card.md").read()
    _, fn = func_of(d)
    if not re.search(r"^## `%s`" % re.escape(fn), card, re.M): return None, "card: no section for %s" % fn
    if bv.SKEL in card or "**Says.**" not in card: return None, "card: left as the skeleton"
    reps = "\n\n".join("## %s\n%s" % (os.path.basename(f), open(f).read()[:4000]) for f in reports_of(d)) or "(none)"
    txt = ask(CARD_CHECK.replace("{CODE}", open(d + "/code.md").read().split("\n# the whole file ", 1)[0][:60000])
              .replace("{CARD}", card[:30000]).replace("{VERDICTS}", verdicts[:20000]).replace("{REPORTS}", reps[:30000]),
              "card " + os.path.basename(d))
    m = re.search(r"^\W*PACK\W*\s*(complete|incomplete)\b:?\s*(.*)$", txt, re.M | re.I)
    why = "incomplete: the verifier gave no PACK line" if not m else \
        "" if m[1].lower() == "complete" else "incomplete (verifier): " + (m[2].strip() or "no reason given")
    card = re.sub(r"\A# .*\n+", "", card)
    card = re.sub(r"^- by:.*$", "- by: " + by_line(), card, count=1, flags=re.M)
    card = re.sub(r"^- report:.*$", "- report: " + (", ".join(filed) or "none"), card, count=1, flags=re.M)
    return card.strip() + "\n", why


def assess(eng, d, run_new):
    """{bad, outcome, rejected, writes, new, readme, filed, card} of one pack, nothing written to the tree"""
    name = os.path.basename(d)
    a = {"bad": [], "outcome": [], "rejected": [], "writes": [], "new": [], "readme": [], "filed": [], "card": None}
    say("son55 %s: judging %d programs again" % (name, len(glob.glob(d + "/out/*.c"))))
    verdicts = judge(d)
    vs = [l.split()[0] for l in verdicts.splitlines() if l.strip()]
    if not vs: a["bad"].append("no program was judged")
    elif not any(re.search(r"\d+ of \d+ lines of \w+ ran", l) for l in verdicts.splitlines()) and "hit" not in vs and "o0" not in vs:
        a["bad"].append("no program ran a line of the target" if any(v in ("same", "missed") for v in vs)
                        else "the judge refused every program (%d)" % len(vs))
    loops, covered = [], set()
    for rep in reports_of(d):
        ld, progs, nh = report_loop(d, rep, verdicts); covered.update(progs); k = "son55/%s/%s" % (name, os.path.basename(rep))
        if not progs: a["rejected"].append((rep, "the report names no program out/X.c")); continue
        if not nh: a["rejected"].append((rep, "none of its programs (%s) is a hit or o0 when judged again" % ", ".join(progs))); continue
        say("son55 %s: evidence of %s (QEMU, about a minute)" % (name, os.path.basename(rep)))
        ev = br.evidence(ld)
        if ev is None: a["rejected"].append((rep, "no evidence: the hit did not reproduce")); continue
        named = open(ld + "/fsec/r1.verdicts").read().strip()   # the judge's line for every program the report names
        ev += "\n## The judge's verdicts of every program the report names (judged again by the tool)\n```\n%s\n```\n" % named
        open(ld + "/report.evidence.md", "w").write(ev)
        loops.append((rep, ld, ev, k))
    stray = [l.split()[1] for l in verdicts.splitlines() if re.match(r"(hit|irexec|o0)\s", l) and l.split()[1] not in covered]
    if stray:   # a known bug met is a hit without a report: the card check judges whether the card accounts for them
        verdicts += "\n\nHits with no report of the agent (a known bug the card names, or a gap): %s" % ", ".join(stray)
    # the duplicate check on Qwen4-35B (as report_loops), then Flash-Next verifies
    if loops:
        eng.use(DEDUPER); eng.stream = rv.F + "/stream/report/stream.txt"
        ask = lambda p, label: eng.chat([{"role": "user", "content": p}], label)
        for rep, ld, ev, k in loops:
            verdict, known, txt = br.dedup(ld, ev, ask, say)
            if verdict == "duplicate":
                open(ld + "/report.md", "w").write("<!-- duplicate of docs/bugs/%s: nothing to write; see dedup.md -->\n" % known)
            elif verdict == "second-way":
                sec = txt.split("## Second way", 1)
                body = "## Second way" + sec[1] if len(sec) > 1 else "## Second way\n\n" + re.sub(r"\A#.*\n", "", open(rep).read())
                open(ld + "/report.md", "w").write("<!-- append to docs/bugs/%s; see dedup.md -->\n%s" % (known, body.strip() + "\n"))
            else:
                open(ld + "/report.md", "w").write(open(rep).read())
            say("son55 %s: %s: %s%s" % (name, os.path.basename(rep), verdict, " of " + known if known else ""))
    eng.stream = rv.F + "/stream/verify/stream.txt"
    ask = lambda p, label: (eng.ask_with_fallback(VERIFIER, [{"role": "user", "content": p}], label)
                            if hasattr(eng, "ask_with_fallback") else eng.chat([{"role": "user", "content": p}], label))
    reports = []
    for rep, ld, ev, k in loops:
        try: kind, v = bv.verify_report(ask, ld)
        except Exception as e: a["bad"].append("%s: verifying the report failed: %s" % (k, e)); continue
        if v["verdict"] != "accept":
            a["outcome"].append("%s REJECTED: %s" % (k, v["why"])); a["rejected"].append((rep, v["why"])); continue
        text = open(ld + "/report.md").read()
        if kind == "duplicate":
            a["outcome"].append("%s: duplicate of %s" % (k, v["target"])); reports.append(v["target"]); continue
        if kind == "second-way":
            body = re.sub(r"\A<!--.*?-->\n", "", text, flags=re.S).strip()
            a["writes"].append((os.path.join(bv.TREE, "docs/bugs", v["target"]), "a", "\n" + body + "\n"))
            a["outcome"].append("%s: second way added to %s" % (k, v["target"])); a["filed"].append(v["target"])
            reports.append(v["target"]); continue
        twin = next((sl for sl, t in run_new + a["new"] if bv.same_bug(ask, t, text)), None)
        if twin:
            a["outcome"].append("%s: the same bug as %s (filed in this run)" % (k, twin)); reports.append(twin); continue
        a["writes"].append((os.path.join(bv.TREE, "docs/bugs", v["slug"] + ".md"), "w", text))
        a["new"].append((v["slug"] + ".md", text)); a["readme"].append(bv.readme_line(v["title"] or v["slug"], v["slug"], text))
        a["outcome"].append("%s: NEW docs/bugs/%s.md" % (k, v["slug"])); a["filed"].append(v["slug"] + ".md")
        reports.append(v["slug"] + ".md")
    for rep, why in a["rejected"]:
        if not any(rep in o for o in a["outcome"]): a["outcome"].append("%s REJECTED: %s" % (os.path.basename(rep), why))
    try:
        card, why = check_card(ask, d, verdicts, list(dict.fromkeys(reports)))
        if card: a["card"] = card
        if why: a["bad"].append(why)
    except Exception as e:
        a["bad"].append("card: %s" % e)
    return a


def rework(d, why):
    """the Sonnet session resumed once with the verifier's reasons; marks rework.md"""
    sid = next((json.loads(l).get("session_id") for l in open(d + "/session.jsonl") if '"session_id"' in l), None)
    c = claude_bin()
    if not sid or not c: raise RuntimeError("no session id or no claude binary")
    open(d + "/rework.md", "w").write(why + "\n")
    p = ("A verifier did not accept your review of this function. Its reasons:\n\n%s\n\nMend the review in %s, by the "
         "rules of %s/TASK.md: judge more programs where a condition was not tried, fix the card where it claims more "
         "than the verdicts show, and rewrite a rejected report so the reason no longer holds, or delete it if the "
         "evidence does not show a miscompile. Every hit and every o0 (tcc -O0 differs from the hosts) needs a report. End with the same short final message."
         % (why, d, d))
    say("son55 %s: rework (claude --resume %s)" % (os.path.basename(d), sid[:8]))
    with open(d + "/session.rework.jsonl", "w") as out, open(d + "/session.rework.err", "w") as err:
        subprocess.run([c, "-p", p, "--resume", sid, "--model", "claude-sonnet-5-5", "--permission-mode", "acceptEdits",
                        "--allowedTools", "Bash", "Read", "Write", "Edit", "Grep", "Glob", "--disallowedTools", "Agent",
                        "--add-dir", bv.TREE, "--output-format", "stream-json", "--verbose"],
                       cwd=d, stdin=subprocess.DEVNULL, stdout=out, stderr=err, timeout=3600)


def verify(packs, do_rework=True, commit=True):
    if os.environ.get("SON55_RESIDENT") and strata_live():   # the Strata that is up, as it is (Flash-Next)
        say("son55 verify: Flash-Next on the resident Strata (:8096), for the duplicate check too")
        eng = Resident()
    else:
        import bugdesk_ai as ai
        eng = ai.Engine(lambda x: say(x), me=ME); eng.budget = BUDGET; eng.effort = EFFORT
        say("son55 verify: %s for the duplicate check and the verification, effort %s, thinking at most %d tokens"
            % (VERIFIER, EFFORT, BUDGET))
    stamp = time.strftime("%Y%m%d-%H%M")
    rows, files, filed, warn, readme, run_new = [], set(), [], [], [], []
    gbr = bv.git("branch", "--show-current").stdout.strip()
    dirty = {l[3:] for l in bv.git("status", "--porcelain").stdout.splitlines()}
    say("son55 verify: start, %d packs" % len(packs))
    try:
        for i, d in enumerate(packs, 1):
            name = os.path.basename(d)
            say("son55 verify %d/%d %s" % (i, len(packs), name))
            a = assess(eng, d, run_new)
            if do_rework and (a["bad"] or a["rejected"]) and not os.path.exists(d + "/rework.md") \
                    and not any(x.startswith(("no program was judged",)) for x in a["bad"]):
                why = "\n".join("- " + b for b in a["bad"]) + "".join(
                    "\n- the report %s was rejected: %s" % (os.path.basename(r), w) for r, w in a["rejected"])
                try:
                    eng.stop(); rework(d, why.strip())
                    a = assess(eng, d, run_new); a["outcome"].insert(0, "reworked once")
                except Exception as e:
                    a["bad"].append("rework failed: %s" % e)
            for r, w in a["rejected"]:   # kept beside the pack, not filed
                if os.path.exists(r): open(r[:-3] + ".rejected.md", "w").write("<!-- rejected: %s -->\n%s" % (w, open(r).read()))
            for f, mode, text in a["writes"]:
                open(f, mode).write(text); files.add(os.path.relpath(f, bv.TREE))
            run_new += a["new"]; readme += a["readme"]; filed += a["filed"]
            if a["card"]:
                files.add(bv.merge_card(func_of(d)[0], a["card"])); a["outcome"].append("card merged")
            warn += ["%s: report rejected" % name for _ in a["rejected"]]
            if a["bad"]: warn.append("%s: INCOMPLETE (%s)" % (name, "; ".join(a["bad"])))
            nh = len(re.findall(r"^(?:hit|irexec|o0)\s", open(d + "/fsec/r1.verdicts").read(), re.M))
            rows.append("| %s | %d | %s | %s |" % (name, nh, "; ".join(a["outcome"]) or "-", "; ".join(a["bad"]) or "complete"))
            json.dump({"time": time.strftime("%F %T"), "outcome": a["outcome"], "bad": a["bad"], "filed": a["filed"]},
                      open(d + "/verified.json", "w"), indent=1)
            say("son55 verify %d/%d %s: %s" % (i, len(packs), name, "INCOMPLETE" if a["bad"] else "complete"))
    finally:
        eng.stop()
    if readme:
        bv.add_readme(readme); files.add("docs/bugs/README.md")
    os.makedirs(os.path.join(bv.TREE, "docs/review/local"), exist_ok=True)
    rp = "docs/review/local/%s-son55.md" % stamp
    open(os.path.join(bv.TREE, rp), "w").write(
        "# Sonnet review %s\n\n%d packs reviewed by Sonnet 5.5 (Claude Code); programs judged again, reports and cards "
        "verified by qwen4-35b-q8 (duplicate check on qwen4-35b-q8).\n\n| pack | hits | outcome | state |\n"
        "|---|---|---|---|\n%s\n\n%s\n" % (time.strftime("%F %T"), len(packs), "\n".join(rows),
        ("## Incomplete or rejected\n\n" + "\n".join("- " + w for w in warn)) if warn else "Every pack is complete."))
    files.add(rp)
    subprocess.run([sys.executable, bv.TREE + "/scripts/review_list.py"], cwd=bv.TREE, capture_output=True)
    files.add("docs/review/functions")
    clash = sorted(f for f in files if any(x == f or x.startswith(f.rstrip("/") + "/") for x in dirty))
    msg = "Sonnet review %s: %d packs, %d reports filed%s" % (stamp, len(packs), len(filed),
                                                             ", %d incomplete/rejected" % len(warn) if warn else "")
    if not commit: warn.append("not committed (--no-commit)")
    elif gbr != bv.BRANCH: warn.append("not committed: the shared tree is on %s, not %s" % (gbr, bv.BRANCH))
    elif clash: warn.append("not committed: uncommitted changes of someone else in %s" % ", ".join(clash))
    else:
        bv.git("add", "--", *sorted(files))
        body = "review: %s\n\nPacks of fsec/sonnet55; cards, reports and the run's report %s.\nFiled: %s\n\n%s" % (
            msg, rp, ", ".join(filed) or "none", "Reviewed-by: claude-sonnet-5-5 (Claude Code)\nVerified-by: qwen4-35b-q8 (local, 6k thinking)")
        r = bv.git("commit", "-q", "-m", body, "--", *sorted(files))
        if r.returncode: warn.append("commit failed: " + (r.stderr or r.stdout).strip()[-300:])
        else: msg += " (commit %s)" % bv.git("rev-parse", "--short", "HEAD").stdout.strip()
    say("son55 verify: " + msg)
    for w in warn: say("son55 verify: " + w)
    bv.notify("warn" if warn else "ok", msg + ("; " + "; ".join(warn) if warn else ""), os.path.join(bv.TREE, rp))
    return msg, warn


if __name__ == "__main__":
    import signal   # 2026-12-07: systemctl stop sent SIGTERM, finally never ran and the llama-server kept the card
    signal.signal(signal.SIGTERM, lambda *x: (_ for _ in ()).throw(SystemExit(143)))
    a = sys.argv[1:]
    if a[:1] != ["verify"]: print(__doc__); sys.exit(2)
    flags = {x for x in a[1:] if x.startswith("--")}
    packs = [os.path.abspath(x.rstrip("/")) for x in a[1:] if not x.startswith("--")] or \
        sorted(d for d in glob.glob(ROOT + "/*__*") if os.path.isdir(d) and finished(d) and not os.path.exists(d + "/verified.json"))
    packs = [d for d in packs if finished(d)]
    if not packs: say("son55 verify: no finished pack to verify"); sys.exit(0)
    verify(packs, "--no-rework" not in flags, "--no-commit" not in flags)
