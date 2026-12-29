"""Run a profile against PeSTO from both sides of each benchmark FEN."""

import argparse
import csv
import hashlib
import json
import sys
import time
from concurrent.futures import ProcessPoolExecutor, as_completed
from contextlib import ExitStack
from pathlib import Path

import chess.engine

HERE = Path(__file__).resolve().parent
V5 = HERE.parents[1]
sys.path.insert(0, str(V5 / "tuning"))
from match import play

PESTO = V5 / "tuning/pesto.cfg"
LIMITS = {
    "depth5": chess.engine.Limit(depth=5),
    "nodes50000": chess.engine.Limit(nodes=50_000),
    "time25": chess.engine.Limit(time=0.025),
}


def valid_nodes(nodes, limit, depth, mate):
    # Forced lines can exhaust V5's depth limit before the node budget.
    return (
        nodes is not None
        and 0 < nodes <= limit
        and (nodes == limit or mate or depth == 40)
    )


class Player:
    def __init__(self, engine, name):
        self.engine = engine
        self.name = name
        self.moves = []

    def play(self, board, limit, game, info):
        start = time.perf_counter_ns()
        result = self.engine.play(board, limit, game=game, info=chess.engine.INFO_ALL)
        ns = time.perf_counter_ns() - start
        depth = result.info.get("depth", 0)
        nodes = result.info.get("nodes")
        mate = "score" in result.info and result.info["score"].is_mate()
        if (
            limit.depth
            and depth != limit.depth
            and not (mate and 0 < depth < limit.depth)
        ):
            raise RuntimeError(f"Incomplete depth in game {game}")
        if limit.nodes and not valid_nodes(nodes, limit.nodes, depth, mate):
            raise RuntimeError(f"Unexpected node count in game {game}: {nodes}")
        self.moves.append([self.name, result.move.uci(), depth, nodes, ns, mate])
        return result


def pair(engine, profile, folder, mode, index, row, label):
    start = time.monotonic()
    names = {"Baseline": "PeSTO", "Candidate": label, "Draw": "Draw"}
    games = []
    with ExitStack() as stack:
        engines = {}
        for side, config in [("Baseline", PESTO), ("Candidate", profile)]:
            uci = chess.engine.SimpleEngine.popen_uci([str(engine), "--params", str(config)], timeout=90)
            stack.callback(uci.quit)
            engines[side] = Player(uci, names[side])
        for j, white in enumerate(engines):
            number = 2 * index + j + 1
            moves = []
            for player in engines.values():
                player.moves = moves
            game, winner = play(engines, row["fen"], white, LIMITS[mode], number)
            game.headers.update(
                Event=f"V5 {mode}",
                Category=row["category"],
                PositionIndex=str(index + 1),
                White=names[white],
                Black=label if not j else "PeSTO",
            )
            games.append(
                {
                    "number": number,
                    "winner": names[winner],
                    "moves": moves,
                    "pgn": str(game),
                }
            )
    # A completed file always contains both colors. Interrupted pairs can be replayed.
    target = folder / f"{index + 1:04}.json"
    temporary = target.with_suffix(".tmp")
    temporary.write_text(json.dumps(games, separators=(",", ":")))
    temporary.replace(target)
    return time.monotonic() - start


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, default=V5 / "build/release/ace")
    parser.add_argument("--profile", type=Path, default=V5 / "tuning/q16-128.cfg")
    parser.add_argument("--positions", type=Path, default=HERE / "positions.csv")
    parser.add_argument("--workers", type=int, default=8)
    parser.add_argument("--label", default="run077-search-q16")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--modes", choices=LIMITS, nargs="+", default=list(LIMITS))
    args = parser.parse_args()
    with args.positions.open() as stream:
        rows = list(csv.DictReader(stream))
    if not rows or len({r["fen"] for r in rows}) != len(rows):
        parser.error("Supply distinct FENs")
    if args.label in ("PeSTO", "Draw"):
        parser.error("Use a distinct candidate label")
    args.out.mkdir(parents=True, exist_ok=True)
    hashes = {
        key: hashlib.sha256(path.read_bytes()).hexdigest()
        for key, path in [
            ("engine", args.engine),
            ("baseline", PESTO),
            ("profile", args.profile),
            ("positions", args.positions),
        ]
    }
    metadata = {
        "hashes": hashes,
        "workers": args.workers,
        "label": args.label,
        "count": len(rows),
    }
    manifest = args.out / "manifest.json"
    if manifest.exists() and json.loads(manifest.read_text()) != metadata:
        parser.error("Different match settings. Choose a fresh output directory")
    manifest.write_text(json.dumps(metadata, indent=2))
    with ProcessPoolExecutor(args.workers) as pool:
        for mode in args.modes:
            folder = args.out / mode
            folder.mkdir(exist_ok=True)
            start = time.monotonic()
            jobs = [
                pool.submit(
                    pair,
                    args.engine.resolve(),
                    args.profile.resolve(),
                    folder,
                    mode,
                    i,
                    row,
                    args.label,
                )
                for i, row in enumerate(rows)
                if not (folder / f"{i + 1:04}.json").exists()
            ]
            work = 0
            for i, job in enumerate(as_completed(jobs), 1):
                work += job.result()
                if i % 20 == 0 or i == len(jobs):
                    print(
                        mode,
                        i,
                        len(jobs),
                        round(time.monotonic() - start, 2),
                        round(work, 2),
                        flush=True,
                    )


if __name__ == "__main__":
    main()
