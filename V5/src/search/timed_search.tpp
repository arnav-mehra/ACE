template<class Color>
MoveScore Search::run(
    Board& b,
    Context& ctx,
    SearchLimits limits,
    const SearchReport& report
) {
    const U16 depth = std::clamp<U16>(limits.depth, 1, MAX_DEPTH);
    deadline = Clock::time_point::max();
    const auto start = limits.seconds ? Clock::now() : Clock::time_point{};
    if (limits.seconds) {
        const auto budget = std::chrono::duration<double>(*limits.seconds);
        if (budget <= Clock::duration::zero()) deadline = start;
        else if (budget < deadline - start) deadline = start + std::chrono::duration_cast<Clock::duration>(budget);
    }
    if (mate_search != limits.mate_search) {
        // Ordinary results can depend on speculative pruning.
        tt.clear_cells();
        mate_search = limits.mate_search;
    }
    cancellation = limits.stop;
    stop_search = false;
    visited = 0;
    node_limit = limits.nodes;
    on_poll = limits.on_poll;

    root_moves = std::move(limits.root_moves);
    fallback = {};
    if (root_moves || limits.clock_target) {
        // Stop as soon as a second legal reply rules out a forced move.
        bool multiple = false;
        MoveList candidates;
        b.gen_moves<Color, GenType::PSEUDOS>(candidates, ctx);
        for (Move move : candidates.view()) {
            if (root_moves && std::find(root_moves->begin(), root_moves->end(), move.to_string()) == root_moves->end()) continue;
            b.do_generated_move<Color>(move, ctx);
            const bool legal = !b.get_checks<Color>();
            b.undo_move<Color>(move);
            if (!legal) continue;
            if (fallback.get_raw()) {
                multiple = true;
                break;
            }
            fallback = move;
            if (!limits.clock_target) break;
        }
        if (root_moves && !fallback.get_raw()) return {};
        if (limits.clock_target && !multiple && fallback.get_raw() &&
            b.draw_history().status() != DrawHistory::Status::Automatic)
            return {fallback, 0};
    } else {
        fallback = b.first_legal_move<Color>(ctx);
    }

    auto interrupted = [&] {
        return stop_search || cancellation.stop_requested() || Clock::now() >= deadline;
    };
    MoveScore best{};
    int consecutive = 0;
    RootMoveOrder costs;
    auto* root_order = params.root_node_order ? &costs : nullptr;
    for (int d = 1; d <= depth; ++d) {
        // A mate found in quiescence may extend past the completed depth.
        if (Mate::is_mate(best.score) && Mate::plies(best.score) < d) break;
        if (interrupted()) break;

        const int divisor = params.aspiration_decay && d > 2 ? d : 1;
        const int margin = std::max(params.aspiration_floor, params.aspiration / divisor);
        const bool full = d == 1 || !params.aspiration;
        const int alpha = full ? -SCORE_INF : std::max(-SCORE_INF, best.score - margin);
        const int beta = full ? SCORE_INF : std::min(SCORE_INF, best.score + margin);
        const Move priority = params.previous_best ? best.move : Move{};
        auto result = nega_max<Color>(b, ctx, d, alpha, beta, 0, priority, root_order);
        if (stop_search) break;

        // Keep the last completed result until a retry finishes in bounds.
        if (d > 1 && (result.score <= alpha || result.score >= beta)) {
            if (interrupted()) break;
            result = nega_max<Color>(b, ctx, d, -SCORE_INF, SCORE_INF, 0, priority, root_order);
            if (stop_search) break;
        }
        // Both aspiration attempts contribute to the next iteration only.
        if (root_order) root_order->complete_iteration();
        auto previous = best;
        best = result;
        if (report) report(d, best);
        if (!best.move.get_raw()) break;

        if (limits.clock_target) {
            // Compare completed iterations only, ignoring move ordering scores.
            consecutive = best.move.get_masked() == previous.move.get_masked()
                        ? consecutive + 1 : 1;
            const int percent = d == 1 ? params.normal_time_percent
                                      : params.soft_percent(consecutive, previous.score - best.score);
            const auto soft = std::chrono::duration<double>(*limits.clock_target * percent / 100);
            if (Clock::now() - start >= soft) break;
        }
    }

    // A very short deadline can expire even before depth one completes.
    if (!best.move.get_raw() && (stop_search || !visited)) {
        best.move = fallback;
    }
    return best;
}
