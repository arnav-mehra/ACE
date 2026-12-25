"""Run with python bench/paired/test_suite.py from V4."""

import csv
import unittest
from collections import Counter

import chess
import numpy as np
from report import summarize
from run import HERE, valid_nodes


class PairedTests(unittest.TestCase):
    def test_starts(self):
        games, lines, boards = set(), set(), set()
        for name, size in (("positions", 100), ("confirmation", 25)):
            groups = Counter()
            advantages = Counter()
            with (HERE / f"{name}.csv").open() as stream:
                for row in csv.DictReader(stream):
                    board = chess.Board()
                    moves = row["moves"].split()
                    for move in moves:
                        board.push_uci(move)
                    self.assertEqual(board.fen(), row["fen"])
                    self.assertEqual(board.ply(), int(row["ply"]))
                    self.assertFalse(board.is_repetition(2))
                    self.assertFalse(board.outcome(claim_draw=True))
                    self.assertGreater(board.legal_moves.count(), 1)
                    self.assertLess(board.halfmove_clock, 80)
                    line = tuple(moves[:8])
                    placement = min(board.board_fen(), board.mirror().board_fen())
                    self.assertNotIn(row["game"], games)
                    self.assertNotIn(line, lines)
                    self.assertNotIn(placement, boards)
                    games.add(row["game"])
                    lines.add(line)
                    boards.add(placement)
                    groups[row["category"], board.turn] += 1
                    if row["category"] == "imbalanced":
                        advantages[board.turn, int(row["white_cp"]) > 0] += 1
            categories = ("opening", "quiet", "tactical", "endgame", "imbalanced")
            self.assertEqual(
                groups, {(c, t): size for c in categories for t in chess.COLORS}
            )
            if name == "positions":
                self.assertEqual(
                    advantages, {(t, s): 50 for t in chess.COLORS for s in chess.COLORS}
                )

    def test_paired_draws(self):
        rows = [{"category": "opening", "fen": chess.STARTING_FEN}] * 3
        # Resampling individual games would give spurious uncertainty here.
        result = summarize(np.array([[0, 1], [0, 1], [0.5, 0.5]]), rows)
        self.assertEqual(result["ci95"], [50, 50])
        self.assertEqual(result["pairs"]["tied"], 3)
        self.assertEqual(result["white"]["wins"], 2)
        self.assertEqual(result["black"]["losses"], 2)

    def test_budget(self):
        self.assertTrue(valid_nodes(50000, 50000, 0, False))
        self.assertTrue(valid_nodes(81, 50000, 40, False))
        self.assertTrue(valid_nodes(81, 50000, 2, True))
        self.assertFalse(valid_nodes(81, 50000, 2, False))
        self.assertFalse(valid_nodes(50001, 50000, 40, True))
        self.assertFalse(valid_nodes(None, 50000, 2, True))


if __name__ == "__main__":
    unittest.main()
