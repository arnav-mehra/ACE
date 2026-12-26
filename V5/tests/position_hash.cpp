#include "engine.hpp"
#include <cstdlib>
#include <iostream>

namespace {
U64 key(const char* fen, std::initializer_list<const char*> moves = {}) {
    Engine engine;
    if (!engine.set_position(fen)) {
        std::cerr << "Invalid FEN " << fen << '\n';
        std::exit(1);
    }
    for (auto move : moves) {
        if (!engine.play(move)) {
            std::cerr << "Invalid move " << move << '\n';
            std::exit(1);
        }
    }
    return engine.context().hash;
}

void check(bool ok, const char* name) {
    if (!ok) {
        std::cerr << "Position hash failed for " << name << '\n';
        std::exit(1);
    }
}
}

int main() {
    const auto ep = key("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 2");
    check(ep != key("4k3/8/8/3pP3/8/8/8/4K3 w - - 0 2"), "legal en passant");
    check(ep == key("4k3/3p4/8/4P3/8/8/8/4K3 b - - 0 1", {"d7d5"}), "double push");
    check(key("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 2", {"e1f1"}) ==
          key("4k3/8/8/3pP3/8/8/8/5K2 b - - 1 2"), "expired en passant");
    check(key("k3r3/8/8/3pP3/8/8/8/4K3 w - d6 0 2") ==
          key("k3r3/8/8/3pP3/8/8/8/4K3 w - - 0 2"), "pinned pawn");
    check(key("4k3/8/8/8/3Pp3/8/8/4K3 b - d3 0 1", {"e4d3"}) ==
          key("4k3/8/8/8/8/3p4/8/4K3 w - - 0 2"), "en passant capture");

    Engine engine;
    const auto original = engine.context().hash;
    check(key("7k/8/8/8/8/8/8/K7 w - -") == key("7k/8/8/8/8/8/8/K7 w - - 0 1"),
          "four-field FEN");
    key("7k/8/8/8/8/8/PPPPPPP1/KQQ5 w - - 0 1");
    for (auto invalid : {"7k/8/8/8/8/P7/PPPPPPPP/K7 b - - 0 1",
                         "k7/8/8/6QQ/BBQRRQQQ/QQQQQQQQ/QQQQQQQK b - - 0 1",
                         "kqq5/pppppppp/8/8/8/8/8/7K b - - 0 1",
                         "7k/8/8/8/8/8/PPPPPPPP/KQQ5 w - - 0 1",
                         "7k/44/8/8/8/8/8/K7 b - - 0 1",
                         "7k/8/8/8/8/8/8/K7 b - - 0 invalid",
                         "7k/8/8/8/8/8/8/K7 b - - 0 1 extra",
                         "7k/8/8/8/8/8/8/K7 b - - 0 0",
                         "7k/8/8/8/8/8/8/K7 b - - 0",
                         "7k/3n4/8/3pP3/8/8/8/K7 w - d6 0 2",
                         "7k/8/8/3pP3/8/8/8/K7 w - d6 1 2",
                         "7k/8/8/8/3Pp3/8/3N4/K7 b - d3 0 2",
                         "4k3/8/8/8/8/8/8/3K3R w K - 0 1",
                         "r2k4/8/8/8/8/8/8/4K3 b q - 0 1",
                         "4k3/8/8/8/8/8/8/4K3 w Q - 0 1",
                         "4k2r/8/8/8/8/8/8/4K3 b kk - 0 1"}) {
        check(!engine.set_position(invalid) && engine.context().hash == original, invalid);
    }
    const auto castles = "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1";
    check(key(castles) != key("r3k2r/8/8/8/8/8/8/R3K2R w Qkq - 0 1"), "rights");
    check(key(castles, {"e1g1"}) == key("r3k2r/8/8/8/8/8/8/R4RK1 b kq - 1 1"), "castle");
    check(key(castles, {"a1a8"}) == key("R3k2r/8/8/8/8/8/8/4K2R b Kk - 0 1"), "rook capture");
    check(key("startpos", {"g1f3", "b8c6", "b1c3", "g8f6"}) ==
          key("startpos", {"b1c3", "g8f6", "g1f3", "b8c6"}), "move order");

    Board board;
    bool white;
    // The fast path must agree with metadata resolved from the board, including
    // captures away from the destination and moves that reset the draw clock.
    for (auto fen : {"startpos", castles, "1r5k/P7/8/8/8/8/8/7K w - - 0 1",
                     "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 2"}) {
        auto position = board.from_fen(fen, white);
        MoveList moves;
        board.gen_moves<White, GenType::PSEUDOS>(moves, position);
        for (int i = 0; i < moves.size(); ++i) {
            Move raw(moves[i].get_from(), moves[i].get_to(), moves[i].get_flag());
            board.do_move<White>(raw, position);
            check(raw == moves[i], "generated move metadata");
            board.undo_move<White>(raw);
        }
    }

    auto ctx = board.from_fen("startpos", white);
    auto before = board;
    for (auto move : {Move(52, 36, Flag::REGULAR), Move(62, 45, Flag::REGULAR)}) {
        auto next = board.do_move<White>(move, ctx);
        const auto notation = move.to_string();
        check(next.hash == key("startpos", {notation.c_str()}), "hand-built move hash");
        check(board.draw_history().get_rule_stats().second == (notation == "g1f3"),
              "hand-built reversible move");
        board.undo_move<White>(move);
        check(board == before, "hand-built move restoration");
    }
}
