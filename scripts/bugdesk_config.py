"""Settings of the bug desk and the review scripts: ~/.config/bugdesk/config.toml (BUGDESK_CONFIG names another file).

Nothing of one machine is written in the code: paths of the engines, the models, the cards and the ports come from
the file (scripts/bugdesk.example.toml).  Without a file the tree is the one these scripts are in, the data is under
~/.cache/tinycc-review and ~/bench-work/tinycc-agent, and there is no local model.
TCC_REVIEW_ROOT and TCC_REVIEW_DIR still override the tree and the review data."""
import os, sys, tomllib

FILE = os.path.expanduser(os.environ.get("BUGDESK_CONFIG")
                          or os.path.join(os.environ.get("XDG_CONFIG_HOME") or "~/.config", "bugdesk/config.toml"))


def _read():
    try:
        with open(FILE, "rb") as f:
            return tomllib.load(f)
    except FileNotFoundError:
        if os.environ.get("BUGDESK_CONFIG"):
            sys.exit("bugdesk: BUGDESK_CONFIG=%s does not exist" % FILE)
        return {}
    except (OSError, tomllib.TOMLDecodeError) as e:
        sys.exit("bugdesk: %s: %s" % (FILE, e))


DATA = _read()


def get(section, key, default=None):
    return DATA.get(section, {}).get(key, default)


def path(key, default=""):
    """[paths] KEY with ~ and $VARS expanded"""
    return os.path.expandvars(os.path.expanduser(get("paths", key, default)))


TREE = os.environ.get("TCC_REVIEW_ROOT") or path("tree", os.path.dirname(os.path.dirname(os.path.realpath(__file__))))
CACHE = os.path.expanduser(os.environ.get("TCC_REVIEW_DIR") or path("cache", "~/.cache/tinycc-review"))
BENCH_WORK = path("bench_work", "~/bench-work/tinycc-agent")
BENCH = path("bench")                                    # llm_runner/bench/tinycc_agent (batch.py)
LLMUTILS = path("llmutils")                              # the card claim of a shared GPU
LLAMA_SERVER = path("llama_server", "llama-server")
OPENCODE = path("opencode", "opencode")
MODELS_DIR = path("models_dir")
WORKTREES = path("worktrees", os.path.expanduser("~/repos"))   # where implement / deliver / selfdev put theirs

PORT_STRATA = get("ports", "strata", 8096)
PORT_STRATA_B50 = get("ports", "strata_b50", 8097)
PORT_LLAMA = get("ports", "llama", 8199)
PORT_ROUTER = get("ports", "router", 8080)


def models():
    """[models.NAME]: path and config are expanded, $MODELS_DIR is paths.models_dir; args_prefix names an [args] list"""
    out = {}
    for name, m in DATA.get("models", {}).items():
        m = dict(m)
        for k in ("path", "config"):
            if k in m:
                m[k] = os.path.expanduser(m[k].replace("$MODELS_DIR", MODELS_DIR))
        if m.get("engine") == "llama":
            m["args"] = [a for n in m.pop("args_prefix", []) for a in DATA.get("args", {})[n]] + m.get("args", [])
        out[name] = m
    return out


def default_models():
    """the plan and implement models of a new chat"""
    first = next(iter(DATA.get("models", {})), "")
    return {k: get("chat", k, first) for k in ("plan", "implement")}


def role(name):
    """[roles] NAME: the model that does that job (fallback, deliver, selfdev, verify, dedup)"""
    return get("roles", name, default_models()["implement"])


def gpus():
    """[[gpu]]: key, label, pci ("VVVV:DDDD"), port"""
    return DATA.get("gpu", [])


def strata_configs():
    """[strata] configs: the engine configs the monitor looks for, the first existing one wins"""
    return [os.path.expanduser(p) for p in get("strata", "configs", [])]


def require():
    """the desk itself needs the machine's settings; say so instead of failing somewhere inside"""
    missing = [n for n, v in (("paths.bench", BENCH), ("[models]", DATA.get("models"))) if not v]
    if missing:
        sys.exit("bugdesk: %s not set in %s; start from scripts/bugdesk.example.toml" % (", ".join(missing), FILE))
