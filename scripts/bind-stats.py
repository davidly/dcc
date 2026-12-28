#!/usr/bin/env python3
"""Census of the repairs dcc applies after parsing (DCC_BIND_STATS counters).

Compiles every source with DCC_BIND_STATS=1 and aggregates the
"; BIND-STATS fn=NAME key=count ..." lines dcc prints to stderr.  Compile only;
nothing is run.  dcc's output does not depend on dccpeep, so one configuration
set covers both the peep and nopeep pipelines.

A-side keys (A*) count every rebuild of an expression (scan, generate and
speculative-narrowing passes), so their totals overstate the applications;
the "apps" column is the metric that matters.  M*/P*/D* keys count only on the
generate pass.
"""

from __future__ import annotations

import argparse
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

CONFIGS = {
    "default": [],
    "stackcheck": ["-fstack-check"],
    "nonarrow": ["-fno-narrow"],
}

# Generator seeds of the fuzz windows.
FUZZ_WINDOWS = {
    "BLK1": "53964-54003,58652-58691,66436-66475,67047-67086,69961-70000",
    "BLK2": "11460-11499,17444-17483,19000-19039,20200-20239,26400-26439",
    "FLT": "9408-9447,11294-11333,14552-14591",
    "FRONT": "1-34",
}

# Windows that do not use the integer generator.
FUZZ_GENERATORS = {"FLT": "float", "FRONT": "frontend"}

LINE_RE = re.compile(r"^; BIND-STATS fn=(\S+)((?: [A-Za-z0-9_.]+=\d+)*)\s*$")
CALL_RE = re.compile(r"\b(?:bind_stat|BIND_PHASE_END)\s*\(")
LITERAL_RE = re.compile(r'"([A-Z][A-Z0-9]*\.[A-Za-z0-9_]+)"')


def parse_stats(stderr: str) -> dict[str, int]:
    """Sum the per-function counters of one compile."""
    totals: dict[str, int] = defaultdict(int)
    for line in stderr.splitlines():
        match = LINE_RE.match(line)
        if match is None:
            continue
        for item in match.group(2).split():
            key, _, count = item.partition("=")
            totals[key] += int(count)
    return dict(totals)


def aggregate(per_app: dict[str, dict[str, int]]) -> dict[str, tuple[int, list[str]]]:
    """Map each key to its total count and the sorted apps that hit it."""
    result: dict[str, tuple[int, list[str]]] = {}
    for app in sorted(per_app):
        for key, count in per_app[app].items():
            if count <= 0:
                continue
            total, apps = result.get(key, (0, []))
            result[key] = (total + count, apps + [app])
    return result


def call_arguments(text: str, start: int) -> str:
    """The text of a call's balanced parentheses; start is just after '('."""
    depth = 1
    pos = start
    in_string = False
    while pos < len(text) and depth > 0:
        char = text[pos]
        if in_string:
            if char == "\\":
                pos += 1
            elif char == '"':
                in_string = False
        elif char == '"':
            in_string = True
        elif char == "(":
            depth += 1
        elif char == ")":
            depth -= 1
        pos += 1
    return text[start:pos]


def known_keys(source_dir: Path) -> list[str]:
    """Every counter key literal inside a bind_stat/BIND_PHASE_END call."""
    keys: set[str] = set()
    for path in sorted(source_dir.glob("*.c")):
        text = path.read_text(encoding="utf-8", errors="replace")
        for call in CALL_RE.finditer(text):
            keys.update(LITERAL_RE.findall(call_arguments(text, call.end())))
    return sorted(keys)


def seed_list(spec: str) -> list[int]:
    seeds: list[int] = []
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        low, _, high = part.partition("-")
        seeds.extend(range(int(low), int(high or low) + 1))
    return seeds


def compile_source(
    compiler: str, source: Path, output: Path, stack: int, flags: list[str],
    timeout: int,
) -> tuple[dict[str, int] | None, str]:
    env = os.environ.copy()
    env["DCC_BIND_STATS"] = "1"
    command = [compiler, "-stack", str(stack), "-I", ".",
               "-I", str(source.parent), *flags, str(source), "-o", str(output)]
    try:
        completed = subprocess.run(
            command, env=env, text=True, stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE, timeout=timeout, check=False, cwd=ROOT)
    except subprocess.TimeoutExpired:
        return None, "timeout"
    if completed.returncode != 0:
        lines = completed.stderr.strip().splitlines()
        return None, lines[-1] if lines else "exit %d" % completed.returncode
    return parse_stats(completed.stderr), ""


def generate_fuzz(seed: int, directory: Path, generator: str) -> Path | None:
    target = directory / ("seed%d.c" % seed)
    completed = subprocess.run(
        [sys.executable, str(ROOT / "scripts" / "clang-oracle-fuzz.py"),
         "--gen", generator, "--generate", str(seed), str(target)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False,
        cwd=ROOT)
    return target if completed.returncode == 0 and target.exists() else None


def partition(items, weights):
    """Smooth weighted round robin: the same split on every host."""
    total = sum(weights)
    credit = [0.0] * len(weights)
    shares = [[] for _ in weights]
    for item in items:
        for i, w in enumerate(weights):
            credit[i] += w
        pick = max(range(len(weights)), key=lambda i: credit[i])
        credit[pick] -= total
        shares[pick].append(item)
    return shares


def usage_error(message: str) -> None:
    print("bind-stats.py: error: %s" % message, file=sys.stderr)
    raise SystemExit(2)


def parse_shard(args: argparse.Namespace) -> tuple[int, list[int]]:
    """Validate --shard / --shard-weights; return (index, weights)."""
    if args.shard is None:
        if args.shard_weights:
            usage_error("--shard-weights needs --shard")
        return 0, [1]
    try:
        index_text, _, count_text = args.shard.partition("/")
        index, count = int(index_text), int(count_text)
    except ValueError:
        usage_error("bad --shard %r (want I/N)" % args.shard)
    if count < 1 or not 0 <= index < count:
        usage_error("bad --shard %r (want 0 <= I < N)" % args.shard)
    if args.shard_weights:
        try:
            weights = [int(w) for w in args.shard_weights.split(",")]
        except ValueError:
            usage_error("bad --shard-weights %r" % args.shard_weights)
    else:
        weights = [1] * count
    if len(weights) != count or any(w <= 0 for w in weights):
        usage_error("--shard-weights needs %d positive integers" % count)
    return index, weights


def git_rev() -> str:
    completed = subprocess.run(
        ["git", "rev-parse", "--short", "HEAD"], text=True,
        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=False,
        cwd=ROOT)
    return completed.stdout.strip() or "unknown"


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", default=str(ROOT / "dcc"))
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--stack", type=int, default=512)
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--tests-dir", default=str(ROOT / "tests"))
    parser.add_argument(
        "--extended-dir",
        default=str(ROOT / "tests" / "extended-tests" / "tests" / "single-exec"),
        help="extended-test sources (skipped when absent)")
    parser.add_argument(
        "--fuzz", action="append", default=[],
        help="BLK1, BLK2, FLT, FRONT or an integer seed list such as "
             "11460-11499,17444 (repeatable)")
    parser.add_argument(
        "--configs", default="default,stackcheck,nonarrow",
        help="comma list of: " + ", ".join(CONFIGS))
    parser.add_argument("--work-dir", default=str(ROOT / "build" / "bind-stats-work"))
    parser.add_argument("--output", help="TSV path (default build/bind-stats-<rev>.tsv)")
    parser.add_argument("--no-keys-scan", action="store_true",
                        help="do not list never-hit keys found in src/dcc")
    parser.add_argument("--shard", help="I/N: compile only shard I (0-based) of N")
    parser.add_argument("--shard-weights",
                        help="w0,w1,...: positive integer share of each shard")
    parser.add_argument("--raw", help="write the collected counters as JSON")
    parser.add_argument("--merge", nargs="+", metavar="RAW",
                        help="merge raw JSON files from shards; no compiling")
    return parser.parse_args()


def collect(args: argparse.Namespace) -> dict:
    """Compile the (shard of the) corpus; return the raw counters."""
    index, weights = parse_shard(args)
    work = Path(args.work_dir)
    work.mkdir(parents=True, exist_ok=True)

    def mine(items):
        return partition(items, weights)[index]

    groups: dict[str, list[Path]] = {}
    failures: list[str] = []
    groups["tests"] = mine(sorted(Path(args.tests_dir).glob("*.c")))
    extended = Path(args.extended_dir)
    if extended.is_dir():
        groups["extended"] = mine(sorted(extended.glob("*.c")))
    for name in args.fuzz:
        spec = FUZZ_WINDOWS.get(name, name)
        generator = FUZZ_GENERATORS.get(name, "int")
        directory = work / name
        directory.mkdir(parents=True, exist_ok=True)
        with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
            seeds = mine(seed_list(spec))
            paths = list(pool.map(lambda s: generate_fuzz(s, directory, generator), seeds))
        for seed, path in zip(seeds, paths):
            if path is None:
                failures.append("fuzz-%s/gen/seed%d: generator failed" % (name, seed))
        groups["fuzz-" + name] = [p for p in paths if p is not None]

    configs = [name for name in args.configs.split(",") if name]
    for name in configs:
        if name not in CONFIGS:
            usage_error("unknown config %s" % name)

    jobs: list[tuple[str, str, Path]] = []
    for group, sources in groups.items():
        for config in configs:
            jobs.extend((group, config, source) for source in sources)

    def run(job: tuple[str, str, Path]) -> tuple[str, str, Path, dict[str, int] | None, str]:
        group, config, source = job
        sink = work / ("%s-%s-%s.mac" % (group, config, source.stem))
        stats, error = compile_source(
            args.compiler, source, sink, args.stack, CONFIGS[config], args.timeout)
        try:
            sink.unlink()
        except OSError:
            pass
        return group, config, source, stats, error

    per_cell: dict[tuple[str, str], dict[str, dict[str, int]]] = defaultdict(dict)
    generator_failures = len(failures)
    with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        for group, config, source, stats, error in pool.map(run, jobs):
            if stats is None:
                failures.append("%s/%s/%s: %s" % (group, config, source.name, error))
                continue
            per_cell[(group, config)][source.name] = stats

    return {
        "rev": git_rev(),
        "per_cell": {"%s|%s" % cell: apps for cell, apps in per_cell.items()},
        "failures": failures,
        "compiles": len(jobs) + generator_failures,
    }


def merge_raw(paths: list[str]) -> dict:
    """Union the raw files of disjoint shards."""
    merged: dict = {"rev": None, "per_cell": {}, "failures": [], "compiles": 0}
    for path in paths:
        try:
            raw = json.loads(Path(path).read_text(encoding="utf-8"))
            cells = raw["per_cell"]
            failures = list(raw["failures"])
            compiles = int(raw["compiles"])
            rev = raw["rev"]
        except (OSError, ValueError, KeyError, TypeError) as error:
            raise SystemExit("cannot read raw file %s: %s" % (path, error))
        if merged["rev"] is None:
            merged["rev"] = rev
        for cell, apps in cells.items():
            target = merged["per_cell"].setdefault(cell, {})
            for app, stats in apps.items():
                if app in target:
                    raise SystemExit(
                        "duplicate app %s in %s (seen again in %s)" % (app, cell, path))
                target[app] = stats
        merged["failures"].extend(failures)
        merged["compiles"] += compiles
    return merged


def report(raw: dict, args: argparse.Namespace) -> int:
    rev = raw["rev"] or "unknown"
    output = Path(args.output) if args.output else ROOT / "build" / ("bind-stats-%s.tsv" % rev)
    output.parent.mkdir(parents=True, exist_ok=True)
    failures = raw["failures"]

    rows: list[tuple[str, str, str, int, int, str]] = []
    overall: dict[str, dict[str, int]] = defaultdict(dict)
    cells = sorted(
        ((tuple(cell.split("|", 1)), apps) for cell, apps in raw["per_cell"].items()),
        key=lambda item: item[0])
    for (group, config), apps in cells:
        for key, (total, hit) in sorted(aggregate(apps).items()):
            rows.append((key, group, config, total, len(hit), ",".join(hit[:8])))
        for app, stats in apps.items():
            merged = overall["%s:%s" % (group, app)]
            for key, count in stats.items():
                merged[key] = max(merged.get(key, 0), count)

    with output.open("w", encoding="utf-8") as handle:
        handle.write("key\tgroup\tconfig\ttotal\tapps\tsample_apps\n")
        for row in rows:
            handle.write("%s\t%s\t%s\t%d\t%d\t%s\n" % row)

    summary = aggregate(overall)
    print("%-34s %10s %6s" % ("key", "total", "apps"))
    for key in sorted(summary):
        total, hit = summary[key]
        print("%-34s %10d %6d" % (key, total, len(hit)))
    if not args.no_keys_scan:
        missing = [key for key in known_keys(ROOT / "src" / "dcc") if key not in summary]
        print("never hit (%d): %s" % (len(missing), " ".join(missing)))
    for failure in failures[:20]:
        print("  FAIL " + failure)
    print("compiles: %d, failures: %d" % (raw["compiles"], len(failures)))
    print("wrote %s" % output)
    return 0


def main() -> int:
    args = parse_args()
    if args.merge:
        return report(merge_raw(args.merge), args)
    raw = collect(args)
    if args.raw:
        Path(args.raw).write_text(json.dumps(raw, indent=1, sort_keys=True),
                                  encoding="utf-8")
    return report(raw, args)


if __name__ == "__main__":
    sys.exit(main())
