# V2 run 024 against PeSTO in MyChess V4

PeSTO won every game in both matches. Keep it as the V4 default.
The V2 network is available for experiments with `tuning/neural.cfg`.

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

## Search cost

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

## Material and score checks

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
The commands run sequentially. Timed games can vary with system load.
In the match output the network is Candidate and PeSTO is Baseline.

```sh
python3 tuning/match.py --engine build/release/mychess --candidate tuning/neural.cfg \
  --openings bench/neural/openings.csv --depth 5 --out build/replay-depth5
python3 tuning/match.py --engine build/release/mychess --candidate tuning/neural.cfg \
  --openings bench/neural/openings.csv --movetime-ms 25 --out build/replay-time25
```
