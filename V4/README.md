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

Run `./build/bench` to search the original V3 benchmark positions.

Run `ctest --test-dir build --output-on-failure` to check legal move counts
and board restoration through depth four on four standard positions.
