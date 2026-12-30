"""Play a profile against the defaults or another profile using paired openings."""

import argparse
from collections import Counter
from contextlib import ExitStack
import csv
import json
import time
from dataclasses import replace
from pathlib import Path

import chess
import chess.engine
import chess.pgn

HERE = Path(__file__).resolve().parent


def play(engines, fen, white, limit, number):
    black = "Candidate" if white == "Baseline" else "Baseline"
    board = chess.Board(fen)
    if not board.is_valid() or board.outcome(claim_draw=True):
        raise ValueError(f"Invalid or terminal opening: {fen}")
    game = chess.pgn.Game()
    game.setup(board)
    game.headers.update(
        Event="ACE V5 profile match", Round=str(number), White=white, Black=black
    )
    clocked = limit.white_clock is not None
    info = chess.engine.INFO_ALL if clocked else chess.engine.INFO_BASIC
    if clocked:
        game.headers["TimeControl"] = f"{limit.white_clock:g}+{limit.white_inc:g}"
    node = game
    while True:
        outcome = board.outcome()
        if outcome:
            result, reason = outcome.result(), outcome.termination.name
            break
        if board.is_repetition(3) or board.is_fifty_moves():
            result, reason = "1/2-1/2", "THREEFOLD" if board.is_repetition(3) else "FIFTY_MOVES"
            break
        side = white if board.turn else black
        if clocked:
            start = time.perf_counter()
        choice = engines[side].play(board, limit, game=number, info=info)
        if clocked:
            elapsed = time.perf_counter() - start
            remaining = (limit.white_clock if board.turn else limit.black_clock) - elapsed
            if remaining <= 0:
                reason = "TIME_FORFEIT"
                result = "0-1" if board.turn else "1-0"
                if board.has_insufficient_material(not board.turn):
                    result = "1/2-1/2"
                break
            # A fresh limit keeps the opening clocks intact for the reverse game.
            if board.turn:
                remaining += limit.white_inc
                limit = replace(limit, white_clock=remaining)
            else:
                remaining += limit.black_inc
                limit = replace(limit, black_clock=remaining)
        if choice.move not in board.legal_moves:
            raise ValueError(f"{side} returned {choice.move} on {board.fen()}")
        board.push(choice.move)
        comment = f"depth {choice.info['depth']}" if "depth" in choice.info else ""
        node = node.add_variation(choice.move, comment=comment)
        if clocked:
            node.set_clock(remaining)
    game.headers.update(Result=result, EndReason=reason)
    winner = {"1-0": white, "0-1": black, "1/2-1/2": "Draw"}[result]
    return game, winner


def run(args):
    with args.openings.open(newline="") as f:
        openings = [r["fen"] for r in csv.DictReader(f)]
    if args.pairs is not None:
        if not 1 <= args.pairs <= len(openings):
            raise ValueError("Need one opening per requested pair")
        openings = openings[: args.pairs]
    if not openings or len(set(openings)) != len(openings):
        raise ValueError("Expected distinct openings")
    if args.clock_ms is not None:
        base, inc = args.clock_ms
        if base <= 0 or inc < 0:
            raise ValueError("Clock base must be positive and increment nonnegative")
        limit = chess.engine.Limit(white_clock=base / 1000, black_clock=base / 1000,
                                   white_inc=inc / 1000, black_inc=inc / 1000)
    elif args.movetime_ms is not None:
        if args.movetime_ms < 1:
            raise ValueError("Move time must be positive")
        limit = chess.engine.Limit(time=args.movetime_ms / 1000)
    else:
        if not 1 <= args.depth <= 40:
            raise ValueError("Choose depth 1 through 40")
        limit = chess.engine.Limit(depth=args.depth)

    args.out.mkdir(parents=True, exist_ok=False)
    engines = {}
    wins = Counter(Baseline=0, Candidate=0, Draw=0)
    pairs = Counter()
    with ExitStack() as stack:
        for name, path in (("Baseline", args.base), ("Candidate", args.candidate)):
            snapshot = args.out / (name + ".cfg")
            snapshot.write_bytes(path.read_bytes() if path else b"")
            engine = chess.engine.SimpleEngine.popen_uci(
                [str(args.engine.resolve()), "--params", str(snapshot)]
            )
            stack.callback(engine.quit)
            engines[name] = engine
        with (args.out / "match.pgn").open("w") as out:
            for i, fen in enumerate(openings):
                difference = 0
                for j, white in enumerate(engines):
                    game, winner = play(engines, fen, white, limit, 2 * i + j + 1)
                    print(game, file=out, end="\n\n", flush=True)
                    wins[winner] += 1
                    difference += (winner == "Candidate") - (winner == "Baseline")
                pairs["won" if difference > 0 else "lost" if difference < 0 else "tied"] += 1
                print(f"Pair {i + 1}/{len(openings)}: {dict(wins)}", flush=True)
    score = (wins["Candidate"] + wins["Draw"] / 2) / (2 * len(openings))
    report = dict(options=vars(args), games=wins, candidate_score=score, candidate_pairs=pairs)
    (args.out / "match.json").write_text(json.dumps(report, default=str, indent=2) + "\n")
    print(f"Candidate score {score:.1%}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, default=HERE.parent / "build" / "release" / "ace")
    parser.add_argument("--base", type=Path)
    parser.add_argument("--candidate", type=Path, required=True)
    parser.add_argument("--openings", type=Path, default=HERE / "openings.csv")
    parser.add_argument("--pairs", type=int)
    parser.add_argument("--out", type=Path, required=True)
    control = parser.add_mutually_exclusive_group()
    control.add_argument("--depth", type=int, default=4)
    control.add_argument("--movetime-ms", type=int)
    control.add_argument("--clock-ms", nargs=2, type=int, metavar=("BASE", "INC"),
                         help="Starting clock and increment per player in milliseconds")
    try:
        run(parser.parse_args())
    except (ValueError, KeyError, OSError, chess.engine.EngineError) as e:
        parser.error(str(e))
