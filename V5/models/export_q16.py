"""Export a mover-relative 64x4 or 128x4 network to ACEQ."""

import argparse
import json
from itertools import product
from pathlib import Path

import numpy as np


def upper_bound(rows):
    # At most one piece per square. Empty squares and each right are optional.
    pieces = rows[:768].reshape(12, 64, -1)
    return pieces.max(axis=0).clip(min=0).sum(axis=0) + rows[768:772].clip(min=0).sum(axis=0) + rows[772]


def rounded(values):
    return np.rint(values).astype(np.int64)


def output_bounds(matrix, offset, factor, intercept, peak):
    """Bound the signed output before the final shift for all shared activations."""
    # Work in hundredths, since the ideal leaky ReLU is max(v, v/100).
    # Use Python integers: multiplying the Q42 output by 100 can exceed int64.
    weights = matrix.tolist()
    biases = offset.tolist()

    def upper(sign):
        factors = [sign * int(f) for f in factor]
        # Rounded negative activations can differ by at most half a unit.
        margin = 50 * sum(abs(f) for f in factors)
        # A positive factor needs the max over both slopes. A negative factor
        # reverses the inequality, so either branch alone is an upper bound.
        choices = [(1, 100) if f > 0 else (1,) for f in factors]
        bounds = []
        for slopes in product(*choices):
            coefficients = [s * f for s, f in zip(slopes, factors)]
            total = 100 * sign * int(intercept) + margin
            total += sum(c * b for c, b in zip(coefficients, biases))
            # Combine coefficients before maximizing over the shared [0, peak]
            # inputs. Different hidden units cannot choose different inputs.
            for column in zip(*weights):
                total += int(peak) * max(0, sum(c * w for c, w in zip(coefficients, column)))
            bounds.append(total)
        return (max(bounds) + 99) // 100

    return -upper(-1), upper(1)


def checkpoint_weights(path):
    with np.load(path) as model:
        meta = json.loads(model["metadata"].item())
        width = meta["width"]
        parts = [model["A0"].T, model["b0"], model["A1"], model["b1"], model["A2"], model["b2"]]
        if (meta["encoding"] != "mover-772-v2" or meta["target"] != "0.9 * mover_cp / 100"
                or list(model["activations"]) != ["squared_clipped_relu", "leaky_relu", "identity"]
                or [p.shape for p in parts] != [(772, width), (width, 1), (4, width), (4, 1), (1, 4), (1, 1)]):
            raise ValueError("Incompatible mover checkpoint")
        return np.concatenate([p.ravel() for p in parts]).astype(np.float32)


def export(model):
    model = Path(model)
    raw = checkpoint_weights(model) if model.suffix == ".npz" else np.fromfile(model, dtype=">f4")
    weights = raw.astype(np.float64)
    width, extra = divmod(len(weights) - 9, 777)
    if extra or width not in (64, 128) or not np.isfinite(weights).all():
        raise ValueError("Expected finite 64x4 or 128x4 weights")
    layers = weights[:-9].reshape(777, width)
    first, second = layers[:773], layers[773:]
    bias = weights[-9:-5]

    # Normalize each accumulator into Q15 with a multiply and an 8-bit shift.
    # Leave headroom for rounding the individual feature weights.
    bound = np.maximum(upper_bound(first), upper_bound(-first))
    normalize = np.ceil(2**23 * bound / 32730).astype(np.int64)
    if normalize.min() <= 0 or normalize.max() > 32767:
        raise ValueError("Invalid feature scale")
    features = rounded(first * (2**23 / normalize))
    if max(upper_bound(features).max(), upper_bound(-features).max()) > 32767:
        raise ValueError("Feature sum exceeds INT16")

    # Squared activations range from 0 to 16384. Bound every partial dot
    # product, including the bias and the rounding term for leaky ReLU.
    peak = 16384
    headroom = max(1_000_000, peak * (width // 2 + 1))
    scales = np.minimum(
        32767 / np.abs(second).max(axis=1),
        (2**31 - headroom) / (peak * (np.abs(second).sum(axis=1) + np.abs(bias))),
    )
    matrix = rounded(second * scales[:, None])
    offset = rounded(bias * scales * peak)
    dot_bound = np.abs(offset) + peak * np.abs(matrix).sum(axis=1)
    if dot_bound.max() + 50 >= 2**31:
        raise ValueError("Hidden layer exceeds INT32")

    # Combine the last layer and the conversion to centipawns.
    shift = 42
    unit = (100 / 0.9) * 2**shift
    factor = rounded(weights[-5:-1] * unit / (scales * peak))
    intercept = round(float(weights[-1]) * unit)
    total = sum(int(a) * abs(int(b)) for a, b in zip(dot_bound, factor))
    rounding = 1 << (shift - 1)
    if abs(intercept) + total + rounding >= 2**63:
        raise ValueError("Output exceeds INT64")

    def activate(values):
        return np.where(values >= 0, values, -((-values + 50) // 100))

    lo = activate(offset + peak * matrix.clip(max=0).sum(axis=1)) * factor
    hi = activate(offset + peak * matrix.clip(min=0).sum(axis=1)) * factor
    lower = intercept + int(np.minimum(lo, hi).sum())
    upper = intercept + int(np.maximum(lo, hi).sum())
    if (max(abs(lower), abs(upper)) + rounding) >> shift >= 31000:
        # Independent extrema can be mutually exclusive. Try a joint bound
        # before rejecting the model, retaining the same mate-score threshold.
        lower, upper = output_bounds(matrix, offset, factor, intercept, peak)
        if (max(abs(lower), abs(upper)) + rounding) >> shift >= 31000:
            raise ValueError("Static output overlaps the mate score range")

    data = bytearray(b"ACEQ" + bytes([1, width, 16, 16, shift]))
    for values, dtype in [(features, "<i2"), (normalize, "<i2"), (matrix, "<i2"),
                          (offset, "<i4"), (factor, "<i4"), ([intercept], "<i8")]:
        packed = np.asarray(values, dtype=dtype)
        if not np.array_equal(packed, values):
            raise ValueError(f"Parameter exceeds {dtype}")
        data.extend(packed.tobytes())
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, nargs="?", default=Path(__file__).with_name("epoch447.f32"))
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    (args.out or args.source.with_suffix(".aceq")).write_bytes(export(args.source))
