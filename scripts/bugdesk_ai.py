#!/usr/bin/env python3
"""bugdesk_ai.py: the bug fixer's AI chat (USER 2026-12-06), behind bugdesk.py's chat mode (key c).

Two modes, each with its own model (USER: different models in different modes):
  plan       talk, analyse, plan.  A path, a docs/bugs slug or a loop name (next35-l2/gdcse) in a message attaches that
             file / that loop's report, evidence and analysis.  Commands:
               /report LOOP...    stage 3: a docs/bugs report for a loop with hits (bugdesk_reports.report)
               /gaps LOOP...      what the tools lacked for those reports, as top-priority tooling reports
               /loops             the loops with hits of the last week, and which have a report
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
    "flash-next": dict(engine="strata", label="Qwen3.8-Flash-Next (Strata)", ctx=262144,
                       body={"temperature": 0.6, "top_p": 0.95, "top_k": 20}),
    "qwen4-35b": dict(engine="llama", label="Qwen4-35B-A3B IQ4_XS",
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
DEFAULT = {"plan": "flash-next", "implement": "qwen4-35b"}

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


class Engine:
    """one model on the card at a time: Flash-Next through judge_llm.FlashNext (Strata :8096), the others as a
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
            sys.path.insert(0, BENCH); import judge_llm
            # USER 2026-12-08: FlashNext waits for RAM/llama-bench before Strata starts; say why (once per change)
            seen = [None]
            def wait_note(x):
                k = re.sub(r"\d+ GB free", "", x)
                if k != seen[0]: seen[0] = k; self.status(x.replace("judge: ", ""))
            self.ctx = judge_llm.FlashNext(wait_note); self.ctx.__enter__()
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
        body = {"model": "judge" if m["engine"] == "strata" else self.name, "messages": msgs, "max_tokens": 32000,
                "stream": True}
        body.update(m["body"])
        eff = getattr(self, "effort", None)   # USER 2026-12-07: the verification thinks at low effort
        if eff:
            if m["engine"] == "strata": body["reasoning_effort"] = eff
            else: body["chat_template_kwargs"] = dict(body.get("chat_template_kwargs") or {}, reasoning_effort=eff)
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


def implement(eng, st, note):
    plan = last_plan(st)
    if not plan and not note.strip():
        post("system", "Nothing to implement: write a plan in plan mode first (or say what to do)."); return
    name = st["models"]["implement"]; m = MODELS[name]
    eng.use(name)
    ts = time.strftime("%Y%m%d-%H%M%S"); br = "ai/" + ts; wt = H + "/repos/tinycc-ai-" + ts
    r = subprocess.run(["git", "-C", TREE, "worktree", "add", "-q", "-b", br, wt, "HEAD"], capture_output=True, text=True)
    if r.returncode: post("system", "git worktree add failed: " + r.stderr.strip()); return
    base = subprocess.run(["git", "-C", wt, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    run = _p("runs/" + ts); os.makedirs(run + "/xdg/opencode", exist_ok=True)
    rules = BENCH + "/xdg/opencode/AGENTS.md"
    if os.path.exists(rules): shutil.copy(rules, run + "/xdg/opencode/AGENTS.md")
    cfg = {"$schema": "https://opencode.ai/config.json", "small_model": "ai/" + name,
           "providers": {"ai": {"name": "bug fixer AI", "package": "aisdk:@ai-sdk/openai-compatible",
                                "settings": {"baseURL": eng.url(), "apiKey": "local"},
                                "models": {name: {"name": m["label"], "compatibility": {"reasoningField": "reasoning_content"},
                                                  "capabilities": {"tools": True, "input": ["text"], "output": ["text"],
                                                                   "reasoning": {"supported": True}},
                                                  "limit": {"context": m["ctx"], "input": m["ctx"] - 32768, "output": 32768},
                                                  "body": {k: v for k, v in m["body"].items()}}}}}}
    json.dump(cfg, open(run + "/xdg/opencode/opencode.jsonc", "w"), indent=1)
    prompt = IMPL_PROMPT.replace("{WT}", wt).replace("{BR}", br).replace("{PLAN}", plan or "(none: see the note)").replace("{NOTE}", note or "-")
    open(run + "/prompt.md", "w").write(prompt)
    env = dict(os.environ, XDG_CONFIG_HOME=run + "/xdg", XDG_DATA_HOME=run + "/data", XDG_STATE_HOME=run + "/state",
               OPENCODE_DISABLE_AUTOUPDATE="1")
    post("system", "implement: %s in %s (branch %s), log %s" % (m["label"], wt, br, run + "/events.jsonl"), links=[run + "/prompt.md"])
    set_state(status="implementing with %s in %s" % (name, wt))
    sf = open(_p("stream.txt"), "a", buffering=1); sf.write("\x01H%s %s implement %s\n" % (time.strftime("%T"), name, br))
    last_text, t0 = "", time.time()
    with open(run + "/events.jsonl", "w") as ev:
        p = subprocess.Popen([OPENCODE, "run", "--standalone", "--auto", "--format", "json", "--model", "ai/" + name,
                              "--title", br, prompt], cwd=wt, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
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
    log = subprocess.run(["git", "-C", wt, "log", "--oneline", base + "..HEAD"], capture_output=True, text=True).stdout.strip()
    stat = subprocess.run(["git", "-C", wt, "diff", "--stat", base], capture_output=True, text=True).stdout.strip()
    post("assistant", "**implement done** (%s, %.0f min, exit %d)\n\nworktree `%s`, branch `%s`\n\ncommits:\n```\n%s\n```\nchanges since the base:\n```\n%s\n```\n\n%s"
         % (m["label"], (time.time() - t0) / 60, p.returncode, wt, br, log or "(none)", stat or "(none)", last_text[-3000:]),
         mode="implement", model=name)


HELP = """modes: plan (talk, analyse, plan) and implement (an opencode agent carries out the last plan in a new worktree)
/report LOOP...  docs/bugs report for a loop with hits (e.g. /report next35-l2/rcmp2)
/gaps LOOP...    tooling gaps of those reports, as top-priority tooling reports
/loops           loops with hits, and which have a report
/setups          the review setups: how each works, what it found
/triage [--family F | --path PREFIX] [--risk high,mid] [-n 20] [--groups 10]
                 Qwen3.5-9B scores the candidate functions; the batch triage/<time>.list holds, most promising first,
                 the top N high/mid functions (one pack each) and N group packs of small low-risk functions
/review [TARGET] [--list BATCH] [-n N | --all]
                 the NEXT pack of the batch (the first not done yet), end to end; -n N or --all for more. With no
                 FILE:FUNC and no --list it takes the newest triage batch. When the packs are done, Flash-Next
                 verifies the set, files cards and reports, commits on deliver/readonly (docs/review/local/<time>.md)
                 and leaves a notice under the tabs (red: something incomplete or rejected); --no-commit skips it.
                 TARGET: a local setup (default next35: Flash-Next analyst -> Qwen4-35B coder, one revision loop; a
                 loop with hits gets the duplicate check, then a report or a second-way section; triage/<time>.done.md
                 sums it up) or glm | minimax (the packs go to that sandbox's cloud queue, unit bugdesk-cloud)
/review FILE:FUNC... [SETUP] [--with FILE]
                 one function; --with adds a file to the pack (the code that writes what the function reads)
/continue        start the last /review or /triage again when it was interrupted (a stop, a crash, a reboot): the
                 packs done stay done, a pack under way goes on from its loop logs; --fresh is dropped
/reviews         what the review unit is doing (the end of its log)
/models          the models; /model plan NAME, /model impl NAME
/clear           start the talk again (the history stays in history.jsonl)
A path, a docs/bugs slug or a loop name in a message attaches it."""


INSTANT = {"help", "models", "model", "clear", "loops", "setups", "reviews", "review", "triage", "continue"}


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
            # USER 2026-12-07: Qwen4-35B writes reports (and checks duplicates); Flash-Next analyses (/gaps)
            eng.use("qwen4-35b" if cmd == "report" else st["models"]["plan"])
            ask = lambda p, label: eng.chat([{"role": "user", "content": p}], label)
            say = lambda x: (set_state(status=x), None)
            if cmd == "report":
                for a in args:
                    set_state(status="report " + a)
                    path, msg = br.report(a, ask, say)
                    post("assistant", "%s: %s%s" % (a, msg, "\n\n" + open(path).read() if path else ""), mode="plan",
                         model=eng.name, links=[path] if path else [])
            else:
                path, msg = br.gaps(args, ask, say)
                post("assistant", "%s%s" % (msg, "\n\n" + open(path).read() if path else ""), mode="plan", model=eng.name,
                     links=[path] if path else [])
            return
        post("system", "unknown command /%s\n%s" % (cmd, HELP)); return
    if mode == "implement":
        implement(eng, st, text); return
    eng.use(st["models"]["plan"])
    msgs, full, att = plan_msgs(st, text)
    if att: post("system", "attached: " + ", ".join(att), links=att)
    set_state(status="thinking (%s)" % eng.name)
    ans = eng.chat(msgs, "plan")
    post("assistant", ans, mode="plan", model=eng.name, links=links_in(ans))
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
                if t.startswith("/") and t[1:].split()[:1] and t[1:].split()[0] in INSTANT:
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
