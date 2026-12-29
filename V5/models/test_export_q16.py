"""Run with python -m unittest discover -s models in a NumPy environment."""
from itertools import product
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import numpy as np

from export_q16 import export, output_bounds


class OutputBoundsTests(unittest.TestCase):
    def test_bounds_cover_shared_inputs_and_rounded_leaky_relu(self):
        rng = np.random.default_rng(64)
        grid = np.array(list(product(range(5), repeat=3)))
        for _ in range(100):
            matrix = rng.integers(-100, 101, size=(4, 3))
            offset = rng.integers(-100, 101, size=4)
            factors = rng.integers(-1000, 1001, size=4)
            bias = int(rng.integers(-5000, 5001))
            lo, hi = output_bounds(matrix, offset, factors, bias, 4)
            v = grid @ matrix.T + offset
            y = np.where(v >= 0, v, -((-v + 50) // 100)) @ factors + bias
            self.assertLessEqual(lo, int(y.min()))
            self.assertGreaterEqual(hi, int(y.max()))

    def test_opposing_slopes_and_mate_rejection(self):
        # The first two units cannot both be positive at the same time.
        matrix = np.array([[1], [-1], [0], [0]])
        lo, hi = output_bounds(matrix, np.array([-20000, 20000, 0, 0]),
                               np.array([1, 1, 0, 0]), 0, 40000)
        self.assertGreater(lo, -31000)
        self.assertLess(hi, 31000)
        # The old formats keep the same bytes. An unsafe final bias must
        # still fail even with the tighter bound.
        source = Path(__file__).with_name("epoch447.f32")
        self.assertEqual(export(source), source.with_suffix(".aceq").read_bytes())
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "unsafe.f32"
            weights = np.fromfile(source, dtype=">f4")
            weights[-5:-1] = 0
            for bias in (300, -300):
                weights[-1] = bias
                weights.tofile(path)
                with self.assertRaisesRegex(ValueError, "mate score range"):
                    export(path)
