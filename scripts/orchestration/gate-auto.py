#!/usr/bin/env python3
"""gate-auto.py <repo> <task> <fast|full> [focus-apps] [--hosts a,b] [--host NAME]

Runs ONE (unsplit) gate on the best host of hosts.conf, chosen when the job starts:

  * a host is FREE when nobody holds its heavy lock (/tmp/dcc-heavy.lock, taken by every runall and fuzz
    stage, locally or over ssh) and no other gate-auto.py has claimed it (/tmp/dcc-claim-<host>.lock here);
  * among free hosts, prefer one whose CPUs are really idle (>= 50% idle over one second), then the fastest;
  * "fastest" = the lowest recent wall time of this tier on that host (gate-times.json, kept after every
    passing run) once every candidate has one, until then jobs x per-core speed from hosts.conf;
  * if every host is busy, wait (poll every 5 s) for the first one that frees up.

The local host runs gate.sh with all its cores (GATE_JOBS / UNIT_JOBS = hosts.conf jobs); a remote host runs
remote-gate.sh (rsync to ~/dcc-sync-orch-gate-<task>, build, tests there, git stages here). The claim is held for the
whole gate, so two gates never land on the same host at once.

--host NAME forces a host (used to calibrate gate-times.json: run once per host on an otherwise idle fleet).
Exit status is the gate's. An unreachable remote host is reported loudly and skipped (tell the user).
"""
from __future__ import annotations

import argparse
import concurrent.futures
import fcntl
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
# Machine-local state (hosts.conf, learned gate times) lives outside the repository.
PLAN = os.environ.get("DCC_ORCH_HOME") or os.path.expanduser("~/dcc-plan")
CONF = next((p for p in (os.path.join(PLAN, "hosts.conf"), os.path.join(HERE, "hosts.conf.example"))
             if os.path.exists(p)), os.path.join(PLAN, "hosts.conf"))
TIMES = os.path.join(PLAN, "gate-times.json")
HEAVY = os.environ.get("DCC_HEAVY_LOCK", "/tmp/dcc-heavy.lock")
SSH = ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=10"]
CPU_IDLE_MIN = 50.0


def read_hosts() -> list[dict]:
    hosts = []
    with open(CONF) as handle:
        for line in handle:
            fields = line.split()
            if len(fields) < 4 or fields[0].startswith("#"):
                continue
            hosts.append({"name": fields[0], "target": fields[1],
                          "jobs": int(fields[2]), "speed": float(fields[3])})
    return hosts


def cpu_sample_idle(lines: list[str]) -> float:
    def parse(line: str) -> tuple[int, int]:
        values = [int(v) for v in line.split()[1:]]
        return values[3] + (values[4] if len(values) > 4 else 0), sum(values)

    (idle0, total0), (idle1, total1) = parse(lines[0]), parse(lines[1])
    return 100.0 * (idle1 - idle0) / max(1, total1 - total0)


def probe(host: dict) -> dict:
    """Returns {'reachable', 'heavy_free', 'cpu_idle'} for one host."""
    state = {"reachable": True, "heavy_free": False, "cpu_idle": 0.0}
    if host["target"] == "local":
        try:
            with open(HEAVY, "a") as handle:
                try:
                    fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
                    state["heavy_free"] = True
                except OSError:
                    pass
        except OSError:
            state["heavy_free"] = True
        with open("/proc/stat") as handle:
            first = handle.readline()
        time.sleep(1)
        with open("/proc/stat") as handle:
            second = handle.readline()
        state["cpu_idle"] = cpu_sample_idle([first, second])
        return state
    script = ("flock -n %s true && echo HEAVY_FREE; head -n1 /proc/stat; sleep 1; head -n1 /proc/stat" % HEAVY)
    try:
        out = subprocess.run(SSH + [host["target"], script], capture_output=True, text=True, timeout=30)
    except subprocess.TimeoutExpired:
        out = None
    if out is None or (out.returncode != 0 and "cpu" not in out.stdout):
        state["reachable"] = False
        return state
    lines = out.stdout.splitlines()
    state["heavy_free"] = "HEAVY_FREE" in lines
    cpu = [line for line in lines if line.startswith("cpu")]
    if len(cpu) >= 2:
        state["cpu_idle"] = cpu_sample_idle(cpu[:2])
    else:
        state["reachable"] = False
    return state


def load_times() -> dict:
    try:
        with open(TIMES) as handle:
            return json.load(handle)
    except (OSError, ValueError):
        return {}


def save_time(host: str, tier: str, seconds: float) -> None:
    times = load_times()
    entry = times.setdefault(tier, {}).get(host)
    times[tier][host] = round(seconds if entry is None else 0.5 * entry + 0.5 * seconds, 1)
    os.makedirs(PLAN, exist_ok=True)
    with open(TIMES, "w") as handle:
        json.dump(times, handle, indent=1, sort_keys=True)


def rank(candidates: list[dict], tier: str) -> list[dict]:
    """Fastest first: measured wall times if every candidate has one, else jobs x speed."""
    measured = load_times().get(tier, {})
    if all(c["name"] in measured for c in candidates):
        return sorted(candidates, key=lambda c: measured[c["name"]])
    return sorted(candidates, key=lambda c: -c["jobs"] * c["speed"])


def claim_free(host: dict) -> bool:
    handle = claim(host)
    if handle is None:
        return False
    handle.close()
    return True


def claim(host: dict):
    handle = open("/tmp/dcc-claim-%s.lock" % host["name"], "w")
    try:
        fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        handle.close()
        return None
    return handle


def choose(hosts: list[dict], tier: str, announced: set, verbose: bool = False) -> tuple[dict, object] | None:
    with concurrent.futures.ThreadPoolExecutor(len(hosts)) as pool:
        states = list(pool.map(probe, hosts))
    if verbose:
        for host, state in zip(hosts, states):
            print("  %-6s reachable=%s heavy_lock_free=%s cpu_idle=%.0f%% claim=%s" % (
                host["name"], state["reachable"], state["heavy_free"], state["cpu_idle"],
                "free" if claim_free(host) else "HELD"))
    free, idle = [], []
    for host, state in zip(hosts, states):
        if not state["reachable"]:
            if host["name"] not in announced:
                print("!! %s UNREACHABLE (ssh key auth failed?): skipped; tell the user" % host["name"], flush=True)
                announced.add(host["name"])
            continue
        if not state["heavy_free"]:
            continue
        free.append(host)
        if state["cpu_idle"] >= CPU_IDLE_MIN:
            idle.append(host)
    for group in (idle, free):
        for host in rank(group, tier):
            handle = claim(host)
            if handle is not None:
                return host, handle
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("repo")
    parser.add_argument("task")
    parser.add_argument("tier", choices=["fast", "full"])
    parser.add_argument("focus", nargs="?", default="")
    parser.add_argument("--hosts", help="comma-separated subset of hosts.conf names")
    parser.add_argument("--host", help="force one host")
    parser.add_argument("--dry-run", action="store_true", help="show the probe and the choice, run nothing")
    args = parser.parse_args()

    hosts = read_hosts()
    wanted = args.host.split(",") if args.host else (args.hosts.split(",") if args.hosts else None)
    if wanted:
        hosts = [h for h in hosts if h["name"] in wanted]
    if not hosts:
        print("no host selected", file=sys.stderr)
        return 2

    announced: set = set()
    waited = 0
    pick = choose(hosts, args.tier, announced, args.dry_run)
    while pick is None:
        if waited % 60 == 0:
            print("all hosts busy; waiting for the first to free up (%ds)" % waited, flush=True)
        time.sleep(5)
        waited += 5
        pick = choose(hosts, args.tier, announced)
    host, handle = pick
    if args.dry_run:
        print("gate-auto (dry run): would run the %s gate on %s" % (args.tier, host["name"]))
        return 0
    print("gate-auto: %s gate on %s (%d jobs)%s" % (
        args.tier, host["name"], host["jobs"], " after %ds wait" % waited if waited else ""), flush=True)

    env = dict(os.environ)
    start = time.time()
    if host["target"] == "local":
        env["GATE_JOBS"] = str(host["jobs"])
        env["UNIT_JOBS"] = str(host["jobs"])
        cmd = [os.path.join(HERE, "gate.sh"), args.repo, args.tier]
    else:
        env["REMOTE_HOST"] = host["target"]
        env["REMOTE_JOBS"] = str(host["jobs"])
        cmd = [os.path.join(HERE, "remote-gate.sh"), args.repo, args.task, args.tier]
    if args.focus:
        cmd.append(args.focus)
    rc = subprocess.call(cmd, env=env, pass_fds=(handle.fileno(),))
    seconds = time.time() - start
    if rc == 0:
        save_time(host["name"], args.tier, seconds)
    print("gate-auto: %s %s on %s in %ds (rc=%d)" % (args.tier, "PASS" if rc == 0 else "FAIL",
                                                    host["name"], seconds, rc), flush=True)
    handle.close()
    return rc


if __name__ == "__main__":
    sys.exit(main())
