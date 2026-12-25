# MyChess V4 self-play

## Neural baseline · Run 041

The neural profile embeds epoch 64 of run 041. Its training set contained
7,058,916 quiet positions including material variants, labeled independently
by V4 PeSTO at depth 2. The release build matched all 10,000 rounded test
predictions and reproduced the experimental build's 306 game records.

At depth 5 the network scored 147 wins, 51 draws and 108 losses against
PeSTO (56.4%). Both engines played each opening as White and Black. The
95% bootstrap interval across opening pairs was 51.3–61.4%. The original
50 openings gave 54.0% and the [additional 103](additional-openings.csv)
gave 57.5%. Run 037 scored 47.7% across the same 153 openings.

## Run 037 with optimized inference

We kept the same checkpoint, search settings, opening order and paired
match protocol. On Apple M5 Pro, V4 commit `c97f346` precomputes signed
feature rows and uses ARM64 NEON for the output layer. It falls back to
the original summation order near rounding boundaries. Each neural
searcher allocates a 544 KiB score cache on first use. A lookup compares
the full piece placement, castling rights and side to move.

| Measurement | Before | Optimized | Less time |
|---|---:|---:|---:|
| Uncached inference per board | 77.09 ns | 53.02 ns | 31.2% |
| Depth 5 across 50 opening positions | 199.53 ms | 162.32 ms | 18.6% |
| Neural move during depth-5 play | 6.66 ms | 6.07 ms | 8.8% |

The first row uses the median of 21 batches of ten passes over 3,790
parsed boards. The second uses the median of six passes through
`tune_probe 5 tuning/neural.cfg`, summing engine time across the 50 FENs
in `openings.csv`. We alternated binary order for both comparisons.
The third row averages UCI round trips over all 6,231 neural moves
in the depth-5 games. PeSTO averaged 5.18 ms in the new match.

All 1,007,778 static scores matched the previous release. Depth-5 moves,
scores and node counts matched on all 50 openings. The 100 depth-5 PGNs
were identical. We replayed both sets of games to check legality, endings
and results.

| Limit | Neural wins | Draws | PeSTO wins | Neural score | Pairs won / tied / lost |
|---|---:|---:|---:|---:|---:|
| Depth 5 | 42 | 13 | 45 | 48.5% | 14 / 21 / 15 |
| 25 ms per move | 36 | 11 | 53 | 41.5% | 10 / 21 / 19 |

At 25 ms per move the optimized network averaged depth 6.50 and PeSTO
6.57. The timed score rose by one percentage point. A paired bootstrap
of the change over 50 openings gave a 95% interval of −10 to +12 points.
This sample does not establish an improvement in playing strength.

## Before optimization · Run 037

The optional evaluator used epoch 58 of V2 run 037. Training used one
million boards from V4 self-play, random continuations and material
variants scored by V4 PeSTO at depth 2. We removed the ±1,000 cp output
cap. The release build at `5a6a9ef` agreed with all 3,790 rounded NumPy
test predictions, including 157 beyond the old limit.

Each limit used all [50 held-out openings](openings.csv) twice with
colors reversed. Five pairs ran in parallel. We checked the moves
and final results of every game by replaying the PGNs.

| Limit | Neural wins | Draws | PeSTO wins | Neural score | Pairs won / tied / lost |
|---|---:|---:|---:|---:|---:|
| Depth 5 | 42 | 13 | 45 | 48.5% | 14 / 21 / 15 |
| 25 ms per move | 35 | 11 | 54 | 40.5% | 8 / 24 / 18 |

Draws count for half a point. Resampling whole pairs 10,000 times
gave 95% score intervals of 40–57% and 32.5–48% respectively. At depth 5,
the network averaged 6.66 ms per UCI move and PeSTO 5.08 ms. Both
completed depth 5 except for early mates. At 25 ms per move the network
averaged depth 6.29 and PeSTO 6.48. PeSTO was the default for this experiment.

## Historical capped profile · Run 030

We generated all positions from the starting board using V4 PeSTO
at depth 3 with random moves for variety. The teacher was built from
`e6b8ca0`. We trained the V2 network from scratch for 200 epochs on
31,964 pairs of quiet positions. Each pair contains an original board
and a material change. The loss scores both predictions and their
difference. The neural profile used the final checkpoint. PeSTO was
the default for this match.

### Results

Each limit used the [same 50 openings](openings.csv) twice with colors
reversed. The openings came from separate games, had both queens and at
least 28 pieces, and scored within ±50 cp at depth 3. Run 037 reused
these openings. Its weights and output handling both changed.

| Limit | Network wins | Draws | PeSTO wins | Network score |
|---|---:|---:|---:|---:|
| Depth 5 | 21 | 12 | 67 | 27% |
| 25 ms per move | 13 | 12 | 75 | 19% |

A draw counts for half a point. We ran five pairs in parallel on an
Apple M5 Pro and replayed every game to check legality and results.
Depth-5 games completed the requested depth except for early mates.
At 25 ms per move the network averaged depth 6.21 and PeSTO 6.53.

The C++ network agreed with the rounded Python predictions on 71,704
of 71,706 boards. Two differed by 1 cp at rounding boundaries. We also
checked that the release build reproduced the candidate's depth-5 move,
score and node count on each opening.

## Replay

From V4 with the Python chess package installed, run the following
against a release build. The candidate is the neural engine.

```sh
cat bench/selfplay/openings.csv > build/run041-openings.csv
tail -n +2 bench/selfplay/additional-openings.csv >> build/run041-openings.csv
python3 tuning/match.py --engine build/release/mychess --base tuning/pesto.cfg --candidate tuning/neural.cfg \
  --openings build/run041-openings.csv --depth 5 --out build/run041-depth5
```

For the historical 50-opening matches use `bench/selfplay/openings.csv`
alone. Use revision `b1cc6e1` for optimized 037, `870f4d4` for original
037 or `4f99370` for 030. For the timed tests replace `--depth 5` with
`--movetime-ms 25` and use a fresh output directory. Timing varies with load.
