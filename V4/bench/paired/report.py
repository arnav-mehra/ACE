"""Replay and summarize a completed paired match. Requires python-chess and NumPy."""

import argparse
import csv
import hashlib
import io
import json
from collections import Counter, defaultdict
from pathlib import Path

import chess.pgn
import numpy as np
from run import HERE, LIMITS, valid_nodes


def require(condition, message):
    if not condition:
        raise ValueError(message)


def interval(pairs, groups):
    """Resample starts, retaining both colors and the original mix of strata."""
    if min(map(len, groups.values())) < 2:
        return None
    rng = np.random.default_rng(42)
    total = np.zeros(10_000)
    scores = pairs.mean(axis=1)
    for indices in groups.values():
        total += rng.choice(scores[indices], (len(total), len(indices))).sum(axis=1)
    return np.percentile(total * 100 / len(scores), [2.5, 97.5]).tolist()


def tally(points):
    return {
        "wins": int((points == 1).sum()),
        "draws": int((points == 0.5).sum()),
        "losses": int((points == 0).sum()),
        "score": float(points.sum()) * 100 / points.size,
    }


def summarize(pairs, rows):
    groups = defaultdict(list)
    for i, row in enumerate(rows):
        groups[row["category"], row["fen"].split()[1]].append(i)
    means = pairs.mean(axis=1)
    return dict(
        **tally(pairs),
        ci95=interval(pairs, groups),
        black=tally(pairs[:, 0]),
        white=tally(pairs[:, 1]),
        pairs={
            "won": int((means > 0.5).sum()),
            "tied": int((means == 0.5).sum()),
            "lost": int((means < 0.5).sum()),
        },
    )


def replay(record, row, number, label, mode, stats, endings):
    stream = io.StringIO(record["pgn"])
    game = chess.pgn.read_game(stream)
    error = f"Invalid game {number} ({mode})"
    require(game and not game.errors and chess.pgn.read_game(stream) is None, error)
    tags = game.headers
    white, black = ("PeSTO", label) if number % 2 else (label, "PeSTO")
    require(
        (tags["White"], tags["Black"]) == (white, black)
        and int(tags["Round"]) == record["number"] == number
        and int(tags["PositionIndex"]) == (number + 1) // 2
        and tags["Event"] == f"V4 {mode}"
        and tags["Category"] == row["category"]
        and tags["FEN"] == row["fen"],
        error,
    )
    limit = LIMITS[mode]
    board = game.board()
    for move, logged in zip(game.mainline_moves(), record["moves"], strict=True):
        player, uci, depth, nodes, ns, mate = logged
        require(
            player == (white if board.turn else black)
            and move in board.legal_moves
            and uci == move.uci()
            and ns > 0
            and depth >= 0,
            error,
        )
        if limit.depth:
            require(depth == limit.depth or (mate and 0 < depth < limit.depth), error)
        if limit.nodes:
            require(valid_nodes(nodes, limit.nodes, depth, mate), error)
        stats[player].append((ns, depth, nodes or 0))
        board.push(move)
    outcome = board.outcome()
    if outcome:
        reason, result = outcome.termination.name, outcome.result()
    else:
        require(board.is_repetition(3) or board.is_fifty_moves(), error)
        reason = "THREEFOLD" if board.is_repetition(3) else "FIFTY_MOVES"
        result = "1/2-1/2"
    winner = {"1-0": white, "0-1": black, "1/2-1/2": "Draw"}[result]
    require(
        tags["Result"] == result
        and tags["EndReason"] == reason
        and winner == record["winner"],
        error,
    )
    endings[reason] += 1
    return 0.5 if winner == "Draw" else float(winner == label)


def report(folder, mode, rows, label):
    matches = folder / mode
    stats = defaultdict(list)
    endings = Counter()
    pairs = np.empty((len(rows), 2))
    categories = defaultdict(list)
    temp = folder / f"{mode}.pgn.tmp"
    with temp.open("w") as archive:
        for index, row in enumerate(rows):
            categories[row["category"]].append(index)
            games = json.loads((matches / f"{index + 1:04}.json").read_text())
            require(len(games) == 2, f"Incomplete pair {index + 1}")
            for j, game in enumerate(games):
                pairs[index, j] = replay(
                    game, row, 2 * index + j + 1, label, mode, stats, endings
                )
                print(game["pgn"], file=archive, end="\n\n")
    archive_path = folder / f"{mode}.pgn"
    temp.replace(archive_path)
    result = {
        "overall": summarize(pairs, rows),
        "endings": endings,
        "categories": {},
        "search": {},
        "points": "".join("LDW"[int(x * 2)] for x in pairs.ravel()),
        "pgn_sha256": hashlib.sha256(archive_path.read_bytes()).hexdigest(),
    }
    for category, indices in categories.items():
        result["categories"][category] = summarize(
            pairs[indices], [rows[i] for i in indices]
        )
    for player, samples in stats.items():
        ns, depths, nodes = np.array(samples).T
        metrics = {
            "moves": len(samples),
            "mean_ms": float(ns.mean() / 1e6),
            "mean_depth": float(depths.mean()),
            "zero_depth": int((depths == 0).sum()),
        }
        if LIMITS[mode].nodes:
            metrics.update(
                mean_nodes=float(nodes.mean()),
                max_nodes=int(nodes.max()),
                early_stops=int((nodes < LIMITS[mode].nodes).sum()),
                early_at_depth_cap=int(
                    ((nodes < LIMITS[mode].nodes) & (depths == 40)).sum()
                ),
            )
        result["search"][player] = metrics
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--positions", type=Path, default=HERE / "positions.csv")
    parser.add_argument("--modes", choices=LIMITS, nargs="+", default=list(LIMITS))
    args = parser.parse_args()
    settings = json.loads((args.folder / "manifest.json").read_text())
    require(
        hashlib.sha256(args.positions.read_bytes()).hexdigest()
        == settings["hashes"]["positions"],
        "Positions differ from match manifest",
    )
    with args.positions.open() as stream:
        rows = list(csv.DictReader(stream))
    for mode in args.modes:
        result = report(args.folder, mode, rows, settings["label"])
        (args.folder / f"{mode}.json").write_text(json.dumps(result, indent=2) + "\n")
        for name, scores in [("all", result["overall"]), *result["categories"].items()]:
            print(
                mode,
                name,
                scores["wins"],
                scores["draws"],
                scores["losses"],
                round(scores["score"], 2),
                [round(x, 2) for x in scores["ci95"]]
                if scores["ci95"]
                else "insufficient pairs",
            )
        print(result["search"])


if __name__ == "__main__":
    main()
