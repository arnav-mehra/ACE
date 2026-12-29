# V5 model exports

CMake verifies the model files against the digests in
[EmbedNetworks.cmake](../cmake/EmbedNetworks.cmake) and generates C++ includes
inside the build directory. The executable needs no model files at runtime.

| Export | Source in static-eval-nn/V2/model_history | Inputs |
| --- | --- | --- |
| `run077_search.aceq` (default) | `077-selfplay-results/Search.npz` | 772 mover-relative |
| `run064.aceq` (reference only) | `064-full-depth8-e276-128/best.npz` | 772 mover-relative |
| `epoch447.aceq` | Q16 export of `epoch447.f32` | 772 mover-relative |
| `epoch447.f32` | `059-depth6-plateau/best.npz` | 772 mover-relative |
| `epoch208.f32` (M4 E208) | `053-depth4-208/epoch-208.npz` | 772 mover-relative |
| `run044.f32` | `044-quiet-64x4-256/best.npz` | 389 signed |
| `huber100.f32` | `041-full-quiet-lichess/best.npz` | 389 signed |

## Q16

From V5 with NumPy and the two repositories side by side, regenerate
the [run 077 Search default](run077_search.aceq) and [64-unit E447](epoch447.aceq).

```sh
python3 models/export_q16.py ../../static-eval-nn/V2/model_history/077-selfplay-results/Search.npz --out models/run077_search.aceq
python3 models/export_q16.py
```

The exporter bounds every intermediate sum
and checks the final score against the engine’s mate range. The checked-in
export allows a C++ build without Python.

The nine-byte header contains `ACEQ`, format version 1, width 64 or 128, two
16-bit precision fields and the final shift (42). Little-endian signed
arrays follow in inference order. The 772 input rows, first bias, per-unit
normalization factors and four hidden weight rows use 16 bits. The four
offsets and four output multipliers use 32 bits. The intercept uses 64 bits.

## FP32

To reproduce all four big-endian FP32 files from the original NumPy checkpoints, run this
from V5 with the two repositories side by side. The first layer uses input-major
order. Later layers use one row per output. CMake checks each export hash.

```python
import numpy as np

for checkpoint, name in [
    ("041-full-quiet-lichess/best.npz", "huber100"),
    ("044-quiet-64x4-256/best.npz", "run044"),
    ("053-depth4-208/epoch-208.npz", "epoch208"),
    ("059-depth6-plateau/best.npz", "epoch447"),
]:
    with np.load(f"../../static-eval-nn/V2/model_history/{checkpoint}") as model:
        parts = [model["A0"].T, model["b0"], model["A1"], model["b1"]]
        if "A2" in model:
            parts.extend([model["A2"], model["b2"]])
        weights = np.concatenate([part.ravel() for part in parts])
        weights.astype(">f4").tofile(f"models/{name}.f32")
```
