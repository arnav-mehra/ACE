#include <algorithm>
#include <cassert>
#include "engine.hpp"
#include "search/order.hpp"
#include <iostream>

namespace {
bool check_lazy_order() {
    // Compare every size across the sort thresholds to an independent
    // reference. Preserve both ends of the slice, even with zero padding.
    for (int size = 0; size <= 130; ++size) {
        std::vector<Move> actual{Move(1)};
        for (int i = 0; i < size; ++i) {
            const U32 key = (i * 17u) % 23u;
            actual.emplace_back(key | ((key % 3) << 30));
        }
        actual.emplace_back(~0u);
        auto expected = actual;
        std::sort(expected.begin() + 1, expected.end() - 1,
                  [](Move a, Move b) { return a.data > b.data; });
        MoveList::sort(std::span<Move>(actual).subspan(1, size));
        for (int i = 0; i < size + 2; ++i)
            if (actual[i].data != expected[i].data) return false;
    }
    // Exercise equal scores and the switch to overflow storage.
    for (int size : {0, 1, 2, 3, 4, 95, 96, 97, 130}) {
        MoveList list;
        for (int i = 0; i < size; ++i) {
            Move move(i + 1);
            move.set_score((i * 3) % 5);
            list.add(move);
        }
        MoveList expected = list;
        expected.sort();
        MoveList hybrid = list;
        if (size) {
            MoveOrdering::pick_next(hybrid.view());
            MoveList::sort(hybrid.view().subspan(1));
        }
        int index = 0;
        for (auto remaining = list.view(); !remaining.empty(); remaining = remaining.subspan(1)) {
            MoveOrdering::pick_next(remaining);
            if (hybrid[index] != expected[index] || remaining.front() != expected[index]) return false;
            ++index;
        }
    }
    return true;
}

bool check_see_order() {
    // Qxd5 loses to ...cxd5. Qxa4 is free. Keep the hash move first
    // even when it would normally be deferred behind a proven quiet.
    Engine engine;
    if (!engine.set_position("7k/8/2p5/3p4/p7/8/8/3Q3K w - -")) return false;
    Board board = engine.board();
    auto ctx = engine.context();
    auto safety = board.king_safety<White>();
    KillerTable killers;
    Parameters p;
    Move losing;
    auto generated = engine.moves();
    for (Move m : generated.view()) {
        if (m.to_string() == "d1d5") losing = m;
        if (m.to_string() == "h1h2") killers.killers[2][0] = m.get_masked();
        if (m.to_string() == "d1d2") killers.history[1][m.get_from()][m.get_to()] = 1;
    }
    if (!losing.get_raw()) return false;
    auto order = [&](bool enabled, U16 depth, Move priority = {}) {
        p.see_order = enabled;
        MoveList list;
        MoveOrdering::generate<White, GenType::PSEUDOS>(
            p, killers, board, list, ctx, safety, priority, depth);
        std::vector<std::string> moves;
        for (auto rest = list.view(); !rest.empty(); rest = rest.subspan(1)) {
            MoveOrdering::pick_next(rest);
            moves.push_back(rest.front().to_string());
        }
        return moves;
    };
    // Match the generated move even if its stored score is stale. If the
    // first move fails to cut off, the rest must retain their usual order.
    losing.set_score(17);
    MoveList deferred = generated;
    if (MoveOrdering::take_priority(deferred.view(), Move{}) ||
        !MoveOrdering::take_priority(deferred.view(), losing)) return false;
    auto tail = deferred.view().subspan(1);
    MoveOrdering::score_moves<White>(p, killers, board, tail, losing, 2);
    MoveList eager;
    MoveOrdering::generate<White, GenType::PSEUDOS>(p, killers, board, eager, ctx, safety, losing, 2);
    eager.sort();
    if (deferred[0] != eager[0]) return false;
    for (int i = 1; !tail.empty(); ++i, tail = tail.subspan(1)) {
        MoveOrdering::pick_next(tail);
        if (tail.front() != eager[i]) return false;
    }

    auto baseline = order(false, 2);
    auto candidate = order(true, 2);
    if (baseline.front() != "h1h2" || candidate.size() < 5 ||
        candidate[0] != "d1a4" || candidate[1] != "h1h2" ||
        candidate[2] != "d1d2" || candidate[3] != "d1d5" ||
        order(true, 2, losing).front() != "d1d5") return false;
    const auto lookups = killers.hits + killers.misses;
    if (order(true, 0) != order(false, 0) || killers.hits + killers.misses != lookups) return false;
    std::sort(baseline.begin(), baseline.end());
    std::sort(candidate.begin(), candidate.end());
    return baseline == candidate;
}

bool check_staged_order() {
    Engine engine;
    auto check = [&](const char* fen, int killer_offset, bool capture_first) {
        if (!engine.set_position(fen)) return false;
        Board board = engine.board();
        auto ctx = engine.context();
        auto safety = board.king_safety<White>();
        Parameters p;
        p.killer_offset = killer_offset;
        KillerTable killers;
        auto generated = engine.moves();
        for (Move move : generated.view()) {
            if (move.to_string() == "h1h2") killers.killers[2][0] = move.get_masked();
        }
        MoveList eager, staged;
        MoveOrdering::generate<White, GenType::PSEUDOS>(p, killers, board, eager, ctx, safety, {}, 2);
        eager.sort();
        MoveOrdering::generate<White, GenType::CAPTURES>(p, killers, board, staged, ctx, safety, {}, 2);
        if (!staged.size()) return false;
        MoveOrdering::pick_next(staged.view());
        if (MoveOrdering::beats_quiets(p, staged[0]) != capture_first) return false;
        MoveOrdering::generate<White, GenType::QUIETS>(p, killers, board, staged, ctx, safety, {}, 2);
        MoveList::sort(staged.view().subspan(capture_first ? 1 : 0));
        if (staged.size() != eager.size()) return false;
        for (int i = 0; i < eager.size(); ++i)
            if (staged[i].get_raw() != eager[i].get_raw()) return false;
        return true;
    };
    // Qxa4 ranks above the killer at -1. At equal scores h1h2 wins the tie.
    const char* queen = "7k/8/2p5/3p4/p7/8/8/3Q3K w - -";
    return check(queen, -1, true) && check(queen, 0, false) &&
           check("7k/8/8/3pP3/8/8/8/7K w - d6 0 2", -1, true);
}

bool check_root_order() {
    RootMoveOrder costs;
    Move best(62, 45, Flag::REGULAR);
    Move quick(57, 42, Flag::REGULAR);
    Move queen(8, 0, Flag::QUEEN_PROMO);
    Move rook(8, 0, Flag::ROOK_PROMO);
    MoveList list;
    for (Move m : {best, quick, rook, queen}) list.add(m);

    auto at = [&](int index, Move move) {
        return list[index].get_masked() == move.get_masked();
    };

    // Two aspiration attempts must not change the order until completed.
    costs.record(queen, 6);
    costs.record(queen, 6);
    costs.record(quick, 10);
    costs.record(rook, 10);
    costs.record(best, 1);
    costs.apply(list, best);
    if (!at(1, quick) || !at(3, queen)) return false;

    costs.complete_iteration();
    list[0].set_score(MoveOrdering::MAX_SCORE);
    list[3].set_score(1);
    costs.apply(list, best);
    if (!at(0, best) || !at(1, queen) || !at(2, quick) || !at(3, rook)) return false;

    // Discard older costs and allow the priority switch to be disabled.
    costs.record(rook, 2);
    costs.complete_iteration();
    costs.apply(list, {});
    return at(0, rook);
}
} // namespace

int main() {
    if (!check_lazy_order()) {
        std::cerr << "Lazy selection changed the packed move order\n";
        return 1;
    }
    if (!check_see_order()) {
        std::cerr << "Unexpected SEE capture ordering\n";
        return 1;
    }
    if (!check_staged_order()) {
        std::cerr << "Staged generation changed move ordering\n";
        return 1;
    }
    if (!check_root_order()) {
        std::cerr << "Root subtree ordering, tie-break or move identity failed\n";
        return 1;
    }
    Parameters by_nodes;
    by_nodes.root_node_order = 1;
    // Exercise the switch through the search loop without fixing an exact node count.
    {
        Engine ordinary, reordered(by_nodes);
        SearchLimits limits;
        limits.depth = 4;
        const auto base = ordinary.search(limits);
        const auto candidate = reordered.search(limits);
        if (base.score != candidate.score ||
            ordinary.stats().negamax_nodes == reordered.stats().negamax_nodes) {
            std::cerr << "Expected a different search tree with the same start position score\n";
            return 1;
        }
    }
    by_nodes.aspiration = 1;
    Engine ordered(by_nodes);
    SearchLimits restricted;
    restricted.depth = 4;
    restricted.root_moves = std::vector<std::string>{"e2e4", "g1f3"};
    const auto original = ordered.context().hash;
    auto choice = ordered.search(restricted);
    if (ordered.context().hash != original ||
        (choice.move.to_string() != "e2e4" && choice.move.to_string() != "g1f3")) return 1;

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

    // Yielding during a depth must preserve the result and the next search
    // must not inherit the callback.
    static int polls = 0;
    Engine yielding, control;
    SearchLimits cooperative;
    cooperative.depth = 5;
    cooperative.on_poll = [] { ++polls; };
    auto observed = yielding.search(cooperative);
    auto expected = control.search(5);
    if (polls < 2 || observed.score != expected.score || observed.move != expected.move ||
        yielding.nodes_searched() != control.nodes_searched()) return 1;
    const int before = polls;
    yielding.search(2);
    if (polls != before) return 1;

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
