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
