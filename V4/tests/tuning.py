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
        # Run 037 NumPy predictions, rounded to integer White centipawns.
        values = tune.run_probe(PROBE, 0, profile, rows)
        self.assertEqual([int(r["white_cp"]) for r in values], [4, -5, 10, 8, -114, 1508, -1517])
        self.assertEqual(tune.run_probe(PROBE, 0, None, rows)[0]["white_cp"], "0")

        # A parallel reduction alone rounds these one centipawn differently
        # on ARM64. Verify the original output order close to half-integers.
        boundary = [
            {"fen": "rn1qkb1r/pp1ppppp/7n/2P5/P7/N7/2PPPPPP/R1B1KBNR b KQkq - 0 4"},
            {"fen": "r1bqk2r/p2ppp1p/p4bp1/2p5/8/3P1N2/PPP2PPP/R1BQK2R w KQkq - 0 10"},
        ]
        values = tune.run_probe(PROBE, 0, profile, boundary)
        self.assertEqual([int(r["white_cp"]) for r in values], [-605, -72])

        # All 20 children are quiet for both starting turns. Compare the
        # negamax result with the best direct prediction over those children.
        best = tune.run_probe(PROBE, 1, profile, rows[:2])
        self.assertEqual([int(r["white_cp"]) for r in best], [34, -37])
        self.cli("--vary", "neural_eval=1", "--depth", "0")
        self.assertEqual((self.out / "trial-0001.cfg").read_text().strip(), "neural_eval=1")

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
    def test_fit_and_match(self):
        import chess.pgn
        from fit import features

        fields = tune.run_probe(PROBE, "--list-params")
        base = {r["name"]: int(r["value"]) for r in fields}
        with (ROOT / "sample.csv").open() as f:
            rows = list(csv.DictReader(f))
        for row, actual in zip(rows, tune.run_probe(PROBE, 0, None, rows)):
            score = sum(base[k] * v for k, v in features(row["fen"], base).items())
            self.assertAlmostEqual(int(round(score * 24) / 24), int(actual["white_cp"]))
        with self.assertRaises(subprocess.CalledProcessError):
            self.cli("--base", ROOT / "neural.cfg", "--fit-eval", "64", "--depth", "0")
        self.cli("--fit-eval", "64", "--depth", "0")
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
