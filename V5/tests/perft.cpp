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

    // Include edge blockers omitted during table construction. Compare every
    // subset of the full rays with a direct walk in the same directions.
    for (Square sq = 0; sq < NUM_SQUARES; ++sq) {
        for (bool bishop : {false, true}) {
            const auto& dirs = bishop ? KMAGICS::BISHOP_DIRS : KMAGICS::ROOK_DIRS;
            const U64 rays = KMAGICS::get_attacks_from_blockers(sq, 0, dirs);
            U64 blockers = 0;
            do {
                const U64 attacks = bishop ? KMAGICS::get_b_attacks(sq, blockers)
                                           : KMAGICS::get_r_attacks(sq, blockers);
                if (attacks != KMAGICS::get_attacks_from_blockers(sq, blockers, dirs)) {
                    std::cerr << (bishop ? "Bishop" : "Rook") << " attack mismatch on square "
                              << sq << " with blockers " << blockers << '\n';
                    return 1;
                }
                blockers = (blockers - rays) & rays;
            } while (blockers);
        }
    }

    const auto initial_safety = fresh.king_safety<White>();
    for (int i = 0; i < initial_moves.size(); ++i) {
        if (initial_safety.needs_check(initial_moves[i])) return 1;
    }

    // Check both masks directly. Even a missed pin can leave a shallow
    // perft total unchanged when the pinned piece has no moves.
    auto bit = [](const char* sq) { return 1ULL << string_to_square_num(sq[0], sq[1]); };
    struct SafetyCase {
        const char* fen;
        U64 checkers;
        U64 sensitive;
    };
    for (const auto& test : {
        // A single blocker on each of two rays, then two on the same ray.
        SafetyCase{"4k3/3pn3/8/1B6/8/8/8/K3Q3 b - -", 0, bit("e8") | bit("d7") | bit("e7")},
        SafetyCase{"k3r3/8/8/8/8/4P3/4N3/4K3 w - -", 0, bit("e1")},
        // An enemy pawn stops the ray. Only the nearest slider can check.
        SafetyCase{"k3r3/8/8/4p3/8/8/4N3/4K3 w - -", 0, bit("e1")},
        SafetyCase{"k3q3/8/8/8/4r3/8/8/4K3 w - -", bit("e4"), ~0ULL},
        // Keep every checker so double check allows only king moves.
        SafetyCase{"k3r3/8/8/8/1b6/8/8/4K3 w - -", bit("e8") | bit("b4"), ~0ULL},
        SafetyCase{"k3r3/8/8/8/8/8/2n5/4K3 w - -", bit("e8") | bit("c2"), ~0ULL},
    }) {
        Board board;
        board.from_fen(test.fen, white);
        const auto safety = white ? board.king_safety<White>() : board.king_safety<Black>();
        if (safety.checkers != test.checkers || safety.sensitive != test.sensitive) {
            std::cerr << "Incorrect king safety masks on " << test.fen << '\n';
            return 1;
        }
    }

    // Check the fast path against the full legality test, including a pin,
    // an evasion, castling, en passant and promotion.
    for (const char* fen : {
        "k3r3/8/8/8/8/8/4R3/4K3 w - - 0 1",
        "k3r3/8/8/8/8/8/3R4/4K3 w - - 0 1",
        "4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1",
        "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 2",
        "7k/P7/8/8/8/8/8/7K w - - 0 1",
    }) {
        Board board;
        auto ctx = board.from_fen(fen, white);
        auto safety = board.king_safety<White>();
        MoveList moves;
        board.gen_moves<White, GenType::PSEUDOS>(moves, ctx);
        for (int i = 0; i < moves.size(); ++i) {
            Move move = moves[i];
            const bool verify = safety.needs_check(move);
            if ((move.get_flag() != Flag::REGULAR || safety.checkers) && !verify) return 1;
            board.do_generated_move<White>(move, ctx);
            if (!verify && board.get_checks<White>()) return 1;
            board.undo_move<White>(move);
        }
    }

    Perft::Stats divide{1, {}};
    Perft::_run<White>(fresh, initial, 1, divide);
    if (divide.move_hist.size() != 20 || divide.move_hist.at("e2e4") != 1) return 1;
    // Check evasions whose destination alone can be misleading.
    for (auto [fen, reply] : {
        std::pair{"k7/8/8/3pP3/4K3/8/8/8 w - d6 0 2", "e5d6"},
        std::pair{"k7/8/8/8/r6K/8/4P3/8 w - - 0 1", "e2e4"},
        std::pair{"r6K/3P4/8/8/8/8/8/k7 w - - 0 1", "d7d8n"},
        std::pair{"r6K/1P6/8/8/8/8/8/k7 w - - 0 1", "b7a8q"},
        std::pair{"k7/8/8/8/8/5n2/6P1/4K3 w - - 0 1", "g2f3"},
    }) {
        auto ctx = fresh.from_fen(fen, white);
        Perft::_run<White>(fresh, ctx, 1, divide);
        if (!divide.move_hist.contains(reply)) return 1;
    }
    auto promo = fresh.from_fen("1r5k/P7/8/8/8/8/8/7K w - - 0 1", white);
    Perft::_run<White>(fresh, promo, 1, divide);
    if (divide.move_hist.contains("e2e4")) return 1;
    for (char piece : std::string("nbrq")) {
        if (divide.move_hist.at(std::string("a7a8") + piece) != 1 ||
            divide.move_hist.at(std::string("a7b8") + piece) != 1) return 1;
    }
    std::istringstream solution("a7b8q: 5000000000");
    Perft::compare(Perft::read_solution(solution), {{"a7b8q", 5000000000ULL}});
    auto rejected = [](auto check) {
        try { check(); } catch (const std::runtime_error&) { return true; }
        return false;
    };
    if (!rejected([] { Perft::read_solution_file(""); }) ||
        !rejected([] { Perft::compare({}, {{"e2e4", 0}}); }) ||
        !rejected([] { Perft::compare({{"e2e4", 0}}, {}); }) ||
        !rejected([] { Perft::compare({{"e2e4", 1}}, {{"e2e4", 2}}); })) return 1;
    for (auto text : {"", "e2e4: -1", "e2e4: 1x", "e2e4: 1\ne2e4: 2"}) {
        std::istringstream bad(text);
        if (!rejected([&] { Perft::read_solution(bad); })) return 1;
    }

    // A promotion group can straddle the switch to dynamic storage.
    MoveList list;
    for (int i = 0; i < 95; ++i) list.add(Move(i + 1));
    list.add_promos<White>(8, 0);
    if (list.size() != 99 || list[94].get_raw() != 95 ||
        list[95].get_flag() != Flag::QUEEN_PROMO || list[96].get_flag() != Flag::ROOK_PROMO ||
        list[97].get_flag() != Flag::BISHOP_PROMO || list[98].get_flag() != Flag::KNIGHT_PROMO) return 1;
    auto moves = list.view();
    if (moves.size() != 99 || &moves.front() != &list[0] || &moves.back() != &list[98]) return 1;
    list.clear();
    if (!list.view().empty()) return 1;
    list.add(Move(42));
    if (list.view().size() != 1 || list.view().front().get_raw() != 42) return 1;
    list.clear();

    // Keep exercising the old 216-entry boundary and both castling paths.
    for (int i = 0; i < 216; ++i) list.add(Move(i + 1));
    list.add_castle<White::OO>(false);
    if (list.size() != 216) return 1;
    list.clear();
    for (int i = 0; i < 215; ++i) list.add(Move(i + 1));
    list.add_promos<White>(8, 0);
    list.add_castle<White::OO>(true);
    if (list.size() != 220 || list[219].get_flag() != Flag::CASTLE) return 1;
    list[215].set_score(1);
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
