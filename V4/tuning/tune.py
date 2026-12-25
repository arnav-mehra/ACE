"""Screen V4 profiles on a training split, then measure the winner on held-out FENs."""

import argparse
import csv
import hashlib
import io
import itertools
import json
import math
from pathlib import Path
import random
import statistics
import subprocess
import sys

HERE = Path(__file__).resolve().parent
CLOCK = {"moves_to_go", "increment_percent", "reserve_percent", "reserve_ms", "poll_bits"}


def run_probe(probe, command, profile=None, positions=()):
    args = [probe, str(command)]
    if profile is not None:
        args.append(profile)
    text = "".join(row["fen"] + "\n" for row in positions)
    proc = subprocess.run(args, input=text, capture_output=True, text=True)
    if proc.returncode:
        raise ValueError(proc.stderr.strip() or f"Probe failed with exit code {proc.returncode}")
    return list(csv.DictReader(io.StringIO(proc.stdout)))


def read_data(path, seed, holdout):
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    seen = set()
    for row in rows:
        fields = row["fen"].split()
        if len(fields) not in (4, 6):
            raise ValueError(f"Expected four or six FEN fields: {row['fen']}")
        key = tuple(fields[:4])
        if key in seen:
            raise ValueError(f"Duplicate position: {row['fen']}")
        seen.add(key)
        row["fen"] = " ".join(fields)
        row["white_cp"] = int(row["white_cp"])
        if abs(row["white_cp"]) >= 31000 or not row["bestmove"]:
            raise ValueError("Expected a centipawn evaluation and best move")
    if len(rows) < 2 or not 0 < holdout < 1:
        raise ValueError("Need at least two positions and a holdout fraction between 0 and 1")
    rows.sort(key=lambda r: r["fen"])
    random.Random(seed).shuffle(rows)
    n = min(len(rows) - 1, max(1, round(len(rows) * holdout)))
    return rows[n:], rows[:n]


def grid(specs, schema, depth):
    axes = {}
    for spec in specs:
        name, sep, values = spec.partition("=")
        if not sep or name not in schema or name in axes:
            raise ValueError(f"Unknown, malformed or repeated axis: {spec}")
        static = name == "neural_eval" or name.startswith(("mg_", "eg_", "phase_"))
        if name in CLOCK or (depth == 0 and not static):
            raise ValueError(f"{name} cannot be tuned with this measurement")
        axes[name] = list(dict.fromkeys(int(x) for x in values.split(",")))
        low, high = int(schema[name]["min"]), int(schema[name]["max"])
        if any(v < low or v > high for v in axes[name]):
            raise ValueError(f"{name} outside {low}..{high}")
    if math.prod(map(len, axes.values())) > 4096:
        raise ValueError("Grid exceeds 4096 profiles. Split the experiment into smaller sweeps.")
    for values in itertools.product(*axes.values()):
        yield dict(zip(axes, values))


def write_profile(path, profile, defaults):
    path.write_text("".join(f"{k}={v}\n" for k, v in sorted(profile.items()) if v != defaults[k]))


def measure(probe, profile, rows, depth):
    results = run_probe(probe, depth, profile, rows)
    if len(results) != len(rows):
        raise ValueError("Probe returned an incomplete dataset")
    # Mate scores have no cp reference. Count them separately and penalize
    # using the engine's raw score rather than silently dropping difficult FENs.
    scores = [int(r["white_cp"]) for r in results]
    errors = [abs(score - row["white_cp"]) for score, row in zip(scores, rows)]
    stats = dict(
        n=len(rows),
        mae=statistics.mean(errors),
        median_cp=statistics.median(errors),
        mates=sum(abs(score) >= 31000 for score in scores),
        matches=sum(r["move"] == x["bestmove"] for r, x in zip(results, rows)) if depth else None,
    )
    for key in ("nodes", "nulls", "cutoffs", "tt_hits", "researches"):
        stats[key] = sum(int(r[key]) for r in results)
    elapsed = sum(int(r.pop("ns")) for r in results) / 1e6
    return results, stats, elapsed


def evaluate(args, profiles, rows, label):
    # Rotate the order of candidates between rounds. Each process gets a
    # fresh engine and the same ordered FENs. Only the C++ search is timed.
    measurements = {}
    signatures = {}
    times = {name: [] for name in profiles}
    for i in range(args.repeats):
        order = list(profiles)
        if i % 2:
            order.reverse()
        for name in order:
            results, stats, elapsed = measure(args.probe, profiles[name], rows, args.depth)
            times[name].append(elapsed)
            if name in measurements:
                if measurements[name] != stats or signatures[name] != fingerprint(results):
                    raise ValueError(f"Non-deterministic results for {name}")
                continue
            signatures[name] = fingerprint(results)
            measurements[name] = stats
            if label == "validation":
                with (args.out / f"{name}.csv").open("w", newline="") as f:
                    w = csv.writer(f)
                    w.writerow(["fen", "reference_cp", "bestmove", *results[0]])
                    for x, r in zip(rows, results):
                        w.writerow([x["fen"], x["white_cp"], x["bestmove"], *r.values()])
    for name, stats in measurements.items():
        stats["ms"] = statistics.median(times[name])
        stats["runs_ms"] = times[name]
        print(
            label,
            name,
            f"MAE {stats['mae']:.3f} cp, matches {stats['matches']}, "
            f"{stats['nodes']} nodes, {stats['ms']:.2f} ms",
            flush=True,
        )
    return measurements


def fingerprint(results):
    return hashlib.sha256(json.dumps(results, sort_keys=True).encode()).hexdigest()


def select(metrics, objective, tolerance):
    # Baseline participates and wins ties. Validation data never enters here.
    limit = metrics["baseline"]["mae"] + tolerance
    eligible = [key for key, m in metrics.items() if m["mae"] <= limit]
    if objective == "matches":
        return max(eligible, key=lambda k: metrics[k]["matches"])
    return min(eligible, key=lambda k: metrics[k][objective])


def tune(args):
    if args.pairs is not None:
        if args.depth < 1 or args.pairs < 1:
            raise ValueError("Paired games require a positive search depth and pair count")
    if args.repeats < 1 or not math.isfinite(args.max_loss) or args.max_loss < 0:
        raise ValueError("Use positive repeats and non-negative maximum MAE loss")
    if args.depth == 0 and args.objective != "mae":
        raise ValueError("Static evaluation requires the mae objective")
    train, validation = read_data(args.data, args.seed, args.holdout)
    if args.pairs:
        with args.openings.open(newline="") as f:
            openings = [tuple(r["fen"].split()[:4]) for r in csv.DictReader(f)][: args.pairs]
        if len(set(openings)) != args.pairs:
            raise ValueError("Need one distinct opening per pair")
        if set(openings).intersection(tuple(r["fen"].split()[:4]) for r in train):
            raise ValueError("Use match openings outside the training split")
    schema = {r["name"]: r for r in run_probe(args.probe, "--list-params")}
    defaults = {k: int(r["value"]) for k, r in schema.items()}
    base = (
        defaults
        if not args.base
        else {r["name"]: int(r["value"]) for r in run_probe(args.probe, "--list-params", args.base)}
    )
    if args.check:
        proposals = [
            {r["name"]: int(r["value"]) for r in run_probe(args.probe, "--list-params", args.check)}
        ]
    elif args.fit_eval:
        if base["neural_eval"]:
            raise ValueError("--fit-eval requires a PeSTO baseline")
        from fit import fit

        proposals = fit(train, base, schema, args.fit_eval)
    else:
        proposals = grid(args.vary, schema, args.depth)
    configs = {"baseline": base}
    for i, changes in enumerate(proposals, 1):
        candidate = {**base, **changes}
        if candidate["null_reduction"] > candidate["null_min_depth"]:
            raise ValueError("Set null_min_depth at least as high as null_reduction")
        if candidate != base or args.check:
            configs[f"trial-{i:04d}"] = candidate
    if len(configs) == 1:
        raise ValueError("No candidate differs from baseline")
    args.out.mkdir(parents=True, exist_ok=False)
    profiles = {}
    for name, config in configs.items():
        profiles[name] = args.out / f"{name}.cfg"
        write_profile(profiles[name], config, defaults)
    for name, rows in [("train", train), ("validation", validation)]:
        (args.out / (name + ".fen")).write_text("".join(x["fen"] + "\n" for x in rows))
    if args.check:
        metrics = {}
        winner = "trial-0001"
    else:
        metrics = evaluate(args, profiles, train, "train")
        winner = select(metrics, args.objective, args.max_loss)
        print(f"Training selection: {winner}", flush=True)
    final = evaluate(args, {k: profiles[k] for k in ("baseline", winner)}, validation, "validation")
    report = dict(
        options=vars(args),
        data_sha256=hashlib.sha256(args.data.read_bytes()).hexdigest(),
        probe_sha256=hashlib.sha256(args.probe.read_bytes()).hexdigest(),
        train=metrics,
        selected=winner,
        validation=final,
    )
    (args.out / "results.json").write_text(json.dumps(report, default=str, indent=2) + "\n")
    selected = args.out / "selected.cfg"
    write_profile(selected, configs[winner], defaults)
    if args.pairs and configs[winner] != base:
        subprocess.run(
            [
                sys.executable,
                "-B",
                HERE / "match.py",
                "--engine",
                args.probe.with_name("mychess" + args.probe.suffix),
                "--base",
                profiles["baseline"],
                "--candidate",
                selected,
                "--depth",
                str(args.depth),
                "--openings",
                args.openings,
                "--pairs",
                str(args.pairs),
                "--out",
                args.out / "match",
            ],
            check=True,
        )
    elif args.pairs:
        print("Baseline retained. Skipping identical self-play.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", type=Path, default=HERE.parent / "build" / "release" / "tune_probe")
    parser.add_argument("--data", type=Path, default=HERE / "sample.csv")
    parser.add_argument("--base", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--holdout", type=float, default=0.2)
    parser.add_argument("--depth", type=int, default=4)
    parser.add_argument("--pairs", type=int, help="Play this many opening pairs after selection")
    parser.add_argument("--openings", type=Path, default=HERE / "openings.csv")
    parser.add_argument("--repeats", type=int, default=1)
    parser.add_argument("--objective", choices=["mae", "matches", "nodes", "ms"], default="mae")
    parser.add_argument(
        "--max-loss", type=float, default=0, help="Allowed training MAE increase in cp"
    )
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--vary", action="append", metavar="PARAM=VALUE,VALUE")
    mode.add_argument("--check", type=Path, metavar="PROFILE")
    mode.add_argument("--fit-eval", type=float, nargs="+", metavar="RIDGE")
    args = parser.parse_args()
    try:
        tune(args)
    except (
        ValueError,
        OSError,
        KeyError,
        TypeError,
        ImportError,
        subprocess.CalledProcessError,
    ) as e:
        parser.error(str(e))


if __name__ == "__main__":
    main()
