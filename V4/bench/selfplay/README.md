# MyChess V4 self-play · Run 030

We generated all positions from the starting board using V4 PeSTO
at depth 3 with random moves for variety. The teacher was built from
`e6b8ca0`. We trained the V2 network from scratch for 200 epochs on
31,964 pairs of quiet positions. Each pair contains an original board
and a material change. The loss scores both predictions and their
difference. The neural profile uses the final checkpoint. The default
profile retains PeSTO.

## Results

Each limit used the [same 50 openings](openings.csv) twice with colors
reversed. The openings came from separate games, had both queens and at
least 28 pieces, and scored within ±50 cp at depth 3. These new openings
make direct comparisons with historical matches unreliable.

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
against a release build. Candidate is the neural engine. Timed results
can vary with load.

```sh
python3 tuning/match.py --engine build/release/mychess --candidate tuning/neural.cfg \
  --openings bench/selfplay/openings.csv --depth 5 --out build/run030-depth5
python3 tuning/match.py --engine build/release/mychess --candidate tuning/neural.cfg \
  --openings bench/selfplay/openings.csv --movetime-ms 25 --out build/run030-time25
```
