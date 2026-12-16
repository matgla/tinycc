#!/usr/bin/env python3
"""bugdesk_cloud.py: the queue of cloud review packs (USER 2026-12-06: schedule GLM, MiniMax and Kimi batches from the
bug desk).

    bugdesk_cloud.py add PROVIDER N [--risk low] [--family F] [--max-funcs 30] [--max-lines 900]
    bugdesk_review.py run --list BATCH --to PROVIDER   (a triage batch: its packs in its order, add_items)
    bugdesk_cloud.py list
    bugdesk_cloud.py drop ID|PACK
    bugdesk_cloud.py --runner          (systemd unit bugdesk-cloud; `add` starts it)

PROVIDER is glm or minimax (Kimi retired 2026-12-07).  `add` makes N group packs with scripts/review_pack.py in the shared tree (whose
cards are the current ones), drops a pack whose functions a pack in any sandbox already has, moves each into the
provider's sandbox as grp_<name>, points TASK.md and judge at the new place, copies docs/bugs into the sandbox (the
agents check duplicates there) and queues it.  The runner starts at most `workers` packs per provider through the
sandbox's run1g (which logs to run.log, so the monitor shows the run).  When a provider answers with its plan's usage
limit, the runner stops starting packs for it until the reset time the error names (an hour when it names none) and
queues the pack again, unless its card was written anyway.

A finished pack is NOT in the shared tree yet: the verdicts of the agent are re-judged by Opus, and only then the
card is merged and reports are written.  How, and where: docs/review/cloud.md.
"""
import fcntl, glob, json, os, re, subprocess, sys, time

H = os.path.expanduser("~")
sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import bugdesk_config as CFG
B = CFG.CACHE
TREE = CFG.TREE
QUEUE = B + "/cloud-queue.json"
LOG = B + "/cloud-queue.log"
UNIT = "bugdesk-cloud"
SKEL = "One sentence: what it returns or rewrites."   # the placeholder of an unwritten card section

# box: the sandbox under ~/.cache/tinycc-review; by: the name on the cards and reports; run: argv after ./run1g NAME;
# env: for run1g; workers: packs at once; limit: the error text of the plan's usage limit (stderr or the json stream)
PROVIDERS = {
    "glm": dict(box="glm5b", by="GLM-5.4", run=[], env={"TMO": "5400", "E": "high"}, workers=2,
                limit=r"provider\.quota|Usage limit reached|\"status\":429|code.{0,4}1308",
                tz=8),   # 2026-12-07: z.ai names the reset time in UTC+8 (a 5 h window from 09:21 CET "resets at 21:21")
    "minimax": dict(box="m4c", by="MiniMax-M4", run=[], env={"TMO": "2700"}, workers=3,
                    limit=r"\(2056\)|usage limit|quota|status.?429"),
}
ALIASES = {"m4": "minimax", "mm": "minimax", "g": "glm"}
# USER 2026-12-07: Kimi K3.1 Pro is gone (the plan ran out for good); its sandbox still holds reviewed functions
RETIRED_BOXES = ("kimi31",)


def say(m):
    print(time.strftime("%F %T"), m, flush=True)


class lock:
    def __enter__(self):
        self.f = open(QUEUE + ".lock", "w"); fcntl.flock(self.f, fcntl.LOCK_EX); return self

    def __exit__(self, *a):
        fcntl.flock(self.f, fcntl.LOCK_UN); self.f.close()


def load():
    try: return json.load(open(QUEUE))
    except (OSError, ValueError): return {"items": [], "limited": {}}


def save(q):
    tmp = QUEUE + ".tmp"; json.dump(q, open(tmp, "w"), indent=1); os.replace(tmp, QUEUE)


def provider(name):
    p = ALIASES.get(name.lower(), name.lower())
    if p not in PROVIDERS: raise SystemExit("provider %r: one of %s" % (name, ", ".join(PROVIDERS)))
    return p


def card_state(path):
    """(written sections, all sections) of a card.md"""
    try: t = open(path).read()
    except OSError: return 0, 0
    n = t.count("\n## ") + t.startswith("## ")
    return n - t.count(SKEL), n


def taken():
    """every function some sandbox pack already has: a new pack must not repeat one"""
    s = set()
    boxes = [b["box"] for b in PROVIDERS.values()] + list(RETIRED_BOXES)
    for f in glob.glob(B + "/*/grp_*/functions") + [x for b in boxes for x in glob.glob("%s/%s/*/functions" % (B, b))]:
        s |= set(open(f).read().split("\n"))
    return s - {""}


def add(prov, n, risk="low", family=None, max_funcs=30, max_lines=900):
    p = PROVIDERS[prov]; box = "%s/%s" % (B, p["box"])
    tmp = "%s/.cloud-new-%d" % (B, os.getpid())
    subprocess.run(["rm", "-rf", tmp], check=True)
    cmd = [sys.executable, "scripts/review_pack.py", "group", tmp, "-n", str(max(n * 12, 40)), "--risk", risk,
           "--max-funcs", str(max_funcs), "--max-lines", str(max_lines), "--by", p["by"], "--dump", box + "/dump"]
    if family: cmd += ["--family", family]
    r = subprocess.run(cmd, cwd=TREE, capture_output=True, text=True)
    if r.returncode: raise SystemExit("review_pack.py failed:\n" + r.stderr[-2000:])
    have, new, taken_n, reach_n = taken(), [], 0, 0
    # 2026-12-07: about 3/4 of the low-risk functions are out of the judge's reach, so the pool is 12 per pack asked
    for g in sorted(os.listdir(tmp)) if os.path.isdir(tmp) else []:
        if len(new) == n: break
        fn = set(open("%s/%s/functions" % (tmp, g)).read().split("\n")) - {""}
        dest = "%s/grp_%s" % (box, g)
        if fn & have or os.path.exists(dest): taken_n += 1; continue
        import bugdesk_review as RV   # 2026-12-06: a pack the judge cannot reach (yasc, x86_64, nested) is not sent
        if RV.out_of_reach(("group", "%s/%s" % (tmp, g))): reach_n += 1; continue
        os.rename("%s/%s" % (tmp, g), dest)
        for f in ("TASK.md", "judge"):
            x = dest + "/" + f; t = open(x).read().replace("%s/%s" % (tmp, g), dest); open(x, "w").write(t)
        have |= fn; new.append("grp_" + g)
    subprocess.run(["rm", "-rf", tmp])
    if len(new) < n or taken_n or reach_n:
        print("add: %d of %d packs; skipped %d already in a sandbox, %d out of the judge's reach"
              % (len(new), n, taken_n, reach_n))
    return enqueue(prov, new)


def enqueue(prov, packs):
    box = "%s/%s" % (B, PROVIDERS[prov]["box"])
    subprocess.run(["rsync", "-a", "--delete", TREE + "/docs/bugs/", box + "/bugs/"], check=True)
    with lock():
        q = load(); i = 1 + max([x["id"] for x in q["items"]], default=0)
        for g in packs:
            q["items"].append({"id": i, "provider": prov, "pack": g, "state": "queued", "added": time.strftime("%F %T")})
            i += 1
        save(q)
    if packs: start_runner()
    return packs


def move(key, to):
    """a queued, failed or finished-empty pack goes to another provider (USER 2026-12-07: Kimi failed, GLM is free):
    copied into that sandbox with its name, by-line and dump tool, queued there; the old entry becomes 'moved'"""
    dst = PROVIDERS[to]
    with lock():
        q = load()
        x = next((y for y in q["items"] if (str(y["id"]) == key or y["pack"] == key)
                  and y["state"] in ("queued", "failed", "review")), None)
        if not x: return None
        sp = PROVIDERS[x["provider"]]
        src, dest = "%s/%s/%s" % (B, sp["box"], x["pack"]), "%s/%s/%s" % (B, dst["box"], x["pack"])
        if os.path.exists(dest): raise SystemExit("%s exists already" % dest)
        subprocess.run(["cp", "-r", src, dest], check=True)
        subprocess.run(["rm", "-rf", "--", dest + "/out"]); os.makedirs(dest + "/out")
        for f in os.listdir(dest):
            y = "%s/%s" % (dest, f)
            if os.path.isfile(y) and f.endswith((".md", "judge")):
                t = open(y).read().replace(src, dest).replace("%s/%s/dump" % (B, sp["box"]), "%s/%s/dump" % (B, dst["box"]))
                open(y, "w").write(t.replace(sp["by"], dst["by"]))
        x["state"] = "moved"; x["moved_to"] = to; save(q)
    enqueue(to, [x["pack"]])
    return x


def add_items(prov, items):
    """the packs of a triage batch, in its order: ('group', packdir) is copied into the sandbox with the provider's
    name and dump tool filled in; ('func', path, func) becomes a review_pack.py func pack there"""
    p = PROVIDERS[prov]; box = "%s/%s" % (B, p["box"]); have, new = taken(), []
    for it in items:
        if it[0] == "group":
            src = os.path.abspath(it[1]); name = "grp_" + os.path.basename(src); dest = "%s/%s" % (box, name)
            fn = set(open(src + "/functions").read().split("\n")) - {""}
            if os.path.exists(dest) or fn & have: continue
            subprocess.run(["cp", "-r", src, dest], check=True)
            for f in os.listdir(dest):
                x = "%s/%s" % (dest, f)
                if os.path.isfile(x) and f.endswith((".md", "judge")):
                    t = open(x).read().replace(src, dest).replace("@@BY@@", p["by"]).replace("@@DUMP@@", box + "/dump")
                    open(x, "w").write(t)
        else:
            tmp = "%s/.cloud-func-%d" % (B, os.getpid()); subprocess.run(["rm", "-rf", tmp], check=True)
            os.makedirs(tmp); lst = tmp + ".list"; open(lst, "w").write("%s %s\n" % (it[1], it[2]))
            subprocess.run([sys.executable, "scripts/review_pack.py", "func", tmp, "--list", lst, "--by", p["by"],
                            "--dump", box + "/dump"], cwd=TREE, capture_output=True, text=True)
            os.unlink(lst); made = os.listdir(tmp)
            if not made: subprocess.run(["rm", "-rf", tmp]); continue
            name = made[0]; dest = "%s/%s" % (box, name); fn = {"%s %s" % (it[1], it[2])}
            if os.path.exists(dest): subprocess.run(["rm", "-rf", tmp]); continue
            os.rename("%s/%s" % (tmp, name), dest); subprocess.run(["rm", "-rf", tmp])
            for f in ("TASK.md", "judge"):
                x = "%s/%s" % (dest, f)
                if os.path.exists(x): t = open(x).read().replace("%s/%s" % (tmp, name), dest); open(x, "w").write(t)
            if not os.path.exists(dest + "/functions"): open(dest + "/functions", "w").write("%s %s\n" % (it[1], it[2]))
        have |= fn; new.append(name)
    return enqueue(prov, new)


def start_runner():
    if subprocess.run(["systemctl", "--user", "is-active", "-q", UNIT]).returncode == 0: return
    subprocess.run(["systemctl", "--user", "reset-failed", UNIT], capture_output=True)
    subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + UNIT,
                    "-p", "StandardOutput=append:" + LOG, "-p", "StandardError=inherit",
                    sys.executable, os.path.abspath(__file__), "--runner"], check=True)


def drop(key):
    with lock():
        q = load()
        for x in q["items"]:
            if x["state"] == "queued" and (str(x["id"]) == key or x["pack"] == key):
                x["state"] = "dropped"; save(q); return x
    return None


def limit_until(prov, pack):
    """the reset time of a usage-limit error in the run's output, 0 if the run did not hit the limit"""
    box = "%s/%s" % (B, PROVIDERS[prov]["box"]); txt = ""
    for f in (pack + ".err", pack + ".jsonl"):
        try:
            with open("%s/%s" % (box, f), errors="replace") as h:
                h.seek(max(0, os.path.getsize(h.name) - 200000)); txt += h.read()
        except OSError: pass
    if not re.search(PROVIDERS[prov]["limit"], txt, re.I): return 0
    m = re.search(r"reset at (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)", txt)
    if m:
        import calendar
        t = time.strptime(m[1], "%Y-%m-%d %H:%M:%S")
        tz = PROVIDERS[prov].get("tz")
        return (calendar.timegm(t) - tz * 3600 if tz is not None else time.mktime(t)) + 60
    return time.time() + 3600


def runner():
    """start queued packs, at most `workers` per provider, none for a provider until its limit resets"""
    procs = {}   # id -> Popen
    while True:
        with lock():
            q = load(); now = time.time()
            for i, pr in list(procs.items()):
                if pr.poll() is None: continue
                del procs[i]
                x = next(y for y in q["items"] if y["id"] == i)
                w, n = card_state("%s/%s/%s/card.md" % (B, PROVIDERS[x["provider"]]["box"], x["pack"]))
                lim = limit_until(x["provider"], x["pack"])
                x.update(ended=time.strftime("%F %T"), rc=pr.returncode, card="%d/%d" % (w, n))
                if lim and w < n:
                    q["limited"][x["provider"]] = lim
                    x["state"] = "queued"; x["requeued"] = x.get("requeued", 0) + 1
                    say("%s %s: usage limit, queued again; %s waits until %s" % (x["provider"], x["pack"], x["provider"],
                        time.strftime("%F %T", time.localtime(lim))))
                else:
                    x["state"] = "review" if w else "failed"
                    say("%s %s ended rc=%d, card %d/%d -> %s" % (x["provider"], x["pack"], pr.returncode, w, n, x["state"]))
            for prov, p in PROVIDERS.items():
                if q["limited"].get(prov, 0) > now: continue
                q["limited"].pop(prov, None)
                running = sum(1 for y in q["items"] if y["provider"] == prov and y["state"] == "running")
                for x in [y for y in q["items"] if y["provider"] == prov and y["state"] == "queued"][:max(0, p["workers"] - running)]:
                    box = "%s/%s" % (B, p["box"])
                    procs[x["id"]] = subprocess.Popen(["./run1g", x["pack"]] + p["run"], cwd=box,
                                                      env=dict(os.environ, **p["env"]), stdout=subprocess.DEVNULL,
                                                      stderr=subprocess.DEVNULL)
                    x.update(state="running", started=time.strftime("%F %T"))
                    say("%s %s started" % (prov, x["pack"]))
            # a run whose runner died (a restart) is not ours any more: queue it again
            for x in q["items"]:
                if x["state"] == "running" and x["id"] not in procs:
                    x["state"] = "queued"; say("%s %s: lost its runner, queued again" % (x["provider"], x["pack"]))
            save(q)
            left = [y for y in q["items"] if y["state"] in ("queued", "running")]
        if not left:
            say("queue empty: the runner ends"); return 0
        time.sleep(30)


def rows():
    """lines for the bug desk monitor: what is queued, running, waiting for a limit, and waiting for Opus review"""
    q = load(); now = time.time(); out = []
    for prov in PROVIDERS:
        its = [x for x in q["items"] if x["provider"] == prov]
        c = {s: sum(1 for x in its if x["state"] == s) for s in ("queued", "running", "review", "failed")}
        if not any(c.values()): continue
        lim = q["limited"].get(prov, 0)
        out.append("%-8s queued %d  running %d  for review %d  failed %d%s" % (prov, c["queued"], c["running"], c["review"],
                   c["failed"], "   limit until " + time.strftime("%H:%M", time.localtime(lim)) if lim > now else ""))
    return out


def main(a):
    if not a or a[0] in ("-h", "--help"): print(__doc__); return 0
    if a[0] == "--runner": return runner()
    if a[0] == "add":
        import argparse
        ap = argparse.ArgumentParser(prog="bugdesk_cloud.py add")
        ap.add_argument("provider"); ap.add_argument("n", type=int); ap.add_argument("--risk", default="low")
        ap.add_argument("--family"); ap.add_argument("--max-funcs", type=int, default=30)
        ap.add_argument("--max-lines", type=int, default=900)
        o = ap.parse_args(a[1:]); p = provider(o.provider)
        new = add(p, o.n, o.risk, o.family, o.max_funcs, o.max_lines)
        print("queued for %s: %s" % (p, " ".join(new) or "nothing (no pack without overlap)")); return 0
    if a[0] == "list":
        q = load()
        for x in q["items"]:
            if x["state"] == "dropped": continue
            print("%3d %-8s %-9s %-50s %s" % (x["id"], x["provider"], x["state"], x["pack"],
                  " ".join("%s=%s" % (k, x[k]) for k in ("started", "ended", "rc", "card", "requeued") if k in x)))
        for p, t in q["limited"].items():
            print("%s: usage limit until %s" % (p, time.strftime("%F %T", time.localtime(t))))
        return 0
    if a[0] == "move":   # move PACK|ID PROVIDER
        x = move(a[1], provider(a[2])); print("moved %s to %s" % (x["pack"], a[2]) if x else "no such pack " + a[1]); return 0
    if a[0] == "unlimit":   # unlimit PROVIDER: the plan is free again, start its packs now
        with lock():
            q = load(); q.get("limited", {}).pop(provider(a[1]), None); save(q)
        print("%s: no limit" % a[1]); return 0
    if a[0] == "drop":
        x = drop(a[1]); print("dropped %s" % x["pack"] if x else "no queued pack " + a[1]); return 0
    raise SystemExit(__doc__)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
