"""Reproduce the fixed-point E447 export from the versioned FP32 checkpoint."""

from pathlib import Path

import numpy as np


def upper_bound(rows):
    # At most one piece per square. Empty squares and each right are optional.
    pieces = rows[:768].reshape(12, 64, 64)
    return pieces.max(axis=0).clip(min=0).sum(axis=0) + rows[768:772].clip(min=0).sum(axis=0) + rows[772]


def rounded(values):
    return np.rint(values).astype(np.int64)


def export(model):
    weights = np.fromfile(model, dtype=">f4").astype(np.float64)
    layers = weights[:-9].reshape(777, 64)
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
    scales = np.minimum(
        32767 / np.abs(second).max(axis=1),
        (2**31 - 1_000_000) / (peak * (np.abs(second).sum(axis=1) + np.abs(bias))),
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
        raise ValueError("Static output overlaps the mate score range")

    data = bytearray(b"ACEQ" + bytes([1, 64, 16, 16, shift]))
    for values, dtype in [(features, "<i2"), (normalize, "<i2"), (matrix, "<i2"),
                          (offset, "<i4"), (factor, "<i4"), ([intercept], "<i8")]:
        packed = np.asarray(values, dtype=dtype)
        if not np.array_equal(packed, values):
            raise ValueError(f"Parameter exceeds {dtype}")
        data.extend(packed.tobytes())
    return data


if __name__ == "__main__":
    source = Path(__file__).with_name("epoch447.f32")
    source.with_suffix(".aceq").write_bytes(export(source))
