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
import calendar, contextlib, datetime, json, os, re, shlex, shutil, sys, threading, time, glob, subprocess, urllib.parse
from collections import deque
sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import bugdesk_config as CFG
import bugdesk_engine as host
if __name__ == "__main__": CFG.require()
B = CFG.CACHE; V = ("hit", "irexec", "o0", "same", "missed", "unclean", "rejected", "error")
FN = ("setif_window_fuse", "dce_unreachable", "umaal_try")
ALL = "--all" in sys.argv
OLD = "--old" in sys.argv   # without it only round 2 (Qwen4 IQ4_XS / Q8 vs Qwen3.8-Flash-Next) is shown
_WAKE_R, _WAKE_W = os.pipe()
os.set_blocking(_WAKE_R, False); os.set_blocking(_WAKE_W, False)
def _wake():
    """Wake the main loop select() when a background refresh finishes."""
    try: os.write(_WAKE_W, b"1")
    except OSError: pass
_CACHE_LOCK = threading.RLock()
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
_TIMES = {}
_TIME_LOG_RE = re.compile(r"(start|end) (\S+) (\d\d:\d\d:\d\d)")
def times(d):
    p = "%s/%s/run.log" % (B, d)
    try:
        st = os.stat(p); key = (st.st_mtime, st.st_size)
    except OSError: return {}
    with _CACHE_LOCK:
        hit = _TIMES.get(d)
        if hit and hit[0] == key: return hit[1]
    r = {}
    try: L = open(p, errors="replace").read().split("\n")
    except OSError: return r
    rc = ""
    for l in L:
        m = _TIME_LOG_RE.match(l)
        if l.startswith("rc "): rc = l[3:]
        if m and m[1] == "start": r[m[2]] = {}   # a rerun under the same name drops the old run's end
        if m: r.setdefault(m[2], {})[m[1]] = m[3]; m[1] == "end" and r[m[2]].update(rc=rc)
    with _CACHE_LOCK:
        _TIMES[d] = (key, r)
    return r
_PROCS = {"t": 0.0, "v": [], "comms": set(), "oc_cwd": set(), "entries": []}
def _proc_snap():
    """Snapshot /proc pids, comms, cmdlines, and opencode cwds at most once per 2 s."""
    now = time.time()
    with _CACHE_LOCK:
        if now - _PROCS["t"] <= 2 and _PROCS["t"] > 0:
            return _PROCS
    v, comms, oc_cwd, entries = [], set(), set(), []
    try:
        with os.scandir("/proc") as it:
            for e in it:
                if not e.name.isdigit(): continue
                p = "/proc/" + e.name
                try:
                    with open(p + "/comm", "rb") as fc:
                        comm = fc.read().decode(errors="replace").strip()
                    with open(p + "/cmdline", "rb") as fa:
                        args = fa.read().replace(b"\0", b" ").decode(errors="replace")
                except OSError:
                    continue
                v.append(args)
                if comm: comms.add(comm)
                entries.append((e.name, comm, args))
                if comm == "opencode":
                    try: oc_cwd.add(os.path.realpath(os.readlink(p + "/cwd")))
                    except OSError: pass
    except OSError:
        pass
    with _CACHE_LOCK:
        _PROCS.update(t=time.time(), v=v, comms=comms, oc_cwd=oc_cwd, entries=entries)
        return _PROCS
def procs():
    """cmdlines of all processes, read once per refresh"""
    return _proc_snap()["v"]
def proc_comms():
    """Process comm names from the shared /proc snapshot."""
    return _proc_snap()["comms"]
def opencode_cwds():
    """Resolved working directories of running opencode processes."""
    return _proc_snap()["oc_cwd"]
EFF = r"\b(minimal|low|medium|high|xhigh|max)\b"
_EFF_REASON_RE = re.compile(r"--reasoning-effort (\w+)")
_EFF_ARG_RE = re.compile(r"[\w.-]#" + EFF + "|--effort " + EFF)
_BY_LINE_RE = re.compile(r"^- by:(.*)$", re.M)
_BY_EFF_RE = re.compile(r"\(" + EFF)
_EFF_CARD_CACHE = {}
_EFF_RUN1_CACHE = {}
def effort(d, n, run, card):
    """USER 2026-12-04: the reasoning level of a run: the live command line, else the card's by: line"""
    if run:
        for c in procs():
            if "llama-server" in c and d == "local":
                m = _EFF_REASON_RE.search(c)
                if m: return m[1]
            if n in c and ("#" in c or "--effort" in c):
                m = _EFF_ARG_RE.search(c)
                if m: return m[1] or m[2]
    try:
        cmt = os.stat(card).st_mtime
        hit = _EFF_CARD_CACHE.get(card)
        if hit and hit[0] == cmt:
            res = hit[1]
        else:
            by = _BY_LINE_RE.search(open(card, errors="replace").read())
            m = by and _BY_EFF_RE.search(by[1])
            res = m[1] if m else None
            _EFF_CARD_CACHE[card] = (cmt, res)
        if res: return res
    except OSError:
        pass
    r1 = "%s/%s/run1" % (B, d)
    try:
        rmt = os.stat(r1).st_mtime
        hit = _EFF_RUN1_CACHE.get(r1)
        if hit and hit[0] == rmt:
            return hit[1]
        rs = open(r1, errors="replace").read()   # the sandbox's default
        m = _EFF_ARG_RE.search(rs)
        res = (m[1] or m[2]) if m else "-"
        _EFF_RUN1_CACHE[r1] = (rmt, res)
        return res
    except OSError: return "-"
def secs(s): h, m, x = map(int, s.split(":")); return h * 3600 + m * 60 + x
memo = {}
_SCAN_V_RE = re.compile(r'(?:"|\\+n)(%s) +([\w.-]+\.c)' % "|".join(V))
_SCAN_CODEX_RE = re.compile(r"\b(%s) +[\w.-]+\.c .*" % "|".join(V))
_SCAN_MCODE_RE = re.compile(r"\\b(%s) +[\w.-]+\.c .*" % "|".join(V))
_SCAN_JUDGE_RE = re.compile(r"^(%s) +[\w.-]+\.c" % "|".join(V), re.M)
_DATE_EPOCH = {}
def _iso_local_hms(ts):
    if len(ts) < 19: return ""
    day = ts[:10]
    ep0 = _DATE_EPOCH.get(day)
    if ep0 is None:
        try: ep0 = calendar.timegm(time.strptime(day, "%Y-%m-%d"))
        except ValueError: return ""
        _DATE_EPOCH[day] = ep0
    try:
        ep = ep0 + int(ts[11:13]) * 3600 + int(ts[14:16]) * 60 + int(ts[17:19])
        return time.strftime("%T", time.localtime(ep))
    except ValueError:
        return ""
def scan(f, kimi):
    """tokens, verdicts and the last events of one run; read again only when the file grew"""
    try: key = os.path.getsize(f)
    except OSError: return None
    wire_files = ()
    wire_sig = ()
    if kimi:
        wire_files = tuple(glob.glob("%s/%s/home/sessions/wd_%s_*/*/agents/main/wire.jsonl" % (B, kimi, os.path.basename(f)[:-6])))
        wire_sig = tuple((w, os.path.getmtime(w), os.path.getsize(w)) for w in wire_files if os.path.exists(w))
    mkey = (key, wire_sig) if kimi else key
    if f in memo and memo[f][0] == mkey: return memo[f][1]
    s = dict(steps=0, fresh=0, cache=0, out=0, ctx=0, v={}, ev=[], think=0, st0=None, tool_ms=0, cx=[])
    ev = deque(maxlen=60)
    for l in open(f, errors="replace"):
        if ".c" in l:
            for m in _SCAN_V_RE.finditer(l): s["v"][m[2]] = m[1]
        try: d = json.loads(l)
        except ValueError: continue
        if kimi:
            t = ""
            if d.get("role") == "assistant":
                s["steps"] += 1
                if d.get("content"): ev.append((t, "says", d["content"] if isinstance(d["content"], str) else str(d["content"])))
                for c in d.get("tool_calls") or []: ev.append((t, "does", c["function"]["name"] + " " + c["function"]["arguments"]))
            continue
        if d.get("type") in ("thread.started", "turn.started", "turn.completed", "item.started", "item.completed", "turn.failed"):  # codex exec --json
            t = ""; i = d.get("item") or {}
            if d["type"] == "turn.completed":
                u = d.get("usage") or {}; c = u.get("cached_input_tokens", 0); s["cache"] += c; s["fresh"] += u.get("input_tokens", 0) - c; s["out"] += u.get("output_tokens", 0)
            elif d["type"] == "item.completed" and i.get("type") == "agent_message": ev.append((t, "says", i.get("text") or ""))
            elif d["type"] == "item.completed" and i.get("type") == "command_execution":
                s["steps"] += 1; ev.append((t, "does", i.get("command") or ""))
                ao = i.get("aggregated_output") or ""
                if ".c" in ao:
                    m = _SCAN_CODEX_RE.search(ao)
                    if m: ev.append((t, "judge", m[0]))
            continue
        if "schemaVersion" in d:  # mcode
            t = time.strftime("%T", time.localtime(d.get("timestampMs", 0) / 1000)); i = d.get("item") or {}
            if d["type"] == "turn.completed":
                u = d.get("usage") or {}; s["fresh"] += u.get("inputTokens", 0); s["cache"] += u.get("cacheReadTokens", 0); s["out"] += u.get("outputTokens", 0)
            elif d["type"] == "item.completed" and i.get("type") == "agent_message": ev.append((t, "says", i.get("content") or ""))
            elif d["type"] == "item.completed" and i.get("type") == "tool_call":
                c = i["toolCall"]; s["steps"] += 1; q = c.get("input") or {}
                ev.append((t, "does", (q.get("description") or "") + " " + str(q.get("code") or q.get("command") or q)))
                o = json.dumps(c.get("output"), ensure_ascii=False)
                if ".c" in o:
                    m = _SCAN_MCODE_RE.search(o)
                    if m: ev.append((t, "judge", m[0]))
            continue
        if "session_id" in d:   # claude -p --output-format stream-json (Claude Code headless sessions)
            m = d.get("message") or {}
            dt = d.get("type")
            if dt == "assistant":
                u = m.get("usage") or {}
                if m.get("id") not in s.setdefault("mids", set()):   # one message comes as one record per content block
                    s["mids"].add(m.get("id")); s["steps"] += 1
                    s["fresh"] += u.get("input_tokens", 0) + u.get("cache_creation_input_tokens", 0); s["cache"] += u.get("cache_read_input_tokens", 0)
                    s["out"] += u.get("output_tokens", 0); s["ctx"] = u.get("input_tokens", 0) + u.get("cache_creation_input_tokens", 0) + u.get("cache_read_input_tokens", 0); s["cx"].append(s["ctx"])
                cs = m.get("content") or []
                if cs:
                    t = _iso_local_hms(d.get("timestamp") or "")
                    for c in cs:
                        ct = c.get("type")
                        if ct == "text": ev.append((t, "says", c.get("text", "")))
                        elif ct == "thinking" and c.get("thinking"): ev.append((t, "thinks", c["thinking"][-400:]))
                        elif ct == "tool_use":
                            i = c.get("input") or {}; ev.append((t, "does", c.get("name", "") + " " + str(i.get("command") or i.get("file_path") or i.get("pattern") or i)))
            elif dt == "user":
                mc = m.get("content")
                if isinstance(mc, list):
                    t = None
                    for c in mc:
                        o = (c.get("content") or "") if isinstance(c, dict) else ""
                        o = o if isinstance(o, str) else " ".join(x.get("text", "") for x in o if isinstance(x, dict))
                        if ".c" in o and _SCAN_JUDGE_RE.search(o):
                            if t is None: t = _iso_local_hms(d.get("timestamp") or "")
                            ev.append((t, "judge", o))
            continue
        p = d.get("part") or {}; k = d.get("type")
        if k == "step_start":
            s["st0"] = d.get("timestamp"); s["tool_ms"] = 0
        elif k == "step_finish":
            u = p["tokens"]; s["steps"] += 1; s["fresh"] += u["input"]; s["cache"] += u["cache"]["read"]; s["out"] += u["output"] + u["reasoning"]
            s["ctx"] = u["input"] + u["cache"]["read"]; s["think"] += u["reasoning"]; s["cx"].append(s["ctx"])
            if s["st0"] and d.get("timestamp"):
                t = time.strftime("%T", time.localtime(d.get("timestamp", 0) / 1000))
                step = (d["timestamp"] - s["st0"]) / 1000
                ev.append((t, "thinks", "step %d: generated %d tok (thinking + answer%s), step %.1f s, tools %.1f s, context %s" % (
                    s["steps"], u["reasoning"] + u["output"], ", %d of it thinking" % u["reasoning"] if u["reasoning"] else "", step, s["tool_ms"] / 1000, hm(s["ctx"]))))
        elif k == "text":
            t = time.strftime("%T", time.localtime(d.get("timestamp", 0) / 1000))
            ev.append((t, "says", p.get("text", "")))
        elif k == "reasoning" and p.get("text"):
            t = time.strftime("%T", time.localtime(d.get("timestamp", 0) / 1000))
            ev.append((t, "thinks", p["text"][-400:]))
        elif k == "tool_use":
            t = time.strftime("%T", time.localtime(d.get("timestamp", 0) / 1000))
            q = p.get("state") or {}; i = q.get("input") or {}; tm = q.get("time") or {}
            ms = (tm.get("end") or 0) - (tm.get("start") or 0) if tm.get("end") else 0; s["tool_ms"] += max(0, ms)
            ev.append((t, "does", "[%5.1f s] " % (ms / 1000) + p.get("tool", "") + " " + str(i.get("command") or i.get("filePath") or i.get("path") or i)))
            o = str(q.get("output") or "")
            if ".c" in o and _SCAN_JUDGE_RE.search(o): ev.append((t, "judge", o))
    s["ev"] = list(ev)
    if kimi:
        for w in wire_files:
            u = [json.loads(l).get("usage") or {} for l in open(w) if '"usage.record"' in l or '"type":"usage' in l]
            if len(u) < 2: continue
            s["fresh"] = sum(x.get("inputOther", 0) for x in u); s["cache"] = sum(x.get("inputCacheRead", 0) for x in u); s["out"] = sum(x.get("output", 0) for x in u)
            s["ctx"] = u[-1].get("inputOther", 0) + u[-1].get("inputCacheRead", 0); s["cx"] = [x.get("inputOther", 0) + x.get("inputCacheRead", 0) for x in u]; s["cr"] = [x.get("inputCacheRead", 0) for x in u]
    memo[f] = (mkey, s); return s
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
GPU_CHOICES = tuple((g["key"], g["label"]) for g in CFG.gpus())
if len(GPU_CHOICES) > 1:
    GPU_CHOICES += ((",".join(k for k, _ in GPU_CHOICES), "+".join(k.upper() for k, _ in GPU_CHOICES)),)
GPU_LABELS = {g["key"]: g["label"] for g in CFG.gpus()}


def parse_gpus(val=None):
    if not val:
        return ["7900"]
    parts = [x.strip().lower() for x in re.split(r"[,+\s]+", val) if x.strip()] if isinstance(val, str) else [
        str(x).strip().lower() for x in val if str(x).strip()]
    out = []
    for p in parts:
        if p in ("both", "all", "2x", "2xgpu"):
            for g in ("7900", "b50"):
                if g not in out: out.append(g)
        elif p in ("7900", "7900xtx", "amd"):
            if "7900" not in out: out.append("7900")
        elif p in ("b50", "intel", "intel-b50"):
            if "b50" not in out: out.append("b50")
    return out or ["7900"]


def fmt_gpus(val=None):
    gs = parse_gpus(val)
    if gs == ["7900", "b50"] or gs == ["b50", "7900"]:
        return "7900+B50"
    return "+".join(GPU_LABELS.get(g, g) for g in gs)


_GPU_CACHE = {"t": 0.0, "v": ""}
_XE_IDLE_PREV = {}   # card -> (ts, idle_ms)


def _xe_vram_used(slot):
    uid = os.getuid()
    clients = {}
    try:
        with os.scandir("/proc") as it:
            for e in it:
                if not e.name.isdigit(): continue
                try:
                    if e.stat().st_uid != uid: continue
                    with os.scandir(e.path + "/fd") as fds:
                        for fd in fds:
                            try: tgt = os.readlink(fd.path)
                            except OSError: continue
                            if "/dev/dri/" not in tgt: continue
                            txt = open(e.path + "/fdinfo/" + fd.name, errors="replace").read(1024)
                            if ("drm-pdev:\t" + slot) not in txt: continue
                            cid = re.search(r"drm-client-id:\s*(\d+)", txt)
                            vram = re.search(r"drm-resident-vram0:\s*(\d+)\s*(KiB|MiB)?", txt) or re.search(
                                r"drm-total-vram0:\s*(\d+)\s*(KiB|MiB)?", txt)
                            if cid and vram:
                                mul = 1024 if vram[2] == "KiB" else (1048576 if vram[2] == "MiB" else 1)
                                clients[cid[1]] = int(vram[1]) * mul
                except OSError:
                    continue
    except OSError:
        pass
    return sum(clients.values())


def _xe_vram_total(dev):
    try:
        bars = []
        for l in open(dev + "/resource"):
            ps = l.split()
            if len(ps) >= 2:
                a, b = int(ps[0], 16), int(ps[1], 16)
                if b > a: bars.append(b - a + 1)
        return max(bars) if bars else 0
    except OSError:
        return 0


def _xe_busy(card, dev):
    p = dev + "/tile0/gt0/gtidle/idle_residency_ms"
    try:
        cur = int(open(p).read())
    except OSError:
        return 0
    now = time.monotonic()
    prev = _XE_IDLE_PREV.get(card)
    if prev is None and "--once" in sys.argv:
        time.sleep(0.05)
        try:
            cur2 = int(open(p).read())
            _XE_IDLE_PREV[card] = (time.monotonic(), cur2)
            dt_ms = max(1.0, (_XE_IDLE_PREV[card][0] - now) * 1000.0)
            return max(0, min(100, round(100.0 * (1.0 - (cur2 - cur) / dt_ms))))
        except OSError:
            return 0
    _XE_IDLE_PREV[card] = (now, cur)
    if prev is None:
        try:
            st = open(dev + "/tile0/gt0/gtidle/idle_status").read().strip()
            return 100 if st == "gt-c0" else 0
        except OSError:
            return 0
    dt_ms = (now - prev[0]) * 1000.0
    if dt_ms < 50: return 0
    return max(0, min(100, round(100.0 * (1.0 - (cur - prev[1]) / dt_ms))))


def _drm_cards():
    cards = []
    for u in sorted(glob.glob("/sys/class/drm/card[0-9]/device/uevent")):
        dev = os.path.dirname(u); card = os.path.basename(os.path.dirname(dev))
        try: txt = open(u).read()
        except OSError: continue
        drv = (re.search(r"^DRIVER=(\S+)", txt, re.M) or [None, ""])[1]
        pci = ((re.search(r"^PCI_ID=(\S+)", txt, re.M) or [None, ""])[1]).upper()
        slot = (re.search(r"^PCI_SLOT_NAME=(\S+)", txt, re.M) or [None, ""])[1]
        known = [(n, g) for n, g in enumerate(CFG.gpus()) if g.get("pci", "").upper() == pci]
        order, key, label = (known[0][0], known[0][1]["key"], known[0][1]["label"]) if known else (len(CFG.gpus()), card, card)
        cards.append((order, key, label, card, dev, drv, slot))
    return sorted(cards)


def gpu():
    now = time.time()
    with _CACHE_LOCK:
        if now - _GPU_CACHE["t"] <= 1.5 and _GPU_CACHE["t"] > 0:
            return _GPU_CACHE["v"]
    r = []
    for _, _, label, card, dev, drv, slot in _drm_cards():
        if drv == "amdgpu" and os.path.exists(dev + "/mem_info_vram_used"):
            g = lambda n: int(open(dev + "/" + n).read())
            r.append("%s %d%% %.1f/%.1f GB" % (label, g("gpu_busy_percent"), g("mem_info_vram_used") / 1e9, g("mem_info_vram_total") / 1e9))
        elif drv == "xe":
            busy = _xe_busy(card, dev)
            used = _xe_vram_used(slot) if slot else 0
            tot = _xe_vram_total(dev)
            r.append("%s %d%% %.1f/%.1f GB" % (label, busy, used / 1e9, tot / 1e9))
    m = dict(re.findall(r"(\w+): +(\d+)", open("/proc/meminfo").read()))
    res = "   ".join(r) + "   RAM free %.0f GB   load %s" % (int(m["MemAvailable"]) / 1e6, open("/proc/loadavg").read().split()[0])
    if host.remote():
        res = "LLM host: %s   |   here: %s" % (host.query("gpu", 5.0, "unreachable"), res.strip())
    with _CACHE_LOCK:
        _GPU_CACHE.update(t=time.time(), v=res)
    return res
_UNITS = {"t": 0.0, "v": set()}
def active_units(force=False):
    """Active systemd --user service unit names (cached for 2 s)."""
    now = time.time()
    with _CACHE_LOCK:
        if not force and now - _UNITS["t"] <= 2 and _UNITS["t"] > 0:
            return _UNITS["v"]
    out = subprocess.run(["systemctl", "--user", "list-units", "--type=service", "--state=active", "--plain",
                          "--no-legend", "--full"], capture_output=True, text=True).stdout
    units = set()
    for l in out.splitlines():
        parts = l.split()
        if parts: units.add(parts[0].removesuffix(".service"))
    if host.remote():   # the engines run there
        units |= {u for u in host.query("units", 3.0, []) if u in host.ENGINE_UNITS}
    with _CACHE_LOCK:
        _UNITS.update(t=time.time(), v=units)
        return units
def invalidate_units():
    with _CACHE_LOCK: _UNITS["t"] = 0.0
def unit_active(u):
    return u in active_units()


FSEC = B + "/fsec"; FSEC_MODELS = (("bolt", "Nemotron Bolt"), ("super", "Nemotron Super"), ("muse", "Muse Glimmer"),
                                    ("exp2", "exp2 Bolt>FlashN"), ("next35", "exp3 Next>35B"),
                                    ("bolt35", "exp3 Bolt>35B"), ("next35-l2", "exp3 Next>35B L2"),
                                    ("bolt35-l2", "exp3 Bolt>35B L2"))
def fsec_live():
    """decode progress of the trial's llama-server on :8199 (only when it is ours)"""
    try:
        import urllib.request
        sl = json.load(urllib.request.urlopen("http://127.0.0.1:%d/slots" % CFG.PORT_LLAMA, timeout=0.5))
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
        for sl in json.load(urllib.request.urlopen("http://127.0.0.1:%d/slots" % CFG.PORT_LLAMA, timeout=0.5)) or []:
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
    act = {}
    for u in sorted(active_units()):
        if not u.startswith(("fsec-", "bugdesk-review")) or u.endswith("-llama"): continue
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


_LOOP_CACHE = {}
def loop_state(d, act):
    """one review loop fsec/<setup>/<task>: st (its state), col, done, early (no coder log yet), v (verdict counts),
    e (minutes), tok (per-round tokens), rep (report / evidence links)"""
    variant = d.split("/")[-2]; lg = d + ".log"; r3 = d + ".r3.log"
    def _st(p):
        try: s = os.stat(p); return (s.st_mtime, s.st_size)
        except OSError: return None
    lg_st, r3_st, code_st = _st(lg), _st(r3), _st(d + "/code.md")
    paths_ex = os.path.exists(d + "/paths.md")
    rep_st, ev_st = _st(d + "/report.md"), _st(d + "/report.evidence.md")
    ckey = (bool(act), lg_st, r3_st, code_st, paths_ex, rep_st, ev_st, bool(C["x"]))
    hit = _LOOP_CACHE.get(d)
    now = time.time()
    if hit and hit[0] == ckey:
        base, t0, lg_mt, stopped, rounds_n, is_judging = hit[1]
        res = dict(base)
        if base["early"]:
            res["e"] = (now - t0) / 60
        else:
            if not stopped: res["e"] = (now - t0) / 60
            if is_judging and lg_mt is not None:
                res["st"] = "judging r%d %.0fs" % (rounds_n, now - lg_mt)
        return res
    R = open(lg, errors="replace").read().split("\n") if lg_st else []
    if r3_st: R += open(r3, errors="replace").read().split("\n")   # exp2 round 3
    t0 = code_st[0] if code_st else now
    rep = ""
    if rep_st: rep = "  " + C["g"] + link(d + "/report.md", "report.md %dB" % rep_st[1]) + C["x"]
    elif ev_st: rep = "  " + C["d"] + link(d + "/report.evidence.md", "evidence") + C["x"]
    x = dict(done=False, early=True, v={k: 0 for k in V}, e=(now - t0) / 60, tok="", rep=rep)
    # 2026-12-06: a loop of a stopped run kept "analyst writes the paths" and a growing clock; with no review unit
    # active nothing writes it, so it is stopped
    if not R and variant not in ("bolt", "super", "muse") and not paths_ex:
        res = dict(x, st="stopped before the paths" if not act else "analyst writes the paths", col=C["r"] if not act else C["y"])
        _LOOP_CACHE[d] = (ckey, (res, t0, None, False, 0, False))
        return res
    if not R:
        res = dict(x, st="paths ready, stopped before the coder" if not act else "paths ready, coder queued", col=C["r"] if not act else C["d"])
        _LOOP_CACHE[d] = (ckey, (res, t0, None, False, 0, False))
        return res
    rounds = [l for l in R if re.match(r"r\d+: \d+ s", l)]
    v = {k: sum(1 for l in R if l.startswith(k + " ") or l.startswith(k + "\t")) for k in V}
    last = next((l for l in reversed(R) if l.strip()), "")
    jm = re.match(r"judge r(\d+):", last)
    done = bool(jm and int(jm.group(1)) >= 2)
    is_judging = False
    lg_mt = lg_st[0] if lg_st else now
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
        is_judging = True
        st = "judging r%d %.0fs" % (len(rounds), now - lg_mt)   # nothing is written while the judge runs
    elif not rounds: st = "r1 thinking"
    else: st = "r%d thinking" % (len(rounds) + 1)
    stopped = done or st.endswith("no programs") or st.startswith("stopped")   # the clock stops with the loop
    e = ((lg_mt if stopped else now) - t0) / 60
    tok = "  ".join("%s %ss out %s %st/s" % (m[0], m[1], hm(int(m[3])), m[4])
                    for m in (mm.groups() for mm in (re.match(r"(r\d+): (\d+) s, prompt (\d+) out (\d+) \((\d+) tok/s\), finish (\w+)", l) for l in rounds) if mm))
    col = C["g"] if done else C["r"] if st.endswith("no programs") else C["y"]
    rs = [mm for mm in (re.match(r"r\d+: (\d+) s, prompt (\d+) out (\d+)", l) for l in rounds) if mm]
    sums = dict(rounds=len(rs), secs=sum(int(m[1]) for m in rs), prompt=sum(int(m[2]) for m in rs),
                out=sum(int(m[3]) for m in rs), last_prompt=int(rs[-1][2]) if rs else 0)
    res = dict(x, early=False, st=st, col=col, done=done, v=v, e=e, tok=tok, sums=sums)
    _LOOP_CACHE[d] = (ckey, (res, t0, lg_mt, stopped, len(rounds), is_judging))
    return res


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


def son55_verify_rows(W=150, clr=0):
    """USER 2026-12-07: the verification of the Claude Code (Sonnet) packs (bugdesk_sonnet.py, unit bugdesk-sonnet):
    queued / pack N of M and its step / done, from fsec/bugdesk-sonnet.log"""
    lg = FSEC + "/bugdesk-sonnet.log"
    if not os.path.exists(lg): return []
    act = unit_active("bugdesk-sonnet")
    if not act and (time.time() - os.path.getmtime(lg) > GONE or (clr and os.path.getmtime(lg) <= clr)): return []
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


_LR_LOG_CACHE = {}
def _read_nonempty_lines(lg):
    try:
        st = os.stat(lg); key = (st.st_mtime, st.st_size)
    except OSError: return None, []
    hit = _LR_LOG_CACHE.get(lg)
    if hit and hit[0] == key: return key, hit[1]
    L = [l for l in open(lg, errors="replace").read().split("\n") if l.strip()]
    _LR_LOG_CACHE[lg] = (key, L)
    return key, L


def lr_task_rows():
    """USER 2026-12-07: the packs of the current local review runs as rows of "reviews and fixes": (running, end, line)"""
    out = []
    actd = fsec_active()
    for unit, lg in (("bugdesk-review", FSEC + "/bugdesk-review.log"), ("bugdesk-review-grp", FSEC + "/grp-review.log")):
        if not os.path.exists(lg): continue
        act = unit in actd
        lg_mt = os.path.getmtime(lg)
        if not act and time.time() - lg_mt > GONE: continue
        _, L = _read_nonempty_lines(lg)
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
            out.append((busy, lg_mt, line))
    return out


def fsec_rows(W=150, N=12, clr=0):
    """USER 2026-12-05: the local review trial and the experiments after it (exp2-exp9, stage 3 reports). The rows are
    found, not listed: every loop dir fsec/<variant>/<task> of the last 12 h, the newest N."""
    actd = fsec_active(); act = list(actd)
    logs = [FSEC + "/" + x for x in FSEC_UNITS.values() if os.path.exists(FSEC + "/" + x)]
    log = next((actd[u] for u in reversed(act) if actd[u]), None) if act else (max(logs, key=os.path.getmtime) if logs else None)
    if not act and (not log or time.time() - os.path.getmtime(log) > 43200): return []
    if clr and not act and (not log or os.path.getmtime(log) <= clr) and not any(os.path.exists(d + ".log") and os.path.getmtime(d + ".log") > clr for d in fsec_loops()):
        return []
    _, L = _read_nonempty_lines(log) if log else (None, [])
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
    if vs_i is None and act and pk_i >= 0:   # a verifier without progress lines: the hits of the last pack, then verifier
        hi = max((i for i, l in enumerate(L) if re.search(r": \d+ hits?$", l)), default=-1)
        if hi > pk_i and any(("Qwen4" in l or "Flash-Next" in l) for l in L[hi:]) and not any(" verify: " in l for l in L[hi:]):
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
        vlab = "verify (flash-next)" if any("flash-next" in l for l in V_) else "verify (qwen4-q8)"
        if fin:
            if time.time() - os.path.getmtime(log) < 43200:
                warn_ = "incomplete/rejected" in fin or "not committed" in fin
                vrow = "%-22s %s%-12s%s %s" % (vlab, C["y"] if warn_ else C["g"], "done", C["x"],
                                                fin.split("verify: ", 1)[-1])
        elif act:
            rw = re.search(r"verify \d+/\d+ \S+: rework", lastv)
            vrow = "%-22s %s%-12s%s %s  %s  %s" % (vlab, C["y"], "rework (coder)" if rw else "verifying", C["x"], el, lastv,
                                                  live if rw else "")
        else:
            vrow = "%-22s %s%-12s%s %s" % (vlab, C["r"], "stopped", C["x"], lastv)
    # USER 2026-12-07: the packs of the current run are rows of "reviews and fixes" (lr_task_rows); here only the
    # run's progress, and the loops of the last 12 h that belong to no run the log shows
    run = lr_run(L, bool(act), log) if L else None
    if run: out.append(lr_progress(run, W))
    mine = {n for p in (run or {}).get("packs", []) for n in [p["name"]]}
    # USER 2026-12-08: old loops leave this window GONE seconds after their last write (--all keeps them)
    fresh = lambda d: ALL or (os.path.exists(d + ".log") and time.time() - os.path.getmtime(d + ".log") < GONE and (not clr or os.path.getmtime(d + ".log") > clr))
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
    mt = _run_meta(r)
    gpu_tag = mt.get("gpu")
    if os.path.exists(r + "/strata.log"):
        try:
            if "flash-next" in (json.load(open(r + "/result.json")).get("model") or ""): return "FlashN"
        except (OSError, ValueError): pass
        return "B50" if gpu_tag == "b50" else "StrataQ8"
    return "B50" if gpu_tag == "b50" else "Qwen4"


def _read_json_dict(path):
    """Read a JSON object from path, returning None if missing, unreadable, or malformed."""
    try:
        with open(path) as fh:
            d = json.load(fh)
        return d if isinstance(d, dict) else None
    except (OSError, ValueError):
        return None


_RUN_META_CACHE = {}
def _run_meta(r):
    for f in (r + "/meta.json", r + "/result.json"):
        try: st = os.stat(f); key = (f, st.st_mtime, st.st_size)
        except OSError: continue
        hit = _RUN_META_CACHE.get(f)
        if hit and hit[0] == key: return hit[1]
        try:
            d = json.load(open(f))
            _RUN_META_CACHE[f] = (key, d)
            return d
        except (OSError, ValueError):
            pass
    return {}


def _run_gpu_label(r, batch_gpus=None):
    mt = _run_meta(r)
    g = mt.get("gpu")
    if g in GPU_LABELS:
        return GPU_LABELS[g]
    sl = r + "/strata.log"
    if os.path.exists(sl):
        try:
            head = open(sl, errors="replace").read(2048)
            if "level_zero" in head or "B50" in head or "strata-q4lite-sycl" in head:
                return "B50"
        except OSError:
            pass
        return "7900 XTX"
    if r.endswith("-fn") or mt.get("backend") in ("strata", "llama", "router") or os.path.exists(r + "/requests.jsonl"):
        return "7900 XTX"
    if batch_gpus and len(batch_gpus) == 1 and os.path.exists(r + "/work"):
        return GPU_LABELS.get(batch_gpus[0], batch_gpus[0])
    return ""


def llama_logs():
    return sorted(glob.glob((CFG.BENCH_WORK + "/q4/llama-qwen4-*.log")) + glob.glob((CFG.CACHE + "/local/llama-*.log"))
                  + glob.glob((CFG.BENCH_WORK + "/batches/*/llama.log")), key=os.path.getmtime)


_CFG_CACHE = {}
def _read_cfg_cached(p):
    try: st = os.stat(p); key = (st.st_mtime, st.st_size)
    except OSError: return {}
    hit = _CFG_CACHE.get(p)
    if hit and hit[0] == key: return hit[1]
    try: d = json.load(open(p))
    except (OSError, ValueError): d = {}
    _CFG_CACHE[p] = (key, d)
    return d


def _proc_fd1_log(pid):
    """If process `pid`'s stdout (fd 1) points to a regular file (not /dev/null or a pipe), return its path."""
    if not pid:
        return ""
    try:
        tgt = os.readlink("/proc/%s/fd/1" % pid)
    except OSError:
        return ""
    if tgt.startswith("/") and tgt != "/dev/null" and os.path.isfile(tgt):
        return tgt
    return ""


def _log_tail(logp, n=10):
    """Return the last `n` non-empty lines from `logp` (handling CR progress updates)."""
    if not logp or not os.path.isfile(logp):
        return []
    try:
        with open(logp, "rb") as fh:
            sz = fh.seek(0, 2)
            fh.seek(max(0, sz - 16384))
            raw = fh.read().decode("utf-8", "replace")
    except OSError:
        return []
    lines = []
    for ln in raw.splitlines():
        if "\r" in ln:
            ln = ln.rsplit("\r", 1)[-1]
        if ln.strip():
            lines.append(ln.rstrip())
    return lines[-n:]


def _gpu_servers():
    """Active strata / llama-server instances across GPUs: [{kind, gpu, port, cfg_path, cfg, ctx, log, pid}]."""
    if host.remote():
        return host.query("servers", 3.0, [])
    srvs = []
    seen_ports = set()
    for pid, comm, args in _proc_snap()["entries"]:
        # the commands that start a server name it too (LLAMA_BIN=.../llama-server in bench-go's shell): not servers
        if comm in ("systemd-run", "bash", "sh", "timeout"): continue
        if "serve/server.py" in args and "--config " in args:
            mc = re.search(r"--config\s+(\S+)", args)
            mp = re.search(r"--port\s+(\d+)", args)
            cfg_p = mc[1] if mc else ""
            cfg = _read_cfg_cached(cfg_p) if cfg_p else {}
            port = int(mp[1]) if mp else int(cfg.get("port") or CFG.PORT_STRATA)
            if port in seen_ports: continue
            seen_ports.add(port)
            be = (cfg.get("backend") or "").lower()
            gpu_id = "b50" if (be == "sycl" or "b50" in cfg_p.lower() or port == CFG.PORT_STRATA_B50) else "7900"
            a = cfg.get("args") or []
            ctx = next((a[i + 1] for i, x in enumerate(a) if x in ("--max-context", "--max-ctx", "--ctx") and i + 1 < len(a)), "?")
            log_p = _proc_fd1_log(pid)
            if not log_p:
                unit_log = "%s/strata-strata-%s.log" % (CFG.BENCH_WORK, "b50" if gpu_id == "b50" else "bench")
                cfg_log = cfg.get("log") or ""
                log_p = unit_log if os.path.isfile(unit_log) and (not os.path.isfile(cfg_log) or os.path.getmtime(unit_log) >= os.path.getmtime(cfg_log)) else cfg_log
            srvs.append({"kind": "strata", "gpu": gpu_id, "port": port, "cfg_path": cfg_p, "cfg": cfg,
                         "model": cfg.get("model_name") or "strata", "ctx": ctx, "log": log_p, "pid": pid})
        elif comm == "llama-server" and "--models-preset" not in args:
            mp = re.search(r"--port\s+(\d+)", args)
            port = int(mp[1]) if mp else 8080
            if port == 8089 or port in seen_ports: continue
            seen_ports.add(port)
            md = re.search(r"--device\s+(\S+)", args)
            dev = (md[1] if md else "").lower()
            gpu_id = "b50" if ("b50" in dev or dev == "vulkan0") else "7900"
            ma = re.search(r"--alias\s+(\S+)", args)
            log_p = _proc_fd1_log(pid)
            if not log_p:
                ll = llama_logs()
                log_p = ll[-1] if ll else ""
            mm = re.search(r"(?:^|\s)(?:-m|--model)\s+(\S+)", args)
            mx = re.search(r"(?:^|\s)(?:-c|--ctx-size)\s+(\d+)", args)
            srvs.append({"kind": "llama", "gpu": gpu_id, "port": port, "cfg_path": "", "cfg": {},
                         "model": ma[1] if ma else os.path.basename(mm[1]).removesuffix(".gguf") if mm else "llama-server",
                         "ctx": mx[1] if mx else "?", "log": log_p, "pid": pid})
    srvs.sort(key=lambda s: (0 if s["gpu"] == "7900" else 1 if s["gpu"] == "b50" else 2, s["port"]))
    return srvs


def _server_loading(srv):
    """True while a running Strata or llama-server has not yet opened its serving /metrics or /health endpoint."""
    if not srv:
        return False
    port = srv.get("port")
    if srv.get("kind") == "strata":
        return _http_json("http://127.0.0.1:%d/metrics" % port) is None
    h = _http_json("http://127.0.0.1:%d/health" % port)
    return h is None or h.get("status") not in (None, "ok")


def _server_loading_line(srv):
    """Latest non-empty line from `srv["log"]` while the server is starting/loading."""
    for ln in reversed(_log_tail(srv.get("log"), 6)):
        s = ln.strip()
        if s and not s.startswith("[strata] stopped"):
            return s
    return ""


_HTTP_JSON_CACHE = {}
def _http_json(url, timeout=0.35):
    now = time.time()
    hit = _HTTP_JSON_CACHE.get(url)
    if hit and now - hit[0] < 1.5: return hit[1]
    try:
        import urllib.request
        v = json.load(urllib.request.urlopen(url, timeout=timeout))
    except Exception:
        v = None
    _HTTP_JSON_CACHE[url] = (now, v)
    return v


def _strata_cfg_path():
    for s in _gpu_servers():
        if s["kind"] == "strata" and s["cfg_path"] and os.path.exists(s["cfg_path"]):
            return s["cfg_path"]
    found = CFG.strata_configs()
    return next((p for p in found if os.path.exists(p)), found[-1] if found else "")


def _judge_live(bname=None):
    """Live state of judge_llm (Strata direct): {active, batch, label, task, strata, mtime}."""
    T = (CFG.BENCH_WORK + "/")
    jl = T + "judge-strata.log"
    streams = [T + "judge/runs/%s/stream.txt" % bname] if bname else glob.glob(T + "judge/runs/*/stream.txt")
    streams = [s for s in streams if os.path.exists(s)]
    sf = max(streams, key=os.path.getmtime) if streams else None
    jl_mt = os.path.getmtime(jl) if os.path.exists(jl) else 0
    sf_mt = os.path.getmtime(sf) if sf else 0
    now = time.time()
    rq = glob.glob(T + "*/runs/*/requests.jsonl") + glob.glob(T + "*/runs/*/strata.log")
    rq_mt = max((os.path.getmtime(p) for p in rq), default=0)
    sb_act = unit_active("strata-bench")
    jl_fresh = jl_mt > 0 and (now - jl_mt < 600) and jl_mt >= rq_mt
    sf_fresh = sf_mt > 0 and (now - sf_mt < 600) and sf_mt >= rq_mt
    if bname:   # this batch's judge only: another batch's approve must not light up every session
        own = re.compile(r"\bbatch\.py (approve|go)\b.*(?<![\w-])%s(?![\w-])" % re.escape(bname))
        active = sf_fresh or (any(own.search(c) for c in procs()) and jl_fresh)
    else:
        active = (sb_act and jl_fresh) or (any(re.search(r"\bbatch\.py (approve|go)\b", c) for c in procs()) and (jl_fresh or sf_fresh))
    strata_txt = ""
    if jl_mt > 0 and now - jl_mt < 600:
        try:
            with open(jl, "rb") as f:
                f.seek(max(0, os.path.getsize(jl) - 8192)); tail = f.read().decode(errors="replace").splitlines()
            last = next((l for l in reversed(tail) if l.startswith("[strata]")), "")
            strata_txt = last[len("[strata] "):].strip()
        except OSError:
            pass
    label, task = "", ""
    if sf:
        try:
            with open(sf, "rb") as f:
                f.seek(max(0, os.path.getsize(sf) - 16384)); raw = f.read().decode(errors="replace")
            hs = re.findall(r"\x01H\d\d:\d\d:\d\d\s+([^\n]+)", raw)
            if hs:
                label = hs[-1].strip()
                m = re.search(r"\b(?:approve|size)\s+(\S+)", label)
                if m: task = m[1]
        except OSError:
            pass
    return {"active": active, "batch": os.path.basename(os.path.dirname(sf)) if sf else "",
            "kind": "size" if "size" in label else "approve",
            "label": label, "task": task, "strata": strata_txt, "mtime": max(jl_mt, sf_mt)}


def _strata_server_lines(srv, multi=False):
    """Status line(s) for one running Strata server, from /metrics (live + totals + last req), fallback requests.jsonl."""
    port = srv["port"]; glabel = GPU_LABELS.get(srv["gpu"], srv["gpu"])
    m = _http_json("http://127.0.0.1:%d/metrics" % port)
    eng = (m or {}).get("engine") or {}
    name = eng.get("model") or srv["model"]
    ctx = eng.get("max_context") or srv["ctx"]
    ctx_s = hm(int(ctx)) if str(ctx).isdigit() else str(ctx)
    head = "%s[%s :%d] %s%s ctx %s" % (C["b"], glabel, port, name, C["x"], ctx_s)
    if srv["gpu"] == "7900":
        jv = _judge_live()
        if jv["active"] and jv["strata"]:
            who = (" (%s)" % jv["task"]) if jv["task"] else ""
            return [head + "  " + C["y"] + "judge" + who + C["x"] + "  " + jv["strata"][:140]]
    if m:
        reqs = m.get("requests") or []
        tot = m.get("totals") or {}
        live = m.get("live") or {}
        parts = [head]
        if reqs:
            L = max(reqs, key=lambda x: x.get("time") or 0)
            pr = L.get("prompt_read") or L.get("prompt_tokens") or 0
            pms = L.get("prompt_ms") or 0
            pps = (pr / (pms / 1000.0)) if pms else 0
            out_n = L.get("output_tokens") or 0
            gts = L.get("decode_tok_s") or ((out_n / (L["decode_ms"] / 1000.0)) if L.get("decode_ms") else 0)
            parts.append("last: pp %d @%.0f tg %d @%.1f ctx %s" % (
                pr, pps, out_n, gts, hm(L.get("prompt_tokens") or 0)))
        if tot.get("requests"):
            pt = tot.get("prompt_tokens") or 0; pms = tot.get("prompt_ms") or 0
            ot = tot.get("output_tokens") or 0; dms = tot.get("decode_ms") or 0
            da, do = tot.get("drafts_accepted") or 0, tot.get("drafts_offered") or 0
            parts.append("tot: pp %s @%.0f tg %s @%.1f dft %d/%d (%.0f%%)" % (
                hm(pt), pt / max(1e-9, pms / 1000.0), hm(ot), ot / max(1e-9, dms / 1000.0), da, do, 100 * da / max(1, do)))
        st = live.get("state")
        live_txt = ""
        if st and st != "idle":
            if live.get("generated"):
                live_txt = "gen %d tok @ %.1f t/s" % (live["generated"], live.get("tok_s") or live.get("tok_s_mean") or 0)
            elif live.get("prompt_total"):
                live_txt = "prefill %s/%s tok" % (hm(live.get("prompt_read") or 0), hm(live["prompt_total"]))
            else:
                live_txt = str(st)
        line = "  ".join(parts)
        if live_txt:
            if multi:   # right after the name: at the end a narrow screen cut it off
                return ["  ".join([head, C["y"] + "[" + live_txt + "]" + C["x"]] + parts[1:])]
            return [line, C["y"] + "  generating now: " + live_txt + C["x"]]
        return [line]
    load_ln = _server_loading_line(srv)
    if load_ln:
        if multi:
            return [head + "  " + C["y"] + "loading: " + load_ln[:110] + C["x"]]
        return [head, C["y"] + "  loading: " + load_ln[:140] + C["x"]]
    # fallback: matching requests.jsonl
    rq = sorted((f for f in glob.glob((CFG.BENCH_WORK + "/*/runs/*/requests.jsonl"))
                 if os.path.exists(os.path.dirname(f) + "/strata.log") and (_run_meta(os.path.dirname(f)).get("gpu") or "7900") == srv["gpu"]),
                key=os.path.getmtime)
    if rq and time.time() - os.path.getmtime(rq[-1]) < 3600:
        t = []
        for l in open(rq[-1], errors="replace"):
            try: x = json.loads(l).get("timings")
            except ValueError: continue
            if x: t.append(x)
        if t:
            g = lambda k: sum(x.get(k) or 0 for x in t); L = t[-1]
            head += "  run %s  last: pp %d @ %.0f t/s, tg %d @ %.1f t/s, ctx %s" % (
                rq[-1].split("/")[-4] + "/" + rq[-1].split("/")[-2],
                L.get("prompt_n") or 0, L.get("prompt_per_second") or 0, L.get("predicted_n") or 0, L.get("predicted_per_second") or 0,
                hm((L.get("prompt_n") or 0) + (L.get("cache_n") or 0)))
            head += "   total: pp %s @ %.0f t/s, tg %s @ %.1f t/s, drafts %d/%d (%.0f%%)" % (
                hm(g("prompt_n")), g("prompt_n") / max(1e-9, g("prompt_ms") / 1000),
                hm(g("predicted_n")), g("predicted_n") / max(1e-9, g("predicted_ms") / 1000),
                g("draft_n_accepted"), g("draft_n"), 100 * g("draft_n_accepted") / max(1, g("draft_n")))
    return [head]


def strata_stats():
    srvs = [s for s in _gpu_servers() if s["kind"] == "strata"]
    if not srvs:
        cfg = _read_cfg_cached(_strata_cfg_path())
        a = cfg.get("args") or []
        ctx = next((a[i + 1] for i, x in enumerate(a) if x in ("--max-context", "--max-ctx", "--ctx") and i + 1 < len(a)), "?")
        return [C["b"] + "strata-bench " + cfg.get("model_name", "strata") + C["x"] + "  context %s" % ctx]
    out = []
    for s in srvs:
        out.extend(_strata_server_lines(s, multi=len(srvs) > 1))
    return out


def engine_stats():
    srvs = _gpu_servers()
    if not srvs:
        if unit_active("llama-bench"):
            return llama_stats()
        if unit_active("strata-bench") or _judge_live().get("active"):
            return strata_stats()
        return [C["d"] + "no llama-bench / strata-bench running" + C["x"]]
    out = []
    multi = len(srvs) > 1
    for s in srvs:
        if s["kind"] == "strata":
            out.extend(_strata_server_lines(s, multi=multi))
        else:
            out.extend(llama_stats(s))
            out.extend(_llama_session_rows(s))
    return out


def _lane_runs(g):
    """USER 2026-12-22: the fix runs that work on GPU g now, oldest first, as [(task, run dir)]: with a two-slot
    llama-server (Glimmer -np 2, lanes 7900 + 7900b; both write gpu 7900 in meta.json) these are session 1 and 2"""
    out = []
    for lbl, d in active_runs():
        if (_run_meta(d) or {}).get("gpu") != g:
            continue
        try: t0 = os.path.getmtime(d + "/meta.json")
        except OSError: t0 = 0
        out.append((t0, lbl.split("/")[0], d))
    # the lane names the session where batch.out tells it (7900 = session 1, 7900b = 2, as in the batch table); else start order
    bd = _active_batch_dir()
    lanes = _task_lanes(_log_tail(bd + "/batch.out", 400)) if bd else {}
    rank = lambda x: {"7900": 0, "7900b": 1}.get(lanes.get(x[1]), 0.5)
    return [(t, d) for _, t, d in sorted(out, key=lambda x: (rank(x), x[0]))]


def _last_request(rd):
    for l in reversed(_log_tail(rd + "/requests.jsonl", 3)):
        try: return json.loads(l)
        except ValueError: continue
    return {}


def _llama_session_rows(srv):
    """USER 2026-12-22: one row per session of a multi-slot llama-server: the task, its own totals (requests.jsonl) and,
    while a slot works for it, what that slot does now (/slots, matched to the run by prompt size)"""
    slots = [s for s in (_http_json("http://127.0.0.1:%d/slots" % srv["port"]) or []) if isinstance(s, dict)]
    runs = _lane_runs(srv["gpu"]) if len(slots) >= 2 else []
    if not runs:
        return []
    last = {d: _last_request(d) for _, d in runs}
    now = {}
    for sl in slots:
        if not sl.get("is_processing"):
            continue
        nt = sl.get("next_token"); nt = nt[0] if isinstance(nt, list) and nt else nt if isinstance(nt, dict) else {}
        state = ("gen %d tok" % nt["n_decoded"]) if nt.get("n_decoded") else "prefill %s/%s" % (
            hm((sl.get("n_prompt_tokens_cache") or 0) + (sl.get("n_prompt_tokens_processed") or 0)), hm(sl.get("n_prompt_tokens") or 0))
        free = [d for _, d in runs if d not in now]
        if free:   # the run whose last request is closest below this prompt: the prompt only grows
            np_ = sl.get("n_prompt_tokens") or 0
            d = min(free, key=lambda d: abs(np_ - ((last[d].get("usage") or {}).get("total_tokens") or 0)))
            now[d] = state
    rows = []
    for i, (task, d) in enumerate(runs, 1):
        rs = _req_stats(d) or {}
        lt = last[d].get("timings") or {}
        row = "  %ssession %d%s %s" % (C["b"], i, C["x"], task[:24])
        if d in now:
            row += C["y"] + "  [" + now[d] + "]" + C["x"]
        if rs:
            row += "  last: pp %d @%.0f tg %d @%.1f  tot: %d req, ctx %s, pp @%.0f tg @%.1f, cache %.0f%%, dft %.0f%%" % (
                lt.get("prompt_n") or 0, lt.get("prompt_per_second") or 0, lt.get("predicted_n") or 0,
                lt.get("predicted_per_second") or 0, rs["reqs"], hm(rs["ctx"][-1]) if rs.get("ctx") else "?",
                rs.get("pp_tps") or 0, rs.get("tg_tps") or 0, rs.get("hit_pct") or 0, rs.get("dft_pct") or 0)
        rows.append(row)
    return rows


def llama_events(since=0):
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
            if since and at <= since:
                cur = {}; continue
            ev.append((time.strftime("%T", time.localtime(at)), "Qwen4 llama", "llama", "prompt +%d tok in %.1f s (%.0f t/s), generated %d tok in %.1f s (%.1f t/s), drafts %s/%s (%.0f%%)" % (
                cur.get("pt", 0), cur.get("pms", 0) / 1000, cur.get("pps", 0), cur.get("gt", 0), cur.get("gms", 0) / 1000, cur.get("gts", 0), m[2], m[3], 100 * float(m[1]))))
            cur = {}
    return ev[-60:]
def _llama_live(port):
    """What the llama-server on `port` does now, from /slots: "" when idle or not known"""
    for sl in _http_json("http://127.0.0.1:%d/slots" % port) or []:
        if isinstance(sl, dict) and sl.get("is_processing"):
            nt = sl.get("next_token"); nt = nt[0] if isinstance(nt, list) and nt else nt if isinstance(nt, dict) else {}
            if nt.get("n_decoded"): return "gen %d tok" % nt["n_decoded"]
            return "prefill %s/%s tok" % (hm((sl.get("n_prompt_tokens_cache") or 0) + (sl.get("n_prompt_tokens_processed") or 0)),
                                          hm(sl.get("n_prompt_tokens") or 0))
    return ""


def llama_stats(srv=None):
    """The rows of one llama-server.  srv (from _gpu_servers): its own log; the newest log of the known places can belong
    to an old run, and then the server had no row at all (2026-12-21, Glimmer under llama_hold)."""
    if not srv and not unit_active("llama-bench"):
        return strata_stats() if unit_active("strata-bench") else [C["d"] + "no llama-bench / strata-bench running" + C["x"]]
    if srv:
        # USER 2026-12-22: -c is split over the slots (-np 2: 2 x 262k, not "524k")
        ns = len(_http_json("http://127.0.0.1:%d/slots" % srv["port"]) or []) if str(srv["ctx"]).isdigit() else 0
        ctx = hm(int(srv["ctx"]) // max(1, ns)) if str(srv["ctx"]).isdigit() else srv["ctx"]
        head = "%s[%s :%d] %s%s ctx %s" % (C["b"], GPU_LABELS.get(srv["gpu"], srv["gpu"]), srv["port"], srv["model"], C["x"],
                                           ("%d x %s" % (ns, ctx)) if ns > 1 else ctx)
        now = _llama_live(srv["port"])
        logs = [srv["log"]] if srv.get("log") and os.path.isfile(srv["log"]) else []
        if not logs: return [head + (C["y"] + "  [" + now + "]" + C["x"] if now else "")]
    else:
        logs = llama_logs(); now = ""
        if not logs or time.time() - os.path.getmtime(logs[-1]) > 3600: return []
        head = C["b"] + "llama-server " + os.path.basename(logs[-1])[6:-4] + C["x"]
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
    if pp[0] == 0 and tg[0] == 0:
        if now: return [head + C["y"] + "  [" + now + "]" + C["x"]]
        tail = _log_tail(logs[-1], 6)
        if srv and not _server_loading(srv): return [head + "  idle"]
        if tail:
            return [head + "  " + C["y"] + "loading: " + tail[-1].strip()[:120] + C["x"]]
    if srv:   # the same short form as a Strata row
        if live: now = "gen %d tok @ %.1f t/s" % live
        return [head + (C["y"] + "  [" + now + "]" + C["x"] if now else "") + "  last: pp %d @%.0f tg %d @%.1f  tot: pp %s @%.0f tg %s @%.1f dft %d/%d (%.0f%%)" % (
            lp[0], lp[1], lt[0], lt[1], hm(pp[0]), pp[0] / max(1e-9, pp[1] / 1000), hm(tg[0]), tg[0] / max(1e-9, tg[1] / 1000),
            acc[0], acc[1], 100 * acc[0] / max(1, acc[1]))]
    return [head +
            "  last request: prefill %d tok @ %.0f t/s, decode %d tok @ %.1f t/s, draft acc %.2f" % (lp[0], lp[1], lt[0], lt[1], last.get("acc", 0)) +
            "   total: prefill %s @ %.0f t/s, decode %s @ %.1f t/s, drafts %d/%d (%.0f%%)" % (hm(pp[0]), pp[0] / max(1e-9, pp[1] / 1000), hm(tg[0]),
            tg[0] / max(1e-9, tg[1] / 1000), acc[0], acc[1], 100 * acc[0] / max(1, acc[1]))] + (
            [C["y"] + "  generating now: %d tok @ %.1f t/s (the run's row moves when this request ends)" % live + C["x"]] if live else [])
# USER 2026-12-06: how many source files still have no review, and how many have a weak one (a card section the
# verifier marked INCOMPLETE).  From scripts/review_list.py, in a thread every RC_EVERY s (ctags over the tree takes ~1 s);
# each change is appended to RC_LOG, so the line also shows the change over the last 24 hours.
RC = {"t": 0, "busy": False, "v": None}
RC_EVERY = 120
RC_LOG = (CFG.CACHE + "/review-coverage.jsonl")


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


def _rc_seed():
    try:
        with open(RC_LOG, "rb") as fh:
            sz = fh.seek(0, 2)
            fh.seek(max(0, sz - 4096))
            lines = [x for x in fh.read().decode(errors="replace").splitlines() if x.strip()]
            if lines: return json.loads(lines[-1])
    except Exception:
        pass
    return None
if "--once" not in sys.argv:
    _rc0 = _rc_seed()
    if _rc0:
        RC["v"] = _rc0
        RC["t"] = time.time() - RC_EVERY + 3   # defer initial ctags/rglob refresh so startup stays instant


def review_coverage_line():
    if time.time() - RC["t"] > RC_EVERY and not RC["busy"]:
        def go():
            try: RC["v"] = rc_compute()
            except Exception as e: RC["v"] = {"err": str(e)[:100]}
            RC["busy"] = False
            _wake()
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


MON_STATE = (CFG.CACHE + "/monitor-state.json")


def mon_load():
    try:
        d = json.load(open(MON_STATE))
        return {"cleared": float(d.get("cleared") or 0), "show_all": False}
    except Exception:
        return {"cleared": 0.0, "show_all": False}


MON = mon_load()


def mon_save():
    try:
        os.makedirs(os.path.dirname(MON_STATE), exist_ok=True)
        tmp = MON_STATE + ".tmp"
        json.dump({"cleared": MON["cleared"]}, open(tmp, "w"))
        os.replace(tmp, MON_STATE)
    except OSError:
        pass


def mon_cleared():
    """Clear timestamp active for the F1 monitor view (0 when showing all or --all)."""
    return 0.0 if (ALL or MON["show_all"]) else MON["cleared"]


_ROW_CACHE = {}
def screen():
    W, H = shutil.get_terminal_size((150, 45)); clr = mon_cleared()
    cinfo = ""
    if MON["cleared"]:
        cinfo = "   " + (C["y"] + "showing cleared (u hides, x re-clears)" if MON["show_all"]
                          else C["d"] + "cleared %s (u shows all)" % time.strftime("%H:%M", time.localtime(MON["cleared"]))) + C["x"]
    o = [C["b"] + "Bug desk  " + time.strftime("%T") + C["x"] + cinfo + "   " + gpu(), review_coverage_line()]
    o.append(C["d"] + "%-14s %-6s %-31s %-8s %6s %5s %6s %6s %5s %6s %5s  %-15s %-26s %s" % ("model", "effort", "function", "state", "min", "steps", "fresh", "cache", "hit%", "output", "t/s", "  ctx  win cmp", "programs judged", "reports") + C["x"])
    now = secs(time.strftime("%T"))
    now_ts = time.time()
    cutoff = max(now_ts - GONE, clr) if clr else (now_ts - GONE)
    rows = []  # (running, end, line); --all shows every run
    for name, d, pre in RUNS:
        T = times(d)
        is_kimi = d.startswith("kimi") and d
        base_d = "%s/%s" % (B, d)
        if not ALL:
            if not T: continue
            cand = [(n[len(pre):], n) for n in sorted(T) if not pre or n.startswith(pre)]
        else:
            try:
                with os.scandir(base_d) as it:
                    dirs = sorted(e.name for e in it if e.is_dir() and (not pre or e.name.startswith(pre)))
            except OSError:
                dirs = []
            cand = [(n[len(pre):], n) for n in dirs if os.path.exists("%s/%s/code.md" % (base_d, n)) or os.path.exists("%s/%s/candidates.md" % (base_d, n))]
        for fn, n in cand:
            t = T.get(n)
            jf = "%s/%s.jsonl" % (base_d, n)
            if not ALL:
                run = "end" not in t
                try: jmt = os.stat(jf).st_mtime
                except OSError: continue
                if not run and jmt <= cutoff: continue
                if not (os.path.exists("%s/%s/code.md" % (base_d, n)) or os.path.exists("%s/%s/candidates.md" % (base_d, n))): continue
            else:
                if not t:
                    rows.append((0, 0, C["d"] + "%-14s %-6s %-31s waiting" % (name, "", fn) + C["x"]))
                    continue
                try: jmt = os.stat(jf).st_mtime
                except OSError:
                    rows.append((0, 0, C["d"] + "%-14s %-6s %-31s waiting" % (name, "", fn) + C["x"]))
                    continue
                run = "end" not in t
            if not run:
                tdir = "%s/%s" % (base_d, n); cardp = tdir + "/card.md"
                try: dmt = os.stat(tdir).st_mtime
                except OSError: dmt = 0
                try: cmt = os.stat(cardp).st_mtime
                except OSError: cmt = 0
                rkey = (jmt, dmt, cmt, t.get("start"), t.get("end"), t.get("rc"), bool(C["x"]))
                chit = _ROW_CACHE.get((d, n))
                if chit and chit[0] == rkey:
                    rows.append((False, jmt, chit[1]))
                    continue
            s = scan(jf, is_kimi)
            if not t or not s:
                if ALL: rows.append((0, 0, C["d"] + "%-14s %-6s %-31s waiting" % (name, "", fn) + C["x"]))
                continue
            e = ((now if run else secs(t["end"])) - secs(t["start"])) % 86400
            st = "running" if run else "done" if t.get("rc") == "0" else "limit" if t.get("rc") == "124" else "failed"
            v = {k: list(s["v"].values()).count(k) for k in V}; vs = " ".join("%s %d" % (k, v[k]) for k in V if v[k]) or "-"; vs = vs if len(vs) <= 26 else vs[:25] + "…"
            sfn = fn.split("__", 1)[-1]; sfn = sfn if len(sfn) <= 31 else sfn[:30] + "…"
            tdir = "%s/%s" % (base_d, n)
            try:
                with os.scandir(tdir) as it:
                    mds = sorted(entry.path for entry in it if entry.name.endswith(".md") and entry.name not in ("card.md", "code.md", "candidates.md", "findings.md", "TASK.md"))
            except OSError:
                mds = []
            rp = [link(x, os.path.basename(x)[:-3]) or os.path.basename(x)[:-3] for x in mds]
            fnl = (link(tdir + "/card.md", sfn) or sfn) + " " * (31 - len(sfn))   # USER 2026-12-07: click: the card
            col = C["y"] if run else C["g"] if st == "done" else C["r"]
            line = "%-14s %-6s %s %s%-8s%s %6.1f %5d %6s %6s %4.0f%% %6s %5.0f  %s %-26s %s" % (name, effort(d, n, run, tdir + "/card.md"), fnl, col, st, C["x"], e / 60, s["steps"], hm(s["fresh"]), hm(s["cache"]),
                100 * s["cache"] / max(1, s["cache"] + s["fresh"]), hm(s["out"]), s["out"] / max(1, e), ctxcol(s, run, d == "local"), vs, ", ".join(rp) or "-")
            if not run:
                _ROW_CACHE[(d, n)] = (rkey, line)
            rows.append((run, jmt, line))
    # bug-fix runs of ~/repos/llm_runner/bench/tinycc_agent of the last 12 hours
    for f in sorted(glob.glob((CFG.BENCH_WORK + "/*/runs/*/opencode.jsonl")), key=os.path.getmtime):
        if time.time() - os.path.getmtime(f) > 43200: continue
        if not OLD and not re.match(r"q4-|Q5$|q(?:[5-9]|\d\d)", os.path.basename(os.path.dirname(f))): continue
        r = os.path.dirname(f); s = scan(f, False); m = re.search(r'"timestamp":(\d+)', open(f).read(4000))
        if not s or not m: continue
        res, gr = r + "/result.json", r + "/grade/grade.json"; b = int(m[1]) / 1000; note = "fixing"
        if os.path.exists(r + "/STOPPED"): continue   # stopped on purpose: not shown
        if os.path.exists(gr):
            g = _read_json_dict(gr); x = os.path.getmtime(res if os.path.exists(res) else gr)
            if g is None:
                st, note = "failed", "empty/invalid grade.json"
            else:
                st = "done"
                nf = len(g.get("new_failures") or [])
                note = "hidden tests %s/%s%s%s" % (g.get("hidden_pass"), g.get("hidden_total"), ", NEW FAILURES %d" % nf if nf else "", "" if g.get("build_ok") else ", DOES NOT BUILD")
                if g.get("commits") == 0: st, note = "failed", note + ", NO COMMIT (out of time?)"
        elif os.path.exists(res): st, x, note = "grading", os.path.getmtime(res), "hidden tests run now"
        else: st, x = ("running", time.time()) if time.time() - os.path.getmtime(f) < 1800 else ("failed", os.path.getmtime(f))
        run = st in ("running", "grading"); e = x - b; col = C["y"] if run else C["g"] if st == "done" else C["r"]; nm = (run_engine(r) + " " + os.path.basename(r))[:14] if re.match(r"q\d+(?:-basefix-\d+)?(-fb|-fn|-refix(?:-fb|-fn)?)?$", os.path.basename(r)) else os.path.basename(r)[:14]
        g_id = _run_meta(r).get("gpu")
        if g_id == "b50" and not nm.startswith("B50"): nm = ("B50 " + os.path.basename(r))[:14]
        rows.append((run, x, "%-14s %-6s %-31s %s%-8s%s %6.1f %5d %6s %6s %4.0f%% %6s %5.0f  %s %s" % (nm, "", "FIX " + r.split("/")[-3], col, st, C["x"], e / 60, s["steps"],
            hm(s["fresh"]), hm(s["cache"]), 100 * s["cache"] / max(1, s["cache"] + s["fresh"]), hm(s["out"]), s["out"] / max(1, e), ctxcol(s, run, True), note)))
    try: rows += lr_task_rows()
    except Exception as e: rows.append((1, time.time(), C["r"] + "local review rows: %s" % str(e)[:120] + C["x"]))
    if not ALL:   # running rows first, then the finished ones of the last GONE seconds, newest first
        rows = [x for x in rows if x[0]] + sorted([x for x in rows if not x[0] and time.time() - x[1] < GONE and (not clr or x[1] > clr)], key=lambda x: -x[1])
    # USER 2026-12-04: every window has a fixed height (a share of the terminal), padded when it has less, so nothing jumps
    fit = lambda L, n: (L + [""] * n)[:n]
    show, title = rows, "reviews and fixes"
    if not ALL and len(rows) > ROWS:   # scroll: one row every 3 s
        k = int(time.time() / 3) % len(rows); show = (rows + rows)[k:k + ROWS]
        title += " (%d, scrolling %d-%d)" % (len(rows), k + 1, (k + ROWS - 1) % len(rows) + 1)
    o = fit(o, 3) + fit([sep(title, W)] + [x[2] for x in show], 1 + (len(show) if ALL else ROWS))
    o = [x if "\033" in x else x[:W] for x in o]
    cl = CL.rows()   # USER 2026-12-06: the cloud review queue (bugdesk_cloud.py), shown while it has items
    if clr and cl and not unit_active(CL.UNIT) and (not os.path.exists(CL.QUEUE) or os.path.getmtime(CL.QUEUE) <= clr):
        cl = []
    steering = SC["on"] and SC.get("steer"); smsg = SC["msg"] if SC["msg"].startswith("steer:") else ""
    if cl or (SC["on"] and not steering) or (SC["msg"] and not smsg):
        line = (C["y"] + "schedule> " + SC["buf"] + "_" + C["x"] + C["d"] + "   PROVIDER N [risk] [family]  e.g. glm 3, glm 2 mid, minimax 4 low ssa-loop;  Enter queues, Esc cancels" + C["x"]) if SC["on"] and not steering else (C["d"] + SC["msg"] + C["x"] if SC["msg"] and not smsg else "")
        o += [sep("cloud reviews (s schedules; packs end as 'for review': Opus re-judges, then docs/review/cloud.md)", W)] + cl + ([line] if line else [])
    fr = fsec_rows(W, clr=clr)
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
    mid += son55_verify_rows(W, clr=clr)
    mid += qwen_rows(W, clr=clr)
    if not any(sep("batches", W) == x for x in mid): mid += ["", sep("batches", W)]
    o += fit(mid, max(6, len(mid)))   # a whole batch (header + 5 tasks + merges) without a jump
    srvs = _gpu_servers()
    estats = engine_stats()
    ehdr = ("engines (%s)" % " + ".join(GPU_LABELS.get(s["gpu"], s["gpu"]) for s in srvs)) if len(srvs) > 1 else (
        "llama-server" if unit_active("llama-bench") or (srvs and srvs[0]["kind"] == "llama") else "strata")
    o += fit(["", sep(ehdr, W)] + estats, max(4, 2 + len(estats)))
    o += [C["d"] + "fresh = input not from cache (MiniMax: tokens only when it ends); t/s = output over the whole run, tools included; judge says hit = miscompile candidate" + C["x"]]
    # USER 2026-12-16: Qwen events dropped; stream_box gets all remaining vertical space
    # USER 2026-12-21: the steer window is always at the bottom, the stream gives up its rows
    try: st = steer_rows(W, steering, smsg, clr)
    except Exception as e: st = [C["r"] + "steer rows: %s" % str(e)[:120] + C["x"]]
    vis = min(H - 1, Hh - 3 - len(notice_bar(W)))   # what main() leaves of the screen under the tab bar
    room = max(6, vis - len(o) - len(st))
    o += fit(stream_box(W, room - 1, clr=clr), room)
    return [_cut(x, W) for x in o[:max(0, vis - len(st))] + st]


def _vis_len(s):
    return len(_OSC.sub("", s)) if "\033" in s else len(s)


def _pad_vis(s, w):
    s = _cut(s, w)
    pad = w - _vis_len(s)
    return s + (" " * pad if pad > 0 else "")


def _stream_gpu(f):
    d = os.path.dirname(f)
    g = _run_meta(d).get("gpu")
    if g in ("7900", "b50"): return g
    return "b50" if "/b50" in f.lower() or "strata-b50" in f.lower() else "7900"


def _stream_active(f, oc_cwd):
    d = os.path.dirname(f)
    work = os.path.join(d, "work")
    if os.path.isdir(work) and _realpath(work) in oc_cwd:
        return True
    if "/judge/runs/" in f and _judge_live(f.split("/")[-2]).get("active"):
        return True
    return (time.time() - os.path.getmtime(f)) < 15


def _starting_runs():
    """Active `run.py --task ...` invocations keyed by gpu ('7900'/'b50')."""
    out = {}
    for _, _, args in _proc_snap()["entries"]:
        if "run.py" not in args:
            continue
        mt = re.search(r"--task\s+(\S+)", args)
        mg_tag = re.search(r"--tag\s+(\S+)", args)
        if not mt or not mg_tag:
            continue
        mg = re.search(r"--gpu\s+(\S+)", args)
        g = mg[1] if mg else "7900"
        out[g] = {"task": mt[1], "tag": mg_tag[1], "gpu": g}
    return out


def _active_batch_dir():
    """Directory of the currently running batch.py batch, or ''."""
    qr = q_load().get("running")
    if qr and qr.get("continue") and (unit_active("bench-go") or any(re.search(r"\bbatch\.py\b", c) for c in procs())):
        bd = os.path.join(CFG.BENCH_WORK, "batches", qr["continue"])
        if os.path.isdir(bd):
            return bd
    for c in procs():
        if re.search(r"\bbatch\.py\b", c):
            m = re.search(r"\b(?:auto|approve|merge|judge|refix|fallback|deliver)\s+([\w.-]+)", c)
            if m:
                bd = os.path.join(CFG.BENCH_WORK, "batches", m[1])
                if os.path.isdir(bd):
                    return bd
    if unit_active("bench-go") or any(re.search(r"\bbatch\.py\b", c) for c in procs()):
        bjs = sorted(glob.glob(CFG.BENCH_WORK + "/batches/*/batch.json"),
                     key=lambda p: os.path.getmtime(os.path.dirname(p) + "/batch.out")
                     if os.path.exists(os.path.dirname(p) + "/batch.out") else os.path.getmtime(p))
        if bjs:
            return os.path.dirname(bjs[-1])
    return ""


def _fmt_log_line(ln, w):
    s = ln.strip()
    col = (C["g"] if s.startswith("ready:")
           else C["r"] if ("error" in s.lower() or "failed" in s.lower() or "traceback" in s.lower())
           else C["y"] if (s.startswith(("[strata]", "loading")) or "loading" in s.lower() or "starting" in s.lower())
           else C["d"])
    return col + ln[:w] + C["x"]


def _server_fallback_lines(gpu_id, srvs, w, n_lines=10, start_info=None, batch_dir=None):
    s = next((x for x in srvs if x["gpu"] == gpu_id), None)
    if not s and not start_info and not batch_dir:
        return ["%s (idle)" % GPU_LABELS.get(gpu_id, gpu_id)]
    out = []
    if s:
        out += _strata_server_lines(s, multi=True) if s["kind"] == "strata" else llama_stats(s)
    if batch_dir:
        bout = _log_tail(os.path.join(batch_dir, "batch.out"), 5)
        if bout:
            out += [_fmt_log_line(l, w) for l in bout]
    if start_info:
        t, tag = start_info["task"], start_info["tag"]
        tout = _log_tail(os.path.join(CFG.BENCH_WORK, t, tag + ".out"), 5)
        if tout:
            out += [_fmt_log_line(l, w) for l in tout]
        sl = os.path.join(CFG.BENCH_WORK, t, "runs", tag, "strata.log")
        if os.path.isfile(sl) and (not s or _realpath(sl) != _realpath(s.get("log") or "")):
            stail = _log_tail(sl, max(6, n_lines // 2))
            if stail:
                out += [_fmt_log_line(l, w) for l in stail]
    if s:
        tail = _log_tail(s.get("log"), max(8, n_lines))
        if tail:
            out += [_fmt_log_line(l, w) for l in tail]
    return out or ["%s (starting...)" % GPU_LABELS.get(gpu_id, gpu_id)]


def _render_stream_pane(f, W, n, clr=0, gpu_tag="", fallback=None, fallback_head=None):
    if not f:
        head = fallback_head or ("%s: waiting for stream" % (gpu_tag or "Qwen"))
        body = [_cut(l, W) if l else "" for l in (fallback or [])]
        return [sep(head, W)] + fit_tail(body, n)
    age = time.time() - os.path.getmtime(f)
    try:
        with open(f, "rb") as fh:
            size = fh.seek(0, 2); fh.seek(max(0, size - 49152)); raw = fh.read()
    except OSError:
        return [sep("%s: unreadable stream" % (gpu_tag or "Qwen"), W)] + fit_tail([], n)
    txt = raw.decode("utf-8", "replace")
    if size > len(raw) and "\x01H" in txt: txt = txt[txt.find("\x01H"):]   # from a request start: keeps the ``` state
    ckey = (gpu_tag, f)
    key = (f, size, W, bool(C["x"]))
    hit = _SB.get(ckey)
    if hit and hit["key"] == key:
        lines, t0 = hit["lines"], hit["t0"]
    else:
        lines, t0 = render_stream(txt, W)
        _SB[ckey] = {"key": key, "lines": lines, "t0": t0}
    run = f.split("/")[-4] + "/" + f.split("/")[-2]
    st = "streaming" if age < 5 else "idle %.0f s" % age
    who = gpu_tag or ("model" if "/fsec/stream/" in f else "Qwen")
    if "/judge/runs/" in f:
        jv = _judge_live(f.split("/")[-2])
        extra = (" — " + jv["strata"][:50]) if (jv["active"] and jv["strata"]) else ""
        head = "%sJudge: %s (%s), %s, last: %s%s" % (gpu_tag + " " if gpu_tag else "", f.split("/")[-2], jv["label"] or "judge", st, t0, extra)
    else:
        head = "%s: %s, %s, last: %s" % (who, run, st, t0)
    return [sep(head, W)] + fit_tail(lines, n)


def active_runs():
    """[(label, run dir)]: the fix agents (run.py -> opencode) that work now, for the `i` key"""
    cwds, out = opencode_cwds(), []
    for d in sorted(glob.glob(CFG.BENCH_WORK + "/*/runs/*/")):
        d = d.rstrip("/")
        if os.path.isdir(d + "/work") and _realpath(d + "/work") in cwds and os.path.exists(d + "/meta.json"):
            out.append(("%s/%s" % (d.split("/")[-3], d.split("/")[-1]), d))
    return out


def steer_hint():
    rs = SC.get("steer") or []
    if len(rs) == 1: return "to " + rs[0][0] + ": what it should do now"
    return "; ".join("%d %s" % (i + 1, l) for i, (l, _) in enumerate(rs)) + "  --  type N and the text"


def steer_state(d):
    """(when, text, state, colour) of the last instruction given to the run `d`, None when there is none. The state is
    read from opencode's own session, so "the model has it" is what the session holds, not what the desk sent"""
    f = d + "/steer.txt"
    waiting = os.path.exists(f)
    if not waiting:
        done = [x for x in glob.glob(d + "/steer.*.txt") if re.search(r"/steer\.\d+\.txt$", x)]
        if not done: return None
        f = max(done, key=os.path.getmtime)
    try: t, text = os.path.getmtime(f), open(f, encoding="utf-8", errors="replace").read().strip()
    except OSError: return None   # taken between the two looks
    if waiting: return t, text, "1/3 written, run.py takes it within 10 s", C["y"]
    import sqlite3
    try:
        db = sqlite3.connect("file:%s/xdg-data/opencode/opencode.db?mode=ro" % urllib.parse.quote(d), uri=True, timeout=0.3)
        try:
            u = None
            for sid, seq, ms, data in db.execute("select session_id, seq, time_created, data from session_message where type = 'user' and time_created >= ? order by seq desc", (int(t * 1000),)):
                if text in str(json.loads(data).get("text")): u = (sid, seq, ms); break
            if not u: return t, text, "2/3 the agent was interrupted, its session starts again", C["y"]
            at = time.strftime("%H:%M:%S", time.localtime(u[2] / 1000))
            ids = [r[0] for r in db.execute("select id from session_message where type = 'assistant' and session_id = ? and seq > ? order by seq", u[:2])]
            said = ""
            for i in ids[:3]:   # its first words after the instruction
                for (data,) in db.execute("select data from session_part where message_id = ? and type in ('text', 'reasoning') order by type = 'reasoning', ordinal", (i,)):
                    w = " ".join(str(json.loads(data).get("text") or "").split()); q = " ".join(text.split())
                    said = said or w.rpartition(q)[2].lstrip('"\'`.,:; ') or w   # not the instruction it quotes
        finally: db.close()
    except (sqlite3.Error, ValueError) as e: return t, text, "taken by run.py; the session cannot be read: %s" % e, C["r"]
    if not said: return t, text, "2/3 in the session since %s, first step not finished yet (it thinks, or summarizes a full context first)" % at, C["y"]
    return t, text, "3/3 the model has it since %s, %d steps; it answered: %s" % (at, len(ids), said[:300]), C["g"]


def steer_rows(W, typing, msg, clr=0):
    """the monitor's steer section: the line being typed (wrapped, its end always visible) and what became of the last one"""
    out = []
    if typing:
        rows = wrap([(C["y"], "steer> " + SC["buf"] + "_")], W, False)
        out += rows[-6:] + wrap([(C["d"], steer_hint() + ";  Enter interrupts the agent and sends it, Esc cancels")], W, False)
    if msg: out += wrap([(C["r"], msg)], W, False)
    for lab, d in active_runs():
        st = steer_state(d)
        if not st or st[0] <= clr or time.time() - st[0] > 3600: continue
        out += wrap([(C["b"], lab + " "), (C["d"], time.strftime("%H:%M:%S ", time.localtime(st[0]))), ("", " ".join(st[1].split()))], W, False)[:4]
        out += wrap([(st[3], "  " + st[2])], W, False)[:3]
    if not out: out = [C["d"] + ("i: write to the agent" if active_runs() else "no fix agent runs now") + C["x"]]
    return [sep("steer (i: interrupt a fix agent and tell it what to do)", W)] + out


def steer_send(text):
    """USER 2026-12-21: interrupt a fix agent and tell it what to do: run.py kills opencode and what it started (a gdb
    waiting for input), then continues the same session with the text (run dir steer.txt)"""
    rs = SC.get("steer") or []
    SC["steer"] = None
    m = re.match(r"(\d+)\s+(.*)", text.strip(), re.S) if len(rs) > 1 else None
    if len(rs) > 1:
        if not m or not 1 <= int(m[1]) <= len(rs): SC["msg"] = "steer: %d agents run, start with the number of one (1-%d)" % (len(rs), len(rs)); return
        lab, d = rs[int(m[1]) - 1]; text = m[2]
    elif rs: lab, d = rs[0]
    else: SC["msg"] = "steer: no agent runs"; return
    if not text.strip(): SC["msg"] = "steer: nothing to say"; return
    if os.path.exists(d + "/steer.txt"): SC["msg"] = "steer: the earlier text for %s is not taken yet" % lab; return
    tmp = d + "/steer.txt.tmp"
    try: open(tmp, "w").write(text.strip() + "\n"); os.replace(tmp, d + "/steer.txt")
    except OSError as e: SC["msg"] = "steer: cannot write %s/steer.txt: %s" % (d, e); return
    SC["msg"] = ""   # steer_rows shows what becomes of it


def _7900_session_streams():
    """the stream.txt of each Glimmer session on the 7900, session 1 first"""
    return [d + "/stream.txt" for _, d in _lane_runs("7900") if os.path.exists(d + "/stream.txt")]


def _render_7900_panes(f, w, n, clr=0, fallback=None, head=None):
    """USER 2026-12-22: Glimmer with 2 sessions on the 7900 in a narrow window (no room for columns): both outputs at
    once, one above the other (session 1 on top); one session or none: the usual single pane"""
    sfs = _7900_session_streams()
    if len(sfs) >= 2 and n >= 7:
        top = (n - 1) // 2
        return (_render_stream_pane(sfs[0], w, top, clr, "7900 XTX session 1")
                + _render_stream_pane(sfs[1], w, n - 1 - top, clr, "7900 XTX session 2"))
    return _render_stream_pane(f, w, n, clr, "7900 XTX", fallback, head)


def stream_box(W, n, clr=0):
    """USER 2026-12-04: the model's output as it streams (run.py's proxy writes runs/<tag>/stream.txt per request).
    When 2 GPUs (7900 XTX + B50) are active, splits vertically in half (left = 7900 XTX, right = B50)."""
    fs = glob.glob((CFG.BENCH_WORK + "/*/runs/*/stream.txt")) + glob.glob((CFG.CACHE + "/local/stream/*/stream.txt"))  # + local reviews via sproxy.py
    fs += glob.glob((CFG.BENCH_WORK + "/judge/runs/*/stream.txt"))
    fs += glob.glob((CFG.CACHE + "/fsec/stream/*/stream.txt"))   # + the local review trial (fsec/run.py)
    fs += glob.glob((CFG.CACHE + "/chat/stream.txt"))   # + the AI chat (bugdesk_ai.py)
    now = time.time()
    srvs = _gpu_servers()
    srv_gpus = {s["gpu"] for s in srvs}
    starts = _starting_runs()
    bdir = _active_batch_dir()
    qr = q_load().get("running")
    run_gpus = set(parse_gpus(qr.get("gpus"))) if (qr and (unit_active("bench-go") or any("batch.py" in c for c in procs()))) else set()
    two_gpus = ("7900" in srv_gpus and "b50" in srv_gpus) or len(run_gpus) > 1
    fresh = [f for f in fs if now - os.path.getmtime(f) <= 3600 and (not clr or os.path.getmtime(f) > clr)]
    oc_cwd = opencode_cwds()
    by_gpu = {}
    for f in sorted(fresh, key=os.path.getmtime, reverse=True):
        g = _stream_gpu(f)
        if g not in by_gpu:
            by_gpu[g] = (f, os.path.getmtime(f), _stream_active(f, oc_cwd))

    def _pane_state(g):
        f, mt, act = by_gpu.get(g, (None, 0, False))
        s = next((x for x in srvs if x["gpu"] == g), None)
        st = starts.get(g)
        loading = _server_loading(s)
        starting = False
        if not act:
            if loading:
                starting = True
            elif st is not None:
                sf_st = os.path.join(CFG.BENCH_WORK, st["task"], "runs", st["tag"], "stream.txt")
                if not f or _realpath(f) != _realpath(sf_st) or not os.path.exists(sf_st):
                    starting = True
            elif bdir and (g in run_gpus or g in srv_gpus or not srvs) and f:
                rd = os.path.dirname(f)
                bout_p = os.path.join(bdir, "batch.out")
                if (os.path.exists(rd + "/grade/grade.json") or os.path.exists(rd + "/result.json")) and os.path.exists(bout_p) and os.path.getmtime(bout_p) > mt:
                    starting = True
        if starting:
            f = None
        head = None
        if f is None:
            gl = GPU_LABELS.get(g, g)
            if loading:
                head = "%s: loading %s" % (gl, s.get("model") or "model")
            elif st:
                head = "%s: starting %s" % (gl, st["task"])
            elif bdir:
                head = "%s: starting next bugfix" % gl
        return f, mt, act, s, st, starting, head

    f7, mt7, act7, s7, st7, ld7, hd7 = _pane_state("7900")
    fb, mtb, actb, sb, stb, ldb, hdb = _pane_state("b50")
    concurrent = bool(f7 and fb and (
        (act7 and actb) or two_gpus or (abs(mt7 - mtb) < 600 and (now - max(mt7, mtb) < 900))))
    split_2x = (two_gpus or concurrent) and W >= 70
    s7 = _7900_session_streams()
    if len(s7) >= 2 and W >= 100:   # USER 2026-12-22: each Glimmer session its own column, B50 (when it works) beside them
        panes = [(s7[0], "7900 XTX session 1"), (s7[1], "7900 XTX session 2")]
        with_b50 = bool(fb or sb or stb or "b50" in run_gpus)
        k = 3 if with_b50 else 2
        ws = [(W - 3 * (k - 1)) // k] * k
        ws[-1] = W - 3 * (k - 1) - sum(ws[:-1])
        cols = [_render_stream_pane(f, w, n, clr, tag) for (f, tag), w in zip(panes, ws)]
        if with_b50:
            cols.append(_render_stream_pane(fb, ws[2], n, clr, "B50", _server_fallback_lines("b50", srvs, ws[2], n, stb, bdir), hdb))
        sep_col = C["d"] + " │ " + C["x"]
        return [sep_col.join(_pad_vis(c, w) + C["x"] for c, w in zip(row[:-1], ws[:-1])) + sep_col + _cut(row[-1], ws[-1])
                for row in zip(*cols)]
    if split_2x and (f7 or fb or two_gpus):
        lw = (W - 3) // 2; rw = W - 3 - lw
        left = _render_7900_panes(f7, lw, n, clr, _server_fallback_lines("7900", srvs, lw, n, st7, bdir), hd7)
        if st7 and st7["task"].startswith("basefix_") and not actb and not sb and not stb:
            b50_fb = [C["d"] + "B50 unloaded — bugfix tasks start after base passes check" + C["x"]]
            right = _render_stream_pane(None, rw, n, clr, "B50", b50_fb, "B50: waiting for basefix on 7900 XTX")
        else:
            right = _render_stream_pane(fb, rw, n, clr, "B50", _server_fallback_lines("b50", srvs, rw, n, stb, bdir), hdb)
        sep_col = C["d"] + " │ " + C["x"]
        return [_pad_vis(l, lw) + C["x"] + sep_col + _cut(r, rw) for l, r in zip(left, right)]
    active_g = next((g for g in ("7900", "b50") if (g == "7900" and (ld7 or s7 or st7)) or (g == "b50" and (ldb or sb or stb))), None)
    if active_g is None and run_gpus:
        active_g = next(iter(sorted(run_gpus)))
    if active_g:
        g_f = f7 if active_g == "7900" else fb
        g_ld = ld7 if active_g == "7900" else ldb
        g_st = st7 if active_g == "7900" else stb
        g_hd = hd7 if active_g == "7900" else hdb
        if g_ld or (not g_f and (g_st or bdir)):
            return _render_stream_pane(None, W, n, clr, GPU_LABELS.get(active_g, "Qwen"),
                                       _server_fallback_lines(active_g, srvs, W, n, g_st, bdir), g_hd)
    if not fs or not fresh:
        if active_g or bdir:
            g_fb = active_g or "7900"
            st_x = starts.get(g_fb)
            hd_x = hd7 if g_fb == "7900" else hdb if g_fb == "b50" else None
            return _render_stream_pane(None, W, n, clr, GPU_LABELS.get(g_fb, "Qwen"),
                                       _server_fallback_lines(g_fb, srvs, W, n, st_x, bdir), hd_x)
        if not fs:
            return [sep("Qwen thinking / output: nothing streamed in the last hour", W)]
        f_any = max(fs, key=os.path.getmtime)
        if now - os.path.getmtime(f_any) > 3600:
            return [sep("Qwen thinking / output: nothing streamed in the last hour", W)]
        return [sep("Qwen thinking / output: cleared (waiting for new output)", W)]
    f = max(fresh, key=os.path.getmtime)
    g = _stream_gpu(f)
    if g == "7900" and len(_lane_runs("7900")) >= 2:
        return _render_7900_panes(f, W, n, clr)
    tag = "Qwen [%s]" % GPU_LABELS.get(g, g) if g == "b50" else ""
    return _render_stream_pane(f, W, n, clr, tag)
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
    if w > 0 and segs:
        total = 0; has_tab = False
        for _, t in segs:
            if "\t" in t: has_tab = True; break
            total += len(t)
            if total > w: break
        if not has_tab and 0 < total <= w:
            o, cur = [], None
            for s, t in segs:
                if not t: continue
                if s != cur: o.append(C["x"] + s); cur = s
                o.append(t)
            return ["".join(o) + C["x"]] if o else []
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


_CUT_RE = re.compile(r"(\033\[[0-9;]*m|\033\]8;;[^\033]*\033\\)")
def _cut(x, W):
    # cut a line to W visible columns, keeping colour codes intact
    if "\033" not in x:
        return (x[:max(0, W)] + C["x"]) if len(x) > W else x
    out, n = [], 0
    for tok in _CUT_RE.split(x):
        if tok.startswith("\033"):
            out.append(tok); continue
        if n + len(tok) > W:
            out.append(tok[:max(0, W - n)]); out.append(C["x"]); out.append("\033]8;;\033\\" if "\033]8;;" in x else ""); break
        out.append(tok); n += len(tok)
    return "".join(out)
def qwen_rows(W=150, clr=0):
    # one row per Qwen task of qwen2/{series,slot,queue}.sh: stage while it runs, the grade when done
    import os as _os
    Q = (CFG.BENCH_WORK + "/qwen2/"); T = (CFG.BENCH_WORK + "/"); tag = "qwen-next-iq3"; out = []
    live = "queue.sh" in proc_comms() if OLD else False
    for sh in (("series", "slot", "queue") if OLD else ()):
        try: src = open(Q + sh + ".sh").read()
        except OSError: continue
        m = re.search(r"for t in ([^;]+);", src) or re.search(r"\bt=(\w+)", src)
        if not m: continue
        log = open(Q + sh + ".out").read() if _os.path.exists(Q + sh + ".out") else ""
        inb = set()
        for bj in glob.glob(T + "batches/*/batch.json"):
            inb |= set((_read_json_dict(bj) or {}).get("tasks", []))
        for t in m.group(1).split():
            if t in inb: continue   # shown in its batch
            R = T + t; g = R + "/runs/" + tag + "/grade/grade.json"; fail = re.search(r"^%s (prep failed|green_base failed|too little RAM.*)$" % t, log, re.M)
            if _os.path.exists(g):
                d = _read_json_dict(g); w = ""
                if d is None:
                    txt = "%s%-7s%s %s" % (C["r"], "FAIL", C["x"], "empty/invalid grade.json")
                else:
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
    try: br = triage_rows(W, clr)
    except Exception as e: br = [C["r"] + "triage batches: %s" % str(e)[:120] + C["x"]]
    br += queue_rows(clr)    # USER 2026-12-10: the bugfix queue on the monitor too (it was on the bugfix screen only)
    br += batch_rows(W, clr)   # a fix batch of batch.py, while it runs or waits
    if br: out += ["", sep("batches", W)] + br
    return out


_REALPATH = {}
def _realpath(path):
    r = _REALPATH.get(path)
    if r is None:
        r = os.path.realpath(path)
        _REALPATH[path] = r
    return r


def link(path, text):
    """USER 2026-12-05: a clickable file link (OSC 8; VS Code's terminal opens file:// in the editor)."""
    if not path or not C["x"] or not os.path.exists(path):
        return ""
    return "\033]8;;file://%s\033\\%s\033]8;;\033\\" % (urllib.parse.quote(_realpath(path)), text)


_TASK_REP = {}
def task_links(T, bd, t, rd):
    """report (the agent's version in its tree, else the task's, else the shared tree's), prompt (of this run: refix,
    fallback or the first one), finding (the judge's or a reviewer's)"""
    import os as _os
    if t not in _TASK_REP:
        try:
            _TASK_REP[t] = json.load(open((CFG.BENCH + "/tasks/%s/task.json" % t)))["report"]
        except Exception:
            _TASK_REP[t] = None
    rep = _TASK_REP[t]
    shared = (CFG.TREE + "/")
    r = next((p for p in ([rd + "/work/" + rep, T + t + "/template/" + rep, shared + rep] if rep else []) if _os.path.exists(p)), None)
    pr = next((p for p in (rd + "/prompt.md", bd + "/fallback/%s/prompt.md" % t,
                           (CFG.BENCH + "/tasks/%s/prompt.md" % t)) if _os.path.exists(p)), None)
    fi = next((p for p in (bd + "/review/finding-%s.md" % t, bd + "/findings/finding-%s.md" % t) if _os.path.exists(p)), None)
    grp = [(n, p) for n, p in (("report", r), ("prompt", pr), ("finding", fi)) if p]
    for _, p in grp: LINKGROUP[_realpath(p)] = grp
    parts = [x for x in (link(r, "report"), link(pr, "prompt"), link(fi, "finding")) if x]
    return (C["b"] + " ".join(parts) + C["x"] + "  ") if parts else ""


def batch_now(bd):
    """USER 2026-12-05: what runs right now for a batch whose log is quiet (the ASan build and suite, the whole suite,
    code size, hidden tests, golden IR, or the judge model), from live processes and judge-strata.log."""
    import os as _os
    real = _realpath(bd)
    bname = os.path.basename(bd)
    found = []
    for pid, comm, args in _proc_snap()["entries"]:
        cmd0 = os.path.basename((args.split() or [""])[0])
        if cmd0 in ("opencode", "opencode-pty") or (cmd0.startswith("python") and "/run.py " in args):
            continue
        is_relevant = (real in args or bd in args or "make" in args.split()[0:3] or args.startswith("make") or "/make " in args
                       or "optdiff.py" in args or "grade.py" in args or "asan.py" in args or "pytest" in args
                       or "green_base.py" in args)
        if not is_relevant:
            continue
        try: cwd = _os.path.realpath(_os.readlink("/proc/%s/cwd" % pid))
        except OSError: cwd = ""
        # the task run of this batch (a Qwen fix being verified) lives in <task>/runs/<batch>/, outside the batch dir
        rtag = "/runs/%s/" % bname
        in_run = rtag in (cwd + "/") or rtag in args
        if not (cwd.startswith(real) or real in args or bd in args or in_run):
            continue
        sub = cwd[len(real):] if cwd.startswith(real) else (cwd if in_run else "")
        in_base = "/base/" in (cwd + "/") or "/base/" in args
        if "green_base.py" in args:
            found.append("base IR suite")
        elif "make" in args.split()[0:3] or args.startswith("make") or "/make " in args:
            if "judge-asan" in sub or "judge-asan" in args or (in_run and "/asan" in sub) or "/base/asan" in args:
                found.append("base ASan" if in_base else ("ASan suite" if "test" in args else "ASan build"))
            elif "test-golden-ir" in args and in_base:
                found.append("base golden IR")
            elif "test" in args:
                found.append("whole suite")
            elif "cross" in args:
                found.append("base build" if in_base else "build")
        elif "pytest" in args:
            if in_base: found.append("base IR suite")
            elif "test_ir_checks" in args: found.append("golden IR")
            elif "test_qemu" in args: found.append("hidden tests")
            elif in_run and "/asan" in sub: found.append("ASan suite")
            else: found.append("pytest")
        elif "optdiff.py" in args:
            found.append("base codesize" if in_base else "code size")
        elif "grade.py" in args:
            found.append("grading")
        elif "asan.py" in args:
            found.append("base ASan" if in_base else "ASan")
    jv = _judge_live(bname)
    if jv["active"] and jv.get("kind") != "size":
        step = "approving " + jv["task"] if jv["task"] else (jv["label"] or "judge")
        if jv["strata"]:
            st_short = re.sub(r"\s*\(max \d+\)", "", jv["strata"]).split(" (stop")[0]
            step += " (" + st_short[:60] + ")"
        found.append(step)
    if not found:
        for pid, comm, args in _proc_snap()["entries"]:
            m = re.search(r"--task\s+(\S+)\s+--tag\s+" + re.escape(bname) + r"(?:-[\w-]+)?(?:\s|$)", args)
            if m and "run.py" in args:
                mg = re.search(r"--gpu\s+(\S+)", args)
                gl = GPU_LABELS.get(mg[1], mg[1]) if mg else ""
                if m[1].startswith("basefix_"):
                    found.append(("fixing base [%s]" % gl) if gl else "fixing base")
                else:
                    found.append(("agent %s [%s]" % (m[1], gl)) if gl else ("agent " + m[1]))
    order = ["base build", "base IR suite", "base golden IR", "base ASan", "base codesize", "fixing base",
             "ASan build", "ASan suite", "ASan", "hidden tests", "golden IR", "whole suite", "build", "code size", "grading"]
    found = sorted(set(found), key=lambda x: order.index(x) if x in order else 99)
    return ", ".join(found)


def batch_stage(bd, lines, done):
    """One readable phrase for where the batch is, not the raw last log line."""
    import os as _os
    if done:
        f = bd + "/DELIVERED" if _os.path.exists(bd + "/DELIVERED") else bd + "/ACCEPTED"
        return "delivered: " + open(f).read().strip()
    # USER 2026-12-22: "waiting for RAM / the GPU" repeats every 2 min and hid the stage; it is a suffix, not the stage
    wait = ""
    if lines and "waiting for" in lines[-1]:
        first = next((l for l in reversed(lines) if "waiting for" not in l), None)
        w0 = lines[lines.index(first) + 1] if first is not None else lines[0]
        what = re.search(r"waiting for (.*)", lines[-1])[1]
        wait = " · waiting since %s for %s" % (w0.split()[0], re.sub(r" \(\d+ GB free, need \d+\)", "", what))
        lines = [l for l in lines if "waiting for" not in l]
        if not lines:
            return wait.lstrip(" ·")
    last = lines[-1] if lines else ""
    m = re.match(r"\S+ deliver: (.*)", last)
    if m:
        return "delivering: " + m[1][:140] + wait
    j = [l for l in lines if " judge" in l]
    jv = _judge_live(os.path.basename(bd))
    # USER 2026-12-05: the judge model's approval (batch.py approve) after the batch judge
    ap = [l for l in lines if re.match(r"\S+ (approve|judge: (waiting|Flash-Next|Qwen4))", l) or " refix " in l]
    if (ap and lines.index(ap[-1]) >= len(lines) - 3) or (jv["active"] and jv.get("kind") != "size"):
        yes = sum(1 for l in lines if re.search(r" approve \S+(?: \([^)]*\))?: YES", l))
        no = sum(1 for l in lines if re.search(r" approve \S+(?: \([^)]*\))?: NO", l))
        m = re.match(r"\S+ (.*)", ap[-1]) if ap else None
        tail = ("judging " + jv["task"]) if (jv["active"] and jv["task"]) else ((m.group(1) if m else "") or last)
        return "approval (judge): %d yes, %d no -- %s" % (yes, no, tail[:120])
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
    # the run's own meta.json names the model: a batch.py started before 2026-12-21 logs "Qwen4-Q8" for Glimmer too
    m = re.match(r"(\w+): Qwen4-Q8 (start|resumes)", msg)
    if m and "glimmer" in ((_read_json_dict("%s/%s/runs/%s/meta.json" % (BW, m[1], os.path.basename(bd))) or {}).get("model") or ""):
        msg = msg.replace("Qwen4-Q8", "Glimmer", 1)
    return _rolling_status(bd, lines) or msg


_GRADE_RE = re.compile(r"(?:\[\w+\] |rolling (?:\((\w+)\) )?)?(\w+): hidden (\S+),.* (\d+(?:\.\d+)?) s,.*-> (\w+)")
_START_RE = re.compile(r"(\S+) (\w+): (\w[\w-]*?)(?: \([^)]*\))? (start|resumes(?: its saved session)?)(?: \[(\w+)\])?$")


_LANE_RE = re.compile(r"^\S+ (?:\[(\w+)\] (\w+): hidden |(?:rolling )?(\w+): \S+ (?:start|resumes(?: its saved session)?) \[(\w+)\]$)")


def _task_lanes(lines):
    """USER 2026-12-22: {task: worker lane} from batch.out, the latest line wins: '7900b' is Glimmer's 2nd session on the
    7900.  Start lines name the lane since batch.py logs it (12-22 evening); grade lines '[7900b] task: hidden' always did"""
    out = {}
    for l in lines:
        m = _LANE_RE.match(l)
        if m:
            if m[1]: out[m[2]] = m[1]
            else: out[m[3]] = m[4]
    return out


def _rolling_status(bd, lines):
    """USER 2026-12-22: one short line for a rolling batch instead of its last raw log line (a grade summary with paths
    and code size): '18/26 on head · NemoChonk: asm_x (3 min) · last: aapcs_y PASS (NemoChonk, 4/4, 16 min)'."""
    mj = _read_json_dict(bd + "/merge.json") or {}
    bj = _read_json_dict(bd + "/batch.json") or {}
    total = len(bj.get("tasks") or [])
    if not mj or not total:
        return ""
    landed = len(mj.get("applied") or []) + len(mj.get("resolved") or [])
    parts = ["%d/%d on head" % (landed, total) + (", %d left out" % len(mj["skipped"]) if mj.get("skipped") else "")]
    live = {}                                   # task -> (model, start time): started and not graded since
    for l in lines:
        if " rolling: using GPUs " in l:   # a restart: what ran before it is not running now (it resumes when its turn comes)
            live.clear()
            continue
        g = _GRADE_RE.search(l)
        if g:
            live.pop(g[2], None)
            continue
        st = _START_RE.match(l)
        if st:
            live[st[2]] = (st[3], st[1])
    # a batch started before 12-22 logs no restart line in single-lane mode: keep only runs whose agent works now
    tag = os.path.basename(bd)
    def _working(t):
        for sfx in ("", "-fb", "-fn"):
            rd = "%s/%s/runs/%s%s" % (BW, t, tag, sfx)
            try:
                if time.time() - os.path.getmtime(rd + "/requests.jsonl") < 900 or _realpath(rd + "/work") in opencode_cwds():
                    return True
            except OSError:
                continue
        return False
    live = {t: v for t, v in live.items() if _working(t)}
    for t, (mdl, at) in live.items():
        try:
            h, mi, se = (int(x) for x in at.split(":"))
            t0 = datetime.datetime.combine(datetime.date.today(), datetime.time(h, mi, se))
            mins = max(0, int((datetime.datetime.now() - t0).total_seconds() // 60))
            parts.append("%s: %s (%d min)" % (mdl, t, mins))
        except ValueError:
            parts.append("%s: %s" % (mdl, t))
    if not live and lines:
        pm = re.match(r"\S+ (?:rolling )?(\w+): ", lines[-1])
        if pm and not _GRADE_RE.search(lines[-1]) and pm[1] in (bj.get("tasks") or []):
            parts.append("preparing: " + pm[1])
    last = next((l for l in reversed(lines) if _GRADE_RE.search(l)), None)
    if last:
        g = _GRADE_RE.search(last)
        landed_t = any(("rolling %s: landed" % g[2]) in l for l in lines)
        parts.append("last: %s %s (%s%s, %d min)%s" % (g[2], g[5], (g[1] + ", ") if g[1] else "", g[3], float(g[4]) // 60,
                                                      " -> on head" if landed_t else ""))
    return " · ".join(parts)


_CTX_LIM_RE = re.compile(r"\S*/(strata|llama-server) ")
_CTX_VAL_RE = re.compile(r"(?:--max-context|--ctx-size|-c) (\d+)")
def ctx_limit():
    """USER 2026-12-04: the serving engine's context window (strata --max-context, llama-server -c / --ctx-size)"""
    for a in procs():
        if _CTX_LIM_RE.match(a):
            m = _CTX_VAL_RE.search(a)
            if m: return int(m[1])
    return 0
_CTX_INFO_CACHE = {}
_REQ_STATS_CACHE = {}
def _req_stats(rd):
    """Parse requests.jsonl timings once per (mtime, size): context series and per-task totals/averages."""
    rq = rd + "/requests.jsonl"
    try:
        st = os.stat(rq); key = (st.st_mtime, st.st_size)
    except OSError:
        return None
    with _CACHE_LOCK:
        hit = _REQ_STATS_CACHE.get(rd)
        if hit and hit[0] == key:
            return hit[1]
    ctx, cr = [], []
    p_n = c_n = p_ms = g_n = g_ms = da = do = 0
    est_p_s = est_g_s = 0.0
    reqs = 0
    try:
        with open(rq, errors="replace") as fh:
            for l in fh:
                try:
                    x = json.loads(l).get("timings")
                except ValueError:
                    continue
                if not isinstance(x, dict) or not x:
                    continue
                reqs += 1
                pn = x.get("prompt_n") or 0
                cn = x.get("cache_n") or 0
                pms = x.get("prompt_ms") or 0
                gn = x.get("predicted_n") or 0
                gms = x.get("predicted_ms") or 0
                ctx.append(pn + cn)
                cr.append(cn)
                p_n += pn
                c_n += cn
                p_ms += pms
                g_n += gn
                g_ms += gms
                da += x.get("draft_n_accepted") or 0
                do += x.get("draft_n") or 0
                if pn > 0 and (x.get("prompt_per_second") or 0) > 0:
                    est_p_s += pn / x["prompt_per_second"]
                if gn > 0 and (x.get("predicted_per_second") or 0) > 0:
                    est_g_s += gn / x["predicted_per_second"]
    except OSError:
        return None
    if not reqs:
        res = None
    else:
        pp_tps = (p_n / (p_ms / 1000.0)) if p_ms > 0 else ((p_n / est_p_s) if est_p_s > 0 else None)
        tg_tps = (g_n / (g_ms / 1000.0)) if g_ms > 0 else ((g_n / est_g_s) if est_g_s > 0 else None)
        hit_pct = (100.0 * c_n / (c_n + p_n)) if (c_n + p_n) > 0 else None
        dft_pct = (100.0 * da / do) if do > 0 else None
        res = {
            "reqs": reqs, "ctx": ctx, "cr": cr,
            "prompt_n": p_n, "cache_n": c_n, "predicted_n": g_n,
            "pp_tps": pp_tps, "tg_tps": tg_tps, "hit_pct": hit_pct, "dft_pct": dft_pct,
        }
    with _CACHE_LOCK:
        _REQ_STATS_CACHE[rd] = (key, res)
    return res


def ctx_info(rd, live):
    """USER 2026-12-04: context window use and compactions of a bench run, from its requests.jsonl; a compaction is
    run.py's rule (context_cuts): a stream past 20k ends where a request falls below 60 % of it (opencode cut the history)"""
    rq = rd + "/requests.jsonl"
    try:
        st = os.stat(rq); ckey = (st.st_mtime, st.st_size, bool(live), bool(C["x"]))
    except OSError: return ""
    if not live:
        hit = _CTX_INFO_CACHE.get(rd)
        if hit and hit[0] == ckey: return hit[1]
    rs = _req_stats(rd)
    if not rs or not rs["ctx"]: return ""
    ctx, cr = rs["ctx"], rs["cr"]
    cuts = [f for _, f in context_cuts(list(zip(ctx, cr)))]   # per stream: subagent requests interleave
    lim = ctx_limit() if live else 0; cur = ctx[-1]
    pc = (" (%s%.0f%%%s)" % (C["r"] if cur > 0.8 * lim else C["y"] if cur > 0.6 * lim else "", 100 * cur / lim, C["x"])) if lim else ""
    t = ("ctx %s/%s%s" % (hm(cur), hm(lim), pc)) if live else "max ctx %s" % hm(max(ctx))
    if live: t += ", max %s" % hm(max(ctx))
    t += ", %s%d compaction%s%s" % (C["y"] if cuts else "", len(cuts), "" if len(cuts) == 1 else "s", C["x"] if cuts else "")
    if cuts: t += " at " + "/".join(hm(c) for c in cuts)
    if not live: _CTX_INFO_CACHE[rd] = (ckey, t)
    return t
_TB = {}   # list path -> (mtime, items)
_ITEM_DONE_CACHE = {}
_SETUP_EXISTS_CACHE = {"t": 0.0, "v": set()}


def _existing_setups(BR):
    now = time.time()
    with _CACHE_LOCK:
        if now - _SETUP_EXISTS_CACHE["t"] <= 5 and _SETUP_EXISTS_CACHE["t"] > 0:
            return _SETUP_EXISTS_CACHE["v"]
    v = {s for s in BR.SETUPS if os.path.isdir("%s/%s" % (BR.F, s)) or os.path.isdir("%s/%s-l2" % (BR.F, s))}
    with _CACHE_LOCK:
        _SETUP_EXISTS_CACHE.update(t=time.time(), v=v)
        return v


def _item_done(BR, setup, it):
    if setup not in _existing_setups(BR):
        return False
    s = BR.SETUPS[setup]; name = BR.item_name(it)
    dirs = ["%s/%s/%s" % (BR.F, setup, name)]
    if s["loops"] > 1 and s["analyst"]: dirs.append("%s/%s-l2/%s" % (BR.F, setup, name))
    sig = []
    for d in dirs:
        try: st = os.stat(d + ".log"); sig.append((st.st_mtime, st.st_size))
        except OSError: return False
    ckey = tuple(sig)
    k = (setup, name)
    with _CACHE_LOCK:
        hit = _ITEM_DONE_CACHE.get(k)
        if hit and hit[0] == ckey: return hit[1]
    res = True
    marker = "judge r%d:" % s["rounds"]
    for d in dirs:
        try:
            t = open(d + ".log", errors="replace").read()
            if "# the coder wrote no program twice" in t: continue
            if marker not in t: res = False; break
        except OSError:
            res = False; break
    with _CACHE_LOCK:
        _ITEM_DONE_CACHE[k] = (ckey, res)
    return res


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
        elif _item_done(BR, run["setup"], it): m = C["g"] + "■"
        else: m = C["d"] + ("-" if names[i] in skipped else "□")
        marks.append(m + C["x"])
    out = ["   " + "".join(marks) + C["d"] + "   ■ done  ▶ now  ○ next in this run  - skipped  □ left" + C["x"]]
    for i, p in sorted(mine.items()):
        out.append("   #%-3d %-60s %s%s%s" % (i + 1, names[i][:60], p["col"], p["note"][:max(20, W - 70)], C["x"]))
    return out


def triage_rows(W=150, clr=0):
    """USER 2026-12-08: the batches section shows the new batch, not the old ones: the newest /triage list, and an older
    one only while the running review takes it.  A finished list disappears GONE seconds after its last write; --all
    shows every list.  No file is deleted."""
    import bugdesk_review as BR
    out = []
    run, L = None, []   # the running local review and its batch list
    if unit_active(BR.UNIT) and os.path.exists(BR.LOG):
        _, L = _read_nonempty_lines(BR.LOG)
        run = lr_run(L, True, BR.LOG)
        if run:   # the log lines of this run only, from the previous run's end
            end = max((i for i, l in enumerate(L) if l.endswith(" all done")), default=-1)
            L = L[end + 1:] if end + 1 < len(L) else []
    running = run["batch"] if run and not run["done"] else ""
    lists = sorted(glob.glob(BR.TRI + "/*.list"), key=os.path.getmtime, reverse=True)
    setups = sorted(_existing_setups(BR))
    for k, lst in enumerate(lists):
        name = os.path.basename(lst)
        if not ALL and name != running and k: continue
        mt = os.path.getmtime(lst)
        md = re.sub(r"\.list$", ".done.md", lst)
        last = max(mt, os.path.getmtime(md) if os.path.exists(md) else 0)
        if not ALL and name != running and clr and last <= clr: continue
        with _CACHE_LOCK:
            if _TB.get(lst, (0,))[0] != mt: _TB[lst] = (mt, BR.batch_items(lst))
            items = _TB[lst][1]
        done = {s: sum(_item_done(BR, s, it) for it in items) for s in setups}
        done = {s: n for s, n in done.items() if n}
        finished = items and max(done.values(), default=0) == len(items)
        if not ALL and name != running and finished and time.time() - last > GONE: continue
        txt = ", ".join("%s %d/%d done" % (s, n, len(items)) for s, n in sorted(done.items())) or "not started"
        links = " ".join(x for x in (link(lst, "list"), link(re.sub(r"\.list$", ".md", lst), "scores"), link(md, "done")) if x)
        out.append("%-22s %3d packs   %s%s%s   %s" % (name, len(items), C["g"] if finished else C["y"], txt, C["x"], links))
        if name == running: out += batch_map(items, run, L, W)
    return out


def _latest_task_run(root, task, tag, oc_cwd=()):
    """Return (run_dir, mark) for the active or most recently updated attempt of `task` under `tag`."""
    best = None
    base = os.path.join(root, task, "runs")
    for rank, (sfx, mark) in enumerate((("", ""), ("-fb", "F:"), ("-fn", "N:"),
                                        ("-refix", "R:"), ("-refix-fb", "R2:"), ("-refix-fn", "RN:"))):
        cand = os.path.join(base, tag + sfx)
        if not os.path.isdir(cand):
            continue
        gr_live = os.path.exists(cand + "/grade") and not os.path.exists(cand + "/grade/grade.json")
        oc_live = False
        if oc_cwd:
            rw = _realpath(cand + "/work")
            oc_live = any(c == rw or c.startswith(rw + "/") for c in oc_cwd)
        mt = 0.0
        for p in (cand + "/meta.json", cand + "/stream.txt", cand + "/opencode.jsonl", cand + "/grade/grade.json", cand):
            try:
                mt = max(mt, os.path.getmtime(p))
            except OSError:
                pass
        key = (1 if (gr_live or oc_live) else 0, mt, rank)
        if best is None or key > best[0]:
            best = (key, cand, mark)
    return (best[1], best[2]) if best else (os.path.join(base, tag), "")


_SHELL_CNT_CACHE = {}


def _shell_count(rd):
    """Count completed shell tool calls in opencode.jsonl (cached by mtime+size); '' if no log."""
    f = rd + "/opencode.jsonl"
    try:
        stf = os.stat(f); skey = (stf.st_mtime, stf.st_size)
    except OSError:
        return ""
    with _CACHE_LOCK:
        hit = _SHELL_CNT_CACHE.get(f)
        if hit and hit[0] == skey:
            return str(hit[1])
    try:
        with open(f, errors="replace") as fh:
            n = sum(1 for l in fh if '"tool":"shell"' in l and '"status":"completed"' in l)
    except OSError:
        return ""
    with _CACHE_LOCK:
        _SHELL_CNT_CACHE[f] = (skey, n)
    return str(n)


def _task_avg_stats(rd):
    """Return (pp/s, tg/s, dft%, hit%) strings averaged over a finished task's requests."""
    rs = _req_stats(rd)
    if rs:
        pp_s = ("%.0f" % rs["pp_tps"]) if rs["pp_tps"] is not None else "-"
        tg_s = ("%.1f" % rs["tg_tps"]) if rs["tg_tps"] is not None else "-"
        dft_s = ("%.0f%%" % rs["dft_pct"]) if rs["dft_pct"] is not None else "-"
        hit_s = ("%.0f%%" % rs["hit_pct"]) if rs["hit_pct"] is not None else "-"
        return (pp_s, tg_s, dft_s, hit_s)
    oc = rd + "/opencode.jsonl"
    if os.path.exists(oc):
        s = scan(oc, False)
        tot_in = ((s.get("fresh") or 0) + (s.get("cache") or 0)) if s else 0
        hit_s = ("%.0f%%" % (100.0 * s["cache"] / tot_in)) if tot_in > 0 else "-"
        return ("-", "-", "-", hit_s)
    return ("-", "-", "-", "-")


_RUN_ORDER = ("", "-fb", "-fn", "-refix", "-refix-fb", "-refix-fn")


def _model_short(r):
    m = (_run_meta(r).get("model") or "").lower()
    for k, v in (("glimmer", "Glimmer"), ("nemochonk", "NemoChonk"), ("flash-next", "FlashN"), ("minicpm", "MiniCPM")):
        if k in m: return v
    return "Qwen4"


def _prev_attempt(rd, tag, lines, task, bgpus=None):
    """USER 2026-12-21: for a task whose latest run is a later attempt (-fb, -fn, -refix...): what the attempt before it
    ended with, and why the batch went on to the next model: 'Qwen4 B50 FAIL no commit, hidden 4/4, 45m > failed'"""
    name = os.path.basename(rd.rstrip("/"))
    if not name.startswith(tag) or name == tag or name[len(tag):] not in _RUN_ORDER: return ""
    base = os.path.dirname(rd.rstrip("/"))
    i = _RUN_ORDER.index(name[len(tag):])
    prev = next((base + "/" + tag + x for x in reversed(_RUN_ORDER[:i]) if os.path.exists("%s/%s%s/grade/grade.json" % (base, tag, x))), None)
    why = ""
    pat = re.compile(r" (?:rolling |fallback |refix )?%s(?: \[\w+\])?: (.*)" % re.escape(task))
    for l in reversed(lines):
        m = pat.search(l)
        if not m: continue
        w = m.group(1)
        if "tests pass on the head" in w or "passes on the head already" in w: why = "tests already pass on head"
        elif "asked for NemoChonk" in w: why = "model asked for NemoChonk (going in circles)"
        elif "retry #2" in w: why = "failed, 2nd try"
        elif "falling back" in w or "fall back" in w: why = "failed, fell back"
        if why: break
    if not prev:
        return "- > " + why if why else ""
    g = _read_json_dict(prev + "/grade/grade.json")
    if g is None: return "invalid grade > " + why
    ok = g.get("build_ok") and g.get("hidden_total") and g.get("hidden_pass") == g.get("hidden_total") and not g.get("new_failures") and (g.get("commits") or 0) > 0 and not g.get("asan_failures")
    res = ["PASS" if ok else "FAIL"]
    if not ok:
        res.append("no commit" if not g.get("commits") else "suite +%d" % len(g.get("new_failures") or []) if g.get("new_failures")
                   else "no build" if not g.get("build_ok") else "ASan" if g.get("asan_failures") else "hidden")
    res.append("hidden %s/%s" % (g.get("hidden_pass"), g.get("hidden_total")))
    if g.get("wallclock_s"): res.append("%dm" % round(g["wallclock_s"] / 60))
    lab = _run_gpu_label(prev, bgpus)
    return "%s %s %s%s" % (_model_short(prev), "B50" if lab == "B50" else "", ", ".join(res), " > " + why if why else "")


def batch_rows(W=150, clr=0):
    # batch.py pipeline: one line per batch (stage = last line of batch.out), then the tasks as compact cells,
    # as many per line as the window is wide (merge tasks included)
    import os as _os
    T = (CFG.BENCH_WORK + "/"); out = []
    alive = proc_comms()
    # USER 2026-12-20: two batches run side by side (7900 + B50): every running batch is listed, the most recently
    # moved first; a finished one only when no batch runs (the latest one, as before)
    nb = 0
    bjs = sorted(glob.glob(T + "batches/*/batch.json"), key=lambda x: _os.path.getmtime(_os.path.dirname(x) + "/batch.out") if _os.path.exists(_os.path.dirname(x) + "/batch.out") else 0)
    # 2026-12-22: `go` writes batch.out long before batch.json (tasks, preanalysis, sizing): show it as preparing
    for bo in glob.glob(T + "batches/*/batch.out"):
        bd0 = _os.path.dirname(bo)
        if _os.path.exists(bd0 + "/batch.json") or time.time() - _os.path.getmtime(bo) > 2700: continue
        if not any(re.search(r"\bbatch\.py (go|auto|rolling)\b", c) for c in procs()): continue
        ls0 = [l for l in open(bo, errors="replace").read().splitlines() if l.strip()]
        ntask = sum(1 for l in ls0 if re.search(r" go: (task \S+ from|\S+ reuses task)", l))
        out.append("%-14s %s  preparing (go): %d task(s) so far   %s" % ("batch " + _os.path.basename(bd0), C["y"] + "running  " + C["x"],
                                                                       ntask, (ls0[-1] if ls0 else "")[:max(20, W - 70)]))
        nb += 1
    for bj in bjs[::-1]:
        if nb >= 3: break
        bd = _os.path.dirname(bj); b = _read_json_dict(bj)
        if not b: continue
        tag = b.get("tag")
        if not OLD and not re.match(r"q(?:[4-9]|\d\d)", b["name"]): continue   # 2026-12-10: q10+ were hidden
        if _os.path.basename(bd) != b["name"] or _os.path.exists(bd + "/STOPPED"): continue   # a moved-away or stopped copy
        lines = [l for l in open(bd + "/batch.out").read().splitlines() if l.strip()] if _os.path.exists(bd + "/batch.out") else []
        done = _os.path.exists(bd + "/ACCEPTED") or _os.path.exists(bd + "/DELIVERED")
        ready = any("READY FOR REVIEW" in l or "judge done" in l for l in lines)
        # running: a batch script alive, batch.py with its name, or batch.out written in the last 45 minutes
        proc_run = any(a.startswith(b["name"]) and a.endswith(".sh") for a in alive) or any(
            re.search(r"\bbatch\.py\b", c) and b["name"] in c for c in procs())
        # 2026-12-21: `batch.py go` has no batch name in its argv and batch.out stays silent for an hour while NemoChonk
        # works on one task (the fallback pass), so the batch dropped off the screen: a run.py of this batch is alive too
        if not proc_run:
            proc_run = any(re.search(r"\brun\.py\b.* --tag %s(?![\w.])" % re.escape(b["name"]), c) for c in procs())
        run = proc_run or (_os.path.exists(bd + "/batch.out") and time.time() - _os.path.getmtime(bd + "/batch.out") < 2700)
        if not (done or ready or run): continue   # a stopped batch is not shown
        if nb and not (run or proc_run): continue   # after the first one only batches that run are listed
        if done and not ALL and time.time() - max(_os.path.getmtime(bd + "/" + x) for x in ("ACCEPTED", "DELIVERED") if _os.path.exists(bd + "/" + x)) > GONE: continue
        oc = q_outcome(b["name"])   # USER 2026-12-11: a deliver that stopped shows as such, not as REVIEW
        is_dup = oc.get("ok") is False and "duplicate" in (oc.get("text") or "").lower()
        crashed = (not done and not ready and not proc_run and lines
                   and ("rolling failed" in lines[-1] or "FAILED" in lines[-1] or "Traceback" in "\n".join(lines[-15:])))
        st = (C["g"] + "%-9s" % "DELIVERED" if done else C["y"] + "%-9s" % "DUPLICATE" if is_dup
              else C["r"] + "%-9s" % "NOT DELIV" if oc.get("ok") is False
              else C["y"] + "%-9s" % "REVIEW" if ready
              else C["r"] + "%-9s" % "FAILED" if crashed
              else C["y"] + "%-9s" % "running") + C["x"]
        cells, npass, nfail, prevs = [], 0, 0, []
        # work trees an opencode is running in now (a fixing row without one is a stopped run, not 11 h of work)
        oc_cwd = opencode_cwds()
        merges = sorted(_os.path.basename(_os.path.dirname(x)) for x in glob.glob(T + "merge_%s_*/template" % b["name"]))
        ag = b.get("agents") or {}
        verdict = {}
        try:
            for l in open(bd + "/review/judge-llm.jsonl"):
                v = json.loads(l); verdict[v["task"]] = v["approve"]
        except (OSError, ValueError):
            pass
        jv_live = _judge_live(b["name"])
        judging_task = jv_live["task"] if (jv_live["active"] and jv_live["task"] not in verdict) else ""
        judged_cell = None   # the task the judge model reads now: shown, not folded into "finished above"
        bgpus_list = parse_gpus(b.get("gpus")) if b.get("gpus") else None
        lanes = _task_lanes(lines)
        for t in b["tasks"] + [x for x in ag if x not in b["tasks"]] + merges:
            rd, mark = _latest_task_run(T, t, tag, oc_cwd=oc_cwd)
            nm = (mark + t)[:24] if mark else t.replace("merge_%s_" % b["name"], "M:")[:24]   # USER 2026-12-22: whole names
            gj = rd + "/grade/grade.json"
            if t in ag: nm = (ag[t][0].upper() + ":" + t)[:24]
            glab = "cloud" if t in ag else _run_gpu_label(rd, bgpus_list)
            if glab == "7900 XTX" and lanes.get(t) and "7900b" in lanes.values():
                glab = "7900 s2" if lanes[t] == "7900b" else "7900 s1"
            if _os.path.exists(gj):
                g = _read_json_dict(gj)
                sh_s = _shell_count(rd)
                avg_st = _task_avg_stats(rd)
                if g is None:
                    nfail += 1
                    cell = (nm, C["r"], "FAIL", "", sh_s, "empty/invalid grade.json", glab or "-", avg_st)
                else:
                    cs = g.get("codesize") or {}
                    ok = g.get("build_ok") and g.get("hidden_total") and g.get("hidden_pass") == g.get("hidden_total") and not g.get("new_failures") and (g.get("commits") or 0) > 0 and not g.get("asan_failures")   # 2026-12-10: as grade.py: ASan failures fail it
                    npass += bool(ok); nfail += not ok
                    up = max([v["bigger"] for v in cs.values()] or [0]); fl = len(g.get("flaky") or [])
                    why = "" if ok else ("no commit" if not g.get("commits") else "suite +%d" % len(g.get("new_failures") or []) if g.get("new_failures") else "no build" if not g.get("build_ok") else "ASan %d" % len(g.get("asan_failures")) if g.get("asan_failures") else "")
                    nb = len(g.get("base_failures") or [])
                    jv = verdict.get(t)
                    jtxt = (C["y"] + "judging..." + C["x"] + ", ") if t == judging_task else (
                        "" if jv is None else (C["g"] + "judge YES" + C["x"] + ", " if jv else C["r"] + "judge NO" + C["x"] + ", "))
                    cell = (nm, C["g"] if ok else C["r"], "PASS" if ok else "FAIL", "%.1f" % ((g.get("wallclock_s") or 0) / 60), sh_s,
                        jtxt + "hidden %s/%s%s%s%s%s" % (g.get("hidden_pass"), g.get("hidden_total"),
                        (", " + C["y"] + "%d functions bigger" % up + C["x"]) if up else "", (", " + C["r"] + "%d flaky" % fl + C["x"]) if fl else "",
                        (", " + C["r"] + why + C["x"]) if why else "", ((", " + ctx_info(rd, False)) if ctx_info(rd, False) else "") +
                        ((C["d"] + "   (%d suite tests fail on the base too: not counted)" % nb + C["x"]) if nb else "")), glab or "-", avg_st)
            elif t in ag and _os.path.exists(rd + "/agent.start"):
                el = (time.time() - int(open(rd + "/agent.start").read().split()[0])) / 60
                nc = int(_os.popen("git -C %s rev-list --count HEAD 2>/dev/null" % (rd + "/work")).read().strip() or 1) - 1
                dirty = len(_os.popen("git -C %s status --short 2>/dev/null" % (rd + "/work")).read().splitlines())
                cell = (nm, C["y"], ag[t], "%.1f" % el, "", "%d files changed, %d commits" % (dirty, nc), "cloud", ("", "", "", ""))
            elif _os.path.exists(rd + "/work"):
                sh_s = _shell_count(rd) or "0"
                st0 = [l.split()[0] for l in lines if re.search(r" %s: (?:Qwen\S*|Flash-Next|Glimmer|NemoChonk)(?: \([^)]+\))? (?:start|resumes)" % re.escape(t), l)]   # the last start: this run's
                el = 0
                if st0:
                    h, mi, se = map(int, st0[-1].split(":")); now = time.localtime()
                    el = ((now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec) - (h * 3600 + mi * 60 + se)) % 86400 / 60
                gr = _os.path.exists(rd + "/grade")
                rw = _os.path.realpath(rd + "/work")   # 2026-12-10: opencode's cwd is the real path (~/bench-work is a link)
                live = gr or any(c == rw or c.startswith(rw + "/") for c in oc_cwd)
                if not live:
                    cell = (nm, C["d"], "stopped", "", sh_s, "no opencode in its tree (stopped or crashed run)", glab or "-", ("", "", "", ""))
                else:
                    cell = (nm, C["y"], "grading" if gr else "fixing", "%.1f" % el, sh_s, ("hidden tests and suite run now, " if gr else "") + ctx_info(rd, not gr), glab or "-", ("", "", "", ""))
            else:
                # a task prep dropped (report closed, x86_64 only, no hidden test) never gets a tree: not waiting
                sk = next((l for l in reversed(lines) if re.match(r"\S+ %s: .*(task skipped|task dropped)" % re.escape(t), l)), "")
                if sk:
                    why = re.sub(r"^\S+ %s: (report \S+ )?" % re.escape(t), "", sk)
                    cell = (nm, C["d"], "skipped", "", "", why, "-", ("", "", "", ""))
                else:
                    cell = (nm, C["d"], "queued", "", "", "", "-", ("", "", "", ""))
            if t == judging_task: judged_cell = len(cells)
            if cell[2] not in ("queued", "skipped"):
                cell = cell[:5] + (task_links(T, bd, t, rd) + cell[5],) + cell[6:]
            cells.append(cell)
            prevs.append(_prev_attempt(rd, tag, lines, t, bgpus_list) if cell[2] not in ("queued", "skipped") else "")
        judged = cells[judged_cell] if judged_cell is not None else None
        live_cell = any(c[2] in ("fixing", "grading") or c[2] in ag.values() for c in cells)
        live_batch = run or live_cell or unit_active("bench-go") or any(re.search(r"\bbatch\.py\b", c) and b["name"] in c for c in procs())
        batch_mtime = max([_os.path.getmtime(p) for p in glob.glob(bd + "/*") if _os.path.isfile(p)] or [0])
        if clr and not live_batch and batch_mtime <= clr:
            continue
        if not done and oc.get("ok") is False and oc.get("text"):
            stage = oc["text"]
        else:
            stage = batch_stage(bd, lines, done)
            if not done and _os.path.exists(bd + "/batch.out"):
                quiet = (time.time() - _os.path.getmtime(bd + "/batch.out")) / 60
                now = batch_now(bd)
                if now or quiet >= 1:
                    stage = "%s   [now: %s; log quiet %.0f min]" % (stage, now or "?", quiet)
        bname = "batch " + b["name"]
        bgpus = (" [%s]" % fmt_gpus(b.get("gpus"))) if b.get("gpus") else ""
        lk = link(bd + "/review/REPORT.md", bname)
        out.append("%s%s%s %s  %2d pass %2d fail %2d left   %s" % (lk or bname, " " * max(0, 14 - len(bname)), bgpus, st, npass, nfail, sum(1 for c in cells if c[2] != "skipped") - npass - nfail, stage[:max(20, W - 64)]))
        # USER 2026-12-04: one row per task, columns like the table above
        nw = max([len(c[0]) for c in cells] + [12])
        pw = min(64, max([len(x) for x in prevs] + [0]))   # the column exists only while a shown task is a later attempt
        phead = ("%-*s " % (pw, "before > why (fallback)")) if pw else ""
        out.append(C["d"] + "   %-*s %-8s %-8s %5s %6s %5s %5s %4s %4s  %s%s" % (
            nw, "task", "gpu", "state", "min", "shells", "pp/s", "tg/s", "dft", "hit%", phead, "result") + C["x"])
        # USER 2026-12-16: at most 2 queued rows so more finished and ongoing tasks stay visible
        max_que = 2
        act_c = [c for c in cells if c[2] in ("fixing", "grading") or c[2] in ag.values() or c is judged]
        que_c = [c for c in cells if c[2] == "queued"]
        fin_c = [c for c in cells if c not in act_c and c not in que_c]
        keep_fin = max(2, 8 - len(act_c) - min(max_que, len(que_c)))
        shown = fin_c[-keep_fin:] + act_c + que_c[:max_que]
        if len(fin_c) > keep_fin:
            out.append(C["d"] + "   ... %d finished above" % (len(fin_c) - keep_fin) + C["x"])
        for c in sorted(shown, key=cells.index):
            pp_s, tg_s, dft_s, hit_s = c[7]
            pv = prevs[cells.index(c)]
            pcell = ("%-*s " % (pw, (pv[:pw - 1] + "…") if len(pv) > pw else pv)) if pw else ""
            row = "   %-*s %-8s %s%-8s%s %5s %6s %5s %5s %4s %4s  %s%s" % (
                nw, c[0], c[6], c[1], c[2], C["x"], c[3], c[4], pp_s, tg_s, dft_s, hit_s, pcell, c[5])
            out.append((C["d"] + re.sub(r"\033\[[0-9;]*m", "", row) + C["x"]) if c[2] == "queued" else row)
        if len(que_c) > max_que:
            out.append(C["d"] + "   ... %d more queued" % (len(que_c) - max_que) + C["x"])
        nb += 1
    return out


# ---------------------------------------------------------------- bugfix mode and queue (USER 2026-12-05)
import fcntl
BENCH = CFG.BENCH
BW = CFG.BENCH_WORK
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


def q_label(x):
    g = "[%s] " % fmt_gpus(x.get("gpus"))
    if x.get("continue"):
        extra = [v for v in (x.get("model"), ("effort " + x["effort"]) if x.get("effort") else "", x.get("mode"), x.get("backend"), os.path.basename(x["strata_cfg"]) if x.get("strata_cfg") else "") if v]
        ex = (" {" + ", ".join(extra) + "}") if extra else ""
        return g + "continue " + x["continue"] + ex + ((" (%s)" % ", ".join(x["reports"])) if x.get("reports") else "")
    return g + ("{effort %s} " % x["effort"] if x.get("effort") else "") + ", ".join(x.get("reports") or [])


def _running_batch_summary(x):
    """Live sub-stage for the running bugfix queue item (from its batch.out / live processes / judge)."""
    b = x.get("continue")
    if not b:
        bjs = sorted(glob.glob(BW + "/batches/*/batch.json"),
                     key=lambda p: os.path.getmtime(os.path.dirname(p) + "/batch.out")
                     if os.path.exists(os.path.dirname(p) + "/batch.out") else os.path.getmtime(p))
        b = os.path.basename(os.path.dirname(bjs[-1])) if bjs else ""
    if not b: return ""
    bd = os.path.join(BW, "batches", b)
    if not os.path.isdir(bd): return ""
    done = os.path.exists(bd + "/ACCEPTED") or os.path.exists(bd + "/DELIVERED")
    try: lines = [l for l in open(bd + "/batch.out").read().splitlines() if l.strip()]
    except OSError: lines = []
    if not lines: return ""
    st = batch_stage(bd, lines, done)
    now = "" if done else batch_now(bd)
    return "%s — %s%s" % (b, st, (" [%s]" % now) if now else "")


def queue_rows(clr=0):
    """the bugfix queue for the monitor: the running item with its time, how many wait"""
    q = q_load(); out = []
    active = unit_active(RUNNER_UNIT) or unit_active("bench-go") or any(re.search(r"\bbatch\.py\b", c) for c in procs())
    if clr and not active and not q["queue"] and (not os.path.exists(QUEUE) or os.path.getmtime(QUEUE) <= clr):
        return []
    if q["running"]:
        x = q["running"]
        sub = _running_batch_summary(x)
        lbl = q_label(x)
        if sub and len(x.get("reports") or []) > 1:
            r0 = x["reports"][0]
            lbl = "[%s] %d reports (%s, +%d)" % (fmt_gpus(x.get("gpus")), len(x["reports"]), r0, len(x["reports"]) - 1)
        out.append(C["y"] + "bugfix queue: #%d running %s: %s%s" % (
            x["id"], q_took(x["started"]), lbl, ("  |  " + sub) if sub else "") + C["x"])
    if q["queue"]:
        out.append("bugfix queue: %d waiting (%s)" % (len(q["queue"]), ", ".join("#%d [%s]" % (x["id"], fmt_gpus(x.get("gpus"))) for x in q["queue"])))
    return out


def _q_start_runner():
    if not unit_active(RUNNER_UNIT):
        subprocess.run(["systemctl", "--user", "reset-failed", RUNNER_UNIT], capture_output=True)
        subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + RUNNER_UNIT,
                        "-p", "StandardOutput=append:" + BW + "/bugfix-queue.log", "-p", "StandardError=inherit",
                        sys.executable, os.path.abspath(__file__), "--runner"])
        invalidate_units()


def _q_enqueue(entry):
    with qlock():
        q = q_load()
        n = 1 + max([x["id"] for x in q["queue"] + q["done"] + ([q["running"]] if q["running"] else [])], default=0)
        q["queue"].append(dict(entry, id=n, added=time.strftime("%F %T"))); q_save(q)
    _q_start_runner()
    return n


def q_add(slugs, gpus=None, model=None, effort=None):
    entry = {"reports": slugs, "gpus": parse_gpus(gpus)}
    if model: entry["model"] = model
    if effort: entry["effort"] = effort
    return _q_enqueue(entry)


def q_add_continue(batch_name, reports=None, gpus=None, mode=None, backend=None, strata_cfg=None, model=None, effort=None):
    entry = {"continue": batch_name, "reports": reports or [], "gpus": parse_gpus(gpus)}
    if model: entry["model"] = model
    if effort: entry["effort"] = effort
    if mode: entry["mode"] = mode
    if backend: entry["backend"] = backend
    if strata_cfg: entry["strata_cfg"] = strata_cfg
    return _q_enqueue(entry)


def q_set_gpus(qid, gpus):
    with qlock():
        q = q_load()
        for x in q["queue"]:
            if x.get("id") == qid:
                x["gpus"] = parse_gpus(gpus)
                q_save(q)
                return x
    return None


def q_remove_id(qid):
    with qlock():
        q = q_load()
        rem = [x for x in q["queue"] if x.get("id") == qid]
        if not rem: return None
        q["queue"] = [x for x in q["queue"] if x.get("id") != qid]; q_save(q)
        return rem[0]


def q_clear_running(rc="removed"):
    if unit_active(RUNNER_UNIT) or unit_active("bench-go"): return None
    with qlock():
        q = q_load(); x = q.get("running")
        if not x: return None
        x["ended"] = time.strftime("%F %T"); x["rc"] = rc
        q["running"] = None; q["done"].append(x); q_save(q)
        return x


def q_drop_last():
    with qlock():
        q = q_load()
        if not q["queue"]: return None
        x = q["queue"].pop(); q_save(q); return x


_GPU_BUSY_CACHE = {"t": 0.0, "v": "", "gpus": ()}
def gpu_busy(cached=False, gpus=None):
    """why a batch may not start now ('' = it may): a batch runs, or someone holds the needed GPU(s)"""
    gs = tuple(parse_gpus(gpus))
    if cached and time.time() - _GPU_CACHE_TTL(gs) <= 2 and _GPU_BUSY_CACHE["t"] > 0:
        return _GPU_BUSY_CACHE["v"]
    res = ""
    if unit_active("bench-go"): res = "bench-go runs"
    elif any(re.search(r"\bbatch\.py (base|add|auto|run|go|approve|merge|judge|refix|fallback|deliver)\b", c) for c in procs()):
        res = "a batch runs"
    elif host.remote():
        res = host.query("busy", 5.0, "LLM host %s unreachable" % host.HOST)
    else:
        if "7900" in gs:
            try:
                llm_p = CFG.LLMUTILS
                if llm_p not in sys.path: sys.path.insert(0, llm_p)
                from llmutils.client import Client
                h = Client(name="bugdesk-queue").holder()
                if h and h.get("pid"):
                    # a holder that died keeps the card until the next claim reaps it (2026-12-06: the killed chat service)
                    try: os.kill(int(h["pid"]), 0)
                    except ProcessLookupError: h = None
                    except PermissionError: pass
                if h: res = "7900 XTX held by " + str(h.get("who") or h.get("name") or h)
            except Exception as e:
                res = "llmutils not reachable (%s)" % type(e).__name__
            if not res and (unit_active("strata-bench") or unit_active("llama-bench")):
                res = "7900 XTX held by active server"
        if not res and "b50" in gs and unit_active("strata-b50"):
            res = "B50 held by strata-b50"
    _GPU_BUSY_CACHE.update(t=time.time(), v=res, gpus=gs)
    return res


def _GPU_CACHE_TTL(gs):
    return _GPU_BUSY_CACHE["t"] if _GPU_BUSY_CACHE.get("gpus") == gs else 0.0


def runner():
    """`bugdesk.py --runner` (unit bugdesk-queue): one queue item after the other (`batch.py go --reports` or continue)."""
    def say(m): print(time.strftime("%F %T"), m, flush=True)
    last = None
    while True:
        with qlock():
            q = q_load()
            if not q["queue"]:
                say("queue empty: the runner ends"); return 0
            next_item = q["queue"][0]
            next_gpus = parse_gpus(next_item.get("gpus"))
            next_model = next_item.get("model") or ""
        # NemoChonk must run solo: never alongside B50 (and nothing starts while NemoChonk runs)
        check_gpus = ("7900", "b50") if next_model == "nemochonk" else next_gpus
        why = gpu_busy(gpus=check_gpus)
        if not why and next_model != "nemochonk":
            with qlock():
                run_now = q_load().get("running")
            if run_now and (run_now.get("model") or "") == "nemochonk":
                why = "NemoChonk runs solo"
        if why:
            if why != last: say("waits (%s): %s" % (fmt_gpus(next_gpus), why)); last = why
            time.sleep(60); continue
        last = None
        with qlock():
            q = q_load()
            if q.get("running") and not unit_active("bench-go"):
                old = q["running"]; old["ended"] = time.strftime("%F %T"); old["rc"] = "interrupted"
                q["running"] = None; q["done"].append(old)
            if not q["queue"]: q_save(q); continue
            item = q["queue"].pop(0); item["started"] = time.strftime("%F %T")
            gpus = parse_gpus(item.get("gpus")); item["gpus"] = gpus
            q["running"] = item; q_save(q)
        garg = ",".join(gpus)
        b = item.get("continue")
        if b:
            if not re.fullmatch(r"[\w.-]+", b):
                say("item %d: invalid batch name %r" % (item["id"], b))
                rc, batch_res = 2, b
            else:
                bd = os.path.join(BW, "batches", b)
                try: os.remove(bd + "/STOPPED")
                except OSError: pass
                approve_only = (item.get("mode") == "approve") if item.get("mode") in ("auto", "approve") else (
                    os.path.exists(bd + "/READY_FOR_REVIEW") and os.path.exists(bd + "/review/judge.json"))
                env_parts, hold = model_launch(item.get("model"), approve_only, item.get("effort"))
                env_parts.insert(0, "BENCH_GPUS=%s" % garg)
                cmd = ("./batch.py approve %s --gpus %s" % (b, garg)) if approve_only else (
                    "%s./batch.py auto %s --gpus %s && ./batch.py approve %s --gpus %s" % (hold, b, garg, b, garg))
                if item.get("backend"): env_parts.append("BENCH_BACKEND=%s" % shlex.quote(item["backend"]))
                if item.get("strata_cfg"): env_parts.append("BENCH_STRATA_CFG_7900=%s" % shlex.quote(item["strata_cfg"]))
                say("item %d [%s]: %s %s" % (item["id"], fmt_gpus(gpus), " ".join(env_parts), cmd))
                subprocess.run(["systemctl", "--user", "reset-failed", "bench-go"], capture_output=True)
                r = subprocess.run(["systemd-run", "--user", "--wait", "--collect", "--quiet", "--unit=bench-go",
                                    "--working-directory=" + BENCH, "/bin/bash", "-c",
                                    "%s %s >> %s/batches/go.out 2>&1" % (" ".join(env_parts), cmd, BW)])
                rc, batch_res = r.returncode, b
        else:
            model = item.get("model") or ""
            env_parts, hold = model_launch(model, effort=item.get("effort"))
            env_parts.insert(0, "BENCH_GPUS=%s" % garg)
            cmd = "%s./batch.py go --gpus %s --reports %s" % (hold, garg, ",".join(item["reports"]))
            mlab = (" [%s]" % model) if model else ""
            say("item %d [%s]%s: %s %s" % (item["id"], fmt_gpus(gpus), mlab, " ".join(env_parts), cmd))
            before = set(os.listdir(BW + "/batches"))
            subprocess.run(["systemctl", "--user", "reset-failed", "bench-go"], capture_output=True)
            r = subprocess.run(["systemd-run", "--user", "--wait", "--collect", "--quiet", "--unit=bench-go",
                                "--working-directory=" + BENCH, "/bin/bash", "-c",
                                "%s %s >> %s/batches/go.out 2>&1" % (" ".join(env_parts), cmd, BW)])
            rc, batch_res = r.returncode, ",".join(sorted(set(os.listdir(BW + "/batches")) - before))
        try:
            import bugdesk_cleanup
            bugdesk_cleanup.clean(apply=True, say=say)
        except Exception as e:   # the queue goes on; the copies wait for the next item
            say("cleanup failed: %r" % e)
        item.update(ended=time.strftime("%F %T"), rc=rc, batch=batch_res)
        say("item %d ended rc=%d batch=%s" % (item["id"], rc, item["batch"]))
        with qlock():
            q = q_load(); q["running"] = None; q["done"].append(item); q_save(q)


MODEL_CHOICES = (
    ("muse-glimmer", "Muse Glimmer 1.5 (dflash) [default]"),
    ("nemochonk", "NemoChonk 95B (Strata, solo only)"),
    ("qwen4-q8", "Qwen4-35B Q8 (Strata)"),
    ("flash-next", "Flash-Next (Strata)"),
    ("", "default Strata (Qwen4)"),
)
B50_MODELS = ("", "qwen4-q8")
MODEL_STRATA_CFGS = {
    "nemochonk": "/shared/data/models/nemochonk/strata-nemochonk-1m.json",
    "qwen4-q8": "/shared/data/strata-q8/strata-q8.json",
    "flash-next": os.path.expanduser("~/repos/Strata-new/strata-qwen-iq3_xxs.json"),
}


# USER 2026-12-21: reasoning effort per queue item. run.py (BENCH_EFFORT) hands it to the chat template of a llama-server
# model: Muse Glimmer low|medium|high|xhigh (the template's default, and so what a run without one uses, is xhigh)
EFFORT_CHOICES = (("", "template default (xhigh)"), ("low", "low"), ("medium", "medium"), ("high", "high"), ("xhigh", "xhigh"))
EFFORT_MODELS = ("muse-glimmer",)


def model_launch(model, approve_only=False, effort=None):
    """(env assignments, command prefix) that run a batch.py subcommand on `model`. The prefix (llama_hold) covers one
    command: `approve` must stay outside it, its judge waits until the llama-server has given the card back."""
    if model == "muse-glimmer":
        if approve_only: return [], ""
        return (["BENCH_BACKEND=llama", "BENCH_MODEL=bench/muse-glimmer",
                 "LLAMA_BIN=%s/repos/llama.cpp-master/build-hip/bin/llama-server" % os.path.expanduser("~")]
                + (["BENCH_EFFORT=%s" % shlex.quote(effort)] if effort else []),
                "python3 llama_hold.py muse-glimmer -- ")
    if model in MODEL_STRATA_CFGS:
        # 2026-12-21: BENCH_MODEL too, else batch.py hands the NemoChonk engine to opencode as "Qwen4" (its 256K window, its sampler)
        return (["BENCH_BACKEND=strata", "BENCH_STRATA_CFG_7900=%s" % shlex.quote(MODEL_STRATA_CFGS[model])]
                + (["BENCH_MODEL=bench/nemochonk"] if model == "nemochonk" else []), "")
    return [], ""


def model_gpu_why(model, gpus):
    """why `model` cannot continue a batch on `gpus` ('' = it can)"""
    gpus = parse_gpus(gpus)
    if model == "muse-glimmer" and "7900" in gpus: return ""   # with the B50 its worker runs Qwen4 there
    if model in ("muse-glimmer", "nemochonk", "flash-next") and gpus != ["7900"]:
        return "%s runs on the 7900 only (g sets the GPUs)" % model
    return ""


def batch_model(name, created, q):
    """the model the queue last ran batch `name` on ('' = the default)"""
    for x in ([q["running"]] if q.get("running") else []) + (q.get("done") or [])[::-1]:
        if x.get("continue"):
            if x["continue"] == name: return x.get("model") or ""
        elif name in (x.get("batch") or "").split(",") or (   # an interrupted go has no batch name: by its time
                not x.get("batch") and x.get("started") and created and x["started"] <= created <= (x.get("ended") or "9")):
            return x.get("model") or ""
    return ""
# USER 2026-12-22: default GPUs = the 7900 alone (GPU_CHOICES[0]); the B50 landed 4 of 13 tasks at ~45 min each (q62-q70)
BF = {"on": False, "rows": [], "t": 0, "cur": 0, "marked": set(), "filter": 0, "gpu": 0, "model": 0, "effort": 0, "msg": "", "busy": False}
FILTERS = ("to do", "all", "not merged", "S", "M", "L", "has task", "not auto")
WHY = {"has a task": "has task", "skipped": "mk_task skip", "no runnable ```c main": "no c main", "size L": "size L",
       "not a correctness report": "not wrong-code",
       "invalid-input / diagnostic (not runnable oracle)": "invalid/diag"}


def _bf_fetch():
    try:
        r = subprocess.run([sys.executable, BENCH + "/batch.py", "reports", "--json"], capture_output=True, text=True,
                           cwd=BENCH, timeout=120)
        try:
            BF["rows"] = json.loads(r.stdout)
            if BF["msg"] == "reloading...": BF["msg"] = "reloaded"
        except ValueError:
            BF["msg"] = "batch.py reports failed: " + ((r.stderr.strip().splitlines() or ["?"])[-1])
    except Exception as e:
        BF["msg"] = "batch.py reports failed: " + str(e)
    BF["t"] = time.time()


def _bf_start_refresh(force=False):
    if BF["busy"]: return
    if not force and time.time() - BF["t"] <= 30 and BF["t"] > 0: return
    BF["busy"] = True
    def go():
        try: _bf_fetch()
        finally:
            BF["busy"] = False
            _wake()
    threading.Thread(target=go, daemon=True).start()


def bf_rows(sync=False):
    if sync or ("--once" in sys.argv and not BF["rows"] and BF["t"] == 0):
        _bf_fetch()
    elif time.time() - BF["t"] > 30:
        _bf_start_refresh()
    f = FILTERS[BF["filter"]]; rows = BF["rows"]
    if f == "to do":   # a report whose batch died keeps its task: it was in no default list (q60, 2026-12-21)
        rows = [x for x in rows if x["auto"] or x["task"]]
    elif f in ("S", "M", "L"): rows = [x for x in rows if x["size"] == f]
    elif f == "has task": rows = [x for x in rows if x["task"]]
    elif f == "not auto": rows = [x for x in rows if not x["auto"]]
    elif f == "not merged": rows = [x for x in rows if x.get("nogo")]   # USER 2026-12-22: rejected / failed / not delivered
    return rows


def bugfix_screen():
    W, H = shutil.get_terminal_size((150, 45))
    gpu_val, gpu_lab = GPU_CHOICES[BF["gpu"]]
    mod_val, mod_lab = MODEL_CHOICES[BF["model"]]
    eff_lab = EFFORT_CHOICES[BF["effort"]][1] if mod_val in EFFORT_MODELS else "n/a for this model"
    o = [C["b"] + "Bug desk: bugfix  " + time.strftime("%T") + C["x"] + "   " + gpu(),
         C["d"] + "up/down j/k  PgUp/PgDn  space mark  a all  u unmark  f filter: %s  "
         "g gpu: %s  m model: %s  e effort: %s  Enter queue  d drop last  r reload" % (FILTERS[BF["filter"]], gpu_lab, mod_lab, eff_lab) + C["x"]]
    q = q_load(); act = unit_active(RUNNER_UNIT)
    next_gpus = q["queue"][0].get("gpus") if q["queue"] else gpu_val
    busy = gpu_busy(cached=True, gpus=next_gpus) if (q["queue"] or act) else ""
    ql = [sep("queue: runner %s%s" % ("active" if act else "idle", ", waits: " + busy if busy and q["queue"] else ""), W)]
    inq = {}
    if q["running"]:
        x = q["running"]
        if act or unit_active("bench-go"):
            ql.append(C["y"] + "running #%d since %s (%s): %s" % (x["id"], x["started"][11:], q_took(x["started"]), q_label(x)) + C["x"])
        else:   # the runner is gone: the entry is left over from an interrupted run (the runner moves it to done on its next start)
            ql.append(C["d"] + "stale   #%d since %s: %s (no runner, no batch of the queue runs)" % (x["id"], x["started"][5:16], q_label(x)) + C["x"])
        for s in x.get("reports") or []: inq[s] = "R"
    for x in q["queue"][:2]:
        ql.append("queued  #%d (%d): %s" % (x["id"], len(x.get("reports") or []), q_label(x)))
    if len(q["queue"]) > 2:
        ql.append(C["d"] + "... %d more queued" % (len(q["queue"]) - 2) + C["x"])
    for x in q["queue"]:
        for s in x.get("reports") or []: inq.setdefault(s, "Q")
    for x in q["done"][-max(1, min(3, 6 - len(ql))):]:
        # USER 2026-12-11: whether the batch was delivered (batch.py writes batches/B/OUTCOME)
        oc = q_outcome(x.get("batch"))
        # 2026-12-22: OUTCOME is the batch's, the last run's: a run that stopped before it (rc != 0) is not that outcome
        # (a stopped unit ends with rc 0 too: the outcome written after this run ended belongs to a later run)
        if oc and x.get("ended") and (_sess_ts(oc.get("at")) or 0) - (_sess_ts(x["ended"]) or 0) > 60:
            oc = {"ok": None, "text": "stopped before the end; a later run finished the batch"}
            col, what = C["d"], "STOPPED"
        else:
            col, what = (C["g"], "DELIVERED") if oc.get("ok") else (C["r"], "NOT DELIVERED") if oc.get("ok") is False else \
                (C["d"], "nothing") if oc else (C["d"], "rc=%s" % x.get("rc"))
        ql.append(C["d"] + "done    #%d %s batch %s: " % (x["id"], x.get("ended", "")[5:16], x.get("batch") or "-") + col + what
                  + C["x"] + C["d"] + " " + (oc.get("text") or q_label(x)) + C["x"])
    o += [""] + [(l if len(re.sub(r"\033\[[0-9;]*m", "", l)) <= W else l[:W - 1] + "…") for l in ql][:6]
    o += [""] + batch_rows(W)[:24]
    rows = bf_rows(); n = len(rows)
    BF["cur"] = max(0, min(BF["cur"], max(0, n - 1)))
    loading = " (refreshing...)" if BF["busy"] else ""
    o += ["", sep("open reports: %d shown (filter %s) of %d, %d marked; size S/M/L, state: Q queued R running, auto = go N "
                  "would take it%s" % (n, FILTERS[BF["filter"]], len(BF["rows"]), len(BF["marked"]), loading), W)]
    h = max(3, H - 2 - len(o))
    top = max(0, min(BF["cur"] - h // 2, max(0, n - h)))
    sc = {"S": C["g"], "M": C["y"], "L": C["r"]}
    if not n and BF["busy"]:
        o.append(C["d"] + "loading open reports (batch.py reports)..." + C["x"])
    for i in range(top, min(n, top + h)):
        x = rows[i]; cur = i == BF["cur"]
        st = inq.get(x["slug"]) or ("auto" if x["auto"] else WHY.get(x["why"].split(":")[0], x["why"][:12]))
        line = "%s [%s] %s%s%s  %-14s %-12s %-52s %s" % (">" if cur else " ", "x" if x["slug"] in BF["marked"] else " ",
                                                      sc.get(x["size"], ""), x["size"], C["x"], st, (x["task"] or "")[:12],
                                                      x["slug"][:52], ((C["b"] + "[feature] " + C["x"]) if x.get("feature") else "")
                                                      + ((C["r"] + "[" + x["nogo"] + "] " + C["x"]) if x.get("nogo") else "") + x["title"])
        o.append(_cut((C["b"] if cur else "") + line + C["x"], W))
    o = (o + [""] * H)[:H - 2] + [C["y"] + BF["msg"][:W - 1] + C["x"]]
    return [_cut(x, W) for x in o]


sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bugdesk_ai as AI
CH = {"on": False, "buf": "", "mode": "plan", "scroll": 0, "hist": None, "draft": "", "tab": None}
# USER 2026-12-06: the chat input keeps a history (Up/Down, across restarts) and suggests the commands as you type
CH_HIST = (CFG.CACHE + "/chat/input-history")


_CH_HIST_CACHE = {}
def ch_history():
    try:
        st = os.stat(CH_HIST); key = (st.st_mtime, st.st_size)
    except OSError: return []
    hit = _CH_HIST_CACHE.get(CH_HIST)
    if hit and hit[0] == key: return hit[1]
    res = [l.rstrip("\n").replace("\\n", "\n") for l in open(CH_HIST) if l.strip()][-500:]
    _CH_HIST_CACHE[CH_HIST] = (key, res)
    return res


def ch_remember(t):
    h = ch_history()
    if h and h[-1] == t: return
    os.makedirs(os.path.dirname(CH_HIST), exist_ok=True)
    with open(CH_HIST, "a") as f: f.write(t.replace("\n", "\\n") + "\n")


_CH_CMDS = None
def ch_commands():
    """[(word, usage, what)] from bugdesk_ai.HELP: a line '/cmd args  what' starts a command, indented lines go on"""
    global _CH_CMDS
    if _CH_CMDS is not None: return _CH_CMDS
    out = []
    for l in AI.HELP.split("\n"):
        m = re.match(r"(/\w+)(.*?)(?:\s{2,}(.*))?$", l)
        if m: out.append([m[1], (m[1] + m[2]).strip(), (m[3] or "").strip()])
        elif l.startswith(" ") and out and len(out[-1][2]) < 110: out[-1][2] = (out[-1][2] + " " + l.strip()).strip()
    have = {c[0] for c in out}   # the ones HELP names only inside another line
    out += [c for c in (["/model", "/model plan|impl NAME", "the model of a mode"], ["/help", "/help", "the commands"])
            if c[0] not in have]
    _CH_CMDS = out
    return out


_AI_BR = {"t": 0, "v": []}


def _deliver_targets():
    if time.time() - _AI_BR["t"] > 5:
        _AI_BR["v"] = AI._unmerged_ai_branches(AI.TREE, AI.DELIVER_BRANCH) + [x["name"] for x in AI._pending_batches()]
        _AI_BR["t"] = time.time()
    return _AI_BR["v"]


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
            "/deliver": (["deliver/readonly"] if len(w) > 2 and w[-2] == "--onto"
                         else _deliver_targets() + ["--list", "--onto", "--no-test", "--keep", "--force",
                                                     "--accept", "--skip"]),
            "/selfdev": ["--deliver"], "/reload": [], "/check": ["--asan"],
            "/model": ["plan", "impl"] if len(w) == 2 else list(AI.MODELS)}.get(cmd, [])
    if cmd == "/triage" and len(w) > 2 and w[-2] == "--family":
        opts = ["regalloc", "thumb-codegen", "frontend-gen", "opt-engine", "x86_64", "asm", "preprocessor", "obj", "driver", "runtime"]
    words = [o for o in opts if o.startswith(last) and o != last]
    use = next((c for c in ch_commands() if c[0] == cmd), None)
    return words, ([use[1]] if use else []) + (["  " + "  ".join(words)] if words else [])


_CHAT_HIST_CACHE = {"key": None, "rows": []}
_CHAT_MSG_CACHE = {}
_CHAT_SB = {}
def _chat_history_rows(cleared, W):
    hp = AI._p("history.jsonl")
    try:
        st = os.stat(hp); fkey = (st.st_mtime, st.st_size, cleared, W, bool(C["x"]))
    except OSError:
        return []
    if _CHAT_HIST_CACHE["key"] == fkey:
        return _CHAT_HIST_CACHE["rows"]
    rows = []
    for h in AI.history(60):
        if h["ts"] < cleared and h["role"] != "system": continue
        mkey = (h["ts"], h["role"], h.get("mode"), h.get("model"), h["text"], tuple(h.get("links") or ()), W, bool(C["x"]))
        mrows = _CHAT_MSG_CACHE.get(mkey)
        if mrows is None:
            who = {"user": C["b"] + "you" + C["x"], "assistant": C["g"] + (h.get("model") or "ai") + C["x"],
                   "system": C["d"] + "sys" + C["x"]}.get(h["role"], h["role"])
            tag = " [%s]" % h["mode"] if h.get("mode") in ("implement", "deliver", "selfdev") else ""
            mrows = [C["d"] + "── " + h["ts"][11:] + " " + C["x"] + who + tag]
            for segs, code in md(h["text"], C["d"] if h["role"] == "system" else ""):
                for r in wrap(segs, W - 4, code): mrows.append("  " + r)
            ls = [link(x, os.path.basename(x)) for x in h.get("links") or []]
            if any(ls): mrows.append("  " + C["d"] + "files: " + C["x"] + "  ".join(x for x in ls if x))
            if len(_CHAT_MSG_CACHE) > 256: _CHAT_MSG_CACHE.clear()
            _CHAT_MSG_CACHE[mkey] = mrows
        rows.extend(mrows)
    _CHAT_HIST_CACHE["key"] = fkey
    _CHAT_HIST_CACHE["rows"] = rows
    return rows


def chat_screen():
    W, H = shutil.get_terminal_size((150, 45))
    st = AI.state(); svc = unit_active(AI.UNIT)
    mods = st["models"]
    mc = {"plan": C["g"], "implement": "\033[35m" if C["x"] else ""}
    o = [C["b"] + "Bug desk: AI chat  " + time.strftime("%T") + C["x"] + "   mode " + mc[CH["mode"]] + C["b"] + CH["mode"] + C["x"] +
         "   plan: %s   implement: %s   service: %s, %s" % (AI.MODELS[mods["plan"]]["label"], AI.MODELS[mods["implement"]]["label"],
                                                          "on" if svc else "off", st.get("status", "") + (", %d queued" % st["queued"] if svc and st.get("queued") else "")),
         C["d"] + "Tab mode (after / it completes)  Up/Down history  Enter send  Ctrl+Y copy last  F12 select/mouse  Esc monitor  / commands" + C["x"]]
    # the talk
    rows = _chat_history_rows(st.get("cleared", ""), W)
    # the stream of the request in progress
    ns = 12 if (st.get("status", "").startswith(("thinking", "report", "writing", "asking", "implementing", "resolving", "deliver", "self-developing"))) else 0
    sb = []
    sp = AI._p("stream.txt")
    if ns and os.path.exists(sp):
        with open(sp, "rb") as fh:
            size = fh.seek(0, 2); fh.seek(max(0, size - 32768)); txt = fh.read().decode("utf-8", "replace")
        if "\x01H" in txt: txt = txt[txt.rfind("\x01H"):]
        skey = (sp, size, W, bool(C["x"]))
        if _CHAT_SB.get("key") == skey: lines = _CHAT_SB["lines"]
        else:
            lines, _ = render_stream(txt, W)
            _CHAT_SB.update(key=skey, lines=lines)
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
    if k == "\x19":   # Ctrl+Y: copy last reply
        msg = next((h["text"] for h in reversed(AI.history(60)) if h["role"] != "user"), "")
        if msg: _clip(msg, "last reply")
        return
    if k in ("\r", "\n"):
        t = CH["buf"].strip()
        if t == "/copy":
            msg = next((h["text"] for h in reversed(AI.history(60)) if h["role"] != "user"), "")
            if msg: _clip(msg, "last reply")
            CH["buf"] = ""; return
        if t:
            ch_remember(t); CH["hist"] = None
            AI.send(t, CH["mode"]); invalidate_units(); CH["buf"] = ""; CH["scroll"] = 0
            if CH["mode"] == "implement": CH["mode"] = "plan"   # one implement run per Enter, then back to planning
        return
    if k.isprintable(): CH["buf"] += k


HELP_ON = {"on": False}
# USER 2026-12-06: the screens are tabs, F1-F4 pick one from anywhere (also in the chat) and the bar is always shown
TABS = (("monitor", "monitor"), ("bugfix", "bugfix"), ("chat", "AI chat"),
        ("help", "help"), ("verify", "verify"), ("sessions", "sessions"), ("opencode", "opencode"), ("features", "features"))
FKEYS = {"\033OP": 0, "\033OQ": 1, "\033OR": 2, "\033OS": 3,              # xterm, VTE (SS3)
         "\033[11~": 0, "\033[12~": 1, "\033[13~": 2, "\033[14~": 3,      # rxvt, older xterm
         "\033[[A": 0, "\033[[B": 1, "\033[[C": 2, "\033[[D": 3,         # the Linux console
         "\033[15~": 4, "\033[[E": 4,                                     # F5: verify
         "\033[17~": 5,                                                   # F6: sessions
         "\033[18~": 6,                                                   # F7: opencode
         "\033[19~": 7}                                                   # F8: features


def tab():
    if VW["on"]: return "view"
    if HC["on"]: return "claims"
    if OC["on"]: return "opencode"
    if FT["on"]: return "features"
    return "help" if HELP_ON["on"] else "chat" if CH["on"] else "verify" if VF["on"] else "sessions" if SS["on"] else "bugfix" if BF["on"] else "monitor"


def goto(name):
    HELP_ON["on"], CH["on"], VF["on"] = name == "help", name == "chat", name == "verify"
    VW["on"] = False
    HC["on"] = name == "claims"; OC["on"] = name == "opencode"; FT["on"] = name == "features"
    if (name == "sessions") != SS["on"]:
        SS["on"] = name == "sessions"; SS["msg"] = ""; SS["cfg"]["on"] = False
        if SS["on"]: _ss_start_refresh(force=True)
    if (name == "bugfix") != BF["on"]:
        BF["on"] = name == "bugfix"; BF["msg"] = ""
        if BF["on"]: _bf_start_refresh(force=True)


# ---------------------------------------------------------------- features tab
# USER 2026-12-21: docs/tasks, planned changes with visible and hidden tests; the screen is bugdesk_tasks.py's own
import bugdesk_tasks as TK
FT = {"on": False}


def features_screen():
    W, H = shutil.get_terminal_size((150, 45))
    return [_cut(x, W) for x in TK.screen(W, H, C)]


# ---------------------------------------------------------------- opencode tab
# USER 2026-12-21: pick a model, a task and a tree; Enter loads the model and opens the real opencode in this terminal
import bugdesk_opencode as OCM
OC = {"on": False, "model": None, "task": 0, "dir": 0, "cont": False, "open": False, "msg": "", "dirs": None}


def oc_wake():
    invalidate_units(); LAST_DRAW["dirty"] = True
    try: os.write(_WAKE_W, b"x")
    except OSError: pass


def oc_model():
    names = list(AI.MODELS)
    if OC["model"] not in names:
        w = OCM.last().get("model"); OC["model"] = w if w in names else names[0]
    return OC["model"]


def oc_reports():
    return sorted(BF["marked"])


def opencode_screen():
    W, H = shutil.get_terminal_size((150, 45))
    if OC["dirs"] is None: OC["dirs"] = OCM.worktrees()
    st, mod, txt = OCM.status(unit_active(OCM.UNIT)); cur = oc_model()
    col = {"ready": C["g"], "loading": C["y"]}.get(st, C["d"])
    o = [C["b"] + "Bug desk: opencode  " + time.strftime("%T") + C["x"] + "   " + gpu(),
         C["d"] + "up/down model   t task   w tree   e continue the last session: %s   Enter load + open   x unload   Esc monitor"
         % ("yes" if OC["cont"] else "no") + C["x"], "",
         "card: " + col + st + C["x"] + (" " + mod if mod else "") + (C["d"] + "   " + txt + C["x"] if txt and txt != st else ""), "",
         sep("model", W)]
    for n, m in AI.MODELS.items():
        o.append((C["b"] + " > " if n == cur else "   ") + "%-16s %-46s %4dk  %s" % (n, m["label"][:46], m["ctx"] // 1024, m["engine"])
                 + (C["g"] + "  loaded" if n == mod and st == "ready" else "") + C["x"])
    o += ["", sep("task (t)", W)]
    for i, (_, lab, _) in enumerate(OCM.TASKS):
        o.append((C["b"] + " > " if i == OC["task"] else "   ") + lab + C["x"])
    reps = oc_reports()
    o.append(C["d"] + "   marked in F2: " + (", ".join(reps) if reps else "none") + C["x"])
    o += ["", sep("tree (w)", W)]
    top = max(0, OC["dir"] - 5)
    for i, (lab, _) in list(enumerate(OC["dirs"]))[top:top + 7]:
        o.append((C["b"] + " > " if i == OC["dir"] else "   ") + lab + C["x"])
    return [_cut(x, W) for x in (o + [""] * H)[:H - 3] + [C["y"] + OC["msg"] + C["x"]]]


def opencode_key(k):
    names = list(AI.MODELS); i = names.index(oc_model())
    if k == "\033": goto("monitor")
    elif k in ("j", "\033[B"): OC["model"] = names[min(len(names) - 1, i + 1)]; OC["open"] = False
    elif k in ("k", "\033[A"): OC["model"] = names[max(0, i - 1)]; OC["open"] = False
    elif k == "t":
        OC["task"] = (OC["task"] + 1) % len(OCM.TASKS)
        if OCM.TASKS[OC["task"]][0] == "fix" and OC["dir"] == 0: OC["dir"] = 1   # a fix never in the shared tree by default
    elif k == "w": OC["dir"] = (OC["dir"] + 1) % len(OC["dirs"] or [0])
    elif k == "e": OC["cont"] = not OC["cont"]
    elif k == "r": OC["dirs"] = None
    elif k == "x":
        OC["open"] = False
        if OCM.status(unit_active(OCM.UNIT))[0] == "off": OC["msg"] = "no model is loaded"
        else: OCM.unload(oc_wake); OC["msg"] = "unloading: the card is given back"
    elif k in ("\r", "\n"):
        try: OCM.prompt_for(OCM.TASKS[OC["task"]][0], oc_reports())
        except ValueError as e: OC["msg"] = str(e); return
        if OC["cont"] and not (OC["dirs"] or OCM.worktrees())[OC["dir"]][1]:
            OC["msg"] = "a new worktree has no session to continue: pick a tree (w) or turn e off"; return
        st, mod, _ = OCM.status(unit_active(OCM.UNIT))
        OCM.remember(model=OC["model"]); OC["open"] = True
        if st == "off" or mod != OC["model"]:
            if OCM.S["busy"]: OC["msg"] = "busy: " + OCM.S["busy"]; OC["open"] = False; return
            OCM.load(OC["model"], oc_wake); invalidate_units()
            OC["msg"] = "loading %s; opencode opens when it is ready (Esc keeps it loading, x stops)" % OC["model"]


def oc_tick(suspend):
    """every turn of the main loop: open opencode when its model is ready, give an unused card back"""
    st, mod, _ = OCM.status(unit_active(OCM.UNIT))
    if OC["on"] and OC["open"]:
        if st == "ready" and mod == OC["model"]:
            OC["open"] = False; oc_open(suspend)
        elif st == "off" and not OCM.S["busy"] and time.time() - OCM.S["used"] > 5:
            OC["open"] = False; OC["msg"] = "%s did not load: see the card line" % OC["model"]
    if st == "ready" and OCM.S["mine"] and not OCM.S["busy"] and time.time() - OCM.S["used"] > OCM.IDLE:
        OCM.unload(oc_wake); OC["msg"] = "%s unloaded: %d min without opencode" % (mod, OCM.IDLE // 60)


def oc_open(suspend):
    lab, path = OC["dirs"][OC["dir"]]; new = None
    try:
        prompt = OCM.prompt_for(OCM.TASKS[OC["task"]][0], oc_reports())
        with suspend():
            if not path:
                print("bugdesk: making a worktree...", flush=True)
                new = OCM.new_worktree(); path = new[0]
            try:
                with OCM.Server(OC["model"], path, os.path.realpath(path) == os.path.realpath(AI.TREE)) as srv:
                    rc = srv.window(srv.session(prompt, OC["cont"]))
                note = "opencode ended (exit %d)" % rc
            except (OSError, RuntimeError) as e: note = "opencode did not start: %s" % e
            except SystemExit:   # the terminal was closed
                if new: OCM.close_worktree(*new)
                raise
            OC["msg"] = note + ("; " + OCM.close_worktree(*new) if new else "")
    except (OSError, RuntimeError, ValueError) as e:
        OC["msg"] = "opencode did not start: %s" % e
    OCM.S["used"] = time.time(); OC["dirs"] = None; LAST_DRAW.update(lines=None, dirty=True)


def tab_spans():
    """[(first column, last column, tab)] of the tab bar, 1-based: where a click picks a tab (USER 2026-12-06)"""
    out, x = [], 1
    for i, (k, label) in enumerate(TABS):
        n = len(" F%d %s " % (i + 1, label)); out.append((x, x + n - 1, k)); x += n + 1
    return out


_NOTICE_CACHE = {"key": None, "v": []}
_HC_CACHE = {"key": None, "v": []}
CLAIMS = BW + "/hidden-claims.json"
HC = {"on": False, "cur": 0, "scroll": 0, "msg": "", "show_all": False}


def _hc_all():
    try:
        d = json.load(open(CLAIMS))
        return list(d.get("claims") or []) if isinstance(d, dict) else []
    except (OSError, ValueError):
        return []


def _hc_pending():
    try:
        st = os.stat(CLAIMS); key = (st.st_mtime, st.st_size)
    except OSError:
        return []
    if _HC_CACHE["key"] == key:
        return _HC_CACHE["v"]
    v = [c for c in _hc_all() if c.get("status") == "pending"]
    _HC_CACHE.update(key=key, v=v)
    return v


def _hc_decide(cid, status, note=""):
    os.makedirs(os.path.dirname(CLAIMS), exist_ok=True)
    with open(CLAIMS + ".lock", "w") as lf:
        fcntl.flock(lf, fcntl.LOCK_EX)
        claims = _hc_all()
        target = next((c for c in claims if c.get("id") == cid), None)
        if not target:
            fcntl.flock(lf, fcntl.LOCK_UN)
            return None
        target["status"] = status
        target["decided"] = time.strftime("%F %T")
        if note:
            target["decision_note"] = note
        if status == "approved":
            t = target.get("task") or ""
            for base_dir in (os.path.join(BW, t, "hidden"), os.path.join(BENCH, "tasks", t, "hidden")):
                if not os.path.isdir(base_dir):
                    continue
                for fname, txt in (target.get("files") or {}).items():
                    if "/" in fname or "\\" in fname or fname in ("", ".", ".."):
                        continue
                    dst = os.path.join(base_dir, fname)
                    if os.path.isfile(dst):
                        with open(dst, "w", encoding="utf-8") as df:
                            df.write(txt)
        tmp = CLAIMS + ".tmp"
        with open(tmp, "w", encoding="utf-8") as tf:
            json.dump({"claims": claims}, tf, indent=1)
        os.replace(tmp, CLAIMS)
        fcntl.flock(lf, fcntl.LOCK_UN)
    _HC_CACHE["key"] = None
    return target


def _unseen_notices():
    import bugdesk_verify as BV
    try:
        st = os.stat(BV.NOTIFY); key = (st.st_mtime, st.st_size)
    except OSError:
        return []
    if _NOTICE_CACHE["key"] == key:
        return _NOTICE_CACHE["v"]
    v = [n for n in BV.notices() if not n.get("seen")][-3:]
    _NOTICE_CACHE.update(key=key, v=v)
    return v


def notice_bar(W):
    """one line per pending hidden-test claim + unseen notice of bugdesk_verify (the last 3)"""
    out = []
    try:
        hcs = _hc_pending()
    except Exception:
        hcs = []
    for c in hcs[:3]:
        t = " ! HIDDEN TEST #%s  %s / %s " % (c.get("id"), c.get("batch"), c.get("task"))
        out.append(_cut((("\033[43;30;1m") if C["x"] else "") + t + C["x"] + C["d"]
                        + "  click or H: review claim (y approve / n reject)" + C["x"], W))
    try:
        ns = _unseen_notices()
    except Exception: return out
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
    if b in (64, 65) and HC["on"]: HC["scroll"] = max(0, HC["scroll"] + (-3 if b == 64 else 3)); return
    if b in (64, 65): return handle("\033[5~" if b == 64 else "\033[6~")
    hit = next((f for yy, a, z, f in LINKS if b == 0 and yy == y and a <= x <= z), None)
    if hit: open_view(hit); return   # USER 2026-12-07: a file link opens in the desk's viewer
    nb200 = notice_bar(200) if (b == 0 and y > 1) else []
    if b == 0 and y > 1 and nb200 and y <= 1 + len(nb200):
        idx = y - 2
        hcs = _hc_pending()[:3]
        if idx < len(hcs):
            HC.update(on=True, cur=idx, scroll=0, show_all=False, msg=""); return
        idx -= len(hcs)
        # USER 2026-12-06: a click opens the notice's packs in the verify tab (it used to only vanish)
        import bugdesk_verify as BV
        ns = _unseen_notices()
        run = os.path.basename((ns[idx] if idx < len(ns) else {}).get("path") or "")[:-3]
        BV.seen_all(); _NOTICE_CACHE["key"] = None; goto("verify"); VF["show_all"] = False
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
    hcn = len(_hc_pending())
    if cur == "claims" or hcn:
        lb = " H hidden(%d) " % hcn
        parts.append(("\033[7;1m" + lb + C["x"]) if (cur == "claims" and C["x"]) else (C["y"] + lb + C["x"]))
    ms = (C["d"] + "F12 select" if MOUSE["on"] else C["y"] + "F12 mouse:off (drag selects)") + C["x"]
    cm = ("   " + C["g"] + CLIP_MSG["s"] + C["x"]) if time.time() - CLIP_MSG["t"] < 4 else ""
    hint = ("Esc/q closes the view" if cur == "view"
            else ("x clear  %s  y copy  q quit" % ("u hide" if MON["show_all"] else "u show all")
                  if MON["cleared"] else "x clear  y copy  q quit") if cur == "monitor"
            else "y copy  q quit")
    return _cut(" ".join(parts) + "   " + ms + "   " + C["d"] + hint + C["x"] + cm, W)


# ---------------------------------------------------------------- sessions tab
# All bugfix, local review, and cloud review sessions with status; Enter continues, d/x/Del removes from list
SESS_HIDDEN = (CFG.CACHE + "/sessions-hidden.json")
SESS_FILTERS = ("all", "interrupted", "bugfix", "review", "cloud")
SS = {"on": False, "cur": 0, "filter": 0, "show_hidden": False, "msg": "", "t": 0, "rows": [], "busy": False, "rerun": False,
      "cfg": {"on": False, "id": None, "kind": "", "buf": ""}}
_SESS_CFG = {}
_BATCH_SESS_CACHE = {}


def sess_hidden():
    try: return set(json.load(open(SESS_HIDDEN)))
    except Exception: return set()


def sess_save_hidden(h):
    os.makedirs(os.path.dirname(SESS_HIDDEN), exist_ok=True)
    tmp = SESS_HIDDEN + ".tmp"
    json.dump(sorted(h), open(tmp, "w"))
    os.replace(tmp, SESS_HIDDEN)


def _q_matches_batch(item, name, tasks, created=None):
    if not item: return False
    if item.get("continue") == name or item.get("batch") == name: return True
    if not tasks: return False
    # by shared reports only a batch made after the item started: an older batch of the same reports is not the running one
    if not created:
        try: created = json.load(open(os.path.join(BW, "batches", name, "batch.json"))).get("created")
        except Exception: created = None
    if created and item.get("started") and created < item["started"]: return False
    tset = set(tasks)
    slugs = {re.sub(r"[^a-z0-9]+", "_", s.lower())[:22].strip("_") for s in (item.get("reports") or [])}
    return bool(tset & slugs)


def _batch_task_counts(tasks, tag):
    npass = nfail = nleft = 0
    oc_cwd = opencode_cwds()
    for t in tasks:
        rd, _ = _latest_task_run(BW, t, tag, oc_cwd=oc_cwd)
        gj = os.path.join(rd, "grade", "grade.json")
        if os.path.exists(gj):
            g = _read_json_dict(gj) or {}
            ok = g.get("build_ok") and g.get("hidden_total") and g.get("hidden_pass") == g.get("hidden_total") and not g.get("new_failures") and (g.get("commits") or 0) > 0 and not g.get("asan_failures")
            npass += bool(ok); nfail += not ok
        else:
            nleft += 1
    return npass, nfail, nleft


def _batch_resume_cmd(name, gpus, approve_only, mode=None, backend=None, strata_cfg=None, model=None):
    garg = ",".join(parse_gpus(gpus))
    eff_approve = (mode == "approve") if mode in ("auto", "approve") else approve_only
    cmd = ("batch.py approve %s --gpus %s" % (name, garg)) if eff_approve else (
        "batch.py auto %s --gpus %s && batch.py approve %s --gpus %s" % (name, garg, name, garg))
    env = ["model=" + model] if model else []
    if backend: env.append("BENCH_BACKEND=" + shlex.quote(backend))
    if strata_cfg: env.append("BENCH_STRATA_CFG_7900=" + shlex.quote(strata_cfg))
    return (" ".join(env) + " " + cmd) if env else cmd


def _batch_detail_line(gpus, text, mode=None, backend=None, strata_cfg=None, model=None):
    tags = [fmt_gpus(gpus)]
    if model: tags.append(model)
    if mode: tags.append(mode)
    if backend: tags.append(backend)
    if strata_cfg: tags.append(os.path.basename(strata_cfg))
    return "[%s] %s" % (" ".join(tags), text)


def _review_argv_set(argv, **opts):
    """Return a copy of review CLI argv with setup/count/flags updated."""
    out = list(argv)
    def drop_opt(k, has_val=True):
        while k in out:
            i = out.index(k)
            del out[i:i + (2 if has_val and i + 1 < len(out) else 1)]
    if opts.get("setup"):
        drop_opt("--setup"); drop_opt("--to")
        pos = 1 if out and out[0] in ("run", "rework", "triage") else 0
        out[pos:pos] = ["--setup", opts["setup"]]
    if "count" in opts and opts["count"] is not None:
        drop_opt("-n"); drop_opt("--all", has_val=False)
        pos = 1 if out and out[0] in ("run", "rework", "triage") else 0
        out[pos:pos] = ["--all"] if opts["count"] == "all" else ["-n", str(opts["count"])]
    if "fresh" in opts:
        drop_opt("--fresh", has_val=False)
        if opts["fresh"]: out.append("--fresh")
    if "no_commit" in opts:
        drop_opt("--no-commit", has_val=False)
        if opts["no_commit"]: out.append("--no-commit")
    if "no_report" in opts:
        drop_opt("--no-report", has_val=False)
        if opts["no_report"]: out.append("--no-report")
    return out


def _review_setup(argv):
    for k in ("--setup", "--to"):
        if k in argv:
            i = argv.index(k)
            if i + 1 < len(argv): return argv[i + 1]
    return ""


def _ss_update_row(row_id, **fields):
    for row in SS["rows"]:
        if row["id"] == row_id:
            row.update(fields)
            return row
    return None


def _sess_ts(s):
    try: return time.mktime(time.strptime(s[:19], "%Y-%m-%d %H:%M:%S"))
    except Exception: return 0.0


def _early_batches(q, go_act):
    """batches of `go --reports` that have no batch.json: still making tasks, or dead before the base.  There is nothing
    to resume in a dead one: Enter queues its reports again as a new batch."""
    rows = []
    for lg in glob.glob(BW + "/batches/*/batch.out"):
        bd = os.path.dirname(lg); name = os.path.basename(bd)
        if os.path.exists(bd + "/batch.json"): continue
        try: lines = [l for l in open(lg, errors="replace").read().splitlines() if l.strip()]; mt = os.path.getmtime(lg)
        except OSError: continue
        m = re.match(r"\S+ go --reports (\S+) \(gpus ([\w,]+)\)", lines[0]) if lines else None
        if not m: continue
        reps, gpus = m[1].split(","), parse_gpus(m[2])
        cur = q.get("running") or {}   # the same reports may be queued again: the log of the dead batch is older than the item
        run = bool(go_act and cur.get("reports") == reps and time.strftime("%F %T", time.localtime(mt + 1)) >= (cur.get("started") or ""))
        item = cur if run else next((x for x in (q.get("done") or [])[::-1] if x.get("reports") == reps), {})
        ov = _SESS_CFG.get("batch:" + name) or {}
        gpus = parse_gpus(ov.get("gpus") or gpus); model = ov["model"] if "model" in ov else item.get("model") or ""
        txt = " ".join(re.sub(r"^\d\d:\d\d:\d\d ", "", lines[-1]).split())
        rows.append({
            "id": "batch:" + name, "kind": "batch", "name": name, "st": "running" if run else "failed", "col": C["y"] if run else C["r"],
            "when": time.strftime("%m-%d %H:%M", time.localtime(mt)), "sort": (1 if run else 2, -mt), "summary": "%2d reports, no base" % len(reps),
            "detail": _batch_detail_line(gpus, txt, model=model), "detail_txt": txt, "tasks": ", ".join(reps), "gpus": gpus,
            "approve_only": False, "mode": None, "backend": None, "strata_cfg": None, "model": model, "can_cont": not run,
            "cmd": "" if run else "new batch of its %d reports" % len(reps), "reports": reps, "requeue": True})
    return rows


def _collect_sessions():
    rows = []
    q = q_load()
    ps = procs()
    alive = proc_comms()
    runner_act = unit_active(RUNNER_UNIT)
    go_act = unit_active("bench-go")
    q_run = q.get("running")
    oc_cwd = opencode_cwds()
    for x in q.get("queue") or []:
        what = ("continue " + x["continue"] + "  ") if x.get("continue") else ""
        rows.append({
            "id": "queue:%d" % x["id"], "kind": "queue", "qid": x["id"],
            "name": "queue #%d" % x["id"], "st": "queued", "col": C["y"] if x.get("continue") else C["d"],
            "when": (x.get("added") or "")[5:16], "sort": (0, -(_sess_ts(x.get("added")) or time.time())),
            "summary": "%d rep [%s]" % (len(x.get("reports") or []), fmt_gpus(x.get("gpus"))),
            "nrep": len(x.get("reports") or []),
            "detail": what + (", ".join(x.get("reports") or []) or "-"),
            "tasks": ", ".join(x.get("reports") or []) or "-",
            "gpus": parse_gpus(x.get("gpus")),
            "can_cont": not runner_act, "cmd": "start bugdesk-queue runner" if not runner_act else "already queued (runner active)",
        })
    rows += _early_batches(q, go_act)
    for bj in glob.glob(BW + "/batches/*/batch.json"):
        bd = os.path.dirname(bj); name = os.path.basename(bd)
        try: b = json.load(open(bj))
        except Exception: continue
        if b.get("name") and b["name"] != name: continue
        tasks = b.get("tasks") or []; tag = b.get("tag") or name
        done = os.path.exists(bd + "/ACCEPTED") or os.path.exists(bd + "/DELIVERED")
        mtime = max([os.path.getmtime(p) for p in (bd + "/batch.out", bd + "/DELIVERED", bd + "/ACCEPTED", bd + "/OUTCOME", bj) if os.path.exists(p)] or [0])
        live_oc = any(c == _realpath(os.path.join(BW, t, "runs", sfx, "work"))
                      or c.startswith(_realpath(os.path.join(BW, t, "runs", sfx, "work")) + "/")
                      for t in tasks for sfx in (tag, tag + "-fb", tag + "-fn", tag + "-refix", tag + "-refix-fb", tag + "-refix-fn") for c in oc_cwd)
        name_re = re.compile(r"(?<![\w-])%s(?![\w-])" % re.escape(name))   # q6 is not q66
        run = (any(a.startswith(name) and a.endswith(".sh") and not a[len(name):len(name) + 1].isalnum() for a in alive)
               or any(re.search(r"\bbatch\.py\b", c) and name_re.search(c) for c in ps)
               or live_oc
               or ((runner_act or go_act) and _q_matches_batch(q_run, name, tasks, b.get("created"))))
        ckey = (mtime, bool(C["x"]))
        if done and not run:
            chit = _BATCH_SESS_CACHE.get(bd)
            if chit and chit[0] == ckey:
                rows.append(dict(chit[1]))
                continue
        lines = open(bd + "/batch.out", errors="replace").read().splitlines() if os.path.exists(bd + "/batch.out") else []
        lines = [l for l in lines if l.strip()]
        ready = os.path.exists(bd + "/READY_FOR_REVIEW")
        stopped = os.path.exists(bd + "/STOPPED")
        has_base = os.path.isdir(bd + "/base/template")
        has_judge = os.path.exists(bd + "/review/judge.json")
        oc = q_outcome(name)
        is_dup = oc.get("ok") is False and "duplicate" in (oc.get("text") or "").lower()
        npass, nfail, nleft = _batch_task_counts(tasks, tag)
        when = time.strftime("%m-%d %H:%M", time.localtime(mtime)) if mtime else (b.get("created") or "")[5:16]
        if run:
            st, col, can_cont = "running", C["y"], False
            detail = batch_stage(bd, lines, False)
        elif done:
            st, col, can_cont = "delivered", C["g"], False
            if oc.get("ok") is False:   # it landed, but the delivery reported a problem: not shown as a plain success
                red = "suite RED" in (oc.get("text") or "")
                st, col = ("deliv, red" if red else "deliv, note"), (C["r"] if red else C["y"])
            detail = oc.get("text") or batch_stage(bd, lines, True)
        elif stopped:
            st, col, can_cont = "stopped", C["d"], has_base
            detail = open(bd + "/STOPPED", errors="replace").read().strip() or "stopped"
        elif oc.get("ok") is False:
            st = "duplicate" if is_dup else "failed"
            col = C["y"] if is_dup else C["r"]
            can_cont = has_base and not is_dup
            detail = oc.get("text") or "not delivered"
        elif oc and oc.get("ok") is None:
            st, col, can_cont = "nothing", C["d"], False
            detail = oc.get("text") or "nothing to deliver"
        elif ready or has_base:
            st = "interrupted"
            col = C["y"] if ready else C["r"]
            can_cont = has_base
            detail = batch_stage(bd, lines, False) if lines else "interrupted"
            if ready and has_judge and os.path.exists(bd + "/review/judge-llm.jsonl"):
                jl = open(bd + "/review/judge-llm.jsonl", errors="replace").read().splitlines()
                yes = sum(1 for l in jl if '"approve": true' in l)
                no = sum(1 for l in jl if '"approve": false' in l)
                detail = "judge-llm %d yes/%d no; %s" % (yes, no, detail)
        else:
            st, col, can_cont = "failed", C["r"], False
            detail = (lines[-1] if lines else "no base/template")
        bgpus = parse_gpus(b.get("gpus"))
        ov = _SESS_CFG.get("batch:" + name) or {}
        if ov.get("gpus"): bgpus = parse_gpus(ov["gpus"])
        mode = ov.get("mode"); backend = ov.get("backend"); scfg = ov.get("strata_cfg")
        model = ov["model"] if "model" in ov else batch_model(name, b.get("created") or "", q)
        cmd = _batch_resume_cmd(name, bgpus, ready and has_judge, mode=mode, backend=backend, strata_cfg=scfg, model=model) if can_cont else ""
        detail_txt = " ".join(str(detail).split())
        detail = _batch_detail_line(bgpus, detail_txt, mode=mode, backend=backend, strata_cfg=scfg, model=model)
        prio = 1 if st == "running" else 2   # what runs first, the rest newest first (a delivered batch was below every old interrupted one)
        row = {
            "id": "batch:" + name, "kind": "batch", "name": name, "st": st, "col": col,
            "when": when, "sort": (prio, -mtime),
            "summary": "%2d tasks %2d ok %2d fail" % (len(tasks), npass, nfail) if tasks else "0 tasks",
            "detail": detail, "detail_txt": detail_txt, "tasks": ", ".join(tasks) or "-", "gpus": bgpus,
            "approve_only": bool(ready and has_judge), "mode": mode, "backend": backend, "strata_cfg": scfg, "model": model,
            "can_cont": can_cont, "cmd": cmd, "reports": (q_run or {}).get("reports") if _q_matches_batch(q_run, name, tasks, b.get("created")) else [],
        }
        if done and not run:
            _BATCH_SESS_CACHE[bd] = (ckey, dict(row))
        rows.append(row)
    import bugdesk_review as RV
    rv_act = unit_active(RV.UNIT)
    intr_argv, _ = RV.interrupted()
    seen_intr = False
    rv_tail = _read_nonempty_lines(RV.LOG)[1][-20:] if os.path.exists(RV.LOG) else []
    setups = sorted(_existing_setups(RV))
    for lst in glob.glob(RV.TRI + "/*.list"):
        mt = os.path.getmtime(lst)
        with _CACHE_LOCK:
            if _TB.get(lst, (0,))[0] != mt: _TB[lst] = (mt, RV.batch_items(lst))
            items = _TB[lst][1]
        done_m = {s: sum(_item_done(RV, s, it) for it in items) for s in setups}
        best_s, best_n = max(done_m.items(), key=lambda kv: kv[1], default=(RV.DEFAULT, 0))
        is_intr = bool(intr_argv and "--list" in intr_argv and _realpath(lst) == _realpath(intr_argv[intr_argv.index("--list") + 1]))
        if is_intr: seen_intr = True
        bname = os.path.basename(lst)
        is_run = rv_act and any(bname in l for l in rv_tail)
        if is_run: st, col, can_cont = "running", C["y"], False
        elif is_intr: st, col, can_cont = "interrupted", C["r"], True
        elif items and best_n == len(items): st, col, can_cont = "done", C["g"], False
        elif best_n: st, col, can_cont = "paused", C["y"], True
        else: st, col, can_cont = "ready", C["y"], True
        argv = [x for x in intr_argv if x != "--fresh"] if is_intr else ["run", "--setup", RV.DEFAULT, "--all", "--list", lst]
        rid = "review:" + os.path.basename(lst)
        if rid in _SESS_CFG and _SESS_CFG[rid].get("argv"):
            argv = list(_SESS_CFG[rid]["argv"])
        rsetup = _review_setup(argv) or RV.DEFAULT
        prio = 1 if st in ("running", "interrupted", "paused", "ready") else 2
        rows.append({
            "id": rid, "kind": "review", "name": os.path.basename(lst)[:-5],
            "st": st, "col": col, "when": time.strftime("%m-%d %H:%M", time.localtime(mt)), "sort": (prio, -mt),
            "summary": "%2d packs %s %d/%d" % (len(items), best_s, best_n, len(items)),
            "detail": "[%s] %s" % (rsetup, "%d packs left" % max(0, len(items) - best_n) if st != "done" else "all packs done"),
            "tasks": os.path.basename(lst), "can_cont": can_cont, "setup": rsetup,
            "cmd": ("bugdesk_review.py " + " ".join(argv)) if can_cont else "", "argv": argv,
        })
    if intr_argv and not seen_intr:
        mt = os.path.getmtime(RV.LAST) if os.path.exists(RV.LAST) else time.time()
        argv = [x for x in intr_argv if x != "--fresh"]
        if "review:last" in _SESS_CFG and _SESS_CFG["review:last"].get("argv"):
            argv = list(_SESS_CFG["review:last"]["argv"])
        rsetup = _review_setup(argv) or RV.DEFAULT
        rows.append({
            "id": "review:last", "kind": "review", "name": "review-last",
            "st": "running" if rv_act else "interrupted", "col": C["y"] if rv_act else C["r"],
            "when": time.strftime("%m-%d %H:%M", time.localtime(mt)), "sort": (1, -mt),
            "summary": "local review (%s)" % rsetup, "detail": " ".join(argv), "tasks": " ".join(argv),
            "can_cont": not rv_act, "setup": rsetup,
            "cmd": "bugdesk_review.py " + " ".join(argv), "argv": argv,
        })
    cq = CL.load(); cl_act = unit_active(CL.UNIT); now = time.time()
    cmt = os.path.getmtime(CL.QUEUE) if os.path.exists(CL.QUEUE) else 0
    for prov in CL.PROVIDERS:
        its = [x for x in cq.get("items", []) if x.get("provider") == prov]
        c = {s: sum(1 for x in its if x.get("state") == s) for s in ("queued", "running", "review", "failed")}
        if not any(c.values()): continue
        lim = cq.get("limited", {}).get(prov, 0)
        if cl_act and (c["queued"] or c["running"]): st, col, can_cont = "running", C["y"], False
        elif lim > now: st, col, can_cont = "limited", C["y"], not cl_act
        elif c["running"]: st, col, can_cont = "interrupted", C["r"], True
        elif c["queued"]: st, col, can_cont = "paused", C["y"], True
        elif c["review"]: st, col, can_cont = "for review", C["g"], False
        else: st, col, can_cont = "failed", C["r"], False
        rows.append({
            "id": "cloud:" + prov, "kind": "cloud", "name": "cloud " + prov, "st": st, "col": col,
            "when": time.strftime("%m-%d %H:%M", time.localtime(cmt)) if cmt else "", "sort": (1 if can_cont or st == "running" else 2, -cmt),
            "summary": "%d queued %d run" % (c["queued"], c["running"]),
            "detail": "for review %d, failed %d%s" % (c["review"], c["failed"], ", limit until " + time.strftime("%H:%M", time.localtime(lim)) if lim > now else ""),
            "tasks": ", ".join(x.get("pack", "") for x in its[:8]) or "-",
            "can_cont": can_cont, "cmd": "bugdesk_cloud.py --runner" if can_cont else "",
        })
    rows.sort(key=lambda r: r["sort"])
    return rows


def _ss_start_refresh(force=False):
    if SS["busy"]:
        if force: SS["rerun"] = True
        return
    if not force and time.time() - SS["t"] <= 5 and SS["t"] > 0: return
    SS["busy"] = True
    def go():
        try:
            while True:
                SS["rerun"] = False
                SS["rows"] = _collect_sessions()
                SS["t"] = time.time()
                if SS["msg"] == "reloading...": SS["msg"] = "reloaded"
                if not SS.get("rerun"): break
        finally:
            SS["busy"] = False
            _wake()
    threading.Thread(target=go, daemon=True).start()


def sess_rows(force=False, sync=False):
    if sync or ("--once" in sys.argv and SS["t"] == 0):
        SS["rows"] = _collect_sessions(); SS["t"] = time.time()
    elif force or time.time() - SS["t"] > 5:
        _ss_start_refresh(force=force)
    hid = sess_hidden()
    f = SESS_FILTERS[SS["filter"]]
    out = []
    for r in SS["rows"]:
        is_hid = r["id"] in hid
        if is_hid and not SS["show_hidden"]: continue
        if f == "interrupted" and r["st"] not in ("interrupted", "paused", "stopped", "queued", "running", "ready", "limited"): continue
        elif f == "bugfix" and r["kind"] not in ("queue", "batch"): continue
        elif f == "review" and r["kind"] != "review": continue
        elif f == "cloud" and r["kind"] != "cloud": continue
        out.append(dict(r, hidden=is_hid))
    return out


def sess_continue(r):
    h = sess_hidden()
    if r["id"] in h: h.discard(r["id"]); sess_save_hidden(h)
    if r["kind"] == "queue":
        if unit_active(RUNNER_UNIT): SS["msg"] = "bugdesk-queue already runs"
        else: _q_start_runner(); SS["msg"] = "started bugdesk-queue for #%d" % r["qid"]
    elif r["kind"] == "batch":
        if not r["can_cont"]:
            SS["msg"] = "%s (%s): cannot continue" % (r["name"], r["st"]); return
        if any(x.get("continue") == r["name"] for x in q_load().get("queue") or []):
            SS["msg"] = "%s is already queued to continue" % r["name"]; return
        gpus = r.get("gpus") or ["7900"]
        why = model_gpu_why(r.get("model"), gpus)
        if why: SS["msg"] = why; return
        if r.get("requeue"):
            if any(x.get("reports") == r["reports"] for x in q_load().get("queue") or []): SS["msg"] = "its reports are already queued"; return
            qid = q_add(r["reports"], gpus=gpus, model=r.get("model") or None); _SESS_CFG.pop(r["id"], None)
            SS["msg"] = "queued #%d [%s]: the %d reports of %s as a new batch" % (qid, fmt_gpus(gpus), len(r["reports"]), r["name"])
            _ss_start_refresh(force=True); return
        qid = q_add_continue(r["name"], r.get("reports") or [], gpus=gpus,
                             mode=r.get("mode"), backend=r.get("backend"), strata_cfg=r.get("strata_cfg"), model=r.get("model"))
        _SESS_CFG.pop(r["id"], None)
        SS["msg"] = "queued #%d [%s] to continue %s (%s)" % (qid, fmt_gpus(gpus), r["name"], r["cmd"])
    elif r["kind"] == "review":
        if not r["can_cont"]:
            SS["msg"] = "%s (%s): cannot continue" % (r["name"], r["st"]); return
        import bugdesk_review as RV
        why = RV.start(r["argv"]); invalidate_units()
        if not why: _SESS_CFG.pop(r["id"], None)
        SS["msg"] = why or "continued %s (unit %s)" % (r["name"], RV.UNIT)
    elif r["kind"] == "cloud":
        if not r["can_cont"]:
            SS["msg"] = "%s (%s): cannot continue" % (r["name"], r["st"]); return
        if unit_active(CL.UNIT): SS["msg"] = "%s already runs" % CL.UNIT
        else:
            subprocess.run(["systemctl", "--user", "reset-failed", CL.UNIT], capture_output=True)
            subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + CL.UNIT,
                            "-p", "StandardOutput=append:" + CL.LOG, "-p", "StandardError=inherit",
                            sys.executable, os.path.abspath(CL.__file__), "--runner"])
            invalidate_units()
            SS["msg"] = "started %s (%s)" % (CL.UNIT, r["name"])
    _ss_start_refresh(force=True)


def sess_remove(r):
    if r["kind"] == "queue":
        q_remove_id(r["qid"])
        SS["msg"] = "removed queue #%d" % r["qid"]
    else:
        h = sess_hidden()
        if r["id"] in h:
            h.discard(r["id"]); sess_save_hidden(h)
            SS["msg"] = "restored %s" % r["name"]
        else:
            h.add(r["id"]); sess_save_hidden(h)
            if r["kind"] == "batch":
                qr = q_load().get("running")
                bd = os.path.join(BW, "batches", r["name"])
                try: tasks = json.load(open(bd + "/batch.json")).get("tasks") or []
                except Exception: tasks = []
                if _q_matches_batch(qr, r["name"], tasks) and not unit_active(RUNNER_UNIT) and not unit_active("bench-go"):
                    q_clear_running("removed")
            SS["msg"] = "removed %s from list (u shows removed)" % r["name"]
    _ss_start_refresh(force=True)


def _sess_set_gpus(r, gpus, persist=True):
    gpus = parse_gpus(gpus)
    if r["kind"] == "queue":
        if persist: q_set_gpus(r["qid"], gpus)
        _ss_update_row(r["id"], gpus=gpus, summary="%d rep [%s]" % (r.get("nrep", 0), fmt_gpus(gpus)))
    elif r["kind"] == "batch":
        if persist and not r.get("requeue"):   # no batch.json: the choice goes into the new batch
            bj = os.path.join(BW, "batches", r["name"], "batch.json")
            try:
                d = json.load(open(bj)); d["gpus"] = gpus
                tmp = bj + ".tmp"; json.dump(d, open(tmp, "w"), indent=1); os.replace(tmp, bj)
            except (OSError, ValueError) as e:
                SS["msg"] = "cannot set GPUs: %s" % e; return False
        ov = dict(_SESS_CFG.get(r["id"]) or {}, gpus=gpus)
        _SESS_CFG[r["id"]] = ov
        _ss_update_row(
            r["id"], gpus=gpus,
            detail=_batch_detail_line(gpus, r.get("detail_txt", r["detail"]), mode=ov.get("mode"),
                                      backend=ov.get("backend"), strata_cfg=ov.get("strata_cfg"), model=r.get("model")),
            cmd=_batch_resume_cmd(r["name"], gpus, r.get("approve_only"), mode=ov.get("mode"),
                                  backend=ov.get("backend"), strata_cfg=ov.get("strata_cfg"), model=r.get("model")) if r["can_cont"] else "",
        )
    return True


def sess_cycle_gpus(r):
    if r["kind"] not in ("queue", "batch"):
        SS["msg"] = "press s to cycle review setup, or R to resume with custom config" if r["kind"] == "review" else "GPU selection is for bugfix queues/batches only"
        return
    cur = ",".join(parse_gpus(r.get("gpus")))
    keys = [k for k, _ in GPU_CHOICES]
    nxt = keys[(keys.index(cur) + 1) % len(keys)] if cur in keys else keys[0]
    gpus = nxt.split(",")
    if _sess_set_gpus(r, gpus):
        SS["msg"] = "%s: GPUs set to %s" % (r["name"], fmt_gpus(gpus))
        _ss_start_refresh(force=True)


def sess_cycle_setup(r):
    if r["kind"] == "batch":
        if not r["can_cont"]: SS["msg"] = "%s (%s): cannot continue" % (r["name"], r["st"]); return
        keys = [k for k, _ in MODEL_CHOICES]; cur = r.get("model") or ""
        model = keys[(keys.index(cur) + 1) % len(keys)] if cur in keys else keys[0]
        _SESS_CFG[r["id"]] = dict(_SESS_CFG.get(r["id"]) or {}, model=model)
        kw = dict(mode=r.get("mode"), backend=r.get("backend"), strata_cfg=r.get("strata_cfg"), model=model)
        _ss_update_row(r["id"], model=model, detail=_batch_detail_line(r["gpus"], r.get("detail_txt", r["detail"]), **kw),
                       cmd=_batch_resume_cmd(r["name"], r["gpus"], r.get("approve_only"), **kw))
        SS["msg"] = "%s: model set to %s; Enter continues" % (r["name"], dict(MODEL_CHOICES)[model]); return
    if r["kind"] != "review":
        SS["msg"] = "press g to cycle GPUs, or R to resume with custom config" if r["kind"] == "queue" else "setup selection is for local review sessions only"
        return
    import bugdesk_review as RV
    setups = list(RV.SETUPS)
    cur = _review_setup(r.get("argv") or []) or r.get("setup") or RV.DEFAULT
    nxt = setups[(setups.index(cur) + 1) % len(setups)] if cur in setups else setups[0]
    argv = _review_argv_set(r.get("argv") or [], setup=nxt)
    _SESS_CFG[r["id"]] = {"argv": argv}
    det = " ".join(argv) if r["id"] == "review:last" else ("[%s] %s" % (nxt, r["detail"].split("] ", 1)[-1]))
    upd = dict(argv=argv, setup=nxt, detail=det, cmd=("bugdesk_review.py " + " ".join(argv)) if r["can_cont"] else "")
    if r["id"] == "review:last":
        upd["summary"] = "local review (%s)" % nxt
        upd["tasks"] = " ".join(argv)
    _ss_update_row(r["id"], **upd)
    SS["msg"] = "%s: setup set to %s" % (r["name"], nxt)


def _sess_cfg_default(r):
    if r["kind"] in ("queue", "batch"):
        parts = ["gpus=" + ",".join(parse_gpus(r.get("gpus")))]
        if r["kind"] == "batch":
            if r.get("model"): parts.append("model=" + r["model"])
            if r.get("mode"): parts.append("mode=" + r["mode"])
            if r.get("backend"): parts.append("backend=" + r["backend"])
            if r.get("strata_cfg"): parts.append("cfg=" + r["strata_cfg"])
        return " ".join(parts)
    if r["kind"] == "review":
        argv = r.get("argv") or []
        parts = ["setup=" + (_review_setup(argv) or r.get("setup") or "qwen35")]
        if "-n" in argv:
            i = argv.index("-n")
            if i + 1 < len(argv): parts.append("-n " + argv[i + 1])
        elif "--all" in argv:
            parts.append("--all")
        for fl in ("--fresh", "--no-commit", "--no-report"):
            if fl in argv: parts.append(fl)
        return " ".join(parts)
    return ""


def _sess_cfg_open(r):
    if r["kind"] not in ("queue", "batch", "review"):
        SS["msg"] = "%s (%s): no configurable resume options" % (r["name"], r["kind"]); return
    if not r["can_cont"] and r["kind"] != "queue":
        SS["msg"] = "%s (%s): cannot resume" % (r["name"], r["st"]); return
    SS["cfg"] = {"on": True, "id": r["id"], "kind": r["kind"], "buf": _sess_cfg_default(r)}
    SS["msg"] = ""


def _sess_cfg_tab():
    cfg = SS["cfg"]
    try: toks = shlex.split(cfg["buf"])
    except ValueError: toks = cfg["buf"].split()
    if cfg["kind"] in ("queue", "batch"):
        keys = [k for k, _ in GPU_CHOICES]
        cur = next((t.split("=", 1)[1] for t in toks if t.startswith("gpus=")),
                   next((t for t in toks if re.fullmatch(r"(?:7900|7900xtx|amd|b50|intel|intel-b50|both|all|2x|2xgpu|[0-9a-z]+,[0-9a-z,+]+)", t, re.I)), keys[0]))
        cur_k = ",".join(parse_gpus(cur))
        nxt = keys[(keys.index(cur_k) + 1) % len(keys)] if cur_k in keys else keys[0]
        rest = [t for t in toks if not t.startswith("gpus=") and t != cur]
        cfg["buf"] = " ".join(["gpus=" + nxt] + rest)
    elif cfg["kind"] == "review":
        import bugdesk_review as RV
        setups = list(RV.SETUPS)
        cur = next((t.split("=", 1)[1] for t in toks if t.startswith("setup=")),
                   next((t for t in toks if t in RV.SETUPS), RV.DEFAULT))
        nxt = setups[(setups.index(cur) + 1) % len(setups)] if cur in setups else setups[0]
        rest = [t for t in toks if not t.startswith("setup=") and t != cur]
        cfg["buf"] = " ".join(["setup=" + nxt] + rest)


def _sess_cfg_apply(r, text, resume=True):
    try: toks = shlex.split(text)
    except ValueError: toks = text.split()
    if r["kind"] in ("queue", "batch"):
        gpus = list(r.get("gpus") or ["7900"])
        mode = r.get("mode"); backend = r.get("backend"); scfg = r.get("strata_cfg"); model = ""
        i = 0
        while i < len(toks):
            t = toks[i]
            if t.startswith("gpus="):
                gpus = parse_gpus(t.split("=", 1)[1])
            elif t == "--gpus" and i + 1 < len(toks):
                gpus = parse_gpus(toks[i + 1]); i += 1
            elif re.fullmatch(r"(?:7900|7900xtx|amd|b50|intel|intel-b50|both|all|2x|2xgpu)(?:[,+](?:7900|7900xtx|amd|b50|intel|intel-b50))*", t, re.I):
                gpus = parse_gpus(t)
            elif r["kind"] == "batch" and (t.startswith("model=") or (t and t in dict(MODEL_CHOICES))):
                model = t.split("=", 1)[-1]
                if model == "default": model = ""
                if model not in dict(MODEL_CHOICES):
                    SS["msg"] = "unknown model %r (%s)" % (model, ", ".join(k or "default" for k, _ in MODEL_CHOICES)); return False
            elif r["kind"] == "batch" and t in ("auto", "approve"):
                mode = t
            elif r["kind"] == "batch" and t.startswith("mode="):
                mv = t.split("=", 1)[1].lower()
                if mv not in ("auto", "approve", "default", ""):
                    SS["msg"] = "unknown mode %r (expected auto or approve)" % mv; return False
                mode = None if mv in ("default", "") else mv
            elif r["kind"] == "batch" and t in ("strata", "llama"):
                backend = None if t == "strata" else "llama"
            elif r["kind"] == "batch" and t.startswith("backend="):
                bv = t.split("=", 1)[1].lower()
                if bv not in ("strata", "llama", ""):
                    SS["msg"] = "unknown backend %r (expected strata or llama)" % bv; return False
                backend = None if bv in ("strata", "") else "llama"
            elif r["kind"] == "batch" and (t.startswith("cfg=") or t.startswith("strata_cfg=")):
                p = os.path.expanduser(t.split("=", 1)[1])
                if p and not os.path.exists(p):
                    SS["msg"] = "strata cfg not found: %s" % p; return False
                scfg = p or None
            else:
                SS["msg"] = "unknown option %r (use gpus=7900|b50|7900,b50%s)" % (
                    t, " model=NAME mode=auto|approve backend=strata|llama cfg=PATH" if r["kind"] == "batch" else "")
                return False
            i += 1
        if r["kind"] == "batch":
            _SESS_CFG[r["id"]] = {"gpus": gpus, "mode": mode, "backend": backend, "strata_cfg": scfg, "model": model}
            _ss_update_row(
                r["id"], gpus=gpus, mode=mode, backend=backend, strata_cfg=scfg, model=model,
                detail=_batch_detail_line(gpus, r.get("detail_txt", r["detail"]), mode=mode, backend=backend, strata_cfg=scfg, model=model),
                cmd=_batch_resume_cmd(r["name"], gpus, r.get("approve_only"), mode=mode, backend=backend, strata_cfg=scfg, model=model),
            )
            r = dict(_ss_update_row(r["id"]) or r)
        else:
            if not _sess_set_gpus(r, gpus): return False
            r = dict(_ss_update_row(r["id"]) or r)
        SS["cfg"]["on"] = False
        if resume:
            sess_continue(r)
        else:
            SS["msg"] = "%s: config updated [%s]" % (r["name"], fmt_gpus(gpus))
        return True
    if r["kind"] == "review":
        import bugdesk_review as RV
        setup = _review_setup(r.get("argv") or []) or r.get("setup") or RV.DEFAULT
        count = None; fresh = "--fresh" in (r.get("argv") or [])
        no_commit = "--no-commit" in (r.get("argv") or []); no_report = "--no-report" in (r.get("argv") or [])
        i = 0
        while i < len(toks):
            t = toks[i]
            if t.startswith("setup="):
                setup = t.split("=", 1)[1]
            elif t in ("--setup", "--to") and i + 1 < len(toks):
                setup = toks[i + 1]; i += 1
            elif t in RV.SETUPS:
                setup = t
            elif t in ("--all", "all"):
                count = "all"
            elif t == "-n" and i + 1 < len(toks) and toks[i + 1].isdigit():
                count = int(toks[i + 1]); i += 1
            elif t.startswith("n=") and t[2:].isdigit():
                count = int(t[2:])
            elif t in ("--fresh", "fresh"):
                fresh = True
            elif t in ("--no-commit", "no-commit"):
                no_commit = True
            elif t in ("--no-report", "no-report"):
                no_report = True
            else:
                SS["msg"] = "unknown option %r (setups: %s; -n N | --all | --fresh | --no-commit)" % (t, ", ".join(RV.SETUPS))
                return False
            i += 1
        if setup not in RV.SETUPS:
            SS["msg"] = "unknown setup %r (%s)" % (setup, ", ".join(RV.SETUPS)); return False
        argv = _review_argv_set(r.get("argv") or [], setup=setup, count=count, fresh=fresh,
                                no_commit=no_commit, no_report=no_report)
        _SESS_CFG[r["id"]] = {"argv": argv}
        det = " ".join(argv) if r["id"] == "review:last" else ("[%s] %s" % (setup, r["detail"].split("] ", 1)[-1]))
        upd = dict(argv=argv, setup=setup, detail=det, cmd="bugdesk_review.py " + " ".join(argv))
        if r["id"] == "review:last":
            upd["summary"] = "local review (%s)" % setup
            upd["tasks"] = " ".join(argv)
        _ss_update_row(r["id"], **upd)
        r = dict(_ss_update_row(r["id"]) or r)
        SS["cfg"]["on"] = False
        if resume:
            sess_continue(r)
        else:
            SS["msg"] = "%s: setup set to %s" % (r["name"], setup)
        return True
    return False


def sessions_screen():
    W, Hh = shutil.get_terminal_size((150, 45))
    rows = sess_rows(); n = len(rows); hid = len(sess_hidden())
    loading = " (refreshing...)" if SS["busy"] else ""
    o = [C["b"] + "Bug desk: sessions  " + time.strftime("%T") + C["x"] + "   " + gpu(),
         C["d"] + "up/down j/k PgUp/PgDn select   Enter continue   R resume w/ config   g GPUs   s model/setup   d/x remove   u %s   f %s   r reload   Esc monitor"
         % ("hide removed" if SS["show_hidden"] else "show removed", SESS_FILTERS[SS["filter"]]) + C["x"],
         "", sep("sessions: %d shown (filter %s, %d removed)%s" % (n, SESS_FILTERS[SS["filter"]], hid, loading), W)]
    if not n:
        empty_msg = "loading sessions..." if SS["busy"] else "no sessions match (u shows removed, f changes filter)"
        return [_cut(x, W) for x in (o + ["", empty_msg] + [""] * Hh)[:Hh - 2] + [C["y"] + SS["msg"][:W - 1] + C["x"]]]
    SS["cur"] = max(0, min(SS["cur"], n - 1))
    h = max(3, Hh - len(o) - (8 if SS["cfg"]["on"] else 7))
    top = max(0, min(SS["cur"] - h // 2, n - h))
    for i in range(top, min(n, top + h)):
        r = rows[i]; cur = i == SS["cur"]
        mark = C["d"] + "[rm] " + C["x"] if r.get("hidden") else ""
        line = "%s %-14s %-7s %s%-11s%s %-11s %-24s %s%s" % (
            ">" if cur else " ", r["name"][:14], r["kind"][:7], r["col"], r["st"][:11], C["x"],
            r["when"][:11], r["summary"][:24], mark, r["detail"])
        o.append(_cut((C["b"] if cur else "") + line + C["x"], W))
    r = rows[SS["cur"]]
    o += [""] * max(0, h - (min(n, top + h) - top))
    o.append(sep("selected: %s (%s, %s)" % (r["name"], r["kind"], r["st"]), W))
    o.append(_cut(C["b"] + "tasks   " + C["x"] + " " + r["tasks"], W))
    o.append(_cut(C["b"] + "detail  " + C["x"] + " " + r["detail"], W))
    act_txt = ("Enter -> " + r["cmd"]) if r["can_cont"] else "(cannot continue: %s)" % r["st"]
    o.append(_cut(C["b"] + "action  " + C["x"] + " " + act_txt + C["d"] + "   (R resume w/ config, g GPUs, s model/setup, d/x remove)" + C["x"], W))
    if SS["cfg"]["on"]:
        hint = ("7900 | b50 | 7900,b50" + (" | model=NAME | mode=auto|approve | backend=strata|llama | cfg=PATH" if SS["cfg"]["kind"] == "batch" else "")
                if SS["cfg"]["kind"] in ("queue", "batch")
                else "setup=NAME | -n N | --all | --fresh | --no-commit")
        o.append(_cut(C["y"] + "resume config> " + SS["cfg"]["buf"] + "_" + C["x"] + C["d"] + "   (" + hint + "; Tab cycles, Enter resumes, Esc cancels)" + C["x"], W))
    o = (o + [""] * Hh)[:Hh - 2] + [C["y"] + SS["msg"][:W - 1] + C["x"]]
    return [_cut(x, W) for x in o]


def sessions_key(k):
    if SS["cfg"]["on"]:
        if k == "\033": SS["cfg"]["on"] = False; SS["msg"] = ""
        elif k == "\t": _sess_cfg_tab()
        elif k in ("\r", "\n"):
            rows = sess_rows()
            r = next((x for x in rows if x["id"] == SS["cfg"]["id"]), None)
            if not r: SS["cfg"]["on"] = False; SS["msg"] = "selected session no longer shown"; return
            _sess_cfg_apply(r, SS["cfg"]["buf"], resume=True)
        elif k in ("\x7f", "\b"): SS["cfg"]["buf"] = SS["cfg"]["buf"][:-1]
        elif len(k) == 1 and k.isprintable(): SS["cfg"]["buf"] += k
        return
    if k == "\033": goto("monitor"); return
    if k == "u": SS["show_hidden"] = not SS["show_hidden"]; return
    if k == "f": SS["filter"] = (SS["filter"] + 1) % len(SESS_FILTERS); SS["cur"] = 0; return
    if k == "r": SS["msg"] = "reloading..."; _ss_start_refresh(force=True); return
    rows = sess_rows(); n = len(rows)
    if not n: return
    page = max(1, shutil.get_terminal_size((150, 45))[1] - 12)
    cur = rows[min(SS["cur"], n - 1)]
    if k in ("j", "\033[B"): SS["cur"] = min(n - 1, SS["cur"] + 1)
    elif k in ("k", "\033[A"): SS["cur"] = max(0, SS["cur"] - 1)
    elif k == "\033[6~": SS["cur"] = min(n - 1, SS["cur"] + page)
    elif k == "\033[5~": SS["cur"] = max(0, SS["cur"] - page)
    elif k in ("\r", "\n"): sess_continue(cur)
    elif k in ("R", "e"): _sess_cfg_open(cur)
    elif k == "g": sess_cycle_gpus(cur)
    elif k == "s": sess_cycle_setup(cur)
    elif k in ("d", "x", "\033[3~"): sess_remove(cur)


# ---------------------------------------------------------------- verify tab
# USER 2026-12-06: the packs the verifier did not accept (incomplete, or a report rejected), from the run reports
# docs/review/local/*.md: what it said, the reports (the rejected one too), and what to do with it
VF = {"on": False, "cur": 0, "view": 0, "scroll": 0, "msg": "", "t": 0, "rows": [], "show_all": False}
VF_HANDLED = (CFG.CACHE + "/verify-handled.json")


def vf_handled():
    try: return set(json.load(open(VF_HANDLED)))
    except Exception: return set()


_VF_SIG = None
_VF_ITEM_CACHE = {"sig": None, "map": {}}
_VF_FILES_CACHE = {}
_VF_BODY_CACHE = {}


def _find_item_cached(name):
    import bugdesk_review as RV
    lsts = sorted(glob.glob(RV.TRI + "/*.list"), key=os.path.getmtime, reverse=True)
    sig = tuple((f, os.path.getmtime(f)) for f in lsts)
    if _VF_ITEM_CACHE["sig"] != sig:
        mp = {}
        for lst in lsts:
            mt = os.path.getmtime(lst)
            with _CACHE_LOCK:
                if _TB.get(lst, (0,))[0] != mt: _TB[lst] = (mt, RV.batch_items(lst))
                items = _TB[lst][1]
            for it in items:
                mp.setdefault(RV.item_name(it), (it, lst))
        _VF_ITEM_CACHE.update(sig=sig, map=mp)
    return _VF_ITEM_CACHE["map"].get(name, (None, None))


def vf_rows(force=False):
    import bugdesk_verify as BV
    files = sorted(glob.glob(BV.TREE + "/docs/review/local/*.md"))
    try: hmt = os.path.getmtime(VF_HANDLED)
    except OSError: hmt = 0
    sig = (tuple((f, os.path.getmtime(f)) for f in files), hmt, VF["show_all"])
    global _VF_SIG
    if not force and _VF_SIG == sig:
        return VF["rows"]
    last = {}
    for f in files:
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
    VF["rows"] = sorted(rows, key=lambda r: r["run"], reverse=True); VF["t"] = time.time(); _VF_SIG = sig
    return VF["rows"]


def vf_files(r):
    """[(label, path)] of a pack: each loop's report, rejected report and its reason, evidence, rework note, paths"""
    import bugdesk_review as RV, bugdesk_verify as BV
    it, _ = _find_item_cached(r["name"])
    ckey = (r["run"], r["name"], r["setup"], _VF_ITEM_CACHE["sig"])
    hit = _VF_FILES_CACHE.get(ckey)
    if hit and time.time() - hit[0] < 5:
        return hit[1]
    out = []
    if it and r["setup"] in RV.SETUPS:
        for d in BV.loops(r["setup"], it):
            k = d.split("/fsec/")[-1]
            for f in ("report.md", "report.rejected.md", "rework.report.md", "report.evidence.md", "rework.md", "paths.md"):
                if os.path.exists(d + "/" + f): out.append(("%s/%s" % (k.split("/")[0], f), d + "/" + f))
        card = os.path.join(BV.TREE, "docs/review/cards", BV.functions_of(it)[0][0] + ".md")
        if os.path.exists(card): out.append(("card", card))
    out.append(("run report", r["report"]))
    _VF_FILES_CACHE[ckey] = (time.time(), out)
    return out


def vf_reworked(r):
    import bugdesk_review as RV, bugdesk_verify as BV
    it, _ = _find_item_cached(r["name"])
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
    try:
        st = os.stat(path); bkey = (st.st_mtime, st.st_size)
    except OSError:
        bkey = None
    bhit = _VF_BODY_CACHE.get(path)
    if bkey and bhit and bhit[0] == bkey:
        body = bhit[1]
    else:
        body = open(path, errors="replace").read().split("\n")
        if bkey: _VF_BODY_CACHE[path] = (bkey, body)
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
        why = RV.start(["rework", r["setup"], r["name"]] + (["--force"] if k == "R" else [])); invalidate_units()
        VF["msg"] = why or "rework of %s started (unit %s): the monitor shows its loops, a notice comes when it is verified" % (
            r["name"], RV.UNIT)
    elif k == "x":
        h = vf_handled() | {"%s:%s" % (r["run"], r["name"])}
        json.dump(sorted(h), open(VF_HANDLED, "w")); VF["msg"] = "set aside: %s (u shows it)" % r["name"]; vf_rows(force=True)
    elif k == "y":
        files = vf_files(r)
        if files:
            _, p = files[VF["view"] % len(files)]
            try: _clip(open(p, errors="replace").read(), os.path.basename(p)); VF["msg"] = "copied " + p
            except OSError as e: VF["msg"] = str(e)


# ---------------------------------------------------------------- file viewer
# USER 2026-12-07: a click on a file link (OSC 8: reports, cards, batch links, chat files) opens it in the desk itself,
# with the files that go with it: the report, how it was verified (evidence, rejection, rework, the judge's log, the
# programs it names, the run report), the card, the filed docs/bugs copy.  Esc / q goes back.
LINKS = []        # (row, first column, last column, path) of the links on the screen just drawn, 1-based
LINKGROUP = {}    # realpath -> [(label, path)]: files a link belongs with (a batch task's report, prompt, finding)
VW = {"on": False, "files": [], "view": 0, "scroll": 0, "title": "", "cache": None}
_OSC = re.compile(r"(\033\[[0-9;]*m|\033\]8;[^;\033]*;[^\033]*\033\\)")
TREE = CFG.TREE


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
    elif k == "y" and n:
        lab, p = VW["files"][VW["view"] % n]
        try: _clip(open(p, errors="replace").read(), lab)
        except OSError: pass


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
         C["b"] + "tabs" + C["x"] + "  F1 monitor   F2 bugfix   F3 AI chat   F4 help   F5 verify   F6 sessions   F7 opencode   F8 features   F12 toggle mouse/select   (everywhere, the chat too); outside the chat also",
         "  b bugfix   S sessions   H hidden claims   c AI chat   h help   m toggle mouse/select   y copy screen/file   q quit (the runs go on)",
         "  (mouse on: click tabs/links, wheel scrolls; F12 or m turns mouse off so normal click+drag selects/copies text)",
         "  notices (red: an incomplete pack, a rejected report, no commit; green: a run verified and committed) stay",
         "  under the tabs until seen: n (outside the chat) marks them seen, a click opens their packs in F5 verify",
         "  a click on a file link (a report, a function's card, a loop's name, report.md, batch report/prompt/finding)",
         "  opens it here with the files that go with it: evidence, rejection, rework, judge log, its programs, run report,",
         "  card, the filed docs/bugs copy; Tab/1-9/click picks a file, j/k space/b scroll, Esc/q back", "",
         C["b"] + "verify" + C["x"] + " (F5: the packs the verifier did not accept, from docs/review/local/*.md)",
         "  j/k a pack, 1-9 or v its files (each loop's report, the rejected one, the verifier's reason, evidence, card),",
         "  r rework it (2 more coder rounds with the verifier's reasons, then verified again), R once more, x set aside", "",
         C["b"] + "monitor" + C["x"] + " (batches, the fix queue, local reviews and their live streams)",
         "  x  clear stopped/finished items, old events and stream from the monitor view; u toggles showing them again",
         "  local review: the run's progress (packs reviewed / verified, hits, time); each pack of the run is a row of",
         "     'reviews and fixes' (model 'local SETUP'): queued, review (its loop and round), reviewed, waits, verify,",
         "     rework, verified, incompl.; a click on the function opens its report / paths with the verification",
         "  i  interrupt a running fix agent and tell it what to do: kills its running command (a gdb that waits for input),",
         "     then the same opencode session continues with your text as the next instruction (run dir steer.txt)",
         "  s  schedule cloud reviews: PROVIDER N [risk] [family] (glm, minimax) makes N group packs and queues them;",
         "     runner unit bugdesk-cloud, usage limits wait for the reset; finished packs wait for Opus review",
         "     (docs/review/cloud.md); CLI: bugdesk_cloud.py; a triage batch: /triage, then /review glm|minimax", "",
         C["b"] + "sessions" + C["x"] + " (F6 / S: all bugfix, local review, and cloud review sessions with status)",
         "  j/k up/down   PgUp/PgDn page   Enter continue   R/e resume with config (gpus=7900, mode=..., setup=...)",
         "  g cycle GPUs (bugfix)   s cycle setup (review)   d/x/Del remove   u show removed   f filter", "",
         C["b"] + "bugfix mode" + C["x"] + " (open docs/bugs reports -> the fix queue; the runner starts a batch when the GPU(s) are free)",
         "  j/k up/down  PgUp/PgDn move   space mark   a mark all shown   u unmark   f filter   g GPU (7900 XTX / B50 / 7900+B50)",
         "  Enter queue the marked   d drop the last queued   r reload", "",
         C["b"] + "opencode" + C["x"] + " (F7: the real opencode in this terminal, on a model of the config)",
         "  j/k model   t task (free, analyse / check / fix the reports marked in F2, review commits)   w tree",
         "  Enter load + open   e continue the last session   r reload the trees   x unload (also %d min after the last session)" % (OCM.IDLE // 60),
         "  shared tree: opencode asks before edits and commands; new worktree: branch ai/<time>, land it with /deliver", "",
         C["b"] + "features" + C["x"] + " (F8: docs/tasks, planned changes with visible and hidden tests; CLI: bugdesk_tasks.py)",
         "  j/k task   Enter read it   t run its hidden tests on this tree   R a local model does it, up to the review   G cards", "",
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


MOUSE = {"on": True}
CLIP_MSG = {"t": 0, "s": ""}
LAST_DRAW = {"lines": None, "dirty": True}


def toggle_mouse():
    MOUSE["on"] = not MOUSE["on"]; LAST_DRAW["dirty"] = True
    if sys.stdout.isatty():
        sys.stdout.write("\033[?1000h\033[?1006h" if MOUSE["on"] else "\033[?1000l\033[?1006l")
        sys.stdout.flush()


def _clip(text, label="text"):
    import base64
    ok = False
    for cmd in (["wl-copy"], ["xclip", "-selection", "clipboard"], ["xsel", "-b"]):
        if shutil.which(cmd[0]):
            try:
                subprocess.run(cmd, input=text.encode("utf-8", "replace"),
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True, timeout=3)
                ok = True; break
            except Exception: pass
    if sys.stdout.isatty():
        b64 = base64.b64encode(text.encode("utf-8", "replace")[:100000]).decode("ascii")
        sys.stdout.write("\033]52;c;%s\033\\" % b64); sys.stdout.flush()
    CLIP_MSG.update(t=time.time(), s="copied %s (%d chars)" % (label, len(text)) if ok else "sent %s via OSC52" % label)


def _hc_rows():
    claims = _hc_all()
    if not HC["show_all"]:
        claims = [c for c in claims if c.get("status") == "pending"]
    return list(reversed(claims))


def claims_screen():
    import textwrap
    W, Hh = shutil.get_terminal_size((150, 45))
    rows = _hc_rows()
    o = [sep("hidden test claims (model disputes broken hidden test — confirm before applying)", W)]
    if not rows:
        o += ["", "no pending hidden-test claims (press u to show past claims, Esc/H to close)",
              "", C["d"] + HC["msg"] + C["x"]]
        return [_cut(x, W) for x in (o + [""] * Hh)[:Hh - 1]]
    HC["cur"] = max(0, min(HC["cur"], len(rows) - 1))
    for i, c in enumerate(rows[:6]):
        st = c.get("status") or "?"
        sc = C["y"] if st == "pending" else C["g"] if st in ("approved", "applied") else C["r"]
        o.append("%s #%s  %s%-16s%s  %-6s %-24s  (%s)  %s" % (
            C["b"] + ">" + C["x"] if i == HC["cur"] else " ", c.get("id"), sc, st, C["x"],
            c.get("batch"), c.get("task"), c.get("tag"), ", ".join((c.get("files") or {}).keys())))
    c = rows[HC["cur"]]
    o.append(sep("#%s %s / %s [%s]" % (c.get("id"), c.get("batch"), c.get("task"), c.get("tag")), W))
    body = []
    if c.get("decision_note"):   # what the batch's own check against gcc found, or why it left the claim to the user
        body += [C["y"] + l + C["x"] for l in textwrap.wrap(c["decision_note"], max(40, W - 4))] + [""]
    body.append(C["b"] + "Reason (CLAIM.md):" + C["x"])
    for para in (c.get("reason") or "").splitlines():
        body += textwrap.wrap(para, max(40, W - 4)) or [""]
    body += ["", C["b"] + "Proposed diff:" + C["x"]]
    for dl in (c.get("diff") or "").splitlines():
        if dl.startswith("+") and not dl.startswith("+++"):
            body.append(C["g"] + dl + C["x"])
        elif dl.startswith("-") and not dl.startswith("---"):
            body.append(C["r"] + dl + C["x"])
        elif dl.startswith("@@"):
            body.append(C["y"] + dl + C["x"])
        else:
            body.append(dl)
    avail = max(4, Hh - len(o) - 4)
    max_sc = max(0, len(body) - avail)
    HC["scroll"] = max(0, min(HC["scroll"], max_sc))
    o += body[HC["scroll"]:HC["scroll"] + avail]
    foot = (C["y"] + "y/Enter: APPROVE & regrade   n: REJECT (compiler rework)   "
            + C["d"] + "Tab: next   j/k/PgUp/PgDn: scroll   u: all   Esc/q: back" + C["x"])
    return [_cut(x, W) for x in (o + [""] * Hh)[:Hh - 3] + [foot, C["y"] + HC["msg"] + C["x"]]]


def claims_key(k):
    rows = _hc_rows()
    n = len(rows)
    if k in ("\033", "q", "H"):
        HC["on"] = False; return
    if k == "u":
        HC["show_all"] = not HC["show_all"]; HC["cur"] = HC["scroll"] = 0; return
    if not n:
        return
    HC["cur"] = max(0, min(HC["cur"], n - 1))
    c = rows[HC["cur"]]
    if k == "\t":
        HC["cur"] = (HC["cur"] + 1) % n; HC["scroll"] = 0; return
    elif k in ("j", "\033[B"): HC["scroll"] += 1
    elif k in ("k", "\033[A"): HC["scroll"] = max(0, HC["scroll"] - 1)
    elif k == "\033[6~": HC["scroll"] += 12
    elif k == "\033[5~": HC["scroll"] = max(0, HC["scroll"] - 12)
    elif k in ("y", "\r", "\n"):
        st = c.get("status")
        if st != "pending":
            HC["msg"] = "claim #%s is already %s" % (c.get("id"), st); return
        _hc_decide(c["id"], "approved")
        HC["msg"] = "approved claim #%s (%s): hidden test updated, regrading..." % (c["id"], c["task"])
    elif k == "n":
        st = c.get("status")
        if st != "pending":
            HC["msg"] = "claim #%s is already %s" % (c.get("id"), st); return
        _hc_decide(c["id"], "rejected")
        HC["msg"] = "rejected claim #%s (%s): hidden test kept valid" % (c["id"], c["task"])


def handle(k):
    if k == "\033[24~": toggle_mouse(); return   # F12: toggle mouse capture vs drag-select copy
    if k.startswith("\033[<"): return mouse(k)
    if k in FKEYS: goto(TABS[FKEYS[k]][0]); return
    if VW["on"]: return viewer_key(k)
    if HC["on"]: return claims_key(k)
    if CH["on"]: return chat_key(k)
    if FT["on"]:   # Esc closes the task that is read, then the tab
        if TK.key(k): return
        if k == "\033": goto("monitor"); return
    if OC["on"] and k not in ("q", "h", "?", "c", "b", "n", "S", "m", "y"): return opencode_key(k)
    if SS["on"] and SS["cfg"]["on"]: return sessions_key(k)
    if k == "m" and not SC["on"]: toggle_mouse(); return
    if k == "y" and not SC["on"] and not VF["on"] and LAST_DRAW["lines"]:
        plain = "\n".join(_OSC.sub("", l) for l in LAST_DRAW["lines"][1:])
        _clip(plain, tab()); return
    if VF["on"] and k not in ("q", "h", "?", "c", "b", "n", "S"): return verify_key(k)
    if SS["on"] and k not in ("q", "h", "?", "c", "b", "n", "S"): return sessions_key(k)
    if SC["on"]:
        if k == "\033": SC.update(on=False, buf="", steer=None)
        elif k in ("\r", "\n"):
            SC["on"] = False
            if SC.get("steer"): steer_send(SC["buf"])
            else: schedule(SC["buf"])
            SC["buf"] = ""
        elif k in ("\x7f", "\b"): SC["buf"] = SC["buf"][:-1]
        elif len(k) == 1 and k.isprintable(): SC["buf"] += k
        return
    if k == "s" and tab() == "monitor": SC.update(on=True, buf="", msg="", steer=None); return
    if k == "i" and tab() == "monitor":
        rs = active_runs()
        if rs: SC.update(on=True, buf="", msg="", steer=rs)
        else: SC["msg"] = "steer: no fix agent runs now"
        return
    if k == "x" and tab() == "monitor": MON["cleared"] = time.time(); MON["show_all"] = False; SC["msg"] = ""; mon_save(); return
    if k == "u" and tab() == "monitor" and MON["cleared"]: MON["show_all"] = not MON["show_all"]; return
    if k == "q": raise KeyboardInterrupt
    if k == "n":
        import bugdesk_verify as BV; BV.seen_all(); _NOTICE_CACHE["key"] = None; return
    if k in ("h", "?"): goto("help"); return
    if k == "c": goto("chat"); return
    if k == "b": goto("monitor" if BF["on"] else "bugfix"); return
    if k == "S": goto("monitor" if SS["on"] else "sessions"); return
    if k == "H": HC["on"] = not HC["on"]; HC["scroll"] = 0; HC["msg"] = ""; return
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
    elif k == "g": BF["gpu"] = (BF["gpu"] + 1) % len(GPU_CHOICES); BF["msg"] = "target GPUs: " + GPU_CHOICES[BF["gpu"]][1]
    elif k == "m": BF["model"] = (BF["model"] + 1) % len(MODEL_CHOICES); BF["msg"] = "target model: " + MODEL_CHOICES[BF["model"]][1]
    elif k == "e":
        BF["effort"] = (BF["effort"] + 1) % len(EFFORT_CHOICES)
        mv = MODEL_CHOICES[BF["model"]][0]
        BF["msg"] = "reasoning effort: " + EFFORT_CHOICES[BF["effort"]][1] + ("" if mv in EFFORT_MODELS else
                                                                           " (only %s takes one; ignored for this model)" % ", ".join(EFFORT_MODELS))
    elif k == "r": BF["msg"] = "reloading..."; _bf_start_refresh(force=True)
    elif k == "d":
        x = q_drop_last(); BF["msg"] = "dropped queued #%d" % x["id"] if x else "nothing queued"
    elif k in ("\r", "\n"):
        marked = [x for x in BF["rows"] if x["slug"] in BF["marked"]]
        if not marked: BF["msg"] = "nothing marked (space marks a report)"; return
        ok = [x for x in marked if x["auto"] or x["task"] or (x.get("runnable") and not x.get("why", "").startswith(("skipped", "not a correctness")))]
        bad = [x for x in marked if x not in ok]
        if not ok:
            whys = ", ".join(sorted({WHY.get(x["why"].split(":")[0], x["why"] or "not runnable") for x in bad}))
            BF["msg"] = "cannot queue (%s): mark auto or has-task reports (f filters)" % whys; return
        gpus = GPU_CHOICES[BF["gpu"]][0].split(",")
        model, mod_lab = MODEL_CHOICES[BF["model"]]
        if gpus == ["b50"] and model not in B50_MODELS:
            BF["msg"] = "B50 only fits Qwen4-35B (press m to pick Qwen4-35B or g to switch to 7900)"; return
        if model == "nemochonk" and "b50" in gpus:
            BF["msg"] = "NemoChonk runs solo on 7900 only (never with B50); press g for 7900"; return
        effort = EFFORT_CHOICES[BF["effort"]][0] if model in EFFORT_MODELS else ""
        i = q_add([x["slug"] for x in ok], gpus=gpus, model=model or None, effort=effort or None); BF["marked"].clear()
        skip = " (skipped %d non-runnable)" % len(bad) if bad else ""
        mlab = (" [%s%s]" % (mod_lab, ", effort " + effort if effort else "")) if model else ""
        BF["msg"] = "queued #%d [%s]%s: %d reports%s; the runner starts it when no batch runs and %s free" % (
            i, fmt_gpus(gpus), mlab, len(ok), skip, fmt_gpus(gpus))


def keys(timeout):
    import select
    r, _, _ = select.select([sys.stdin, _WAKE_R], [], [], timeout)
    if _WAKE_R in r:
        while True:
            try:
                if not os.read(_WAKE_R, 1024): break
            except BlockingIOError: break
        LAST_DRAW["dirty"] = True
    if sys.stdin not in r: return []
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
    if not MOUSE["on"] and not LAST_DRAW["dirty"]: return
    if o == LAST_DRAW["lines"]: LAST_DRAW["dirty"] = False; return
    LAST_DRAW["lines"] = o; LAST_DRAW["dirty"] = False
    scan_links(o)
    sys.stdout.write("\033[H" + "\033[K\n".join(o) + "\033[K\033[J"); sys.stdout.flush()


def main():
    global W, Hh   # the screens read the terminal size
    if host.remote():
        try: host.tunnel()
        except RuntimeError as e: print("bugdesk: %s" % e, file=sys.stderr)
    if "--runner" in sys.argv:
        sys.exit(runner())
    if "--once" in sys.argv:
        if not any(x in sys.argv for x in ("--help-screen", "--chat", "--bugfix", "--verify", "--sessions", "--opencode", "--features")):
            RC.update(v=rc_compute(), t=time.time())
        print("\n".join(help_screen() if "--help-screen" in sys.argv else chat_screen() if "--chat" in sys.argv else bugfix_screen() if "--bugfix" in sys.argv else verify_screen() if "--verify" in sys.argv else sessions_screen() if "--sessions" in sys.argv else opencode_screen() if "--opencode" in sys.argv else features_screen() if "--features" in sys.argv else screen())); sys.exit(0)
    tty_in = sys.stdin.isatty()
    if tty_in:
        import termios, tty
        fd = sys.stdin.fileno(); saved = termios.tcgetattr(fd); tty.setcbreak(fd); sys.stdout.write("\033[?25l\033[?1000h\033[?1006h")   # mouse: clicks + wheel, SGR reports
    def hangup(*_): raise SystemExit(129)   # the terminal was closed: opencode's server and its model must not stay behind
    if tty_in:
        import signal
        signal.signal(signal.SIGHUP, hangup); signal.signal(signal.SIGTERM, hangup)
    @contextlib.contextmanager
    def suspend():   # another program takes the terminal
        termios.tcsetattr(fd, termios.TCSADRAIN, saved); sys.stdout.write("\033[?1006l\033[?1000l\033[?25h\033[2J\033[H"); sys.stdout.flush()
        try: yield
        finally:
            tty.setcbreak(fd)
            sys.stdout.write("\033[?25l\033[2J" + ("\033[?1000h\033[?1006h" if MOUSE["on"] else "")); sys.stdout.flush()
    try:
        while True:
            W, Hh = shutil.get_terminal_size((150, 45))
            if tty_in: oc_tick(suspend)
            o = {"help": help_screen, "chat": chat_screen, "bugfix": bugfix_screen, "verify": verify_screen, "sessions": sessions_screen, "opencode": opencode_screen, "features": features_screen, "monitor": screen, "view": viewer_screen, "claims": claims_screen}[tab()]()
            nb = notice_bar(W)   # USER 2026-12-06: the verifier's notices, on every tab until seen
            if tab() != "chat": o = o[:Hh - 2 - len(nb)]   # the chat leaves the bar its line itself (its input line is the last)
            else: o = o[len(nb):]
            draw([tab_bar(W)] + nb + o)
            if not tty_in: time.sleep(2); continue
            for k in keys(0.5 if CH["on"] else 2):
                LAST_DRAW["dirty"] = True; handle(k)
    except KeyboardInterrupt: pass
    finally:
        if tty_in:
            OCM.leave()
            try: termios.tcsetattr(fd, termios.TCSADRAIN, saved); sys.stdout.write("\033[?1006l\033[?1000l\033[?25h\n")
            except (OSError, termios.error): pass   # the terminal is gone



if __name__ == "__main__":
    main()
