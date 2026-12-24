#include <cassert>
#include "engine.hpp"
#include "search/order.hpp"
#include <iostream>

int main() {
    // Qxa6+ is forced, so the same capture must receive top priority on
    // every iteration after the first, regardless of its previous score bits.
    Engine forced;
    if (!forced.set_position("k7/8/q4Q2/8/K7/8/8/1r6 w - - 0 1")) return 1;
    int prioritized = 0;
    forced.search(3, 900, 0, [&](U16 depth, MoveScore result) {
        Move expected = result.move;
        expected.set_score(MoveOrdering::MAX_SCORE);
        if (depth > 1 && result.move.get_raw() == expected.get_raw()) ++prioritized;
    });
    if (prioritized != 2) {
        std::cerr << "Previous root move lost priority during iterative deepening\n";
        return 1;
    }

    Engine first;
    const auto initial_hash = first.context().hash;
    if (first.set_position("8/8/8/8/8/8/8/8 w - - 0 1") ||
        first.set_position(std::string(500, 'P') + " w - - 0 1") ||
        first.context().hash != initial_hash) return 1;
    if (!first.play("g1f3") || !first.play("g8f6")) return 1;

    Engine second;
    if (second.context().hash != initial_hash || !second.play("e2e4")) return 1;
    Engine loaded;
    if (!loaded.set_position("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1") ||
        loaded.context().hash != second.context().hash) return 1;
    if (second.white_to_move() || !first.white_to_move()) return 1;

    // Black's pawn move and search must leave White's reversible history intact.
    int completed = 0;
    second.search(3, 900, 0, [&](U16 depth, MoveScore) {
        if (depth == completed + 1) ++completed;
    });
    if (completed != 3) return 1;
    if (first.stats().negamax_nodes != 0 || second.stats().negamax_nodes == 0) return 1;
    if (first.board().draw_history().get_rule_stats() != std::pair{1, 2}) return 1;

    const auto hash = second.context().hash;
    for (auto move : {"f3g1", "f6g8", "g1f3", "g8f6", "f3g1", "f6g8"}) {
        if (!first.play(move)) return 1;
    }
    if (!first.board().draw_history().is_draw() || second.board().draw_history().is_draw()) {
        std::cerr << "Repetition state leaked between engines\n";
        return 1;
    }
    if (hash != second.context().hash || first.context().hash != initial_hash) return 1;
    first.set_position("startpos");
    if (first.board().draw_history().is_draw() || first.play("e2e5")) return 1;

    Engine cancelled;
    if (!cancelled.set_position("7k/8/8/8/8/8/8/K7 w - - 0 1")) return 1;
    std::stop_source source;
    SearchLimits limits;
    limits.stop = source.get_token();
    int reports = 0;
    auto result = cancelled.search(limits, [&](U16, MoveScore) {
        ++reports;
        source.request_stop();
    });
    if (reports != 1 || !result.move.get_raw()) return 1;

    KillerTable killers;
    Move quiet(62, 45, Flag::REGULAR);
    quiet.set_metadata(Piece::NA, true);
    if (killers.has_quiet(quiet, 3, first.parameters())) return 1;
    killers.add_move(true, quiet, 3, first.parameters());
    killers.add_move(true, quiet, 3, first.parameters());
    if (killers.hits != 0 || killers.misses != 1) return 1;
    if (!killers.has_quiet(quiet, 3, first.parameters()) || killers.hits != 1) return 1;
}
