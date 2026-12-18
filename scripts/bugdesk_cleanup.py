#!/usr/bin/env python3
"""Delete the tree copies of finished bench batches.  bugdesk_cleanup.py [--apply]: without --apply it only lists.

A batch is closed when batch.py delivered it or found nothing to deliver.  A batch that runs, stopped or needs a look
keeps everything, and so do its tasks.  Reports, logs, grades and the agents' commits (saved as agent.patch) stay.
The merged tree of the newest delivered batch stays too: `batch.py go` copies the next base from it."""
import glob, json, os, re, shutil, subprocess, sys

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import bugdesk_config as CFG


def _read(p):
    try:
        with open(p) as f: return f.read()
    except OSError: return ""


def _json(p):
    try: return json.loads(_read(p))
    except ValueError: return {}


def landed(b):
    d = _read(b + "/DELIVERED")
    return bool(d) and (os.path.exists(b + "/ACCEPTED") or d.startswith("deliver/"))


def closed(b, running):
    """running: the command lines of this machine's processes"""
    name = os.path.basename(b)
    if any(re.search(r"\bbatch\.py .*\b%s\b" % re.escape(name), c) for c in running): return False
    if os.path.exists(b + "/OUTCOME"): return _json(b + "/OUTCOME").get("ok", False) is not False
    return landed(b)


def plan(bw, running=()):
    """(tree directories to delete, work trees whose commits are saved first)"""
    batches = sorted(glob.glob(bw + "/batches/*/batch.json"))
    batches = [os.path.dirname(p) for p in batches]
    done = [b for b in batches if closed(b, running)]
    keep, busy = set(), set()
    nums = [(int(m[1]), b) for b in batches if (m := re.search(r"/q(\d+)$", b)) and landed(b)]
    if nums: keep.add(os.path.realpath(max(nums)[1] + "/merged/template"))
    for b in batches:
        if b in done: continue
        j = _json(b + "/batch.json")
        busy.update(t.split("@")[0] for t in j.get("tasks", []))
        if j.get("from"): keep.add(os.path.realpath(j["from"]))
    dirs, works = [], []
    for b in done:
        name = os.path.basename(b)
        dirs += [b + "/" + d for d in ("base/template", "base/asan", "merged/template", "judge-tree", "judge-asan", "check-run",
                                       "check-tmp", "check-asan")]
        dirs += glob.glob(b + "/fallback*/*/work")
        for t in {t.split("@")[0] for t in _json(b + "/batch.json").get("tasks", [])} - busy:
            if not re.fullmatch(r"\w[\w.-]*", t): continue
            dirs.append("%s/%s/template" % (bw, t))
            for run in glob.glob("%s/%s/runs/%s" % (bw, t, name)) + glob.glob("%s/%s/runs/%s-*" % (bw, t, name)):
                dirs += [run + "/" + d for d in ("work", "asan", "tmp", "grade/tree")]
                works.append(run + "/work")
    root = os.path.realpath(bw) + os.sep
    out = []
    for d in sorted(set(dirs)):
        real = os.path.realpath(d)
        if os.path.isdir(d) and not os.path.islink(d) and real.startswith(root) and real not in keep:
            out.append(d)
    return out, [w for w in works if w in out]


def save_patch(work):
    """the agent's commits and uncommitted edits against the imported tree -> runs/TAG/agent.patch"""
    def git(*a): return subprocess.run(["git", "-C", work, *a], capture_output=True)
    if not os.path.isdir(work + "/.git"): return True
    log = git("log", "--first-parent", "--format=%H %s")
    first = next((l.split()[0] for l in log.stdout.decode(errors="replace").splitlines()
                  if l.split(" ", 1)[1] == "TinyCC tree"), None)
    if log.returncode or not first: return False
    diff = git("diff", "--binary", "--ignore-submodules", first)
    if diff.returncode: return False
    with open(os.path.dirname(work) + "/agent.patch", "wb") as f:
        f.write(git("log", "--format=# %h %s", first + "..HEAD").stdout + diff.stdout)
    return True


def clean(apply=False, say=print):
    ps = subprocess.run(["ps", "-eo", "args="], capture_output=True, text=True).stdout.splitlines()
    dirs, works = plan(CFG.BENCH_WORK, ps)
    if apply:
        for w in works:
            if not save_patch(w):
                say("cleanup: %s kept, its changes could not be saved" % w)
                dirs.remove(w)
        for d in dirs:
            shutil.rmtree(d, ignore_errors=True)
    say("cleanup: %s %d tree copies" % ("removed" if apply else "would remove", len(dirs)))
    return dirs


if __name__ == "__main__":
    for d in clean("--apply" in sys.argv): print("  " + d)
