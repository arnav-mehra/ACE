# V5 tuning

Run the commands below from V5. Use a release build for measurements. Python
3.9+ and the standard library are sufficient for grid searches. PeSTO fitting
and games also need the Python `chess` package (`python3 -m pip install chess`).

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
build/release/ace --list-params
python3 tuning/tune.py --vary aspiration=100,200,300 --vary null_margin=0,50 \
  --depth 4 --objective nodes --max-loss 0.5 --repeats 3 --out build/sweep
build/release/ace --params build/sweep/selected.cfg
```

The last command starts the UCI engine with the selected settings. Omit
`--params` to play with stock V5. Supply `--probe path/to/tune_probe`
to use a different build directory. Use a fresh output path for every run.

V5 already searches increasing depths and tries the last best move first
(`previous_best=1`). Add `root_node_order=1` to a profile to try the other
root moves in descending order of nodes searched at the last completed
depth. Ties retain the usual move order. Counts include re-searches and
reset on each new search. This experiment is off by default. To measure
it on the same positions, use `--vary root_node_order=0,1 --objective nodes`.

## Aspiration windows

Keep the default shrinking window. Depth 1 uses a full search window. Depth 2
uses ±300 cp around the previous score, then the half-width is 300 divided
by depth, rounded down with a 1 cp floor. A score at either boundary or
outside the window triggers a full-window retry. Use `aspiration=0` for a
full window at every depth.

The [fixed ±125 cp profile](aspiration125.cfg) is an opt-in comparison.
Run `build/release/ace --params tuning/aspiration125.cfg` to play it.
Both profiles use the same evaluator and pruning settings.

At revision `b39715f`, we used M4 E208 to screen 40 settings on the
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
2. The baseline is V5's compiled defaults or `--base profile.cfg`. Each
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
the run 077 Search Q16 default. Weight fitting requires a PeSTO baseline. For each positive ridge penalty, the fitter uses bounded
coordinate descent on training positions to minimize squared error plus a
penalty on changes to the baseline weights. Larger penalties keep weights
nearer their starting values. Material and reachable square weights are fit
together with fixed phase coefficients and mirrored ranks. Unseen features
retain their starting values. The C++ engine scores each rounded profile
using the requested objective and depth.

`--check` measures one existing profile on the same validation split without
reselecting. Adding `--pairs N` runs the selected candidate against baseline
at the given search depth with colors reversed. This requires the matching
`ace` binary beside the probe. Identical profiles skip self-play. The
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

## Adaptive time management

Run a paired clock match with both profiles sharing the same V5 binary.

```sh
python3 tuning/match.py --base tuning/legacy-clock.cfg --candidate tuning/adaptive.cfg --clock-ms 3600 40 \
  --openings bench/selfplay/openings.csv --pairs 2 --out build/clock-match
```

Both values are milliseconds. Use `--clock-ms 180000 2000` for 3+2 blitz.
The referee charges each UCI round trip to the moving side, checks for a
flag before adding the increment and records remaining clocks in the PGN.

V5 defaults to `adaptive_time=1` for UCI game clocks. Set `adaptive_time=0`
to restore the original allocation policy.
V5 immediately plays a sole legal reply. After each completed depth it
decides whether to start another iteration. The soft target is 65% of the
usual budget, 40% after two consecutive depths agree, or 95% after a move change.
A score drop of at least 50 cp from the previous depth takes precedence
and raises the target to 130%. Search stops at the earliest of 2.5 times
the usual budget, half the remaining clock or the configured reserve
boundary. Fixed move times, depth-only searches and node-only searches
retain their original limits.

Against the V5 binary from `1339d59`, the three-depth adaptive profile scored 96 wins,
62 draws and 42 losses (63.5%, paired bootstrap 95% interval 58.25–68.50%).
The local match used 3.6 seconds plus 40 ms per move. We played both colors
from the 50 positions in [openings.csv](../bench/selfplay/openings.csv)
and the first 50 in [additional-openings.csv](../bench/selfplay/additional-openings.csv).
Neither engine flagged. Four games were drawn at the 300-ply benchmark cap.
Mean completed depth on moves with a choice rose from 10.49 to 10.79.
The result applies to the accelerated clock. Full 3+2 strength remains unmeasured.

### Timing parameter trials

We compared 16 alternatives to the [three-depth profile](adaptive.cfg) over 2,800 local games,
reversing colors for each opening. Three finalists played 400 games each
on fresh opening pairs. The steadier profile scored 49.5%, the tighter
deadline profile scored 48.9%, and [two stable depths](stable-two.cfg)
scored 51.1%. The two-depth trial used 1.8 seconds plus 20 ms per move.
It finished 135–139–126 (wins, draws, losses), including 11 games drawn
at the 300-ply cap. Neither side flagged. Its paired 95% bootstrap interval
of 47.9–54.4% includes an even score. V5 now defaults to two stable depths.

To compare the current default with the previous one, use
`--base tuning/adaptive.cfg --candidate tuning/stable-two.cfg --clock-ms 1800 20`
with the match runner.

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
