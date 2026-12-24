#include "engine.hpp"
#include <cstdlib>
#include <iostream>

namespace {
void check(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
}

int main() {
    Engine engine;
    auto load = [&](const char* fen) { check(engine.set_position(fen), fen); };
    auto clock = [&] { return engine.board().draw_history().get_rule_stats().second; };

    load("7k/8/8/8/8/8/8/KR6 w - - 99 98");
    check(clock() == 99, "FEN clock lost");
    const auto history = engine.board().draw_history().prior_hash();
    check(engine.search(2).score == 0 && clock() == 99, "Search past 99 halfmoves or undo");
    check(engine.play("a1b2") && engine.board().draw_history().is_draw(), "Fifty-move draw");
    load("7k/8/8/8/8/8/8/KR6 w - - 0 1");
    check(engine.board().draw_history().prior_hash() != history, "Draw clocks must separate TT scores");
    check(engine.search(2).score > 0, "Fresh rook ending incorrectly drawn");
    load("7k/8/8/8/8/8/1P6/KR6 w - - 99 98");
    check(engine.play("b2b3") && clock() == 0, "Pawn move must reset clock");
    load("7k/8/8/8/8/8/1n6/KR6 w - - 99 98");
    check(engine.play("b1b2") && clock() == 0, "Capture must reset clock");
    check(!engine.set_position("7k/8/8/8/8/8/8/KR6 w - - -1 1"), "Negative halfmove clock");
    load("7k/8/Q5K1/8/8/8/8/8 w - - 99 50");
    check(Mate::is_mate(engine.search(1).score), "Checkmate must beat the fifty-move rule");
}
