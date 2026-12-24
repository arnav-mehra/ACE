#include "engine.hpp"
#include "init.hpp"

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

MoveScore search(const char* fen, U16 depth) {
    Engine engine;
    if (!engine.set_position(fen)) {
        std::cerr << "Invalid test position: " << fen << '\n';
        std::exit(1);
    }
    const auto hash = engine.context().hash;
    Board before = engine.board();
    auto result = engine.search(depth);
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
    auto delay = search("6k1/8/4K3/8/3Q4/8/8/8 b - - 0 1", 4);
    expect(delay.move.to_string() == "g8h7" && delay.score == mated.score + 4,
           "Delay forced mate with Kh7", delay);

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
