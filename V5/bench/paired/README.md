# Paired V5 benchmark

Use the same starts and both colors to compare an evaluator with V5 PeSTO
selected explicitly via `tuning/pesto.cfg`. [positions.csv](positions.csv) contains 1,000 positions for development.
Reserve [confirmation.csv](confirmation.csv) for a later comparison after
choosing a candidate and a search budget. It contains 250 additional starts.
Keep both files out of future training sets.

## Run from V5

Use Python 3.10+ with python-chess and NumPy installed. Build the engine once
and keep the binary and profile unchanged throughout the match.

```sh
python bench/paired/test_suite.py
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --target ace --parallel
python bench/paired/run.py --out build/paired077-search-q16 --workers 10
python bench/paired/report.py build/paired077-search-q16
```

The default candidate is run 077 Search Q16. Use `--profile` and `--label` together to
test another profile in a fresh output directory. Both scripts accept
`--positions` and `--modes` (one or more of `depth5`, `nodes50000`, `time25`).
Each mode plays 2,000 games on the development suite. A worker runs a single
game at a time. Use fewer workers on smaller machines and keep concurrency
fixed across comparisons. Rerun the same command to finish interrupted pairs.
The manifest checks the engine binary, profile, CSV, worker count and label.

Each pair starts fresh UCI processes. PeSTO plays White in the first game,
then Black. Games start directly at the FEN with the given halfmove clock,
no earlier repetition history and no book. V5 clears its search tables when
setting a position. The referee uses [the tuning match rules](../../tuning/match.py),
including draws on actual threefold repetition or 100 halfmoves without a
pawn move or capture. No evaluation cutoffs or move caps decide games.

- **Depth 5** fixes nominal depth. A proven mate can end the search sooner.
- **50,000 nodes per move** counts negamax and quiescence visits, including
  retries and the incomplete iteration. Mate or the depth-40 ceiling can end
  search early. Different trees can reach different depths.
- **25 ms per move** uses UCI movetime. Host load, clock polling and scheduling
  can affect the result. Timings in the report measure the round trip including
  UCI overhead. Depth zero means no full iteration finished before the limit.

The runner stores move records and PGNs by position. The reporter replays every
game, checks the pair, start, legal moves, recorded search limits and outcome,
and writes one PGN and one JSON report per mode. The `points` string records
candidate results in CSV order, Black then White. Each win earns one point and
each draw half a point. A pair is won if the candidate earns more than one
point. The 95% intervals use 10,000 bootstrap samples (seed 42) of whole pairs
within each category and side to move. They describe variation across starts
for this particular mix. They do not measure machine-to-machine timing noise.

## Where the starts came from

The source is the [February 2015 Lichess rated standard archive](https://database.lichess.org/standard/lichess_db_standard_rated_2015-02.pgn.zst)
([CC0](https://database.lichess.org/)). Only game moves were used. The CSV
preserves the UCI move prefix, ply count, FEN, category, game identifier
(unsigned big-endian BLAKE2b with an 8-byte digest of the normalized SAN
mainline), and V5 PeSTO depth-3 score in centipawns from White's perspective.
That score screens starts for rough balance. It is an imperfect filter that
can favor positions PeSTO understands. It never adjudicates games.

| Category | Ply | Pieces | Conditions | Absolute score (cp) |
| --- | ---: | ---: | --- | ---: |
| Opening | 8–14 | ≥28 | Two queens, out of check | ≤50 |
| Quiet middlegame | 20–70 | ≥18 | Out of check, no legal capture or promotion | ≤75 |
| Tactical middlegame | 20–70 | ≥18 | In check or can capture a knight, bishop, rook or queen | ≤75 |
| Endgame | 24–140 | 6–12 | Out of check | ≤75 |
| Imbalanced middlegame | 20–70 | ≥18 | Out of check | 100–200 |

The tactical label is a proxy for immediate forcing moves. It does not
guarantee a winning combination. Each category has 100 starts per side to
move in development and 25 per side in confirmation. In development the
imbalanced group also splits evenly by which color is ahead for each turn.

Selection used seed 440625 and the first 20,000 eligible distinct mainlines
with at least 30 plies after excluding known games from runs 038 and 041
and the earlier depth comparison. One random candidate per game per category
was considered. Starts have at least two legal moves, no repeated current
position in the prefix and a halfmove clock under 80. Across both files we
kept one start per source game, first eight UCI plies and piece placement
(including color reversal). Related opening families can still occur.
We checked for overlap against earlier benchmark positions and verified
that no start or color reversal matches a piece placement (all 384 piece
features) in the 038 or 041 datasets, including validation and test splits.
Run 044 uses the 041 dataset.
