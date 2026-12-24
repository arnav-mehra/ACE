"""Fit PeSTO material and square offsets using sparse ridge regression."""

from collections import defaultdict
import math

import chess


def features(fen, base):
    """Linear terms of the tapered evaluation before C++ integer truncation."""
    board = chess.Board(fen)
    if not board.is_valid():
        raise ValueError(f"Invalid fitting position: {fen}")
    pieces = board.piece_map()
    phase = sum(base["phase_" + chess.piece_name(p.piece_type)] for p in pieces.values())
    middle = min(phase, base["phase_max"]) / base["phase_max"]
    values = defaultdict(float)
    for square, piece in pieces.items():
        if not piece.color:
            square = chess.square_mirror(square)
        for prefix, weight in (("mg_", middle), ("eg_", 1 - middle)):
            name = prefix + chess.piece_name(piece.piece_type)
            sign = 1 if piece.color else -1
            if piece.piece_type != chess.KING:
                values[name] += sign * weight
            values[name + "_" + chess.square_name(square)] += sign * weight
    return {k: v for k, v in values.items() if v}


def fit(rows, base, schema, penalties):
    # Penalize distance from the supplied profile, so rare or unseen squares
    # stay near their original values. Never derive features from the holdout.
    columns = defaultdict(list)
    residuals = []
    for i, row in enumerate(rows):
        terms = features(row["fen"], base)
        residuals.append(row["white_cp"] - sum(v * base[k] for k, v in terms.items()))
        for key, x in terms.items():
            columns[key].append((i, x))

    norms = {k: sum(x * x for _, x in col) for k, col in columns.items()}
    for penalty in penalties:
        if not math.isfinite(penalty) or penalty <= 0:
            raise ValueError("Ridge penalties must be positive and finite")
        errors = residuals.copy()
        offsets = dict.fromkeys(columns, 0.0)
        for _ in range(30):
            change = 0
            for key, col in columns.items():
                old = offsets[key]
                gradient = sum(x * errors[i] for i, x in col) - penalty * old
                step = gradient / (norms[key] + penalty)
                low = int(schema[key]["min"]) - base[key]
                high = int(schema[key]["max"]) - base[key]
                offsets[key] = max(low, min(high, old + step))
                delta = offsets[key] - old
                change = max(change, abs(delta))
                for i, x in col:
                    errors[i] -= x * delta
            if change < 0.01:
                break
        yield {key: base[key] + round(value) for key, value in offsets.items()}
