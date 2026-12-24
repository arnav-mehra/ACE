# MyChess V4 (AI-assisted)

V4 builds on Arnav Mehra’s original V3 chess engine. Arnav is developing
this version with AI assistance from OpenAI Codex, including code changes,
tests, and documentation. The original V1, V2, and V3 sources remain in
their own directories.

## Build

Run these commands from V4 with CMake 3.20 or newer and a C++20 compiler.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Run `./build/bench` to search the original V3 benchmark positions. For a
fixed-depth comparison, run `./build/bench 7`. It prints CSV rows for the
seven positions in suite order, using a fresh engine for each. Node counts
include negamax and quiescence calls across all iterations and retries.
Times cover search only. The command fails if a search stops short.

Run `ctest --test-dir build --output-on-failure` to check legal move counts
and board restoration through depth four on four standard positions.

## Play

Start `./build/mychess` for the UCI command loop. For a quick check, enter
these commands one per line.

```text
uci
isready
position startpos moves e2e4
go depth 4
quit
```

## Engine profiles

Run `build/mychess --list-params` for the current default values and inclusive
bounds as CSV. Start the UCI engine with `build/mychess --params profile.cfg`.
Without a profile the original defaults apply, including null-move pruning.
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

## Automated tuning

See the [tuning guide](tuning/README.md) for a runnable grid search, PeSTO
fitting, held-out measurements and paired games. The tools save candidate
profiles separately and never edit the engine's defaults.
