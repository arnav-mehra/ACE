#include "engine.hpp"
#include <iostream>

int main() {
    Engine first;
    const auto initial_hash = first.context().hash;
    if (!first.play("g1f3") || !first.play("g8f6")) return 1;

    Engine second;
    if (second.context().hash != initial_hash || !second.play("e2e4")) return 1;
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
}
