#include "perft.hpp"

#include <array>
#include <iostream>

// Standard perft positions. Check each depth to localize the first divergence.
struct Case {
    const char* fen;
    std::array<U64, 4> expected;
};

int main() {
    // Direct Board users must get complete tables without constructing Engine.
    Board fresh;
    bool white;
    auto initial = fresh.from_fen("startpos", white);
    MoveList initial_moves;
    fresh.gen_moves<White, GenType::PSEUDOS>(initial_moves, initial);
    if (!initial.hash || initial_moves.size() != 20) return 1;

    // Exercise the old 216-entry boundary, including a promotion group
    // straddling it and both paths through the castling helper.
    MoveList list;
    for (int i = 0; i < 216; ++i) list.add(Move(i + 1));
    list.add_castle<White::OO>(false);
    if (list.size() != 216) return 1;
    list.clear();
    for (int i = 0; i < 215; ++i) list.add(Move(i + 1));
    list.add_promos<White>(8, 0);
    list.add_castle<White::OO>(true);
    if (list.size() != 220 || list[219].get_flag() != Flag::CASTLE) return 1;
    list.sort();
    if (list[0].get_flag() != Flag::QUEEN_PROMO || list[219].get_raw() != 1) return 1;
    MoveList transferred(std::move(list));
    if (list.size() != 0 || transferred.size() != 220 || transferred[219].get_raw() != 1) return 1;
    MoveList assigned;
    assigned = std::move(transferred);
    if (transferred.size() != 0 || assigned.size() != 220 || assigned[219].get_raw() != 1) return 1;
    transferred.add(Move(12));
    if (transferred.size() != 1 || transferred[0].get_raw() != 12) return 1;
    list.add(Move(42));
    if (list.size() != 1 || list[0].get_raw() != 42) return 1;

    const Case cases[] = {
        {"startpos", {20, 400, 8902, 197281}},
        {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
         {48, 2039, 97862, 4085603}},
        {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", {14, 191, 2812, 43238}},
        {"r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ - 0 1",
         {6, 264, 9467, 422333}},
    };

    Board board;
    for (const auto& test : cases) {
        bool white;
        Context ctx = board.from_fen(test.fen, white);
        Board original = board;
        Perft::Stats stats{};
        int depth = 0;
        for (auto expected : test.expected) {
            ++depth;
            auto actual = white ? Perft::_run<White>(board, ctx, depth, stats)
                                : Perft::_run<Black>(board, ctx, depth, stats);
            if (actual != expected || !(board == original) ||
                board.draw_history().get_rule_stats() != std::pair{1, 0}) {
                std::cerr << test.fen << " at depth " << depth << " expected "
                          << expected << " nodes, got " << actual << '\n';
                return 1;
            }
        }
    }
}
