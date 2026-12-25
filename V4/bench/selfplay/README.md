# MyChess V4 self-play

## Uncapped neural profile · Run 037

The optional evaluator uses epoch 58 of V2 run 037. Training used one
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
averaged depth 6.29 and PeSTO 6.48. The default evaluator remains PeSTO.

## Historical capped profile · Run 030

We generated all positions from the starting board using V4 PeSTO
at depth 3 with random moves for variety. The teacher was built from
`e6b8ca0`. We trained the V2 network from scratch for 200 epochs on
31,964 pairs of quiet positions. Each pair contains an original board
and a material change. The loss scores both predictions and their
difference. The neural profile used the final checkpoint. The default
profile retains PeSTO.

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
against a release build. Candidate is the neural engine. The current
profile runs 037. To reproduce run 030, build commit `4f99370` instead. Timed results
can vary with load.

```sh
python3 tuning/match.py --engine build/release/mychess --candidate tuning/neural.cfg \
  --openings bench/selfplay/openings.csv --depth 5 --out build/run037-depth5
python3 tuning/match.py --engine build/release/mychess --candidate tuning/neural.cfg \
  --openings bench/selfplay/openings.csv --movetime-ms 25 --out build/run037-time25
```
