#!/usr/bin/env python3
"""bugdesk_opencode.py: the interactive opencode of the desk (USER 2026-12-21), behind bugdesk.py's opencode tab (F7).

One model of the config is held on the card by the unit bugdesk-oc (`bugdesk_engine.py hold`, the desk's own Engine), and
the real opencode runs in the desk's terminal on it: the user's own opencode config, plugins and sessions, plus one
provider "ai" with that model.  A manual analysis is a session that starts with one of the TASKS prompts.

In the shared tree opencode asks before every edit and command; a new worktree (branch ai/<time>) lets it work freely."""
import base64, json, os, re, secrets, signal, socket, subprocess, sys, threading, time, urllib.parse, urllib.request

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import bugdesk_config as CFG
import bugdesk_engine as host
import bugdesk_ai as AI

UNIT = AI.OC_UNIT
IDLE = 900   # seconds without an open opencode until the card is given back
LAST = AI.CHAT + "/opencode.json"   # the last choice

_REPORTS = "the bug report(s) {REPORTS} of this TinyCC (armv8m-tcc) tree"
TASKS = (
    ("free", "free session (no prompt)", ""),
    ("analyse", "analyse the marked reports: root cause and plan",
     "Analyse " + _REPORTS + ". Reproduce each one first, find the root cause in source/ (name the file, the function "
     "and the wrong step, with the IR dump that shows it), list the sibling shapes that fail the same way, and end with "
     "a numbered plan of the fix and its tests. Do not change any file."),
    ("verify", "check whether the marked reports still hold",
     "Check whether " + _REPORTS + " still holds. Run EVERY reproducer, variant and table row at -O0, -O1, -O2 and -Os "
     "with the compiler built from this tree, and look whether the cause the report names is still in the code. For each "
     "claim say: still wrong, fixed (by which commit), or not reproducible. Do not change any file."),
    ("fix", "fix the marked reports (new worktree)",
     "Fix " + _REPORTS + ". Follow AGENTS.md and the tinycc-bug-fix skill: the regression test first, see it fail, fix "
     "the root cause, delete the report and its README line, commit on this branch. Never push."),
    ("review", "review the last commits",
     "Review the last commits of this tree (`git log -5 --stat`, then each diff) for correctness bugs: wrong code, missed "
     "sibling shapes, lost optimisations, tests that do not fail without the fix. Confirm a suspicion with a program "
     "before you report it. Do not change any file."),
)
S = {"busy": "", "error": "", "used": time.time(), "mine": False, "ready": ""}   # `ready`: the model, on a remote host


def last():
    try: return json.load(open(LAST))
    except (OSError, ValueError): return {}


def remember(**kw):
    os.makedirs(AI.CHAT, exist_ok=True)
    tmp = LAST + ".tmp"; json.dump(dict(last(), **kw), open(tmp, "w"), indent=1); os.replace(tmp, LAST)


def status(active):
    """(state, model): "off" | "loading" | "ready", and the text to show; `active`: is the unit active"""
    m = last().get("loaded") or ""
    if S["busy"]: return "loading", m, S["busy"]
    if host.remote():
        return ("ready", S["ready"], "ready") if S["ready"] else ("off", "", S["error"])
    try: t = open(host._state_file(UNIT)).read().strip()
    except OSError: t = ""
    if not active: return "off", "", S["error"] or ("stopped: " + t if t and t not in ("ready", "starting", "released") else "")
    return ("ready" if t == "ready" else "loading"), m, t


def _bg(what, text, wake):
    S["busy"], S["error"] = text, ""
    def run():
        try: what()
        except Exception as e: S["error"] = "%s: %s" % (type(e).__name__, e)
        finally: S["used"] = time.time(); wake(); S["busy"] = ""
    threading.Thread(target=run, daemon=True).start()


def load(name, wake=lambda: None):
    remember(loaded=name); S.update(used=time.time(), mine=True, ready="")
    def work():
        if host.remote():
            host.start(["model", name], unit=UNIT, say=lambda x: S.update(busy=x)); S["ready"] = name
        else:
            host.host_main("up", [UNIT, "model", name])
    _bg(work, "starting " + name, wake)


def unload(wake=lambda: None):
    def work():
        S["ready"] = ""
        if host.remote(): host.stop(UNIT)
        else:
            subprocess.run(["systemctl", "--user", "stop", UNIT], capture_output=True, timeout=180)
            host._say_state(UNIT, "released")
    S["mine"] = False
    _bg(work, "unloading", wake)


def leave():
    """the desk is closed: the model this window loaded gives the card back"""
    if not S["mine"]: return
    if host.remote(): host.stop(UNIT)
    else: subprocess.run(["systemctl", "--user", "stop", "--no-block", UNIT], capture_output=True)


def worktrees():
    """[(label, path or "")]: the shared tree, a new worktree, the ai worktrees that exist"""
    _, by_path = AI._worktrees(AI.TREE)
    ai = sorted((p for p in by_path if os.path.basename(p).startswith("tinycc-ai-")), reverse=True)
    return [("shared tree (asks before edits and commands)", AI.TREE), ("new worktree (branch ai/<time>)", "")] + \
           [("%s (%s)" % (os.path.basename(p), by_path[p] or "detached"), p) for p in ai]


def new_worktree():
    ts = time.strftime("%Y%m%d-%H%M%S"); br, wt = "ai/" + ts, CFG.WORKTREES + "/tinycc-ai-" + ts
    r = AI._git(AI.TREE, "worktree", "add", "-q", "-b", br, wt, "HEAD")
    if r.returncode: raise RuntimeError("git worktree add: " + r.stderr.strip())
    AI._prep_worktree(wt)
    return wt, br, AI._git(wt, "rev-parse", "HEAD").stdout.strip()


def close_worktree(wt, br, base):
    """after opencode: a worktree nothing was done in goes away, one with work stays (its session can be continued)"""
    n = AI._git(wt, "rev-list", "--count", base + "..HEAD").stdout.strip()
    st = AI._git(wt, "status", "--porcelain", "--ignore-submodules=dirty")
    dirty = [l for l in st.stdout.splitlines() if not (l[:2] == "??" and os.path.islink(os.path.join(wt, l[3:])))]   # _prep_worktree's links
    if n == "0" and st.returncode == 0 and not dirty:
        r = AI._git(AI.TREE, "worktree", "remove", "--force", wt)
        if r.returncode == 0:
            AI._git(AI.TREE, "branch", "-d", br); return "nothing changed: worktree removed"
    return "kept %s: %s commit(s)%s; /deliver %s in the AI chat lands it" % (
        wt, n, ", uncommitted changes" if dirty else "", br)


class Server:
    """A private opencode server for one window.  It starts with an empty model list, and an opencode started with
    --prompt alone then took its own default model, a cloud one (2026-12-21): so the server first has to list our model,
    the session is made with that model named, and only then the window opens on it."""
    def __init__(self, name, cwd, shared):
        self.name, self.cwd = name, os.path.realpath(cwd)
        m = AI.MODELS[name]
        url = "http://127.0.0.1:%d/v1" % (CFG.PORT_STRATA if m["engine"] == "strata" else CFG.PORT_LLAMA)
        self.mid, prov = AI.opencode_provider(name, url)
        # only this provider: nothing of the tree may go to one of the user's cloud providers
        cfg = {"model": "ai/" + self.mid, "small_model": "ai/" + self.mid, "enabled_providers": ["ai"], "providers": prov}
        if shared: cfg["permission"] = {"edit": "ask", "bash": "ask"}
        self.password = secrets.token_urlsafe(24)
        env = {k: v for k, v in os.environ.items() if not re.search(r"^HF_TOKEN$|_API_KEY$", k)}
        self.env = dict(env, OPENCODE_CONFIG_CONTENT=json.dumps(cfg), OPENCODE_DISABLE_AUTOUPDATE="1",
                        OPENCODE_DISABLE_FREE_MODELS="1", OPENCODE_SERVER_PASSWORD=self.password)

    def __enter__(self):
        with socket.socket() as k: k.bind(("127.0.0.1", 0)); port = k.getsockname()[1]
        self.url = "http://127.0.0.1:%d" % port
        self.log = AI.CHAT + "/opencode-server.log"
        os.makedirs(AI.CHAT, exist_ok=True)
        with open(self.log, "w") as f:
            self.p = subprocess.Popen([AI.OPENCODE, "serve", "--hostname", "127.0.0.1", "--port", str(port)], cwd=self.cwd,
                                      env=self.env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            t0 = time.time()
            while True:
                try:
                    if any(m["providerID"] == "ai" and m["id"] == self.mid for m in self.api("GET", "/api/model")["data"]): break
                except (OSError, KeyError, ValueError): pass
                if self.p.poll() is not None or time.time() - t0 > 60:
                    raise RuntimeError("the opencode server does not offer the model, see " + self.log)
                time.sleep(0.2)
        except BaseException:
            self.__exit__(); raise
        return self

    def __exit__(self, *a):
        try: os.killpg(self.p.pid, signal.SIGTERM)
        except ProcessLookupError: pass
        try: self.p.wait(15)
        except subprocess.TimeoutExpired: os.killpg(self.p.pid, signal.SIGKILL); self.p.wait()

    def api(self, method, path, body=None):
        r = urllib.request.Request(self.url + path, method=method, data=None if body is None else json.dumps(body).encode(), headers={
            "Content-Type": "application/json",
            "Authorization": "Basic " + base64.b64encode(("opencode:" + self.password).encode()).decode()})
        with urllib.request.urlopen(r, timeout=30) as x: t = x.read()
        return json.loads(t) if t.strip() else {}

    def session(self, prompt, cont):
        """the id of a new session (or the tree's last one) on our model, with the prompt sent"""
        ref, sid = {"providerID": "ai", "id": self.mid}, None
        if cont:
            q = urllib.parse.urlencode({"directory": self.cwd, "limit": 50})
            old = [x for x in self.api("GET", "/api/session?" + q)["data"]
                   if x["location"]["directory"] == self.cwd and not x.get("parentID")]
            if not old: raise RuntimeError("no session to continue in " + self.cwd)
            sid = max(old, key=lambda x: x["time"]["updated"])["id"]
            self.api("POST", "/api/session/%s/model" % sid, {"model": ref})
        else:
            sid = self.api("POST", "/api/session", {"model": ref, "location": {"directory": self.cwd}})["data"]["id"]
        if prompt: self.api("POST", "/api/session/%s/prompt" % sid, {"text": prompt})
        return sid

    def window(self, sid):
        return subprocess.run([AI.OPENCODE, "--server", self.url, "--session", sid], cwd=self.cwd, env=self.env).returncode


def prompt_for(task, reports):
    text = next(t for k, _, t in TASKS if k == task)
    if "{REPORTS}" in text and not reports:
        raise ValueError("no report marked: mark them in F2 bugfix (space), then come back")
    return text.replace("{REPORTS}", ", ".join("docs/bugs/%s.md" % r for r in reports))
