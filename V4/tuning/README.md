# V4 tuning

Run the commands below from V4. Use a release build for measurements. Python
3.9+ and the standard library are sufficient for grid searches. PeSTO fitting
and games also need the Python `chess` package (`python3 -m pip install chess`).

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
build/release/mychess --list-params
python3 tuning/tune.py --vary aspiration=100,200,300 --vary null_margin=0,50 \
  --depth 4 --objective nodes --max-loss 0.5 --repeats 3 --out build/sweep
build/release/mychess --params build/sweep/selected.cfg
```

The last command starts the UCI engine with the selected settings. Omit
`--params` to play with stock V4. Supply `--probe path/to/tune_probe`
to use a different build directory. Use a fresh output path for every run.

V4 already searches increasing depths and tries the last best move first
(`previous_best=1`). Add `root_node_order=1` to a profile to try the other
root moves in descending order of nodes searched at the last completed
depth. Ties retain the usual move order. Counts include re-searches and
reset on each new search. This experiment is off by default. To measure
it on the same positions, use `--vary root_node_order=0,1 --objective nodes`.

## Aspiration windows with M4 E208

Keep the default shrinking window. Depth 1 uses a full search window. Depth 2
uses ±300 cp around the previous score, then the half-width is 300 divided
by depth, rounded down with a 1 cp floor. A score at either boundary or
outside the window triggers a full-window retry. Use `aspiration=0` for a
full window at every depth.

The [fixed ±125 cp profile](aspiration125.cfg) is an opt-in comparison.
Run `build/release/mychess --params tuning/aspiration125.cfg` to play it.
Both profiles use the same evaluator and pruning settings.

At revision `b39715f`, we screened 40 settings on the
[development positions](../bench/paired/positions.csv) and ranked them by
mean percentage change in nodes at fixed depths. The best candidate, ±125 cp,
saved 1.49% on the screening sample. On 200 separate positions the wider
window at deeper depths saved retries but increased work in the initial search.

| Depth | Default retries | Fixed retries | Change in total nodes | Changed best moves |
| ---: | ---: | ---: | ---: | ---: |
| 5 | 12 | 9 | +0.41% | 0 |
| 6 | 20 | 11 | +0.26% | 1 |
| 7 | 27 | 13 | −0.07% | 1 |
| 8 | 38 | 15 | −0.15% | 1 |

Retries count all iterations through the given depth. Depth 8 was a follow-up
check. We selected the candidate on depths 5–7 before examining validation
or game results.

With 25 ms per move, the fixed profile scored 332 wins, 347 draws and 321
losses against the default. Its 50.55% score had a paired 95% interval of
49.00–52.05%. Both sides played both colors from each of the remaining 500
positions. They chose the same first move on 493 starts and averaged the
same completed depth there. The match did not establish a strength gain.

## How selection works

1. The tuner sorts and shuffles distinct positions using seed 42 and reserves
   20% for validation. Keep `--data`, `--seed` and `--holdout` unchanged when
   checking a saved profile. Positions with the same first four FEN fields
   are rejected as duplicates. Use separate games or opening families when
   preparing data to avoid closely related positions across splits.
2. The baseline is V4's compiled defaults or `--base profile.cfg`. Each
   repeated `--vary` argument adds an axis to a Cartesian product with a
   maximum of 4,096 combinations. All combinations must be valid. For
   example, use `--vary null_min_depth=4 --vary null_reduction=2,3,4`.
   Clock parameters are excluded from fixed-depth grids.
3. Only training results determine the winner. The objective is minimum
   mean absolute error in centipawns (`mae`), maximum exact move agreement
   (`matches`), fewest nodes (`nodes`), or lowest median suite time (`ms`).
   `--max-loss` is the allowed increase in training MAE relative to baseline,
   in centipawns, default 0. Baseline wins ties. Use multiple repeats for
   timing. Candidate order reverses each round. Non-timing results must
   agree across repeats.
4. Only the baseline and training winner run on the holdout. The tuner
   saves the training winner even if validation regresses. Inspect validation
   and play games before adopting anything. Repeatedly picking winners by
   holdout performance will overfit that set.

Each run saves the split FENs, replayable profiles, per-position validation
CSVs and `results.json` with settings, data and binary hashes, counts, scores
and individual timings. An empty profile means compiled defaults. Profiles
contain differences from the compiled defaults, including inherited overrides.
Use the same revision to replay them.

The C++ probe reloads each position with cleared search tables. Timing
excludes FEN parsing, process startup and transport. Earlier mate stops are
accepted and mate predictions on centipawn labels are counted separately
and included at their raw score magnitude. Inspect those outliers. Exact
move matches can miss equally good alternatives.

## Fit evaluation weights

```sh
python3 tuning/tune.py --data tuning/sample.csv --depth 0 \
  --base tuning/pesto.cfg --fit-eval 64 256 1024 --out build/fit
python3 tuning/tune.py --data tuning/sample.csv --depth 5 \
  --base tuning/pesto.cfg --check build/fit/selected.cfg --pairs 2 --out build/check
```

Use a larger dataset for serious fitting. Depth 0 measures the selected static
evaluator without searching. Use `--vary neural_eval=0` to compare PeSTO with
the M4 E208 default. Weight fitting requires a PeSTO baseline. For each positive ridge penalty, the fitter uses bounded
coordinate descent on training positions to minimize squared error plus a
penalty on changes to the baseline weights. Larger penalties keep weights
nearer their starting values. Material and reachable square weights are fit
together with fixed phase coefficients and mirrored ranks. Unseen features
retain their starting values. The C++ engine scores each rounded profile
using the requested objective and depth.

`--check` measures one existing profile on the same validation split without
reselecting. Adding `--pairs N` runs the selected candidate against baseline
at the given search depth with colors reversed. This requires the matching
`mychess` binary beside the probe. Identical profiles skip self-play. The
match openings must be distinct and outside the training split.

## Play a separate match

```sh
python3 tuning/match.py --candidate build/fit/selected.cfg \
  --movetime-ms 100 --pairs 8 --out build/timed-match
```

Use `--depth 5` instead of `--movetime-ms` for fixed-depth games. The default
is depth 4. Fixed move time bypasses the game clock allocation policy.
`--engine`, `--base` and `--openings` select the executable, opponent profile
and a CSV with a fen column. The first N openings are played twice. The
runner saves both profiles, a PGN and `match.json` with game and pair counts.
It checks moves with python-chess and takes draws on three occurrences or
100 halfmoves. An engine error aborts the run. Small matches are smoke tests.

## Data

The two bundled samples come from the [Lichess evaluation database](https://database.lichess.org/#evals)
under CC0. They include 128 positions within ±500 cp and eight separate
opening positions within ±25 cp. The samples use the first line of a
deepest available Stockfish evaluation at depth 30 or higher and at least
one million nodes. The original FENs omit game history and counters.

Custom reference CSVs need columns `fen`, `white_cp` and `bestmove`.
Give four or six FEN fields, integer scores from White's perspective and
standard UCI moves including promotion suffixes. Keep mate labels separate.
Extra columns such as reference depth and node count are ignored.
