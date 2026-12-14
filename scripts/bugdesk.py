#!/usr/bin/env python3
"""bugdesk.py [--once] [--old] [--all] [--runner]: the bug desk: monitor, bug fixer, AI chat, local reviews (was bugfix.py, before that ~/.cache/tinycc-review/trial.py).

Monitor (default): live table of the review trials, the bench fix runs and batches, the local review trial, the
llama-server.  Keys: b = bugfix mode, c = AI chat, h = help (F1 in the chat), q = quit (the runs go on).

AI chat (USER 2026-12-06, scripts/bugdesk_ai.py): plan mode (talk, analyse, plan; /report LOOP makes a docs/bugs report
for a loop with hits, /gaps LOOP the tooling gaps of reports) and implement mode (an opencode agent carries out the last
plan in a new tinycc worktree on a branch ai/<time>), each with its own model (/model plan|impl NAME).  Tab switches
the mode, Enter sends, Esc leaves; PgUp/PgDn scroll the talk.  A path, a docs/bugs slug or a loop name attaches it.

Bugfix mode (USER 2026-12-05): every open docs/bugs report with its size, severity and what the unattended pipeline
(~/repos/llm_runner/bench/tinycc_agent/batch.py) would do with it.  Pick reports, Enter puts them in the queue
(~/bench-work/tinycc-agent/bugfix-queue.json); the queue runner (systemd unit bugdesk-queue, `bugdesk.py --runner`)
starts `batch.py go --reports ...` for the first item once no batch runs and the GPU card is free, then the next.
Each batch: tasks from the reports, fixes (S on Qwen4, M/L on Flash-Next), grade, merge, judge, approval by
Flash-Next, one refix of a rejection, deliver to the shared tinycc tree (a rejected fix is noted in its report).
"""
import json, os, re, shutil, sys, time, glob, subprocess
B = os.path.expanduser("~/.cache/tinycc-review"); V = ("hit", "irexec", "o0", "same", "missed", "unclean", "rejected", "error")
FN = ("setif_window_fuse", "dce_unreachable", "umaal_try")
ALL = "--all" in sys.argv
OLD = "--old" in sys.argv   # without it only round 2 (Qwen4 IQ4_XS / Q8 vs Qwen3.8-Flash-Next) is shown
RUNS = [("GLM-5.3-Flash", "glm", "")] + [("Kimi K2.8", "kimi", ""), ("Kimi K2.7 Code", "kimi27", ""), ("K2.8 low", "kimi28lo", ""), ("K2.8 high", "kimi28hi", ""), ("Codex 5.6-luna", "codexluna", ""), ("MiniMax-M4", "mcode", ""), ("M4 high x10", "m4b", ""), ("M4 high", "m4c", ""), ("M4 low", "mcodelow", ""), ("M3.1-Flash", "mflash", "")] + [("Qwen3.8-27B", "local", "qwen-"), ("Gemma 26B-A4B", "local", "gemma-"), ("Inkling2 SQ-20", "local", "inkling-"), ("GLM-5.4 low", "glm54", ""), ("GLM-5.4 batch", "glm5b", ""), ("MiniCPM5-15B Q8", "local", "minicpm-"), ("Qwen4 IQ4_XS", "local", "q4-iq4_xs-"), ("Qwen4 Q8", "local", "q4-q8-")]
RUNS += [("K3.1 Pro", "kimi31", ""), ("Qwen3.8-Next", "local", "q38n-")]
RUNS += [("Sonnet 5.5", "son55", "")]
RUNS += [("Haiku 5.5", "hai55", "")]
# default view: the review runs of now (GLM batch, MiniMax M4 high, Kimi) and the local Qwen comparison
if not OLD: RUNS = [r for r in RUNS if r[2].startswith(("q4-", "q38n-")) or r[1] in ("glm5b", "m4c", "son55", "hai55")]
ROWS = 5      # USER 2026-12-04: reviews and fixes window height; more rows scroll through it
GONE = 300    # a finished row (and a delivered batch) disappears this many seconds after it ended
C = dict(g="\033[32m", r="\033[31m", y="\033[33m", d="\033[2m", b="\033[1m", x="\033[0m") if sys.stdout.isatty() else dict.fromkeys("grydbx", "")
def sep(title, W=150):
    return C["d"] + "── " + title + " " + "─" * max(3, W - len(title) - 4) + C["x"]


def hm(n): return "%.1fM" % (n / 1e6) if n >= 1e6 else "%.0fk" % (n / 1e3) if n >= 1000 else str(n)
def times(d):
    r = {}
    try: L = open("%s/%s/run.log" % (B, d)).read().split("\n")
    except OSError: return r
    rc = ""
    for l in L:
        m = re.match(r"(start|end) (\S+) (\d\d:\d\d:\d\d)", l)
        if l.startswith("rc "): rc = l[3:]
        if m and m[1] == "start": r[m[2]] = {}   # a rerun under the same name drops the old run's end
        if m: r.setdefault(m[2], {})[m[1]] = m[3]; m[1] == "end" and r[m[2]].update(rc=rc)
    return r
_PROCS = {"t": 0, "v": []}
def procs():
    """cmdlines of all processes, read once per refresh"""
    if time.time() - _PROCS["t"] > 2:
        v = []
        for c in glob.glob("/proc/[0-9]*/cmdline"):
            try: v.append(open(c, "rb").read().replace(b"\0", b" ").decode(errors="replace"))
            except OSError: pass
        _PROCS.update(t=time.time(), v=v)
    return _PROCS["v"]
EFF = r"\b(minimal|low|medium|high|xhigh|max)\b"
def effort(d, n, run, card):
    """USER 2026-12-04: the reasoning level of a run: the live command line, else the card's by: line"""
    if run:
        for c in procs():
            if "llama-server" in c and d == "local":
                m = re.search(r"--reasoning-effort (\w+)", c)
                if m: return m[1]
            if n in c and ("#" in c or "--effort" in c):
                m = re.search(r"[\w.-]#" + EFF + "|--effort " + EFF, c)
                if m: return m[1] or m[2]
    try: by = re.search(r"^- by:(.*)$", open(card, errors="replace").read(), re.M)
    except OSError: by = None
    m = by and re.search(r"\(" + EFF, by[1])
    if m: return m[1]
    try: rs = open("%s/%s/run1" % (B, d), errors="replace").read()   # the sandbox's default
    except OSError: return "-"
    m = re.search(r"[\w.-]#" + EFF + "|--effort " + EFF, rs)
    return (m[1] or m[2]) if m else "-"
def secs(s): h, m, x = map(int, s.split(":")); return h * 3600 + m * 60 + x
memo = {}
def scan(f, kimi):
    """tokens, verdicts and the last events of one run; read again only when the file grew"""
    try: key = os.path.getsize(f)
    except OSError: return None
    if not kimi and f in memo and memo[f][0] == key: return memo[f][1]
    s = dict(steps=0, fresh=0, cache=0, out=0, ctx=0, v={}, ev=[], think=0, st0=None, tool_ms=0, cx=[])
    for l in open(f, errors="replace"):
        for m in re.finditer(r'(?:"|\\+n)(%s) +([\w.-]+\.c)' % "|".join(V), l): s["v"][m[2]] = m[1]
        try: d = json.loads(l)
        except ValueError: continue
        if kimi:
            t = ""
            if d.get("role") == "assistant":
                s["steps"] += 1
                if d.get("content"): s["ev"].append((t, "says", d["content"] if isinstance(d["content"], str) else str(d["content"])))
                for c in d.get("tool_calls") or []: s["ev"].append((t, "does", c["function"]["name"] + " " + c["function"]["arguments"]))
            continue
        if d.get("type") in ("thread.started", "turn.started", "turn.completed", "item.started", "item.completed", "turn.failed"):  # codex exec --json
            t = ""; i = d.get("item") or {}
            if d["type"] == "turn.completed":
                u = d.get("usage") or {}; c = u.get("cached_input_tokens", 0); s["cache"] += c; s["fresh"] += u.get("input_tokens", 0) - c; s["out"] += u.get("output_tokens", 0)
            elif d["type"] == "item.completed" and i.get("type") == "agent_message": s["ev"].append((t, "says", i.get("text") or ""))
            elif d["type"] == "item.completed" and i.get("type") == "command_execution":
                s["steps"] += 1; s["ev"].append((t, "does", i.get("command") or ""))
                m = re.search(r"\b(%s) +[\w.-]+\.c .*" % "|".join(V), i.get("aggregated_output") or "")
                if m: s["ev"].append((t, "judge", m[0]))
            continue
        if "schemaVersion" in d:  # mcode
            t = time.strftime("%T", time.localtime(d.get("timestampMs", 0) / 1000)); i = d.get("item") or {}
            if d["type"] == "turn.completed":
                u = d.get("usage") or {}; s["fresh"] += u.get("inputTokens", 0); s["cache"] += u.get("cacheReadTokens", 0); s["out"] += u.get("outputTokens", 0)
            elif d["type"] == "item.completed" and i.get("type") == "agent_message": s["ev"].append((t, "says", i.get("content") or ""))
            elif d["type"] == "item.completed" and i.get("type") == "tool_call":
                c = i["toolCall"]; s["steps"] += 1; q = c.get("input") or {}
                s["ev"].append((t, "does", (q.get("description") or "") + " " + str(q.get("code") or q.get("command") or q)))
                o = json.dumps(c.get("output"), ensure_ascii=False); m = re.search(r"\\b(%s) +[\w.-]+\.c .*" % "|".join(V), o)
                if m: s["ev"].append((t, "judge", m[0]))
            continue
        if "session_id" in d:   # claude -p --output-format stream-json (Claude Code headless sessions)
            ts = d.get("timestamp") or ""
            try: t = time.strftime("%T", time.localtime(time.mktime(time.strptime(ts[:19], "%Y-%m-%dT%H:%M:%S")) - time.timezone))
            except ValueError: t = ""
            m = d.get("message") or {}
            if d.get("type") == "assistant":
                u = m.get("usage") or {}
                if m.get("id") not in s.setdefault("mids", set()):   # one message comes as one record per content block
                    s["mids"].add(m.get("id")); s["steps"] += 1
                    s["fresh"] += u.get("input_tokens", 0) + u.get("cache_creation_input_tokens", 0); s["cache"] += u.get("cache_read_input_tokens", 0)
                    s["out"] += u.get("output_tokens", 0); s["ctx"] = u.get("input_tokens", 0) + u.get("cache_creation_input_tokens", 0) + u.get("cache_read_input_tokens", 0); s["cx"].append(s["ctx"])
                for c in m.get("content") or []:
                    if c.get("type") == "text": s["ev"].append((t, "says", c.get("text", "")))
                    elif c.get("type") == "thinking" and c.get("thinking"): s["ev"].append((t, "thinks", c["thinking"][-400:]))
                    elif c.get("type") == "tool_use":
                        i = c.get("input") or {}; s["ev"].append((t, "does", c.get("name", "") + " " + str(i.get("command") or i.get("file_path") or i.get("pattern") or i)))
            elif d.get("type") == "user":
                for c in m.get("content") if isinstance(m.get("content"), list) else []:
                    o = (c.get("content") or "") if isinstance(c, dict) else ""
                    o = o if isinstance(o, str) else " ".join(x.get("text", "") for x in o if isinstance(x, dict))
                    if re.search(r"^(%s) +[\w.-]+\.c" % "|".join(V), o, re.M): s["ev"].append((t, "judge", o))
            continue
        p = d.get("part") or {}; t = time.strftime("%T", time.localtime(d.get("timestamp", 0) / 1000)); k = d.get("type")
        if k == "step_start":
            s["st0"] = d.get("timestamp"); s["tool_ms"] = 0
        elif k == "step_finish":
            u = p["tokens"]; s["steps"] += 1; s["fresh"] += u["input"]; s["cache"] += u["cache"]["read"]; s["out"] += u["output"] + u["reasoning"]
            s["ctx"] = u["input"] + u["cache"]["read"]; s["think"] += u["reasoning"]; s["cx"].append(s["ctx"])
            if s["st0"] and d.get("timestamp"):
                step = (d["timestamp"] - s["st0"]) / 1000; model = step - s["tool_ms"] / 1000
                s["ev"].append((t, "thinks", "step %d: generated %d tok (thinking + answer%s), step %.1f s, tools %.1f s, context %s" % (
                    s["steps"], u["reasoning"] + u["output"], ", %d of it thinking" % u["reasoning"] if u["reasoning"] else "", step, s["tool_ms"] / 1000, hm(s["ctx"]))))
        elif k == "text": s["ev"].append((t, "says", p.get("text", "")))
        elif k == "reasoning" and p.get("text"): s["ev"].append((t, "thinks", p["text"][-400:]))
        elif k == "tool_use":
            q = p.get("state") or {}; i = q.get("input") or {}; tm = q.get("time") or {}
            ms = (tm.get("end") or 0) - (tm.get("start") or 0) if tm.get("end") else 0; s["tool_ms"] += max(0, ms)
            s["ev"].append((t, "does", "[%5.1f s] " % (ms / 1000) + p.get("tool", "") + " " + str(i.get("command") or i.get("filePath") or i.get("path") or i)))
            o = str(q.get("output") or "")
            if re.search(r"^(%s) +[\w.-]+\.c" % "|".join(V), o, re.M): s["ev"].append((t, "judge", o))
    if kimi:
        for w in glob.glob("%s/%s/home/sessions/wd_%s_*/*/agents/main/wire.jsonl" % (B, kimi, os.path.basename(f)[:-6])):
            u = [json.loads(l).get("usage") or {} for l in open(w) if '"usage.record"' in l or '"type":"usage' in l]
            if len(u) < 2: continue
            s["fresh"] = sum(x.get("inputOther", 0) for x in u); s["cache"] = sum(x.get("inputCacheRead", 0) for x in u); s["out"] = sum(x.get("output", 0) for x in u)
            s["ctx"] = u[-1].get("inputOther", 0) + u[-1].get("inputCacheRead", 0); s["cx"] = [x.get("inputOther", 0) + x.get("inputCacheRead", 0) for x in u]; s["cr"] = [x.get("inputCacheRead", 0) for x in u]
    memo[f] = (key, s); return s
def context_cuts(reqs, floor=20000, keep=0.6):
    """reqs: [(context, cached)] per request, in order. Opencode runs agents side by side (a subagent's requests
    interleave with the main session's), so the requests are split into streams first: a request continues the
    stream whose last context its cached prefix covers (cache hit), else the closest stream below it that it did
    not fall under `keep` of. A request no stream takes starts a new one; it was a cut (compaction / pruning) of the
    stream active just before it that was past `floor` and never goes on. -> [(index, cut from)]"""
    last, used, owner, pend = [], [], [], []
    for i, (c, hit) in enumerate(reqs):
        s = None
        if hit:
            p = [k for k in range(len(last)) if last[k] <= hit + 512]
            if p: s = max(p, key=lambda k: last[k])
        if s is None:
            fit = [k for k in range(len(last)) if c >= keep * last[k]]
            below = [k for k in fit if last[k] <= c]
            s = max(below, key=lambda k: last[k]) if below else min(fit, key=lambda k: last[k]) if fit else None
        if s is None:
            live = [k for k in range(len(last)) if last[k] > floor and used[k] >= i - 4]   # streams active just now
            if live: pend.append((i, live))
            last.append(c); used.append(i); s = len(last) - 1
        last[s], used[s] = c, i; owner.append(s)
    cuts = []
    for i, live in pend:   # a cut: one of the streams active then never goes on (the new stream took its place)
        dead = [last[k] for k in live if used[k] < i]
        if dead: cuts.append((i, max(dead)))
    return cuts
def ctxcol(s, run, local):
    """USER 2026-12-04: context column: the current context (running) or the largest (finished), the share of the local
    engine's window, and xN compactions (context_cuts: a stream past 20k ended with a fall below 60 %: the history was cut)"""
    cx = s.get("cx") or []
    if not cx: return "%-15s" % "-"
    n = len(context_cuts(list(zip(cx, s.get("cr") or [0] * len(cx)))))
    cur = cx[-1] if run else max(cx); lim = ctx_limit() if run and local else 0
    pc = "%3.0f%%" % (100 * cur / lim) if lim else ""
    c = (C["r"] if cur > 0.8 * lim else C["y"] if cur > 0.6 * lim else "") if lim else ""
    t = "%5s %4s" % (hm(cur), pc); k = " x%d" % n if n else ""
    return c + t + (C["x"] if c else "") + (C["y"] + k + C["x"] if n else "") + " " * (15 - len(t) - len(k))
def gpu():
    r = []
    for c in glob.glob("/sys/class/drm/card*/device/mem_info_vram_used"):
        d = os.path.dirname(c); g = lambda n: int(open(d + "/" + n).read())
        r.append("GPU %d%%  VRAM %.1f/%.1f GB" % (g("gpu_busy_percent"), g("mem_info_vram_used") / 1e9, g("mem_info_vram_total") / 1e9))
    m = dict(re.findall(r"(\w+): +(\d+)", open("/proc/meminfo").read()))
    return "   ".join(r) + "   RAM free %.0f GB   load %s" % (int(m["MemAvailable"]) / 1e6, open("/proc/loadavg").read().split()[0])
def unit_active(u):
    return subprocess.run(["systemctl", "--user", "is-active", "--quiet", u]).returncode == 0


FSEC = B + "/fsec"; FSEC_MODELS = (("bolt", "Nemotron Bolt"), ("super", "Nemotron Super"), ("muse", "Muse Glimmer"),
                                    ("exp2", "exp2 Bolt>FlashN"), ("next35", "exp3 Next>35B"),
                                    ("bolt35", "exp3 Bolt>35B"), ("next35-l2", "exp3 Next>35B L2"),
                                    ("bolt35-l2", "exp3 Bolt>35B L2"))
def fsec_live():
    """decode progress of the trial's llama-server on :8199 (only when it is ours)"""
    try:
        import urllib.request
        sl = json.load(urllib.request.urlopen("http://127.0.0.1:8199/slots", timeout=0.5))
    except Exception: return ""
    for s in sl if isinstance(sl, list) else []:
        if s.get("is_processing"):
            nt = s.get("next_token"); nt = nt[0] if isinstance(nt, list) and nt else nt if isinstance(nt, dict) else {}
            if not nt.get("n_decoded") and s.get("n_prompt_tokens"):
                return "prefill %s/%s tok" % (hm(s.get("n_prompt_tokens_processed") or 0), hm(s["n_prompt_tokens"]))
            return "decoding %s tok" % nt.get("n_decoded", "?")
    return "idle"
_SLOT = {"t": 0, "v": None}


def fsec_slot():
    """USER 2026-12-07: the request the review's llama-server (:8199) works on: {prompt, done (prompt tokens read),
    decoded, ctx}, None when idle or not up; read at most every 2 s"""
    if time.time() - _SLOT["t"] < 2: return _SLOT["v"]
    v = None
    try:
        import urllib.request
        for sl in json.load(urllib.request.urlopen("http://127.0.0.1:8199/slots", timeout=0.5)) or []:
            if sl.get("is_processing"):
                nt = sl.get("next_token"); nt = nt[0] if isinstance(nt, list) and nt else nt if isinstance(nt, dict) else {}
                v = dict(prompt=sl.get("n_prompt_tokens") or 0, done=sl.get("n_prompt_tokens_processed") or 0,
                         decoded=nt.get("n_decoded") or 0, ctx=sl.get("n_ctx") or 0)
    except Exception: pass
    _SLOT.update(t=time.time(), v=v); return v


# unit -> its stage log in fsec/: the experiments of 2026-12-05 and the review tool made of them
FSEC_UNITS = {**{"fsec-" + u: u + ".log" for u in ("nemo", "exp2", "exp2r3", "exp3", "exp4", "exp5", "exp6", "exp7", "exp8",
                                                     "exp9", "report", "tooling")}, "bugdesk-review": "bugdesk-review.log",
              "bugdesk-review-grp": "grp-review.log"}


def fsec_active():
    """the active review units: the known ones and any other fsec-* / bugdesk-review* (2026-12-06: a group review in
    bugdesk-review-grp showed as "nothing active"); unit -> log path or None"""
    out = subprocess.run(["systemctl", "--user", "list-units", "--type=service", "--state=active", "--plain",
                          "--no-legend", "fsec-*", "bugdesk-review*"], capture_output=True, text=True).stdout
    act = {}
    for l in out.splitlines():
        u = l.split()[0].removesuffix(".service") if l.split() else ""
        if not u or u.endswith("-llama"): continue
        lg = FSEC_UNITS.get(u) or (u.removeprefix("fsec-") + ".log")
        act[u] = FSEC + "/" + lg if os.path.exists(FSEC + "/" + lg) else None
    return act


def fsec_loops(maxage=43200):
    """the loop dirs of the local review experiments, by last activity, oldest first: fsec/<variant>/<task> with a code.md (a task dir
    fsec/<task> has its code.md one level up, so it is not one)"""
    now, out = time.time(), []
    for cm in glob.glob(FSEC + "/*/*/code.md"):
        d = os.path.dirname(cm)
        # a pack (review_pack.py, bugdesk_review.py tasks/, packs/) has card.md; a loop dir only gets code.md, functions, judge
        if d.split("/")[-2] in ("tasks", "packs") or os.path.exists(d + "/card.md"): continue
        # last activity: created, or its stage-3 report being written
        t = max(os.path.getmtime(f) for f in (cm, d + "/report.evidence.md", d + "/report.md") if os.path.exists(f))
        if now - t < maxage: out.append((t, d))
    return [d for _, d in sorted(out)]


def loop_state(d, act):
    """one review loop fsec/<setup>/<task>: st (its state), col, done, early (no coder log yet), v (verdict counts),
    e (minutes), tok (per-round tokens), rep (report / evidence links)"""
    variant = d.split("/")[-2]; lg = d + ".log"
    R = open(lg, errors="replace").read().split("\n") if os.path.exists(lg) else []
    if os.path.exists(d + ".r3.log"): R += open(d + ".r3.log", errors="replace").read().split("\n")   # exp2 round 3
    t0 = os.path.getmtime(d + "/code.md") if os.path.exists(d + "/code.md") else time.time()
    rep = ""
    if os.path.exists(d + "/report.md"): rep = "  " + C["g"] + link(d + "/report.md", "report.md %dB" % os.path.getsize(d + "/report.md")) + C["x"]
    elif os.path.exists(d + "/report.evidence.md"): rep = "  " + C["d"] + link(d + "/report.evidence.md", "evidence") + C["x"]
    x = dict(done=False, early=True, v={k: 0 for k in V}, e=(time.time() - t0) / 60, tok="", rep=rep)
    # 2026-12-06: a loop of a stopped run kept "analyst writes the paths" and a growing clock; with no review unit
    # active nothing writes it, so it is stopped
    if not R and variant not in ("bolt", "super", "muse") and not os.path.exists(d + "/paths.md"):
        return dict(x, st="stopped before the paths" if not act else "analyst writes the paths", col=C["r"] if not act else C["y"])
    if not R:
        return dict(x, st="paths ready, stopped before the coder" if not act else "paths ready, coder queued", col=C["r"] if not act else C["d"])
    rounds = [l for l in R if re.match(r"r\d+: \d+ s", l)]
    v = {k: sum(1 for l in R if l.startswith(k + " ") or l.startswith(k + "\t")) for k in V}
    last = next((l for l in reversed(R) if l.strip()), "")
    jm = re.match(r"judge r(\d+):", last)
    done = bool(jm and int(jm.group(1)) >= 2)
    if done: st = "done"
    elif not act: st = "stopped in r%d" % (len(rounds) + 1)
    elif last.startswith("# the coder wrote no program: the loop starts again"):
        st = "restarted"
    elif last.startswith("# the coder wrote no program twice"):
        st = "no programs"
    elif re.match(r"round \d+: 0 programs", last):   # 2026-12-07: the coder wrote nothing and stopped; not judging
        st = "r%d: no programs" % (len(rounds) or 1)
    elif re.match(r"round \d+: no programs, asking again", last):
        st = "r%d asked again" % (len(rounds) or 1)
    elif re.match(r"round \d+: \d+ programs", last):
        st = "judging r%d %.0fs" % (len(rounds), time.time() - os.path.getmtime(lg))   # nothing is written while the judge runs
    elif not rounds: st = "r1 thinking"
    else: st = "r%d thinking" % (len(rounds) + 1)
    stopped = done or st.endswith("no programs") or st.startswith("stopped")   # the clock stops with the loop
    e = ((os.path.getmtime(lg) if stopped else time.time()) - t0) / 60
    tok = "  ".join("%s %ss out %s %st/s" % (m[0], m[1], hm(int(m[3])), m[4])
                    for m in (mm.groups() for mm in (re.match(r"(r\d+): (\d+) s, prompt (\d+) out (\d+) \((\d+) tok/s\), finish (\w+)", l) for l in rounds) if mm))
    col = C["g"] if done else C["r"] if st.endswith("no programs") else C["y"]
    rs = [mm for mm in (re.match(r"r\d+: (\d+) s, prompt (\d+) out (\d+)", l) for l in rounds) if mm]
    sums = dict(rounds=len(rs), secs=sum(int(m[1]) for m in rs), prompt=sum(int(m[2]) for m in rs),
                out=sum(int(m[3]) for m in rs), last_prompt=int(rs[-1][2]) if rs else 0)
    return dict(x, early=False, st=st, col=col, done=done, v=v, e=e, tok=tok, sums=sums)


_TS = re.compile(r"(\d\d:\d\d:\d\d) ")


def lr_run(L, act, log):
    """USER 2026-12-07: the last run of a bugdesk_review.py log (from its "pack 1/N" line): setup, batch, its packs
    with their state, the verify phase.  None when the log has no run."""
    s = max((i for i, l in enumerate(L) if re.match(r"\d\d:\d\d:\d\d pack 1/\d+: ", l)), default=None)
    if s is None: return None
    b = s
    for i in range(s - 1, max(-1, s - 60), -1):   # the batch lines just before: setup, how much of the batch is left
        if re.match(r"\d\d:\d\d:\d\d (batch \S+:? |skipped|review )", L[i]) or L[i].startswith("  "): b = i
        elif re.match(r"\d\d:\d\d:\d\d ", L[i]): break
    R = L[b:]
    run = dict(log=log, act=act, setup="?", batch="", left=None, total=None, packs=[], vstart=None, done=False,
               t0=_TS.match(L[s])[1], tend=_TS.match(R[-1])[1] if _TS.match(R[-1]) else None)
    summ = {}
    for l in R:
        m = re.search(r"batch (\S+): (\d+) of (\d+) packs left with ([\w.-]+)", l)
        if m: run.update(batch=m[1], left=int(m[2]), total=int(m[3]), setup=m[4])
        m = re.search(r"batch (\S+) with ([\w.-]+): \d+ packs", l)
        if m: run.update(batch=m[1], setup=m[2])
        m = re.match(r"\s+(\d+)\. (group \S+|\S+)\s+(\S+)\s+\d+ fn", l)
        if m: summ[int(m[1])] = m[2] if m[2].startswith("group ") else m[3] + ":" + m[2]
        m = re.search(r" review \S+ with ([\w.-]+)$", l)
        if m and run["setup"] == "?": run["setup"] = m[1]
    n = int(re.search(r"pack 1/(\d+)", L[s])[1])
    for i in range(1, n + 1):
        lab = summ.get(i, "?")
        run["packs"].append(dict(i=i, label=lab, t0=None, t1=None, hits=0, ver=[], rework=False))
    for l in R:
        t = _TS.match(l); t = t[1] if t else None
        m = re.search(r" pack (\d+)/\d+: (.*)$", l)
        if m and int(m[1]) <= n:
            p = run["packs"][int(m[1]) - 1]; p.update(label=m[2], t0=t)
            if int(m[1]) > 1 and not run["packs"][int(m[1]) - 2]["t1"]: run["packs"][int(m[1]) - 2]["t1"] = t
        if " verify: start" in l:
            run["vstart"] = t
            for p in run["packs"]:
                if p["t0"] and not p["t1"]: p["t1"] = t
        m = re.search(r" verify (\d+)/\d+ \S+: (.*)$", l)
        if m and int(m[1]) <= n: run["packs"][int(m[1]) - 1]["ver"].append((t, m[2]))
        if re.search(r" all done$", l): run["done"] = True
    for p in run["packs"]:
        lab = p["label"]
        p["name"] = "grp_" + lab.split(" ", 1)[1] if lab.startswith("group ") else \
            os.path.splitext(os.path.basename(lab.split(":")[0]))[0].replace("-", "_") + "__" + lab.split(":")[-1]
        for l in R:
            m = re.search(r" [\w.-]+/%s: (\d+) hits?$" % re.escape(p["name"]), l)
            if m: p["hits"] += int(m[1])
            if re.search(r" rework %s: " % re.escape(p["name"]), l): p["rework"] = True
        p["loops"] = [d for d in ("%s/%s/%s" % (FSEC, run["setup"], p["name"]), "%s/%s-l2/%s" % (FSEC, run["setup"], p["name"]))
                      if os.path.isdir(d)]
        p["state"], p["col"], p["note"] = lr_state(run, p)
    return run


def lr_state(run, p):
    """(short state, colour, what it does now) of one pack of a local review run"""
    if p["ver"]:
        last = p["ver"][-1][1]
        if last.startswith("complete"): return "verified", C["g"], "verified: complete"
        if last.startswith("INCOMPLETE"): return "incompl.", C["r"], "verified: INCOMPLETE"
        if last.startswith("rework"):
            cur = [d for d in p["loops"] if os.path.exists(d + ".log")]
            live = max(cur, key=lambda d: os.path.getmtime(d + ".log")) if cur else None
            st = loop_state(live, run["act"])["st"] if live and run["act"] and not run["done"] else ""
            return ("rework", C["y"], "rework: " + last[len("rework"):].strip(" ()")[:80] + ("  [%s: %s]" % (live.split("/fsec/")[-1].split("/")[0], st) if st else ""))
        if not run["act"] and not run["done"]: return "stopped", C["r"], "stopped while verifying"
        return "verify", C["y"], "verifier: " + last
    if run["vstart"]: return ("waits", C["d"], "waits for the verifier") if run["act"] and not run["done"] else ("unverif.", C["r"], "not verified")
    if not p["t0"]: return ("queued", C["d"], "queued") if run["act"] and not run["done"] else ("skipped", C["r"], "never started")
    if p["t1"]: return "reviewed", C["g"], "reviewed, waits for the verify step"
    # the pack under review: its newest loop
    cur = [d for d in p["loops"] if os.path.exists(d + "/code.md")]
    if not cur: return ("review", C["y"], "making the pack") if run["act"] else ("stopped", C["r"], "stopped")
    live = max(cur, key=lambda d: max(os.path.getmtime(f) for f in (d + "/code.md", d + ".log", d + "/paths.md") if os.path.exists(f)))
    x = loop_state(live, run["act"])
    if not run["act"]: return "stopped", C["r"], "%s: %s" % (live.split("/fsec/")[-1].split("/")[0], x["st"])
    return "review", C["y"], "%s: %s" % (live.split("/fsec/")[-1].split("/")[0], x["st"])


def lr_secs(a, b=None):
    """seconds from log time a to b (now when None), over midnight too"""
    if not a: return 0
    return ((secs(b) if b else secs(time.strftime("%T"))) - secs(a)) % 86400


def lr_progress(run, W):
    n = len(run["packs"]); rv = sum(1 for p in run["packs"] if p["t1"] or p["ver"])
    vd = sum(1 for p in run["packs"] if p["ver"] and p["ver"][-1][1].startswith(("complete", "INCOMPLETE")))
    bar = lambda k: C["g"] + "■" * k + C["x"] + C["d"] + "□" * (n - k) + C["x"]
    end = run["tend"] if run["done"] or not run["act"] else None
    el = lr_secs(run["t0"], end) / 60
    hits = sum(p["hits"] for p in run["packs"]); inc = sum(1 for p in run["packs"] if p["state"] == "incompl.")
    left = " (%d/%d left)" % (run["left"], run["total"]) if run["left"] is not None else ""
    return ("run     %s %s %s%s   reviewed %s %d/%d   verified %s %d/%d   %shits %d%s%s" % (
        "took" if end else "running", "%dh%02dm" % (el // 60, el % 60) if el >= 60 else "%.0f min" % el,
        run["setup"] + " " + (run["batch"] or "(command line)"), left, bar(rv), rv, n, bar(vd), vd, n,
        C["r"] + C["b"] if hits else "", hits, C["x"], ("   " + C["r"] + "incomplete %d" % inc + C["x"]) if inc else ""))


def son55_verify_rows(W=150):
    """USER 2026-12-07: the verification of the Claude Code (Sonnet) packs (bugdesk_sonnet.py, unit bugdesk-sonnet):
    queued / pack N of M and its step / done, from fsec/bugdesk-sonnet.log"""
    lg = FSEC + "/bugdesk-sonnet.log"
    if not os.path.exists(lg): return []
    act = unit_active("bugdesk-sonnet")
    if not act and time.time() - os.path.getmtime(lg) > GONE: return []
    L = [l for l in open(lg, errors="replace").read().split("\n") if l.strip()]
    i = max((k for k, l in enumerate(L) if " son55 verify: queued" in l or " son55 verify: start" in l), default=None)
    if i is None: return []
    V_ = L[i:]; last = V_[-1]
    pk = next((l for l in reversed(V_) if re.search(r" son55 verify \d+/\d+ ", l)), None)
    fin = next((l for l in reversed(V_) if re.search(r" son55 verify: Sonnet review ", l)), None)
    t0 = re.match(r"(\d\d):(\d\d):(\d\d)", V_[0]); now = time.localtime()
    el = "%5.1f min" % (((now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec) - (int(t0[1]) * 3600 + int(t0[2]) * 60 + int(t0[3]))) % 86400 / 60) if t0 else ""
    if fin and not act: st, col, txt = "done", C["g"], fin.split("verify: ", 1)[-1]
    elif not act: st, col, txt = "stopped", C["r"], last.split(" ", 1)[-1]
    elif not pk: st, col, txt = "queued", C["d"], last.split("verify: ", 1)[-1]
    else:
        m = re.search(r"verify (\d+/\d+) (\S+)", pk); st, col = "pack " + m[1], C["y"]
        txt = "%s  %s" % (m[2], last.split(" ", 1)[-1].replace("son55 ", "").replace(m[2] + ": ", ""))
    return ["%-22s %s%-12s%s %s  %s" % ("verify (sonnet)", col, st, C["x"], el, txt)]


def lr_task_rows():
    """USER 2026-12-07: the packs of the current local review runs as rows of "reviews and fixes": (running, end, line)"""
    out = []
    actd = fsec_active()
    for unit, lg in (("bugdesk-review", FSEC + "/bugdesk-review.log"), ("bugdesk-review-grp", FSEC + "/grp-review.log")):
        if not os.path.exists(lg): continue
        act = unit in actd
        if not act and time.time() - os.path.getmtime(lg) > GONE: continue
        L = [l for l in open(lg, errors="replace").read().split("\n") if l.strip()]
        run = lr_run(L, act, lg)
        if not run: continue
        live = act and not run["done"]
        for p in run["packs"]:
            fn = p["label"].split(":")[-1] if ":" in p["label"] else p["label"]
            fn = fn if len(fn) <= 31 else fn[:30] + "…"
            tgt = next((f for d in p["loops"] for f in (d + "/report.md", d + "/report.evidence.md") if os.path.exists(f)), None) or \
                next((f for d in p["loops"] for f in (d + "/paths.md", d + ".log") if os.path.exists(f)), None)
            fnl = (link(tgt, fn) or fn) + " " * (31 - len(fn))
            e = lr_secs(p["t0"], p["t1"] if p["t1"] else None if live else run["tend"]) if p["t0"] else 0
            if p["ver"]: e += lr_secs(p["ver"][0][0], p["ver"][-1][0] if not live or p["state"] in ("verified", "incompl.") else None)
            v = {k: 0 for k in V}; sm = dict(rounds=0, secs=0, prompt=0, out=0, last_prompt=0)
            for d in p["loops"]:
                x = loop_state(d, act)
                for k, c in x["v"].items(): v[k] += c
                for k, c in (x.get("sums") or {}).items(): sm[k] = c if k == "last_prompt" else sm[k] + c
            # USER 2026-12-07: the pack at work (review or rework) also counts the request the coder runs now
            sl = fsec_slot() if live and p["state"] in ("review", "rework") else None
            steps = "%d%s" % (sm["rounds"], "+1" if sl else "")
            outn = sm["out"] + (sl["decoded"] if sl else 0)
            ctxn = (sl["prompt"] + sl["decoded"]) if sl else sm["last_prompt"]
            ctxs = ("%5s %3.0f%%" % (hm(ctxn), 100 * ctxn / sl["ctx"]) if sl and sl["ctx"] else "%5s" % hm(ctxn)) if ctxn else "-"
            tps = "%5.0f" % (sm["out"] / sm["secs"]) if sm["secs"] else "-"
            now = ""
            if sl: now = "  " + C["y"] + ("decoding %s tok" % hm(sl["decoded"]) if sl["decoded"] else
                                           "prefill %s/%s tok" % (hm(sl["done"]), hm(sl["prompt"]))) + C["x"]
            # USER 2026-12-08: a run that waits for RAM (Strata needs it free) or for the card says so
            elif live and p["state"] in ("review", "rework", "verify") and L and re.search(r"waiting for (RAM|the card)", L[-1]):
                now = "  " + C["r"] + C["b"] + "⚠ " + re.sub(r"^\S+ ", "", L[-1]).strip() + C["x"]
            vs = " ".join("%s %d" % (k, v[k]) for k in V if v[k]) or "-"; vs = vs if len(vs) <= 26 else vs[:25] + "…"
            reps = []
            for d in p["loops"]:
                k = d.split("/fsec/")[-1].split("/")[0]
                for f, lab in (("report.md", "report"), ("report.rejected.md", "rejected"), ("report.evidence.md", "evidence")):
                    if os.path.exists(d + "/" + f): reps.append(link(d + "/" + f, "%s (%s)" % (lab, k)) or lab); break
            hit = (C["r"] + C["b"] + "hits %d" % p["hits"] + C["x"] + "  ") if p["hits"] else ""
            line = "%-14s %-6s %s %s%-8s%s %6.1f %5s %6s %6s %5s %6s %5s  %-15s %s%-26s%s %s%s  %s%s" % (
                ("local " + run["setup"])[:14], "-", fnl, p["col"], p["state"][:8], C["x"], e / 60, steps,
                hm(sm["prompt"]) if sm["prompt"] else "-", "-", "-", hm(outn) if outn else "-", tps, ctxs,
                C["r"] + C["b"] if v["hit"] or v["irexec"] else "", vs, C["x"], hit, ", ".join(reps) or "-", now.strip() + "  " if now else "", C["d"] + p["note"] + C["x"])
            busy = live   # a running run keeps all its packs on (queued, done and verified too)
            out.append((busy, os.path.getmtime(lg), line))
    return out


def fsec_rows(W=150, N=12):
    """USER 2026-12-05: the local review trial and the experiments after it (exp2-exp9, stage 3 reports). The rows are
    found, not listed: every loop dir fsec/<variant>/<task> of the last 12 h, the newest N."""
    actd = fsec_active(); act = list(actd)
    logs = [FSEC + "/" + x for x in FSEC_UNITS.values() if os.path.exists(FSEC + "/" + x)]
    log = next((actd[u] for u in reversed(act) if actd[u]), None) if act else (max(logs, key=os.path.getmtime) if logs else None)
    if not act and (not log or time.time() - os.path.getmtime(log) > 43200): return []
    L = [l for l in open(log, errors="replace").read().split("\n") if l.strip()] if log and os.path.exists(log) else []
    if act: stage = C["y"] + (L[-1][:W - 30] if L else "starting") + C["x"]
    else: stage = C["g"] + "finished" + C["x"] if any("finished" in l or "all done" in l or "released" in l for l in L) else C["r"] + "stopped" + C["x"]
    units = " ".join(act) or "nothing active"
    out = [sep("local review  (%s)" % units, W), "stage   " + stage]
    if act and act[-1] != act[0]:
        out.append(C["d"] + "queued  " + C["x"] + " ".join(act[:-1]))
    live = fsec_live()
    # USER 2026-12-06: the verify step after a /review has a row of its own, last; the oldest loop row makes room
    vrow = None
    vs_i = max((i for i, l in enumerate(L) if " verify: start" in l), default=None)
    pk_i = max((i for i, l in enumerate(L) if re.search(r" pack \d+/\d+: ", l)), default=-1)
    if vs_i is None and act and pk_i >= 0:   # a verifier without progress lines: the hits of the last pack, then Flash-Next
        hi = max((i for i, l in enumerate(L) if re.search(r": \d+ hits?$", l)), default=-1)
        if hi > pk_i and any("Flash-Next" in l for l in L[hi:]) and not any(" verify: " in l for l in L[hi:]):
            vs_i = hi + 1
            L = L[:vs_i] + [L[vs_i - 1].split(" ", 1)[0] + " verify: start"] + L[vs_i:]
    if vs_i is not None and vs_i < pk_i: vs_i = None   # a new run started after that verify
    if vs_i is not None:
        V_ = L[vs_i:]; fin = next((l for l in V_ if re.search(r" verify: local review ", l)), None)
        t0 = re.match(r"(\d\d):(\d\d):(\d\d)", V_[0])
        el = ""
        if t0:
            now = time.localtime(); s0 = int(t0[1]) * 3600 + int(t0[2]) * 60 + int(t0[3])
            el = "%5.1f min" % ((((now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec) - s0) % 86400) / 60)
        lastv = next((l for l in reversed(V_) if " verify" in l), V_[0]).split(" ", 1)[-1]
        if fin:
            if time.time() - os.path.getmtime(log) < 43200:
                warn_ = "incomplete/rejected" in fin or "not committed" in fin
                vrow = "%-22s %s%-12s%s %s" % ("verify (flash-next)", C["y"] if warn_ else C["g"], "done", C["x"],
                                                fin.split("verify: ", 1)[-1])
        elif act:
            rw = re.search(r"verify \d+/\d+ \S+: rework", lastv)   # 2026-12-07: then the coder (Qwen) works, not Flash-Next
            vrow = "%-22s %s%-12s%s %s  %s  %s" % ("verify (flash-next)", C["y"], "rework (coder)" if rw else "verifying", C["x"], el, lastv,
                                                  live if rw else "")
        else:
            vrow = "%-22s %s%-12s%s %s" % ("verify (flash-next)", C["r"], "stopped", C["x"], lastv)
    # USER 2026-12-07: the packs of the current run are rows of "reviews and fixes" (lr_task_rows); here only the
    # run's progress, and the loops of the last 12 h that belong to no run the log shows
    run = lr_run(L, bool(act), log) if L else None
    if run: out.append(lr_progress(run, W))
    mine = {n for p in (run or {}).get("packs", []) for n in [p["name"]]}
    # USER 2026-12-08: old loops leave this window GONE seconds after their last write (--all keeps them)
    fresh = lambda d: ALL or (os.path.exists(d + ".log") and time.time() - os.path.getmtime(d + ".log") < GONE)
    loops = [d for d in fsec_loops() if d.split("/")[-1] not in mine and fresh(d)][-(N - 2 if vrow else N - 1):]
    for d in loops:
        variant, task = d.split("/")[-2:]
        label = "%s/%s" % (variant, task)
        x = loop_state(d, bool(act))
        tgt = next((f for f in (d + "/report.md", d + "/report.evidence.md", d + "/paths.md", d + ".log") if os.path.exists(f)), None)
        lab = (link(tgt, label[:22]) or label[:22]) + " " * (22 - len(label[:22]))   # USER 2026-12-07: click: the loop's files
        if x["early"]:
            out.append("%s %s%s%s %s" % (lab, x["col"], x["st"], C["x"], x["rep"])); continue
        vs = " ".join("%s %d" % (k, x["v"][k]) for k in V if x["v"][k]) or "-"
        hitc = C["r"] + C["b"] if x["v"].get("hit") or x["v"].get("irexec") else ""
        extra = "" if x["done"] else "  " + live
        out.append("%s %s%-12s%s %5.1f min  %s%s%s%s  %s%s" % (lab, x["col"], x["st"], C["x"], x["e"], hitc, vs, C["x"], x["rep"], x["tok"], extra))
    if vrow: out.append(vrow)
    return [_cut(x, W) for x in out]
def run_engine(r):
    """the engine of a bench run dir: run.py starts Strata for it (strata.log) or talks to llama_hold's server"""
    return "FlashN" if os.path.exists(r + "/strata.log") else "Qwen4"
def llama_logs():
    return sorted(glob.glob(os.path.expanduser("~/bench-work/tinycc-agent/q4/llama-qwen4-*.log")) + glob.glob(os.path.expanduser("~/.cache/tinycc-review/local/llama-*.log"))
                  + glob.glob(os.path.expanduser("~/bench-work/tinycc-agent/batches/*/llama.log")), key=os.path.getmtime)
def strata_stats():
    """USER 2026-12-04: Strata (Flash-Next) in place of the llama-server line while strata-bench runs: the config's
    context and the current bench run's request timings (runs/<tag>/requests.jsonl)"""
    try:
        cfg = json.load(open(os.path.expanduser("~/repos/Strata-new/strata-qwen-iq3_xxs.json"))); a = cfg["args"]
        ctx = a[a.index("--max-context") + 1]; name = cfg.get("model_name", "strata")
    except Exception: ctx, name = "?", "strata"
    rq = sorted((f for f in glob.glob(os.path.expanduser("~/bench-work/tinycc-agent/*/runs/*/requests.jsonl")) if os.path.exists(os.path.dirname(f) + "/strata.log")), key=os.path.getmtime)
    line = C["b"] + "strata-bench " + name + C["x"] + "  context %s" % ctx
    # USER 2026-12-05: the judge model (batch.py approve, judge_llm.py) asks Strata directly, not through a run's proxy:
    # its progress is the newest "[strata]" line of judge-strata.log
    jl = os.path.expanduser("~/bench-work/tinycc-agent/judge-strata.log")
    if os.path.exists(jl) and time.time() - os.path.getmtime(jl) < 600 and (not rq or os.path.getmtime(jl) > os.path.getmtime(rq[-1])):
        try:
            with open(jl, "rb") as f:
                f.seek(max(0, os.path.getsize(jl) - 8192)); tail = f.read().decode(errors="replace").splitlines()
            last = next((l for l in reversed(tail) if l.startswith("[strata]")), "")
            return [line + "  " + C["y"] + "judge" + C["x"] + "  " + last[len("[strata] "):][:160]]
        except OSError:
            pass
    if rq and time.time() - os.path.getmtime(rq[-1]) < 3600:
        t = []
        for l in open(rq[-1], errors="replace"):
            try: x = json.loads(l).get("timings")
            except ValueError: continue
            if x: t.append(x)
        if t:
            g = lambda k: sum(x.get(k) or 0 for x in t); L = t[-1]
            line += "  run %s  last request: prefill %d tok @ %.0f t/s, decode %d tok @ %.1f t/s, ctx %s" % (rq[-1].split("/")[-4] + "/" + rq[-1].split("/")[-2],
                L.get("prompt_n") or 0, L.get("prompt_per_second") or 0, L.get("predicted_n") or 0, L.get("predicted_per_second") or 0, hm((L.get("prompt_n") or 0) + (L.get("cache_n") or 0)))
            line += "   total: prefill %s @ %.0f t/s, decode %s @ %.1f t/s, drafts %d/%d (%.0f%%)" % (hm(g("prompt_n")), g("prompt_n") / max(1e-9, g("prompt_ms") / 1000),
                hm(g("predicted_n")), g("predicted_n") / max(1e-9, g("predicted_ms") / 1000), g("draft_n_accepted"), g("draft_n"), 100 * g("draft_n_accepted") / max(1, g("draft_n")))
    return [line]
def llama_events():
    """one event per request of llama_hold.py's server: new prompt tokens, prefill and decode speed, MTP drafts"""
    if not unit_active("llama-bench"): return []   # a stopped server's log is not this run's
    logs = llama_logs()
    if not logs or time.time() - os.path.getmtime(logs[-1]) > 600: return []
    st = subprocess.run(["systemctl", "--user", "show", "llama-bench", "-p", "ExecMainStartTimestamp", "--value"], capture_output=True, text=True).stdout.strip()
    try: t0 = time.mktime(time.strptime(" ".join(st.split()[1:3]), "%Y-%m-%d %H:%M:%S"))
    except ValueError: return []
    ev, cur = [], {}
    for l in open(logs[-1], errors="replace"):
        if "print_timing" not in l: continue
        m = re.match(r"(\d+)\.(\d+)\.(\d+)", l)
        at = t0 + int(m[1]) * 60 + int(m[2]) + int(m[3]) / 1000 if m else t0
        m = re.search(r"prompt eval time = +([\d.]+) ms / +(\d+) tokens.*?([\d.]+) tokens per second", l)
        if m: cur = dict(pt=int(m[2]), pps=float(m[3]), pms=float(m[1]))
        m = re.search(r"  eval time = +([\d.]+) ms / +(\d+) tokens.*?([\d.]+) tokens per second", l)
        if m: cur.update(gt=int(m[2]), gts=float(m[3]), gms=float(m[1]))
        m = re.search(r"draft acceptance = +([\d.]+) \( *(\d+) accepted / +(\d+) generated", l)
        if m and cur:
            ev.append((time.strftime("%T", time.localtime(at)), "Qwen4 llama", "llama", "prompt +%d tok in %.1f s (%.0f t/s), generated %d tok in %.1f s (%.1f t/s), drafts %s/%s (%.0f%%)" % (
                cur.get("pt", 0), cur.get("pms", 0) / 1000, cur.get("pps", 0), cur.get("gt", 0), cur.get("gms", 0) / 1000, cur.get("gts", 0), m[2], m[3], 100 * float(m[1]))))
            cur = {}
    return ev[-60:]
def llama_stats():
    if not unit_active("llama-bench"):
        return strata_stats() if unit_active("strata-bench") else [C["d"] + "no llama-bench / strata-bench running" + C["x"]]
    logs = llama_logs()
    if not logs or time.time() - os.path.getmtime(logs[-1]) > 3600: return []
    pp = [0, 0.0]; tg = [0, 0.0]; acc = [0, 0]; last = {}; live = None
    for l in open(logs[-1], errors="replace"):
        m = re.search(r"n_gen = +(\d+), tg = +([\d.]+) t/s", l)
        if m: live = (int(m[1]), float(m[2]))
        if "stop processing" in l or "print_timing" in l and "eval time" in l: live = None
        m = re.search(r"(prompt eval|  eval) time = +([\d.]+) ms / +(\d+) tokens.*?([\d.]+) tokens per second", l)
        if m:
            k = pp if m[1] == "prompt eval" else tg; k[0] += int(m[3]); k[1] += float(m[2]); last[m[1].strip()] = (int(m[3]), float(m[4]))
        m = re.search(r"draft acceptance = +([\d.]+) \( *(\d+) accepted / +(\d+) generated", l)
        if m: acc[0] += int(m[2]); acc[1] += int(m[3]); last["acc"] = float(m[1])
    lp = last.get("prompt eval", (0, 0)); lt = last.get("eval", (0, 0))
    return [C["b"] + "llama-server " + os.path.basename(logs[-1])[6:-4] + C["x"] +
            "  last request: prefill %d tok @ %.0f t/s, decode %d tok @ %.1f t/s, draft acc %.2f" % (lp[0], lp[1], lt[0], lt[1], last.get("acc", 0)) +
            "   total: prefill %s @ %.0f t/s, decode %s @ %.1f t/s, drafts %d/%d (%.0f%%)" % (hm(pp[0]), pp[0] / max(1e-9, pp[1] / 1000), hm(tg[0]),
            tg[0] / max(1e-9, tg[1] / 1000), acc[0], acc[1], 100 * acc[0] / max(1, acc[1]))] + (
            [C["y"] + "  generating now: %d tok @ %.1f t/s (the run's row moves when this request ends)" % live + C["x"]] if live else [])
# USER 2026-12-06: how many source files still have no review, and how many have a weak one (a card section the
# verifier marked INCOMPLETE).  From scripts/review_list.py, in a thread every RC_EVERY s (ctags over the tree takes ~1 s);
# each change is appended to RC_LOG, so the line also shows the change over the last 24 hours.
RC = {"t": 0, "busy": False, "v": None}
RC_EVERY = 120
RC_LOG = os.path.expanduser("~/.cache/tinycc-review/review-coverage.jsonl")


def rc_compute():
    import review_list as R
    f = R.functions(); R.state(f)
    files = {}
    for (p, _), r in f.items(): files.setdefault(p, []).append(r["status"])
    inc = {(src, name) for _, src, name, _, text in R.cards() if "INCOMPLETE:" in text and (src, name) in f}
    v = {"t": int(time.time()), "files": len(files), "funcs": len(f),
         "none": sum(all(s == "todo" for s in st) for st in files.values()),
         "part": sum(any(s == "todo" for s in st) and not all(s == "todo" for s in st) for st in files.values()),
         "todo": sum(r["status"] == "todo" for r in f.values()),
         "inc_files": len({p for p, _ in inc}), "inc_funcs": len(inc)}
    try:
        last = json.loads(open(RC_LOG).read().strip().split("\n")[-1])
    except Exception: last = None
    keys = ("files", "funcs", "none", "part", "todo", "inc_files", "inc_funcs")
    if not last or any(last.get(k) != v[k] for k in keys):
        with open(RC_LOG, "a") as fh: fh.write(json.dumps(v) + "\n")
    return v


def rc_ago(secs_ago=86400):
    """the logged counts as they were secs_ago seconds ago (the oldest entry if the log is younger)"""
    try: L = [json.loads(x) for x in open(RC_LOG).read().split("\n") if x.strip()]
    except Exception: return None
    old = [x for x in L if x["t"] <= time.time() - secs_ago]
    return old[-1] if old else (L[0] if L else None)


def review_coverage_line():
    if time.time() - RC["t"] > RC_EVERY and not RC["busy"]:
        import threading
        def go():
            try: RC["v"] = rc_compute()
            except Exception as e: RC["v"] = {"err": str(e)[:100]}
            RC["busy"] = False
        RC["busy"] = True; RC["t"] = time.time(); threading.Thread(target=go, daemon=True).start()
    v = RC["v"]
    if not v: return C["d"] + "review coverage: counting..." + C["x"]
    if "err" in v: return C["r"] + "review coverage: " + v["err"] + C["x"]
    a = rc_ago()
    def d(k):
        if not a or a["t"] == v["t"] or a.get(k) == v[k]: return ""
        x = v[k] - a[k]; good = x < 0   # every counter here is work left
        return " " + (C["g"] if good else C["r"]) + "%+d" % x + C["x"]
    return ("review: files %d   %sno review %d%s%s   partly %d%s   %sincomplete %d%s%s (%d functions%s)   functions todo %d/%d%s" % (
        v["files"], C["r"], v["none"], C["x"], d("none"), v["part"], d("part"), C["y"], v["inc_files"], C["x"], d("inc_files"),
        v["inc_funcs"], d("inc_funcs"), v["todo"], v["funcs"], d("todo"))
        + C["d"] + ("   (change since %s)" % time.strftime("%m-%d %H:%M", time.localtime(a["t"])) if a and a["t"] != v["t"] else "") + C["x"])


def screen():
    W, H = shutil.get_terminal_size((150, 45)); o = [C["b"] + "Bug desk  " + time.strftime("%T") + C["x"] + "   " + gpu(), review_coverage_line()]
    o.append(C["d"] + "%-14s %-6s %-31s %-8s %6s %5s %6s %6s %5s %6s %5s  %-15s %-26s %s" % ("model", "effort", "function", "state", "min", "steps", "fresh", "cache", "hit%", "output", "t/s", "  ctx  win cmp", "programs judged", "reports") + C["x"])
    ev = []; now = secs(time.strftime("%T"))
    rows = []  # (running, end, line); --all shows every run
    for name, d, pre in RUNS:
        T = times(d)
        # every review directory of the run (it holds code.md), the prefix taken off
        # (a class sweep task holds candidates.md instead)
        fns = sorted(os.path.basename(os.path.dirname(x))[len(pre):] for x in glob.glob("%s/%s/%s*/code.md" % (B, d, pre)) + glob.glob("%s/%s/%s*/candidates.md" % (B, d, pre)))
        for fn in fns:
            n = pre + fn; t = T.get(n); s = scan("%s/%s/%s.jsonl" % (B, d, n), d.startswith("kimi") and d)
            if not t or not s:
                if ALL: rows.append((0, 0, C["d"] + "%-14s %-6s %-31s waiting" % (name, "", fn) + C["x"]))
                continue
            run = "end" not in t; e = ((now if run else secs(t["end"])) - secs(t["start"])) % 86400
            st = "running" if run else "done" if t.get("rc") == "0" else "limit" if t.get("rc") == "124" else "failed"
            v = {k: list(s["v"].values()).count(k) for k in V}; vs = " ".join("%s %d" % (k, v[k]) for k in V if v[k]) or "-"; vs = vs if len(vs) <= 26 else vs[:25] + "…"
            fn = fn.split("__", 1)[-1]; fn = fn if len(fn) <= 31 else fn[:30] + "…"
            rp = [link(x, os.path.basename(x)[:-3]) or os.path.basename(x)[:-3] for x in sorted(glob.glob("%s/%s/%s/*.md" % (B, d, n))) if os.path.basename(x) not in ("card.md", "code.md", "candidates.md", "findings.md", "TASK.md")]
            fnl = (link("%s/%s/%s/card.md" % (B, d, n), fn) or fn) + " " * (31 - len(fn))   # USER 2026-12-07: click: the card
            col = C["y"] if run else C["g"] if st == "done" else C["r"]
            rows.append((run, os.path.getmtime("%s/%s/%s.jsonl" % (B, d, n)), "%-14s %-6s %s %s%-8s%s %6.1f %5d %6s %6s %4.0f%% %6s %5.0f  %s %-26s %s" % (name, effort(d, n, run, "%s/%s/%s/card.md" % (B, d, n)), fnl, col, st, C["x"], e / 60, s["steps"], hm(s["fresh"]), hm(s["cache"]),
                100 * s["cache"] / max(1, s["cache"] + s["fresh"]), hm(s["out"]), s["out"] / max(1, e), ctxcol(s, run, d == "local"), vs, ", ".join(rp) or "-")))
            if run: ev += [(x[0], name, x[1], x[2]) for x in s["ev"][-60:]]
    # bug-fix runs of ~/repos/llm_runner/bench/tinycc_agent of the last 12 hours
    for f in sorted(glob.glob(os.path.expanduser("~/bench-work/tinycc-agent/*/runs/*/opencode.jsonl")), key=os.path.getmtime):
        if time.time() - os.path.getmtime(f) > 43200: continue
        if not OLD and not re.match(r"q4-|Q5$|q[5-9]", os.path.basename(os.path.dirname(f))): continue
        r = os.path.dirname(f); s = scan(f, False); m = re.search(r'"timestamp":(\d+)', open(f).read(4000))
        if not s or not m: continue
        res, gr = r + "/result.json", r + "/grade/grade.json"; b = int(m[1]) / 1000; note = "fixing"
        if os.path.exists(r + "/STOPPED"): continue   # stopped on purpose: not shown
        if os.path.exists(gr):
            g = json.load(open(gr)); st = "done"; x = os.path.getmtime(res if os.path.exists(res) else gr)
            nf = len(g.get("new_failures") or [])
            note = "hidden tests %s/%s%s%s" % (g.get("hidden_pass"), g.get("hidden_total"), ", NEW FAILURES %d" % nf if nf else "", "" if g.get("build_ok") else ", DOES NOT BUILD")
            if g.get("commits") == 0: st, note = "failed", note + ", NO COMMIT (out of time?)"
        elif os.path.exists(res): st, x, note = "grading", os.path.getmtime(res), "hidden tests run now"
        else: st, x = ("running", time.time()) if time.time() - os.path.getmtime(f) < 1800 else ("failed", os.path.getmtime(f))
        run = st in ("running", "grading"); e = x - b; col = C["y"] if run else C["g"] if st == "done" else C["r"]; nm = (run_engine(r) + " " + os.path.basename(r))[:14] if re.match(r"q\d+(-fb|-refix)?$", os.path.basename(r)) else os.path.basename(r)[:14]
        rows.append((run, x, "%-14s %-6s %-31s %s%-8s%s %6.1f %5d %6s %6s %4.0f%% %6s %5.0f  %s %s" % (nm, "", "FIX " + r.split("/")[-3], col, st, C["x"], e / 60, s["steps"],
            hm(s["fresh"]), hm(s["cache"]), 100 * s["cache"] / max(1, s["cache"] + s["fresh"]), hm(s["out"]), s["out"] / max(1, e), ctxcol(s, run, True), note)))
        if run: ev += [(z[0], nm, z[1], z[2]) for z in s["ev"][-60:]]
    try: rows += lr_task_rows()
    except Exception as e: rows.append((1, time.time(), C["r"] + "local review rows: %s" % str(e)[:120] + C["x"]))
    if not ALL:   # running rows first, then the finished ones of the last GONE seconds, newest first
        rows = [x for x in rows if x[0]] + sorted([x for x in rows if not x[0] and time.time() - x[1] < GONE], key=lambda x: -x[1])
    # USER 2026-12-04: every window has a fixed height (a share of the terminal), padded when it has less, so nothing jumps
    fit = lambda L, n: (L + [""] * n)[:n]
    show, title = rows, "reviews and fixes"
    if not ALL and len(rows) > ROWS:   # scroll: one row every 3 s
        k = int(time.time() / 3) % len(rows); show = (rows + rows)[k:k + ROWS]
        title += " (%d, scrolling %d-%d)" % (len(rows), k + 1, (k + ROWS - 1) % len(rows) + 1)
    o = fit(o, 3) + fit([sep(title, W)] + [x[2] for x in show], 1 + (len(show) if ALL else ROWS))
    o = [x if "\033" in x else x[:W] for x in o]
    cl = CL.rows()   # USER 2026-12-06: the cloud review queue (bugdesk_cloud.py), shown while it has items
    if cl or SC["on"] or SC["msg"]:
        line = (C["y"] + "schedule> " + SC["buf"] + "_" + C["x"] + C["d"] + "   PROVIDER N [risk] [family]  e.g. glm 3, glm 2 mid, minimax 4 low ssa-loop;  Enter queues, Esc cancels" + C["x"]) if SC["on"] else (C["d"] + SC["msg"] + C["x"] if SC["msg"] else "")
        o += [sep("cloud reviews (s schedules; packs end as 'for review': Opus re-judges, then docs/review/cloud.md)", W)] + cl + ([line] if line else [])
    fr = fsec_rows(W)
    if fr: o += fit([""] + fr, min(16, max(6, len(fr) + 1)))   # blank, header, stage, run, verify, other loops
    # Claude (Sonnet) agents: progress from their card.md; fix queue: the stage from the series logs
    import os as _os
    mid = []
    for bd, label in ((("hi13", "Sonnet hi13"),) if OLD else ()):
        ds = sorted(d for d in glob.glob("%s/%s/*__*" % (B, bd)) if _os.path.isdir(d))
        if ds:
            done = [d for d in ds if "by: claude-sonnet" in open(d + "/card.md").read()]
            reps = sum(len([f for f in glob.glob(d + "/*.md") if _os.path.basename(f) not in ("card.md", "code.md")]) for d in ds)
            mid.append("%-14s %d/%d cards written, %d reports; running: %s" % (label, len(done), len(ds), reps,
                     ", ".join(_os.path.basename(d) for d in ds if d not in done)[:150]))
    mid += son55_verify_rows(W)
    mid += qwen_rows(W)
    if not any(sep("batches", W) == x for x in mid): mid += ["", sep("batches", W)]
    o += fit(mid, max(6, len(mid)))   # a whole batch (header + 5 tasks + merges) without a jump
    o += fit(["", sep("llama-server" if unit_active("llama-bench") or not unit_active("strata-bench") else "strata", W)] + llama_stats(), 4)
    o += [C["d"] + "fresh = input not from cache (MiniMax: tokens only when it ends); t/s = output over the whole run, tools included; judge says hit = miscompile candidate" + C["x"]]
    if any(r[0] for r in rows): ev += llama_events()
    ev = [e for e in ev if " ".join(e[3].split())]   # MiniMax logs empty "says" events
    ev.sort(key=lambda x: x[0])
    # USER 2026-12-04: Qwen events (bench fixes, local Qwen reviews, llama-server), then Qwen's streamed thinking/output
    # in place of the other models' events
    qev = [e for e in ev if e[1].startswith(("Qwen", "FlashN")) or e[2] == "llama"]
    room = max(8, H - 1 - len(o)); ne = room * 2 // 5; ns = room - ne
    def evline(t, who, k, x):
        x = " ".join(x.split()); l = "%s %-13s %-6s %s" % (t, who, k, x); l = l[:W - 1]
        return (C["r"] if k == "judge" and re.search(r"\bhit\b", x) else C["g"] if k == "judge" else C["d"] if k == "does" else C["y"] if k == "thinks" else C["b"] if k == "llama" else "") + l + C["x"]
    o += fit([sep("Qwen events", W)] + [evline(*e) for e in qev[-(ne - 1):]], ne)
    o += fit(stream_box(W, ns - 1), ns)
    return [_cut(x, W) for x in o[:H - 1]]


def stream_box(W, n):
    """USER 2026-12-04: the model's output as it streams (run.py's proxy writes runs/<tag>/stream.txt per request)"""
    fs = glob.glob(os.path.expanduser("~/bench-work/tinycc-agent/*/runs/*/stream.txt")) + glob.glob(os.path.expanduser("~/.cache/tinycc-review/local/stream/*/stream.txt"))  # + local reviews via sproxy.py
    fs += glob.glob(os.path.expanduser("~/.cache/tinycc-review/fsec/stream/*/stream.txt"))   # + the local review trial (fsec/run.py)
    fs += glob.glob(os.path.expanduser("~/.cache/tinycc-review/chat/stream.txt"))   # + the AI chat (bugdesk_ai.py)
    # USER 2026-12-04: an always scrolling buffer: stream.txt is one rolling log of every request (run.py's proxy
    # queues side-by-side requests, so they follow each other); the box shows its tail, a rule where a request starts
    none = [sep("Qwen thinking / output: nothing streamed in the last hour", W)]
    if not fs: return none
    f = max(fs, key=os.path.getmtime); age = time.time() - os.path.getmtime(f)
    if age > 3600: return none
    try:
        with open(f, "rb") as fh:
            size = fh.seek(0, 2); fh.seek(max(0, size - 49152)); raw = fh.read()
    except OSError: return none
    txt = raw.decode("utf-8", "replace")
    if size > len(raw) and "\x01H" in txt: txt = txt[txt.find("\x01H"):]   # from a request start: keeps the ``` state
    key = (f, size, W)
    if _SB.get("key") == key: lines, t0 = _SB["lines"], _SB["t0"]
    else:
        lines, t0 = render_stream(txt, W); _SB.update(key=key, lines=lines, t0=t0)
    run = f.split("/")[-4] + "/" + f.split("/")[-2]
    st = "streaming" if age < 5 else "idle %.0f s" % age
    head = "%s thinking / output: %s, %s, last: %s" % ("model" if "/fsec/stream/" in f else "Qwen", run, st, t0)
    return [sep(head, W)] + fit_tail(lines, n)
def fit_tail(lines, n):
    """the last n rows, padded at the top: the newest row always on the bottom line, so the box scrolls, never jumps"""
    return [""] * max(0, n - len(lines)) + lines[-n:]


# ---- USER 2026-12-04: markdown + syntax colouring of the streamed thinking / output / tool calls ----
_SB = {}
try:
    from pygments import lex as _plex
    from pygments.lexers import get_lexer_by_name as _lbn, get_lexer_for_filename as _lfn
    from pygments.token import Token as _Tk
    from pygments.util import ClassNotFound as _CNF
except ImportError:
    _plex = None
_TOKC = {} if not C["x"] else {   # token type -> ANSI; looked up along the token's parents
    "Comment": "\033[2;3m", "Comment.Preproc": "\033[34m", "Comment.PreprocFile": "\033[32m",
    "Keyword": "\033[35m", "Keyword.Type": "\033[36m", "Keyword.Constant": "\033[35m",
    "Name.Builtin": "\033[36m", "Name.Function": "\033[94m", "Name.Class": "\033[94m", "Name.Variable": "\033[96m",
    "Name.Label": "\033[95m", "Name.Decorator": "\033[95m", "Name.Tag": "\033[35m", "Name.Attribute": "\033[36m",
    "String": "\033[32m", "String.Escape": "\033[92m", "Number": "\033[96m", "Operator.Word": "\033[35m",
    "Generic.Deleted": "\033[31m", "Generic.Inserted": "\033[32m", "Generic.Heading": "\033[1m",
    "Generic.Subheading": "\033[36m", "Generic.Error": "\033[91m"}
_LEX = {}
def _lexer(lang="", fname=""):
    k = (lang, fname)
    if k not in _LEX and _plex:
        lx = None
        try:
            if fname.endswith((".yc", ".h")): lx = _lbn("c")
            elif fname: lx = _lfn(fname)
            elif lang: lx = _lbn({"sh": "bash", "shell": "bash", "console": "bash", "yc": "c", "yasc": "c", "asm": "gas", "ir": "text"}.get(lang, lang))
        except _CNF: lx = None
        if lx: lx.stripnl = False; lx.ensurenl = False
        _LEX[k] = lx
    return _LEX.get(k)
def _tokc(tt):
    while tt is not None:
        s = _TOKC.get(str(tt)[6:])   # "Token.Keyword.Type" -> "Keyword.Type"
        if s is not None: return s
        tt = tt.parent
    return ""
def hl(code, lang="", fname="", base=""):
    """code -> list of lines, each a list of (style, text)"""
    lx = _lexer(lang, fname); out = [[]]
    toks = _plex(code, lx) if lx else [(None, code)]
    for tt, v in toks:
        s = (_tokc(tt) if tt is not None else "") or base
        for i, piece in enumerate(v.split("\n")):
            if i: out.append([])
            if piece: out[-1].append((s, piece))
    return out
_INL = re.compile(r"(`[^`\n]+`|\*\*[^*\n]+\*\*)")
def md_inline(t, base):
    segs = []
    for i, p in enumerate(_INL.split(t)):
        if not p: continue
        if i % 2 == 0: segs.append((base, p))
        elif p[0] == "`": segs.append(("\033[36m" if C["x"] else "", p[1:-1]))
        else: segs.append((base + C["b"], p[2:-2]))
    return segs
def md(text, base):
    """markdown -> logical lines [(segs, is_code)]; ``` blocks syntax coloured (an open block, still streaming, too)"""
    out, code, lang = [], None, ""
    def flush():
        for l in hl("\n".join(code), lang):
            if any(t.strip() for _, t in l): out.append(([(C["d"], "▏ ")] + l, True))
    for ln in text.split("\n"):
        m = re.match(r"\s*```\s*([\w+#.-]*)", ln)
        if m:
            if code is None: code, lang = [], m[1].lower()
            else: flush(); code = None
            continue
        if code is not None: code.append(ln); continue
        if not ln.strip(): continue
        m = re.match(r"(#{1,6})\s+(.*)", ln)
        if m: out.append(([(base + C["b"], m[2])], False)); continue
        m = re.match(r"(\s*)[-*+]\s+(.*)", ln)
        if m: out.append(([(base, m[1] + "• ")] + md_inline(m[2], base), False)); continue
        out.append((md_inline(ln, base), False))
    if code: flush()
    return out
_ARGK = re.compile(r'"(\w+)"\s*:\s*("(?:[^"\\]|\\.)*"?|[^,}"]+)', re.S)
def call_args(a):
    """tool-call arguments as a dict, also while the JSON is still half streamed"""
    try:
        d = json.loads(a)
        if isinstance(d, dict): return d
    except ValueError: pass
    d = {}
    for k, v in _ARGK.findall(a):
        if v.startswith('"'):
            if len(v) == 1 or not v.endswith('"') or v.endswith('\\"') and (len(v) - len(v.rstrip("\\"))) % 2 == 0:
                v = v[:-1] if re.search(r"(?<!\\)(\\\\)*\\$", v) else v; v += '"'
            try: v = json.loads(v)
            except ValueError: v = v[1:-1]
        d[k] = v.strip() if isinstance(v, str) else v
    return d
def call_lines(text):
    out = []; nb = "\033[1;35m" if C["x"] else ""
    for ln in text.split("\n"):
        if not ln.strip(): continue
        name, _, a = ln.partition(" "); d = call_args(a); head = [(nb, name)]
        fn = str(d.get("filePath") or d.get("file_path") or d.get("path") or "")
        if d.get("description"): head.append((C["d"], "  # " + str(d["description"])))
        rest = {k: v for k, v in d.items() if k not in ("command", "description", "filePath", "file_path", "path", "content",
                "oldString", "newString", "old_string", "new_string", "workdir", "timeout")}
        if fn: head += [("", "  "), (C["b"], fn)]
        if rest: head.append((C["d"], "  " + " ".join("%s=%s" % (k, json.dumps(v, ensure_ascii=False) if not isinstance(v, str) else v) for k, v in rest.items())))
        out.append((head, False))
        if "command" in d:
            for i, l in enumerate(hl(str(d["command"]), "bash")):
                out.append(([(C["d"], "$ " if i == 0 else "  ")] + l, True))
        for k, mark, col in (("oldString", "-", C["r"]), ("old_string", "-", C["r"]), ("newString", "+", C["g"]), ("new_string", "+", C["g"]), ("content", "▏", C["d"])):
            if isinstance(d.get(k), str):
                for l in hl(d[k], fname=fn or "x.txt"):
                    out.append(([(col, mark + " ")] + l, True))
        if not d and a.strip(): out.append(([(C["d"], a.strip())], True))
    return out
def wrap(segs, w, code):
    """one logical line -> rows of at most w columns; prose breaks at a space, code at the column"""
    ch = [(s, c) for s, t in segs for c in t.replace("\t", "    ")]; rows = []
    while ch:
        if len(ch) <= w: rows.append(ch); break
        cut = w
        if not code:
            sp = [i for i in range(w // 2, w) if ch[i][1] == " "]
            if sp: cut = sp[-1] + 1
        rows.append(ch[:cut]); ch = ch[cut:]
        if not code:
            while ch and ch[0][1] == " ": ch = ch[1:]
    res = []
    for r in rows:
        o, cur = [], None
        for s, c in r:
            if s != cur: o.append(C["x"] + s); cur = s
            o.append(c)
        res.append("".join(o) + C["x"])
    return res
def render_stream(txt, W):
    parts = re.split(r"\x01([HTSC])", txt); t0 = ""
    base = dict(T=C["y"], S="", C=""); tag = dict(T="think", S="says ", C="call ")
    tagc = dict(T=C["y"], S=C["b"], C="\033[35m" if C["x"] else "")
    lines = []; w = W - 9
    for k, x in [("S", parts[0])] + list(zip(parts[1::2], parts[2::2])):
        if k == "H":
            t0, _, x = x.partition("\n"); k = "S"
            lines.append(C["d"] + "── " + t0 + " " + "─" * max(3, w - len(t0) - 4) + C["x"])
        first = True
        for segs, code in (call_lines(x) if k == "C" else md(x, base[k])):
            for r in wrap(segs, w, code):
                lines.append(tagc[k] + (tag[k] if first else "     ") + C["x"] + "  " + r); first = False
    return lines, t0


def _cut(x, W):
    # cut a line to W visible columns, keeping colour codes intact
    out, n = [], 0
    for tok in re.split(r"(\033\[[0-9;]*m|\033\]8;;[^\033]*\033\\)", x):
        if tok.startswith("\033"):
            out.append(tok); continue
        if n + len(tok) > W:
            out.append(tok[:max(0, W - n)]); out.append(C["x"]); out.append("\033]8;;\033\\" if "\033]8;;" in x else ""); break
        out.append(tok); n += len(tok)
    return "".join(out)
def qwen_rows(W=150):
    # one row per Qwen task of qwen2/{series,slot,queue}.sh: stage while it runs, the grade when done
    import os as _os, ast as _ast
    Q = _os.path.expanduser("~/bench-work/tinycc-agent/qwen2/"); T = _os.path.expanduser("~/bench-work/tinycc-agent/"); tag = "qwen-next-iq3"; out = []
    live = any(l.split(None, 1)[0] == "queue.sh" for l in _os.popen("ps -eo comm").read().splitlines()[1:] if l.strip())
    for sh in (("series", "slot", "queue") if OLD else ()):
        try: src = open(Q + sh + ".sh").read()
        except OSError: continue
        m = re.search(r"for t in ([^;]+);", src) or re.search(r"\bt=(\w+)", src)
        if not m: continue
        log = open(Q + sh + ".out").read() if _os.path.exists(Q + sh + ".out") else ""
        inb = set()
        for bj in glob.glob(T + "batches/*/batch.json"):
            inb |= set(json.load(open(bj)).get("tasks", []))
        for t in m.group(1).split():
            if t in inb: continue   # shown in its batch
            R = T + t; g = R + "/runs/" + tag + "/grade/grade.json"; fail = re.search(r"^%s (prep failed|green_base failed|too little RAM.*)$" % t, log, re.M)
            if _os.path.exists(g):
                d = json.load(open(g)); w = ""
                try: w = " %4.0f s" % json.load(open(R + "/runs/" + tag + "/run.json")).get("wallclock_s", 0)
                except Exception:
                    mm = re.findall(r'"wallclock_s": ([0-9.]+)', open(R + "/" + tag + ".out").read()) if _os.path.exists(R + "/" + tag + ".out") else []
                    w = " %4.0f s" % float(mm[-1]) if mm else ""
                su = d.get("suite") or {}
                to = False
                try: to = '"timed_out": true' in open(R + "/" + tag + ".out").read()
                except OSError: pass
                ok = d.get("build_ok") and d.get("hidden_total") and d.get("hidden_pass") == d.get("hidden_total") and not d.get("new_failures") and (d.get("commits") or 0) > 0
                txt = "%s%-7s%s %shidden %s/%s, suite failures %s, new %d, commits %s, report %s,%s  %s" % (C["g"] if ok else C["r"], "PASS" if ok else "FAIL", C["x"],
                    ("timed out, " if to else "") + ("no commit, " if not d.get("commits") else ""), d.get("hidden_pass"), d.get("hidden_total"), su.get("failures"), len(d.get("new_failures") or []), d.get("commits"), "deleted" if d.get("report_deleted") else "kept", w, d.get("source_diff", ""))
            elif fail: txt = "%s%-7s%s %s" % (C["r"], "failed", C["x"], fail.group(1))
            elif sh == "queue" and not live and not _os.path.exists(R + ".prep.out"): txt = "not run (queue stopped)"
            else:
                st = ("grading" if _os.path.exists(R + "/" + tag + ".grade.out") else "qwen" if _os.path.exists(R + "/" + tag + ".out") else
                      "green" if _os.path.exists(R + ".green.out") else "prep" if _os.path.exists(R + ".prep.out") else "queued")
                prev = {"grading": R + "/" + tag + ".out", "qwen": R + ".green.out", "green": R + ".prep.out"}.get(st)
                el = " %.0f min" % ((time.time() - _os.path.getmtime(prev)) / 60) if prev and _os.path.exists(prev) else ""
                txt = ("%s%-7s%s%s" % (C["y"], st, C["x"], el)) if st != "queued" else "queued"
            out.append("%-14s %-16s %s" % ("qwen " + sh, t, txt))
    try: br = triage_rows(W)
    except Exception as e: br = [C["r"] + "triage batches: %s" % str(e)[:120] + C["x"]]
    br += queue_rows()    # USER 2026-12-10: the bugfix queue on the monitor too (it was on the bugfix screen only)
    br += batch_rows(W)   # a fix batch of batch.py, while it runs or waits
    if br: out += ["", sep("batches", W)] + br
    return out


def link(path, text):
    """USER 2026-12-05: a clickable file link (OSC 8; VS Code's terminal opens file:// in the editor)."""
    import urllib.parse
    if not path or not os.path.exists(path) or not C["x"]:
        return ""
    return "\033]8;;file://%s\033\\%s\033]8;;\033\\" % (urllib.parse.quote(os.path.realpath(path)), text)


def task_links(T, bd, t, rd):
    """report (the agent's version in its tree, else the task's, else the shared tree's), prompt (of this run: refix,
    fallback or the first one), finding (the judge's or a reviewer's)"""
    import os as _os
    try:
        rep = json.load(open(_os.path.expanduser("~/repos/llm_runner/bench/tinycc_agent/tasks/%s/task.json" % t)))["report"]
    except Exception:
        rep = None
    shared = _os.path.expanduser("~/repos/yasos.zig/libs/tinycc/")
    r = next((p for p in ([rd + "/work/" + rep, T + t + "/template/" + rep, shared + rep] if rep else []) if _os.path.exists(p)), None)
    pr = next((p for p in (rd + "/prompt.md", bd + "/fallback/%s/prompt.md" % t,
                           _os.path.expanduser("~/repos/llm_runner/bench/tinycc_agent/tasks/%s/prompt.md" % t)) if _os.path.exists(p)), None)
    fi = next((p for p in (bd + "/review/finding-%s.md" % t, bd + "/findings/finding-%s.md" % t) if _os.path.exists(p)), None)
    grp = [(n, p) for n, p in (("report", r), ("prompt", pr), ("finding", fi)) if p]
    for _, p in grp: LINKGROUP[_os.path.realpath(p)] = grp
    parts = [x for x in (link(r, "report"), link(pr, "prompt"), link(fi, "finding")) if x]
    return (C["b"] + " ".join(parts) + C["x"] + "  ") if parts else ""


def batch_now(bd):
    """USER 2026-12-05: what runs right now for a batch whose log is quiet (the ASan build and suite, the whole suite,
    code size, the judge model loading), from the processes' working directories and command lines."""
    import os as _os
    real = _os.path.realpath(bd)
    found = []
    for pid in _os.listdir("/proc"):
        if not pid.isdigit():
            continue
        try:
            cwd = _os.path.realpath(_os.readlink("/proc/%s/cwd" % pid))
            args = open("/proc/%s/cmdline" % pid, "rb").read().replace(b"\0", b" ").decode(errors="replace")
        except OSError:
            continue
        if not (cwd.startswith(real) or real in args or bd in args):
            continue
        sub = cwd[len(real):] if cwd.startswith(real) else ""
        if "make" in args.split()[0:3] or args.startswith("make") or "/make " in args:
            if "judge-asan" in sub or "judge-asan" in args:
                found.append("ASan suite" if "test" in args else "ASan build")
            elif "test" in args:
                found.append("whole suite")
            elif "cross" in args:
                found.append("build")
        elif "optdiff.py" in args:
            found.append("code size")
        elif "grade.py" in args:
            found.append("grading")
        elif "asan.py" in args:
            found.append("ASan")
    order = ["ASan build", "ASan suite", "ASan", "whole suite", "build", "code size", "grading"]
    found = sorted(set(found), key=lambda x: order.index(x) if x in order else 99)
    return ", ".join(found)


def batch_stage(bd, lines, done):
    """One readable phrase for where the batch is, not the raw last log line."""
    import os as _os
    if done:
        f = bd + "/DELIVERED" if _os.path.exists(bd + "/DELIVERED") else bd + "/ACCEPTED"
        return "delivered: " + open(f).read().strip()
    j = [l for l in lines if " judge" in l]
    last = lines[-1] if lines else ""
    # USER 2026-12-05: the judge model's approval (batch.py approve) after the batch judge
    ap = [l for l in lines if re.match(r"\S+ (approve|judge: (waiting|Flash-Next))", l) or " refix " in l]
    if ap and lines.index(ap[-1]) >= len(lines) - 3:
        yes = sum(1 for l in lines if re.search(r" approve \S+: YES", l))
        no = sum(1 for l in lines if re.search(r" approve \S+: NO", l))
        m = re.match(r"\S+ (.*)", ap[-1])
        return "approval (Flash-Next judge): %d yes, %d no -- %s" % (yes, no, (m.group(1) if m else ap[-1])[:120])
    if j and lines.index(j[-1]) >= len(lines) - 4:
        h = next((re.search(r"hidden (\S+)", l).group(1) for l in reversed(j) if re.search(r"hidden \S+", l)), "?")
        sf = next((re.search(r"suite failures (\d+)", l).group(1) for l in reversed(j) if "suite failures" in l), "?")
        gd = next(("ok" if "golden IR ok" in l else "FAILED" for l in reversed(j) if "golden IR" in l), "?")
        tail = "the judge model's approval next" if "judge done" in j[-1] else "judging"
        return "judged: hidden %s, suite +%s, golden %s -> %s" % (h, sf, gd, tail)
    m = re.match(r"\S+ (.*)", last)
    msg = re.sub(r"/home/[^ ]*/batches/[^/ ]+/", "", m.group(1) if m else last)
    if " merge " in last or last.split()[1:2] == ["merge"]:
        return "merging: " + msg
    return msg


def ctx_limit():
    """USER 2026-12-04: the serving engine's context window (strata --max-context, llama-server -c / --ctx-size)"""
    for a in os.popen("ps -eo args").read().splitlines():
        if re.match(r"\S*/(strata|llama-server) ", a):
            m = re.search(r"(?:--max-context|--ctx-size|-c) (\d+)", a)
            if m: return int(m[1])
    return 0
def ctx_info(rd, live):
    """USER 2026-12-04: context window use and compactions of a bench run, from its requests.jsonl; a compaction is
    run.py's rule (context_cuts): a stream past 20k ends where a request falls below 60 % of it (opencode cut the history)"""
    ctx, cr = [], []
    try:
        for l in open(rd + "/requests.jsonl", errors="replace"):
            try: x = json.loads(l).get("timings")
            except ValueError: continue
            if x: ctx.append((x.get("prompt_n") or 0) + (x.get("cache_n") or 0)); cr.append(x.get("cache_n") or 0)
    except OSError: return ""
    if not ctx: return ""
    cuts = [f for _, f in context_cuts(list(zip(ctx, cr)))]   # per stream: subagent requests interleave
    lim = ctx_limit() if live else 0; cur = ctx[-1]
    pc = (" (%s%.0f%%%s)" % (C["r"] if cur > 0.8 * lim else C["y"] if cur > 0.6 * lim else "", 100 * cur / lim, C["x"])) if lim else ""
    t = ("ctx %s/%s%s" % (hm(cur), hm(lim), pc)) if live else "max ctx %s" % hm(max(ctx))
    if live: t += ", max %s" % hm(max(ctx))
    t += ", %s%d compaction%s%s" % (C["y"] if cuts else "", len(cuts), "" if len(cuts) == 1 else "s", C["x"] if cuts else "")
    if cuts: t += " at " + "/".join(hm(c) for c in cuts)
    return t
_TB = {}   # list path -> (mtime, items)


def batch_map(items, run, log_lines, W):
    """USER 2026-12-08: which packs of the batch the running review has: one mark per pack in list order, then a row
    per pack of the run with its number in the list"""
    import bugdesk_review as BR
    names = [BR.item_name(it) for it in items]
    skipped = set()
    for l in log_lines:
        m = re.search(r" skipped (\S+): reviewed elsewhere", l)
        if m: skipped.add(m[1])
        m = re.search(r" skipped, out of the judge's reach [^:]*: (.*)$", l)
        if m: skipped |= set(m[1].split(", "))
    mine = {}   # list index -> pack of the run (a queued group is known only without its _N, maybe cut short)
    for p in run["packs"]:
        i = next((i for i, n in enumerate(names) if n == p["name"]), None)
        if i is None and p["label"] != "?":
            i = next((i for i, n in enumerate(names) if i not in mine and n.startswith(p["name"])), None)
        if i is not None: mine[i] = p
    marks = []
    for i, it in enumerate(items):
        p = mine.get(i)
        if p: m = (C["d"] + "○") if p["state"] == "queued" else (C["y"] + C["b"] + "▶") if p["col"] == C["y"] else (p["col"] + "■")
        elif BR.item_done(run["setup"], it): m = C["g"] + "■"
        else: m = C["d"] + ("-" if names[i] in skipped else "□")
        marks.append(m + C["x"])
    out = ["   " + "".join(marks) + C["d"] + "   ■ done  ▶ now  ○ next in this run  - skipped  □ left" + C["x"]]
    for i, p in sorted(mine.items()):
        out.append("   #%-3d %-60s %s%s%s" % (i + 1, names[i][:60], p["col"], p["note"][:max(20, W - 70)], C["x"]))
    return out


def triage_rows(W=150):
    """USER 2026-12-08: the batches section shows the new batch, not the old ones: the newest /triage list, and an older
    one only while the running review takes it.  A finished list disappears GONE seconds after its last write; --all
    shows every list.  No file is deleted."""
    import bugdesk_review as BR
    out = []
    run, L = None, []   # the running local review and its batch list
    if unit_active(BR.UNIT) and os.path.exists(BR.LOG):
        L = [l for l in open(BR.LOG, errors="replace").read().split("\n") if l.strip()]
        run = lr_run(L, True, BR.LOG)
        if run:   # the log lines of this run only, from the previous run's end
            end = max((i for i, l in enumerate(L) if l.endswith(" all done")), default=-1)
            L = L[end + 1:] if end + 1 < len(L) else []
    running = run["batch"] if run and not run["done"] else ""
    lists = sorted(glob.glob(BR.TRI + "/*.list"), key=os.path.getmtime, reverse=True)
    for k, lst in enumerate(lists):
        mt = os.path.getmtime(lst)
        if _TB.get(lst, (0,))[0] != mt: _TB[lst] = (mt, BR.batch_items(lst))
        items = _TB[lst][1]
        done = {s: sum(BR.item_done(s, it) for it in items) for s in BR.SETUPS}
        done = {s: n for s, n in done.items() if n}
        md = re.sub(r"\.list$", ".done.md", lst)
        finished = items and max(done.values(), default=0) == len(items)
        last = max(mt, os.path.getmtime(md) if os.path.exists(md) else 0)
        name = os.path.basename(lst)
        if not ALL and name != running and (k or (finished and time.time() - last > GONE)): continue
        txt = ", ".join("%s %d/%d done" % (s, n, len(items)) for s, n in sorted(done.items())) or "not started"
        links = " ".join(x for x in (link(lst, "list"), link(re.sub(r"\.list$", ".md", lst), "scores"), link(md, "done")) if x)
        out.append("%-22s %3d packs   %s%s%s   %s" % (name, len(items), C["g"] if finished else C["y"], txt, C["x"], links))
        if name == running: out += batch_map(items, run, L, W)
    return out


def batch_rows(W=150):
    # batch.py pipeline: one line per batch (stage = last line of batch.out), then the tasks as compact cells,
    # as many per line as the window is wide (merge tasks included)
    import os as _os
    T = _os.path.expanduser("~/bench-work/tinycc-agent/"); out = []
    vis = lambda x: len(re.sub(r"\033\[[0-9;]*m|\033\]8;;[^\033]*\033\\", "", x))
    alive = {l.split(None, 1)[0] for l in _os.popen("ps -eo comm").read().split("\n") if l.strip()}
    # USER 2026-12-04: one batch only, the one whose batch.out moved last
    bjs = sorted(glob.glob(T + "batches/*/batch.json"), key=lambda x: _os.path.getmtime(_os.path.dirname(x) + "/batch.out") if _os.path.exists(_os.path.dirname(x) + "/batch.out") else 0)
    for bj in bjs[::-1]:
        if out: break
        bd = _os.path.dirname(bj); b = json.load(open(bj)); tag = b.get("tag")
        if not OLD and not re.match(r"q(?:[4-9]|\d\d)", b["name"]): continue   # 2026-12-10: q10+ were hidden
        if _os.path.basename(bd) != b["name"] or _os.path.exists(bd + "/STOPPED"): continue   # a moved-away or stopped copy
        lines = [l for l in open(bd + "/batch.out").read().splitlines() if l.strip()] if _os.path.exists(bd + "/batch.out") else []
        done = _os.path.exists(bd + "/ACCEPTED") or _os.path.exists(bd + "/DELIVERED")
        ready = any("READY FOR REVIEW" in l or "judge done" in l for l in lines)
        # running: a batch script alive, or batch.out written in the last 45 minutes (batch.py runs as python3)
        run = any(a.startswith(b["name"]) and a.endswith(".sh") for a in alive) or (
            _os.path.exists(bd + "/batch.out") and time.time() - _os.path.getmtime(bd + "/batch.out") < 2700)
        if not (done or ready or run): continue   # a stopped batch is not shown
        if done and not ALL and time.time() - max(_os.path.getmtime(bd + "/" + x) for x in ("ACCEPTED", "DELIVERED") if _os.path.exists(bd + "/" + x)) > GONE: continue
        oc = q_outcome(b["name"])   # USER 2026-12-11: a deliver that stopped shows as such, not as REVIEW
        st = (C["g"] + "%-9s" % "DELIVERED" if done else C["r"] + "%-9s" % "NOT DELIV" if oc.get("ok") is False
              else C["y"] + "%-9s" % "REVIEW" if ready else C["y"] + "%-9s" % "running") + C["x"]
        cells, npass, nfail = [], 0, 0
        # work trees an opencode is running in now (a fixing row without one is a stopped run, not 11 h of work)
        oc_cwd = set()
        for pid in _os.listdir("/proc"):
            if pid.isdigit():
                try:
                    if open("/proc/%s/comm" % pid).read().strip() == "opencode":
                        oc_cwd.add(_os.readlink("/proc/%s/cwd" % pid))
                except OSError:
                    pass
        merges = sorted(_os.path.basename(_os.path.dirname(x)) for x in glob.glob(T + "merge_%s_*/template" % b["name"]))
        ag = b.get("agents") or {}
        verdict = {}
        try:
            for l in open(bd + "/review/judge-llm.jsonl"):
                v = json.loads(l); verdict[v["task"]] = v["approve"]
        except (OSError, ValueError):
            pass
        for t in b["tasks"] + [x for x in ag if x not in b["tasks"]] + merges:
            rd = T + t + "/runs/" + tag   # the newest run of the task: a refix, else a fallback, else the first run
            for sfx, mark in (("-refix", "R:"), ("-fb", "F:")):
                if _os.path.isdir(T + t + "/runs/" + tag + sfx):
                    rd = T + t + "/runs/" + tag + sfx; break
            gj = rd + "/grade/grade.json"; nm = t.replace("merge_%s_" % b["name"], "M:")[:15]
            if rd.endswith(("-refix", "-fb")):
                nm = (("R:" if rd.endswith("-refix") else "F:") + t)[:15]
            if t in ag: nm = (ag[t][0].upper() + ":" + t)[:15]
            if _os.path.exists(gj):
                g = json.load(open(gj)); cs = g.get("codesize") or {}
                ok = g.get("build_ok") and g.get("hidden_total") and g.get("hidden_pass") == g.get("hidden_total") and not g.get("new_failures") and (g.get("commits") or 0) > 0 and not g.get("asan_failures")   # 2026-12-10: as grade.py: ASan failures fail it
                npass += bool(ok); nfail += not ok
                up = max([v["bigger"] for v in cs.values()] or [0]); fl = len(g.get("flaky") or [])
                why = "" if ok else ("no commit" if not g.get("commits") else "suite +%d" % len(g.get("new_failures") or []) if g.get("new_failures") else "no build" if not g.get("build_ok") else "ASan %d" % len(g.get("asan_failures")) if g.get("asan_failures") else "")
                nb = len(g.get("base_failures") or [])
                jv = verdict.get(t)
                jtxt = "" if jv is None else (C["g"] + "judge YES" + C["x"] + ", " if jv else C["r"] + "judge NO" + C["x"] + ", ")
                cell = (nm, C["g"] if ok else C["r"], "PASS" if ok else "FAIL", "%.1f" % ((g.get("wallclock_s") or 0) / 60), "",
                    jtxt + "hidden %s/%s%s%s%s%s" % (g.get("hidden_pass"), g.get("hidden_total"),
                    (", " + C["y"] + "%d functions bigger" % up + C["x"]) if up else "", (", " + C["r"] + "%d flaky" % fl + C["x"]) if fl else "",
                    (", " + C["r"] + why + C["x"]) if why else "", ((", " + ctx_info(rd, False)) if ctx_info(rd, False) else "") +
                    ((C["d"] + "   (%d suite tests fail on the base too: not counted)" % nb + C["x"]) if nb else "")))
            elif t in ag and _os.path.exists(rd + "/agent.start"):
                el = (time.time() - int(open(rd + "/agent.start").read().split()[0])) / 60
                nc = int(_os.popen("git -C %s rev-list --count HEAD 2>/dev/null" % (rd + "/work")).read().strip() or 1) - 1
                dirty = len(_os.popen("git -C %s status --short 2>/dev/null" % (rd + "/work")).read().splitlines())
                cell = (nm, C["y"], ag[t], "%.1f" % el, "", "%d files changed, %d commits" % (dirty, nc))
            elif _os.path.exists(rd + "/work"):
                f = rd + "/opencode.jsonl"; n = 0
                if _os.path.exists(f):
                    n = sum(1 for l in open(f, errors="replace") if '"tool":"shell"' in l and '"status":"completed"' in l)
                st0 = [l.split()[0] for l in lines if (" %s: Qwen start" % t) in l]   # the last start: this run's
                el = 0
                if st0:
                    h, mi, se = map(int, st0[-1].split(":")); now = time.localtime()
                    el = ((now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec) - (h * 3600 + mi * 60 + se)) % 86400 / 60
                gr = _os.path.exists(rd + "/grade")
                rw = _os.path.realpath(rd + "/work")   # 2026-12-10: opencode's cwd is the real path (~/bench-work is a link)
                live = gr or any(c == rw or c.startswith(rw + "/") for c in oc_cwd)
                if not live:
                    cell = (nm, C["d"], "stopped", "", str(n), "no opencode in its tree (stopped or crashed run)")
                else:
                    cell = (nm, C["y"], "grading" if gr else "fixing", "%.1f" % el, str(n), ("hidden tests and suite run now, " if gr else "") + ctx_info(rd, not gr))
            else:
                cell = (nm, C["d"], "queued", "", "", "")
            if cell[2] != "queued":
                cell = cell[:5] + (task_links(T, bd, t, rd) + cell[5],)
            cells.append(cell)
        stage = batch_stage(bd, lines, done)
        if not done and _os.path.exists(bd + "/batch.out"):
            quiet = (time.time() - _os.path.getmtime(bd + "/batch.out")) / 60
            now = batch_now(bd)
            if now or quiet >= 1:
                stage = "%s   [now: %s; log quiet %.0f min]" % (stage, now or "?", quiet)
        bname = "batch " + b["name"]
        lk = link(bd + "/review/REPORT.md", bname)
        out.append("%s%s %s  %2d pass %2d fail %2d left   %s" % (lk or bname, " " * max(0, 14 - len(bname)), st, npass, nfail, len(cells) - npass - nfail, stage[:max(20, W - 50)]))
        # USER 2026-12-04: one row per task, columns like the table above
        nw = max([len(c[0]) for c in cells] + [12])
        out.append(C["d"] + "   %-*s %-8s %6s %6s  %s" % (nw, "task", "state", "min", "shells", "result") + C["x"])
        for c in cells:
            row = "   %-*s %s%-8s%s %6s %6s  %s" % (nw, c[0], c[1], c[2], C["x"], c[3], c[4], c[5])
            out.append((C["d"] + re.sub(r"\033\[[0-9;]*m", "", row) + C["x"]) if c[2] == "queued" else row)
    return out


# ---------------------------------------------------------------- bugfix mode and queue (USER 2026-12-05)
import fcntl
BENCH = os.path.expanduser("~/repos/llm_runner/bench/tinycc_agent")
BW = os.path.expanduser("~/bench-work/tinycc-agent")
QUEUE = BW + "/bugfix-queue.json"


def q_outcome(batch):
    """batches/B/OUTCOME (batch.py outcome()): {"ok": true | false | null, "text"}, or {} when there is none."""
    try:
        return json.load(open("%s/batches/%s/OUTCOME" % (BW, (batch or "").split(",")[-1])))
    except (OSError, ValueError):
        return {}
RUNNER_UNIT = "bugdesk-queue"


class qlock:
    """the queue file is written by this console and by the runner"""
    def __enter__(self):
        self.f = open(QUEUE + ".lock", "w"); fcntl.flock(self.f, fcntl.LOCK_EX); return self
    def __exit__(self, *a):
        fcntl.flock(self.f, fcntl.LOCK_UN); self.f.close()


def q_load():
    try: return json.load(open(QUEUE))
    except (OSError, ValueError): return {"queue": [], "running": None, "done": []}


def q_save(q):
    tmp = QUEUE + ".tmp"; json.dump(q, open(tmp, "w"), indent=1); os.replace(tmp, QUEUE)


def q_took(started):
    try: m = int((time.time() - time.mktime(time.strptime(started, "%Y-%m-%d %H:%M:%S"))) // 60)
    except (ValueError, TypeError): return "?"
    return "%dh%02dm" % (m // 60, m % 60) if m >= 60 else "%d min" % m


def queue_rows():
    """the bugfix queue for the monitor: the running item with its time, how many wait"""
    q = q_load(); out = []
    if q["running"]:
        x = q["running"]
        out.append(C["y"] + "bugfix queue: #%d running %s: %s" % (x["id"], q_took(x["started"]), ", ".join(x["reports"])) + C["x"])
    if q["queue"]:
        out.append("bugfix queue: %d waiting (%s)" % (len(q["queue"]), ", ".join("#%d" % x["id"] for x in q["queue"])))
    return out


def q_add(slugs):
    with qlock():
        q = q_load()
        n = 1 + max([x["id"] for x in q["queue"] + q["done"] + ([q["running"]] if q["running"] else [])], default=0)
        q["queue"].append({"id": n, "reports": slugs, "added": time.strftime("%F %T")}); q_save(q)
    if not unit_active(RUNNER_UNIT):
        subprocess.run(["systemctl", "--user", "reset-failed", RUNNER_UNIT], capture_output=True)
        subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + RUNNER_UNIT,
                        "-p", "StandardOutput=append:" + BW + "/bugfix-queue.log", "-p", "StandardError=inherit",
                        sys.executable, os.path.abspath(__file__), "--runner"])
    return n


def q_drop_last():
    with qlock():
        q = q_load()
        if not q["queue"]: return None
        x = q["queue"].pop(); q_save(q); return x


def gpu_busy():
    """why a batch may not start now ('' = it may): a batch runs, or someone holds the GPU card (a trial, a bench)"""
    if unit_active("bench-go"): return "bench-go runs"
    if any(re.search(r"\bbatch\.py (base|add|auto|run|go|approve|merge|judge|refix|fallback|deliver)\b", c) for c in procs()):
        return "a batch runs"
    try:
        sys.path.insert(0, os.path.expanduser("~/repos/llmutils"))
        from llmutils.client import Client
        h = Client(name="bugdesk-queue").holder()
        if h and h.get("pid"):
            # a holder that died keeps the card until the next claim reaps it (2026-12-06: the killed chat service)
            try: os.kill(int(h["pid"]), 0)
            except ProcessLookupError: h = None
            except PermissionError: pass
        if h: return "GPU card held by " + str(h.get("who") or h.get("name") or h)
    except Exception as e:
        return "llmutils not reachable (%s)" % type(e).__name__
    return ""


def runner():
    """`bugdesk.py --runner` (unit bugdesk-queue): one queue item after the other, each as `batch.py go --reports`."""
    def say(m): print(time.strftime("%F %T"), m, flush=True)
    last = None
    while True:
        with qlock():
            if not q_load()["queue"]:
                say("queue empty: the runner ends"); return 0
        why = gpu_busy()
        if why:
            if why != last: say("waits: " + why); last = why
            time.sleep(60); continue
        last = None
        with qlock():
            q = q_load()
            if not q["queue"]: continue
            item = q["queue"].pop(0); item["started"] = time.strftime("%F %T"); q["running"] = item; q_save(q)
        say("item %d: batch.py go --reports %s" % (item["id"], ",".join(item["reports"])))
        before = set(os.listdir(BW + "/batches"))
        subprocess.run(["systemctl", "--user", "reset-failed", "bench-go"], capture_output=True)
        r = subprocess.run(["systemd-run", "--user", "--wait", "--collect", "--quiet", "--unit=bench-go",
                            "--working-directory=" + BENCH, "/bin/bash", "-c",
                            "./batch.py go --reports %s >> %s/batches/go.out 2>&1" % (",".join(item["reports"]), BW)])
        item.update(ended=time.strftime("%F %T"), rc=r.returncode,
                    batch=",".join(sorted(set(os.listdir(BW + "/batches")) - before)))
        say("item %d ended rc=%d batch=%s" % (item["id"], r.returncode, item["batch"]))
        with qlock():
            q = q_load(); q["running"] = None; q["done"].append(item); q_save(q)


BF = {"on": False, "rows": [], "t": 0, "cur": 0, "marked": set(), "filter": 0, "msg": ""}
FILTERS = ("all", "auto", "S", "M", "L", "has task", "not auto")
WHY = {"has a task": "has task", "skipped": "mk_task skip", "no runnable ```c main": "no c main", "size L": "size L",
       "not a correctness report": "not wrong-code"}


def bf_rows():
    if time.time() - BF["t"] > 30:
        r = subprocess.run([sys.executable, BENCH + "/batch.py", "reports", "--json"], capture_output=True, text=True,
                           cwd=BENCH, timeout=120)
        try: BF["rows"] = json.loads(r.stdout)
        except ValueError: BF["msg"] = "batch.py reports failed: " + ((r.stderr.strip().splitlines() or ["?"])[-1])
        BF["t"] = time.time()
    f = FILTERS[BF["filter"]]; rows = BF["rows"]
    if f == "auto": rows = [x for x in rows if x["auto"]]
    elif f in ("S", "M", "L"): rows = [x for x in rows if x["size"] == f]
    elif f == "has task": rows = [x for x in rows if x["task"]]
    elif f == "not auto": rows = [x for x in rows if not x["auto"]]
    return rows


def bugfix_screen():
    W, H = shutil.get_terminal_size((150, 45))
    o = [C["b"] + "Bug desk: bugfix  " + time.strftime("%T") + C["x"] + "   " + gpu(),
         C["d"] + "up/down j/k PgUp/PgDn move  space mark  a mark all shown  u unmark  f filter: %s  "
         "Enter queue the marked  d drop the last queued  r reload" % FILTERS[BF["filter"]] + C["x"]]
    q = q_load(); act = unit_active(RUNNER_UNIT)
    busy = gpu_busy() if (q["queue"] or act) else ""
    ql = [sep("queue: runner %s%s" % ("active" if act else "idle", ", waits: " + busy if busy and q["queue"] else ""), W)]
    inq = {}
    if q["running"]:
        x = q["running"]; ql.append(C["y"] + "running #%d since %s (%s): %s" % (x["id"], x["started"][11:], q_took(x["started"]),
                                                                            ", ".join(x["reports"])) + C["x"])
        for s in x["reports"]: inq[s] = "R"
    for x in q["queue"]:
        ql.append("queued  #%d (%d): %s" % (x["id"], len(x["reports"]), ", ".join(x["reports"])))
        for s in x["reports"]: inq.setdefault(s, "Q")
    for x in q["done"][-3:]:
        # USER 2026-12-11: whether the batch was delivered (batch.py writes batches/B/OUTCOME)
        oc = q_outcome(x.get("batch"))
        col, what = (C["g"], "DELIVERED") if oc.get("ok") else (C["r"], "NOT DELIVERED") if oc.get("ok") is False else \
            (C["d"], "nothing") if oc else (C["d"], "rc=%s" % x.get("rc"))
        ql.append(C["d"] + "done    #%d %s batch %s: " % (x["id"], x.get("ended", "")[5:16], x.get("batch") or "-") + col + what
                  + C["x"] + C["d"] + " " + (oc.get("text") or ", ".join(x["reports"])) + C["x"])
    o += [""] + [(l if len(re.sub(r"\033\[[0-9;]*m", "", l)) <= W else l[:W - 1] + "…") for l in ql][:6]
    o += [""] + batch_rows(W)[:9]
    rows = bf_rows(); n = len(rows)
    BF["cur"] = max(0, min(BF["cur"], n - 1))
    o += ["", sep("open reports: %d shown (filter %s) of %d, %d marked; size S/M/L, state: Q queued R running, auto = go N "
                  "would take it" % (n, FILTERS[BF["filter"]], len(BF["rows"]), len(BF["marked"])), W)]
    h = max(3, H - 2 - len(o))
    top = max(0, min(BF["cur"] - h // 2, n - h))
    sc = {"S": C["g"], "M": C["y"], "L": C["r"]}
    for i in range(top, min(n, top + h)):
        x = rows[i]; cur = i == BF["cur"]
        st = inq.get(x["slug"]) or ("auto" if x["auto"] else WHY.get(x["why"].split(":")[0], x["why"][:12]))
        line = "%s [%s] %s%s%s  %-14s %-12s %-52s %s" % (">" if cur else " ", "x" if x["slug"] in BF["marked"] else " ",
                                                      sc.get(x["size"], ""), x["size"], C["x"], st, (x["task"] or "")[:12],
                                                      x["slug"][:52], x["title"])
        o.append(_cut((C["b"] if cur else "") + line + C["x"], W))
    o = (o + [""] * H)[:H - 2] + [C["y"] + BF["msg"][:W - 1] + C["x"]]
    return [_cut(x, W) for x in o]


sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bugdesk_ai as AI
CH = {"on": False, "buf": "", "mode": "plan", "scroll": 0, "hist": None, "draft": "", "tab": None}
# USER 2026-12-06: the chat input keeps a history (Up/Down, across restarts) and suggests the commands as you type
CH_HIST = os.path.expanduser("~/.cache/tinycc-review/chat/input-history")


def ch_history():
    try: return [l.rstrip("\n").replace("\\n", "\n") for l in open(CH_HIST) if l.strip()][-500:]
    except OSError: return []


def ch_remember(t):
    h = ch_history()
    if h and h[-1] == t: return
    os.makedirs(os.path.dirname(CH_HIST), exist_ok=True)
    with open(CH_HIST, "a") as f: f.write(t.replace("\n", "\\n") + "\n")


def ch_commands():
    """[(word, usage, what)] from bugdesk_ai.HELP: a line '/cmd args  what' starts a command, indented lines go on"""
    out = []
    for l in AI.HELP.split("\n"):
        m = re.match(r"(/\w+)(.*?)(?:\s{2,}(.*))?$", l)
        if m: out.append([m[1], (m[1] + m[2]).strip(), (m[3] or "").strip()])
        elif l.startswith(" ") and out and len(out[-1][2]) < 110: out[-1][2] = (out[-1][2] + " " + l.strip()).strip()
    have = {c[0] for c in out}   # the ones HELP names only inside another line
    out += [c for c in (["/model", "/model plan|impl NAME", "the model of a mode"], ["/help", "/help", "the commands"])
            if c[0] not in have]
    return out


def ch_suggest(buf):
    """what fits the input: (completions of its last word, lines to show)"""
    if not buf.startswith("/"): return [], []
    w = buf.split(" ")
    if len(w) == 1:
        cs = [c for c in ch_commands() if c[0].startswith(w[0])]
        seen, words = set(), []
        for c in cs:
            if c[0] not in seen: seen.add(c[0]); words.append(c[0])
        return words, ["%-44s %s" % (c[1][:44], c[2]) for c in cs]
    import bugdesk_review as RV
    cmd, last = w[0], w[-1]
    opts = {"/review": list(RV.SETUPS) + list(CL.PROVIDERS) + ["--list", "-n", "--all", "--no-commit", "--with"],
            "/continue": [], "/triage": ["--family", "--path", "--risk", "-n", "--groups"],
            "/model": ["plan", "impl"] if len(w) == 2 else list(AI.MODELS)}.get(cmd, [])
    if cmd == "/triage" and len(w) > 2 and w[-2] == "--family":
        opts = ["regalloc", "thumb-codegen", "frontend-gen", "opt-engine", "x86_64", "asm", "preprocessor", "obj", "driver", "runtime"]
    words = [o for o in opts if o.startswith(last) and o != last]
    use = next((c for c in ch_commands() if c[0] == cmd), None)
    return words, ([use[1]] if use else []) + (["  " + "  ".join(words)] if words else [])


def chat_screen():
    W, H = shutil.get_terminal_size((150, 45))
    st = AI.state(); svc = unit_active(AI.UNIT)
    mods = st["models"]
    mc = {"plan": C["g"], "implement": "\033[35m" if C["x"] else ""}
    o = [C["b"] + "Bug desk: AI chat  " + time.strftime("%T") + C["x"] + "   mode " + mc[CH["mode"]] + C["b"] + CH["mode"] + C["x"] +
         "   plan: %s   implement: %s   service: %s, %s" % (AI.MODELS[mods["plan"]]["label"], AI.MODELS[mods["implement"]]["label"],
                                                          "on" if svc else "off", st.get("status", "") + (", %d queued" % st["queued"] if svc and st.get("queued") else "")),
         C["d"] + "Tab mode (after / it completes)  Up/Down history  Enter send  Esc monitor  PgUp/PgDn scroll   / shows the commands" + C["x"]]
    # the talk
    rows = []
    for h in AI.history(60):
        if h["ts"] < st.get("cleared", "") and h["role"] != "system": continue
        who = {"user": C["b"] + "you" + C["x"], "assistant": C["g"] + (h.get("model") or "ai") + C["x"],
               "system": C["d"] + "sys" + C["x"]}.get(h["role"], h["role"])
        tag = " [%s]" % h["mode"] if h.get("mode") == "implement" else ""
        rows.append(C["d"] + "── " + h["ts"][11:] + " " + C["x"] + who + tag)
        for segs, code in md(h["text"], C["d"] if h["role"] == "system" else ""):
            for r in wrap(segs, W - 4, code): rows.append("  " + r)
        ls = [link(x, os.path.basename(x)) for x in h.get("links") or []]
        if any(ls): rows.append("  " + C["d"] + "files: " + C["x"] + "  ".join(x for x in ls if x))
    # the stream of the request in progress
    ns = 12 if (st.get("status", "").startswith(("thinking", "report", "writing", "asking", "implementing"))) else 0
    sb = []
    if ns and os.path.exists(AI._p("stream.txt")):
        with open(AI._p("stream.txt"), "rb") as fh:
            size = fh.seek(0, 2); fh.seek(max(0, size - 32768)); txt = fh.read().decode("utf-8", "replace")
        if "\x01H" in txt: txt = txt[txt.rfind("\x01H"):]
        lines, _ = render_stream(txt, W)
        sb = [sep("streaming", W)] + fit_tail(lines, ns - 1)
    # header + "talk" bar + h rows + stream box + blank + input line must fit in H - 1 lines: the input line is the
    # last one, and with "- 3" it was cut off (2026-12-06: typing was invisible)
    h = max(3, H - len(o) - len(sb) - 5)   # - 5: the tab bar above the screen
    CH["scroll"] = max(0, min(CH["scroll"], max(0, len(rows) - h)))
    end = len(rows) - CH["scroll"]
    o += [sep("talk%s" % (" (scrolled %d)" % CH["scroll"] if CH["scroll"] else ""), W)] + (rows[max(0, end - h):end] + [""] * h)[:h]
    o += sb
    _, hint = ch_suggest(CH["buf"])
    hint = [C["d"] + "  " + x + C["x"] for x in hint[:6]]
    if hint:   # the suggestions take the place of the talk's last rows: the input line stays the last one
        keep = len(o) - len(hint)
        o = o[:keep] + hint
    inp = CH["buf"][-(W - 14):]
    o += ["", mc[CH["mode"]] + C["b"] + CH["mode"] + "> " + C["x"] + inp + C["b"] + "_" + C["x"]
          + (C["d"] + "   (Tab completes)" + C["x"] if hint else "")]
    return [_cut(x, W) for x in o[:H - 2]]


def chat_key(k):
    if k == "\033": goto("monitor"); return
    if k == "\t":
        words, _ = ch_suggest(CH["buf"])
        if CH["buf"].startswith("/") and (words or CH["tab"]):   # a command: Tab completes, again for the next match
            if CH["tab"] and CH["tab"][0] == CH["buf"]:
                base, ws, i = CH["tab"][1], CH["tab"][2], (CH["tab"][3] + 1) % len(CH["tab"][2])
            else:
                base, ws, i = CH["buf"].rsplit(" ", 1)[0] + " " if " " in CH["buf"] else "", words, 0
            if not ws: return
            CH["buf"] = base + ws[i] + (" " if len(ws) == 1 else ""); CH["tab"] = (CH["buf"], base, ws, i)
            return
        CH["mode"] = "implement" if CH["mode"] == "plan" else "plan"; return
    CH["tab"] = None
    if k in ("\033[A", "\033OA", "\033[B", "\033OB"):   # the input history
        h = ch_history()
        if not h: return
        if CH["hist"] is None: CH["hist"], CH["draft"] = len(h), CH["buf"]
        CH["hist"] = max(0, CH["hist"] - 1) if k in ("\033[A", "\033OA") else CH["hist"] + 1
        if CH["hist"] >= len(h): CH["hist"], CH["buf"] = None, CH["draft"]
        else: CH["buf"] = h[CH["hist"]]
        return
    if k in ("\x7f", "\b"): CH["buf"] = CH["buf"][:-1]; return
    if k == "\033[5~": CH["scroll"] += 10; return
    if k == "\033[6~": CH["scroll"] = max(0, CH["scroll"] - 10); return
    if k.startswith("\033"): return
    if k in ("\r", "\n"):
        t = CH["buf"].strip()
        if t:
            ch_remember(t); CH["hist"] = None
            AI.send(t, CH["mode"]); CH["buf"] = ""; CH["scroll"] = 0
            if CH["mode"] == "implement": CH["mode"] = "plan"   # one implement run per Enter, then back to planning
        return
    if k.isprintable(): CH["buf"] += k


HELP_ON = {"on": False}
# USER 2026-12-06: the screens are tabs, F1-F4 pick one from anywhere (also in the chat) and the bar is always shown
TABS = (("monitor", "monitor"), ("bugfix", "bugfix"), ("chat", "AI chat"), ("help", "help"), ("verify", "verify"))
FKEYS = {"\033OP": 0, "\033OQ": 1, "\033OR": 2, "\033OS": 3,              # xterm, VTE (SS3)
         "\033[11~": 0, "\033[12~": 1, "\033[13~": 2, "\033[14~": 3,      # rxvt, older xterm
         "\033[[A": 0, "\033[[B": 1, "\033[[C": 2, "\033[[D": 3,         # the Linux console
         "\033[15~": 4, "\033[[E": 4}                                      # F5: verify


def tab():
    if VW["on"]: return "view"
    return "help" if HELP_ON["on"] else "chat" if CH["on"] else "verify" if VF["on"] else "bugfix" if BF["on"] else "monitor"


def goto(name):
    HELP_ON["on"], CH["on"], VF["on"] = name == "help", name == "chat", name == "verify"
    VW["on"] = False
    if VF["on"]: VF["t"] = 0
    if (name == "bugfix") != BF["on"]:
        BF["on"] = name == "bugfix"; BF["msg"] = ""
        if BF["on"]: BF["t"] = 0


def tab_spans():
    """[(first column, last column, tab)] of the tab bar, 1-based: where a click picks a tab (USER 2026-12-06)"""
    out, x = [], 1
    for i, (k, label) in enumerate(TABS):
        n = len(" F%d %s " % (i + 1, label)); out.append((x, x + n - 1, k)); x += n + 1
    return out


def notice_bar(W):
    """one line per unseen notice of bugdesk_verify (the last 3): red for a warning, green for a clean commit"""
    try:
        import bugdesk_verify as BV
        ns = [n for n in BV.notices() if not n.get("seen")][-3:]
    except Exception: return []
    out = []
    for n in ns:
        col = "\033[41;97;1m" if n["level"] == "warn" else "\033[42;30m"
        t = " %s %s  %s " % ("!" if n["level"] == "warn" else "ok", n["t"][11:16], n["text"])
        out.append(_cut((col if C["x"] else "") + t + C["x"] + C["d"] + "  click: open in F5 verify   n: seen   "
                        + (n.get("path") or "") + C["x"], W))
    return out


def mouse(k):
    """an SGR mouse report \033[<B;X;YM (press) / m (release): a left click on the tab bar (row 1) picks the tab, the
    wheel is PgUp/PgDn (chat scroll, bugfix page); other clicks do nothing"""
    m = re.match(r"\033\[<(\d+);(\d+);(\d+)([Mm])$", k)
    if not m or m[4] != "M": return
    b, x, y = int(m[1]), int(m[2]), int(m[3])
    if b in (64, 65) and VW["on"]: VW["scroll"] = max(0, VW["scroll"] + (-3 if b == 64 else 3)); return
    if b in (64, 65): return handle("\033[5~" if b == 64 else "\033[6~")
    hit = next((f for yy, a, z, f in LINKS if b == 0 and yy == y and a <= x <= z), None)
    if hit: open_view(hit); return   # USER 2026-12-07: a file link opens in the desk's viewer
    if b == 0 and y > 1 and notice_bar(200) and y <= 1 + len(notice_bar(200)):
        # USER 2026-12-06: a click opens the notice's packs in the verify tab (it used to only vanish)
        import bugdesk_verify as BV
        ns = [n for n in BV.notices() if not n.get("seen")][-3:]
        run = os.path.basename((ns[y - 2] if y - 2 < len(ns) else {}).get("path") or "")[:-3]
        BV.seen_all(); goto("verify"); VF["show_all"] = False
        rows = vf_rows(force=True)
        VF["cur"] = next((i for i, r in enumerate(rows) if r["run"] == run), 0); VF["view"] = VF["scroll"] = 0
        return
    if b == 0 and y == 1:
        for a, z, t in tab_spans():
            if a <= x <= z: goto(t); return


def tab_bar(W):
    cur, parts = tab(), []
    for i, (k, label) in enumerate(TABS):
        t = " F%d %s " % (i + 1, label)
        parts.append(("\033[7;1m" + t + C["x"]) if (k == cur and C["x"]) else ("[" + t.strip() + "]" if k == cur else C["d"] + t + C["x"]))
    if cur == "view": parts.append(("\033[7;1m view \033[0m") if C["x"] else "[view]")
    return _cut(" ".join(parts) + "   " + C["d"] + ("Esc/q closes the view" if cur == "view" else "q quit (the runs go on)") + C["x"], W)


# ---------------------------------------------------------------- verify tab
# USER 2026-12-06: the packs the verifier did not accept (incomplete, or a report rejected), from the run reports
# docs/review/local/*.md: what it said, the reports (the rejected one too), and what to do with it
VF = {"on": False, "cur": 0, "view": 0, "scroll": 0, "msg": "", "t": 0, "rows": [], "show_all": False}
VF_HANDLED = os.path.expanduser("~/.cache/tinycc-review/verify-handled.json")


def vf_handled():
    try: return set(json.load(open(VF_HANDLED)))
    except Exception: return set()


def vf_rows(force=False):
    if not force and time.time() - VF["t"] < 10: return VF["rows"]
    import bugdesk_verify as BV
    last = {}
    for f in sorted(glob.glob(BV.TREE + "/docs/review/local/*.md")):
        t = open(f, errors="replace").read()
        m = re.search(r"^# Local review (\S+ \S+) \(([\w.-]+)\)", t, re.M)
        if not m: continue
        for row in re.findall(r"^\| (?!pack \||---)(.+) \|$", t, re.M):
            c = [x.strip() for x in row.split(" | ")]
            if len(c) != 5: continue
            last[c[0]] = {"run": os.path.basename(f)[:-3], "when": m[1], "setup": m[2], "name": c[0], "funcs": c[1],
                          "hits": c[2], "filed": c[3], "state": c[4], "report": f}
    done = vf_handled()
    # USER 2026-12-07: a pack incomplete only for what no rework mends (lib/ code without line counts, a target out of
    # the judge's reach) waits for nobody: hidden like a set-aside one (u shows it)
    unmendable = lambda s: all(re.search(r"no coverage of lib/|without line counts|out of the judge's reach", x)
                               for x in re.split(r";\s*", s) if x.strip())
    rows = [r for r in last.values() if (r["state"] != "complete" or "REJECTED" in r["filed"])
            and (VF["show_all"] or ("%s:%s" % (r["run"], r["name"]) not in done
                                    and ("REJECTED" in r["filed"] or not unmendable(r["state"]))))]
    VF["rows"] = sorted(rows, key=lambda r: r["run"], reverse=True); VF["t"] = time.time()
    return VF["rows"]


def vf_files(r):
    """[(label, path)] of a pack: each loop's report, rejected report and its reason, evidence, rework note, paths"""
    import bugdesk_review as RV, bugdesk_verify as BV
    it, _ = RV.find_item(r["name"])
    out = []
    if it and r["setup"] in RV.SETUPS:
        for d in BV.loops(r["setup"], it):
            k = d.split("/fsec/")[-1]
            for f in ("report.md", "report.rejected.md", "rework.report.md", "report.evidence.md", "rework.md", "paths.md"):
                if os.path.exists(d + "/" + f): out.append(("%s/%s" % (k.split("/")[0], f), d + "/" + f))
        card = os.path.join(BV.TREE, "docs/review/cards", BV.functions_of(it)[0][0] + ".md")
        if os.path.exists(card): out.append(("card", card))
    out.append(("run report", r["report"]))
    return out


def vf_reworked(r):
    import bugdesk_review as RV, bugdesk_verify as BV
    it, _ = RV.find_item(r["name"])
    return bool(it and r["setup"] in RV.SETUPS and BV.reworked(r["setup"], it))


def verify_screen():
    import textwrap
    W, Hh = shutil.get_terminal_size((150, 45))
    rows = vf_rows(); o = [sep("verify: packs the verifier did not accept%s" % ("  (set-aside ones too)" if VF["show_all"] else ""), W)]
    if not rows:
        return [_cut(x, W) for x in o + ["", "nothing waits: every verified pack is complete (u shows the set-aside ones)", "",
                                          C["d"] + VF["msg"] + C["x"]]]
    VF["cur"] = max(0, min(VF["cur"], len(rows) - 1))
    top = max(0, min(VF["cur"] - 3, len(rows) - 8))
    for i, r in enumerate(rows[top:top + 8], top):
        rej = "REJECTED" in r["filed"]
        what = ("report rejected" if rej else "") + (" + " if rej and r["state"] != "complete" else "") + \
               ("incomplete" if r["state"] != "complete" else "")
        o.append("%s %s  %-34s %s%-26s%s hits %-3s %s" % (C["b"] + ">" + C["x"] if i == VF["cur"] else " ", r["when"][5:16],
                 r["name"][:34], C["r"], what, C["x"], r["hits"], C["d"] + r["state"][:max(0, W - 90)] + C["x"]))
    r = rows[VF["cur"]]; files = vf_files(r); VF["view"] %= max(1, len(files))
    o.append(sep("%s  (%s, run %s)%s" % (r["name"], r["setup"], r["run"], "  reworked" if vf_reworked(r) else ""), W))
    for lab, txt in (("state", r["state"]), ("filed", r["filed"])):
        w = textwrap.wrap(txt, W - 9) or ["-"]
        o += [C["b"] + "%-7s" % lab + C["x"] + "  " + w[0]] + ["         " + x for x in w[1:4]]
    o.append("files    " + "  ".join(("\033[7m%d %s\033[0m" if j == VF["view"] and C["x"] else "%d %s") % (j + 1, lab)
                                     for j, (lab, _) in enumerate(files)))
    lab, path = files[VF["view"]]
    body = open(path, errors="replace").read().split("\n")
    h = max(3, Hh - len(o) - 6)
    VF["scroll"] = max(0, min(VF["scroll"], max(0, len(body) - h)))
    o.append(sep("%s  %s%s" % (lab, path, "  (line %d of %d)" % (VF["scroll"] + 1, len(body)) if len(body) > h else ""), W))
    o += (body[VF["scroll"]:VF["scroll"] + h] + [""] * h)[:h]
    o.append(C["d"] + "j/k pack   1-9 / v file   PgUp/PgDn scroll   r rework (Qwen, unit bugdesk-review)   "
             "x set aside   u show set-aside   Esc monitor" + C["x"])
    o.append(C["y"] + VF["msg"] + C["x"] if VF["msg"] else "")
    return [_cut(x, W) for x in o[:Hh - 2]]


def verify_key(k):
    rows = vf_rows(); n = len(rows)
    if k == "\033": goto("monitor"); return
    if k == "u": VF["show_all"] = not VF["show_all"]; vf_rows(force=True); return
    if not n: return
    r = rows[min(VF["cur"], n - 1)]
    if k in ("j", "\033[B"): VF["cur"] = min(n - 1, VF["cur"] + 1); VF["view"] = VF["scroll"] = 0
    elif k in ("k", "\033[A"): VF["cur"] = max(0, VF["cur"] - 1); VF["view"] = VF["scroll"] = 0
    elif k == "v": VF["view"] += 1; VF["scroll"] = 0
    elif k.isdigit() and k != "0": VF["view"] = int(k) - 1; VF["scroll"] = 0
    elif k == "\033[6~": VF["scroll"] += 20
    elif k == "\033[5~": VF["scroll"] = max(0, VF["scroll"] - 20)
    elif k in ("r", "R"):
        if vf_reworked(r) and k == "r":
            VF["msg"] = "%s was reworked once already: R reworks it again" % r["name"]; return
        import bugdesk_review as RV
        why = RV.start(["rework", r["setup"], r["name"]] + (["--force"] if k == "R" else []))
        VF["msg"] = why or "rework of %s started (unit %s): the monitor shows its loops, a notice comes when it is verified" % (
            r["name"], RV.UNIT)
    elif k == "x":
        h = vf_handled() | {"%s:%s" % (r["run"], r["name"])}
        json.dump(sorted(h), open(VF_HANDLED, "w")); VF["msg"] = "set aside: %s (u shows it)" % r["name"]; vf_rows(force=True)


# ---------------------------------------------------------------- file viewer
# USER 2026-12-07: a click on a file link (OSC 8: reports, cards, batch links, chat files) opens it in the desk itself,
# with the files that go with it: the report, how it was verified (evidence, rejection, rework, the judge's log, the
# programs it names, the run report), the card, the filed docs/bugs copy.  Esc / q goes back.
LINKS = []        # (row, first column, last column, path) of the links on the screen just drawn, 1-based
LINKGROUP = {}    # realpath -> [(label, path)]: files a link belongs with (a batch task's report, prompt, finding)
VW = {"on": False, "files": [], "view": 0, "scroll": 0, "title": "", "cache": None}
_OSC = re.compile(r"(\033\[[0-9;]*m|\033\]8;[^;\033]*;[^\033]*\033\\)")
TREE = os.path.expanduser("~/repos/yasos.zig/libs/tinycc")


def scan_links(lines):
    """where the OSC 8 links of the drawn lines are, so that a click finds its file"""
    import urllib.parse
    LINKS.clear()
    for y, l in enumerate(lines, 1):
        col, cur = 0, None
        for tok in _OSC.split(l):
            if tok.startswith("\033]8;"):
                if cur and col >= cur[0]: LINKS.append((y, cur[0], col, cur[1]))
                url = tok[4:-2].split(";", 1)[1]
                cur = (col + 1, urllib.parse.unquote(url[7:])) if url.startswith("file://") else None
            elif not tok.startswith("\033"):
                col += len(tok)
        if cur and col >= cur[0]: LINKS.append((y, cur[0], col, cur[1]))


def related(p):
    """[(label, path)]: the file clicked first, then what goes with it"""
    p = os.path.realpath(p); d, base = os.path.dirname(p), os.path.basename(p)
    out, seen = [], set()
    def add(lab, f):
        if f and os.path.isfile(f) and os.path.realpath(f) not in seen and len(out) < 24:
            seen.add(os.path.realpath(f)); out.append((lab, f))
    add(base, p)
    for lab, f in LINKGROUP.get(p, []): add(lab, f)
    # a local review loop (fsec/<setup>/<task>): the report and its verification
    for f, lab in (("report.md", "report"), ("report.evidence.md", "evidence"), ("report.rejected.md", "rejected"),
                   ("rework.report.md", "rework report"), ("rework.md", "rework"), ("paths.md", "paths"), ("dedup.md", "dedup")):
        add(lab, os.path.join(d, f))
    if "/fsec/" in d:
        add("judge log", d + ".log"); add("judge log r3", d + ".r3.log")
        task = os.path.basename(d)
        for f in sorted(glob.glob(TREE + "/docs/review/local/*.md"), reverse=True)[:12]:
            try:
                if task in open(f, errors="replace").read(): add("run report", f); break
            except OSError: pass
    if p.endswith(".md"):   # the programs the report names, and its filed copy in docs/bugs
        try: t = open(p, errors="replace").read()
        except OSError: t = ""
        for n in list(dict.fromkeys(re.findall(r"([\w.-]+\.(?:c|tir))\b", t)))[:6]:
            add("out/" + n, os.path.join(d, "out", n)); add(n, os.path.join(d, n))
        add("docs/bugs", os.path.join(TREE, "docs/bugs", base))
    add("card", os.path.join(d, "card.md"))
    for f in sorted(glob.glob(d + "/*.md")) if not d.endswith("/docs/bugs") else []:   # the other reports of the same review
        if os.path.basename(f) not in ("code.md", "TASK.md", "candidates.md"): add(os.path.basename(f)[:-3], f)
    return out


def open_view(path):
    if VW["on"] and any(os.path.realpath(f) == os.path.realpath(path) for _, f in VW["files"]):
        VW["view"] = next(i for i, (_, f) in enumerate(VW["files"]) if os.path.realpath(f) == os.path.realpath(path))
        VW["scroll"] = 0; return
    files = related(path)
    if not files: return
    d = os.path.dirname(os.path.realpath(path))
    VW.update(on=True, files=files, view=0, scroll=0, title="/".join(d.split("/")[-2:]), cache=None)


def view_lines(path, W):
    """the file as coloured rows of at most W columns: markdown rendered, code highlighted, blank lines kept"""
    try: st = os.stat(path); key = (path, st.st_mtime, st.st_size, W)
    except OSError: return [C["r"] + "cannot read " + path + C["x"]]
    if VW["cache"] and VW["cache"][0] == key: return VW["cache"][1]
    try: text = open(path, errors="replace").read()
    except OSError as e: return [C["r"] + str(e) + C["x"]]
    rows = []
    if path.endswith(".md"):
        chunks, cur, fence = [], [], False   # paragraphs, a ``` block whole: md() drops blank lines
        for ln in text.split("\n"):
            if re.match(r"\s*```", ln): fence = not fence
            if not ln.strip() and not fence:
                if cur: chunks.append(cur); cur = []
                continue
            cur.append(ln)
        if cur: chunks.append(cur)
        for i, ch in enumerate(chunks):
            if i: rows.append("")
            for segs, code in md("\n".join(ch), ""):
                rows += wrap(segs, W, code)
    else:
        for segs in hl(text, fname=path if path.endswith((".c", ".h", ".py", ".sh", ".json", ".tir")) else "x.txt"):
            rows += wrap(segs, W, True) or [""]
    VW["cache"] = (key, rows)
    return rows


def viewer_screen():
    W, Hh = shutil.get_terminal_size((150, 45))
    files = VW["files"]; VW["view"] %= max(1, len(files))
    lab, path = files[VW["view"]]
    bar = []
    for j, (l, f) in enumerate(files):
        t = "%d %s" % (j + 1, l)
        bar.append(("\033[7m" + (link(f, t) or t) + C["x"]) if j == VW["view"] and C["x"] else (link(f, t) or t))
    o = [sep("view: %s" % VW["title"], W)]
    # the file bar may take more than one row: break it between entries
    row, n = "", 0
    for b, (j, (l, _)) in zip(bar, enumerate(files)):
        w = len("%d %s" % (j + 1, l)) + 2
        if n and n + w > W: o.append(row); row, n = "", 0
        row += b + "  "; n += w
    o.append(row)
    body = view_lines(path, W)
    h = max(3, Hh - len(o) - 6)
    VW["scroll"] = max(0, min(VW["scroll"], max(0, len(body) - h)))
    VW["page"] = h
    o.append(sep("%s  %s%s" % (lab, path, "  (lines %d-%d of %d)" % (VW["scroll"] + 1, min(len(body), VW["scroll"] + h), len(body))
                                         if len(body) > h else ""), W))
    o += (body[VW["scroll"]:VW["scroll"] + h] + [""] * h)[:h]
    o.append(C["d"] + "j/k line   space/PgDn PgUp/b page   g/G top/end   Tab/l/h or 1-9 or a click: file   Esc/q back" + C["x"])
    return [_cut(x, W) for x in o[:Hh - 2]]


def viewer_key(k):
    n = len(VW["files"]); page = max(1, VW.get("page", 20) - 2)
    if k in ("\033", "q"): VW["on"] = False
    elif k in ("j", "\033[B", "\r", "\n"): VW["scroll"] += 1
    elif k in ("k", "\033[A"): VW["scroll"] = max(0, VW["scroll"] - 1)
    elif k in (" ", "\033[6~"): VW["scroll"] += page
    elif k in ("b", "\033[5~"): VW["scroll"] = max(0, VW["scroll"] - page)
    elif k == "g": VW["scroll"] = 0
    elif k == "G": VW["scroll"] = 10 ** 9
    elif k in ("\t", "l", "\033[C"): VW["view"] = (VW["view"] + 1) % n; VW["scroll"] = 0
    elif k in ("h", "\033[D", "\033[Z"): VW["view"] = (VW["view"] - 1) % n; VW["scroll"] = 0
    elif k.isdigit() and k != "0" and int(k) <= n: VW["view"] = int(k) - 1; VW["scroll"] = 0


import bugdesk_cloud as CL
SC = {"on": False, "buf": "", "msg": ""}


def schedule(text):
    """'PROVIDER N [risk] [family]' from the schedule line -> bugdesk_cloud.add in a thread (packs take a while)"""
    import threading
    w = text.split()
    try:
        prov = CL.provider(w[0]); n = int(w[1]); risk = w[2] if len(w) > 2 else "low"; fam = w[3] if len(w) > 3 else None
    except (IndexError, ValueError, SystemExit) as e:
        SC["msg"] = "schedule: PROVIDER N [risk] [family], PROVIDER one of %s (%s)" % (", ".join(CL.PROVIDERS), e or "?"); return
    SC["msg"] = "making %d %s pack(s) for %s ..." % (n, risk, prov)
    def go():
        try:
            new = CL.add(prov, n, risk, fam)
            SC["msg"] = "queued for %s: %s" % (prov, ", ".join(new) or "nothing (every candidate pack overlaps one in a sandbox)")
        except BaseException as e:
            SC["msg"] = "schedule failed: %s" % str(e).strip().splitlines()[-1:]
    threading.Thread(target=go, daemon=True).start()


def help_screen():
    """USER 2026-12-06: 'h' (F1 in the chat, where h is text) shows every key and command"""
    W, Hh = shutil.get_terminal_size((150, 45))
    import bugdesk_review as RV
    o = [C["b"] + "Bug desk: help" + C["x"] + "   " + C["d"] + "Esc back to the monitor" + C["x"], "",
         C["b"] + "tabs" + C["x"] + "  F1 monitor   F2 bugfix   F3 AI chat   F4 help   F5 verify   (everywhere, the chat too); outside the chat also",
         "  b bugfix   c AI chat   h help   q quit (the runs go on);  a click on the tab bar picks a tab, the wheel scrolls",
         "  (the mouse belongs to the desk: Shift+drag selects text in most terminals)",
         "  notices (red: an incomplete pack, a rejected report, no commit; green: a run verified and committed) stay",
         "  under the tabs until seen: n (outside the chat) marks them seen, a click opens their packs in F5 verify",
         "  a click on a file link (a report, a function's card, a loop's name, report.md, batch report/prompt/finding)",
         "  opens it here with the files that go with it: evidence, rejection, rework, judge log, its programs, run report,",
         "  card, the filed docs/bugs copy; Tab/1-9/click picks a file, j/k space/b scroll, Esc/q back", "",
         C["b"] + "verify" + C["x"] + " (F5: the packs the verifier did not accept, from docs/review/local/*.md)",
         "  j/k a pack, 1-9 or v its files (each loop's report, the rejected one, the verifier's reason, evidence, card),",
         "  r rework it (2 more coder rounds with the verifier's reasons, then verified again), R once more, x set aside", "",
         C["b"] + "monitor" + C["x"] + " (batches, the fix queue, local reviews and their live streams)",
         "  local review: the run's progress (packs reviewed / verified, hits, time); each pack of the run is a row of",
         "     'reviews and fixes' (model 'local SETUP'): queued, review (its loop and round), reviewed, waits, verify,",
         "     rework, verified, incompl.; a click on the function opens its report / paths with the verification",
         "  s  schedule cloud reviews: PROVIDER N [risk] [family] (glm, minimax) makes N group packs and queues them;",
         "     runner unit bugdesk-cloud, usage limits wait for the reset; finished packs wait for Opus review",
         "     (docs/review/cloud.md); CLI: bugdesk_cloud.py; a triage batch: /triage, then /review glm|minimax", "",
         C["b"] + "bugfix mode" + C["x"] + " (open docs/bugs reports -> the fix queue; the runner starts a batch when the card is free)",
         "  j/k up/down  PgUp/PgDn move   space mark   a mark all shown   u unmark   f filter   Enter queue the marked",
         "  d drop the last queued   r reload", "",
         C["b"] + "AI chat" + C["x"] + " (service bugdesk-ai; one model on the card, released after %d min idle)" % (AI.IDLE // 60),
         "  Tab plan <-> implement   Enter send   PgUp/PgDn scroll   Esc back to the monitor",
         "  plan: talk with the plan model; a path, docs/bugs slug or loop name in the text attaches it",
         "  implement: an opencode agent with the implement model carries out the last plan in a new worktree", ""]
    o += ["  " + l for l in AI.HELP.splitlines()]
    o += ["", C["b"] + "review setups" + C["x"] + " (/setups for how each works)"]
    for n, x in RV.SETUPS.items():
        roles = "%s -> %s" % (x["analyst"], x["coder"]) if x["analyst"] else x["coder"] + " alone"
        o.append("  %-11s %-26s %s" % (n + ("*" if n == RV.DEFAULT else ""), roles, x["found"].split(".")[0].replace("\n", " ")))
    o += ["", C["d"] + "files: ~/.cache/tinycc-review/chat (talk, service.log), fsec/<setup>/<task> (review loops), "
          "fsec/bugdesk-review.log, triage/*.md|.list" + C["x"]]
    return [_cut(x, W) for x in o[:Hh - 1]]


def handle(k):
    if k.startswith("\033[<"): return mouse(k)
    if k in FKEYS: goto(TABS[FKEYS[k]][0]); return
    if VW["on"]: return viewer_key(k)
    if CH["on"]: return chat_key(k)
    if VF["on"] and k not in ("q", "h", "?", "c", "b", "n"): return verify_key(k)
    if SC["on"]:
        if k == "\033": SC.update(on=False, buf="")
        elif k in ("\r", "\n"): SC["on"] = False; schedule(SC["buf"]); SC["buf"] = ""
        elif k in ("\x7f", "\b"): SC["buf"] = SC["buf"][:-1]
        elif len(k) == 1 and k.isprintable(): SC["buf"] += k
        return
    if k == "s" and tab() == "monitor": SC.update(on=True, buf="", msg=""); return
    if k == "q": raise KeyboardInterrupt
    if k == "n":
        import bugdesk_verify as BV; BV.seen_all(); return
    if k in ("h", "?"): goto("help"); return
    if k == "c": goto("chat"); return
    if k == "b": goto("monitor" if BF["on"] else "bugfix"); return
    if HELP_ON["on"]:
        if k == "\033": goto("monitor")
        return
    if not BF["on"]: return
    rows = bf_rows(); n = len(rows); page = max(1, shutil.get_terminal_size((150, 45))[1] - 30)
    if k in ("j", "\033[B"): BF["cur"] = min(n - 1, BF["cur"] + 1)
    elif k in ("k", "\033[A"): BF["cur"] = max(0, BF["cur"] - 1)
    elif k == "\033[6~": BF["cur"] = min(n - 1, BF["cur"] + page)
    elif k == "\033[5~": BF["cur"] = max(0, BF["cur"] - page)
    elif k == " " and n:
        s = rows[BF["cur"]]["slug"]; BF["marked"] ^= {s}; BF["cur"] = min(n - 1, BF["cur"] + 1)
    elif k == "a": BF["marked"] |= {x["slug"] for x in rows}
    elif k == "u": BF["marked"].clear()
    elif k == "f": BF["filter"] = (BF["filter"] + 1) % len(FILTERS); BF["cur"] = 0
    elif k == "r": BF["t"] = 0; BF["msg"] = "reloaded"
    elif k == "d":
        x = q_drop_last(); BF["msg"] = "dropped queued #%d" % x["id"] if x else "nothing queued"
    elif k in ("\r", "\n"):
        sl = [x["slug"] for x in BF["rows"] if x["slug"] in BF["marked"]]
        if not sl: BF["msg"] = "nothing marked (space marks a report)"; return
        i = q_add(sl); BF["marked"].clear()
        BF["msg"] = "queued #%d: %d reports; the runner starts it when no batch runs and the card is free" % (i, len(sl))


def keys(timeout):
    import select
    r, _, _ = select.select([sys.stdin], [], [], timeout)
    if not r: return []
    data = os.read(sys.stdin.fileno(), 256).decode(errors="replace"); out, i = [], 0
    while i < len(data):
        if data[i] == "\033" and data[i + 1:i + 2] == "[":
            j = i + 2
            while j < len(data) and not (data[j].isalpha() or data[j] == "~"): j += 1
            out.append(data[i:j + 1]); i = j + 1
        elif data[i] == "\033" and data[i + 1:i + 2] == "O" and i + 2 < len(data):   # SS3: F1-F4 (\033OP = F1)
            out.append(data[i:i + 3]); i += 3
        else:
            out.append(data[i]); i += 1
    return out


def draw(o):
    scan_links(o)
    sys.stdout.write("\033[H" + "\033[K\n".join(o) + "\033[K\033[J"); sys.stdout.flush()


if "--runner" in sys.argv:
    sys.exit(runner())
if "--once" in sys.argv:
    RC.update(v=rc_compute(), t=time.time())
    print("\n".join(help_screen() if "--help-screen" in sys.argv else chat_screen() if "--chat" in sys.argv else bugfix_screen() if "--bugfix" in sys.argv else verify_screen() if "--verify" in sys.argv else screen())); sys.exit(0)
tty_in = sys.stdin.isatty()
if tty_in:
    import termios, tty
    fd = sys.stdin.fileno(); saved = termios.tcgetattr(fd); tty.setcbreak(fd); sys.stdout.write("\033[?25l\033[?1000h\033[?1006h")   # mouse: clicks + wheel, SGR reports
try:
    while True:
        W, Hh = shutil.get_terminal_size((150, 45))
        o = {"help": help_screen, "chat": chat_screen, "bugfix": bugfix_screen, "verify": verify_screen, "monitor": screen, "view": viewer_screen}[tab()]()
        nb = notice_bar(W)   # USER 2026-12-06: the verifier's notices, on every tab until seen
        if tab() != "chat": o = o[:Hh - 2 - len(nb)]   # the chat leaves the bar its line itself (its input line is the last)
        else: o = o[len(nb):]
        draw([tab_bar(W)] + nb + o)
        if not tty_in: time.sleep(2); continue
        for k in keys(0.5 if CH["on"] else 2):
            handle(k)
except KeyboardInterrupt: pass
finally:
    if tty_in: termios.tcsetattr(fd, termios.TCSADRAIN, saved); sys.stdout.write("\033[?1006l\033[?1000l\033[?25h\n")

