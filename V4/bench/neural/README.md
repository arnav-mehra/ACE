# Historical V2 runs 024, 028 and 029 against PeSTO in MyChess V4

For run 030, see the [separate V4 self-play benchmark](../selfplay/README.md).

## Run 029

At `265cb97`, the optional `tuning/neural.cfg` used V2 run 029 at epoch 199. The
network learned to predict both position scores and the score change
between two quiet positions differing by one piece. Stockfish 17.1
labeled both at depth 6. Run 028 was the same training setup without
the extra loss on score changes. Both used the same 59,861 training
pairs and the original 389 → 64 → 1 architecture.

Each row uses the [same 50 paired openings](openings.csv). Scores count
draws as half a point. We verified results and legal moves by replaying
all 400 games. PeSTO was the default for this experiment.

| Run | Limit | Neural wins | Draws | PeSTO wins | Neural score |
|---|---|---:|---:|---:|---:|
| 028 | Depth 5 | 7 | 5 | 88 | 9.5% |
| 029 | Depth 5 | 18 | 8 | 74 | 22% |
| 028 | 25 ms per move | 11 | 6 | 83 | 14% |
| 029 | 25 ms per move | 13 | 10 | 77 | 18% |

The queen removal test below now gives a mean penalty of 691 cp.
The integrated evaluator agreed with rounded NumPy predictions on
116,039 of 116,048 positions, with nine differences of one centipawn.
The release build matched the run 029 match build on all static scores
and all 50 opening moves, scores and node counts at depth 5.

## Original network, run 024

PeSTO won every game in the original two matches.

| Limit | PeSTO wins | Draws | Network wins | Median game length in plies |
|---|---:|---:|---:|---:|
| Depth 5 | 100 | 0 | 0 | 45 |
| 25 ms per move | 100 | 0 | 0 | 46 |

We used one release binary at `a69254b` on an Apple M5 Pro. Only
`neural_eval` changed. Five opening pairs ran in parallel. Both matches
used the [same 50 Lichess openings](openings.csv), each played with
reversed colors. All started within ±25 cp of equal with both queens,
at least 29 pieces and no check. We excluded every placement in V2's
384 MiB archive including color reversals. Of the original 50 V4 match
openings, 46 remained. Four came from the earlier null-move match.
We replayed every PGN, checked move legality and confirmed 200 checkmates.

### Search cost

At depth 5, each side reached the requested depth except for early mate
stops. To compare speed on identical boards, we separately searched the
50 starting FENs at depth 5 with the release probe, alternating evaluator
order across six passes. The median pass averaged 6.05 ms per position
for PeSTO and 8.15 ms for V2, a 34.7% increase. Each PeSTO pass searched
4,610,804 nodes and V2 searched 3,879,964. Probe timing excludes parsing.

At 25 ms per move, the mean completed depth across moves was 5.87 for
PeSTO and 5.60 for V2, including early mates. The median was 6 for both.
The median elapsed time from UCI request to response was 25.43 ms for
both including overhead. Every move completed at least one iteration.

### Material and score checks

After 20 plies the network's material balance had worsened in 99 of 100
games in each match. Relative to the opening, its mean loss was 11.35
pawns at depth 5 and 11.14 at fixed time, counting pawn, knight, bishop,
rook and queen as 1, 3, 3, 5 and 9.

We also removed one queen at a time from each opening without changing
the turn. The 100 resulting boards were valid and out of check. The mean
penalty to the side losing its queen was 32.02 cp under the original
NumPy model and 1,009.21 cp under PeSTO. This synthetic test suggests
weak material sensitivity. It does not establish the sole cause of losses.

Across the 116,048 held-out positions, the integrated network matched
the rounded NumPy prediction in 116,047 cases. One score differed by
1 cp at a rounding boundary. The largest absolute difference from the
unrounded reference was 0.50004 cp or less. PeSTO matched the pre-change
binary on every static score and on all moves, scores and node counts
in a 96-position depth-5 check.

## Repeat the matches

From V4 with the Python chess package installed, use a release build.
Use revision `265cb97` for run 029. Check out `a69254b` to reproduce run 024.
The commands run sequentially. Timed games can vary with system load.
In the match output the network is Candidate and PeSTO is Baseline.

```sh
python3 tuning/match.py --engine build/release/mychess --base tuning/pesto.cfg --candidate tuning/neural.cfg \
  --openings bench/neural/openings.csv --depth 5 --out build/replay-depth5
python3 tuning/match.py --engine build/release/mychess --base tuning/pesto.cfg --candidate tuning/neural.cfg \
  --openings bench/neural/openings.csv --movetime-ms 25 --out build/replay-time25
```
