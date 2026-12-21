#!/usr/bin/env python3
"""The engines on another machine ([llm] host of the config): the desk, the builds and the tests stay here.

This machine reaches the engine APIs through an ssh tunnel, so every URL stays 127.0.0.1.  On the host one user unit
per engine runs `bugdesk_engine.py hold`, which uses the desk's own Engine / judge code: the card claim and its pid are
the host's.  Stopping the unit releases the card; it also stops by itself after [llm] hold_hours.

Run on the host, over ssh, by the functions here: up UNIT ARGS..., state UNIT, down UNIT, units, busy, gpu, servers."""
import json, os, shlex, signal, subprocess, sys, time

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import bugdesk_config as CFG

HOST = CFG.get("llm", "host", "")
UNIT = "bugdesk-engine"
ENGINE_UNITS = ("llama-bench", "strata-bench", "strata-b50")
TUNNEL = "bugdesk-tunnel"
# relative to the home directory: the same name on both sides
DIR = ".cache/tinycc-review"


def remote():
    return bool(HOST)


def _run(argv, **kw):
    return subprocess.run(argv, capture_output=True, text=True, **kw)


def _ssh_argv(*opts):
    return ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=10", *opts]


def ssh(*argv, timeout=60):
    """one command on the host; returncode 255 when it cannot be reached"""
    try:
        return _run(_ssh_argv("-o", "ControlMaster=auto", "-o", "ControlPath=~/.ssh/bugdesk-%C", "-o",
                              "ControlPersist=120") + [HOST, shlex.join(argv)], timeout=timeout)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess(argv, 255, "", "timeout")


def host_script(*args, **kw):
    scripts = CFG.get("llm", "scripts", "repos/yasos.zig/libs/tinycc/scripts")
    return ssh(CFG.get("llm", "python", "python3"), scripts + "/bugdesk_engine.py", *args, **kw)


def local_active(unit):
    return _run(["systemctl", "--user", "is-active", "--quiet", unit]).returncode == 0


def local_unit(unit, argv, *props):
    _run(["systemctl", "--user", "reset-failed", unit])
    r = _run(["systemd-run", "--user", "--collect", "--quiet", "--unit=" + unit, *props, *argv])
    if r.returncode:
        raise RuntimeError("%s did not start: %s" % (unit, r.stderr.strip()))


def tunnel():
    """the host's engine ports on this machine's 127.0.0.1"""
    if not remote() or local_active(TUNNEL): return
    forwards = [a for p in (CFG.PORT_STRATA, CFG.PORT_STRATA_B50, CFG.PORT_LLAMA, CFG.PORT_ROUTER)
                for a in ("-L", "%d:127.0.0.1:%d" % (p, p))]
    local_unit(TUNNEL, _ssh_argv("-N", "-o", "ExitOnForwardFailure=yes", "-o", "ServerAliveInterval=15",
                                 "-o", "ControlPath=none", *forwards, HOST))
    time.sleep(2)
    if not local_active(TUNNEL):
        raise RuntimeError("no tunnel to %s (journalctl --user -u %s)" % (HOST, TUNNEL))


def start(what, unit=UNIT, say=print, log=None, timeout=4 * 3600):
    """what: ['model', NAME] or ['strata', CONFIG, PORT, GPU].  Returns when the engine answers; the host's engine
    log is followed into `log`."""
    tunnel()
    r = host_script("up", unit, *what)
    if r.returncode: raise RuntimeError("%s: %s" % (HOST, (r.stderr or r.stdout).strip()))
    mirror = unit + "-log"
    _run(["systemctl", "--user", "stop", mirror])
    if log:
        local_unit(mirror, _ssh_argv(HOST, "tail -n +1 -F " + shlex.quote("%s/%s.log" % (DIR, unit))),
                   "-p", "StandardOutput=truncate:" + os.path.abspath(log))
    t0, last = time.time(), ""
    try:
        while time.time() - t0 < timeout:
            state = host_script("state", unit).stdout.strip()
            if state == "ready": return
            if state.startswith("dead"): raise RuntimeError("%s: the engine stopped: %s" % (HOST, state[5:]))
            if state and state != last: say("%s: %s" % (HOST, state)); last = state
            time.sleep(5)
        raise RuntimeError("%s: the engine did not load in %d s" % (HOST, timeout))
    except BaseException:
        stop(unit)
        raise


def stop(unit=UNIT):
    _run(["systemctl", "--user", "stop", unit + "-log"])
    r = host_script("down", unit, timeout=180)
    if r.returncode: print("bugdesk_engine: %s not stopped on %s: %s" % (unit, HOST, r.stderr.strip()), file=sys.stderr)


_CACHE = {}


def query(name, age=5.0, default=None):
    """a host command that prints JSON (units, busy, gpu, servers), at most every `age` seconds"""
    hit = _CACHE.get(name)
    if hit and time.time() - hit[0] < age: return hit[1]
    r = host_script(name, timeout=15)
    try: v = json.loads(r.stdout) if r.returncode == 0 else default
    except ValueError: v = default
    _CACHE[name] = (time.time(), v)
    return v


def active(unit):
    """is an engine unit active on the host"""
    return unit in query("units", 3.0, [])


# ---------------------------------------------------------------- on the host

def _state_file(unit):
    return "%s/%s.state" % (CFG.CACHE, unit)


def _say_state(unit, text):
    with open(_state_file(unit), "w") as f: f.write(text + "\n")


def _log_file(unit):
    return os.path.expanduser("~/%s/%s.log" % (DIR, unit))


def hold(unit, what):
    """the unit's process: load, say ready, keep until stopped"""
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    say = lambda text: (print(text, flush=True), _say_state(unit, text))
    if what[0] == "model":
        import bugdesk_ai as ai
        eng = ai.Engine(say, me=unit, stream=CFG.CACHE + "/chat/stream.txt")
        try:
            eng.use(what[1])
            _say_state(unit, "ready")
            while True: time.sleep(3600)
        except Exception as e:
            _say_state(unit, "error: %s" % e); raise
        finally:
            eng.stop()
    else:
        from pathlib import Path
        sys.path.insert(0, CFG.BENCH)
        import judge_llm
        _, config, port, gpu = what
        os.makedirs(os.path.dirname(_log_file(unit)), exist_ok=True)
        with judge_llm.FlashNext(say, config=Path(config), port=int(port), gpu=gpu, logfile=Path(_log_file(unit)),
                                 unit="strata-b50" if gpu == "b50" else "strata-bench"):
            _say_state(unit, "ready")
            while True: time.sleep(3600)


def _units():
    out = _run(["systemctl", "--user", "list-units", "--type=service", "--state=active", "--plain", "--no-legend",
                "--full"]).stdout
    return [l.split()[0].removesuffix(".service") for l in out.splitlines() if l.split()]


def host_main(cmd, args):
    if cmd == "up":
        unit, what = args[0], args[1:]
        os.makedirs(CFG.CACHE, exist_ok=True)
        _run(["systemctl", "--user", "stop", unit])
        _say_state(unit, "starting")
        open(_log_file(unit), "a").close()
        hours = CFG.get("llm", "hold_hours", 6)
        env = ["--setenv=%s=%s" % (k, os.environ[k]) for k in ("BUGDESK_CONFIG", "TCC_REVIEW_DIR") if k in os.environ]
        local_unit(unit, [sys.executable, os.path.realpath(__file__), "hold", unit, *what], *env,
                   "-p", "TimeoutStopSec=150", "-p", "RuntimeMaxSec=%d" % (hours * 3600),
                   "-p", "StandardOutput=journal", "-p", "StandardError=journal")
    elif cmd == "hold":
        hold(args[0], args[1:])
    elif cmd == "state":
        try: state = open(_state_file(args[0])).read().strip()
        except OSError: state = ""
        print(state if local_active(args[0]) else "dead " + state)
    elif cmd == "down":
        _run(["systemctl", "--user", "stop", args[0]])
    elif cmd == "units":
        print(json.dumps(_units()))
    elif cmd in ("busy", "gpu", "servers"):
        import bugdesk as desk   # the monitor's own readers
        print(json.dumps({"busy": lambda: desk.gpu_busy(), "gpu": desk.gpu, "servers": desk._gpu_servers}[cmd]()))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    host_main(sys.argv[1] if len(sys.argv) > 1 else "", sys.argv[2:])
