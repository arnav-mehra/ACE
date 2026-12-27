# V4 model exports

CMake verifies these big-endian FP32 files against the digests in
[EmbedNetworks.cmake](../cmake/EmbedNetworks.cmake) and generates C++ includes
inside the build directory. The executable needs no model files at runtime.

| Export | Source in static-eval-nn/V2/model_history | Inputs |
| --- | --- | --- |
| `epoch447.f32` (default) | `059-depth6-plateau/best.npz` | 772 mover-relative |
| `epoch208.f32` (M4 E208) | `053-depth4-208/epoch-208.npz` | 772 mover-relative |
| `run044.f32` | `044-quiet-64x4-256/best.npz` | 389 signed |
| `huber100.f32` | `041-full-quiet-lichess/best.npz` | 389 signed |

To reproduce all four weight files from the original NumPy checkpoints, run this
from V4 with the two repositories side by side. The first layer uses input-major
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
