"""Round-trip real profiles through the tuning probe and the UCI binary."""

import csv
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

PROBE = Path(sys.argv.pop(1)).resolve()
ROOT = Path(__file__).resolve().parents[1] / "tuning"
sys.path.insert(0, str(ROOT))
import tune  # noqa: E402


class Tuning(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name) / "run"

    def cli(self, *args):
        return subprocess.run(
            [sys.executable, "-B", ROOT / "tune.py", "--probe", PROBE, "--out", self.out, *args],
            check=True,
            capture_output=True,
            text=True,
            timeout=45,
        )

    def test_schema_and_profiles(self):
        fields = tune.run_probe(PROBE, "--list-params")
        self.assertEqual(len(fields), len({r["name"] for r in fields}))
        profile = self.out.with_suffix(".cfg")
        profile.write_text("".join(f"{r['name']}={r['value']}\n" for r in fields))
        self.assertEqual(tune.run_probe(PROBE, "--list-params", profile), fields)
        rows = [{"fen": "startpos"}]
        self.assertGreater(int(tune.run_probe(PROBE, 4, profile, rows)[0]["nulls"]), 0)
        profile.write_text("null_move=0\n")
        self.assertEqual(tune.run_probe(PROBE, 4, profile, rows)[0]["nulls"], "0")
        with self.assertRaises(ValueError):
            tune.run_probe(PROBE, 1, profile, [{"fen": "invalid"}])

    def test_neural_evaluator(self):
        profile = ROOT / "neural.cfg"
        start = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR"
        rows = [{"fen": f"{start} {flags} -"} for flags in ("w KQkq", "b KQkq", "w Kq", "w -")]
        rows.append({"fen": "4k3/p7/8/8/8/8/8/7K b - -"})
        # More than ten pawns ahead in each direction.
        rows.extend({"fen": fen} for fen in (
            "4k3/8/8/8/8/8/8/R2QK3 w - -",
            "r2qk3/8/8/8/8/8/8/4K3 b - -",
        ))
        # Run 041 NumPy predictions, rounded to integer White centipawns.
        values = tune.run_probe(PROBE, 0, profile, rows)
        self.assertEqual([int(r["white_cp"]) for r in values], [10, 0, 14, 11, -115, 1491, -1490])
        self.assertEqual(tune.run_probe(PROBE, 0, ROOT / "pesto.cfg", rows)[0]["white_cp"], "0")

        # A parallel reduction alone rounds these one centipawn differently
        # on ARM64. Verify the original output order close to half-integers.
        boundary = [
            {"fen": "7k/6p1/R4p1p/8/1PPp4/3P1P2/5PKP/8 b - - 0 32"},
            {"fen": "4r1k1/n6p/4r3/5P1K/1p6/8/7P/8 b - - 0 42"},
        ]
        values = tune.run_probe(PROBE, 0, profile, boundary)
        self.assertEqual([int(r["white_cp"]) for r in values], [743, -1321])

        # All 20 children are quiet for both starting turns. Compare the
        # negamax result with the best direct prediction over those children.
        best = tune.run_probe(PROBE, 1, profile, rows[:2])
        self.assertEqual([int(r["white_cp"]) for r in best], [36, -25])
        # Run 044 uses a second hidden layer and a separate cache per engine.
        profile = ROOT / "044.cfg"
        values = tune.run_probe(PROBE, 0, profile, rows)
        self.assertEqual([int(r["white_cp"]) for r in values], [7, -1, 11, 1, -125, 1488, -1496])
        best = tune.run_probe(PROBE, 1, profile, rows[:2])
        self.assertEqual([int(r["white_cp"]) for r in best], [36, -32])

        # Without the rounding guard, NEON changes these run 044 scores by 1 cp.
        boundary = [
            {"fen": "r1bq2k1/pp1p1ppp/8/8/1p6/3B4/PPPK1PPP/R6R b - - 2 15"},
            {"fen": "rnbqk2r/pp2ppbp/6p1/3n4/3N4/2P4P/PP3PP1/RN1QKB1R w KQkq - 1 8"},
        ]
        values = tune.run_probe(PROBE, 0, profile, boundary)
        self.assertEqual([int(r["white_cp"]) for r in values], [-624, -378])

        self.cli("--vary", "neural_eval=1", "--depth", "0")
        self.assertEqual((self.out / "trial-0001.cfg").read_text().strip(), "neural_eval=1")

    def test_mover_networks(self):
        # Prior epoch-208 build, including reversed colors, turn and castling sides.
        start = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR"
        rows = [{"fen": f"{start} {flags} -"} for flags in ("w KQkq", "b KQkq", "w Kq", "b Qk")]
        rows.extend({"fen": fen} for fen in (
            "4k3/p7/8/8/8/8/8/7K b - -",
            "7k/8/8/8/8/8/P7/4K3 w - -",
            "4k3/8/8/8/8/8/8/R2QK3 w - -",
            "r2qk3/8/8/8/8/8/8/4K3 b - -",
            # These two require the sequential fallback near half-centipawns on ARM64.
            "3r2k1/p2rppb1/1p3npp/3BQ3/4p3/B6P/PP3PP1/2R1R1K1 b - -",
            "rn1q1rk1/1p3pp1/p1p2n1p/3pPB2/5B2/2P4P/PP3PP1/RN1QR1K1 w - -",
        ))
        defaults = tune.run_probe(PROBE, 0, None, rows)
        default_moves = tune.run_probe(PROBE, 1, None, rows[:2])
        for profile, scores, opening in (
            ("208.cfg", [8, -8, 18, -18, -139, 139, 1559, -1559, 903, 452], 28),
            ("q16-128.cfg", [20, -20, 34, -34, -1000, 1000, 2331, -2331, 1107, 480], 20),
            ("q16.cfg", [14, -14, 36, -36, -376, 376, 1794, -1794, 971, 502], 26),
            ("447.cfg", [14, -14, 36, -36, -375, 375, 1794, -1794, 970, 499], 25),
        ):
            with self.subTest(profile=profile):
                explicit = tune.run_probe(PROBE, 0, ROOT / profile, rows)
                self.assertEqual([int(r["white_cp"]) for r in explicit], scores)
                if profile == "q16-128.cfg":
                    self.assertEqual([int(r["white_cp"]) for r in defaults], scores)
                    self.assertEqual([int(r["white_cp"]) for r in default_moves], [opening, -opening])
                moves = tune.run_probe(PROBE, 1, ROOT / profile, rows[:2])
                white, black = ("e2e4", "e7e5") if profile == "q16-128.cfg" else ("d2d4", "d7d5")
                self.assertEqual([(r["move"], int(r["white_cp"])) for r in moves],
                                 [(white, opening), (black, -opening)])

    def test_grid_and_holdout(self):
        self.cli("--vary", "pvs=0,1", "--vary", "null_move=0,1", "--depth", "2", "--repeats", "2")
        report = json.loads((self.out / "results.json").read_text())
        train = (self.out / "train.fen").read_text().splitlines()
        validation = (self.out / "validation.fen").read_text().splitlines()
        self.assertTrue(set(train).isdisjoint(validation))
        self.assertEqual(len(train) + len(validation), 128)
        self.assertEqual(len(report["train"]), 4)
        self.assertEqual(set(report["validation"]), {"baseline", report["selected"]})
        self.assertEqual(len(report["train"]["baseline"]["runs_ms"]), 2)
        self.assertEqual(
            (self.out / "selected.cfg").read_text(),
            (self.out / (report["selected"] + ".cfg")).read_text(),
        )
        with self.assertRaises(subprocess.CalledProcessError):
            self.cli("--vary", "null_move=0", "--depth", "1")

    def test_constraints(self):
        metrics = {"baseline": dict(mae=20, nodes=10), "fast": dict(mae=21, nodes=1)}
        self.assertEqual(tune.select(metrics, "nodes", 0), "baseline")
        self.assertEqual(tune.select(metrics, "nodes", 1), "fast")
        data = self.out.with_suffix(".csv")
        row = "7k/8/8/8/8/8/8/KR6 w - -"
        data.write_text(f"fen,white_cp,bestmove\n{row},521,b1b2\n{row} 1 2,511,b1b2\n")
        with self.assertRaises(ValueError):
            tune.read_data(data, 1, 0.2)
        with self.assertRaises(subprocess.CalledProcessError):
            self.cli("--vary", "null_move=2")

    @unittest.skipUnless(importlib.util.find_spec("chess"), "Optional chess package")
    def test_game_clocks(self):
        import chess.engine
        from match import play
        from unittest.mock import Mock, patch

        limits = chess.engine.Limit(white_clock=1, black_clock=1, white_inc=0.25, black_inc=0.25)
        engines = {"Baseline": Mock(), "Candidate": Mock()}
        for side, move in (("Baseline", "e2e4"), ("Candidate", "e7e5")):
            engines[side].play.return_value = chess.engine.PlayResult(chess.Move.from_uci(move), None)
        # White spends 0.5s. Black flags before receiving the increment.
        with patch("match.time.perf_counter", side_effect=[0, 0.5, 1, 2.1]):
            game, winner = play(engines, chess.STARTING_FEN, "Baseline", limits, 1)
        self.assertEqual((winner, game.headers["EndReason"]), ("Baseline", "TIME_FORFEIT"))
        self.assertEqual(game.end().clock(), 0.75)
        self.assertEqual(engines["Candidate"].play.call_args.args[1].white_clock, 0.75)
        self.assertEqual(limits.white_clock, 1)

    @unittest.skipUnless(importlib.util.find_spec("chess"), "Optional chess package")
    def test_fit_and_match(self):
        import chess.pgn
        from fit import features

        fields = tune.run_probe(PROBE, "--list-params")
        base = {r["name"]: int(r["value"]) for r in fields}
        with (ROOT / "sample.csv").open() as f:
            rows = list(csv.DictReader(f))
        for row, actual in zip(rows, tune.run_probe(PROBE, 0, ROOT / "pesto.cfg", rows)):
            score = sum(base[k] * v for k, v in features(row["fen"], base).items())
            self.assertAlmostEqual(int(round(score * 24) / 24), int(actual["white_cp"]))
        with self.assertRaises(subprocess.CalledProcessError):
            self.cli("--base", ROOT / "neural.cfg", "--fit-eval", "64", "--depth", "0")
        self.cli("--base", ROOT / "pesto.cfg", "--fit-eval", "64", "--depth", "0")
        profile = self.out / "trial-0001.cfg"
        self.out = self.out.parent / "check"
        self.cli("--check", profile, "--depth", "1", "--pairs", "1")
        with (self.out / "match" / "match.pgn").open() as f:
            for white in ("Baseline", "Candidate"):
                game = chess.pgn.read_game(f)
                self.assertFalse(game.errors)
                self.assertEqual(game.headers["White"], white)
                self.assertIn(game.headers["Result"], ["1-0", "0-1", "1/2-1/2"])
            self.assertIsNone(chess.pgn.read_game(f))


if __name__ == "__main__":
    unittest.main()
