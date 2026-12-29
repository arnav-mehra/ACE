#include "engine.hpp"
#include "init.hpp"
#include "search/see.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
int failures = 0;

void expect(bool ok, std::string_view description, MoveScore result) {
    if (ok) return;
    ++failures;
    std::cerr << description << " (move " << result.move.to_string()
              << ", score " << result.score << ")\n";
}

MoveScore search(const char* fen, U16 depth, bool mate_search = false,
                 const Parameters& params = {}) {
    Engine engine(params);
    if (!engine.set_position(fen)) {
        std::cerr << "Invalid test position: " << fen << '\n';
        std::exit(1);
    }
    const auto hash = engine.context().hash;
    Board before = engine.board();
    SearchLimits limits;
    limits.depth = depth;
    limits.mate_search = mate_search;
    auto result = engine.search(limits);
    Board after = engine.board();
    expect(before == after && hash == engine.context().hash &&
           before.draw_history().get_rule_stats() == after.draw_history().get_rule_stats(),
           "Search must restore the position", result);
    return result;
}

// Both sides have exactly one legal move. Quiescence must search the quiet
// reply just as a second ply of full search would.
void forced_evasion(const char* fen, const char* description) {
    auto shallow = search(fen, 1);
    auto deeper = search(fen, 2);
    expect(shallow.score == deeper.score, description, shallow);
}

// Check the exchange on the resulting board, including recaptures that are
// illegal because they expose the king. The search itself handles evasions.
void exchange(const char* fen, const char* uci, int gain, bool prune) {
    Engine engine;
    if (!engine.set_position(fen)) {
        std::cerr << "Invalid exchange test: " << fen << '\n';
        std::exit(1);
    }
    auto moves = engine.moves();
    for (Move move : moves.view()) {
        if (move.to_string() != uci) continue;
        Board before = engine.board();
        const bool early = engine.white_to_move() ? SEE::prune_before<White>(before, move)
                                                   : SEE::prune_before<Black>(before, move);
        if (!engine.play(uci)) continue;
        Board board = engine.board();
        const auto sq = move.get_to();
        const int victim = SEE::value[int(board.get_board(sq)) % 6];
        const bool black_moved = engine.white_to_move();
        auto gains = [&](int required) {
            return black_moved
                ? SEE::recapture_at_least<White>(board, sq, board.get_occ(), victim, required)
                : SEE::recapture_at_least<Black>(board, sq, board.get_occ(), victim, required);
        };
        const bool skipped = black_moved ? SEE::prune<Black>(board, move)
                                        : SEE::prune<White>(board, move);
        if (!gains(gain) || gains(gain + 1) || skipped != prune || early != prune) {
            ++failures;
            std::cerr << fen << " after " << uci << " expected reply gain " << gain
                      << ", pruned before " << early << ", after " << skipped << '\n';
        }
        return;
    }
    std::cerr << "No legal " << uci << " on " << fen << '\n';
    std::exit(1);
}

void check_exchanges() {
    // Queen takes a defended pawn, with both perspectives and a checking variant.
    exchange("7k/8/2p5/3p4/8/8/8/3Q3K w - -", "d1d5", 900, true);
    exchange("7k/3q4/8/8/3P4/2P5/8/7K b - -", "d7d4", 900, true);
    exchange("6k1/8/2p5/3p4/8/8/8/3Q3K w - -", "d1d5", 900, false);
    // Keep a losing knight capture that checks directly or uncovers a rook.
    exchange("8/8/2p2k2/3p4/5N2/8/8/7K w - -", "f4d5", 320, false);
    exchange("8/8/4k3/3p4/8/4N3/8/4R2K w - -", "e3d5", 320, false);
    // The c6 pawn is pinned. A king may only take an undefended knight.
    exchange("2k5/8/2p5/3p4/8/8/8/2RQ3K w - -", "d1d5", 0, false);
    exchange("8/8/8/3pk3/5N2/8/8/7K w - -", "f4d5", 320, true);
    exchange("8/8/8/3pk3/5N2/8/8/3R3K w - -", "f4d5", 0, false);
    // Moving the first rook uncovers the second one on d8.
    exchange("3r3k/3r4/8/3p4/8/8/6B1/3R3K w - -", "d1d5", 330, true);
    exchange("7k/3r4/8/3p4/8/8/6B1/3R3K w - -", "d1d5", 0, false);
    // Recapturing promotes. Initial promotions and en passant are exempt.
    exchange("7k/8/8/8/8/7K/2pR4/3n4 w - -", "d2d1", 1300, true);
    exchange("7r/k5P1/7q/8/8/8/8/K7 w - -", "g7h8q", 900, false);
    exchange("7k/8/8/3pP3/8/8/8/K7 w - d6", "e5d6", 0, false);
}

void check_lmr() {
    // With two plies left only the root can reduce. All 20 starting moves
    // are quiet, so exactly 17 probes should reach quiescence directly.
    SearchLimits limits;
    limits.depth = 2;
    Parameters p;
    p.aspiration = 0;
    for (bool pvs : {false, true}) {
        p.pvs = pvs;
        // Keep the depth-one winner e2e4 late enough to trigger a re-search.
        auto probe = p;
        probe.previous_best = 0;
        Engine engine(probe);
        const auto hash = engine.context().hash;
        auto result = engine.search(limits);
        const auto stats = engine.stats();
        expect(stats.lmr_reductions == 17 && stats.lmr_researches > 0 &&
               stats.lmr_researches <= stats.lmr_reductions,
               "Reduce from move four and verify promising probes", result);
        expect(engine.context().hash == hash && engine.white_to_move(),
               "LMR must restore the root", result);
    }

    // At depth three only the root can take a second ply off. The
    // twentieth legal starting move is quiet and gets a zero-depth probe.
    limits.depth = 3;
    p.lmr_extra_depth = 3;
    p.lmr_extra_move = 21;
    Engine beyond(p);
    auto normal = beyond.search(limits);
    p.lmr_extra_move = 20;
    Engine stepped(p);
    auto reduced = stepped.search(limits);
    expect(stepped.nodes_searched() != beyond.nodes_searched(),
           "Apply the extra reduction at the legal move threshold", reduced);
    p.lmr_extra_depth = 4;
    Engine below(p);
    auto unchanged = below.search(limits);
    expect(below.nodes_searched() == beyond.nodes_searched() && normal.score == unchanged.score,
           "Respect the extra reduction depth threshold", unchanged);
    p.lmr_extra_move = 0;
    limits.depth = 2;

    // The king has four legal escapes from the rook check.
    Engine evasions(p);
    if (!evasions.set_position("k3r3/8/8/8/8/8/8/4K3 w - -")) std::exit(1);
    auto result = evasions.search(limits);
    expect(!evasions.stats().lmr_reductions, "Never reduce evasions", result);

    // The three king moves sort first. The last move, Rh2+, gives check.
    p.previous_best = 0;
    Engine checks(p);
    if (!checks.set_position("7k/8/8/8/8/8/3R4/7K w - -")) std::exit(1);
    limits.root_moves = std::vector<std::string>{"h1g1", "h1h2", "h1g2", "d2h2"};
    result = checks.search(limits);
    expect(!checks.stats().lmr_reductions, "Never reduce a checking move", result);

    limits.root_moves.reset();
    limits.mate_search = true;
    Engine mate(p);
    result = mate.search(limits);
    expect(!mate.stats().lmr_reductions, "Disable reductions in mate search", result);
    limits.mate_search = false;
    p.lmr_reduction = 2;
    Engine shallow(p);
    result = shallow.search(limits);
    expect(!shallow.stats().lmr_reductions, "Never reduce below depth zero", result);
}

void compare_pvs(const char* fen, U16 depth, bool use_tt, bool expect_research) {
    Board board;
    bool white;
    auto ctx = board.from_fen(fen, white);
    auto run = [&](Search& search) {
        return white ? search.run<White>(board, ctx, depth)
                     : search.run<Black>(board, ctx, depth);
    };

    Search reference(use_tt, SearchMode::AlphaBeta);
    Search pvs(use_tt);
    auto expected = run(reference);
    auto actual = run(pvs);
    expect((pvs.stats().pvs_researches > 0) == expect_research,
           "Unexpected PVS re-search behavior", actual);
    expect(actual.score == expected.score && actual.move.get_masked() == expected.move.get_masked(),
           "PVS must agree with full-window alpha-beta", actual);
}
} // namespace

int main() {
    init();
    check_exchanges();
    check_lmr();
    for (bool enabled : {false, true}) {
        Parameters params;
        params.qsee = enabled;
        Engine engine(params);
        if (!engine.set_position("r4rk1/pppn1ppp/2q1p3/2P5/3P4/PPQ2N2/5PPP/R4RK1 w - -")) return 1;
        SearchLimits limits;
        limits.depth = 3;
        auto result = engine.search(limits);
        const auto prunes = engine.stats().qsee_prunes;
        expect((prunes > 0) == enabled, "Respect the quiescence SEE switch", result);
        limits.mate_search = true;
        result = engine.search(limits);
        expect(engine.stats().qsee_prunes == prunes, "Keep all captures in mate search", result);
    }
    forced_evasion("k7/8/q4Q2/8/K7/8/8/1r6 w - - 0 1", "Qxa6+ forces Kb8");
    forced_evasion("4r2k/5Kb1/8/2R4q/8/8/8/8 w - - 0 1", "Rxh5+ forces Bh6");

    auto stalemate = search("8/8/8/8/Kq6/6Q1/8/7k w - - 0 1", 1);
    expect(stalemate.score == 0, "Forced Kxb4 stalemates Black", stalemate);

    auto mate = search("7k/8/Q5K1/8/8/8/8/8 w - - 0 1", 1);
    const auto move = mate.move.to_string();
    expect((move == "a6a8" || move == "a6c8") &&
           Mate::is_mate(mate.score) && Mate::moves(mate.score) == 1,
           "Choose Qa8# or Qc8# over Qe6 stalemate", mate);

    // The capture Qxg6+ is searched first and forces Kh8 Qxh4#.
    // The quiet Qa8# wins immediately and must replace the longer mate.
    auto fastest = search("6k1/4Q3/6r1/1K6/7r/8/6Q1/8 w - - 0 1", 1);
    expect(fastest.move.to_string() == "g2a8" && fastest.score == mate.score,
           "Prefer immediate mate to a forced capture sequence", fastest);

    auto queen = search("7k/8/8/8/8/8/p7/7K w - - 0 1", 1);
    expect(queen.score < -700, "Black can promote on a1", queen);

    // Kh7 is forced. All promotions except f8=N# would stalemate Black.
    auto knight = search("7k/4NPB1/5K2/8/8/8/8/8 b - - 0 1", 1);
    expect(Mate::is_mate(knight.score) && Mate::moves(knight.score) == -1,
           "Find the quiet knight underpromotion", knight);

    auto mated = search("7k/6Q1/5K2/8/8/8/8/8 b - - 0 1", 1);
    auto mate_in_two = search("7k/8/5K2/8/8/8/8/3Q4 w - - 0 1", 3);
    expect(mate.score == -mated.score - 1 && mate_in_two.score == mate.score - 2,
           "Mate in one must outrank mate in two by two plies", mate_in_two);
    expect(knight.score == mated.score + 2, "Count the promotion ply in quiescence", knight);

    // Kf8 allows Qh8#. Kh7 delays mate until Kf7 Kh6 Qh4#.
    // The quiet Kf7 can lose up to two plies to LMR. Kh7 must still
    // be preferred before the search proves the exact mate distance.
    const char* delay_fen = "6k1/8/4K3/8/3Q4/8/8/8 b - - 0 1";
    for (auto delay : {search(delay_fen, 4), search(delay_fen, 5)}) {
        expect(delay.move.to_string() == "g8h7", "Delay forced mate with Kh7", delay);
    }
    Parameters single;
    single.lmr_extra_move = 0;
    for (auto result : {search(delay_fen, 4, true), search(delay_fen, 5, false, single),
                        search(delay_fen, 6)}) {
        expect(result.move.to_string() == "g8h7" && result.score == mated.score + 4,
               "Find the four-ply mate after Kh7", result);
    }

    for (bool use_tt : {false, true}) {
        // g1h3 is tried before g1f3. The scout establishes a bound,
        // then the full re-search must supply the actual score.
        compare_pvs("startpos", 1, use_tt, true);
        compare_pvs("rnbqkbnr/pp1p4/5p1p/2p3p1/2P1p3/Q2P2PB/PP2PP1P/RNBK2NR b kq - 1 7",
                    4, use_tt, true);
        // The first generated move is illegal. The only legal move, Kh7,
        // must get a full window immediately.
        compare_pvs("7k/4NPB1/5K2/8/8/8/8/8 b - - 0 1", 1, use_tt, false);
    }
    return failures ? 1 : 0;
}
