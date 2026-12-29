# ACE - A Chess Engine · V5 (AI-assisted)

V5 builds on [ACE V4](../V4/README.md). Arnav is developing
this version with AI assistance from OpenAI Codex, including code changes,
tests, and documentation. The original V1 through V4 sources remain in
their own directories.

## Project layout

| Path | Contents |
| --- | --- |
| [src/](src/) | C++ engine, board representation, move generation, search and UCI |
| [src/eval/](src/eval/) | PeSTO, neural interface and [inference code](src/eval/neural/) |
| [models/](models/) | Verified FP32 and Q16 exports embedded at build time |
| [cmake/](cmake/) | Build helpers for model verification and embedding |
| [tuning/](tuning/) | Engine profiles and parameter sweeps |
| [bench/](bench/) | Search probes, [paired matches](bench/paired/) and historical results |
| [tests/](tests/) | C++ regression tests and Python integration tests |
| `build/` | Local builds, generated includes and experiment output, ignored by Git |

## Build

Run these commands from V5 with CMake 3.20 or newer and a C++20 compiler.

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
```

Release builds use full LTO on supported Clang toolchains and CMake's
interprocedural optimization on other supported compilers. With full LTO,
V5 sets LLVM's inlining threshold to 500 when both Clang and the linker
support it. Configure with `-DACE_LTO=OFF` to disable both settings.

Run `./build/release/bench` to search the original V3 benchmark positions. For a
fixed-depth comparison, run `./build/release/bench 7`. It prints CSV rows for the
seven positions in suite order, using a fresh engine for each. Node counts
include negamax and quiescence calls across all iterations and retries.
Times cover search only. The command fails if a search stops short.

Run `ctest --test-dir build/release --output-on-failure` to check move generation,
board restoration, search, evaluation, profiles and UCI behavior.

## Play

Start `./build/release/ace` for the UCI command loop. For a quick check, enter
these commands one per line.

```text
uci
isready
position startpos moves e2e4
go depth 4
quit
```

## Engine profiles

Run `build/release/ace --list-params` for the current default values and inclusive
bounds as CSV. Start the UCI engine with `build/release/ace --params profile.cfg`.
Without a profile V5 uses run 077 Search Q16 and enables null-move pruning.
Each line overrides one integer. Blank lines and # comments are allowed.
Unknown names, duplicates, invalid numbers and unsafe combinations fail at startup.

```ini
# Example experiment
null_move=1
null_min_depth=4
null_reduction=3
aspiration=150
```

- Switches take 0 or 1. The null reduction includes the pass and cannot exceed
  the minimum depth. The original check, mate and stalemate guards stay active.
- Quiescence uses static exchange evaluation (SEE) to skip regular captures
  that lose material on the destination square. Checks, evasions, promotions,
  en passant and explicit mate searches are exempt. Set `qsee=0` to disable
  this pruning.
- The main search orders regular captures by exchange safety by default.
  With default scores, safe captures precede killers and losing
  captures follow quiet moves with positive history. The priority move stays
  first. Set `see_order=0` to disable this ordering independently of `qsee`.
- Late move reductions are on by default. Starting at the fourth legal
  move (`lmr_first_move=4`), probe quiet moves one ply shallower
  (`lmr_reduction=1`). At depth 2 the probe goes directly to quiescence.
  A probe that beats alpha gets a normal-depth search. Captures, promotions,
  checks, evasions and explicit mate searches are exempt. Legal move counts
  include tactical moves. Reductions also apply at the root. Set `lmr=0`
  to disable them.
- From the twelfth legal move (`lmr_extra_move=12`), the default reduction
  increases to two plies when at least four plies remain (`lmr_extra_depth=4`).
  Set `lmr_extra_move=0` to keep the one-ply reduction throughout. Otherwise,
  `lmr_extra_move` must be at least `lmr_first_move`.
- An aspiration value of 0 uses full windows. Otherwise depth 2 uses the
  configured half-width. Later depths divide it by depth when decay is on,
  subject to the floor. All widths and evaluation weights are in centipawns.
- Killer ordering and history rewards have separate switches. The recent
  move slots still suppress duplicate history rewards when ordering is off.
  The quiet cap also shifts the capture base. Ordering scores use separate units.
- TT buckets and the clock polling interval are powers of two specified by
  `tt_bits` and `poll_bits`. Each TT bucket holds two entries. The default
  16 bits allocate about 3 MiB on first use. Clock reserves are capped by
  both `reserve_percent` and `reserve_ms`.
- `mg_knight` is a middlegame material value. `eg_knight_c3` is an endgame
  square bonus from White's perspective. Black mirrors the rank. Each
  engine builds its own signed lookup tables from its profile.

C++ callers can construct `Engine` with a `Parameters` value or the result of
`Parameters::load(path)`. The engine keeps a validated copy across position loads.

## Neural evaluator

V5 plays with **run 077 Search Q16** by default. Run `build/release/ace --params tuning/pesto.cfg`
to use PeSTO. The profile controls static probes, quiescence and the null-move
evaluation guard together. Material, square and phase settings apply only to PeSTO.

| Evaluator | Profile | `neural_eval` |
| --- | --- | ---: |
| Run 077 Search Q16, 128 units (default) | [q16-128.cfg](tuning/q16-128.cfg) | 6 |
| E447 Q16, 64 units | [q16.cfg](tuning/q16.cfg) | 5 |
| E447 FP32 | [447.cfg](tuning/447.cfg) | 4 |
| M4 E208 | [208.cfg](tuning/208.cfg) | 3 |
| PeSTO | [pesto.cfg](tuning/pesto.cfg) | 0 |
| Run 041 | [neural.cfg](tuning/neural.cfg) | 1 |
| Run 044 | [044.cfg](tuning/044.cfg) | 2 |

Use `--params tuning/044.cfg` or `neural_eval=2` to select
[run 044](models/run044.f32), epoch 233 of the 256-epoch run. It adds
four Leaky ReLU units (negative slope 0.01) before the linear output.
The checkpoint comes from `model_history/044-quiet-64x4-256/best.npz`.

[Epoch 447](models/epoch447.f32) is the best validation checkpoint from
`model_history/059-depth6-plateau/best.npz`. Training continued from E208
using depth-6 scores from ACE with E208. Use `--params tuning/447.cfg` to
run the original FP32 network.

[Run 077 Search](models/run077_search.aceq) continues from [run 064 E63](models/run064.aceq)
with the same 772 → 128 → 4 → 1 architecture. It trained for 16 more epochs on
100,000 positions from E63 self-play. The targets use depth-7 search scores
only, with no weight on game outcomes. In a 2,000-game confirmation match at
25 ms per move, it scored 52.45% against E63 across 1,000 starts played
with both colors (paired 95% interval 51.05%–53.85%).

Both run 077 and [E447 Q16](models/epoch447.aceq) use
16-bit weights and incremental sums, 32-bit dot products and a 64-bit
fixed-point output. The ARM64 NEON path and portable scalar path round at
the same steps. Search updates only changed piece rows and applies castling
rights separately. Integer sums stay exact across repeated updates.

Use `--params tuning/208.cfg` or `neural_eval=3` for
[epoch 208](models/epoch208.f32) of run 047's depth-4 continuation.
Select the endpoint `model_history/053-depth4-208/epoch-208.npz`.
That directory's `best.npz` is a different checkpoint (epoch 205).

E208, E447 and run 077 use 772 inputs describing 12 piece planes and four castling rights
from the mover's perspective. For Black, V5 reflects the ranks and
swaps colors and rights. It returns the final score from White's
perspective. E208 and E447 have 64 and 4 hidden units. Run 077 has 128 and 4.

The original neural profile selects [run 041](models/huber100.f32) from static-eval-nn
V2 (`model_history/041-full-quiet-lichess/best.npz`, epoch 64, paired Huber 100 cp).
Training started from random weights. ACE V4 with PeSTO supplied
depth-2 targets for 7,058,916 quiet boards from Lichess games and their
material variants. Run 041 uses
389 signed inputs, 64 squared clipped ReLU units and a linear
output. The engine rounds the full score to the nearest White centipawn.
The build verifies that every possible output stays below the mate range.
Inference uses only C++. Runs 041 and 044 use precomputed signed piece rows.
E208, E447 and run 077 use separate rows for each color.
On ARM64, NEON vectorizes run 041's output layer and the other three
FP32 networks' squared clipped activations and four second-layer dot products.
If vector reduction could affect centipawn rounding, the engine repeats
the sums in the original order.
Neural search caches 8,192 evaluations per engine and checks the full set
of inputs on every hit. PeSTO search leaves that cache unallocated.

See [model exports](models/README.md) for checkpoint paths, layout and export commands.

## Playing strength

The optimized Run 077 Search build scored **2,586 Elo** in a local match
at 100 ms per move (paired 95% interval 2,567–2,604). Each engine ran one
search thread on an Apple M5 Pro without an opening book. The estimate
uses fixed CCRL Blitz ratings. Browser speed depends on the device, and
human ratings use a different scale.

A 500-game screen selected the two closest opponents. Each played both
colors from 250 separate confirmation positions. ACE scored 61.4% across
these 1,000 games. The interval resamples complete starts with both colors
and opponents together. It excludes uncertainty in the opponent ratings.

| Opponent | Anchor | ACE wins | Draws | ACE losses |
| --- | ---: | ---: | ---: | ---: |
| Blunder 7.1.0 | 2,387 | 272 | 135 | 93 |
| Weiss 0.8 | 2,607 | 213 | 123 | 164 |

Against the same opponents on the same starts, the gain over [V4.1](../V4/README.md#playing-strength)
was 77 Elo (paired 95% interval +52 to +102). This includes both engine and
network changes. The SHA-256 of the rated native executable is
`183838a1ebccf9f06e3c8f76a854e35ae1db230069003ac41edac7b1f79713db`.

## Automated tuning

See the [tuning guide](tuning/README.md) for a runnable grid search, PeSTO
fitting, held-out measurements and paired games. The tools save candidate
profiles separately and never edit the engine's defaults.

## Paired evaluator benchmark

The [paired benchmark](bench/paired/README.md) plays both colors from 1,000
fixed positions at equal depth, nodes or time and reports scores by position
type. Another 250 positions are reserved for confirmation.
