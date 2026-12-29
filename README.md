# ACE - A Chess Engine

ACE is Arnav Mehra’s C++ chess engine. [ACE-Web](https://github.com/arnav-mehra/ACE-Web)
lets you play V1 through V5 in your browser. The
[neural network project](https://github.com/arnav-mehra/static-eval-nn)
includes the training code and model history for V4 and V5.

Start with [V5](V5/README.md) to build the AI-assisted C++20 development version,
play through UCI, run the [paired benchmark](V5/bench/paired/README.md),
or host [ACE V5 as a Lichess bot](V5/lichess/README.md).
V5 defaults to [run 077 Search](V5/models/README.md), a 772 → 128 → 4 → 1 Q16 network fine-tuned on depth-7 scores from V5 self-play. Its [local estimate](V5/README.md#playing-strength) is 2,586 Elo at 100 ms per move.
V4.1 embeds [E447](V4/models/README.md). The [V4.0 E208](V4/tuning/208.cfg) and [PeSTO](V4/tuning/pesto.cfg) profiles remain available.

[V1](V1/), [V2](V2/), and [V3](V3/) contain the earlier engines.
