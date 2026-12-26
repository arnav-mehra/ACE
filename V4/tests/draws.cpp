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

void check_history_growth() {
    DrawHistory history;
    history.reset(0, 7);
    Move quiet;
    quiet.set_metadata(Piece::NA, true);
    // Cross multiple growth boundaries, then reuse a slot on another line.
    for (int i = 1; i <= 512; ++i) history.push_position(quiet, i);
    const auto key = history.prior_hash();
    check(history.get_rule_stats() == std::pair{1, 519}, "Clock after history growth");
    history.push_position(quiet, 508);
    check(history.get_rule_stats() == std::pair{2, 520}, "Repetition after growth");
    history.pop_position();
    history.push_null(508);
    check(history.get_rule_stats() == std::pair{1, 0}, "Null move must reset history");
    history.pop_position();
    check(history.prior_hash() == key, "Undo must restore the history key");
    for (int i = 0; i < 512; ++i) history.pop_position();
    check(history.get_rule_stats() == std::pair{1, 7}, "Undo across growth boundaries");
    history.reset(513);
    check(history.get_rule_stats() == std::pair{1, 0} && !history.possible_claim_next(),
          "Reset must ignore old history");
}
}

int main() {
    check_history_growth();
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

    auto check_draw_move = [&] {
        auto result = engine.search(3);
        check(result.score == 0 && engine.play(result.move.to_string()),
              "A draw with legal moves must still supply a playable move");
    };
    load("startpos");
    for (int i = 0; i < 2; ++i) {
        for (auto move : {"g1f3", "g8f6", "f3g1", "f6g8"}) check(engine.play(move), move);
        const auto expected = i == 0 ? DrawHistory::Status::None : DrawHistory::Status::Claimable;
        check(engine.board().draw_history().status() == expected, "Earliest threefold repetition");
    }
    check(engine.search(3).score >= 0, "A claim is available but play may be better");
    load("7k/8/8/8/8/8/8/KR6 w - - 100 98");
    check_draw_move();
    load("7k/6Q1/5K2/8/8/8/8/8 b - - 100 98");
    auto mated = engine.search(2);
    check(!mated.move.get_raw() && Mate::is_mate(mated.score), "Mate at draw threshold");
    load("7k/5Q2/6K1/8/8/8/8/8 b - - 100 98");
    auto stalemate = engine.search(2);
    check(!stalemate.move.get_raw() && stalemate.score == 0, "Stalemate has no legal move");

    for (auto fen : {"7k/8/8/8/8/8/8/KB6 w - - 0 1",
                     "7k/8/8/8/8/8/8/KN6 w - - 0 1",
                     "7k/8/8/8/8/8/8/K7 w - - 0 1",
                     "7k/8/2b5/8/8/8/8/KB6 w - - 0 1"}) {
        load(fen);
        check_draw_move();
    }
    // Forced Kxb1 leaves only the bishop at the quiescence horizon.
    load("8/8/8/8/8/1k2B3/8/Kr6 w - - 0 1");
    check(engine.search(1).score == 0, "Kxb1 must reach a dead position");
    // Two knights cannot force mate alone, but mate is possible.
    load("7k/8/8/8/8/8/8/KNN5 w - - 0 1");
    check(engine.search(1).score > 0, "Two knights incorrectly adjudicated");
    load("7k/8/8/8/8/8/8/KBN5 w - - 0 1");
    check(engine.search(1).score > 0, "Bishop and knight incorrectly adjudicated");

    load("7k/8/5K2/6Q1/8/8/8/8 w - - 100 60");
    check(engine.search(2).move.to_string() == "g5g7", "Decline fifty-move claim for mate");
    load("7k/8/5K2/6Q1/8/8/8/8 w - - 0 60");
    for (int i = 1; i <= 4; ++i) {
        for (auto m : {"f6f7", "h8h7", "f7f6", "h7h8"}) check(engine.play(m), m);
        if (i == 2) check(engine.search(2).move.to_string() == "g5g7", "Decline threefold for mate");
    }
    check(engine.search(2).score == 0 && !engine.play("g5g7"), "Fivefold is automatic");
    load("7k/8/5K2/6Q1/8/8/8/8 w - - 150 91");
    check(engine.search(2).score == 0 && !engine.play("g5g7"), "75 moves is automatic");
    load("7k/6Q1/5K2/8/8/8/8/8 b - - 150 91");
    check(Mate::is_mate(engine.search(2).score), "Mate overrides automatic draw");

    load("4b3/8/8/8/8/p2k4/P7/RK6 b - - 0 1");
    auto save = engine.search(4);
    check(save.move.to_string() == "d3d2" && save.score == 0, "Kd2 forces stalemate");
    load("k1K4b/6p1/6p1/6p1/3N2P1/8/8/8 w - - 1 1");
    check(engine.search(4).score == 0, "Null cutoff must respect a stalemate defense");

    load("5r1k/8/8/8/8/8/8/K7 b - - 0 31");
    for (auto m : {"h8g8","a1a2","g8h8","a2a1","h8g8","a1a2","g8h8","a2b2"}) {
        check(engine.play(m), m);
    }
    Board board = engine.board();
    const auto before = board.draw_history().get_rule_stats();
    auto ctx = board.do_null_move(engine.context());
    MoveList moves;
    board.gen_moves<White, GenType::PSEUDOS>(moves, ctx);
    bool found = false;
    for (int i = 0; i < moves.size(); ++i) {
        if (moves[i].to_string() != "b2a1") continue;
        board.do_move<White>(moves[i], ctx);
        check(board.draw_history().get_rule_stats() == std::pair{1, 1}, "False repetition after pass");
        board.undo_move<White>(moves[i]);
        found = true;
    }
    board.undo_null_move();
    check(found && board.draw_history().get_rule_stats() == before, "Null history restoration");

    load("7k/8/8/8/8/8/8/KR6 w - - 98 91");
    check(engine.search(1).score == 0, "Black can announce a 100th halfmove");
    load("7k/8/8/8/8/8/8/KR6 w - - 97 91");
    check(engine.search(1).score > 0, "A claim one ply too early");
    load("7k/8/8/8/8/8/8/KR6 w - - 0 1");
    for (auto m : {"a1a2","h8g8","a2a1","g8h8","a1a2","h8g8","a2a1"}) check(engine.play(m), m);
    check(engine.search(1).score == 0, "Kg8-h8 allows an intended repetition");

    for (auto fen : {"7k/8/8/p1p1p1p1/P1P1P1P1/4K3/8/8 w - - 0 45",
                     "7k/8/8/p1p1p1p1/P1P1P1P1/P7/8/K7 w - - 0 41"}) {
        load(fen);
        check(engine.search(1).score == 0 && engine.board().dead_position(engine.context()),
              "Sealed pawn wall must be a draw");
    }
    for (auto fen : {"7k/8/8/p1p1p3/P1P1P3/4K3/8/8 w - - 0 45",
                     "7k/8/8/ppp1p1p1/P1P1P1P1/4K3/8/8 w - - 0 45",
                     "7k/8/8/p1p1p1p1/P1P1P1P1/4K3/8/1R6 w - - 0 45"}) {
        load(fen);
        check(!engine.board().dead_position(engine.context()), "Wall can be broken");
    }
}
