#!/usr/bin/env python3
"""bugdesk_ai.py: the bug fixer's AI chat (USER 2026-12-06), behind bugdesk.py's chat mode (key c).

Two modes, each with its own model (USER: different models in different modes):
  plan       talk, analyse, plan.  A path, a docs/bugs slug or a loop name (next35-l2/gdcse) in a message attaches that
             file / that loop's report, evidence and analysis.  Commands:
               /report LOOP...    stage 3: a docs/bugs report for a loop with hits (bugdesk_reports.report)
               /gaps LOOP...      what the tools lacked for those reports, as top-priority tooling reports
               /loops             the loops with hits of the last week, and which have a report
               /deliver [TARGET]  resolve conflicts with Qwen4-35B and deliver an ai/* branch or batch
               /selfdev [TASK]    self-develop bugdesk scripts with Qwen4-35B (--deliver to land)
               /reload            reload bugdesk-ai service after self-developing scripts
               /model plan|impl NAME, /models, /clear, /help
  implement  an opencode agent with the implement model carries out the last plan (plus the message) in a fresh git
             worktree of tinycc on its own branch ai/<time> (never mob, never the shared tree), commits there.

Files (~/.cache/tinycc-review/chat/): inbox.jsonl (requests, appended by the console), history.jsonl (the talk),
state.json (models, status), stream.txt (the model's thinking / answer as it comes, \\x01H/T/S format).

`bugdesk_ai.py --serve` is the service (systemd unit bugdesk-ai, started by the console on the first message): it holds
one engine at a time (Flash-Next on Strata :8096, or a llama-server on :8199 with the llmutils card claim), waits while
a batch or an experiment holds the card, and stops itself after IDLE seconds without a request (the card is free again).
"""
import fcntl, glob, json, os, re, shutil, subprocess, sys, time, urllib.request

H = os.path.expanduser("~")
CHAT = H + "/.cache/tinycc-review/chat"
FSEC = H + "/.cache/tinycc-review/fsec"
TREE = os.environ.get("TCC_REVIEW_ROOT") or H + "/repos/yasos.zig/libs/tinycc"
BENCH = H + "/repos/llm_runner/bench/tinycc_agent"
BW = H + "/bench-work/tinycc-agent"
UNIT = "bugdesk-ai"
IDLE = 900
PORT = 8199
LS = H + "/repos/llama.cpp-qwen4/build/bin/llama-server"
OPENCODE = H + "/.local/lib/opencode-limited/bin/opencode"
M = H + "/.lmstudio/models"
NOLAZY = ["--load-mode", "none", "--lazy-mode", "off"]
ONE = ["--device", "Vulkan1", "--split-mode", "none", "-ngl", "99"]

# name: engine, how to serve it, sampling for chat and for opencode
MODELS = {
    "qwen4-35b": dict(engine="strata", config="/shared/data/strata-q8/strata-q8.json",
                      label="Qwen4-35B-A3B Q8_0 (Strata)", ctx=262144,
                      body={"temperature": 1.0, "top_p": 0.95, "top_k": 20, "min_p": 0.0}),
    "flash-next": dict(engine="strata", config=H + "/repos/Strata-new/strata-qwen-iq3_xxs.json",
                       label="Qwen3.8-Flash-Next (Strata)", ctx=262144,
                       body={"temperature": 0.6, "top_p": 0.95, "top_k": 20}),
    "qwen4-35b-iq4": dict(engine="llama", label="Qwen4-35B-A3B IQ4_XS",
                          path=M + "/unsloth/Qwen4-35B-A3B-GGUF/UD-IQ4_XS/Qwen4-35B-A3B-UD-IQ4_XS-00001-of-00002.gguf",
                          args=ONE + NOLAZY + ["-ctk", "q8_0", "-ctv", "q8_0", "--spec-type", "draft-mtp",
                                               "--spec-draft-n-max", "2", "--spec-draft-sampling", "probabilistic"],
                          ctx=131072, body={"temperature": 1.0, "top_p": 0.95, "top_k": 20, "min_p": 0.0}),
    "gemma-26b": dict(engine="llama", label="Gemma 4 26B-A4B",
                      path=M + "/unsloth/gemma-4-26B-A4B-it-qat-GGUF/gemma-4-26B-A4B-it-qat-UD-Q4_K_XL.gguf",
                      args=ONE + ["-ctk", "q8_0", "-ctv", "q8_0"], ctx=131072,
                      body={"temperature": 1.0, "top_p": 0.95, "top_k": 64,
                            "chat_template_kwargs": {"enable_thinking": True}}),
    "bolt": dict(engine="llama", label="Nemotron 3.5 Bolt 74B-A9B",
                 path=M + "/nvidia/NVIDIA-Nemotron-3.5-Bolt-74B-A9B-24GB-GGUF/NVIDIA-Nemotron-3.5-Bolt-74B-A9B-24GB.gguf",
                 args=ONE, ctx=65536, body={"temperature": 1.0, "top_p": 0.95,
                                            "chat_template_kwargs": {"enable_thinking": True}}),
    # small and fast: the triage of bugdesk_review.py (thinking off: one score line per function)
    "qwen-9b": dict(engine="llama", label="Qwen3.5-9B Q4_K_M",
                    path=M + "/bartowski/Qwen_Qwen3.5-9B-GGUF/Qwen_Qwen3.5-9B-Q4_K_M.gguf",
                    args=ONE + ["-ctk", "q8_0", "-ctv", "q8_0"], ctx=65536,
                    body={"temperature": 0.7, "top_p": 0.8, "top_k": 20,
                          "chat_template_kwargs": {"enable_thinking": False}}),
}
DEFAULT = {"plan": "qwen4-35b", "implement": "qwen4-35b"}
FALLBACK_MODEL = "flash-next"

PLAN_SYSTEM = """You are the AI of the bug fixer of a TinyCC fork (ARM Thumb-2 target, SSA/IR optimizer; the tree is
{TREE}). The user runs local models that find miscompiles (an analyst writes paths, a coder writes C programs, a judge
compares outputs, stage 3 writes docs/bugs reports) and fixes them. You are in PLAN mode: you analyse, explain and plan;
you cannot run commands or edit files, an implementing agent does that afterwards from your plan. Claims only from what
is attached or stated; say what you would need to check. When asked for a plan, end with numbered steps: the files and
functions to change, the tests to add or run, how to tell it worked. Answer in the user's language.

{TOOLS}"""

IMPL_PROMPT = """Carry out the plan below in this git worktree of the TinyCC fork ({WT}, branch {BR}). Read AGENTS.md first.
Rules: work only in this worktree; commit your changes on this branch with clear messages (a regression test with a
compiler fix); never push, never touch another tree or branch; if the plan is wrong or a step fails, stop and write why.
At the end write a short summary: what you changed, the commits, what you tested and the result.

# The plan
{PLAN}

# The user's note
{NOTE}"""

DELIVER_PROMPT = """Resolve the git merge conflicts in this worktree ({WT}, branch {TMP_BR}), where `{SRC}` is being
merged into `{ONTO}` ({ONTO_OID}). Read AGENTS.md first.

Conflicted files:
{CONFLICTS}

Steps:
1. Inspect `git status`, `git diff`, `git log --oneline {ONTO_OID}..{SRC_OID}`, and `git log --oneline {MERGE_BASE}..{ONTO_OID}`
   so you understand both sides' changes before editing.
2. Resolve every conflicted file cleanly, preserving both sides' fixes and removing all conflict markers.
   Do not touch unrelated files or other worktrees/branches; never push.
3. If `.c` files under `source/` were added, removed, renamed, or gained file-scope static/macro names, run
   `python3 scripts/gen_unity.py --check` (and `make unity` if needed).
4. {TEST_STEP}
5. Stage the resolved files and finish the merge commit (`git commit --no-edit` or a clear merge commit message), leaving
   tracked files clean with no conflict markers.
6. End with a short summary of each conflict resolution and the build/test results."""

DELIVER_FIX_PROMPT = """In this worktree ({WT}, branch {TMP_BR}), `{SRC}` merged cleanly into `{ONTO}` ({ONTO_OID}),
but the build/test check failed. Read AGENTS.md first, inspect the recent merge (`git show --stat HEAD` and
`git log --oneline {ONTO_OID}..HEAD`), fix the integration issue, commit your fix on `{TMP_BR}`, and re-run the checks.
Never push and never touch another tree or branch.

Failure output:
```
{ERR}
```"""

SELFDEV_PROMPT = """Self-develop the Bug Desk tooling in this git worktree ({WT}, branch {BR}).
Bug desk and review scripts in this repo:
- scripts/bugdesk.py (TUI monitor, bugfix, AI chat UI, verify, viewer; symlinked from ~/.cache/tinycc-review/trial.py)
- scripts/bugdesk_ai.py (AI chat service bugdesk-ai, engine/card management, /commands, opencode runner)
- scripts/bugdesk_review.py, scripts/bugdesk_verify.py, scripts/bugdesk_reports.py, scripts/bugdesk_cloud.py, scripts/bugdesk_sonnet.py
- scripts/review_*.py

Rules:
1. Read the relevant script(s) before editing; keep functions small and follow the existing style.
2. Work ONLY in `{WT}` on branch `{BR}`. Never modify `{TREE}`, live `~/.cache/tinycc-review/` files, or push.
3. Verify every change:
   - Run `python3 -B -m py_compile` on every modified `.py` file.
   - Run a focused Python unit/smoke test (using `/tmp` for any state files, never live `~/.cache/tinycc-review/`).
4. Stage and commit only your modified files on `{BR}` with a clear commit message.
5. End with a short summary: files changed, commit hash, checks run and their results.

# Task
{TASK}

# Latest plan context (if relevant)
{PLAN}"""


# ---------- files ----------

def _p(n): return os.path.join(CHAT, n)


class lock:
    def __enter__(self):
        os.makedirs(CHAT, exist_ok=True)
        self.f = open(_p(".lock"), "w"); fcntl.flock(self.f, fcntl.LOCK_EX); return self
    def __exit__(self, *a):
        fcntl.flock(self.f, fcntl.LOCK_UN); self.f.close()


def state():
    try: s = json.load(open(_p("state.json")))
    except (OSError, ValueError): s = {}
    s.setdefault("models", dict(DEFAULT)); s.setdefault("status", "idle"); s.setdefault("offset", 0)
    return s


def save_state(s):
    tmp = _p("state.json.tmp"); json.dump(s, open(tmp, "w"), indent=1); os.replace(tmp, _p("state.json"))


def set_state(**kw):
    with lock():
        s = state(); s.update(kw); save_state(s)


def history(n=None):
    try: rows = [json.loads(l) for l in open(_p("history.jsonl")) if l.strip()]
    except OSError: rows = []
    return rows[-n:] if n else rows


def post(role, text, **kw):
    with lock():
        with open(_p("history.jsonl"), "a") as f:
            f.write(json.dumps(dict(ts=time.strftime("%F %T"), role=role, text=text, **kw)) + "\n")


def unit_active(u):
    return subprocess.run(["systemctl", "--user", "is-active", "--quiet", u]).returncode == 0


def send(text, mode):
    """the console's side: queue a request and start the service if it is not running"""
    os.makedirs(CHAT, exist_ok=True)
    with lock():
        with open(_p("inbox.jsonl"), "a") as f:
            f.write(json.dumps({"ts": time.strftime("%F %T"), "mode": mode, "text": text}) + "\n")
    post("user", text.strip(), mode=mode)   # shown at once, not when the service gets to it (2026-12-06)
    if not unit_active(UNIT):
        subprocess.run(["systemctl", "--user", "reset-failed", UNIT], capture_output=True)
        subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + UNIT, "-p", "TimeoutStopSec=150",
                        "-p", "StandardOutput=append:" + _p("service.log"), "-p", "StandardError=inherit",
                        sys.executable, os.path.abspath(__file__), "--serve"])


# ---------- the card and the engines ----------

def gpu_busy(me=UNIT):
    """why unit `me` must not take the card now ('' = it may): experiments, batches, the fix queue and a running review
    come first; a review also waits for the chat's llama-server"""
    for u in ("bench-go", "bugdesk-review", "bugdesk-sonnet", "bugdesk-ai-llama") + tuple("fsec-" + x for x in ("nemo", "exp2", "exp3", "exp4", "exp5", "exp6",
                                                                             "exp7", "exp8", "exp9", "report", "tooling")):
        if u == me or (u == "bugdesk-ai-llama" and me == UNIT): continue
        if unit_active(u): return u + " runs"
    if me != UNIT and unit_active(UNIT) and state().get("card"): return "the chat holds the card (%s)" % state()["card"]
    ps = subprocess.run(["ps", "-eo", "args="], capture_output=True, text=True).stdout
    if re.search(r"\bbatch\.py (base|add|auto|run|go|approve|merge|judge|refix|fallback|deliver)\b", ps): return "a batch runs"
    return ""


def _strata_model(m):
    try:
        return json.load(open(m["config"])).get("model_name") or "judge"
    except (OSError, ValueError, KeyError):
        return "judge"


class Engine:
    """one model on the card at a time: Strata models (:8096, via judge_llm.FlashNext with config), or a
    llama-server on :8199 under an llmutils claim"""
    def __init__(self, say, me=UNIT, stream=None):
        self.name = self.ctx = self.unit = self.claim = self.client = None; self.say = say
        self.me, self.stream = me, stream or _p("stream.txt")
        self.status = (lambda x: set_state(status=x)) if me == UNIT else (lambda x: say(x))

    def url(self):
        if self.name and MODELS[self.name]["engine"] == "strata":
            sys.path.insert(0, BENCH); import run as benchrun
            return "http://127.0.0.1:%d/v1" % benchrun.STRATA_PORT
        return "http://127.0.0.1:%d/v1" % PORT

    def use(self, name):
        if name == self.name: return
        self.stop()
        while True:
            why = gpu_busy(self.me)
            if not why: break
            if why != getattr(self, "_why", None): self.status("waiting for the card: " + why); self._why = why
            time.sleep(30)
        m = MODELS[name]
        self.status("loading " + m["label"])
        t = time.time()
        if m["engine"] == "strata":
            from pathlib import Path
            sys.path.insert(0, BENCH); import judge_llm
            # USER 2026-12-08: Strata waits for RAM/llama-bench before starting; say why (once per change)
            seen = [None]
            def wait_note(x):
                k = re.sub(r"\d+ GB free", "", x)
                if k != seen[0]: seen[0] = k; self.status(x.replace("judge: ", ""))
            cfg = Path(m["config"]) if m.get("config") else judge_llm.CONFIG
            self.ctx = judge_llm.FlashNext(wait_note, config=cfg); self.ctx.__enter__()
        else:
            sys.path.insert(0, H + "/repos/llmutils"); from llmutils.client import Client
            self.client = Client(name=self.me)
            self.claim = self.client.claim(self.me, "%s: %s" % (self.me, name), loading=True, lease=4 * 3600)["claim"]
            self.client.sweep(self.claim, self.me)
            if f":{PORT} " in subprocess.run(["ss", "-ltn"], capture_output=True, text=True).stdout:
                raise RuntimeError("port %d is taken" % PORT)
            self.unit = self.me + "-llama"
            subprocess.run(["systemctl", "--user", "reset-failed", self.unit], capture_output=True)
            subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + self.unit,
                            "-p", "StandardOutput=truncate:" + _p(self.me + "-llama.log"), "-p", "StandardError=inherit",
                            LS, "--host", "127.0.0.1", "--port", str(PORT), "-m", m["path"], "-c", str(m["ctx"]),
                            "-fa", "on", "--jinja", "--reasoning-format", "deepseek", "-np", "1", "--reasoning-budget",
                            str(getattr(self, "budget", 16000)), "--alias", name] + m["args"], check=True)
            while True:
                if not unit_active(self.unit): raise RuntimeError("llama-server for %s stopped, see %s" % (name, _p(self.me + "-llama.log")))
                try:
                    ids = [x["id"] for x in json.load(urllib.request.urlopen(self.url() + "/models", timeout=5))["data"]]
                    if name in ids or any(os.path.basename(m["path"]) in i for i in ids): break
                    raise RuntimeError("port %d serves %s" % (PORT, ids))
                except OSError:
                    if time.time() - t > 1800: raise RuntimeError("%s did not load in 30 min" % name)
                    time.sleep(3)
        self.name = name
        if self.me == UNIT: set_state(card=name)
        self.say("%s loaded in %.0f s" % (m["label"], time.time() - t))

    def stop(self):
        if self.ctx:
            try: self.ctx.__exit__(None, None, None)
            finally: self.ctx = None
            subprocess.run(["systemctl", "--user", "stop", "strata-bench"], capture_output=True, timeout=120)
        if self.unit:
            subprocess.run(["systemctl", "--user", "stop", self.unit], capture_output=True, timeout=120); self.unit = None
        if self.client and self.claim: self.client.release(self.claim); self.claim = None
        if self.name and self.me == UNIT: set_state(card=None)
        self.name = None

    def chat(self, msgs, label):
        """streamed; thinking and answer go to stream.txt"""
        m = MODELS[self.name]
        body = {"model": _strata_model(m) if m["engine"] == "strata" else self.name, "messages": msgs,
                "max_tokens": 32000, "stream": True}
        body.update(m["body"])
        eff = getattr(self, "effort", None)   # USER 2026-12-07: the verification thinks at low effort
        if eff:
            if m["engine"] == "strata": body["reasoning_effort"] = eff
            else: body["chat_template_kwargs"] = dict(body.get("chat_template_kwargs") or {}, reasoning_effort=eff)
        if getattr(self, "budget", None) and m["engine"] == "strata":
            body["reasoning_budget_tokens"] = int(self.budget)
        os.makedirs(os.path.dirname(self.stream), exist_ok=True)
        sf = open(self.stream, "a", buffering=1)
        sf.write("\x01H%s %s %s\n" % (time.strftime("%T"), self.name, label))
        think, ans, kind = [], [], None
        r = urllib.request.Request(self.url() + "/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(r, timeout=7200) as resp:
                for raw in resp:
                    line = raw.decode("utf-8", "replace").strip()
                    if not line.startswith("data:"): continue
                    data = line[5:].strip()
                    if data == "[DONE]": break
                    try: ev = json.loads(data)
                    except ValueError: continue
                    for ch in ev.get("choices") or []:
                        dl = ch.get("delta") or {}
                        for k, txt, acc in (("T", dl.get("reasoning_content"), think), ("S", dl.get("content"), ans)):
                            if txt: acc.append(txt); sf.write(("\x01" + k if k != kind else "") + txt); kind = k
        finally:
            sf.write("\n"); sf.close()
        out = "".join(ans) or "".join(think)
        return re.sub(r"<think>.*?</think>", "", out, flags=re.S).strip()

    def ask_with_fallback(self, name, msgs, label, fallback=FALLBACK_MODEL, check=None):
        """Try `name` up to 2x; if it fails twice (exception, empty, or check(out) is False), fall back to `fallback`."""
        import http.client
        last_err = None
        for attempt in (1, 2):
            try:
                self.use(name)
                out = self.chat(msgs, label)
                if out.strip() and (check is None or check(out)):
                    return out
                last_err = RuntimeError("%s returned empty/unusable output" % name)
            except (OSError, http.client.HTTPException, RuntimeError) as e:
                last_err = e
            if attempt == 1:
                self.say("%s failed (%s), retrying (#2)..." % (name, last_err))
                try: self.stop()
                except Exception: pass
        if fallback and name != fallback:
            self.say("%s failed 2x (%s), falling back to %s" % (name, last_err, fallback))
            self.use(fallback)
            out = self.chat(msgs, label + " (fallback)")
            if out.strip() and (check is None or check(out)):
                return out
        raise last_err


# ---------- requests ----------

def attachments(text):
    """paths, docs/bugs slugs and loop names in a message -> [(path, content)]"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import bugdesk_reports as br
    out, seen = [], set()
    def add(p, cap=40000):
        p = os.path.realpath(p)
        if p in seen or not os.path.isfile(p): return
        seen.add(p); t = open(p, errors="replace").read()
        out.append((p, t[:cap] + ("\n[... cut at %d of %d bytes]" % (cap, len(t)) if len(t) > cap else "")))
    for tok in re.findall(r"[\w./~:+-]+", text):
        tok = tok.rstrip(".:,")
        if len(tok) < 4: continue
        d = br.loop_dir(tok) if "/" in tok else None
        if d:
            for f in ("report.md", "report.evidence.md", "paths.md"): add(os.path.join(d, f), 20000)
            continue
        for c in (os.path.expanduser(tok), os.path.join(TREE, tok), os.path.join(FSEC, tok), os.path.join(CHAT, tok),
                  os.path.join(TREE, "docs/bugs", tok if tok.endswith(".md") else tok + ".md")):
            if os.path.isfile(c): add(c); break
    return out


def links_in(text):
    return [p for p in re.findall(r"(/[\w./+-]+\.(?:md|c|py|log|txt|json))", text) if os.path.isfile(p)]


def plan_msgs(st, user):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import bugdesk_reports as br
    msgs = [{"role": "system", "content": PLAN_SYSTEM.replace("{TREE}", TREE).replace("{TOOLS}", br.TOOLS)}]
    since = st.get("cleared", "")
    for h in history(40):
        if h["ts"] < since or h["role"] not in ("user", "assistant") or h.get("mode") != "plan": continue
        msgs.append({"role": h["role"], "content": h.get("full") or h["text"]})
    att = attachments(user)
    full = user + "".join("\n\n# Attached: %s\n%s" % (p, t) for p, t in att)
    msgs.append({"role": "user", "content": full})
    return msgs, full, [p for p, _ in att]


def last_plan(st):
    for h in reversed(history()):
        if h["ts"] < st.get("cleared", ""): break
        if h["role"] == "assistant" and h.get("mode") == "plan": return h["text"]
    return ""


def _run_opencode(eng, name, wt, title, prompt, run, status, label):
    m = MODELS[name]
    model_id = _strata_model(m) if m["engine"] == "strata" else name
    os.makedirs(run + "/xdg/opencode", exist_ok=True)
    rules = BENCH + "/xdg/opencode/AGENTS.md"
    if os.path.exists(rules): shutil.copy(rules, run + "/xdg/opencode/AGENTS.md")
    cfg = {"$schema": "https://opencode.ai/config.json", "small_model": "ai/" + model_id,
           "providers": {"ai": {"name": "bug fixer AI", "package": "aisdk:@ai-sdk/openai-compatible",
                                "settings": {"baseURL": eng.url(), "apiKey": "local"},
                                "models": {model_id: {"name": m["label"], "compatibility": {"reasoningField": "reasoning_content"},
                                                      "capabilities": {"tools": True, "input": ["text"], "output": ["text"],
                                                                       "reasoning": {"supported": True}},
                                                      "limit": {"context": m["ctx"], "input": m["ctx"] - 32768, "output": 32768},
                                                      "body": {k: v for k, v in m["body"].items()}}}}}}
    json.dump(cfg, open(run + "/xdg/opencode/opencode.jsonc", "w"), indent=1)
    open(run + "/prompt.md", "w").write(prompt)
    env = dict(os.environ, XDG_CONFIG_HOME=run + "/xdg", XDG_DATA_HOME=run + "/data", XDG_STATE_HOME=run + "/state",
               OPENCODE_DISABLE_AUTOUPDATE="1")
    set_state(status=status)
    sf = open(_p("stream.txt"), "a", buffering=1); sf.write("\x01H%s %s %s %s\n" % (time.strftime("%T"), name, label, title))
    last_text, t0 = "", time.time()
    with open(run + "/events.jsonl", "w") as ev:
        p = subprocess.Popen([OPENCODE, "run", "--standalone", "--auto", "--format", "json", "--model", "ai/" + model_id,
                              "--title", title, prompt], cwd=wt, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        for line in p.stdout:
            ev.write(line)
            try: e = json.loads(line)
            except ValueError: sf.write("\x01S" + line); continue
            part = e.get("part") or {}
            if part.get("type") == "text" and part.get("text"): last_text = part["text"]; sf.write("\x01S" + part["text"] + "\n")
            elif part.get("type") == "reasoning" and part.get("text"): sf.write("\x01T" + part["text"] + "\n")
            elif part.get("type") == "tool":
                st_ = part.get("state") or {}
                sf.write("\x01S[tool %s] %s\n" % (part.get("tool"), json.dumps(st_.get("input"))[:300]))
        p.wait()
    sf.close()
    return p.returncode, last_text, time.time() - t0


def _opencode_with_fallback(eng, name, wt, title, prompt, run, status, label, fallback=FALLBACK_MODEL):
    """Run opencode with `name` up to 2x; if it exits non-zero twice, fall back to `fallback`."""
    eng.use(name)
    rc, last_text, elapsed = _run_opencode(eng, name, wt, title, prompt, run, status, label)
    used = name
    if rc != 0:
        post("system", "%s exited %d with %s; retrying (#2)..." % (label, rc, name))
        rc, last_text, el2 = _run_opencode(eng, name, wt, title, prompt, run + "-r2", status + " (#2)", label)
        elapsed += el2
        if rc != 0 and fallback and name != fallback:
            post("system", "%s failed 2x with %s; falling back to %s" % (label, name, MODELS[fallback]["label"]))
            eng.use(fallback)
            used = fallback
            rc, last_text, el3 = _run_opencode(eng, fallback, wt, title, prompt, run + "-fn",
                                               status + " (fallback %s)" % fallback, label)
            elapsed += el3
    return rc, last_text, elapsed, used


def implement(eng, st, note):
    plan = last_plan(st)
    if not plan and not note.strip():
        post("system", "Nothing to implement: write a plan in plan mode first (or say what to do)."); return
    name = st["models"]["implement"]
    ts = time.strftime("%Y%m%d-%H%M%S"); br = "ai/" + ts; wt = H + "/repos/tinycc-ai-" + ts
    r = subprocess.run(["git", "-C", TREE, "worktree", "add", "-q", "-b", br, wt, "HEAD"], capture_output=True, text=True)
    if r.returncode: post("system", "git worktree add failed: " + r.stderr.strip()); return
    base = subprocess.run(["git", "-C", wt, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    run = _p("runs/" + ts)
    prompt = IMPL_PROMPT.replace("{WT}", wt).replace("{BR}", br).replace("{PLAN}", plan or "(none: see the note)").replace("{NOTE}", note or "-")
    post("system", "implement: %s in %s (branch %s), log %s" % (MODELS[name]["label"], wt, br, run + "/events.jsonl"), links=[run + "/prompt.md"])
    rc, last_text, elapsed, used = _opencode_with_fallback(
        eng, name, wt, br, prompt, run, "implementing with %s in %s" % (name, wt), "implement")
    log = subprocess.run(["git", "-C", wt, "log", "--oneline", base + "..HEAD"], capture_output=True, text=True).stdout.strip()
    stat = subprocess.run(["git", "-C", wt, "diff", "--stat", base], capture_output=True, text=True).stdout.strip()
    post("assistant", "**implement done** (%s, %.0f min, exit %d)\n\nworktree `%s`, branch `%s`\n\ncommits:\n```\n%s\n```\nchanges since the base:\n```\n%s\n```\n\n%s"
         % (MODELS[used]["label"], elapsed / 60, rc, wt, br, log or "(none)", stat or "(none)", last_text[-3000:]),
         mode="implement", model=used)


# ---------- /deliver ----------

DELIVER_BRANCH = "deliver/readonly"
DELIVER_MODEL = "qwen4-35b"


def _git(repo, *args):
    return subprocess.run(["git", "-C", repo, *args], capture_output=True, text=True)


def _worktrees(repo):
    by_br, by_path, cur = {}, {}, {}
    r = _git(repo, "worktree", "list", "--porcelain")
    for line in r.stdout.splitlines() + [""]:
        if not line.strip():
            if cur.get("worktree"):
                p = os.path.realpath(cur["worktree"])
                br = cur.get("branch", "").removeprefix("refs/heads/")
                by_path[p] = br
                if br: by_br[br] = p
            cur = {}
        elif " " in line:
            k, v = line.split(" ", 1); cur[k] = v
    return by_br, by_path


def _unmerged_ai_branches(repo, onto):
    r = _git(repo, "for-each-ref", "--no-merged", "refs/heads/" + onto, "--sort=-committerdate",
             "--format=%(refname:short)", "refs/heads/ai/")
    if r.returncode: return []
    return [x.strip() for x in r.stdout.splitlines() if x.strip()]


def _prep_worktree(wt):
    if os.path.exists(os.path.join(wt, "configure")) and not os.path.exists(os.path.join(wt, "config.mak")):
        subprocess.run(["./configure"], cwd=wt, capture_output=True, text=True)
    for rel in (".venv", "tests/ir_tests/qemu/mps2-an505/newlib_build"):
        src, dst = os.path.join(TREE, rel), os.path.join(wt, rel)
        if os.path.exists(src) and not os.path.exists(dst):
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            os.symlink(src, dst)
    for sub in ("tests/ir_tests/qemu/mps2-an505/libs/newlib", "tests/benchmarks/mibench"):
        src, dst = os.path.join(TREE, sub), os.path.join(wt, sub)
        if os.path.isdir(src) and os.listdir(src) and os.path.isdir(dst) and not os.listdir(dst):
            _git(wt, "-c", "protocol.file.allow=always", "-c", "submodule.%s.url=%s" % (sub, src),
                 "submodule", "update", "--init", sub)


def _verify_worktree(wt, changed_files):
    if changed_files and all(f.endswith((".py", ".md", ".txt", ".json")) for f in changed_files) and not any(
            f.startswith(("source/", "lib/", "include/", "tests/")) for f in changed_files):
        pys = [f for f in changed_files if f.endswith(".py") and os.path.isfile(os.path.join(wt, f))]
        if pys:
            r = subprocess.run([sys.executable, "-B", "-m", "py_compile"] + pys, cwd=wt,
                               env=dict(os.environ, PYTHONPYCACHEPREFIX="/tmp/bugdesk-pyc"), capture_output=True, text=True)
            if r.returncode:
                return False, "py_compile failed:\n" + (r.stdout + "\n" + r.stderr).strip()[-2000:]
        return True, "passed: py_compile (%d file(s))" % len(pys)
    jobs = str(max(1, min(os.cpu_count() or 4, 16)))
    steps = []
    if any(f.startswith("source/") and f.endswith(".c") for f in changed_files) and os.path.exists(os.path.join(wt, "scripts/gen_unity.py")):
        steps.append(("unity-check", [sys.executable, "scripts/gen_unity.py", "--check"]))
    steps.append(("make cross", ["make", "-j" + jobs, "cross"]))
    skip_prereqs = ["-o", "test-submodules", "-o", "patch-newlib", "-o", "test-prepare", "-o", "download-gcc-tests", "-o", "cross"]
    if os.path.exists(os.path.join(wt, "tests/ir_tests/libc_includes/newlib/stdio.h")):
        steps.append(("make test-ir", ["make"] + skip_prereqs + ["test-ir"]))
    steps.append(("make test-frontend", ["make", "-o", "cross", "test-frontend"]))
    steps.append(("make ut", ["make", "-o", "cross", "ut"]))
    ran = []
    for name, cmd in steps:
        r = subprocess.run(cmd, cwd=wt, capture_output=True, text=True)
        if r.returncode:
            out = (r.stdout + "\n" + r.stderr).strip()
            return False, "%s failed (exit %d):\n%s" % (name, r.returncode, out[-3000:])
        ran.append(name)
    return True, "passed: " + ", ".join(ran)


def _conflict_markers(wt, files):
    pat = re.compile(r"^(<{7} |={7}$|>{7} )", re.M)
    bad = []
    for f in files:
        p = os.path.join(wt, f)
        if os.path.isfile(p):
            try:
                if pat.search(open(p, errors="replace").read()): bad.append(f)
            except OSError: pass
    return bad


def _resolve_src_branch(args, onto, by_br, by_path):
    if not args:
        cands = _unmerged_ai_branches(TREE, onto)
        return (cands[0], "") if cands else (None, "no unmerged ai/* branch to deliver onto %s" % onto)
    arg = os.path.expanduser(args[0])
    if os.path.isdir(arg):
        rp = os.path.realpath(arg)
        br = by_path.get(rp) or _git(rp, "symbolic-ref", "--short", "HEAD").stdout.strip()
        return (br, "") if br else (None, "worktree %s is on detached HEAD" % arg)
    for cand in (arg, "ai/" + arg):
        if _git(TREE, "rev-parse", "--verify", "refs/heads/" + cand).returncode == 0:
            return cand, ""
    return None, "branch or worktree %r not found" % args[0]


def _pending_batches():
    """undelivered batch.py batches with merge.json + review/verdicts.json (newest first)"""
    out = []
    bjs = glob.glob(BW + "/batches/*/batch.json")
    bjs.sort(key=lambda x: os.path.getmtime(os.path.dirname(x) + "/batch.out")
             if os.path.exists(os.path.dirname(x) + "/batch.out") else os.path.getmtime(x), reverse=True)
    for bj in bjs:
        bd = os.path.dirname(bj)
        if os.path.exists(bd + "/DELIVERED") or os.path.exists(bd + "/ACCEPTED") or os.path.exists(bd + "/STOPPED"):
            continue
        mj, vj = bd + "/merge.json", bd + "/review/verdicts.json"
        if not (os.path.exists(mj) and os.path.exists(vj)):
            continue
        try:
            merge = json.load(open(mj)); verdicts = json.load(open(vj))
        except (OSError, ValueError):
            continue
        inn = (merge.get("applied") or []) + (merge.get("resolved") or [])
        ok_tasks = [t for t in inn if verdicts.get(t) == "ok"]
        if not ok_tasks:
            continue
        try: oc = json.load(open(bd + "/OUTCOME"))
        except (OSError, ValueError): oc = {}
        dup = oc.get("ok") is False and "duplicate" in (oc.get("text") or "").lower()
        out.append({"name": os.path.basename(bd), "dir": bd, "ok_tasks": ok_tasks, "outcome": oc, "duplicate": dup})
    return out


def _stream_cmd(cmd, cwd, env, title):
    sf = open(_p("stream.txt"), "a", buffering=1)
    sf.write("\x01H%s %s\n" % (time.strftime("%T"), title))
    out = []
    p = subprocess.Popen(cmd, cwd=cwd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    for line in p.stdout:
        out.append(line); sf.write("\x01S" + line)
    p.wait(); sf.close()
    return p.returncode, "".join(out)


def _deliver_batch(eng, b, force=False, resolve=None):
    bd = os.path.join(BW, "batches", b)
    if not os.path.isfile(os.path.join(bd, "batch.json")):
        post("system", "deliver: batch %r not found in %s" % (b, BW + "/batches")); return
    if os.path.exists(bd + "/DELIVERED") and not force:
        post("system", "deliver: batch %s is already delivered: %s" % (b, open(bd + "/DELIVERED").read().strip())); return
    if not (os.path.exists(bd + "/merge.json") and os.path.exists(bd + "/review/verdicts.json")):
        post("system", "deliver: batch %s is not ready to deliver (missing merge.json or review/verdicts.json)" % b); return
    try: oc = json.load(open(bd + "/OUTCOME"))
    except (OSError, ValueError): oc = {}
    if oc.get("ok") is False and "duplicate" in (oc.get("text") or "").lower() and not force:
        post("system", "deliver: batch %s is marked duplicate (%s); run `/deliver %s --force` to retry anyway"
             % (b, oc.get("text", ""), b)); return

    why = gpu_busy()
    if why:
        post("system", "deliver: cannot run batch %s while %s" % (b, why)); return
    if eng.name:
        eng.stop()

    batch_py = os.path.join(BENCH, "batch.py")
    cmd = [sys.executable, batch_py, "deliver", b]
    for mode in ("accept", "skip"):
        files = [f for f, m in (resolve or {}).items() if m == mode]
        if files: cmd += ["--" + mode, ",".join(files)]
    set_state(status="deliver: running batch.py deliver %s" % b)
    rc, log_txt = _stream_cmd(cmd, BENCH, os.environ, "deliver batch " + b)
    if rc == 4:
        clash = bd + "/deliver/clash.md"
        try: clash_txt = open(clash).read()
        except OSError: clash_txt = "(see %s)" % clash
        post("assistant", "**deliver batch `%s` paused**: uncommitted edits in the shared tree collide with this "
             "delivery; nothing moved.\n\n%s" % (b, clash_txt[:6000]),
             mode="deliver", model="git", links=[clash]); return
    used_qwen = False
    if rc == 3:
        used_qwen = True
        post("system", "deliver: batch %s conflicts with the shared tree; resolving with %s (llama_hold)..."
             % (b, MODELS[DELIVER_MODEL]["label"]), links=[bd + "/batch.out"])
        set_state(status="delivering batch %s with %s" % (b, DELIVER_MODEL))
        env = dict(os.environ, BENCH_BACKEND="llama", LLAMA_LOG=os.path.join(bd, "llama.log"))
        rc, q_txt = _stream_cmd([sys.executable, os.path.join(BENCH, "llama_hold.py"), "qwen4-q8", "--",
                                 sys.executable, batch_py, "deliver", b], BENCH, env, "deliver batch %s (qwen4-35b-q8)" % b)
        log_txt += "\n" + q_txt

    try: tail = "\n".join(open(bd + "/batch.out", errors="replace").read().splitlines()[-25:])
    except OSError: tail = log_txt[-2500:]

    if rc == 0 and os.path.exists(bd + "/DELIVERED"):
        deliv = open(bd + "/DELIVERED").read().strip()
        try: verdicts = json.load(open(bd + "/review/verdicts.json"))
        except (OSError, ValueError): verdicts = {}
        ok_tasks = [t for t, v in verdicts.items() if v == "ok"]
        if not os.path.exists(bd + "/ACCEPTED"):
            open(bd + "/ACCEPTED", "w").write("approved by the judge (Flash-Next), delivered %s: %s\n"
                                              % (time.strftime("%F %T"), ", ".join(ok_tasks)))
        open(bd + "/OUTCOME", "w").write(json.dumps({
            "ok": True, "text": "%d fixes (%s), %s" % (len(ok_tasks), ", ".join(ok_tasks), deliv),
            "at": time.strftime("%F %T")}) + "\n")
        post("assistant", "**delivered batch `%s`** (`%s`%s)\n\n```\n%s\n```"
             % (b, deliv, ", conflicts resolved by Qwen4-35B" if used_qwen else "", tail[-2000:]),
             mode="deliver", model=DELIVER_MODEL if used_qwen else "git", links=[bd + "/batch.out"])
    else:
        reason = next((l.split(" deliver: ", 1)[1][:160] for l in reversed(tail.splitlines()) if " deliver: " in l), "exit %d" % rc)
        open(bd + "/OUTCOME", "w").write(json.dumps({
            "ok": False, "text": "deliver stopped: " + reason, "at": time.strftime("%F %T")}) + "\n")
        post("assistant", "**deliver batch `%s` failed** (exit %d)\n\n```\n%s\n```" % (b, rc, tail[-2500:]),
             mode="deliver", model=DELIVER_MODEL if used_qwen else "git", links=[bd + "/batch.out"])


def deliver(eng, args):
    onto, no_test, keep, list_only, force, pos, resolve = DELIVER_BRANCH, False, False, False, False, [], {}
    i = 0
    while i < len(args):
        a = args[i]
        if a == "--list": list_only = True
        elif a == "--no-test": no_test = True
        elif a == "--keep": keep = True
        elif a == "--force": force = True
        elif a == "--onto":
            if i + 1 >= len(args): post("system", "usage: /deliver [TARGET] [--onto BR] [--no-test] [--keep] [--force] [--list]"); return
            onto = args[i + 1]; i += 1
        elif a in ("--accept", "--skip"):
            # after a deliver batch pauses on a clash.md: take the batch's version (accept) or keep the local
            # edit and leave the file out of this delivery (skip); no file list (or one right before another
            # --option) means every clashing file
            mode = a[2:]
            if i + 1 < len(args) and not args[i + 1].startswith("--"):
                resolve.update({f.strip(): mode for f in args[i + 1].split(",") if f.strip()}); i += 1
            else:
                resolve["*"] = mode
        elif a.startswith("-"):
            post("system", "unknown option %s\nusage: /deliver [TARGET] [--onto BR] [--no-test] [--keep] [--force] [--list]" % a); return
        else:
            pos.append(a)
        i += 1

    r_onto = _git(TREE, "rev-parse", "--verify", "refs/heads/" + onto)
    if r_onto.returncode:
        post("system", "deliver: target branch %s does not exist in %s" % (onto, TREE)); return
    onto_oid = r_onto.stdout.strip()
    by_br, by_path = _worktrees(TREE)

    if list_only:
        cands = _unmerged_ai_branches(TREE, onto)
        batches = _pending_batches()
        parts = []
        if cands:
            rows = []
            for b in cands:
                n = _git(TREE, "rev-list", "--count", onto + ".." + b).stdout.strip() or "?"
                subj = _git(TREE, "log", "-1", "--format=%s", b).stdout.strip()
                rows.append("%-20s %s commits  %-38s  %s" % (b, n, by_br.get(b, "-"), subj[:60]))
            parts.append("unmerged ai/* branches (target %s):\n%s" % (onto, "\n".join(rows)))
        if batches:
            rows = ["%-8s %d ok (%s)  %s" % (x["name"], len(x["ok_tasks"]), ", ".join(x["ok_tasks"])[:40],
                                              x["outcome"].get("text") or "ready to deliver") for x in batches]
            parts.append("undelivered batches:\n%s" % "\n".join(rows))
        post("system", "\n\n".join(parts) if parts else "no unmerged ai/* branches ahead of %s and no undelivered batches" % onto); return

    if len(pos) > 1:
        post("system", "usage: /deliver [TARGET] [--onto BR] [--no-test] [--keep] [--force] [--list]"); return
    if pos and os.path.isdir(os.path.join(BW, "batches", pos[0])):
        _deliver_batch(eng, pos[0], force=force, resolve=resolve); return
    # --accept/--skip with no batch name: --accept/--skip only means anything for a batch.py delivery (resuming
    # the last one's clash.md), so it always picks a pending batch, never the ai/* branch merge below
    if not pos and (resolve or not _unmerged_ai_branches(TREE, onto)):
        batches = _pending_batches()
        act = [x for x in batches if not x["duplicate"]]
        if act:
            _deliver_batch(eng, act[0]["name"], force=force, resolve=resolve); return
        if batches:
            notes = "\n".join("- %s: %s" % (x["name"], x["outcome"].get("text") or "duplicate") for x in batches)
            post("system", "deliver: no unmerged ai/* branches and no actionable batches (only duplicate-marked ones):\n%s\n"
                 "pass `/deliver <batch> --force` to run batch.py deliver anyway" % notes); return
        post("system", "deliver: no unmerged ai/* branch ahead of %s and no undelivered batch" % onto); return
    src, err = _resolve_src_branch(pos, onto, by_br, by_path)
    if not src:
        post("system", "deliver: " + err); return
    src_oid = _git(TREE, "rev-parse", "refs/heads/" + src).stdout.strip()
    ahead = int(_git(TREE, "rev-list", "--count", onto + ".." + src).stdout.strip() or 0)
    if ahead == 0:
        post("system", "deliver: %s has no commits ahead of %s (already delivered)" % (src, onto)); return
    src_wt = by_br.get(src)
    if src_wt and _git(src_wt, "status", "--porcelain").stdout.strip():
        post("system", "deliver: worktree %s (%s) has uncommitted changes; commit or stash them first" % (src_wt, src)); return

    ts = time.strftime("%Y%m%d-%H%M%S")
    n = 0
    while True:
        suf = "" if not n else "-%d" % n
        tmp_br = "deliver-tmp/" + ts + suf
        dwt = H + "/repos/tinycc-deliver-" + ts + suf
        if not os.path.exists(dwt) and _git(TREE, "rev-parse", "--verify", "refs/heads/" + tmp_br).returncode:
            break
        n += 1
    rw = _git(TREE, "worktree", "add", "-q", "-b", tmp_br, dwt, onto_oid)
    if rw.returncode:
        post("system", "deliver: git worktree add failed: " + rw.stderr.strip()); return

    cleanup = not keep
    try:
        set_state(status="deliver: preparing %s onto %s" % (src, onto))
        if not no_test:
            _prep_worktree(dwt)
        merge_base = _git(dwt, "merge-base", onto_oid, src_oid).stdout.strip() or onto_oid
        m = _git(dwt, "merge", "--no-ff", "--no-edit", src)
        unmerged = [x for x in _git(dwt, "diff", "--name-only", "--diff-filter=U").stdout.splitlines() if x.strip()]
        if m.returncode and not unmerged:
            cleanup = False
            post("system", "deliver: git merge failed without conflict markers in %s:\n%s" % (dwt, (m.stderr or m.stdout).strip())); return

        run = _p("runs/deliver-" + ts)
        last_text, used_ai = "", False
        if unmerged:
            used_ai = True
            test_step = ("Skip build/tests (--no-test was passed)." if no_test else
                         "Build and test: run `make -j$(nproc) cross` and `make -o test-submodules -o patch-newlib "
                         "-o test-prepare -o download-gcc-tests -o cross test-ir test-frontend ut` (or `tests/ir_tests/run.py` on affected tests if full test-ir is unavailable).")
            prompt = (DELIVER_PROMPT.replace("{WT}", dwt).replace("{TMP_BR}", tmp_br).replace("{SRC}", src)
                      .replace("{SRC_OID}", src_oid[:12]).replace("{ONTO}", onto).replace("{ONTO_OID}", onto_oid[:12])
                      .replace("{MERGE_BASE}", merge_base[:12]).replace("{CONFLICTS}", "\n".join("- " + f for f in unmerged))
                      .replace("{TEST_STEP}", test_step))
            post("system", "deliver: %d conflict(s) merging %s into %s (%s); resolving with %s in %s, log %s"
                 % (len(unmerged), src, onto, ", ".join(unmerged), MODELS[DELIVER_MODEL]["label"], dwt, run + "/events.jsonl"),
                 links=[run + "/prompt.md"])
            rc, last_text, _, _ = _opencode_with_fallback(
                eng, DELIVER_MODEL, dwt, "%s -> %s" % (src, onto), prompt, run,
                "resolving conflicts (%s -> %s) with %s" % (src, onto, DELIVER_MODEL), "deliver")
            if rc:
                cleanup = False
                post("system", "deliver: opencode exited %d; worktree kept at %s (branch %s)" % (rc, dwt, tmp_br)); return

        merge_head = _git(dwt, "rev-parse", "--git-path", "MERGE_HEAD").stdout.strip()
        if merge_head and os.path.exists(os.path.join(dwt, merge_head)):
            cleanup = False
            post("system", "deliver: MERGE_HEAD still present in %s (merge not committed); worktree kept" % dwt); return
        if _git(dwt, "diff", "--name-only", "--diff-filter=U").stdout.strip():
            cleanup = False
            post("system", "deliver: unmerged files remain in %s; worktree kept" % dwt); return
        if _git(dwt, "diff", "--name-only", "HEAD").stdout.strip() or _git(dwt, "diff", "--cached", "--name-only").stdout.strip():
            cleanup = False
            post("system", "deliver: tracked uncommitted changes remain in %s; worktree kept" % dwt); return
        if _git(dwt, "merge-base", "--is-ancestor", onto_oid, "HEAD").returncode or _git(dwt, "merge-base", "--is-ancestor", src_oid, "HEAD").returncode:
            cleanup = False
            post("system", "deliver: %s HEAD does not descend from both %s and %s; worktree kept" % (dwt, onto, src)); return

        changed = [x for x in _git(dwt, "diff", "--name-only", onto_oid + "..HEAD").stdout.splitlines() if x.strip()]
        bad_markers = _conflict_markers(dwt, changed)
        if bad_markers:
            cleanup = False
            post("system", "deliver: conflict markers remain in %s (%s); worktree kept" % (", ".join(bad_markers), dwt)); return

        test_note = "tests skipped (--no-test)"
        if not no_test:
            set_state(status="deliver: verifying build and tests in %s" % dwt)
            ok, test_note = _verify_worktree(dwt, changed)
            if not ok:
                used_ai = True
                prompt = (DELIVER_FIX_PROMPT.replace("{WT}", dwt).replace("{TMP_BR}", tmp_br).replace("{SRC}", src)
                          .replace("{ONTO}", onto).replace("{ONTO_OID}", onto_oid[:12]).replace("{ERR}", test_note))
                post("system", "deliver: clean merge failed verification; invoking %s to fix in %s" % (MODELS[DELIVER_MODEL]["label"], dwt))
                rc, last_text, _, _ = _opencode_with_fallback(
                    eng, DELIVER_MODEL, dwt, "fix %s -> %s" % (src, onto), prompt, run + "-fix",
                    "fixing test failure (%s -> %s) with %s" % (src, onto, DELIVER_MODEL), "deliver-fix")
                if rc or _git(dwt, "diff", "--name-only", "HEAD").stdout.strip() or _git(dwt, "diff", "--cached", "--name-only").stdout.strip():
                    cleanup = False
                    post("system", "deliver: verification fix incomplete in %s (exit %d); worktree kept" % (dwt, rc)); return
                changed = [x for x in _git(dwt, "diff", "--name-only", onto_oid + "..HEAD").stdout.splitlines() if x.strip()]
                ok, test_note = _verify_worktree(dwt, changed)
                if not ok:
                    cleanup = False
                    post("system", "deliver: verification still failing in %s; worktree kept:\n```\n%s\n```" % (dwt, test_note)); return

        new_head = _git(dwt, "rev-parse", "HEAD").stdout.strip()
        cur_onto = _git(TREE, "rev-parse", "refs/heads/" + onto).stdout.strip()
        if cur_onto != onto_oid:
            cleanup = False
            post("system", "deliver: %s moved (%s -> %s) while resolving; keeping %s (%s)" % (onto, onto_oid[:8], cur_onto[:8], dwt, tmp_br)); return

        by_br_now, _ = _worktrees(TREE)
        target_wt = by_br_now.get(onto)
        if target_wt:
            if _git(target_wt, "diff", "--cached", "--name-only").stdout.strip():
                cleanup = False
                post("system", "deliver: staged uncommitted changes in %s (%s); keeping %s (%s)" % (target_wt, onto, dwt, tmp_br)); return
            ff = _git(target_wt, "merge", "--ff-only", new_head)
            if ff.returncode:
                cleanup = False
                post("system", "deliver: fast-forward of %s in %s failed (%s); keeping %s (%s)"
                     % (onto, target_wt, (ff.stderr or ff.stdout).strip(), dwt, tmp_br)); return
        else:
            ur = _git(TREE, "update-ref", "refs/heads/" + onto, new_head, onto_oid)
            if ur.returncode:
                cleanup = False
                post("system", "deliver: update-ref %s failed (%s); keeping %s (%s)" % (onto, ur.stderr.strip(), dwt, tmp_br)); return

        stat = _git(dwt, "diff", "--stat", onto_oid + ".." + new_head).stdout.strip()
        log = _git(dwt, "log", "--oneline", onto_oid + ".." + new_head).stdout.strip()
        kept_note = "\nworktree kept: `%s` (branch `%s`)" % (dwt, tmp_br) if keep else ""
        post("assistant", "**delivered `%s` -> `%s`** (`%s`, %d conflict(s)%s)\n\nverification: %s\n\ncommits:\n```\n%s\n```\ndiffstat:\n```\n%s\n```%s%s"
             % (src, onto, new_head[:10], len(unmerged), ", resolved by Qwen4-35B" if used_ai else ", clean merge",
                test_note, log or "(none)", stat or "(none)", kept_note,
                "\n\n" + last_text[-2000:] if last_text else ""),
             mode="deliver", model=DELIVER_MODEL if used_ai else "git")
        return True
    finally:
        if cleanup:
            _git(TREE, "worktree", "remove", "--force", dwt)
            _git(TREE, "branch", "-D", tmp_br)


# ---------- /selfdev ----------

SELFDEV_MODEL = "qwen4-35b"


def selfdev(eng, st, args):
    auto_deliver = "--deliver" in args
    words = [a for a in args if a != "--deliver"]
    task = " ".join(words).strip()
    plan = last_plan(st)
    if not task and not plan:
        post("system", "usage: /selfdev [--deliver] TASK (or write a plan in plan mode first)"); return
    base_ref = DELIVER_BRANCH if _git(TREE, "rev-parse", "--verify", "refs/heads/" + DELIVER_BRANCH).returncode == 0 else "HEAD"
    ts = time.strftime("%Y%m%d-%H%M%S")
    n = 0
    while True:
        suf = "" if not n else "-%d" % n
        br = "ai/selfdev-" + ts + suf
        wt = H + "/repos/tinycc-selfdev-" + ts + suf
        if not os.path.exists(wt) and _git(TREE, "rev-parse", "--verify", "refs/heads/" + br).returncode:
            break
        n += 1
    rw = _git(TREE, "worktree", "add", "-q", "-b", br, wt, base_ref)
    if rw.returncode:
        post("system", "selfdev: git worktree add failed: " + rw.stderr.strip()); return
    base = _git(wt, "rev-parse", "HEAD").stdout.strip()
    m = MODELS[SELFDEV_MODEL]
    run = _p("runs/selfdev-" + ts + suf)
    prompt = (SELFDEV_PROMPT.replace("{WT}", wt).replace("{BR}", br).replace("{TREE}", TREE)
              .replace("{TASK}", task or "(carry out the plan below)").replace("{PLAN}", (plan or "(none)")[:8000]))
    post("system", "selfdev: %s in %s (branch %s, base %s), log %s"
         % (m["label"], wt, br, base_ref, run + "/events.jsonl"), links=[run + "/prompt.md"])
    rc, last_text, elapsed, used_model = _opencode_with_fallback(
        eng, SELFDEV_MODEL, wt, br, prompt, run, "self-developing bugdesk with %s in %s" % (SELFDEV_MODEL, wt), "selfdev")
    log = _git(wt, "log", "--oneline", base + "..HEAD").stdout.strip()
    stat = _git(wt, "diff", "--stat", base).stdout.strip()
    dirty = _git(wt, "diff", "--name-only", "HEAD").stdout.strip() or _git(wt, "diff", "--cached", "--name-only").stdout.strip()
    changed = [x for x in _git(wt, "diff", "--name-only", base + "..HEAD").stdout.splitlines() if x.strip()]
    pys = [f for f in changed if f.endswith(".py") and os.path.isfile(os.path.join(wt, f))]
    pyc_ok, pyc_err = True, ""
    if pys:
        pr = subprocess.run([sys.executable, "-B", "-m", "py_compile"] + pys, cwd=wt,
                            env=dict(os.environ, PYTHONPYCACHEPREFIX="/tmp/bugdesk-pyc"), capture_output=True, text=True)
        if pr.returncode:
            pyc_ok, pyc_err = False, (pr.stdout + "\n" + pr.stderr).strip()

    note = ""
    if not log: note = "\n\nnote: no commits made on `%s`." % br
    elif dirty: note = "\n\nnote: uncommitted changes remain in `%s` (`%s`)." % (wt, dirty)
    elif not pyc_ok: note = "\n\npy_compile failed:\n```\n%s\n```" % pyc_err[-1500:]
    elif not auto_deliver:
        note = "\n\nnext: `/deliver %s` to land onto `%s`, then `/reload` (and restart `trial.py` if `bugdesk.py` changed)" % (br, DELIVER_BRANCH)

    post("assistant", "**selfdev done** (%s, %.1f min, exit %d)\n\nworktree `%s`, branch `%s`\n\ncommits:\n```\n%s\n```\ndiffstat:\n```\n%s\n```%s%s"
         % (MODELS[used_model]["label"], elapsed / 60, rc, wt, br, log or "(none)", stat or "(none)", note,
            "\n\n" + last_text[-2500:] if last_text else ""),
         mode="selfdev", model=used_model)

    if auto_deliver and rc == 0 and log and not dirty and pyc_ok:
        if deliver(eng, [br]):
            post("system", "selfdev: delivered `%s`; run `/reload` (and restart `trial.py` if `bugdesk.py` changed) to activate" % br)


HELP = """modes: plan (talk, analyse, plan) and implement (an opencode agent carries out the last plan in a new worktree)
/report LOOP...  docs/bugs report for a loop with hits (e.g. /report next35-l2/rcmp2)
/gaps LOOP...    tooling gaps of those reports, as top-priority tooling reports
/loops           loops with hits, and which have a report
/setups          the review setups: how each works, what it found
/triage [--family F | --path PREFIX] [--risk high,mid] [-n 20] [--groups 10]
                 Qwen4-35B-Q8 scores the candidate functions; the batch triage/<time>.list holds, most promising first,
                 the top N high/mid functions (one pack each) and N group packs of small low-risk functions
/review [TARGET] [--list BATCH] [-n N | --all]
                 the NEXT pack of the batch (the first not done yet), end to end; -n N or --all for more. With no
                 FILE:FUNC and no --list it takes the newest triage batch. When the packs are done, Qwen4-35B-Q8
                 verifies the set, files cards and reports, commits on deliver/readonly (docs/review/local/<time>.md)
                 and leaves a notice under the tabs (red: something incomplete or rejected); --no-commit skips it.
                 TARGET: a local setup (default qwen35: Qwen4-35B-Q8 analyst -> coder, one revision loop, fallback to
                 Flash-Next after 2x fail; a loop with hits gets the duplicate check, then a report or a second-way
                 section; triage/<time>.done.md sums it up) or glm | minimax (the packs go to that sandbox's cloud queue, unit bugdesk-cloud)
/review FILE:FUNC... [SETUP] [--with FILE]
                 one function; --with adds a file to the pack (the code that writes what the function reads)
/continue        start the last /review or /triage again when it was interrupted (a stop, a crash, a reboot): the
                 packs done stay done, a pack under way goes on from its loop logs; --fresh is dropped
/reviews         what the review unit is doing (the end of its log)
/deliver [TARGET] [--onto TGT] [--list]
                 deliver an ai/* branch or undelivered batch (q20, ...) onto deliver/readonly; Qwen4-35B resolves
                 conflicts and runs tests (--no-test, --keep, --force).  A batch pauses instead of failing when an
                 uncommitted edit in the shared tree collides with it: the diff of both sides is posted, resume
                 with `/deliver BATCH --accept FILE,...` (take the batch's version) or `--skip FILE,...` (keep the
                 local edit, leave the file out this round); a bare --accept/--skip with no file list means all of them
/selfdev [--deliver] TASK
                 Qwen4-35B modifies bugdesk/review scripts in a fresh worktree ai/selfdev-* and tests them
/check [BATCH] [--asan]
                 one suite run on a copy of the batch's base (default: the newest batch with a base), in the background:
                 counts, failures NEW against known_failures.txt, the known ones (batch.py check; base unchanged)
/reload          reload bugdesk-ai service (picks up self-developed bugdesk_ai.py changes)
/models          the models; /model plan NAME, /model impl NAME
/clear           start the talk again (the history stays in history.jsonl)
A path, a docs/bugs slug or a loop name in a message attaches it."""


INSTANT = {"help", "models", "model", "clear", "loops", "setups", "reviews", "review", "triage", "continue", "check"}


def handle(eng, req, release=None):
    text, mode = req["text"].strip(), req.get("mode", "plan")
    st = state()
    if text.startswith("/"):
        cmd, *args = text[1:].split()
        if cmd == "help": post("system", HELP); return
        if cmd == "models":
            post("system", "\n".join("%-11s %s%s" % (n, m["label"], "  <- " + ", ".join(k for k, v in st["models"].items() if v == n)
                                                   if n in st["models"].values() else "") for n, m in MODELS.items())); return
        if cmd == "model":
            if len(args) != 2 or args[0] not in ("plan", "impl", "implement") or args[1] not in MODELS:
                post("system", "usage: /model plan|impl NAME (NAME: %s)" % ", ".join(MODELS)); return
            k = "plan" if args[0] == "plan" else "implement"
            with lock():
                s = state(); s["models"][k] = args[1]; save_state(s)
            post("system", "%s model: %s" % (k, MODELS[args[1]]["label"])); return
        if cmd == "clear": set_state(cleared=time.strftime("%F %T")); post("system", "the talk starts again"); return
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import bugdesk_reports as br
        if cmd == "loops":
            rows = br.loops_with_hits()
            post("system", "\n".join("%-28s %2d hits  %s" % (d.split("/fsec/")[-1], n, "report.md" if r else "-") for d, n, r in rows)
                 or "no loop with a hit in the last week"); return
        if cmd in ("setups", "review", "triage", "reviews", "continue"):
            import bugdesk_review as rv
            if cmd == "continue":
                if unit_active(rv.UNIT): post("system", "a review runs: nothing to continue (/reviews)"); return
                argv, why = rv.interrupted()
                if not argv: post("system", "nothing interrupted: " + why); return
                argv = [x for x in argv if x != "--fresh"]
                release()
                why = rv.start(argv)
                post("system", why or "continued: bugdesk_review.py %s\nlog %s" % (" ".join(argv), rv.LOG)); return
            if cmd == "setups": post("system", rv.setups_text()); return
            if cmd == "reviews":
                try: tail = open(rv.LOG).read().splitlines()[-25:]
                except OSError: tail = ["(no log yet)"]
                post("system", "%s %s\n%s" % (rv.UNIT, "runs" if unit_active(rv.UNIT) else "is not running",
                                              "\n".join(tail))); return
            if cmd == "review":
                import bugdesk_cloud as cl
                targets = list(rv.SETUPS) + list(cl.PROVIDERS) + list(cl.ALIASES)
                setup = next((x for x in args if x in targets), rv.DEFAULT)
                rest = [x for x in args if x != setup]
                if not any(":" in x for x in rest) and "--list" not in rest:
                    lst = rv.newest_list()
                    if not lst:
                        post("system", "no triage batch yet: /triage first, or /review FILE:FUNC... [SETUP]\ntargets: "
                             + ", ".join(rv.SETUPS) + " (local), " + ", ".join(cl.PROVIDERS) + " (cloud)"); return
                    rest += ["--list", lst]
                if setup not in rv.SETUPS:   # cloud: queue the packs now, no engine and no card needed
                    r = subprocess.run([sys.executable, os.path.dirname(os.path.abspath(__file__)) + "/bugdesk_review.py",
                                        "run", "--to", setup] + rest, capture_output=True, text=True)
                    post("system", (r.stdout + r.stderr).strip()[-3000:] or "queued"); return
                argv = ["run", "--setup", setup] + rest
                if "--list" in rest:   # USER 2026-12-06: say what the batch holds before it runs
                    try:
                        l = rest[rest.index("--list") + 1]; allb = rv.batch_items(l)
                        n = 0 if "--all" in rest else int(rest[rest.index("-n") + 1]) if "-n" in rest else 1
                        pick, left = rv.next_items(allb, setup, n)
                        post("system", ("%d of %d packs of the batch left; this /review takes %d (-n N or --all for more)\n"
                                        % (left, len(allb), len(pick))) + (rv.batch_summary(pick, l, setup) if pick
                                                                          else "nothing left: /triage for a new batch"))
                    except Exception as e:
                        post("system", "(no batch summary: %s)" % e)
            else:
                argv = ["triage"] + args
            release()   # the chat gives the card back after its current request; the review waits for it
            why = rv.start(argv)
            post("system", why or "started: bugdesk_review.py %s\nlog %s; /reviews shows it, the monitor lists its loops"
                 % (" ".join(argv), rv.LOG)); return
        if cmd in ("report", "gaps"):
            if not args: post("system", "usage: /%s LOOP..." % cmd); return
            # USER 2026-12-15: Qwen4-35B-Q8 everywhere (2x fail -> Flash-Next fallback)
            mname = "qwen4-35b" if cmd == "report" else st["models"]["plan"]
            ask = lambda p, label: eng.ask_with_fallback(mname, [{"role": "user", "content": p}], label)
            say = lambda x: (set_state(status=x), None)
            if cmd == "report":
                for a in args:
                    set_state(status="report " + a)
                    path, msg = br.report(a, ask, say)
                    post("assistant", "%s: %s%s" % (a, msg, "\n\n" + open(path).read() if path else ""), mode="plan",
                         model=eng.name or mname, links=[path] if path else [])
            else:
                path, msg = br.gaps(args, ask, say)
                post("assistant", "%s%s" % (msg, "\n\n" + open(path).read() if path else ""), mode="plan",
                     model=eng.name or mname, links=[path] if path else [])
            return
        if cmd == "check":
            import threading
            b = next((x for x in args if not x.startswith("--")), "")
            if not b:
                ds = [d for d in glob.glob(BW + "/batches/*/base/template") if os.path.isdir(d)]
                b = os.path.basename(os.path.dirname(os.path.dirname(max(ds, key=os.path.getmtime)))) if ds else ""
            if not b or not os.path.isdir(BW + "/batches/" + b + "/base/template"):
                post("system", "usage: /check [BATCH] [--asan]; no base/template for %r" % b); return
            def go():
                r = subprocess.run([sys.executable, BENCH + "/batch.py", "check", b] + [x for x in args if x == "--asan"],
                                   capture_output=True, text=True)
                post("system", "check %s (exit %d)\n%s" % (b, r.returncode, (r.stdout + r.stderr).strip()[-3500:]))
            threading.Thread(target=go, daemon=True).start()
            post("system", "check %s started (make cross + make test-ir on a copy of the base; the result comes here)" % b); return
        if cmd == "deliver":
            deliver(eng, args); return
        if cmd == "selfdev":
            selfdev(eng, st, args); return
        if cmd == "reload":
            eng.stop()
            post("system", "reloading bugdesk-ai service...")
            set_state(status="reloading", queued=0, card=None)
            os.execv(sys.executable, [sys.executable, os.path.abspath(__file__), "--serve"])
        post("system", "unknown command /%s\n%s" % (cmd, HELP)); return
    if mode == "implement":
        implement(eng, st, text); return
    msgs, full, att = plan_msgs(st, text)
    if att: post("system", "attached: " + ", ".join(att), links=att)
    mname = st["models"]["plan"]
    set_state(status="thinking (%s)" % mname)
    ans = eng.ask_with_fallback(mname, msgs, "plan")
    post("assistant", ans, mode="plan", model=eng.name or mname, links=links_in(ans))
    # the attached text belongs to the talk: keep it for the next turn's history
    with lock():
        rows = history()
        for h in reversed(rows):
            if h["role"] == "user" and h["text"] == text:
                h["full"] = full; break
        with open(_p("history.jsonl.tmp"), "w") as f:
            for h in rows: f.write(json.dumps(h) + "\n")
        os.replace(_p("history.jsonl.tmp"), _p("history.jsonl"))


def serve():
    """the main thread reads the inbox and answers commands at once (2026-12-06: /triage waited minutes behind a plan
    answer); the requests that need a model go to one worker thread, in order"""
    import signal, threading, queue
    signal.signal(signal.SIGTERM, lambda *a: (_ for _ in ()).throw(SystemExit(143)))
    eng = Engine(lambda x: post("system", x))
    jobs, busy = queue.Queue(), threading.Event()
    last = [time.time()]; why = "error, see service.log"
    RELEASE = {"release": True}

    def run(req):
        try:
            if req is RELEASE:
                if eng.name: eng.stop(); post("system", "the chat gave the card back (a review takes it)")
            else: handle(eng, req, release=lambda: jobs.put(RELEASE))
        except Exception as e:
            import traceback; traceback.print_exc()
            post("system", "error: %s: %s" % (type(e).__name__, e))

    def worker():
        while True:
            req = jobs.get(); busy.set()
            run(req)
            busy.clear(); last[0] = time.time()
            set_state(status="idle (%s loaded)" % eng.name if eng.name else "idle", queued=jobs.qsize())

    threading.Thread(target=worker, daemon=True).start()
    set_state(status="idle", pid=os.getpid(), queued=0)
    try:
        while True:
            with lock():
                s = state()
                try: lines = open(_p("inbox.jsonl")).read().splitlines()
                except OSError: lines = []
                todo = lines[s["offset"]:]
                if todo: s["offset"] = len(lines); save_state(s)
            for l in todo:
                try: req = json.loads(l)
                except ValueError: continue
                t = req.get("text", "").strip()
                w = t[1:].split() if t.startswith("/") else []
                if w and (w[0] in INSTANT or (w[0] == "deliver" and "--list" in w[1:])):
                    try: handle(eng, req, release=lambda: jobs.put(RELEASE))
                    except Exception as e:
                        import traceback; traceback.print_exc()
                        post("system", "error: %s: %s" % (type(e).__name__, e))
                else:
                    jobs.put(req)
                    if busy.is_set(): post("system", "queued behind the answer in progress (%d waiting); commands "
                                           "(/help /setups /review ...) run at once" % jobs.qsize())
                set_state(queued=jobs.qsize())
                last[0] = time.time()
            if not busy.is_set() and jobs.empty() and time.time() - last[0] > IDLE:
                why = "idle %d min" % (IDLE // 60); break
            time.sleep(0.5)
    except SystemExit:
        why = "stopped by systemctl"; raise
    finally:
        eng.stop()
        set_state(status="stopped (%s, card released)" % why, queued=0, card=None)


if __name__ == "__main__":
    if "--serve" in sys.argv: serve()
    elif sys.argv[1:2] == ["--send"]: send(" ".join(sys.argv[3:]), sys.argv[2])
